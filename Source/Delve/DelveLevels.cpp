#include "DelveLevels.h"
#include "DungeonTypes.h"

namespace
{
	double LevelCross(const FVector2D& A, const FVector2D& B) { return A.X * B.Y - A.Y * B.X; }

	float LevelSegDist(const FVector2D& P, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D AB = B - A;
		const double L2 = AB.X * AB.X + AB.Y * AB.Y;
		const double T = L2 > 0.0 ? FMath::Clamp(((P.X - A.X) * AB.X + (P.Y - A.Y) * AB.Y) / L2, 0.0, 1.0) : 0.0;
		return static_cast<float>(FVector2D::Distance(P, FVector2D(A.X + AB.X * T, A.Y + AB.Y * T)));
	}

	bool LevelSegmentsTouch(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D)
	{
		const double D1 = LevelCross(B - A, C - A), D2 = LevelCross(B - A, D - A);
		const double D3 = LevelCross(D - C, A - C), D4 = LevelCross(D - C, B - C);
		if (((D1 > 0.0) != (D2 > 0.0)) && ((D3 > 0.0) != (D4 > 0.0)))
		{
			return true;
		}
		return FMath::Min(FMath::Min(LevelSegDist(A, C, D), LevelSegDist(B, C, D)), FMath::Min(LevelSegDist(C, A, B), LevelSegDist(D, A, B))) < 0.5f;
	}

	/** The part of a convex polygon on the left of the line through A towards B (or on the right). */
	TArray<FVector2D> ClipHalf(const TArray<FVector2D>& Poly, const FVector2D& A, const FVector2D& B, bool bLeft)
	{
		TArray<FVector2D> Out;
		const int32 N = Poly.Num();
		auto Side = [&](const FVector2D& P) { const double S = LevelCross(B - A, P - A); return bLeft ? S : -S; };
		for (int32 i = 0; i < N; ++i)
		{
			const FVector2D& P = Poly[i];
			const FVector2D& Q = Poly[(i + 1) % N];
			const double SP = Side(P), SQ = Side(Q);
			if (SP >= 0.0) Out.Add(P);
			if ((SP >= 0.0) != (SQ >= 0.0))
			{
				const double T = SP / (SP - SQ);
				Out.Add(P + (Q - P) * T);
			}
		}
		return Out;
	}

	double LevelArea(const TArray<FVector2D>& Poly)
	{
		double Sum = 0.0;
		for (int32 i = 0; i < Poly.Num(); ++i) Sum += LevelCross(Poly[i], Poly[(i + 1) % Poly.Num()]);
		return Sum * 0.5;
	}

	/** Adds a box to a piece, turned to Yaw. */
	void LevelBox(DelveProps::FProp& P, const FVector& At, const FVector& Size, float Yaw, const FLinearColor& Color, DelveSurfaces::ESurface Surface, bool bSolid)
	{
		DelveProps::FPart& Part = P.Parts.AddDefaulted_GetRef();
		Part.Shape = DelveProps::EShape::Cube;
		Part.Location = At;
		Part.Size = Size;
		Part.Rotation = FRotator(0.f, Yaw, 0.f);
		Part.Color = Dungeon::Opaque(Color);
		Part.Surface = Surface;
		Part.bSolid = bSolid;
	}

