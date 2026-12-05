// The player character: the run and the profile (entering the dungeon, new floors, coming home, saving).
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
// Run flow and profile

void ADungeonCharacter::TeleportTo(const FVector& Location, float Yaw)
{
	SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
	SetActorRotation(FRotator(0.f, Yaw, 0.f));
	GetCharacterMovement()->StopMovementImmediately();
	if (AController* C = GetController())
	{
		C->SetControlRotation(FRotator(-15.f, Yaw, 0.f));
	}
}

TArray<FItemData> ADungeonCharacter::GetEquippedForSave() const
{
	TArray<FItemData> Out = Equipped;
	Out.Append(SecondSet);
	return Out;
}

bool ADungeonCharacter::SwapWeaponSets(float Now, bool bFromMenu)
{
	if (bDead || (!bFromMenu && (bAttacking || bRolling || bStaggered || Now < SwapUntil)))
	{
		return false;
	}
	FItemData& Main = Equipped[static_cast<int32>(EGearSlot::MainHand)];
	FItemData& Off = Equipped[static_cast<int32>(EGearSlot::OffHand)];
	if (Main.IsEmpty() && Off.IsEmpty() && SecondSet[0].IsEmpty() && SecondSet[1].IsEmpty())
	{
		Delve::UiSfx(this, ESfx::UiError);
		return false;
	}
	// Both sets were valid when they were in hand (a two-hander never shares a set with a shield),
	// so swapping them whole keeps them valid.
	const FItemData OldMain = Main;
	const FItemData OldOff = Off;
	Main = SecondSet[0];
	Off = SecondSet[1];
	SecondSet[0] = OldMain;
	SecondSet[1] = OldOff;

	RecalcStats();
	RefreshGearVisuals();
	Health = FMath::Min(Health, GetMaxHealth());
	Stamina = FMath::Min(Stamina, GetMaxStamina());
	ComboIndex = 0;
	bQueuedLight = false;
	bBlocking = false;
	if (!bFromMenu)
	{
		SwapUntil = Now + 0.4f;   // a moment to draw the other weapons: can't strike or block yet
		Delve::Sfx(this, ESfx::Equip, GetActorLocation());
	}
	else
	{
		Delve::UiSfx(this, ESfx::Equip);
	}

	FString Held = Main.IsEmpty() ? FString(TEXT("bare hands")) : Dungeon::ItemName(Main);
	if (!Off.IsEmpty())
	{
		Held += TEXT(" and ") + Dungeon::ItemName(Off);
	}
	AddMessage(TEXT("Switched to ") + Held, Main.IsEmpty() ? FLinearColor(0.8f, 0.8f, 0.8f) : DelveHero::ItemColor(Main));
	if (Main.IsEmpty() && Off.IsEmpty())
	{
		AddMessage(TEXT("This set is empty: whatever you equip now fills it"), FLinearColor(0.75f, 0.75f, 0.75f));
	}
	return true;
}

void ADungeonCharacter::GiveStarterKit()
{
	for (FItemData& Item : Equipped)
	{
		Item = FItemData();
	}
	for (FItemData& Item : SecondSet)
	{
		Item = FItemData();
	}
	BenchPieces = HaulPieces = FloorPieces = 0;   // a fresh profile: the enchanter's tools are all still below
	// Wood 1 everything you'd walk out of the house with.
	Equipped[static_cast<int32>(EGearSlot::MainHand)] = Dungeon::MakeItem(EItemType::Longsword, 0, 0.f);
	Equipped[static_cast<int32>(EGearSlot::OffHand)] = Dungeon::MakeItem(EItemType::SmallShield, 0, 0.f);
	Equipped[static_cast<int32>(EGearSlot::Body)] = Dungeon::MakeItem(EItemType::ChainArmour, 0, 0.f);
	Equipped[static_cast<int32>(EGearSlot::Feet)] = Dungeon::MakeItem(EItemType::Boots, 0, 0.f);
	Equipped[static_cast<int32>(EGearSlot::Back)] = Dungeon::MakeItem(EItemType::Backpack, 0, 0.f);
	Pack.Reset();
	Bank.Reset();
	Gold = 25;
	Draughts = 3;
	RecalcStats();
	FitPackToCapacity();
	EnsureBankSize();
	RefreshGearVisuals();
	Health = GetMaxHealth();
	Stamina = GetMaxStamina();
}

void ADungeonCharacter::ApplyProfile(int32 InGold, int32 InDraughts, const TArray<FItemData>& InEquipped, const TArray<FItemData>& InPack, const TArray<FItemData>& InBank)
{
	Gold = InGold;
	Draughts = InDraughts;
	for (int32 s = 0; s < Dungeon::NumGearSlots; ++s)
	{
		Equipped[s] = InEquipped.IsValidIndex(s) ? InEquipped[s] : FItemData();
		if (!Equipped[s].IsEmpty() && !Dungeon::FitsSlot(Equipped[s].Type, static_cast<EGearSlot>(s)))
		{
			Equipped[s] = FItemData(); // ignore anything malformed
		}
		Equipped[s].bUnbanked = false;
	}
	// The second weapon set is saved after the worn gear (older saves simply don't have one).
	for (int32 i = 0; i < 2; ++i)
	{
		const int32 From = Dungeon::NumGearSlots + i;
		const EGearSlot Slot = i == 0 ? EGearSlot::MainHand : EGearSlot::OffHand;
		SecondSet[i] = InEquipped.IsValidIndex(From) ? InEquipped[From] : FItemData();
		if (!SecondSet[i].IsEmpty() && !Dungeon::FitsSlot(SecondSet[i].Type, Slot))
		{
			SecondSet[i] = FItemData();
		}
		SecondSet[i].bUnbanked = false;
	}
	if (!SecondSet[0].IsEmpty() && Dungeon::WeaponProfile(SecondSet[0].Type).bTwoHanded && !SecondSet[1].IsEmpty())
	{
		SecondSet[1] = FItemData();   // malformed: a two-hander can't share a set with a shield
	}
	Pack = InPack;   // cell layout is preserved, gaps and all
	for (FItemData& Item : Pack)
	{
		Item.bUnbanked = false;
	}
	Bank = InBank;
	EnsureBankSize();
	RecalcStats();
	FitPackToCapacity();
	RefreshGearVisuals();
	Health = GetMaxHealth();
	Stamina = GetMaxStamina();
}

