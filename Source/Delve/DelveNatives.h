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
 * Pure rules, no engine, so the tests can check them. ADungeonEnemy applies them.
 */
enum class ENativeAbility : uint8
{
	None,
	SlagShell,
	Ambush,
	PrismWard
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

	/** Damage taken, as a multiple, for whatever this monster's ability is doing right now. */
	float DamageTakenMult(ENativeAbility Ability, bool bShellOn, bool bBuried, bool bWardUp);
}