	/** A box lying along a segment (centred on it, Out across it), from Z0 to Z1. */
	void LevelAlong(DelveProps::FProp& P, const FVector2D& A, const FVector2D& B, float Wide, float OutShift, float Z0, float Z1,
		const FLinearColor& Color, DelveSurfaces::ESurface Surface, bool bSolid, float Extend = 0.f)
	{
		const FVector2D D = (B - A).GetSafeNormal();
		const FVector2D Out(D.Y, -D.X);   // to the right of A -> B
		const FVector2D M = (A + B) * 0.5 + Out * OutShift;
		LevelBox(P, FVector(M.X, M.Y, (Z0 + Z1) * 0.5f), FVector(FVector2D::Distance(A, B) + Extend * 2.f, Wide, Z1 - Z0),
			FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)), Color, Surface, bSolid);
	}

	void LevelFlight(DelveProps::FProp& P, const DelveLevels::FFlight& Fl, const DelveProps::FStyle& Style)
	{
		// One column of stone per stair, from the bottom of the flight up to its tread, so the stairs are solid
		// underneath and no two faces lie on top of each other.
		const DelveLevels::FRect& R = Fl.Area;
		const float Run = 2.f * R.HU / FMath::Max(1, Fl.Steps);
		const float Rise = Fl.Rise();
		const FLinearColor Stone = Style.Stone, Nose = Style.DarkStone;
		for (int32 k = 0; k < Fl.Steps; ++k)
		{
			const float U0 = -R.HU + k * Run, U1 = U0 + Run;
			const float Top = Fl.LowZ + (k + 1) * Rise;
			const FVector2D M = R.At((U0 + U1) * 0.5f, 0.f);
			LevelBox(P, FVector(M.X, M.Y, (Fl.LowZ - 30.f + Top) * 0.5f), FVector(Run, 2.f * R.HV, Top - Fl.LowZ + 30.f), R.Yaw(), (k & 1) ? Stone : Stone * 0.94f, DelveSurfaces::ESurface::Stone, true);
			// A darker worn nosing along each tread's edge.
			const FVector2D E = R.At(U0 + 4.f, 0.f);
			LevelBox(P, FVector(E.X, E.Y, Top + 0.6f), FVector(8.f, 2.f * R.HV - 6.f, 1.2f), R.Yaw(), Nose, DelveSurfaces::ESurface::Stone, false);
		}
	}
}

namespace DelveLevels
{
	FVector2D FRect::Local(const FVector2D& P) const
	{
		const FVector2D D = P - C;
		const FVector2D W = V();
		return FVector2D(D.X * U.X + D.Y * U.Y, D.X * W.X + D.Y * W.Y);
	}

	bool FRect::Contains(const FVector2D& P, float Grow) const
	{
		const FVector2D L = Local(P);
		return FMath::Abs(L.X) <= HU + Grow && FMath::Abs(L.Y) <= HV + Grow;
	}

	TArray<FVector2D> FRect::Poly(float Grow) const
	{
		return { At(-HU - Grow, -HV - Grow), At(HU + Grow, -HV - Grow), At(HU + Grow, HV + Grow), At(-HU - Grow, HV + Grow) };
	}

	int32 StepsFor(float Height)
	{
		return FMath::Max(1, FMath::CeilToInt(FMath::Abs(Height) / MaxRise));
	}

	float FlightLength(float Height)
	{
		return StepsFor(Height) * StepRun;
	}

	TArray<FVector2D> CliffStrip(const FCliff& Cliff)
	{
		const FVector2D D = (Cliff.B - Cliff.A).GetSafeNormal() * CliffHalf;
		const FVector2D S(-D.Y, D.X);
		return { Cliff.A - D - S, Cliff.B + D - S, Cliff.B + D + S, Cliff.A - D + S };
	}

	int32 FLevels::Count(EKind Kind) const
	{
		int32 N = 0;
		for (const FFeature& F : Features) N += F.Kind == Kind ? 1 : 0;
		return N;
	}

	float FLevels::HeightAt(const FVector2D& P) const
	{
		for (const FFeature& F : Features)
		{
			for (const FFlight& Fl : F.Flights)
			{
				if (Fl.Area.Contains(P))
				{
					const float T = FMath::Clamp(static_cast<float>((Fl.Area.Local(P).X + Fl.Area.HU) / (2.f * Fl.Area.HU)), 0.f, 1.f);
					return FMath::Lerp(Fl.LowZ, Fl.HighZ, T);
				}
			}
		}
		for (const FFeature& F : Features)
		{
			if (F.Area.Contains(P))
			{
				return F.Z;
			}
		}
		return 0.f;
	}

