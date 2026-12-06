#include "DelveNatives.h"

namespace DelveNatives
{
	const TCHAR* Describe(ENativeAbility Ability)
	{
		switch (Ability)
		{
		case ENativeAbility::SlagShell: return TEXT("Slag shell: half damage until a heavy blow, frost or a stagger cracks it off; it grows back.");
		case ENativeAbility::Ambush:    return TEXT("Ambush: waits buried in the ice and leaps out when you come close. Hit it first for extra damage.");
		case ENativeAbility::PrismWard: return TEXT("Prism ward: blows on the ward barely hurt it and throw shards back at you. Wait it out.");
		case ENativeAbility::ArcLink:   return TEXT("Arc link: sentries pair up behind a crackling arc that shocks you as you cross it. Kill one to break it.");
		case ENativeAbility::Gloam:     return TEXT("Gloam: in the dark, only its eyes are there and blows pass through. Fight it in the light, or set it alight.");
		case ENativeAbility::Stonewatch: return TEXT("Stonewatch: moves only while you aren't looking. Keep it in view.");
		case ENativeAbility::Latch:     return TEXT("Latch: clings on and drinks your blood until you roll it off.");
		case ENativeAbility::Echo:      return TEXT("Echo: when struck, it blinks to where you stood a few seconds ago. Watch for the mark.");
		default:                        return TEXT("");
		}
	}

	bool CracksShell(bool bHeavy, EEnchant Enchant, EEnchant ProcStatus, bool bStaggered)
	{
		return bHeavy || bStaggered || Enchant == EEnchant::Ice || ProcStatus == EEnchant::Ice;
	}

	bool ShouldWake(float SurfaceDistance, bool bWasHit, int32 OthersAwake, float SecondsBuried)
	{
		return bWasHit || SurfaceDistance <= AmbushWakeRadius || OthersAwake <= 0 || SecondsBuried >= AmbushMaxSeconds;
	}

	EWardPhase WardPhaseAt(float Seconds)
	{
		if (Seconds < 0.f)
		{
			return EWardPhase::Down;
		}
		const float InCycle = FMath::Fmod(Seconds, WardEvery);
		if (InCycle < WardTell)
		{
			return EWardPhase::Tell;
		}
		return InCycle < WardTell + WardSeconds ? EWardPhase::Up : EWardPhase::Down;
	}

	TArray<int32> PairUp(const TArray<FVector>& Positions)
	{
		const int32 N = Positions.Num();
		TArray<int32> Partner;
		Partner.Init(INDEX_NONE, N);
		// Closest pairs first, so two sentries standing together are always linked to each other.
		struct FCandidate { int32 A, B; double D; };
		TArray<FCandidate> All;
		for (int32 a = 0; a < N; ++a)
		{
			for (int32 b = a + 1; b < N; ++b)
			{
				All.Add({ a, b, FVector::DistSquared2D(Positions[a], Positions[b]) });
			}
		}
		All.Sort([](const FCandidate& X, const FCandidate& Y) { return X.D < Y.D || (X.D == Y.D && (X.A < Y.A || (X.A == Y.A && X.B < Y.B))); });
		for (const FCandidate& C : All)
		{
			if (Partner[C.A] == INDEX_NONE && Partner[C.B] == INDEX_NONE)
			{
				Partner[C.A] = C.B;
				Partner[C.B] = C.A;
			}
		}
		return Partner;
	}

	float DistanceToArc(const FVector& P, const FVector& A, const FVector& B)
	{
		const FVector2D PA(P.X - A.X, P.Y - A.Y), AB(B.X - A.X, B.Y - A.Y);
		const double Len2 = AB.X * AB.X + AB.Y * AB.Y;
		const double T = Len2 > 1e-6 ? FMath::Clamp((PA.X * AB.X + PA.Y * AB.Y) / Len2, 0.0, 1.0) : 0.0;
		const FVector2D Closest(AB.X * T - PA.X, AB.Y * T - PA.Y);
		return static_cast<float>(FMath::Sqrt(Closest.X * Closest.X + Closest.Y * Closest.Y));
	}

	bool ArcHolds(const FVector& A, const FVector& B)
	{
		return FVector::Dist2D(A, B) <= ArcMaxLength;
	}

