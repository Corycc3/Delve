#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "DungeonTypes.h"
#include "EnemyCatalog.h"
#include "DelveElements.h"
#include "DelveNatives.h"
#include "DelveModels.h"
#include "DelveSounds.h"
#include "DungeonEnemy.generated.h"

class ADungeonRoom;
class ADungeonCharacter;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;

UENUM()
enum class EEnemyState : uint8
{
	Chase,      // moving into position
	Windup,     // telegraphing an attack (glows, raises weapon)
	Active,     // channelled attacks: charging, leaping, barrages, spirals
	Recover,    // vulnerable after an attack
	Staggered   // stunned: takes double damage
};

/** One player weapon hit, with whatever enchantment the weapon carries. */
struct FPlayerHit
{
	float Damage = 0.f;
	float StaggerDamage = 0.f;
	FVector FromLocation = FVector::ZeroVector;
	EEnchant Enchant = EEnchant::None;
	/** An extra status from jewellery's elemental damage (when it procs). */
	EEnchant ProcStatus = EEnchant::None;
	bool bHeavy = false;       // a heavy attack (bigger number)
	bool bCanChain = true;
};

/**
 * Every monster and boss is this one class, configured from an FEnemyDef. Attacks follow a
 * readable windup -> strike -> recover rhythm, enough stagger stuns them, and they can be
 * burned, chilled, poisoned and bled by enchanted weapons.
 */
UCLASS()
class DELVE_API ADungeonEnemy : public ACharacter
{
	GENERATED_BODY()

public:
	ADungeonEnemy();

	virtual void Tick(float DeltaSeconds) override;

	void InitEnemy(const FEnemyDef& InDef, float InPower, ADungeonRoom* InRoom, bool bInElite);

	/** Returns the damage actually dealt (after multipliers). */
	float ReceiveHit(const FPlayerHit& Hit);

	/** Stun the enemy (a parry gives a longer stun). */
	void Stagger(bool bFromParry);

	/** Remove without loot (used when a boss dies and its minions crumble). */
	void Dismiss();
	/** Debug console: dies on the spot, dropping its loot. */
	void DebugKill() { if (!bDead) { Die(true); } }
	/** Pre-builds this monster's model at normal and champion size, so its first spawn doesn't hitch. */
	static void PrewarmModel(const FEnemyDef& Def);

