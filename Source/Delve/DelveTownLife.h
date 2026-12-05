#pragma once

#include "CoreMinimal.h"

/**
 * Small life about Lanternrest: hens scratching in the gardens (scattering if you walk at them), a cat on a
 * windowsill watching you go by, birds on the roof ridges that take off as you come near and come back
 * later, and smoke curling up from the chimneys. Plain logic, no engine objects: ADelveTown steps it and
 * poses the little models from it.
 */
namespace DelveTownLife
{
	struct FHen
	{
		FVector2D Home = FVector2D(0.0, 0.0);   // the middle of her patch
		float Radius = 150.f;                   // how far from it she wanders
		FVector2D Pos = FVector2D(0.0, 0.0);
		float Yaw = 0.f;
		FVector2D Target = FVector2D(0.0, 0.0);
		bool bWalking = false;
		bool bFleeing = false;
		float Timer = 0.f;
		/** 0 upright .. 1 head down at the ground. */
		float Peck = 0.f;
		float Phase = 0.f;
	};

	enum class EBirdState : uint8 { Perched, Flying, Away, Landing };
	struct FBird
	{
		FVector Perch = FVector::ZeroVector;
		float PerchYaw = 0.f;
		FVector Pos = FVector::ZeroVector;
		float Yaw = 0.f;
		EBirdState State = EBirdState::Perched;
		float Timer = 0.f;
		FVector FlyDir = FVector(1.0, 0.0, 0.0);
		/** Wingbeat (degrees), 0 folded. */
		float Wing = 0.f;
		float Phase = 0.f;
	};

	struct FCat
	{
		FVector Sill = FVector::ZeroVector;
		float Yaw = 0.f;           // which way it sits facing
		float HeadYaw = 0.f;       // relative to its body
		float HeadPitch = 0.f;
		float Tail = 0.f;          // tail swish (degrees)
		bool bDozing = false;
		float Idle = 0.f;          // seconds since anyone came by
	};

	/** How near you can come before hens scatter, and birds take off. */
	constexpr float HenFright = 260.f;
	constexpr float BirdFright = 700.f;

	void StepHens(TArray<FHen>& Hens, float Dt, const FVector2D* Player, FRandomStream& Rng);
	void StepBirds(TArray<FBird>& Birds, float Dt, const FVector* Player, FRandomStream& Rng);
	void StepCat(FCat& Cat, float Dt, const FVector* Player, float Time);

	/** Smoke from a chimney: puff Index (of PuffsPerChimney) at Time, rising and spreading from Top, drifting
	 *  downwind, and shrinking away to nothing as it thins out. */
	constexpr int32 PuffsPerChimney = 5;
	FTransform SmokePuff(const FVector& Top, int32 Index, float Time, float Phase);
}