	TArray<FCliff> FLevels::Cliffs() const
	{
		TArray<FCliff> Out;
		for (const FFeature& F : Features)
		{
			const TArray<FVector2D> Corners = F.Area.Poly();
			for (int32 e = 0; e < 4; ++e)
			{
				if (F.Kind == EKind::Balcony && e == 0)
				{
					continue;   // the back edge stands against the wall
				}
				const FVector2D A = Corners[e], B = Corners[(e + 1) % 4];
				const double L = FVector2D::Distance(A, B);
				const FVector2D D = (B - A) / L;
				// Openings where a flight's high end meets this edge.
				TArray<FVector2D> Cut;   // (from, to) along the edge
				for (const FFlight& Fl : F.Flights)
				{
					const FVector2D Q0 = Fl.Area.At(Fl.Area.HU, -Fl.Area.HV), Q1 = Fl.Area.At(Fl.Area.HU, Fl.Area.HV);
					if (FMath::Abs(LevelCross(D, Q0 - A)) > 1.0 || FMath::Abs(LevelCross(D, Q1 - A)) > 1.0) continue;
					const double T0 = FVector2D::DotProduct(Q0 - A, D), T1 = FVector2D::DotProduct(Q1 - A, D);
					Cut.Add(FVector2D(FMath::Min(T0, T1), FMath::Max(T0, T1)));
				}
				Cut.Sort([](const FVector2D& X, const FVector2D& Y) { return X.X < Y.X; });
				double From = 0.0;
				for (const FVector2D& C : Cut)
				{
					if (C.X > From + 1.0) Out.Add({ A + D * From, A + D * FMath::Min(C.X, L), true });
					From = FMath::Max(From, C.Y);
				}
				if (From < L - 1.0) Out.Add({ A + D * From, B, true });
			}
			for (const FFlight& Fl : F.Flights)
			{
				const FRect& R = Fl.Area;
				Out.Add({ R.At(-R.HU, -R.HV), R.At(R.HU, -R.HV), false });
				Out.Add({ R.At(-R.HU, R.HV), R.At(R.HU, R.HV), false });
			}
		}
		return Out;
	}

	bool FLevels::Crosses(const FVector2D& A, const FVector2D& B) const
	{
		for (const FCliff& C : Cliffs())
		{
			if (LevelSegmentsTouch(A, B, C.A, C.B))
			{
				return true;
			}
		}
		return false;
	}

	bool FLevels::IsOver(const FVector2D& P, float Grow) const
	{
		for (const FFeature& F : Features)
		{
			if (F.Area.Contains(P, Grow)) return true;
			for (const FFlight& Fl : F.Flights) if (Fl.Area.Contains(P, Grow)) return true;
		}
		return false;
	}

	TArray<FVector2D> FLevels::Approaches() const
	{
		TArray<FVector2D> Out;
		for (const FFeature& F : Features)
		{
			for (const FFlight& Fl : F.Flights)
			{
				Out.Add(Fl.FloorEnd() + Fl.OutDir() * (Apron * 0.75f));
			}
		}
		return Out;
	}

	bool FLevels::NearApproach(const FVector2D& P, float Reach) const
	{
		for (const FFeature& F : Features)
		{
			for (const FFlight& Fl : F.Flights)
			{
				FRect Foot;
				Foot.U = Fl.OutDir();
				Foot.HU = Apron * 0.5f;
				Foot.HV = Fl.Area.HV;
				Foot.C = Fl.FloorEnd() + Foot.U * Foot.HU;
				if (Foot.Contains(P, Reach)) return true;
			}
		}
		return false;
	}

	TArray<TArray<FVector2D>> FLevels::Reserved() const
	{
		TArray<TArray<FVector2D>> Out;
		for (const FFeature& F : Features)
		{
			Out.Add(F.Area.Poly(30.f));
			for (const FFlight& Fl : F.Flights)
			{
				if (!F.Area.Contains(Fl.Area.C)) Out.Add(Fl.Area.Poly(20.f));   // (a pit's stairs are inside it)
			}
		}
		return Out;
	}

