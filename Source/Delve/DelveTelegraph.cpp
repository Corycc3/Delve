#include "DelveTelegraph.h"

namespace
{
	using FTelegraphPiece = TArray<FVector2D>;
	constexpr double Edge = 14.0;          // the outline's width
	constexpr float PlayerRadiusGuess = 40.f;

	FVector2D Dir(double Degrees)
	{
		const double R = FMath::DegreesToRadians(Degrees);
		return FVector2D(FMath::Cos(R), FMath::Sin(R));
	}

	void AddCCW(TArray<FTelegraphPiece>& Out, FTelegraphPiece P)
	{
		double A = 0.0;
		for (int32 i = 0; i < P.Num(); ++i) A += P[i].X * P[(i + 1) % P.Num()].Y - P[(i + 1) % P.Num()].X * P[i].Y;
		if (A < 0.0) for (int32 i = 0, j = P.Num() - 1; i < j; ++i, --j) P.Swap(i, j);
		if (FMath::Abs(A) > 1e-3) Out.Add(P);
	}

	/** A bar from A to B. */
	void Bar(TArray<FTelegraphPiece>& Out, const FVector2D& A, const FVector2D& B, double Width)
	{
		const FVector2D D = (B - A).GetSafeNormal();
		const FVector2D N(-D.Y * Width * 0.5, D.X * Width * 0.5);
		AddCCW(Out, { A - N, B - N, B + N, A + N });
	}

	/** A filled sector of a circle round C, split into convex slices of at most 45 degrees. */
	void Sector(TArray<FTelegraphPiece>& Out, const FVector2D& C, double R, double From, double To)
	{
		const int32 Slices = FMath::Max(1, FMath::CeilToInt((To - From) / 45.0));
		for (int32 s = 0; s < Slices; ++s)
		{
			const double A0 = From + (To - From) * s / Slices, A1 = From + (To - From) * (s + 1) / Slices;
			FTelegraphPiece P = { C };
			for (int32 k = 0; k <= 4; ++k) P.Add(C + Dir(A0 + (A1 - A0) * k / 4.0) * R);
			AddCCW(Out, P);
		}
	}

	/** An arc of the outline: a band just inside radius R. */
	void Arc(TArray<FTelegraphPiece>& Out, const FVector2D& C, double R, double From, double To)
	{
		const int32 N = FMath::Max(3, FMath::RoundToInt((To - From) / 10.0));
		for (int32 i = 0; i < N; ++i)
		{
			const double A0 = From + (To - From) * i / N, A1 = From + (To - From) * (i + 1) / N;
			AddCCW(Out, { C + Dir(A0) * (R - Edge), C + Dir(A0) * R, C + Dir(A1) * R, C + Dir(A1) * (R - Edge) });
		}
	}

	void Circle(DelveTelegraph::FShape& S, const FVector2D& C, double R)
	{
		Arc(S.Outline, C, R, 0.0, 360.0);
		Sector(S.Fill, C, R - Edge * 0.5, 0.0, 360.0);
	}

	/** A lane from the origin along Angle, Width wide and Length long. */
	void Lane(DelveTelegraph::FShape& S, double Angle, double Width, double Length, double Start = 0.0)
	{
		const FVector2D D = Dir(Angle), N(-D.Y * Width * 0.5, D.X * Width * 0.5);
		const FVector2D A = D * Start, B = D * Length;
		Bar(S.Outline, A + N, B + N, Edge);
		Bar(S.Outline, A - N, B - N, Edge);
		Bar(S.Outline, B - N, B + N, Edge);
		AddCCW(S.Fill, { A - N, B - N, B + N, A + N });
	}
}

namespace DelveTelegraph
{
	float Reach(float HitRange, float EnemyRadius)
	{
		return HitRange + EnemyRadius + PlayerRadiusGuess;
	}

	FShape Build(const FEnemyAttack& A, float EnemyRadius, float RingOffset, const TArray<float>& SpawnAngles)
	{
		FShape S;
		const double R = Reach(A.HitRange, EnemyRadius);
		const FVector2D O(0.0, 0.0);
		switch (A.Kind)
		{
		case EAttackKind::Melee:
		{
			// A cone in front: an arc and two edges, filled.
			const double Half = FMath::Clamp(A.HalfAngle, 10.f, 180.f);
			if (Half >= 179.f)
			{
				Circle(S, O, R);
				break;
			}
			Arc(S.Outline, O, R, -Half, Half);
			Bar(S.Outline, O, Dir(Half) * R, Edge);
			Bar(S.Outline, O, Dir(-Half) * R, Edge);
			Sector(S.Fill, O, R - Edge * 0.5, -Half, Half);
			break;
		}
		case EAttackKind::Sweep:
			Circle(S, O, R);
			break;
		case EAttackKind::Slam:
			Circle(S, O, R);
			// And the ring of projectiles it throws out, where each will fly.
			for (int32 i = 0; i < A.Count && A.Count > 1; ++i)
			{
				Lane(S, RingOffset + 360.0 * i / A.Count, 36.0, R + 600.0, R);
			}
			break;
		case EAttackKind::Shot:
		case EAttackKind::Volley:
			for (int32 i = 0; i < FMath::Max(1, A.Count); ++i)
			{
				const double Angle = (i - (A.Count - 1) * 0.5) * A.Spread;
				Lane(S, Angle, A.Count > 1 ? 40.0 : 54.0, 1000.0, EnemyRadius);
			}
			S.bGrowAlong = A.Count <= 1;
			break;
		case EAttackKind::Barrage:
			Lane(S, 0.0, 70.0, 1000.0, EnemyRadius);
			S.bGrowAlong = true;
			break;
		case EAttackKind::Nova:
			for (int32 i = 0; i < FMath::Max(1, A.Count); ++i)
			{
				Lane(S, RingOffset + 360.0 * i / FMath::Max(1, A.Count), 40.0, EnemyRadius + 750.0, EnemyRadius);
			}
			break;
		case EAttackKind::Spiral:
			// A spinning stream: a ring round the caster where it starts.
			Arc(S.Outline, O, EnemyRadius + 320.0, 0.0, 360.0);
			Arc(S.Outline, O, EnemyRadius + 120.0, 0.0, 360.0);
			Sector(S.Fill, O, EnemyRadius + 300.0, 0.0, 360.0);
			break;
		case EAttackKind::Charge:
		{
			const double Length = FMath::Clamp(A.Speed * FMath::Max(0.2f, A.Duration), 400.f, 1900.f);
			Lane(S, 0.0, 2.0 * EnemyRadius + 2.0 * A.HitRange, Length);
			S.bGrowAlong = true;
			break;
		}
		case EAttackKind::Leap:
			// Where it lands: centred on you (it jumps at where you are when it lets go).
			Circle(S, O, R);
			S.bOnPlayer = true;
			break;
		case EAttackKind::Blink:
			// It will appear behind you.
			Circle(S, FVector2D(-(EnemyRadius + 160.0), 0.0), EnemyRadius + 40.0);
			S.bOnPlayer = true;
			break;
		case EAttackKind::Summon:
			for (const float Angle : SpawnAngles)
			{
				Circle(S, Dir(Angle) * (EnemyRadius + 180.0), 70.0);
			}
			break;
		default:
			break;
		}
		return S;
	}
}
