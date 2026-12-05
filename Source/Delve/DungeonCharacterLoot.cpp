// The player character: gear, the pack and the bank, shops and the anvil, and picking things up.
#include "DungeonCharacter.h"
#include "DungeonCharacterShared.h"
#include "DelveTrade.h"
#include "Kismet/GameplayStatics.h"
#include "DungeonRoom.h"
#include "DungeonDoor.h"
#include "DungeonEnemy.h"
#include "DungeonGameMode.h"
#include "DungeonGenerator.h"
#include "DungeonInteractable.h"
#include "DungeonBreakable.h"
#include "DungeonFX.h"
#include "DelveAudio.h"
#include "Kismet/KismetSystemLibrary.h"
#include "DungeonPickup.h"
#include "EnemyCatalog.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputCoreTypes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RotationMatrix.h"
#include "UObject/ConstructorHelpers.h"
#include "Components/SceneComponent.h"

// ---------------------------------------------------------------------------------------------
// Loot

EGearSlot ADungeonCharacter::TargetSlotFor(const FItemData& Item) const
{
	if (Item.Type == EItemType::Ring)
	{
		// Fill an empty ring slot first, otherwise replace the weaker ring.
		const FItemData& R1 = GetEquippedItem(EGearSlot::Ring1);
		const FItemData& R2 = GetEquippedItem(EGearSlot::Ring2);
		if (R1.IsEmpty()) return EGearSlot::Ring1;
		if (R2.IsEmpty()) return EGearSlot::Ring2;
		return R2.Level < R1.Level ? EGearSlot::Ring2 : EGearSlot::Ring1;
	}
	return Dungeon::TypeInfo(Item.Type).Slot;
}

bool ADungeonCharacter::EquipItem(FItemData Item, int32 FromPackIndex)
{
	if (Item.IsEmpty())
	{
		return false;
	}
	const bool bWeapon = Dungeon::TypeInfo(Item.Type).bWeapon;
	const bool bTwoHander = bWeapon && Dungeon::WeaponProfile(Item.Type).bTwoHanded;
	if (Dungeon::IsShield(Item.Type) && Stats.Weapon.bTwoHanded)
	{
		AddMessage(TEXT("You're holding a two-handed weapon - equip a one-handed weapon first."), FLinearColor(0.9f, 0.7f, 0.5f));
		return false;
	}

	const EGearSlot Slot = TargetSlotFor(Item);

	// Make sure whatever comes off will fit in the pack (a smaller backpack shrinks it).
	{
		TArray<FItemData> After = Equipped;
		int32 ComingOff = After[static_cast<int32>(Slot)].IsEmpty() ? 0 : 1;
		After[static_cast<int32>(Slot)] = Item;
		if (bTwoHander && !After[static_cast<int32>(EGearSlot::OffHand)].IsEmpty())
		{
			++ComingOff;
			After[static_cast<int32>(EGearSlot::OffHand)] = FItemData();
		}
		const int32 Freed = (Pack.IsValidIndex(FromPackIndex) && !Pack[FromPackIndex].IsEmpty()) ? 1 : 0;
		if (GetPackCount() - Freed + ComingOff > Dungeon::ComputeStats(After).PackCapacity)
		{
			AddMessage(TEXT("Not enough room in your pack for what you'd take off."), FLinearColor(1.f, 0.6f, 0.4f));
			return false;
		}
	}

	const float OldMaxHealth = GetMaxHealth();
	const bool bFromPack = Pack.IsValidIndex(FromPackIndex);
	if (bFromPack)
	{
		Pack[FromPackIndex] = FItemData();
	}

	// Whatever comes off goes into the pack. It was already yours, so it is safe.
	TArray<FItemData> Displaced;
	FItemData& SlotItem = Equipped[static_cast<int32>(Slot)];
	if (!SlotItem.IsEmpty())
	{
		Displaced.Add(SlotItem);
	}
	Item.bUnbanked = false; // worn gear stays with you even if you fall
	SlotItem = Item;
	if (bTwoHander)
	{
		FItemData& Off = Equipped[static_cast<int32>(EGearSlot::OffHand)];
		if (!Off.IsEmpty())
		{
			Displaced.Add(Off);
			Off = FItemData();
		}
	}
	RecalcStats();
	FitPackToCapacity();
	// What comes off lands in the cell the new item came from, so swapping feels natural.
	for (FItemData& Old : Displaced)
	{
		Old.bUnbanked = false;
		if (bFromPack && Pack.IsValidIndex(FromPackIndex) && Pack[FromPackIndex].IsEmpty())
		{
			Pack[FromPackIndex] = Old;
		}
		else
		{
			AddToPack(Old);
		}
	}

	Health += FMath::Max(0.f, GetMaxHealth() - OldMaxHealth);
	ClampVitals();
	RefreshGearVisuals();
	Delve::UiSfx(this, ESfx::Equip);
	AddMessage(FString::Printf(TEXT("Equipped %s  (%s)"), *Dungeon::ItemName(Item), *Dungeon::ItemStatText(Item)), DelveHero::ItemColor(Item));
	return true;
}

