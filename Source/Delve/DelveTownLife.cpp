#include "DelveTownLife.h"

namespace DelveTownLife
{
	namespace Motion
	{
		float Turn(float From, float To, float MaxStep)
		{
			const float Delta = FMath::Clamp(static_cast<float>(FRotator::NormalizeAxis(To - From)), -MaxStep, MaxStep);
			return static_cast<float>(FRotator::NormalizeAxis(From + Delta));
		}

		float YawOf(const FVector2D& V)
		{
			return FMath::RadiansToDegrees(FMath::Atan2(V.Y, V.X));
		}
	}

	namespace Flight
	{
		/** Where a bird glides back in from: 14 m off on the side it left from, well above its perch, so it comes
		 *  down onto the ridge rather than up through the roof. */
		FVector LandingStart(const FBird& B)
		{
			FVector Flat(B.FlyDir.X, B.FlyDir.Y, 0.0);
			Flat = Flat.GetSafeNormal();
			if (Flat.IsNearlyZero()) Flat = FVector(1.0, 0.0, 0.0);
			return B.Perch - Flat * 1400.f + FVector(0.f, 0.f, 500.f);
		}
	}
	using Flight::LandingStart;

	void StepHens(TArray<FHen>& Hens, float Dt, const FVector2D* Player, FRandomStream& Rng)
	{
		for (FHen& H : Hens)
		{
			H.Phase += Dt;
			// Walked at: scuttle away from you (but not out of her patch).
			const bool bScared = Player && FVector2D::Distance(*Player, H.Pos) < HenFright;
			if (bScared && !H.bFleeing)
			{
				FVector2D Away = (H.Pos - *Player).GetSafeNormal();
				if (Away.IsNearlyZero()) Away = FVector2D(1.0, 0.0);
				H.Target = H.Pos + Away * 160.0;
				const FVector2D FromHome = H.Target - H.Home;
				if (FromHome.Size() > H.Radius) H.Target = H.Home + FromHome.GetSafeNormal() * H.Radius;
				H.bWalking = true;
				H.bFleeing = true;
				H.Peck = 0.f;
			}
			if (H.bWalking)
			{
				const FVector2D To = H.Target - H.Pos;
				const float Left = static_cast<float>(To.Size());
				const float Speed = H.bFleeing ? 170.f : 45.f;
				if (Left > 1.f) H.Yaw = Motion::Turn(H.Yaw, Motion::YawOf(To), (H.bFleeing ? 720.f : 240.f) * Dt);
				const float Step = FMath::Min(Left, Speed * Dt);
				if (Left > 0.01f) H.Pos += To / Left * Step;
				if (Left <= Step + 0.5f)
				{
					H.bWalking = false;
					H.bFleeing = false;
					H.Timer = Rng.FRandRange(1.5f, 5.f);
				}
				H.Peck = FMath::Max(0.f, H.Peck - Dt * 4.f);
				continue;
			}
			// Scratching about: peck, peck, look up; now and then wander a few steps.
			H.Timer -= Dt;
			const float Cycle = FMath::Frac(H.Phase * 0.9f);
			H.Peck = Cycle < 0.35f ? FMath::Sin(Cycle / 0.35f * PI) : 0.f;
			if (H.Timer <= 0.f)
			{
				const float A = Rng.FRandRange(0.f, 2.f * PI), D = Rng.FRandRange(0.f, H.Radius);
				H.Target = H.Home + FVector2D(FMath::Cos(A), FMath::Sin(A)) * D;
				H.bWalking = true;
			}
		}
	}