	bool IsBoss() const { return Def.BossId != INDEX_NONE; }
	bool IsDying() const { return bDead; }
	/** The room it belongs to (null for one spawned outside any room). */
	ADungeonRoom* GetRoom() const;
	/** Fights up close as part of a pack (spreads round the player as it closes in). */
	bool IsPackFighter() const;
	// Debug views: the route it's following, and where it's heading in the pack.
	const TArray<FVector>& GetPathPoints() const { return PathPoints; }
	int32 GetPathIndex() const { return PathIndex; }
	const FVector& GetDebugSlot() const { return DebugSlot; }
	bool IsStaggered() const { return State == EEnemyState::Staggered; }
	bool IsUndead() const { return Def.bUndead; }
	bool IsElite() const { return bElite; }
	bool IsMinion() const { return bMinion; }
	void SetMinion(bool bIn) { bMinion = bIn; }
	/** Spawned by a secret (mimic, rune ambush, trial) after the room was already cleared. */
	bool IsSecretFight() const { return bSecretFight; }
	/** What the player's weapon sounds like hitting this (flesh, bone/stone/wood, metal, goo). */
	ESfx GetHitSound() const;
	/** This monster's voice. */
	ESfx GetVoice() const;
	void SetSecretFight(bool bIn) { bSecretFight = bIn; }
	const FEnemyDef& GetDef() const { return Def; }
	float GetPower() const { return Power; }
	float GetHealthPct() const { return MaxHealth > 0.f ? Health / MaxHealth : 0.f; }
	float GetStaggerPct() const { return StaggerThreshold > 0.f ? StaggerMeter / StaggerThreshold : 0.f; }
	float GetRadius() const;
	float GetHalfHeight() const;
	FString GetDisplayName() const;
	/** Bits: 1 burning, 2 chilled, 4 poisoned, 8 bleeding, 16 wet, 32 frozen. */
	uint8 GetStatusMask() const;
	/** Soaked: a flooded floor, a slimy or boggy body, or steam. */
	bool IsWet() const;
	bool IsFrozen() const;
	/** Light enough for blows to shove or haul around. */
	bool CanBeShoved() const { return !IsBoss() && !Def.bHeavy && Def.Radius < 60.f; }
	/** What it is carrying, for element reactions. */
	DelveElements::FTargetState GetElementState() const;
	void MakeWet(float Seconds);
	/** Frozen solid: helpless (and taking double damage) until it thaws or shatters. */
	void Freeze(float Seconds);
	/** A Rime Lurker still waiting under the floor. */
	bool IsBuried() const { return bBuried; }
	/** A Slagback's slag shell is on (it takes half damage). */
	bool IsShellOn() const;
	/** A Prism Warden's ward is up (blows on it are thrown back as shards). */
	bool IsWardUp() const;
	/** A Gloam Stalker is solid (in the light, or burning); always true for everything else. */
	bool IsSolid() const { return Def.Native != ENativeAbility::Gloam || bSolid; }
	/** A Stonewatch is being looked at, and holds still. */
	bool IsWatched() const { return bWatched; }
	/** A Vein Leech is clinging to the player. */
	bool IsLatched() const { return bLatched; }
	/** The Arc Sentry this one is linked to, if any. */
	ADungeonEnemy* GetArcPartner() const { return ArcPartner.Get(); }

private:
	void ApplyCombo(EElementCombo Combo, bool bShatter, float HitDamage, float FlareDamage);
	void UpdateMovement(ADungeonCharacter* Player, const FVector& Dir, float Distance, float Now);
	/**
	 * The way to walk to reach Goal: straight at it when nothing's in the way, otherwise along a route
	 * round the room's pillars and props (and its corners, once rooms take other shapes).
	 */
	FVector SteerTowards(const FVector& Goal, float Now);
	/** Dir, or if that walks into something within a step, the best clear direction close to it. */
	FVector AvoidWalls(const FVector& Dir) const;
	/** bCanReach: the player is within reach by height (off a balcony or down in a pit, only shots and leaps will do). */
	bool TryChooseAttack(float SurfaceDistance, float Now, bool bCanReach = true);
	void BeginAttack(int32 AttackIndex, float Now);
	void ExecuteAttack(ADungeonCharacter* Player, float Now);
	void UpdateActive(ADungeonCharacter* Player, float DeltaSeconds, float Now);
	void FinishAttack(float Now);
	/** True if the blow landed. */
	bool HitPlayerInRadius(ADungeonCharacter* Player, float Radius, float HalfAngle, float DamageMult);
public:
	/** Could a blow reach the player, by height (Dungeon::WithinReachHeight)? */
	bool CanReachByHeight(const ADungeonCharacter* Player) const;
private:
	void FaceTowards(const FVector& Dir, float DeltaSeconds, float DegreesPerSecond);
	void FireProjectile(const FVector& Direction, float Speed, float DamageMult);
	/** Every enemy shot goes through here: level at chest height, owned by this monster. */
	void SpawnShot(const FVector& Direction, float Speed, float Damage, const FLinearColor& Color, bool bArrow, EElement Element);
	void FireRing(int32 Count, float Speed, float AngleOffset, float DamageMult);
	void UpdateStatuses(float DeltaSeconds, float Now);
	void UpdateVisuals(float Now);
	void BuildBody();
	float AttackDamage(float Mult) const;
	float SpeedFactor() const;
	void Die(bool bGiveLoot);

	/** Everything visible hangs off this so hits can squash and shove the whole body. */
	UPROPERTY(VisibleAnywhere, Category = "Dungeon")
	TObjectPtr<USceneComponent> VisualRoot;

	UPROPERTY(VisibleAnywhere, Category = "Dungeon")
	TObjectPtr<USceneComponent> WeaponPivot;

	/** The monster's body and weapon, built from the model library. */
	UPROPERTY()
	FDelveRig Rig;

	UPROPERTY()
	FDelveRig WeaponRig;

	void AnimateRig(float Now, float WeaponPitch, float Alpha);
	/** The death animation (topple, splat, fall from the air, fade away), then the actor goes. */
	void UpdateDeath(float Now);
	void SpawnGore(const FVector& Where, const FVector& Direction, int32 Count, float Size) const;

	int32 ModelId = 0;
	FVector ModelScale = FVector(1.f);
	float WalkPhase = 0.f;
	/** Animation detail: far monsters pose every other frame, on frame parity AnimFrameSlot. */
	float SkippedAnimTime = 0.f;
	uint64 AnimFrameSlot = 0;
	float LastHitTime = -10.f;
	float LastStrikeTime = -10.f;
	float DeathTime = 0.f;
	float DeathFallSign = 1.f;
	float NextDeathGore = 0.f;
	float DotAccumulated = 0.f;
	float NextDotNumber = 0.f;
	FVector LastHitDirection = FVector::ForwardVector;

	FEnemyDef Def;
	TWeakObjectPtr<ADungeonRoom> Room;
	EEnemyState State = EEnemyState::Chase;
	FEnemyAttack CurrentAttack;
	FVector LockedDirection = FVector::ForwardVector;

	// The current route (world waypoints) and when it was planned.
	TArray<FVector> PathPoints;
	int32 PathIndex = 0;
	FVector PathGoal = FVector::ZeroVector;
	float NextRepath = 0.f;
	FVector DebugSlot = FVector::ZeroVector;