bool ADungeonCharacter::CollectItem(const FItemData& InItem, bool bKeepBankState)
{
	if (IsPackFull())
	{
		return false;
	}
	FItemData Item = InItem;
	if (!bKeepBankState)
	{
		Item.bUnbanked = !bInTown; // expedition finds are only yours once you bring them home
	}
	AddToPack(Item);
	const FString Name = Dungeon::ItemName(Item);
	if (Item.IsRare())
	{
		AddMessage(FString::Printf(TEXT("A rare find: %s!"), *Name), Dungeon::ItemAccentColor(Item));
	}
	else
	{
		AddMessage(FString::Printf(TEXT("Picked up %s  (%dg)"), *Name, Dungeon::ItemValue(Item)), FLinearColor(0.75f, 0.75f, 0.75f));
	}
	return true;
}

bool ADungeonCharacter::PickUpGear(ADungeonPickup* Pickup)
{
	if (!Pickup || Pickup->GetPickupType() != EPickupType::Gear)
	{
		return false;
	}
	if (!CollectItem(Pickup->GetItem(), Pickup->IsPlayerDropped()))
	{
		AddMessage(FString::Printf(TEXT("Your pack is full (%d/%d). Drop something (I, then X) or find a bigger backpack."), GetPackCount(), GetPackCapacity()),
			FLinearColor(1.f, 0.6f, 0.4f));
		Delve::UiSfx(this, ESfx::UiError);
		return false;
	}
	Delve::Sfx(this, ESfx::GearPickup, GetActorLocation());
	Pickup->Destroy();
	return true;
}

bool ADungeonCharacter::UnequipSlot(EGearSlot Slot)
{
	FItemData& Item = Equipped[static_cast<int32>(Slot)];
	if (Item.IsEmpty())
	{
		return false;
	}
	TArray<FItemData> After = Equipped;
	After[static_cast<int32>(Slot)] = FItemData();
	if (GetPackCount() + 1 > Dungeon::ComputeStats(After).PackCapacity)
	{
		AddMessage(Slot == EGearSlot::Back
			? TEXT("Your pack is too full to take the backpack off.")
			: TEXT("No room in your pack."), FLinearColor(1.f, 0.6f, 0.4f));
		return false;
	}
	AddMessage(FString::Printf(TEXT("Unequipped %s"), *Dungeon::ItemName(Item)), FLinearColor(0.8f, 0.8f, 0.8f));
	Delve::UiSfx(this, ESfx::Unequip);
	FItemData Removed = Item;
	Removed.bUnbanked = false;
	Item = FItemData();
	RecalcStats();
	FitPackToCapacity();
	AddToPack(Removed);
	ClampVitals();
	RefreshGearVisuals();
	return true;
}

void ADungeonCharacter::DropFromPack(int32 PackIndex)
{
	if (!Pack.IsValidIndex(PackIndex) || Pack[PackIndex].IsEmpty())
	{
		return;
	}
	const FItemData Item = Pack[PackIndex];
	Pack[PackIndex] = FItemData();
	Delve::UiSfx(this, ESfx::ItemDrop);
	if (HeldContainer == 0 && HeldIndex == PackIndex)
	{
		HeldContainer = HeldIndex = INDEX_NONE;
	}

	// Drop it on the ground in front of you, where you can pick it up again later.
	FVector Spot = GetActorLocation() + GetActorForwardVector() * 110.f;
	Spot.Z = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ADungeonPickup* Dropped = GetWorld()->SpawnActor<ADungeonPickup>(ADungeonPickup::StaticClass(), Spot, FRotator::ZeroRotator, Params))
	{
		Dropped->InitPickup(EPickupType::Gear, Item, 0, INDEX_NONE);
		Dropped->SetPlayerDropped(true);
		if (!bInTown)
		{
			// Belongs to this dungeon: cleared away with the floor.
			if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
			{
				if (ADungeonGenerator* Gen = GM->GetGenerator())
				{
					Gen->TrackActor(Dropped);
				}
			}
		}
	}
	AddMessage(FString::Printf(TEXT("Dropped %s"), *Dungeon::ItemName(Item)), FLinearColor(0.7f, 0.7f, 0.7f));
}

void ADungeonCharacter::SortContainer(TArray<FItemData>& Items, int32 Capacity)
{
	// Group by where it's worn, then by kind, best first; empty cells go to the end.
	TArray<FItemData> Filled;
	for (const FItemData& Item : Items)
	{
		if (!Item.IsEmpty())
		{
			Filled.Add(Item);
		}
	}
	Filled.StableSort([](const FItemData& A, const FItemData& B)
	{
		const int32 SA = static_cast<int32>(Dungeon::TypeInfo(A.Type).Slot);
		const int32 SB = static_cast<int32>(Dungeon::TypeInfo(B.Type).Slot);
		if (SA != SB) return SA < SB;
		if (A.Type != B.Type) return static_cast<int32>(A.Type) < static_cast<int32>(B.Type);
		return A.Level > B.Level;
	});
	const int32 Size = Items.Num();
	Items.Reset();
	for (const FItemData& Item : Filled)
	{
		Items.Add(Item);
	}
	while (Items.Num() < FMath::Max(Size, Capacity))
	{
		Items.Add(FItemData());
	}
	HeldContainer = HeldIndex = INDEX_NONE;
}