	TArray<FVector2D> FLevels::SamplePoints(float Spacing) const
	{
		TArray<FVector2D> Out;
		auto Grid = [&](const FRect& R)
		{
			const int32 NU = FMath::Max(1, FMath::RoundToInt(2.f * R.HU / Spacing)), NV = FMath::Max(1, FMath::RoundToInt(2.f * R.HV / Spacing));
			for (int32 i = 0; i < NU; ++i)
				for (int32 j = 0; j < NV; ++j)
					Out.Add(R.At(-R.HU + (i + 0.5f) * 2.f * R.HU / NU, -R.HV + (j + 0.5f) * 2.f * R.HV / NV));
		};
		for (const FFeature& F : Features)
		{
			Grid(F.Area);
			for (const FFlight& Fl : F.Flights) Grid(Fl.Area);
		}
		return Out;
	}

	TArray<FRect> FLevels::Holes() const
	{
		TArray<FRect> Out;
		for (const FFeature& F : Features) if (F.Kind == EKind::Pit) Out.Add(F.Area);
		return Out;
	}

	FFeature MakeBalcony(const FVector2D& WallA, const FVector2D& WallB, float HalfWall, float Start, float End, float Depth, int32 Flights, float FrontAt)
	{
		FFeature F;
		F.Kind = EKind::Balcony;
		F.Z = LedgeHeight;
		const FVector2D U = (WallB - WallA).GetSafeNormal();
		const FVector2D In(-U.Y, U.X);
		const FVector2D Face = WallA + In * HalfWall;
		F.Area.U = U;
		F.Area.HU = (End - Start) * 0.5f;
		F.Area.HV = Depth * 0.5f;
		F.Area.C = Face + U * ((Start + End) * 0.5f) + In * (Depth * 0.5f);
		const float Length = FlightLength(LedgeHeight);
		auto Add = [&](const FVector2D& Centre, const FVector2D& Up)
		{
			FFlight& Fl = F.Flights.AddDefaulted_GetRef();
			Fl.Area.C = Centre;
			Fl.Area.U = Up;
			Fl.Area.HU = Length * 0.5f;
			Fl.Area.HV = FlightWidth * 0.5f;
			Fl.LowZ = 0.f;
			Fl.HighZ = LedgeHeight;
			Fl.Steps = StepsFor(LedgeHeight);
		};
		const float Hug = FMath::Min(FlightWidth, Depth) * 0.5f;   // along-the-wall stairs hug the wall
		if (Flights & 1) Add(Face + U * (End + Length * 0.5f) + In * Hug, -U);
		if (Flights & 2) Add(Face + U * (Start - Length * 0.5f) + In * Hug, U);
		if (Flights & 4) Add(Face + U * FrontAt + In * (Depth + Length * 0.5f), -In);
		return F;
	}

	FFeature MakePit(const FVector2D& C, const FVector2D& U, float HU, float HV, int32 Flights, float Offset)
	{
		FFeature F;
		F.Kind = EKind::Pit;
		F.Z = -PitDepth;
		F.Area.C = C;
		F.Area.U = U.GetSafeNormal();
		F.Area.HU = HU;
		F.Area.HV = HV;
		const FVector2D V = F.Area.V();
		const float Length = FlightLength(PitDepth);
		auto Add = [&](const FVector2D& Up, float Half, const FVector2D& Along)
		{
			const float Off = F.Flights.Num() == 0 ? Offset : -Offset;
			FFlight& Fl = F.Flights.AddDefaulted_GetRef();
			Fl.Area.U = Up;
			Fl.Area.HU = Length * 0.5f;
			Fl.Area.HV = FlightWidth * 0.5f;
			Fl.Area.C = C + Up * (Half - Length * 0.5f) + Along * Off;
			Fl.LowZ = -PitDepth;
			Fl.HighZ = 0.f;
			Fl.Steps = StepsFor(PitDepth);
		};
		if (Flights & 1) Add(V, HV, F.Area.U);
		if (Flights & 2) Add(-V, HV, F.Area.U);
		if (Flights & 4) Add(F.Area.U, HU, V);
		if (Flights & 8) Add(-F.Area.U, HU, V);
		return F;
	}

