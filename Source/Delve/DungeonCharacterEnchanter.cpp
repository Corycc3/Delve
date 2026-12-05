// The player character: the Enchanter's Bench (its eight tools, and its two services).
#include "DungeonCharacter.h"
#include "DungeonCharacterShared.h"
#include "DelveEnchanter.h"
#include "DelveAudio.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace
{
	const FLinearColor BenchViolet(0.75f, 0.6f, 1.f);
}

// ---------------------------------------------------------------------------------------------
// The tools

void ADungeonCharacter::NoteFloorPiece(int32 Piece)
{
	if (Piece >= 0 && Piece < DelveEnchanter::NumPieces)
	{
		FloorPieces |= 1 << Piece;
	}
}

bool ADungeonCharacter::CollectBenchPiece(int32 Piece)
{
	if (Piece < 0 || Piece >= DelveEnchanter::NumPieces || bDead)
	{
		return false;
	}
	FloorPieces &= ~(1 << Piece);
	if (DelveEnchanter::Has(BenchPieces | HaulPieces, Piece))
	{
		return true;   // (can't happen: drops skip pieces you have) take it off the floor all the same
	}
	if (bInTown)
	{
		BenchPieces |= 1 << Piece;
	}
	else
	{
		HaulPieces |= 1 << Piece;
	}
	const int32 Have = DelveEnchanter::Count(BenchPieces | HaulPieces);
	AddMessage(FString::Printf(TEXT("The %s, one of the enchanter's lost tools (%d of %d)"), *DelveEnchanter::PieceName(Piece), Have, DelveEnchanter::NumPieces), BenchViolet);
	Delve::Sfx(this, ESfx::SecretFound, GetActorLocation());
	return true;
}

// ---------------------------------------------------------------------------------------------
// The bench screen

int32 ADungeonCharacter::ForgeCursorCell() const
{
	switch (InvPanel)
	{
	case 0:  return Dungeon::EquipGridSlot(InvEquipCell);
	case 1:  return InvPackIndex;
	default: return MenuCell;
	}
}

const FItemData* ADungeonCharacter::ItemInCell(int32 Panel, int32 Cell) const
{
	const TArray<FItemData>* Items = Panel == 0 ? &Equipped : Panel == 1 ? &Pack : Panel == 2 ? &SecondSet : nullptr;
	return Items && Items->IsValidIndex(Cell) && !(*Items)[Cell].IsEmpty() ? &(*Items)[Cell] : nullptr;
}

FItemData* ADungeonCharacter::ItemInCell(int32 Panel, int32 Cell)
{
	return const_cast<FItemData*>(static_cast<const ADungeonCharacter*>(this)->ItemInCell(Panel, Cell));
}

void ADungeonCharacter::WornGearChanged()
{
	RecalcStats();
	FitPackToCapacity();
	RefreshGearVisuals();
	Health = FMath::Min(Health, GetMaxHealth());
	Stamina = FMath::Min(Stamina, GetMaxStamina());
}

const FItemData* ADungeonCharacter::GetBenchDonor() const
{
	return ItemInCell(BenchDonorPanel, BenchDonorCell);
}

bool ADungeonCharacter::BenchReroll(int32 Panel, int32 Cell, int32 Line)
{
	FItemData* Item = ItemInCell(Panel, Cell);
	if (!Item || !DelveEnchanter::CanReroll(*Item, Line))
	{
		AddMessage(TEXT("Only rings, necklaces and bracelets carry properties to reroll."), FLinearColor(0.9f, 0.7f, 0.5f));
		Delve::UiSfx(this, ESfx::UiError);
		return false;
	}
	const int32 Cost = DelveEnchanter::RerollCost(*Item);
	if (!SpendGold(Cost))
	{
		AddMessage(TEXT("Not enough gold."), FLinearColor(1.f, 0.5f, 0.4f));
		Delve::UiSfx(this, ESfx::UiError);
		return false;
	}
	if (!Dungeon::RerollProperty(*Item, Line))
	{
		ReceiveSaleGold(Cost);   // nothing it could become (can't happen with today's table): give the gold back
		Delve::UiSfx(this, ESfx::UiError);
		return false;
	}
	++Item->Rerolls;
	if (Panel == 0)
	{
		WornGearChanged();
	}
	AddMessage(FString::Printf(TEXT("The runes shift: %s"), *Dungeon::PropertyText(Item->Properties[Line], Item->Level)), BenchViolet);
	Delve::UiSfx(this, ESfx::ShrineBless, 0.5f);
	SaveIfInTown();
	return true;
}