int32 ADungeonCharacter::FindFreeSlot(const TArray<FItemData>& Items, int32 Capacity)
{
	for (int32 i = 0; i < Capacity && i < Items.Num(); ++i)
	{
		if (Items[i].IsEmpty())
		{
			return i;
		}
	}
	return INDEX_NONE;
}

int32 ADungeonCharacter::GetPackCount() const
{
	int32 Count = 0;
	for (const FItemData& Item : Pack)
	{
		Count += Item.IsEmpty() ? 0 : 1;
	}
	return Count;
}

int32 ADungeonCharacter::GetBankCount() const
{
	int32 Count = 0;
	for (const FItemData& Item : Bank)
	{
		Count += Item.IsEmpty() ? 0 : 1;
	}
	return Count;
}

int32 ADungeonCharacter::AddToPack(const FItemData& Item)
{
	const int32 Slot = FindFreeSlot(Pack, Stats.PackCapacity);
	if (Slot != INDEX_NONE)
	{
		Pack[Slot] = Item;
	}
	return Slot;
}

void ADungeonCharacter::FitPackToCapacity()
{
	const int32 Capacity = Stats.PackCapacity;
	while (Pack.Num() < Capacity)
	{
		Pack.Add(FItemData());
	}
	// If the pack shrank, move anything from the lost cells into free ones below.
	for (int32 i = Capacity; i < Pack.Num(); ++i)
	{
		if (!Pack[i].IsEmpty())
		{
			const int32 Free = FindFreeSlot(Pack, Capacity);
			if (Free != INDEX_NONE)
			{
				Pack[Free] = Pack[i];
				Pack[i] = FItemData();
			}
		}
	}
	// Trim empty cells beyond capacity (anything that couldn't move stays, never lost).
	while (Pack.Num() > Capacity && Pack.Last().IsEmpty())
	{
		Pack.Pop();
	}
	if (HeldContainer == 0 && !Pack.IsValidIndex(HeldIndex))
	{
		HeldContainer = HeldIndex = INDEX_NONE;
	}
}

void ADungeonCharacter::EnsureBankSize()
{
	while (Bank.Num() < Dungeon::BankCapacity)
	{
		Bank.Add(FItemData());
	}
}

void ADungeonCharacter::GrabOrPlace(int32 Container, int32 Index)
{
	Delve::UiSfx(this, ESfx::UiConfirm, 0.7f);
	TArray<FItemData>& Target = ContainerArray(Container);
	if (!Target.IsValidIndex(Index))
	{
		return;
	}
	if (HeldContainer == INDEX_NONE)
	{
		if (!Target[Index].IsEmpty())
		{
			HeldContainer = Container;
			HeldIndex = Index;
		}
		return;
	}
	TArray<FItemData>& Source = ContainerArray(HeldContainer);
	if (Source.IsValidIndex(HeldIndex))
	{
		// Swap: dropping onto an occupied cell trades places, onto an empty one just moves.
		const FItemData Moving = Source[HeldIndex];
		Source[HeldIndex] = Target[Index];
		Target[Index] = Moving;
	}
	HeldContainer = HeldIndex = INDEX_NONE;
}

int32 ADungeonCharacter::MoveGridCursor(int32& Index, int32 Cells, int32 Cols, int32 DX, int32 DY)
{
	const int32 Col = Index % Cols;
	if (DX < 0 && Col == 0) return -1;
	if (DX > 0 && (Col == Cols - 1 || Index + 1 >= Cells)) return 1;
	const int32 Next = Index + DX + DY * Cols;
	if (Next >= 0 && Next < Cells)
	{
		Index = Next;
	}
	return 0;
}

const FItemData* ADungeonCharacter::GetBankSelection() const
{
	const TArray<FItemData>& Items = BankPanel == 0 ? Pack : Bank;
	const int32 Index = BankPanel == 0 ? BankPackIndex : BankIndex;
	return Items.IsValidIndex(Index) && !Items[Index].IsEmpty() ? &Items[Index] : nullptr;
}

