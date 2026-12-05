#pragma once

#include "CoreMinimal.h"

/**
 * Target lock-on: which foe to lock, which to switch to when the player flicks the mouse or the right
 * stick, where the camera should look, and when the lock lets go. Pure maths on positions and angles
 * (centimetres and degrees, Unreal axes), so the tests can check it; ADungeonCharacter does the wiring.
 */
namespace DelveLockOn
{
	/** How far away a foe can be when you lock it. */
	constexpr float LockRange = 1800.f;
	/** The lock lets go once the foe is this far away. */
	constexpr float BreakRange = 2400.f;
	/** Only foes within this many degrees of where the camera looks can be locked by the toggle. */
	constexpr float LockHalfAngle = 70.f;
	/** How quickly the camera turns onto the target (per second, exponential). */
	constexpr float CameraTurnRate = 9.f;
	/** The camera looks this far up the target from its feet (fraction of its height above the floor). */
	constexpr float AimHeight = 0.35f;
	/** Camera pitch limits while locked (a big foe up close shouldn't tip the camera into the floor). */
	constexpr float MinPitch = -40.f;
	constexpr float MaxPitch = 12.f;
	/** Mouse movement (degrees of look it would have turned) that switches target. */
	constexpr float MouseFlick = 7.f;
	/** Right stick: past this tilt switches target, and it must come back under ReArm before the next switch. */
	constexpr float StickFlick = 0.6f;
	constexpr float StickReArm = 0.3f;
	/** Mouse movement fades out this quickly, so slow drift never adds up to a switch. */
	constexpr float MouseDecayPerSecond = 6.f;

	struct FCandidate
	{
		FVector Location = FVector::ZeroVector;
		/** Ignored when false: dying, in another room, and so on. */
		bool bValid = true;
	};

	/** Signed yaw (degrees, -180 to 180) from the view's yaw to the point, seen from From. Positive is to the right. */
	float YawOffset(const FVector& From, float ViewYaw, const FVector& Point);

	/**
	 * The foe the toggle locks: in range, in front of the camera, and the one nearest the centre of the view,
	 * with nearer foes winning close calls. INDEX_NONE if there is none.
	 */
	int32 PickTarget(const FVector& From, float ViewYaw, const TArray<FCandidate>& Candidates);

	/**
	 * The foe to switch to: the nearest one round the view in Direction (+1 right, -1 left) from the current
	 * target, within lock range. Stays on Current if there is nobody that way.
	 */
	int32 SwitchTarget(const FVector& From, float ViewYaw, const TArray<FCandidate>& Candidates, int32 Current, int32 Direction);

	/** Whether the lock on a foe at this distance should let go. */
	inline bool ShouldBreak(const FVector& From, const FVector& Target) { return FVector::Dist2D(From, Target) > BreakRange; }

	/** The yaw and pitch that look from Eye at Target (pitch clamped to the lock limits). */
	FRotator AimAt(const FVector& Eye, const FVector& Target);

	/** Turns Current toward Desired by an exponential step (the short way round in yaw). Roll is zeroed. */
	FRotator TurnToward(const FRotator& Current, const FRotator& Desired, float DeltaSeconds);

	/** Turns mouse and stick movement into switch requests: -1 (left), +1 (right) or 0. */
	struct FFlick
	{
		float MouseAccum = 0.f;
		bool bStickArmed = true;

		/** MouseYaw is this frame's horizontal look in degrees; StickX the right stick's tilt (-1 to 1). */
		int32 Update(float MouseYaw, float StickX, float DeltaSeconds);
		void Reset() { MouseAccum = 0.f; bStickArmed = true; }
	};
}
