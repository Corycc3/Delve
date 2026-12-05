#include "DelveLockOn.h"

namespace DelveLockOn
{
	float YawOffset(const FVector& From, float ViewYaw, const FVector& Point)
	{
		const FVector D = Point - From;
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(D.Y), static_cast<float>(D.X)));
		return static_cast<float>(FRotator::NormalizeAxis(Yaw - ViewYaw));
	}

	int32 PickTarget(const FVector& From, float ViewYaw, const TArray<FCandidate>& Candidates)
	{
		int32 Best = INDEX_NONE;
		float BestScore = MAX_flt;
		for (int32 i = 0; i < Candidates.Num(); ++i)
		{
			const FCandidate& C = Candidates[i];
			const float Dist = static_cast<float>(FVector::Dist2D(From, C.Location));
			if (!C.bValid || Dist > LockRange)
			{
				continue;
			}
			const float Angle = FMath::Abs(YawOffset(From, ViewYaw, C.Location));
			if (Angle > LockHalfAngle)
			{
				continue;
			}
			// Degrees off centre, plus a degree for every 60 cm: a foe right in front beats one slightly
			// nearer at the edge of the view, but at the same angle the nearer one wins.
			const float Score = Angle + Dist / 60.f;
			if (Score < BestScore)
			{
				BestScore = Score;
				Best = i;
			}
		}
		return Best;
	}

	int32 SwitchTarget(const FVector& From, float ViewYaw, const TArray<FCandidate>& Candidates, int32 Current, int32 Direction)
	{
		if (!Candidates.IsValidIndex(Current) || Direction == 0)
		{
			return Current;
		}
		const float CurrentYaw = YawOffset(From, ViewYaw, Candidates[Current].Location);
		int32 Best = Current;
		float BestStep = MAX_flt;
		for (int32 i = 0; i < Candidates.Num(); ++i)
		{
			const FCandidate& C = Candidates[i];
			if (i == Current || !C.bValid || FVector::Dist2D(From, C.Location) > LockRange)
			{
				continue;
			}
			// How far round the view (in the asked direction) this foe is from the current one.
			const float Step = static_cast<float>(FRotator::NormalizeAxis(YawOffset(From, ViewYaw, C.Location) - CurrentYaw)) * (Direction > 0 ? 1.f : -1.f);
			if (Step > 0.5f && Step < BestStep)
			{
				BestStep = Step;
				Best = i;
			}
		}
		return Best;
	}

	FRotator AimAt(const FVector& Eye, const FVector& Target)
	{
		const FVector D = Target - Eye;
		const float Flat = static_cast<float>(FVector(D.X, D.Y, 0.f).Size());
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(D.Y), static_cast<float>(D.X)));
		const float Pitch = FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(D.Z), FMath::Max(Flat, 1.f)));
		return FRotator(FMath::Clamp(Pitch, MinPitch, MaxPitch), Yaw, 0.f);
	}

	FRotator TurnToward(const FRotator& Current, const FRotator& Desired, float DeltaSeconds)
	{
		const float Alpha = 1.f - FMath::Exp(-CameraTurnRate * FMath::Max(DeltaSeconds, 0.f));
		const float CurPitch = static_cast<float>(FRotator::NormalizeAxis(Current.Pitch));
		const float YawStep = static_cast<float>(FRotator::NormalizeAxis(Desired.Yaw - Current.Yaw));
		const float PitchStep = static_cast<float>(FRotator::NormalizeAxis(Desired.Pitch)) - CurPitch;
		return FRotator(CurPitch + PitchStep * Alpha, static_cast<float>(Current.Yaw) + YawStep * Alpha, 0.f);
	}

	int32 FFlick::Update(float MouseYaw, float StickX, float DeltaSeconds)
	{
		// The stick: one switch per push, and it has to come back toward the centre before the next.
		if (FMath::Abs(StickX) < StickReArm)
		{
			bStickArmed = true;
		}
		else if (bStickArmed && FMath::Abs(StickX) >= StickFlick)
		{
			bStickArmed = false;
			MouseAccum = 0.f;
			return StickX > 0.f ? 1 : -1;
		}

		// The mouse: a quick sideways flick adds up past the threshold; slow drift fades away first.
		MouseAccum = MouseAccum * FMath::Exp(-MouseDecayPerSecond * FMath::Max(DeltaSeconds, 0.f)) + MouseYaw;
		if (FMath::Abs(MouseAccum) >= MouseFlick)
		{
			const int32 Dir = MouseAccum > 0.f ? 1 : -1;
			MouseAccum = 0.f;
			return Dir;
		}
		return 0;
	}
}