void ADungeonCharacter::HandleBankInput(APlayerController* PC)
{
	if (MenuPressed(PC, EMenuInput::Back) || DelveInput::WasPressed(PC, GetSettingsRef(), EDelveAction::Inventory))
	{
		HeldContainer = HeldIndex = INDEX_NONE;
		CloseMenu();
		return;
	}

	auto Move = [this](int32 DX, int32 DY)
	{
		int32& Index = BankPanel == 0 ? BankPackIndex : BankIndex;
		const int32 Cells = BankPanel == 0 ? Pack.Num() : Bank.Num();
		const int32 Exit = MoveGridCursor(Index, Cells, Dungeon::PackGridCols, DX, DY);
		if (Exit > 0 && BankPanel == 0)
		{
			// Right edge of the pack: over to the bank, same row.
			BankPanel = 1;
			BankIndex = FMath::Min((BankPackIndex / Dungeon::PackGridCols) * Dungeon::PackGridCols, Bank.Num() - 1);
		}
		else if (Exit < 0 && BankPanel == 1)
		{
			BankPanel = 0;
			BankPackIndex = FMath::Min((BankIndex / Dungeon::PackGridCols) * Dungeon::PackGridCols + Dungeon::PackGridCols - 1, Pack.Num() - 1);
		}
	};
	if (MenuPressed(PC, EMenuInput::Up))    Move(0, -1);
	if (MenuPressed(PC, EMenuInput::Down))  Move(0, 1);
	if (MenuPressed(PC, EMenuInput::Left))  Move(-1, 0);
	if (MenuPressed(PC, EMenuInput::Right)) Move(1, 0);

	bool bChanged = false;
	const int32 Cursor = BankPanel == 0 ? BankPackIndex : BankIndex;

	// E: send the item to the other side (deposit / withdraw).
	if (PC->WasInputKeyJustPressed(EKeys::E) || PC->WasInputKeyJustPressed(EKeys::Enter) || DelveInput::MenuPadPressed(PC, EMenuInput::Confirm))
	{
		TArray<FItemData>& From = ContainerArray(BankPanel);
		TArray<FItemData>& To = ContainerArray(1 - BankPanel);
		const int32 ToCapacity = BankPanel == 0 ? Dungeon::BankCapacity : GetPackCapacity();
		if (From.IsValidIndex(Cursor) && !From[Cursor].IsEmpty())
		{
			const int32 Free = FindFreeSlot(To, ToCapacity);
			if (Free == INDEX_NONE)
			{
				AddMessage(BankPanel == 0 ? TEXT("The bank is full.") : TEXT("Your pack is full."), FLinearColor(1.f, 0.6f, 0.4f));
			}
			else
			{
				To[Free] = From[Cursor];
				To[Free].bUnbanked = false;
				From[Cursor] = FItemData();
				HeldContainer = HeldIndex = INDEX_NONE;
				bChanged = true;
			}
		}
	}
	// F: pick up / put down to rearrange freely, within or across the two grids.
	if (MenuPressed(PC, EMenuInput::Grab) || PC->WasInputKeyJustPressed(EKeys::SpaceBar))
	{
		GrabOrPlace(BankPanel, Cursor);
		bChanged = true;
	}
	// Q: deposit everything in the pack.
	if (MenuPressed(PC, EMenuInput::Alt))
	{
		int32 Moved = 0;
		for (FItemData& Item : Pack)
		{
			if (Item.IsEmpty())
			{
				continue;
			}
			const int32 Free = FindFreeSlot(Bank, Dungeon::BankCapacity);
			if (Free == INDEX_NONE)
			{
				break;
			}
			Bank[Free] = Item;
			Bank[Free].bUnbanked = false;
			Item = FItemData();
			++Moved;
		}
		HeldContainer = HeldIndex = INDEX_NONE;
		AddMessage(FString::Printf(TEXT("Deposited %d items"), Moved), FLinearColor(1.f, 0.85f, 0.4f));
		bChanged = true;
	}
	// R: sort whichever side the cursor is on.
	if (MenuPressed(PC, EMenuInput::Sort))
	{
		if (BankPanel == 0)
		{
			SortPack();
		}
		else
		{
			SortContainer(Bank, Dungeon::BankCapacity);
		}
		bChanged = true;
	}

	BankPackIndex = FMath::Clamp(BankPackIndex, 0, FMath::Max(0, Pack.Num() - 1));
	BankIndex = FMath::Clamp(BankIndex, 0, FMath::Max(0, Bank.Num() - 1));
	if (bChanged)
	{
		SaveIfInTown();
	}
}

const FItemData* ADungeonCharacter::GetInventorySelection() const
{
	if (InvPanel == 0)
	{
		const int32 Slot = Dungeon::EquipGridSlot(InvEquipCell);
		if (Equipped.IsValidIndex(Slot) && !Equipped[Slot].IsEmpty())
		{
			return &Equipped[Slot];
		}
		return nullptr;
	}
	return Pack.IsValidIndex(InvPackIndex) && !Pack[InvPackIndex].IsEmpty() ? &Pack[InvPackIndex] : nullptr;
}

// ---- Shops and the anvil ----------------------------------------------------------------------

int32 ADungeonCharacter::GetSpendableGold() const
{
	return bInTown ? Gold : Gold + HaulGold;
}

bool ADungeonCharacter::SpendGold(int32 Cost)
{
	if (GetSpendableGold() < Cost)
	{
		return false;
	}
	if (!bInTown)
	{
		// Down here the haul goes first: it's the coin you're carrying.
		const int32 FromHaul = FMath::Min(HaulGold, Cost);
		HaulGold -= FromHaul;
		Cost -= FromHaul;
	}
	Gold -= Cost;
	return true;
}

void ADungeonCharacter::ReceiveSaleGold(int32 Amount)
{
	// Sold in the dungeon, it's haul like any other gold you find: only yours once you're home.
	if (bInTown)
	{
		Gold += Amount;
	}
	else
	{
		HaulGold += Amount;
	}
}

int32 ADungeonCharacter::GetShopSellPrice(const FItemData& Item) const
{
	if (Item.IsEmpty())
	{
		return 0;
	}
	const int32 Value = Dungeon::ItemValue(Item);
	return ActiveMenu == EDelveMenu::Trader ? DelveTrade::SellPrice(Value) : Value;
}

