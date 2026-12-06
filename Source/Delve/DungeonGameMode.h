#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "TimerManager.h"
#include "DelveSettings.h"
#include "DelveSounds.h"
#include "DungeonTypes.h"
#include "DelveStairs.h"
#include "DungeonGameMode.generated.h"

class ADungeonGenerator;
class ADungeonEnemy;
class ADungeonCharacter;
class ADelveTown;
class ADirectionalLight;
class ASkyLight;
class AExponentialHeightFog;
class APostProcessVolume;
class UDelveAudio;
struct FRunStats;

/** A number that pops out of something when it takes damage. Drawn and aged by the HUD. */
struct FDamageNumber
{
	FVector Location = FVector::ZeroVector;
	FVector Drift = FVector::ZeroVector;
	FString Text;
	FLinearColor Color = FLinearColor::White;
	float Time = 0.f;
	float Scale = 1.f;
};

namespace Delve
{
	/** The run-stats of the expedition in progress, or null (in town, or no game mode). */
	FRunStats* ActiveRun(const UObject* WorldContext);
	/** Plays the secret jingle and counts the secret for the expedition summary. */
	void SecretFound(const UObject* WorldContext);
}

/** Everything that happened on one expedition, for the summary screen when it ends. */
struct FRunStats
{
	bool bActive = false;
	bool bDied = false;
	bool bNewRecord = false;      // went deeper than ever before
	int32 DeepestFloor = 0;
	int32 FloorsDescended = 0;
	int32 Kills = 0;
	int32 EliteKills = 0;
	TArray<FString> BossesSlain;
	float DamageDealt = 0.f;
	float DamageTaken = 0.f;
	float BiggestHit = 0.f;
	int32 Parries = 0;
	int32 Blocks = 0;
	int32 Dodges = 0;
	int32 DraughtsDrunk = 0;
	int32 ChestsOpened = 0;
	int32 SecretsFound = 0;
	int32 RoomsCleared = 0;
	float StartTime = 0.f;
	float Duration = 0.f;
	FString KilledBy;
	/** What you were carrying when it ended: banked if you made it home, lost if you fell. */
	TArray<FItemData> Haul;
	int32 HaulGold = 0;
	int32 Renown = 0;

	/** A score for bragging: depth, foes, bosses, secrets and loot. Halved if you fell. */
	int32 ComputeRenown() const;
	/** A few words describing how it went ("A bold descent"). */
	FString Verdict() const;
};

/** Totals across every expedition (saved with the profile). */
struct FLifetimeStats
{
	int32 Kills = 0;
	int32 Deaths = 0;
	int32 GoldBanked = 0;
	int32 BestRenown = 0;
	int32 SecretsFound = 0;
};

/**
 * Owns the overall loop: the town hub, expeditions into a freshly generated dungeon,
 * descending floor by floor, returning home (banking loot) or dying (losing it), and saving.
 */
