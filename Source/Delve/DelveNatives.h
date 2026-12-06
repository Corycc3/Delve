#pragma once

#include "CoreMinimal.h"
#include "DungeonTypes.h"

/**
 * Native monsters: three floors each have a monster of their own with a rule nothing else has, so the
 * floor plays differently and doesn't just look different.
 *
 *   Slag Shell   Slagback (Ember Forge). A crust of cooled slag halves the damage it takes. A heavy attack,
 *                any frost (weapon or jewellery proc) or a stagger cracks it off, showing the molten hide;
 *                it grows back a few seconds later.
 *   Ambush       Rime Lurker (Frost Hollows). Waits buried with only its ice showing. Wakes when you come
 *                close, when it's hit, or once nothing else in the room is awake (so a room can't stall),
 *                and opens with a leap. Hitting one before it wakes deals extra damage.
 *   Prism Ward   Prism Warden (Crystal Grotto). Every few seconds, after a clear tell, it raises a ward of
 *                crystal panels. Blows on the ward barely hurt it and throw a fan of shards back at you.
 *
 * The deep themes have one each too:
 *
 *   Arc Link     Arc Sentry (Engine Halls). Sentries pair up, each with the nearest free one in the room, and
 *                a crackling arc joins each pair. Walking through it shocks you (lightning; worse when wet).
 *                Kill either one and the arc goes out. Too far apart, or one frozen, and it breaks.
 *   Gloam        Gloam Stalker (the Gloam). Out of the light it's only a pair of eyes and blows pass through
 *                it. In the reach of a torch, brazier or candles, or while it burns, it's solid.
 *   Stonewatch   Stonewatch (Petrified Court). A statue that moves only while you aren't looking at it: on
 *                screen or locked on, it holds still, wind-ups and all.
 *   Latch        Vein Leech (Heartstone Deep). When it lands a hit it latches on and drinks, healing itself,
 *                until you roll; then it's thrown off, dazed. One at a time.
 *   Echo         Echo (Unmade Deep). When struck, it marks where you stood a few seconds ago and blinks
 *                there a moment later.
 *
 * Pure rules, no engine, so the tests can check them. ADungeonEnemy applies them.
 */
enum class ENativeAbility : uint8
{
	None,
	SlagShell,
	Ambush,
	PrismWard,
	ArcLink,
	Gloam,
	Stonewatch,
	Latch,
	Echo
};

namespace DelveNatives
{
	/** One line for notes and the debug console. */
	const TCHAR* Describe(ENativeAbility Ability);

	// ---- Slag Shell -------------------------------------------------------------------------------
	constexpr float ShellDamageMult = 0.5f;     // damage taken while the shell is on
	constexpr float ShellRegrowSeconds = 6.f;   // from cracking to whole again

	/** Whether this hit cracks the shell: heavy blows, any frost on it (thermal shock), or a stagger. */
	bool CracksShell(bool bHeavy, EEnchant Enchant, EEnchant ProcStatus, bool bStaggered);

	// ---- Ambush -----------------------------------------------------------------------------------
	constexpr float AmbushWakeRadius = 500.f;   // surface distance from the player
	constexpr float AmbushBonus = 1.5f;         // damage taken while still buried
	constexpr float AmbushMaxSeconds = 40.f;    // never stays buried longer than this, whatever happens
	constexpr float AmbushSink = 0.75f;         // how far the body sits under the floor, as a share of its height

	/** Whether a buried lurker gets up now. */
	bool ShouldWake(float SurfaceDistance, bool bWasHit, int32 OthersAwake, float SecondsBuried);

	// ---- Prism Ward -------------------------------------------------------------------------------
	constexpr float WardEvery = 7.f;            // seconds from one ward to the next
	constexpr float WardTell = 0.7f;            // the warning before it goes up
	constexpr float WardSeconds = 2.5f;         // how long it stays up
	constexpr float WardDamageMult = 0.2f;      // damage the warden still takes through it
	constexpr int32 ReflectShards = 3;          // shards thrown back per blow
	constexpr float ReflectSpread = 12.f;       // degrees between them
	constexpr float ReflectDamageMult = 0.7f;   // each shard, as a share of the warden's normal hit
	constexpr float ReflectSpeed = 1100.f;
	constexpr float ReflectCooldown = 0.35f;    // a flurry of blows doesn't fill the room with shards

	enum class EWardPhase : uint8 { Down, Tell, Up };

	/** Where the warden is in its ward cycle, Seconds after its first ward was due (negative: not yet). */
	EWardPhase WardPhaseAt(float Seconds);

