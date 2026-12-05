#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "DungeonTypes.h"
#include "DelveSaveGame.generated.h"

/** Everything that persists between sessions. Saved whenever you are safely in town. */
UCLASS()
class DELVE_API UDelveSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	static const FString SlotName;

	/** Backups: the last NumBackups profiles, one written each time you come home from an expedition
	 *  (and once per launch), in rotation. If the main save can't be read, the newest good one is used. */
	static constexpr int32 NumBackups = 3;
	static FString BackupSlot(int32 Index);
	/** The slot to write next, after Index. */
	static int32 NextBackupAfter(int32 Index) { return (FMath::Max(0, Index) + 1) % NumBackups; }
	/** Of the backups found (their save times, 0 = missing or unreadable), the newest; INDEX_NONE if none. */
	static int32 NewestBackup(const TArray<int64>& SavedAt);

	/** Gear cells after the worn slots: the second weapon set (main hand, off hand). */
	static constexpr int32 SecondSetCells = 2;
	/** Is the gear list one a profile can be loaded from? The worn slots then the second weapon set, or
	 *  (saves from before the second set) just the worn slots. */
	bool HasReadableGear() const;

	/** When this was written (UTC ticks), and which backup slot comes next. */
	UPROPERTY()
	int64 SavedAt = 0;

	UPROPERTY()
	int32 NextBackup = 0;

	UPROPERTY()
	int32 Gold = 0;

	UPROPERTY()
	int32 Draughts = 2;

	UPROPERTY()
	TArray<FItemData> Equipped;

	/** Pack cells in order, gaps included, so your arrangement is kept. */
	UPROPERTY()
	TArray<FItemData> Pack;

	/** Bank cells in order, gaps included. */
	UPROPERTY()
	TArray<FItemData> Bank;

	UPROPERTY()
	int32 DeepestFloor = 0;

	UPROPERTY()
	int32 Expeditions = 0;

	UPROPERTY()
	TArray<int32> BossesDefeated;

	// Lifetime records (shown on the expedition summary).
	UPROPERTY()
	int32 LifetimeKills = 0;

	UPROPERTY()
	int32 LifetimeDeaths = 0;

	UPROPERTY()
	int32 LifetimeGold = 0;

	UPROPERTY()
	int32 BestRenown = 0;

	UPROPERTY()
	int32 LifetimeSecrets = 0;
};