bool ADungeonCharacter::BenchChooseDonor(int32 Panel, int32 Cell)
{
	const FItemData* Item = ItemInCell(Panel, Cell);
	if (!Item || Item->Enchant == EEnchant::None)
	{
		AddMessage(TEXT("Pick an enchanted item to take the enchantment from."), FLinearColor(0.9f, 0.7f, 0.5f));
		Delve::UiSfx(this, ESfx::UiError);
		return false;
	}
	BenchDonorPanel = Panel;
	BenchDonorCell = Cell;
	Delve::UiSfx(this, ESfx::UiConfirm);
	return true;
}

DelveEnchanter::EMoveCheck ADungeonCharacter::CheckBenchMove(int32 Panel, int32 Cell) const
{
	const FItemData* From = GetBenchDonor();
	const FItemData* To = ItemInCell(Panel, Cell);
	return DelveEnchanter::CheckMove(From ? *From : FItemData(), To ? *To : FItemData(), Panel == BenchDonorPanel && Cell == BenchDonorCell);
}

bool ADungeonCharacter::BenchBind(int32 Panel, int32 Cell)
{
	const DelveEnchanter::EMoveCheck Check = CheckBenchMove(Panel, Cell);
	if (Check != DelveEnchanter::EMoveCheck::Ok)
	{
		AddMessage(DelveEnchanter::MoveCheckText(Check), FLinearColor(0.9f, 0.7f, 0.5f));
		Delve::UiSfx(this, ESfx::UiError);
		return false;
	}
	FItemData* From = ItemInCell(BenchDonorPanel, BenchDonorCell);
	FItemData* To = ItemInCell(Panel, Cell);
	const int32 Cost = DelveEnchanter::MoveCost(*From, *To);
	if (!SpendGold(Cost))
	{
		AddMessage(TEXT("Not enough gold."), FLinearColor(1.f, 0.5f, 0.4f));
		Delve::UiSfx(this, ESfx::UiError);
		return false;
	}
	const FString FromName = Dungeon::ItemName(*From);
	To->Enchant = From->Enchant;
	const FString ToName = Dungeon::ItemName(*To);
	const FLinearColor Colour = DelveHero::ItemColor(*To);
	*From = FItemData();   // the source crumbles to dust
	const bool bWorn = Panel == 0 || BenchDonorPanel == 0;
	BenchDonorPanel = BenchDonorCell = INDEX_NONE;
	if (bWorn)
	{
		WornGearChanged();
	}
	AddMessage(FString::Printf(TEXT("The %s crumbles to dust. Its power settles into the %s."), *FromName, *ToName), Colour);
	Delve::UiSfx(this, ESfx::ShrineBless, 0.7f);
	SaveIfInTown();
	return true;
}

void ADungeonCharacter::HandleBenchInput(APlayerController* PC)
{
	if (MenuPressed(PC, EMenuInput::Back))
	{
		if (BenchDonorPanel != INDEX_NONE)
		{
			BenchDonorPanel = BenchDonorCell = INDEX_NONE;   // put the enchantment back
			Delve::UiSfx(this, ESfx::UiBack);
			return;
		}
		CloseMenu();
		return;
	}
	const int32 Before = InvPanel * 1000 + ForgeCursorCell();
	if (MenuPressed(PC, EMenuInput::Up))    MoveForgeCursor(0, -1);
	if (MenuPressed(PC, EMenuInput::Down))  MoveForgeCursor(0, 1);
	if (MenuPressed(PC, EMenuInput::Left))  MoveForgeCursor(-1, 0);
	if (MenuPressed(PC, EMenuInput::Right)) MoveForgeCursor(1, 0);
	if (InvPanel * 1000 + ForgeCursorCell() != Before)
	{
		BenchLine = 0;   // a new item: start from its first line
	}
	if (MenuPressed(PC, EMenuInput::Sort))
	{
		BenchMode = 1 - BenchMode;
		BenchDonorPanel = BenchDonorCell = INDEX_NONE;
		Delve::UiSfx(this, ESfx::UiMove);
	}
	if (MenuPressed(PC, EMenuInput::Grab) && BenchMode == 0)
	{
		const FItemData* Item = GetBenchSelection();
		const int32 Lines = Item ? Item->Properties.Num() : 0;
		BenchLine = Lines > 0 ? (BenchLine + 1) % Lines : 0;
		Delve::UiSfx(this, ESfx::UiMove);
	}
	if (MenuPressed(PC, EMenuInput::Confirm))
	{
		if (BenchMode == 0)
		{
			BenchReroll(InvPanel, ForgeCursorCell(), BenchLine);
		}
		else if (BenchDonorPanel == INDEX_NONE)
		{
			BenchChooseDonor(InvPanel, ForgeCursorCell());
		}
		else
		{
			BenchBind(InvPanel, ForgeCursorCell());
		}
	}
}