void ADungeonCharacter::OnEnterDungeon()
{
	bInTown = false;
	Keys.Reset();
	HaulGold = 0;
	HaulPieces = 0;
	FloorPieces = 0;
	Blessing = EBlessing::None;
	CloseMenu();
	AddMessage(TEXT("The stairwell twists shut behind you. The dungeon has changed again."), FLinearColor(0.7f, 0.85f, 1.f));
}

void ADungeonCharacter::OnNewFloor(int32 Floor)
{
	Keys.Reset();        // keys never leave their floor
	FloorPieces = 0;     // a tool left lying on the last floor can turn up again
	Blessing = EBlessing::None;
	if (Floor > 1)
	{
		Heal(GetMaxHealth() * 0.3f);
		Stamina = GetMaxStamina();
	}
	FString Theme;
	if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
	{
		Theme = GM->GetThemeName();
	}
	AddMessage(FString::Printf(TEXT("Floor %d: %s"), Floor, *Theme), FLinearColor(0.8f, 0.6f, 1.f));
}

void ADungeonCharacter::ArriveInTown(bool bDied, bool bFirstArrival)
{
	bInTown = true;
	bMapOpen = false;
	Keys.Reset();
	Blessing = EBlessing::None;
	HealPool = 0.f;
	for (float& Until : StatusUntil)
	{
		Until = 0.f;
	}
	CloseMenu();

	int32 HaulItems = 0;
	for (const FItemData& Item : Pack)
	{
		HaulItems += Item.bUnbanked ? 1 : 0;
	}

	if (bDied)
	{
		// Death costs you everything you found on this expedition (equipped gear is kept).
		for (FItemData& Item : Pack)
		{
			if (Item.bUnbanked)
			{
				Item = FItemData();
			}
		}
		const int32 LostGold = HaulGold;
		HaulGold = 0;
		const int32 LostPieces = DelveEnchanter::Count(HaulPieces);
		HaulPieces = 0;
		FloorPieces = 0;
		bDead = false;
		bStaggered = bRolling = bAttacking = false;
		GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		VisualRoot->SetRelativeRotation(FRotator::ZeroRotator);
		AddMessage(TEXT("You wake by the hearth of the Salted Lantern. Someone dragged you out."), FLinearColor(1.f, 0.75f, 0.5f));
		if (HaulItems > 0 || LostGold > 0)
		{
			AddMessage(FString::Printf(TEXT("The dungeon kept your haul: %d items and %d gold."), HaulItems, LostGold), FLinearColor(1.f, 0.4f, 0.4f));
		}
		if (LostPieces > 0)
		{
			AddMessage(LostPieces == 1 ? FString(TEXT("The enchanter's tool you carried is lost below. It may turn up again."))
				: FString::Printf(TEXT("The %d enchanter's tools you carried are lost below. They may turn up again."), LostPieces), FLinearColor(1.f, 0.4f, 0.4f));
		}
	}
	else if (!bFirstArrival)
	{
		for (FItemData& Item : Pack)
		{
			Item.bUnbanked = false;
		}
		AddMessage(FString::Printf(TEXT("Home to Lanternrest with %d items and %d gold."), HaulItems, HaulGold), FLinearColor(1.f, 0.85f, 0.4f));
		Gold += HaulGold;
		HaulGold = 0;
		if (HaulPieces != 0)
		{
			const bool bWasWhole = DelveEnchanter::IsComplete(BenchPieces);
			BenchPieces |= HaulPieces;
			HaulPieces = 0;
			AddMessage(DelveEnchanter::IsComplete(BenchPieces) && !bWasWhole
				? FString(TEXT("The last of the enchanter's tools is home, and the old bench wakes."))
				: FString::Printf(TEXT("The enchanter's bench has %d of its %d tools."), DelveEnchanter::Count(BenchPieces), DelveEnchanter::NumPieces),
				FLinearColor(0.75f, 0.6f, 1.f));
		}
		FloorPieces = 0;
	}
	else
	{
		AddMessage(TEXT("Welcome to Lanternrest. The Shifting Dungeon waits beyond the north gate."), FLinearColor(1.f, 0.9f, 0.6f));
	}

	Health = GetMaxHealth();
	Stamina = GetMaxStamina();
	TeleportTo(Dungeon::TownSpawn(), 0.f);
}

void ADungeonCharacter::SaveIfInTown()
{
	if (!bInTown)
	{
		return;
	}
	if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
	{
		GM->SaveProfile();
	}
}