	TArray<FCliff> Parapets(const FFeature& F)
	{
		TArray<FCliff> Out;
		if (F.Kind != EKind::Balcony) return Out;
		FLevels Just;
		Just.Features.Add(F);
		TArray<FCliff> Rims;
		for (const FCliff& C : Just.Cliffs()) if (C.bRim && FVector2D::Distance(C.A, C.B) >= 200.0) Rims.Add(C);   // (a stub by the stairs: open)
		if (Rims.Num() == 0) return Out;
		// Gaps every 6 m or so along the long stretches; if none is long enough, one in the longest.
		int32 Longest = 0;
		for (int32 r = 1; r < Rims.Num(); ++r) if (FVector2D::Distance(Rims[r].A, Rims[r].B) > FVector2D::Distance(Rims[Longest].A, Rims[Longest].B)) Longest = r;
		bool bAnyLong = false;
		for (const FCliff& C : Rims) bAnyLong |= FVector2D::Distance(C.A, C.B) >= 450.0;
		for (int32 r = 0; r < Rims.Num(); ++r)
		{
			const FCliff& C = Rims[r];
			const double L = FVector2D::Distance(C.A, C.B);
			const FVector2D D = (C.B - C.A) / L;
			int32 Gaps = L >= 450.0 ? FMath::Max(1, FMath::RoundToInt((L - 300.0) / 600.0)) : 0;
			if (!bAnyLong && r == Longest)
			{
				if (L < ParapetGap + 180.0) continue;   // too short for a gap with wall either side: left open
				Gaps = 1;
			}
			double From = 0.0;
			for (int32 g = 0; g < Gaps; ++g)
			{
				const double Mid = L * (g + 0.5) / Gaps;
				Out.Add({ C.A + D * From, C.A + D * (Mid - ParapetGap * 0.5), true });
				From = Mid + ParapetGap * 0.5;
			}
			Out.Add({ C.A + D * From, C.B, true });
		}
		return Out;
	}

	TArray<FVector2D> ParapetStrip(const FCliff& Run)
	{
		const FVector2D D = (Run.B - Run.A).GetSafeNormal();
		const FVector2D In(-D.Y, D.X);   // onto the deck
		return { Run.A - D * 2.0 - In * CliffHalf, Run.B + D * 2.0 - In * CliffHalf, Run.B + D * 2.0 + In * 25.0, Run.A - D * 2.0 + In * 25.0 };
	}

