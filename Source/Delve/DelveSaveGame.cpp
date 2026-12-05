#include "DelveSaveGame.h"

// v3: jewellery properties, slot-based pack, and the bank.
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