void ADungeonCharacter::GetShopWares(TArray<FShopWare>& Out) const
{
	Out.Reset();
	const ADungeonGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ADungeonGameMode>() : nullptr;
	const FLinearColor Dim(0.55f, 0.55f, 0.55f);
	const bool bTrader = ActiveMenu == EDelveMenu::Trader;

	FShopWare Draught;
	Draught.Action = EMenuAction::BuyDraught;
	Draught.Label = TEXT("Healing draught");
	if (bTrader)
	{
		const int32 Price = GM ? GM->GetTraderDraughtPrice() : 30;
		const int32 Stock = GM ? GM->GetTraderStock() : 0;
		Draught.Right = Stock > 0 ? FString::Printf(TEXT("%dg   (%d left)"), Price, Stock) : FString(TEXT("sold out"));
		Draught.bAvailable = Stock > 0 && Draughts < DelveHero::MaxDraughts && GetSpendableGold() >= Price;
		Draught.Note = FString::Printf(TEXT("Dearer than in town, but town is a long way up. You carry %d of %d."), Draughts, DelveHero::MaxDraughts);
	}
	else
	{
		const int32 Price = GM ? GM->GetDraughtCost() : 20;
		Draught.Right = FString::Printf(TEXT("%dg"), Price);
		Draught.bAvailable = Draughts < DelveHero::MaxDraughts && Gold >= Price;
		Draught.Note = FString::Printf(TEXT("Restores health. You carry %d of %d."), Draughts, DelveHero::MaxDraughts);
	}
	Draught.Color = Draught.bAvailable ? FLinearColor(1.f, 0.55f, 0.55f) : Dim;
	Out.Add(Draught);

	int32 PlainValue = 0;
	int32 PlainCount = 0;
	for (const FItemData& Item : Pack)
	{
		if (!Item.IsEmpty() && !Item.IsMagical())
		{
			PlainValue += GetShopSellPrice(Item);
			++PlainCount;
		}
	}
	FShopWare SellPlain;
	SellPlain.Action = EMenuAction::SellAllPlain;
	SellPlain.Label = TEXT("Sell all plain gear");
	SellPlain.Right = FString::Printf(TEXT("+%dg"), PlainValue);
	SellPlain.bAvailable = PlainCount > 0;
	SellPlain.Color = SellPlain.bAvailable ? FLinearColor(1.f, 0.85f, 0.4f) : Dim;
	SellPlain.Note = bTrader
		? FString::Printf(TEXT("%d plain items from your pack, at half their worth. The coin joins your haul (lost if you fall)."), PlainCount)
		: FString::Printf(TEXT("%d plain items from your pack. Magical gear is kept: sell it one piece at a time."), PlainCount);
	Out.Add(SellPlain);
}

bool ADungeonCharacter::BuyDraught()
{
	ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>();
	const bool bTrader = ActiveMenu == EDelveMenu::Trader;
	const int32 Cost = bTrader ? (GM ? GM->GetTraderDraughtPrice() : 30) : (GM ? GM->GetDraughtCost() : 20);
	if (bTrader && (!GM || GM->GetTraderStock() <= 0))
	{
		AddMessage(TEXT("The wanderer has no draughts left."), FLinearColor(0.8f, 0.8f, 0.8f));
		Delve::UiSfx(this, ESfx::UiError);
		return false;
	}
	if (Draughts >= DelveHero::MaxDraughts)
	{
		AddMessage(TEXT("You can't carry any more draughts."), FLinearColor(0.8f, 0.8f, 0.8f));
		Delve::UiSfx(this, ESfx::UiError);
		return false;
	}
	if (!SpendGold(Cost))
	{
		AddMessage(TEXT("Not enough gold."), FLinearColor(1.f, 0.5f, 0.4f));
		Delve::UiSfx(this, ESfx::UiError);
		return false;
	}
	++Draughts;
	if (bTrader)
	{
		GM->TakeTraderDraught();
	}
	Delve::UiSfx(this, ESfx::Coin);
	AddMessage(FString::Printf(TEXT("Bought a healing draught (-%dg)"), Cost), FLinearColor(1.f, 0.85f, 0.4f));
	SaveIfInTown();
	return true;
}

void ADungeonCharacter::SellAllPlain()
{
	int32 Earned = 0;
	int32 Count = 0;
	for (FItemData& Item : Pack)
	{
		if (!Item.IsEmpty() && !Item.IsMagical())
		{
			Earned += GetShopSellPrice(Item);
			++Count;
			Item = FItemData();
		}
	}
	ReceiveSaleGold(Earned);
	Delve::UiSfx(this, Count > 0 ? ESfx::Coin : ESfx::UiError);
	AddMessage(FString::Printf(TEXT("Sold %d items for %d gold"), Count, Earned), FLinearColor(1.f, 0.85f, 0.4f));
	SaveIfInTown();
}

bool ADungeonCharacter::SellPackItem(int32 Index)
{
	if (!Pack.IsValidIndex(Index) || Pack[Index].IsEmpty())
	{
		return false;
	}
	const int32 Price = GetShopSellPrice(Pack[Index]);
	AddMessage(FString::Printf(TEXT("Sold %s for %d gold"), *Dungeon::ItemName(Pack[Index]), Price), FLinearColor(1.f, 0.85f, 0.4f));
	ReceiveSaleGold(Price);
	Pack[Index] = FItemData();
	Delve::UiSfx(this, ESfx::Coin);
	SaveIfInTown();
	return true;
}