	bool TouchesArc(const FVector& P, float Radius, const FVector& A, const FVector& B)
	{
		return ArcHolds(A, B) && DistanceToArc(P, A, B) <= Radius + ArcReach;
	}

	void PairSentries(TArray<int32>& Picks, int32 SentryId, int32 FallbackId)
	{
		int32 Sentries = 0;
		for (int32 Id : Picks) Sentries += Id == SentryId ? 1 : 0;
		if (Sentries % 2 == 0)
		{
			return;
		}
		// Give the odd one a partner if there's anyone else to turn; otherwise there's no pair to be had.
		for (int32 i = Picks.Num() - 1; i >= 0; --i)
		{
			if (Picks[i] != SentryId)
			{
				Picks[i] = SentryId;
				return;
			}
		}
		Picks.Last() = FallbackId;
	}

	bool IsLit(const FVector& Where, const TArray<FVector>& Lights, float Reach)
	{
		for (const FVector& L : Lights)
		{
			if (FVector::Dist2D(Where, L) <= Reach)
			{
				return true;
			}
		}
		return false;
	}

	bool IsSolid(bool bLit, bool bBurning)
	{
		return bLit || bBurning;
	}

	bool IsWatched(const FVector& CameraLocation, const FVector& CameraForward, const FVector& Target, bool bLockedOn)
	{
		if (bLockedOn)
		{
			return true;
		}
		const FVector To = (Target - CameraLocation).GetSafeNormal();
		const FVector Fwd = CameraForward.GetSafeNormal();
		if (To.IsNearlyZero() || Fwd.IsNearlyZero())
		{
			return true;   // right on top of the camera: call it seen
		}
		return FVector::DotProduct(To, Fwd) >= FMath::Cos(FMath::DegreesToRadians(WatchHalfAngle));
	}

	bool CanLatch(bool bAnotherLatched, bool bPlayerRolling)
	{
		return !bAnotherLatched && !bPlayerRolling;
	}

	float LatchDrain(float HitDamage, float DeltaSeconds)
	{
		return FMath::Max(0.f, HitDamage * LatchDrainMult * DeltaSeconds);
	}

	bool ShouldLetGo(bool bPlayerRolling, float SecondsOn, bool bStaggeredOrFrozen, bool bPlayerDead)
	{
		return bPlayerRolling || bStaggeredOrFrozen || bPlayerDead || SecondsOn >= LatchMaxSeconds;
	}

	void RecordPosition(TArray<FVector>& Ring, int32& Next, int32& Count, const FVector& Where)
	{
		if (Ring.Num() != EchoSamples)
		{
			Ring.Init(Where, EchoSamples);
			Next = 0;
			Count = 0;
		}
		Ring[Next] = Where;
		Next = (Next + 1) % EchoSamples;
		Count = FMath::Min(Count + 1, EchoSamples);
	}

	bool PastPosition(const TArray<FVector>& Ring, int32 Next, int32 Count, float SecondsAgo, FVector& Out)
	{
		if (Count <= 0 || Ring.Num() != EchoSamples)
		{
			return false;
		}
		const int32 Back = FMath::Clamp(FMath::RoundToInt(SecondsAgo / EchoSampleEvery), 1, Count);   // 1: the latest
		Out = Ring[((Next - Back) % EchoSamples + EchoSamples) % EchoSamples];
		return true;
	}

	bool ShouldBlink(float Now, float LastBlink, bool bDying)
	{
		return !bDying && Now - LastBlink >= EchoCooldown;
	}

	float DamageTakenMult(ENativeAbility Ability, bool bShellOn, bool bBuried, bool bWardUp, bool bSolid)
	{
		switch (Ability)
		{
		case ENativeAbility::SlagShell: return bShellOn ? ShellDamageMult : 1.f;
		case ENativeAbility::Ambush:    return bBuried ? AmbushBonus : 1.f;
		case ENativeAbility::PrismWard: return bWardUp ? WardDamageMult : 1.f;
		case ENativeAbility::Gloam:     return bSolid ? 1.f : GloamDarkMult;
		default:                        return 1.f;
		}
	}
}