	void StepBirds(TArray<FBird>& Birds, float Dt, const FVector* Player, FRandomStream& Rng)
	{
		for (FBird& B : Birds)
		{
			B.Phase += Dt;
			const bool bNear = Player && FVector2D::Distance(FVector2D(Player->X, Player->Y), FVector2D(B.Perch.X, B.Perch.Y)) < BirdFright;
			switch (B.State)
			{
			case EBirdState::Perched:
			{
				B.Pos = B.Perch;
				B.Wing = 0.f;
				// A hop round now and then.
				B.Timer -= Dt;
				if (B.Timer <= 0.f)
				{
					B.Yaw = static_cast<float>(FRotator::NormalizeAxis(B.PerchYaw + (Rng.FRand() < 0.5f ? 0.f : 180.f) + Rng.FRandRange(-25.f, 25.f)));
					B.Timer = Rng.FRandRange(2.f, 6.f);
				}
				if (bNear)
				{
					// Off, away from you and up.
					FVector Away = B.Perch - *Player;
					Away.Z = 0.0;
					Away = Away.GetSafeNormal();
					if (Away.IsNearlyZero()) Away = FVector(1.0, 0.0, 0.0);
					B.FlyDir = (Away + FVector(Rng.FRandRange(-0.4f, 0.4f), Rng.FRandRange(-0.4f, 0.4f), 0.55f)).GetSafeNormal();
					B.State = EBirdState::Flying;
					B.Timer = 4.f;
				}
				break;
			}
			case EBirdState::Flying:
				B.Pos += B.FlyDir * (700.f * Dt);
				B.Yaw = Motion::YawOf(FVector2D(B.FlyDir.X, B.FlyDir.Y));
				B.Wing = FMath::Sin(B.Phase * 28.f) * 55.f;
				B.Timer -= Dt;
				if (B.Timer <= 0.f) { B.State = EBirdState::Away; B.Timer = Rng.FRandRange(18.f, 35.f); }
				break;
			case EBirdState::Away:
				B.Timer -= Dt;
				if (B.Timer <= 0.f && !bNear)
				{
					// Glide back in from the far side.
					B.State = EBirdState::Landing;
					B.Timer = 3.f;
					B.Pos = LandingStart(B);
				}
				break;
			case EBirdState::Landing:
			{
				B.Timer -= Dt;
				const float T = FMath::Clamp(1.f - B.Timer / 3.f, 0.f, 1.f);
				const FVector From = LandingStart(B);
				B.Pos = FMath::Lerp(From, B.Perch, FMath::SmoothStep(0.f, 1.f, T));
				const FVector D = B.Perch - From;
				B.Yaw = Motion::YawOf(FVector2D(D.X, D.Y));
				B.Wing = T < 0.8f ? FMath::Sin(B.Phase * 20.f) * 35.f * (1.f - T) + 20.f : 0.f;   // gliding in, a flutter at the end
				if (B.Timer <= 0.f) { B.State = EBirdState::Perched; B.Pos = B.Perch; B.Wing = 0.f; B.Timer = 2.f; }
				break;
			}
			}
		}
	}

	void StepCat(FCat& Cat, float Dt, const FVector* Player, float Time)
	{
		float WantYaw = FMath::Sin(Time * 0.21f) * 30.f, WantPitch = 0.f;
		const bool bWatching = Player && FVector::Dist(*Player, Cat.Sill) < 900.f;
		if (bWatching)
		{
			// Its head follows you as you pass (as far as a cat's neck goes).
			const FVector To = *Player - Cat.Sill;
			WantYaw = FMath::Clamp(static_cast<float>(FRotator::NormalizeAxis(FMath::RadiansToDegrees(FMath::Atan2(To.Y, To.X)) - Cat.Yaw)), -95.f, 95.f);
			WantPitch = -FMath::Clamp(static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Cat.Sill.Z - Player->Z - 100.0, FVector2D(To.X, To.Y).Size()))), -10.f, 35.f);
			Cat.Idle = 0.f;
			Cat.bDozing = false;
		}
		else
		{
			Cat.Idle += Dt;
			Cat.bDozing = Cat.Idle > 25.f;
		}
		if (Cat.bDozing) { WantYaw = 20.f; WantPitch = -35.f; }   // head down on its paws
		Cat.HeadYaw = Motion::Turn(Cat.HeadYaw, WantYaw, 140.f * Dt);
		Cat.HeadPitch = FMath::FInterpTo(Cat.HeadPitch, WantPitch, Dt, 3.f);
		// The tail: lazy curls, quicker while it's watching you.
		Cat.Tail = FMath::Sin(Time * (bWatching ? 3.1f : 1.2f)) * (Cat.bDozing ? 6.f : 22.f);
	}

	FTransform SmokePuff(const FVector& Top, int32 Index, float Time, float Phase)
	{
		const float U = FMath::Frac(Time * 0.11f + Phase + static_cast<float>(Index) / PuffsPerChimney);
		const FVector Drift(U * 110.f + FMath::Sin(U * 6.f + Phase * 3.f) * 14.f, U * 45.f, U * 380.f);   // up and off on the breeze
		const float Size = 26.f + 120.f * U;
		const float Fade = U > 0.7f ? 1.f - (U - 0.7f) / 0.3f : FMath::Min(1.f, U * 8.f);   // grows from the pot, thins away at the top
		return FTransform(FRotator(0.f, U * 120.f + Phase * 90.f, 0.f), Top + Drift, FVector(Size * Fade / 100.f));
	}
}