int32 ADungeonCharacter::GetTemperCost(const FItemData& Item) const
{
	const ADungeonGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ADungeonGameMode>() : nullptr;
	if (Item.IsEmpty() || Item.Level + 1 > Dungeon::TemperCap(GM ? GM->GetDeepestFloor() : 1))
	{
		return INDEX_NONE;
	}
	return Dungeon::TemperCost(Item);
}

bool ADungeonCharacter::TemperItem(FItemData& Item, bool bWorn)
{
	if (Item.IsEmpty())
	{
		return false;
	}
	const int32 Cost = GetTemperCost(Item);
	if (Cost == INDEX_NONE)
	{
		AddMessage(TEXT("Hadda: \"I can't work metal you've never seen. Go deeper first.\""), FLinearColor(0.9f, 0.7f, 0.5f));
		Delve::UiSfx(this, ESfx::UiError);
		return false;
	}
	if (!SpendGold(Cost))
	{
		AddMessage(TEXT("Not enough gold."), FLinearColor(1.f, 0.5f, 0.4f));
		Delve::UiSfx(this, ESfx::UiError);
		return false;
	}
	Item.Level += 1;
	if (bWorn)
	{
		RecalcStats();
		FitPackToCapacity(); // a tempered backpack holds more
		RefreshGearVisuals();
		Health = GetMaxHealth();
		Stamina = GetMaxStamina();
	}
	AddMessage(FString::Printf(TEXT("Hadda hammers it into a %s"), *Dungeon::ItemName(Item)), DelveHero::ItemColor(Item));
	Delve::UiSfx(this, ESfx::Anvil);
	SaveIfInTown();
	return true;
}

const FItemData* ADungeonCharacter::GetShopSelection() const
{
	return InvPanel == 1 && Pack.IsValidIndex(InvPackIndex) && !Pack[InvPackIndex].IsEmpty() ? &Pack[InvPackIndex] : nullptr;
}

const FItemData* ADungeonCharacter::GetForgeSelection() const
{
	if (InvPanel == 2)
	{
		return SecondSet.IsValidIndex(MenuCell) && !SecondSet[MenuCell].IsEmpty() ? &SecondSet[MenuCell] : nullptr;
	}
	return GetInventorySelection();
}

FItemData* ADungeonCharacter::GetForgeSelectionMutable()
{
	return const_cast<FItemData*>(GetForgeSelection());
}

void ADungeonCharacter::MoveShopCursor(int32 DX, int32 DY)
{
	if (InvPanel == 0)
	{
		Delve::UiSfx(this, ESfx::UiMove);
		TArray<FShopWare> Wares;
		GetShopWares(Wares);
		if (DX > 0)
		{
			InvPanel = 1;   // across into the pack
			InvPackIndex = FMath::Clamp(InvPackIndex, 0, FMath::Max(0, Pack.Num() - 1));
		}
		else if (DY != 0)
		{
			MenuCell = FMath::Clamp(MenuCell + DY, 0, FMath::Max(0, Wares.Num() - 1));
		}
		return;
	}
	MoveInventoryCursor(DX, DY);   // off the pack's left edge lands back on panel 0: the wares
}

void ADungeonCharacter::HandleShopInput(APlayerController* PC)
{
	if (MenuPressed(PC, EMenuInput::Back))
	{
		CloseMenu();
		return;
	}
	if (MenuPressed(PC, EMenuInput::Up))    MoveShopCursor(0, -1);
	if (MenuPressed(PC, EMenuInput::Down))  MoveShopCursor(0, 1);
	if (MenuPressed(PC, EMenuInput::Left))  MoveShopCursor(-1, 0);
	if (MenuPressed(PC, EMenuInput::Right)) MoveShopCursor(1, 0);
	if (MenuPressed(PC, EMenuInput::Confirm))
	{
		if (InvPanel == 0)
		{
			TArray<FShopWare> Wares;
			GetShopWares(Wares);
			if (Wares.IsValidIndex(MenuCell))
			{
				if (Wares[MenuCell].Action == EMenuAction::BuyDraught)
				{
					BuyDraught();
				}
				else if (Wares[MenuCell].Action == EMenuAction::SellAllPlain)
				{
					SellAllPlain();
				}
			}
		}
		else if (!SellPackItem(InvPackIndex))
		{
			Delve::UiSfx(this, ESfx::UiError);
		}
	}
}