UCLASS()
class DELVE_API ADungeonGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ADungeonGameMode();

	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	// Audio and settings
	UDelveAudio* GetAudio() const { return Audio; }
	const FDelveSettings& GetSettings() const { return Settings; }
	FDelveSettings& EditSettings() { return Settings; }
	/** Applies the settings (volumes, field of view) and saves them. */
	void SettingsChanged();
	/** Music for where the player is: town, dungeon, or a boss fight. */
	void UpdateMusic(bool bBossFight);

	// Flow
	void OnPlayerReady(ADungeonCharacter* Player);
	/** Leaves town for floor 1 (behind a fade, like every floor change). */
	void EnterDungeon();
	/** The transition fade: 0 clear, 1 black. Building a floor happens while it's black, so its hitch is never seen. */
	float GetFadeAlpha() const { return FadeAlpha; }
	const FString& GetFadeCaption() const { return FadeCaption; }
	bool IsFading() const { return FadeStep != EFadeStep::None; }
	void RequestAdvanceFloor();
	/** Takes one of the two stairways a slain boss leaves: the next floor gets that route's theme and boss. */
	void ChooseStairs(int32 Route);
	/** Where each stairway out of this floor leads (rolled when the floor is built). */
	const DelveStairs::FRoute& GetStairsRoute(int32 Route) const;
	void RequestReturnToTown();
	void HandlePlayerDeath();
	void RespawnAfterDeath();

	// State
	bool IsInTown() const { return bInTown; }
	int32 GetFloor() const { return Floor; }
	float GetFloorStartTime() const { return FloorStartTime; }
	ADungeonGenerator* GetGenerator() const;
	int32 GetThemeIndex() const { return ThemeIndex; }
	FString GetThemeName() const;
	int32 GetBossId() const { return BossId; }

	// Records
	int32 GetDeepestFloor() const { return DeepestFloor; }
	int32 GetExpeditions() const { return Expeditions; }
	int32 GetBossesDefeatedCount() const { return BossesDefeated.Num(); }
	void RecordBossKill(int32 InBossId);
	int32 GetDraughtCost() const { return 20 + 2 * DeepestFloor; }
	/** The wandering trader on this floor, if any: draughts left, and their price. */
	bool HasTrader() const { return bTraderHere; }
	int32 GetTraderStock() const { return TraderStock; }
	int32 GetTraderDraughtPrice() const;
	void TakeTraderDraught() { TraderStock = FMath::Max(0, TraderStock - 1); }
	/** The next floor of this expedition that gets a trader. */
	int32 GetNextTraderFloor() const { return NextTraderFloor; }
	/** Floors played (across expeditions) since you last searched a fallen delver's remains (see DelveRemains). */
	int32 GetFloorsSinceRemains() const { return FloorsSinceRemains; }
	/** You've searched a fallen delver's remains: the count starts again. */
	void NoteRemainsFound() { FloorsSinceRemains = 0; }

	/** Saves in the background, or (quitting) waits until it is on disk. */
	/** Saves your banked progress. bBackup also writes it to the next of the three backup slots. */
	void SaveProfile(bool bWaitForDisk = false, bool bBackup = false);

	/** Set by the boss while it is alive, for the HUD's boss bar. */
	TWeakObjectPtr<ADungeonEnemy> ActiveBoss;

	/** Floating damage numbers (and other little popups like "Parried!"). */
	void AddDamageNumber(const FVector& Location, float Amount, const FLinearColor& Color, float Scale = 1.f);
	void AddPopup(const FVector& Location, const FString& Text, const FLinearColor& Color, float Scale = 1.f);
	TArray<FDamageNumber> DamageNumbers;
	bool AreDamageNumbersEnabled() const;

	/** The expedition in progress (stats are only gathered while it's active). */
	FRunStats& Run() { return CurrentRun; }
	bool IsRunActive() const { return CurrentRun.bActive; }
	/** The expedition that just ended, shown on the summary screen. */
	const FRunStats& GetLastRun() const { return LastRun; }
	const FLifetimeStats& GetLifetime() const { return Lifetime; }
	/** Stat hooks used across the game. */
	void NoteDamageDealt(float Amount);
	void NoteKill(const ADungeonEnemy* Enemy);

	// Debug console hooks.
	void DebugJumpToFloor(int32 NewFloor);
	void DebugSetDeepest(int32 NewDeepest) { DeepestFloor = FMath::Max(1, NewDeepest); }
	void DebugSetFloorsSinceRemains(int32 Floors) { FloorsSinceRemains = FMath::Max(0, Floors); }