	// ---- Arc Link ---------------------------------------------------------------------------------
	constexpr float ArcReach = 32.f;            // how close to the arc's line counts as touching it (plus the body's radius)
	constexpr float ArcMaxLength = 1500.f;      // farther apart than this and the arc can't hold
	constexpr float ArcDamageMult = 0.8f;       // a shock, as a share of a sentry's normal hit
	constexpr float ArcShockCooldown = 0.9f;    // between shocks from the same arc

	/** Who each sentry is linked to: pairs of nearest free sentries, closest pairs first (INDEX_NONE: alone). */
	TArray<int32> PairUp(const TArray<FVector>& Positions);
	/** How far P is from the segment A-B, on the floor plan. */
	float DistanceToArc(const FVector& P, const FVector& A, const FVector& B);
	/** Whether the arc between A and B holds, and whether something of radius Radius at P is touching it. */
	bool ArcHolds(const FVector& A, const FVector& B);
	bool TouchesArc(const FVector& P, float Radius, const FVector& A, const FVector& B);
	/**
	 * Turns a wave's picks into pairs of sentries: an odd one out gets a partner (one of the others becomes a
	 * sentry), or, if every pick is a sentry, the last becomes Fallback. Picks are monster ids.
	 */
	void PairSentries(TArray<int32>& Picks, int32 SentryId, int32 FallbackId);

	// ---- Gloam ------------------------------------------------------------------------------------
	constexpr float GloamLightReach = 420.f;    // from a torch, brazier or candles: this close and it's solid
	constexpr float GloamDarkMult = 0.f;        // blows in the dark pass through it

	/** Whether a spot is within reach of any light. */
	bool IsLit(const FVector& Where, const TArray<FVector>& Lights, float Reach = GloamLightReach);
	/** Solid (can be hurt) when lit or on fire. */
	bool IsSolid(bool bLit, bool bBurning);

	// ---- Stonewatch -------------------------------------------------------------------------------
	constexpr float WatchHalfAngle = 50.f;      // degrees off the camera's line of sight: wider than the screen's half-width

	/** Whether the camera is looking at Target (within the cone), or the player is locked on to it. */
	bool IsWatched(const FVector& CameraLocation, const FVector& CameraForward, const FVector& Target, bool bLockedOn);

	// ---- Latch ------------------------------------------------------------------------------------
	constexpr float LatchDrainMult = 0.45f;     // health drunk per second, as a share of the leech's normal hit
	constexpr float LatchHealShare = 1.f;       // of what it drinks, how much heals it
	constexpr float LatchMaxSeconds = 10.f;     // it lets go by itself after this
	constexpr float ThrownOffStagger = 1.4f;    // seconds dazed after being rolled off
	constexpr float ThrownOffDistance = 180.f;  // where it lands, behind you

	/** Whether a leech that just hit latches on (one at a time). */
	bool CanLatch(bool bAnotherLatched, bool bPlayerRolling);
	/** Health drained over DeltaSeconds by a leech whose normal hit is HitDamage. */
	float LatchDrain(float HitDamage, float DeltaSeconds);
	/** Whether a latched leech comes off now. */
	bool ShouldLetGo(bool bPlayerRolling, float SecondsOn, bool bStaggeredOrFrozen, bool bPlayerDead);

	// ---- Echo -------------------------------------------------------------------------------------
	constexpr float EchoDelay = 3.f;            // it blinks to where you stood this long ago
	constexpr float EchoTell = 0.45f;           // the mark shows this long before it arrives
	constexpr float EchoCooldown = 2.5f;        // between blinks
	constexpr float EchoSampleEvery = 0.1f;     // how often it notes where you are
	constexpr int32 EchoSamples = 40;           // four seconds of them

	/** Notes a position in a ring of samples (Next is where the next one goes). */
	void RecordPosition(TArray<FVector>& Ring, int32& Next, int32& Count, const FVector& Where);
	/** Where you were SecondsAgo, from the ring (the oldest if there isn't enough history). False if empty. */
	bool PastPosition(const TArray<FVector>& Ring, int32 Next, int32 Count, float SecondsAgo, FVector& Out);
	/** Whether a struck Echo blinks now. */
	bool ShouldBlink(float Now, float LastBlink, bool bDying);

	/** Damage taken, as a multiple, for whatever this monster's ability is doing right now. */
	float DamageTakenMult(ENativeAbility Ability, bool bShellOn, bool bBuried, bool bWardUp, bool bSolid = true);
}
