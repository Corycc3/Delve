#pragma once

#include "CoreMinimal.h"
#include "DungeonTypes.h"

/** Where a move lands. */
enum class EMoveShape : uint8
{
	Arc,    // a swing: everything within reach inside the half-angle (HalfArc, degrees)
	Line,   // a stab: everything along a straight line out to reach, HalfArc cm either side; pierces
	Spin,   // all the way round, out to reach
	Slam    // a circle of HalfArc cm around the point Reach cm in front of you
};

/**
 * One attack in a weapon's move set. Numbers are for a baseline weapon; the weapon's handling (speed,
 * reach, swing width, stamina and stagger) scales them when you use it (see Scaled).
 */
struct FWeaponMove
{
	const TCHAR* Name = TEXT("");
	float Duration = 0.55f;
	float ActiveStart = 0.16f;
	float ActiveEnd = 0.32f;
	float DamageMult = 1.f;       // per hit window, per target
	float StaggerDamage = 12.f;   // per hit window, per target
	float StaminaCost = 10.f;
	float Reach = 230.f;
	float HalfArc = 75.f;
	EMoveShape Shape = EMoveShape::Arc;
	int32 Hits = 1;               // the active window splits into this many separate hits
	float Lunge = 0.f;            // cm you travel forward
	float LungeStart = -1.f;      // when the travel starts (seconds; below zero: with the active window)
	float Knockback = 0.f;        // launch speed for foes light enough to shove
	float Pull = 0.f;             // drags light foes towards you instead
	bool bArmoured = false;       // heavy blows don't knock you off balance mid-move
	float Spin = 0.f;             // whole-body turns during the active window (look only)
	float Hop = 0.f;              // cm of hop while travelling (look only)
	FRotator StartPose = FRotator::ZeroRotator;   // weapon pivot at the end of the wind-up
	FRotator EndPose = FRotator::ZeroRotator;     // and at the end of the follow-through

	float GetLungeStart() const { return LungeStart >= 0.f ? LungeStart : ActiveStart; }
	bool IsStab() const { return Shape == EMoveShape::Line; }
};

struct FMoveSet
{
	TArray<FWeaponMove> Light;    // the combo, in order (2-4 moves)
	FWeaponMove Heavy;
};

namespace DelveMoves
{
	/** The move set for a weapon type (anything that isn't a weapon fights with fists). */
	const FMoveSet& ForWeapon(EItemType Type);

	/** A move as the weapon actually performs it: faster, longer, wider, costlier per its handling. */
	FWeaponMove Scaled(const FWeaponMove& Move, const FWeaponProfile& Weapon, float AttackSpeedMult, float StaggerMult);

	/**
	 * Whether a target lands in the move. Origin and Forward are yours (Forward unit length, flat),
	 * Target its centre, TargetRadius its size; Slack widens arcs a little (pots and crates).
	 */
	bool InShape(const FWeaponMove& Move, const FVector2D& Origin, const FVector2D& Forward, const FVector2D& Target, float TargetRadius, float Slack = 0.f);

	/** Which hit window a moment of the move falls in (INDEX_NONE outside the active window). */
	int32 HitWindow(const FWeaponMove& Move, float T);

	/** Damage multiplier per second and stamina per second over one run of the light combo (for balance checks). */
	float ComboDamagePerSecond(const FMoveSet& Set);
	float ComboStaminaPerSecond(const FMoveSet& Set);
}