void ADungeonCharacter::MoveForgeCursor(int32 DX, int32 DY)
{
	using namespace Dungeon;
	if (InvPanel == 2)
	{
		// The second weapon set, two cells under the doll.
		Delve::UiSfx(this, ESfx::UiMove);
		if (DY < 0)
		{
			InvPanel = 0;
			const int32 Col = MenuCell == 0 ? 0 : 1;
			for (int32 Row = EquipGridRows - 1; Row >= 0; --Row)
			{
				if (EquipGridSlot(Row * EquipGridCols + Col) != INDEX_NONE)
				{
					InvEquipCell = Row * EquipGridCols + Col;
					break;
				}
			}
		}
		else if (DX > 0)
		{
			if (MenuCell == 0)
			{
				MenuCell = 1;
			}
			else
			{
				InvPanel = 1;
				InvPackIndex = FMath::Clamp((EquipGridRows - 1) * PackGridCols, 0, FMath::Max(0, Pack.Num() - 1));
			}
		}
		else if (DX < 0)
		{
			MenuCell = 0;
		}
		return;
	}
	if (InvPanel == 0 && DY > 0)
	{
		// Below the doll's last cell in this column: down to the second set.
		const int32 Col = InvEquipCell % EquipGridCols;
		bool bBelow = false;
		for (int32 Row = InvEquipCell / EquipGridCols + 1; Row < EquipGridRows; ++Row)
		{
			bBelow |= EquipGridSlot(Row * EquipGridCols + Col) != INDEX_NONE;
		}
		if (!bBelow)
		{
			Delve::UiSfx(this, ESfx::UiMove);
			InvPanel = 2;
			MenuCell = Col == 0 ? 0 : 1;
			return;
		}
	}
	MoveInventoryCursor(DX, DY);
}

void ADungeonCharacter::HandleForgeInput(APlayerController* PC)
{
	if (MenuPressed(PC, EMenuInput::Back))
	{
		CloseMenu();
		return;
	}
	if (MenuPressed(PC, EMenuInput::Up))    MoveForgeCursor(0, -1);
	if (MenuPressed(PC, EMenuInput::Down))  MoveForgeCursor(0, 1);
	if (MenuPressed(PC, EMenuInput::Left))  MoveForgeCursor(-1, 0);
	if (MenuPressed(PC, EMenuInput::Right)) MoveForgeCursor(1, 0);
	if (MenuPressed(PC, EMenuInput::Confirm))
	{
		if (FItemData* Item = GetForgeSelectionMutable())
		{
			TemperItem(*Item, InvPanel == 0);
		}
		else
		{
			Delve::UiSfx(this, ESfx::UiError);
		}
	}
}

void ADungeonCharacter::MoveInventoryCursor(int32 DX, int32 DY)
{
	Delve::UiSfx(this, ESfx::UiMove);
	using namespace Dungeon;
	if (InvPanel == 0)
	{
		const int32 Col = InvEquipCell % EquipGridCols;
		const int32 Row = InvEquipCell / EquipGridCols;
		if (DX != 0)
		{
			int32 C = Col + DX;
			while (C >= 0 && C < EquipGridCols && EquipGridSlot(Row * EquipGridCols + C) == INDEX_NONE)
			{
				C += DX;
			}
			if (C >= EquipGridCols)
			{
				// Off the right edge of the doll: into the pack, at the same height.
				InvPanel = 1;
				const int32 Cells = Pack.Num();
				InvPackIndex = FMath::Clamp(Row * PackGridCols, 0, FMath::Max(0, Cells - 1));
			}
			else if (C >= 0)
			{
				InvEquipCell = Row * EquipGridCols + C;
			}
		}
		if (DY != 0)
		{
			int32 R = Row + DY;
			while (R >= 0 && R < EquipGridRows && EquipGridSlot(R * EquipGridCols + Col) == INDEX_NONE)
			{
				R += DY;
			}
			if (R >= 0 && R < EquipGridRows)
			{
				InvEquipCell = R * EquipGridCols + Col;
			}
		}
		return;
	}

	const int32 Cells = Pack.Num();
	const int32 Col = InvPackIndex % PackGridCols;
	if (DX < 0 && Col == 0)
	{
		// Off the left edge of the pack: back to the doll's right-hand column.
		InvPanel = 0;
		const int32 Row = FMath::Min(InvPackIndex / PackGridCols, EquipGridRows - 1);
		int32 C = EquipGridCols - 1;
		while (C > 0 && EquipGridSlot(Row * EquipGridCols + C) == INDEX_NONE)
		{
			--C;
		}
		InvEquipCell = Row * EquipGridCols + C;
		return;
	}
	if (DX > 0 && Col == PackGridCols - 1)
	{
		return;
	}
	const int32 Next = InvPackIndex + DX + DY * PackGridCols;
	if (Next >= 0 && Next < Cells)
	{
		InvPackIndex = Next;
	}
}

