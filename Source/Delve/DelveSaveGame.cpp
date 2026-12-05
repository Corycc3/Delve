#include "DelveSaveGame.h"

// v3: jewellery properties, slot-based pack, and the bank. The slot name is now fixed: later format
// changes bump CurrentVersion and add an upgrade step instead, so saves are migrated rather than lost.
const FString UDelveSaveGame::SlotName = TEXT("DelveProfile_v3");

FString UDelveSaveGame::BackupSlot(int32 Index)
{
	return FString::Printf(TEXT("%s_Backup%d"), *SlotName, FMath::Clamp(Index, 0, NumBackups - 1) + 1);
}

int32 UDelveSaveGame::NewestBackup(const TArray<int64>& SavedAt)
{
	int32 Best = INDEX_NONE;
	for (int32 i = 0; i < SavedAt.Num(); ++i)
	{
		if (SavedAt[i] > 0 && (Best == INDEX_NONE || SavedAt[i] > SavedAt[Best]))
		{
			Best = i;
		}
	}
	return Best;
}

bool UDelveSaveGame::HasReadableGear() const
{
	return Equipped.Num() == Dungeon::NumGearSlots + SecondSetCells || Equipped.Num() == Dungeon::NumGearSlots;
}

bool UDelveSaveGame::UpgradeToCurrent()
{
	if (SaveVersion < 0)
	{
		return false;   // damaged
	}
	while (SaveVersion < CurrentVersion)
	{
		switch (SaveVersion)
		{
		case 0:
			// Unversioned DelveProfile_v3 saves have the same fields as version 1: nothing to change.
			break;
		case 1:
			// Version 2 adds the Enchanter's Bench (no tools yet) and a reroll count on items (none yet):
			// both read back as 0 from an older file, which is right.
			BenchPieces = 0;
			break;
		case 2:
			// Version 3 counts floors since you last found a fallen delver. An older profile starts counting now,
			// so remains can't turn up for the first 50 floors after the update.
			FloorsSinceRemains = 0;
			break;
		default:
			return false;   // no step written for this version: refuse rather than guess
		}
		++SaveVersion;
	}
	return true;
}