	DelveProps::FProp Build(const FFeature& F, const DelveProps::FStyle& Style, const FLinearColor& Wall, const FLinearColor& Floor,
		DelveSurfaces::ESurface WallSurface, DelveSurfaces::ESurface FloorSurface)
	{
		using DelveSurfaces::ESurface;
		DelveProps::FProp P;
		P.Kind = DelveProps::EKind::Num;
		const FRect& R = F.Area;
		const float Yaw = R.Yaw();
		FLevels Just;
		Just.Features.Add(F);
		const TArray<FCliff> Cliffs = Just.Cliffs();
		const FLinearColor Trim = Wall * 0.72f, Carve = Wall * 0.55f, Light = Wall * 1.08f;

		if (F.Kind == EKind::Balcony)
		{
			// A solid gallery: masonry up to a floor of the room's own stone, carried back into the wall.
			constexpr float Back = 24.f, Deck = 8.f;
			const FVector2D BodyC = R.C - R.V() * (Back * 0.5f);
			LevelBox(P, FVector(BodyC.X, BodyC.Y, (F.Z - Deck) * 0.5f), FVector(2.f * R.HU, 2.f * R.HV + Back, F.Z - Deck), Yaw, Wall * 0.92f, WallSurface, true);
			LevelBox(P, FVector(BodyC.X, BodyC.Y, F.Z - Deck * 0.5f), FVector(2.f * R.HU, 2.f * R.HV + Back, Deck), Yaw, Floor, FloorSurface, true);
			for (const FCliff& C : Cliffs)
			{
				if (!C.bRim) continue;
				// A kerb along the drop, a moulded band under it, and the face carved as a blind arcade:
				// pilasters with dark arched bays between them.
				LevelAlong(P, C.A, C.B, 18.f, 3.f, F.Z, F.Z + 9.f, Trim, ESurface::Stone, false, 3.f);   // (the gaps in the parapet keep it)
				LevelAlong(P, C.A, C.B, 12.f, 6.f, F.Z - 30.f, F.Z - 14.f, Trim, ESurface::Stone, false, 6.f);
				const double L = FVector2D::Distance(C.A, C.B);
				const int32 Bays = FMath::Max(1, FMath::RoundToInt(L / 240.0));
				const FVector2D D = (C.B - C.A) / L;
				const FVector2D Out(D.Y, -D.X);
				for (int32 b = 0; b <= Bays; ++b)
				{
					const FVector2D At = C.A + D * (L * b / Bays) + Out * 5.0;
					LevelBox(P, FVector(At.X, At.Y, (F.Z - 30.f) * 0.5f), FVector(34.f, 10.f, F.Z - 30.f), FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)), Light, WallSurface, false);
				}
				for (int32 b = 0; b < Bays; ++b)
				{
					const float Wide = static_cast<float>(L / Bays) - 70.f;
					if (Wide < 60.f) continue;
					const FVector2D At = C.A + D * (L * (b + 0.5) / Bays) + Out * 1.5;
					const float Tall = (F.Z - 30.f) * 0.68f;
					LevelBox(P, FVector(At.X, At.Y, Tall * 0.5f), FVector(Wide, 3.f, Tall), FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)), Carve, WallSurface, false);
					// The arch's head: a rounded top over the bay.
					DelveProps::FPart& Arch = P.Parts.AddDefaulted_GetRef();
					Arch.Shape = DelveProps::EShape::Cylinder;
					Arch.Location = FVector(At.X, At.Y, Tall);
					Arch.Size = FVector(Wide, Wide * 0.7f, 3.f);
					Arch.Rotation = FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)), 90.f);
					Arch.Color = Dungeon::Opaque(Carve);
					Arch.Surface = WallSurface;
				}
			}
			// The low parapet: a stone wall to the waist with a capping, square posts ending each run.
			for (const FCliff& C : Parapets(F))
			{
				const FVector2D D = (C.B - C.A).GetSafeNormal();
				const float Turn = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
				LevelAlong(P, C.A, C.B, 20.f, -9.f, F.Z, F.Z + ParapetHeight - 7.f, Wall * 0.95f, WallSurface, true);
				LevelAlong(P, C.A, C.B, 28.f, -9.f, F.Z + ParapetHeight - 7.f, F.Z + ParapetHeight, Light, ESurface::Stone, true, 2.f);
				for (const FVector2D& End : { C.A + D * 14.0, C.B - D * 14.0 })
				{
					const FVector2D At = End + FVector2D(-D.Y, D.X) * 9.0;
					LevelBox(P, FVector(At.X, At.Y, F.Z + (ParapetHeight + 12.f) * 0.5f), FVector(30.f, 30.f, ParapetHeight + 12.f), Turn, Trim, ESurface::Stone, true);
				}
			}
		}
		else
		{
			// Sunk into the floor: a floor of darker stone, walls lining it, a kerb round the drop.
			LevelBox(P, FVector(R.C.X, R.C.Y, F.Z - 20.f), FVector(2.f * R.HU + 80.f, 2.f * R.HV + 80.f, 40.f), Yaw, Floor * 0.82f, FloorSurface, true);
			const TArray<FVector2D> Corners = R.Poly();
			for (int32 e = 0; e < 4; ++e)
			{
				const FVector2D A = Corners[e], B = Corners[(e + 1) % 4];
				LevelAlong(P, A, B, 40.f, 20.f, F.Z, 0.f, Wall * 0.9f, WallSurface, true, 40.f);
				LevelAlong(P, A, B, 6.f, -3.f, F.Z, F.Z + 26.f, Trim, ESurface::Stone, false);   // a plinth along the bottom
			}
			for (const FCliff& C : Cliffs)
			{
				if (C.bRim) LevelAlong(P, C.A, C.B, 26.f, 4.f, 0.f, 6.f, Trim, ESurface::Stone, false, 4.f);
			}
		}
		for (const FFlight& Fl : F.Flights)
		{
			LevelFlight(P, Fl, Style);
		}
		return P;
	}

	void CutHoles(const TArray<FVector2D>& Verts, const TArray<int32>& Tris, const TArray<FRect>& Holes, TArray<FVector2D>& OutVerts, TArray<int32>& OutTris)
	{
		OutVerts.Reset();
		OutTris.Reset();
		for (int32 t = 0; t + 2 < Tris.Num(); t += 3)
		{
			TArray<TArray<FVector2D>> Pieces = { { Verts[Tris[t]], Verts[Tris[t + 1]], Verts[Tris[t + 2]] } };
			for (const FRect& H : Holes)
			{
				const TArray<FVector2D> Box = H.Poly();   // counter-clockwise: inside is on the left of each edge
				TArray<TArray<FVector2D>> Kept;
				for (const TArray<FVector2D>& Piece : Pieces)
				{
					TArray<FVector2D> Rest = Piece;
					for (int32 e = 0; e < 4 && Rest.Num() >= 3; ++e)
					{
						TArray<FVector2D> Outside = ClipHalf(Rest, Box[e], Box[(e + 1) % 4], false);
						if (Outside.Num() >= 3 && FMath::Abs(LevelArea(Outside)) > 1.0) Kept.Add(MoveTemp(Outside));
						Rest = ClipHalf(Rest, Box[e], Box[(e + 1) % 4], true);
					}
					// (Whatever is left of Rest is inside the hole: dropped.)
				}
				Pieces = MoveTemp(Kept);
			}
			for (const TArray<FVector2D>& Piece : Pieces)
			{
				const int32 Base = OutVerts.Num();
				OutVerts.Append(Piece);
				const bool bFlip = (LevelArea(Piece) > 0.0) != (LevelArea({ Verts[Tris[t]], Verts[Tris[t + 1]], Verts[Tris[t + 2]] }) > 0.0);
				for (int32 k = 1; k + 1 < Piece.Num(); ++k)
				{
					OutTris.Add(Base);
					OutTris.Add(Base + (bFlip ? k + 1 : k));
					OutTris.Add(Base + (bFlip ? k : k + 1));
				}
			}
		}
	}

	bool FFloorBox::Contains(const FVector2D& P) const
	{
		const float Rad = FMath::DegreesToRadians(Yaw);
		const FVector2D U(FMath::Cos(Rad), FMath::Sin(Rad)), D = P - C;
		return FMath::Abs(D.X * U.X + D.Y * U.Y) <= Half.X && FMath::Abs(-D.X * U.Y + D.Y * U.X) <= Half.Y;
	}

	namespace
	{
		/** Half the side of the square cell round a pit (it holds the pit however it's turned). */
		float CellHalf(const FRect& Pit) { return FMath::Sqrt(Pit.HU * Pit.HU + Pit.HV * Pit.HV) + 50.f; }
	}

	float PitReach(const FRect& Pit)
	{
		// The boxes round a pit are square to it and cover its cell's square turned any way: a square
		// sqrt(2) times as big, whose corners are twice the cell's half-side from the centre.
		return 2.f * CellHalf(Pit);
	}

	bool PitsApart(const FRect& A, const FRect& B)
	{
		const double D = FVector2D::Distance(A.C, B.C);
		const float RA = FMath::Sqrt(A.HU * A.HU + A.HV * A.HV), RB = FMath::Sqrt(B.HU * B.HU + B.HV * B.HV);
		return D > PitReach(A) + RB + 10.f && D > PitReach(B) + RA + 10.f && D > CellHalf(A) * 1.4143f + CellHalf(B) * 1.4143f;
	}

	TArray<FFloorBox> FloorPieces(const FVector2D& Min, const FVector2D& Max, const TArray<FRect>& Holes)
	{
		// Outside the pits' cells: strips across the floor, split where cells cross them.
		TArray<TPair<FVector2D, FVector2D>> Cells;
		for (const FRect& H : Holes)
		{
			const float K = CellHalf(H);
			Cells.Add(TPair<FVector2D, FVector2D>(H.C - FVector2D(K, K), H.C + FVector2D(K, K)));
		}
		TArray<double> Xs = { Min.X, Max.X };
		for (const TPair<FVector2D, FVector2D>& H : Cells)
		{
			for (double X : { H.Key.X, H.Value.X }) if (X > Min.X && X < Max.X) Xs.AddUnique(X);
		}
		Xs.Sort();
		TArray<TPair<FVector2D, FVector2D>> Out;
		for (int32 i = 0; i + 1 < Xs.Num(); ++i)
		{
			const double X0 = Xs[i], X1 = Xs[i + 1];
			if (X1 - X0 < 0.5) continue;
			TArray<FVector2D> Cuts;   // y ranges taken by cells across this strip
			for (const TPair<FVector2D, FVector2D>& H : Cells)
			{
				if (H.Key.X < X1 - 0.25 && H.Value.X > X0 + 0.25) Cuts.Add(FVector2D(H.Key.Y, H.Value.Y));
			}
			Cuts.Sort([](const FVector2D& A, const FVector2D& B) { return A.X < B.X; });
			double From = Min.Y;
			for (const FVector2D& C : Cuts)
			{
				if (C.X > From + 0.5) Out.Add(TPair<FVector2D, FVector2D>(FVector2D(X0, From), FVector2D(X1, FMath::Min(C.X, Max.Y))));
				From = FMath::Max(From, C.Y);
			}
			if (From < Max.Y - 0.5) Out.Add(TPair<FVector2D, FVector2D>(FVector2D(X0, From), FVector2D(X1, Max.Y)));
		}
		// Strips side by side with the same gaps merge into one box.
		for (int32 i = 0; i < Out.Num(); ++i)
		{
			for (int32 j = i + 1; j < Out.Num(); ++j)
			{
				if (FMath::Abs(Out[j].Key.X - Out[i].Value.X) < 0.01 && FMath::Abs(Out[j].Key.Y - Out[i].Key.Y) < 0.01 && FMath::Abs(Out[j].Value.Y - Out[i].Value.Y) < 0.01)
				{
					Out[i].Value.X = Out[j].Value.X;
					Out.RemoveAt(j);
					j = i;   // look again from here (the box grew)
				}
			}
		}
		TArray<FFloorBox> Boxes;
		for (const TPair<FVector2D, FVector2D>& B : Out)
		{
			FFloorBox& Box = Boxes.AddDefaulted_GetRef();
			Box.C = (B.Key + B.Value) * 0.5;
			Box.Half = (B.Value - B.Key) * 0.5;
		}
		// Inside each cell: four boxes square to the pit, framing its hole.
		for (const FRect& H : Holes)
		{
			const float K = CellHalf(H) * 1.4143f;
			auto Frame = [&](float U0, float U1, float V0, float V1)
			{
				if (U1 - U0 < 0.5f || V1 - V0 < 0.5f) return;
				FFloorBox& Box = Boxes.AddDefaulted_GetRef();
				Box.C = H.At((U0 + U1) * 0.5f, (V0 + V1) * 0.5f);
				Box.Half = FVector2D((U1 - U0) * 0.5f, (V1 - V0) * 0.5f);
				Box.Yaw = H.Yaw();
			};
			Frame(-K, -H.HU, -K, K);
			Frame(H.HU, K, -K, K);
			Frame(-H.HU, H.HU, -K, -H.HV);
			Frame(-H.HU, H.HU, H.HV, K);
		}
		return Boxes;
	}
}