	// ---- Wind-up marks on the floor (see DelveTelegraph) ----------------------------------
	void ShowTelegraph();
	void UpdateTelegraph(const class ADungeonCharacter* Player, float Now);
	void HideTelegraph();
	UPROPERTY()
	TObjectPtr<class UProceduralMeshComponent> TeleOutline;
	UPROPERTY()
	TObjectPtr<class UProceduralMeshComponent> TeleFill;
	bool bTeleGrowAlong = false;
	bool bTeleOnPlayer = false;
	/** Rolled before the wind-up, so the marks show exactly where the ring will fly and summons will stand. */
	float RolledRingOffset = 0.f;
	TArray<float> RolledSpawnAngles;

	float Power = 1.f;
	float Health = 30.f;
	float MaxHealth = 30.f;
	float StaggerMeter = 0.f;
	float StaggerThreshold = 20.f;
	float SizeScale = 1.f;

	float StateStart = 0.f;
	float StateEnd = 0.f;
	float NextAttackTime = 0.f;
	float NextPulseTime = 0.f;
	float NextStrafeSwitch = 0.f;
	float NextHopTime = 0.f;
	float FlashUntil = 0.f;
	float StrafeSign = 1.f;
	float Phase = 0.f;
	float SpiralAngle = 0.f;
	int32 PulsesFired = 0;
	bool bActiveHitDone = false;

	// Statuses inflicted by the player's enchanted weapon.
	float BurnUntil = 0.f;
	float BurnDps = 0.f;
	float ChillUntil = 0.f;
	float PoisonUntil = 0.f;
	float PoisonDpsPerStack = 0.f;
	int32 PoisonStacks = 0;
	float BleedUntil = 0.f;
	float BleedDpsPerStack = 0.f;
	int32 BleedStacks = 0;
	float WetUntil = 0.f;
	float FrozenUntil = 0.f;
	float FreezeAgainAt = 0.f;

	// ---- Native abilities (see DelveNatives) ----------------------------------------------
	/** Shell, ward and burial: sounds, visibility and timing, every frame. */
	void UpdateNative(float Now);
	DelveNatives::EWardPhase WardPhase(float Now) const;
	void CrackShell(float Now);
	/** Gets up out of the ice, with a leap when the player is in reach of one. Distance < 0: unknown. */
	void WakeFromAmbush(float Now, float SurfaceDistance);
	/** Shards thrown back at whoever struck the ward. */
	void ReflectShards(const FVector& Towards, float Now);
	/** Monsters of this room that are up and fighting (not this one, not dying, not buried). */
	int32 CountOthersAwake() const;
	/** Arc Sentries: finds a partner, draws the arc and shocks whoever crosses it. */
	void UpdateArc(ADungeonCharacter* Player, float Now);
	/** Gloam Stalkers: whether it stands in any light of its room (checked a few times a second). */
	void UpdateGloam(float Now);
	/** Stonewatch: whether the player's camera is on it. */
	bool CheckWatched(const ADungeonCharacter* Player) const;
	/** Vein Leech: latches on after a hit; drinks; comes off when rolled off. */
	void TryLatch(ADungeonCharacter* Player, float Now);
	void UpdateLatch(ADungeonCharacter* Player, float DeltaSeconds, float Now);
	void LetGo(ADungeonCharacter* Player, float Now, bool bThrown);
	/** Echo: notes where the player is; blinks to where they were after being struck. */
	void UpdateEcho(ADungeonCharacter* Player, float Now);
	TWeakObjectPtr<ADungeonEnemy> ArcPartner;
	float NextArcPairing = 0.f;
	float NextArcShock = 0.f;
	float NextArcDraw = 0.f;
	float NextLightCheck = 0.f;
	float LatchedAt = 0.f;
	float NextEchoSample = 0.f;
	float LastBlink = -10.f;
	float BlinkAt = -1.f;
	FVector BlinkTo = FVector::ZeroVector;
	TArray<FVector> EchoRing;
	int32 EchoNext = 0;
	int32 EchoCount = 0;
	bool bSolid = true;
	bool bSolidShown = true;
	bool bWatched = false;
	bool bLatched = false;
	float ShellBackAt = 0.f;
	float WardClockStart = 0.f;
	float NextReflectTime = 0.f;
	float BuriedSince = 0.f;
	float WokeAt = -10.f;
	float NextAwakeCount = 0.f;
	int32 CachedOthersAwake = 1;
	DelveNatives::EWardPhase LastWardPhase = DelveNatives::EWardPhase::Down;
	bool bBuried = false;
	bool bShellShown = true;
	bool bWardShown = true;

	bool bElite = false;
	bool bMinion = false;
	bool bSecretFight = false;
	bool bDead = false;
};