private:
	void SpawnWorld();
	void SetTownLighting(bool bTown);
	/** The sun or moon, sky, mist, grading and the town's lamps and folk, for the hour (in town only). */
	void UpdateDayNight();
	float NextDayNightUpdate = 0.f;
	void BuildFloor();
	void AdvanceFloor();
	void ReturnToTownSafe();
	void ReturnToTown(bool bDied);
	/** A boss you haven't met this expedition (and not AlsoAvoid), mostly one you've never beaten. */
	int32 PickBoss(int32 AlsoAvoid = INDEX_NONE) const;
	/** The one place a floor theme is rolled: any theme for ForFloor except those in Avoid (unless that leaves none). */
	int32 RollTheme(int32 ForFloor, std::initializer_list<int32> Avoid) const;
	/** Rolls where this floor's two stairways lead: two different themes, neither this floor's, and two fresh bosses. */
	void RollStairsRoutes();
	bool LoadProfile(ADungeonCharacter* Player);
	ADungeonCharacter* GetPlayer() const;

	UPROPERTY()
	TObjectPtr<ADungeonGenerator> Generator;

	UPROPERTY()
	TObjectPtr<ADelveTown> Town;

	UPROPERTY()
	TObjectPtr<UDelveAudio> Audio;

	FDelveSettings Settings;
	void LoadSettings();
	void SaveSettings();
	/** The hardware benchmark picked the graphics preset this launch (the player is told once they're in). */
	bool bBenchmarkedThisLaunch = false;
	/** Which backup slot is written next (kept in the save). */
	int32 NextBackup = 0;
	/** Set when the main save couldn't be read and a backup was used: when it was from (UTC ticks). */
	int64 RestoredBackupFrom = 0;

	UPROPERTY()
	TObjectPtr<ADirectionalLight> Sun;

	UPROPERTY()
	TObjectPtr<ASkyLight> Sky;

	/** Height fog: a dark haze in the dungeon (volumetric at High and Epic, so torches glow through it), light mist in town. */
	UPROPERTY()
	TObjectPtr<AExponentialHeightFog> Fog;

	/** Unbounded post-processing: bloom, vignette and a touch of contrast. */
	UPROPERTY()
	TObjectPtr<APostProcessVolume> PostFX;

	/** How many of the nearest lights may cast shadows (from the quality preset). */
	int32 ShadowLightBudget = 4;
	float NextShadowUpdate = 0.f;
	/** The music follows the fight (see UpdateMusicIntensity). */
	float NextMusicCheck = 0.f;
	float CombatHoldUntil = -100.f;
	void UpdateMusicIntensity();
	/** Gives shadows to the lights nearest the player and takes them from the rest. */
	void UpdateLightShadows();

	bool bInTown = true;
	bool bTransitionPending = false;

	// Floor changes: fade to black, do the work (spawning a floor takes a moment), hold a couple of
	// frames so that slow frame passes under black, then fade back in.
	enum class EFadeStep : uint8 { None, Out, Hold, In };
	EFadeStep FadeStep = EFadeStep::None;
	float FadeAlpha = 0.f;
	int32 FadeHoldFrames = 0;
	double LastFadeTime = 0.0;
	FString FadeCaption;
	TFunction<void()> FadeAction;
	void FadeThen(const FString& Caption, TFunction<void()> Action);
	void TickFade();
	void EnterDungeonNow();
	int32 Floor = 0;
	int32 NextTraderFloor = 4;
	int32 TraderStock = 0;
	bool bTraderHere = false;
	float FloorStartTime = -100.f;
	int32 ThemeIndex = 0;
	/** The next floor's theme, picked a floor ahead so its music can render in the background (-1: not yet). */
	int32 UpcomingTheme = -1;
	/** The next floor's boss, when the stairway you took chose one (-1: pick when the floor is built). */
	int32 UpcomingBoss = -1;
	DelveStairs::FRoute StairsRoutes[DelveStairs::NumRoutes];
	int32 BossId = 0;
	TSet<int32> BossesThisExpedition;
	TSet<int32> BossesDefeated;
	int32 DeepestFloor = 0;
	int32 Expeditions = 0;
	int32 FloorsSinceRemains = 0;
	FTimerHandle DeathTimer;

	FRunStats CurrentRun;
	FRunStats LastRun;
	FLifetimeStats Lifetime;
	int32 DeepestBeforeRun = 0;
	/** Wraps up the expedition's stats before the haul is banked or lost. */
	void FinishRun(bool bDied);
	/** Pushes the graphics settings to the engine (quality preset, frame cap, VSync, render scale) and the effects. */
	void ApplyGraphics();
};