void ADungeonCharacter::HandleInventoryInput(APlayerController* PC)
{
	if (MenuPressed(PC, EMenuInput::Back) || DelveInput::WasPressed(PC, GetSettingsRef(), EDelveAction::Inventory))
	{
		HeldContainer = HeldIndex = INDEX_NONE;
		CloseMenu();
		return;
	}
	if (MenuPressed(PC, EMenuInput::Up))    MoveInventoryCursor(0, -1);
	if (MenuPressed(PC, EMenuInput::Down))  MoveInventoryCursor(0, 1);
	if (MenuPressed(PC, EMenuInput::Left))  MoveInventoryCursor(-1, 0);
	if (MenuPressed(PC, EMenuInput::Right)) MoveInventoryCursor(1, 0);

	bool bChanged = false;
	if (MenuPressed(PC, EMenuInput::SwapSet))
	{
		bChanged |= SwapWeaponSets(GetWorld()->GetTimeSeconds(), true);
	}
	if (MenuPressed(PC, EMenuInput::Confirm))
	{
		if (InvPanel == 0)
		{
			const int32 Slot = Dungeon::EquipGridSlot(InvEquipCell);
			bChanged = Slot != INDEX_NONE && UnequipSlot(static_cast<EGearSlot>(Slot));
		}
		else if (Pack.IsValidIndex(InvPackIndex) && !Pack[InvPackIndex].IsEmpty())
		{
			HeldContainer = HeldIndex = INDEX_NONE;
			bChanged = EquipItem(Pack[InvPackIndex], InvPackIndex);
		}
	}
	// F: pick up / put down to rearrange the pack freely.
	if (MenuPressed(PC, EMenuInput::Grab) && InvPanel == 1)
	{
		GrabOrPlace(0, InvPackIndex);
		bChanged = true;
	}
	if (MenuPressed(PC, EMenuInput::Drop) && InvPanel == 1 && Pack.IsValidIndex(InvPackIndex) && !Pack[InvPackIndex].IsEmpty())
	{
		DropFromPack(InvPackIndex);
		bChanged = true;
	}
	if (MenuPressed(PC, EMenuInput::Sort))
	{
		SortPack();
		bChanged = true;
	}

	const int32 Cells = Pack.Num();
	InvPackIndex = FMath::Clamp(InvPackIndex, 0, FMath::Max(0, Cells - 1));
	if (bChanged)
	{
		SaveIfInTown();
	}
}

bool ADungeonCharacter::TryCollect(ADungeonPickup* Pickup)
{
	if (!Pickup || bDead)
	{
		return false;
	}

	switch (Pickup->GetPickupType())
	{
	case EPickupType::Gear:
		return false; // picked up deliberately with E (see PickUpGear)

	case EPickupType::Gold:
		Delve::Sfx(this, ESfx::GoldPickup, GetActorLocation());
		if (bInTown)
		{
			Gold += Pickup->GetAmount();
		}
		else
		{
			HaulGold += Pickup->GetAmount();
		}
		return true;

	case EPickupType::Draught:
		if (Draughts >= DelveHero::MaxDraughts)
		{
			return false;
		}
		++Draughts;
		Delve::Sfx(this, ESfx::DraughtPickup, GetActorLocation());
		AddMessage(TEXT("Picked up a healing draught"), FLinearColor(1.f, 0.4f, 0.45f));
		return true;

	case EPickupType::Key:
	{
		const int32 KeyIndex = Pickup->GetKeyIndex();
		Keys.Add(KeyIndex);
		Delve::Sfx(this, ESfx::KeyPickup, GetActorLocation());
		AddMessage(FString::Printf(TEXT("Picked up the %s key"), *Dungeon::KeyName(KeyIndex)), Dungeon::KeyColor(KeyIndex));
		return true;
	}

	case EPickupType::BenchPiece:
		return CollectBenchPiece(Pickup->GetAmount());
	}
	return false;
}

int32 ADungeonCharacter::GatherLoot(const TArray<FItemData>& Items, int32 InGold, int32 InDraughts, TArray<FItemData>& OutLeftovers)
{
	OutLeftovers.Reset();
	int32 Taken = 0;
	for (const FItemData& Item : Items)
	{
		if (CollectItem(Item))
		{
			++Taken;
		}
		else
		{
			OutLeftovers.Add(Item);
		}
	}
	HaulGold += InGold;
	// Draughts you can't carry stay in the hoard, like the items.
	const int32 DraughtsTaken = FMath::Clamp(DelveHero::MaxDraughts - Draughts, 0, FMath::Max(0, InDraughts));
	Draughts += DraughtsTaken;
	const int32 DraughtsLeft = FMath::Max(0, InDraughts) - DraughtsTaken;
	if (InGold > 0 || Taken > 0)
	{
		Delve::Sfx(this, ESfx::GoldPickup, GetActorLocation());
		Delve::Sfx(this, ESfx::GearPickup, GetActorLocation());
		AddMessage(FString::Printf(TEXT("You gather from the hoard: %d items and %d gold"), Taken, InGold), FLinearColor(1.f, 0.8f, 0.3f));
	}
	if (OutLeftovers.Num() > 0)
	{
		AddMessage(FString::Printf(TEXT("Your pack is full - %d items remain in the hoard."), OutLeftovers.Num()), FLinearColor(1.f, 0.6f, 0.4f));
	}
	if (DraughtsLeft > 0)
	{
		AddMessage(FString::Printf(TEXT("You can't carry more draughts - %d left in the hoard."), DraughtsLeft), FLinearColor(1.f, 0.6f, 0.4f));
	}
	return DraughtsLeft;
}

void ADungeonCharacter::ReceiveBlessing()
{
	Blessing = static_cast<EBlessing>(FMath::RandRange(1, 4));
	Delve::UiSfx(this, ESfx::ShrineBless);
	Health = GetMaxHealth();
	AddMessage(GetBlessingText(), FLinearColor(1.f, 0.9f, 0.55f));
}
