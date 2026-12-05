#include "DelveFloorPlan.h"
#include "Algo/Reverse.h"

// A port of Tools/ShapeGen/shape_rooms.py (the prototype the floors were designed with).

namespace
{
	using FPoly = TArray<FVector2D>;
	using FSeg = TPair<FVector2D, FVector2D>;

	// ---- Limits ---------------------------------------------------------------------------------
	constexpr int32 MinWalls = 3, MaxWalls = 12;     // straight walls, before curves and rounded corners
	constexpr int32 MaxShownWalls = 16;              // walls once softened (a curve counts as one)
	constexpr int32 MaxSegments = 48;                // polygon corners, curves included
	constexpr float MinWall = 400.f;
	constexpr float PlanDoorWidth = 420.f;               // matches Dungeon::DoorWidth; its own name so a unity build can't confuse the two
	constexpr float MinDoorWall = PlanDoorWidth + 2.f * 160.f;
	constexpr float MinArea = 2.0e6f;                // 200 m2
	constexpr float MaxArea = 1.5e7f;                // 1,500 m2
	constexpr float MinAngle = 35.f;
	constexpr float MinFatness = 470.f;              // 2 x area / perimeter: a 7 m gallery passes, a 5 m sliver doesn't
	constexpr float MaxSpan = 5200.f;                // 52 m corner to corner
	constexpr float BossMinArea = 6.0e6f;

	// How the floor is cut up.
	constexpr float CutAcross = 0.36f, CutOffCentre = 0.16f, CutGallery = 0.22f, CutSlant = 0.26f;
	constexpr float GalleryMin = 700.f, GalleryMax = 1100.f;
	constexpr float PeelChance = 0.5f;
	constexpr float JoinShare = 0.55f;
	constexpr int32 MaxPieces = 4;
	constexpr float JoinMouth = 900.f;
	constexpr float TrimShare = 0.10f;
	constexpr float PieceArea = 3.6e6f;

	// Softening.
	constexpr float CurveShare = 0.35f;
	constexpr float CurveDepthMin = 0.06f, CurveDepthMax = 0.15f;
	constexpr float RoundShare = 0.75f;
	constexpr float RoundRadiusMin = 180.f, RoundRadiusMax = 520.f;

	// ---- Geometry -------------------------------------------------------------------------------
	double Cross(const FVector2D& A, const FVector2D& B) { return A.X * B.Y - A.Y * B.X; }
	double Dist(const FVector2D& A, const FVector2D& B) { return FVector2D::Distance(A, B); }

	float Perimeter(const FPoly& P)
	{
		double S = 0.0;
		for (int32 i = 0; i < P.Num(); ++i) S += Dist(P[i], P[(i + 1) % P.Num()]);
		return static_cast<float>(S);
	}

	float Span(const FPoly& P)
	{
		double Best = 0.0;
		for (const FVector2D& A : P) for (const FVector2D& B : P) Best = FMath::Max(Best, Dist(A, B));
		return static_cast<float>(Best);
	}

	FVector2D Centroid(const FPoly& P)
	{
		double A = 0.0, CX = 0.0, CY = 0.0;
		for (int32 i = 0; i < P.Num(); ++i)
		{
			const FVector2D& P1 = P[i];
			const FVector2D& P2 = P[(i + 1) % P.Num()];
			const double F = P1.X * P2.Y - P2.X * P1.Y;
			A += F;
			CX += (P1.X + P2.X) * F;
			CY += (P1.Y + P2.Y) * F;
		}
		A *= 0.5;
		return FMath::Abs(A) > 1e-9 ? FVector2D(CX / (6.0 * A), CY / (6.0 * A)) : P[0];
	}

	float PointSeg(const FVector2D& P, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D AB = B - A;
		const double L2 = AB.X * AB.X + AB.Y * AB.Y;
		double T = L2 > 0.0 ? ((P.X - A.X) * AB.X + (P.Y - A.Y) * AB.Y) / L2 : 0.0;
		T = FMath::Clamp(T, 0.0, 1.0);
		return static_cast<float>(Dist(P, FVector2D(A.X + AB.X * T, A.Y + AB.Y * T)));
	}

	FPoly ConvexHull(FPoly Pts)
	{
		Pts.Sort([](const FVector2D& A, const FVector2D& B) { return A.X < B.X || (A.X == B.X && A.Y < B.Y); });
		if (Pts.Num() < 3) return Pts;
		auto Turn = [](const FVector2D& O, const FVector2D& A, const FVector2D& B) { return Cross(A - O, B - O); };
		FPoly Lower, Upper;
		for (const FVector2D& P : Pts)
		{
			while (Lower.Num() >= 2 && Turn(Lower[Lower.Num() - 2], Lower.Last(), P) <= 0) Lower.Pop();
			Lower.Add(P);
		}
		for (int32 i = Pts.Num() - 1; i >= 0; --i)
		{
			while (Upper.Num() >= 2 && Turn(Upper[Upper.Num() - 2], Upper.Last(), Pts[i]) <= 0) Upper.Pop();
			Upper.Add(Pts[i]);
		}
		Lower.Pop();
		Upper.Pop();
		Lower.Append(Upper);
		return Lower;
	}

	/** Drops doubled points and dead-straight corners. Exact enough that shared walls stay shared. */
	FPoly Straighten(const FPoly& In, float TolDeg = 0.4f)
	{
		FPoly Out;
		for (const FVector2D& P : In)
		{
			if (Out.Num() == 0 || Dist(P, Out.Last()) > 0.5) Out.Add(P);
		}
		if (Out.Num() > 1 && Dist(Out[0], Out.Last()) <= 0.5) Out.Pop();
		bool bChanged = true;
		while (bChanged && Out.Num() > 3)
		{
			bChanged = false;
			for (int32 i = 0; i < Out.Num(); ++i)
			{
				const FVector2D& A = Out[(i + Out.Num() - 1) % Out.Num()];
				const FVector2D& B = Out[i];
				const FVector2D& C = Out[(i + 1) % Out.Num()];
				const FVector2D V1 = B - A, V2 = C - B;
				const double Turn = FMath::RadiansToDegrees(FMath::Abs(FMath::Atan2(Cross(V1, V2), V1.X * V2.X + V1.Y * V2.Y)));
				if (Turn < TolDeg)
				{
					Out.RemoveAt(i);
					bChanged = true;
					break;
				}
			}
		}
		return Out;
	}

	/** The part of a convex polygon on the side of the line that Normal points to. */
	FPoly Clip(const FPoly& Poly, const FVector2D& Origin, const FVector2D& Normal)
	{
		auto Side = [&](const FVector2D& P) { return (P.X - Origin.X) * Normal.X + (P.Y - Origin.Y) * Normal.Y; };
		FPoly Out;
		for (int32 i = 0; i < Poly.Num(); ++i)
		{
			const FVector2D& A = Poly[i];
			const FVector2D& B = Poly[(i + 1) % Poly.Num()];
			const double SA = Side(A), SB = Side(B);
			if (SA >= 0) Out.Add(A);
			if ((SA >= 0) != (SB >= 0))
			{
				const double T = SA / (SA - SB);
				Out.Add(FVector2D(A.X + (B.X - A.X) * T, A.Y + (B.Y - A.Y) * T));
			}
		}
		return Out.Num() >= 3 ? Straighten(Out) : FPoly();
	}

	/** Inside angle at every corner, in degrees (over 180 at an inward corner). */
	TArray<float> CornerAngles(const FPoly& P)
	{
		TArray<float> Out;
		const int32 N = P.Num();
		for (int32 i = 0; i < N; ++i)
		{
			const FVector2D V1 = P[(i + N - 1) % N] - P[i];
			const FVector2D V2 = P[(i + 1) % N] - P[i];
			const double Ang = FMath::RadiansToDegrees(FMath::Atan2(Cross(V1, V2), V1.X * V2.X + V1.Y * V2.Y));
			Out.Add(static_cast<float>(Ang > 0 ? 360.0 - Ang : -Ang));
		}
		return Out;
	}

	float MinAngleOf(const FPoly& P)
	{
		float M = 360.f;
		for (float A : CornerAngles(P)) M = FMath::Min(M, A);
		return M;
	}

	int32 ReflexCount(const FPoly& P)
	{
		int32 N = 0;
		for (float A : CornerAngles(P)) N += A > 180.5f ? 1 : 0;
		return N;
	}

	bool ShortWall(const FPoly& P)
	{
		for (int32 i = 0; i < P.Num(); ++i)
		{
			if (Dist(P[i], P[(i + 1) % P.Num()]) < MinWall) return true;
		}
		return false;
	}

	bool OkRoom(const FPoly& P, bool bJoined = false)
	{
		const float A = FFloorPlan::PolygonArea(P);
		if (P.Num() < MinWalls || P.Num() > MaxWalls || A <= 0.f) return false;
		if (ShortWall(P)) return false;
		if (bJoined && !FFloorPlan::IsSimple(P)) return false;
		if (MinAngleOf(P) < MinAngle) return false;
		return A >= MinArea && A <= MaxArea && 2.f * A / Perimeter(P) >= MinFatness && Span(P) <= MaxSpan;
	}

	FPoly InsertPoint(const FPoly& Poly, const FVector2D& P)
	{
		for (const FVector2D& V : Poly)
		{
			if (Dist(V, P) < 1.0) return Poly;
		}
		for (int32 i = 0; i < Poly.Num(); ++i)
		{
			if (PointSeg(P, Poly[i], Poly[(i + 1) % Poly.Num()]) < 1.f)
			{
				FPoly Out = Poly;
				Out.Insert(P, i + 1);
				return Out;
			}
		}
		return Poly;
	}

	int32 NearestIndex(const FPoly& Poly, const FVector2D& P)
	{
		int32 Best = 0;
		for (int32 i = 1; i < Poly.Num(); ++i)
		{
			if (Dist(Poly[i], P) < Dist(Poly[Best], P)) Best = i;
		}
		return Best;
	}

	bool OnOneEdge(const FPoly& Poly, const FVector2D& A, const FVector2D& B)
	{
		for (int32 i = 0; i < Poly.Num(); ++i)
		{
			const FVector2D& E0 = Poly[i];
			const FVector2D& E1 = Poly[(i + 1) % Poly.Num()];
			if (PointSeg(A, E0, E1) < 1.f && PointSeg(B, E0, E1) < 1.f) return true;
		}
		return false;
	}

	/** Two neighbouring rooms knocked into one (they must share exactly one stretch of wall). */
	FPoly Join(const FPoly& InA, const FPoly& InB, float MinMouth = JoinMouth)
	{
		const TArray<FSeg> Segs = FFloorPlan::SharedSegments(InA, InB);
		if (Segs.Num() != 1 || Dist(Segs[0].Key, Segs[0].Value) < MinMouth) return FPoly();
		const FVector2D U = Segs[0].Key, V = Segs[0].Value;      // U -> V runs along A; B runs V -> U
		const FPoly A = InsertPoint(InsertPoint(InA, U), V);
		const FPoly B = InsertPoint(InsertPoint(InB, U), V);
		const int32 IA = NearestIndex(A, V), JA = NearestIndex(A, U);
		const int32 IB = NearestIndex(B, U), JB = NearestIndex(B, V);
		FPoly Out;
		const int32 CountA = (JA - IA + A.Num()) % A.Num();
		for (int32 k = 0; k <= CountA; ++k) Out.Add(A[(IA + k) % A.Num()]);
		const int32 CountB = (JB - IB + B.Num()) % B.Num();
		for (int32 k = 1; k < CountB; ++k) Out.Add(B[(IB + k) % B.Num()]);
		Out = Straighten(Out);
		return Out.Num() >= 3 && FFloorPlan::PolygonArea(Out) > 0.f ? Out : FPoly();
	}

	int32 WeightedPick(FRandomStream& Rng, const TArray<float>& Weights)
	{
		float Total = 0.f;
		for (float W : Weights) Total += W;
		float Roll = Rng.FRand() * Total;
		for (int32 i = 0; i < Weights.Num(); ++i)
		{
			Roll -= Weights[i];
			if (Roll <= 0.f) return i;
		}
		return Weights.Num() - 1;
	}

	template<class T> void Shuffle(FRandomStream& Rng, TArray<T>& Items)
	{
		for (int32 i = Items.Num() - 1; i > 0; --i)
		{
			Items.Swap(i, Rng.RandRange(0, i));
		}
	}

	// ---- Cutting --------------------------------------------------------------------------------
	FPoly Footprint(FRandomStream& Rng, float TotalArea)
	{
		const double Aspect = Rng.FRandRange(1.f, 1.35f);
		const int32 K = Rng.RandRange(6, 9);
		FPoly Pts;
		for (int32 i = 0; i < K; ++i)
		{
			const double Ang = 2.0 * PI * (i + Rng.FRandRange(-0.3f, 0.3f)) / K;
			const double R = Rng.FRandRange(0.82f, 1.f);
			Pts.Add(FVector2D(FMath::Cos(Ang) * R * Aspect, FMath::Sin(Ang) * R / Aspect));
		}
		FPoly Hull = ConvexHull(Pts);
		const double Scale = FMath::Sqrt(TotalArea / FFloorPlan::PolygonArea(Hull));
		const double Turn = Rng.FRandRange(0.f, 2.f * PI);
		const double C = FMath::Cos(Turn), S = FMath::Sin(Turn);
		for (FVector2D& P : Hull)
		{
			P = FVector2D((P.X * C - P.Y * S) * Scale, (P.X * S + P.Y * C) * Scale);
		}
		return Straighten(Hull);
	}

	TArray<FSeg> OutsideEdges(const FPoly& Poly, const FPoly& Outline)
	{
		TArray<FSeg> Out;
		for (int32 i = 0; i < Poly.Num(); ++i)
		{
			const FVector2D& A = Poly[i];
			const FVector2D& B = Poly[(i + 1) % Poly.Num()];
			for (int32 j = 0; j < Outline.Num(); ++j)
			{
				if (PointSeg(A, Outline[j], Outline[(j + 1) % Outline.Num()]) < 1.f && PointSeg(B, Outline[j], Outline[(j + 1) % Outline.Num()]) < 1.f)
				{
					Out.Add(FSeg(A, B));
					break;
				}
			}
		}
		return Out;
	}

	bool TryCut(FRandomStream& Rng, const FPoly& Poly, const FPoly& Outline, FPoly& OutLeft, FPoly& OutRight)
	{
		// The piece's long axis, from its two furthest corners.
		FVector2D PA = Poly[0], PB = Poly[0];
		double L = 0.0;
		for (const FVector2D& A : Poly) for (const FVector2D& B : Poly)
		{
			if (Dist(A, B) > L) { L = Dist(A, B); PA = A; PB = B; }
		}
		if (L < 1.0) return false;
		const FVector2D Ax = (PB - PA) / L;
		const FVector2D Px(-Ax.Y, Ax.X);
		double Lo = 1e30, Hi = -1e30, PLo = 1e30, PHi = -1e30;
		for (const FVector2D& P : Poly)
		{
			const double Al = P.X * Ax.X + P.Y * Ax.Y, Ac = P.X * Px.X + P.Y * Px.Y;
			Lo = FMath::Min(Lo, Al); Hi = FMath::Max(Hi, Al);
			PLo = FMath::Min(PLo, Ac); PHi = FMath::Max(PHi, Ac);
		}
		const FVector2D C = Centroid(Poly);
		int32 Kind = WeightedPick(Rng, { CutAcross, CutOffCentre, CutGallery, CutSlant });
		double Ang = 0.0;
		FVector2D Origin = C;

		const TArray<FSeg> Edges = OutsideEdges(Poly, Outline);
		if (Edges.Num() > 0 && Rng.FRand() < PeelChance)
		{
			// Peel: cut along the piece's longest outside wall, so the inner half is surrounded by rooms.
			FSeg E = Edges[0];
			for (const FSeg& S : Edges) if (Dist(S.Key, S.Value) > Dist(E.Key, E.Value)) E = S;
			const double EL = Dist(E.Key, E.Value);
			const FVector2D Eu = (E.Value - E.Key) / EL;
			const FVector2D In(-Eu.Y, Eu.X);
			double Depth = 0.0;
			for (const FVector2D& P : Poly) Depth = FMath::Max(Depth, (P.X - E.Key.X) * In.X + (P.Y - E.Key.Y) * In.Y);
			const double D = Depth * Rng.FRandRange(0.35f, 0.62f);
			Origin = (E.Key + E.Value) * 0.5 + In * D;
			Ang = FMath::Atan2(Eu.Y, Eu.X) + FMath::DegreesToRadians(Rng.FRandRange(-12.f, 12.f));
			Kind = -1;
		}
		if (Kind == 0 || Kind == 1)
		{
			const double T = Kind == 0 ? Rng.FRandRange(0.36f, 0.64f) : (Rng.FRand() < 0.5f ? Rng.FRandRange(0.17f, 0.32f) : Rng.FRandRange(0.68f, 0.83f));
			Ang = FMath::Atan2(Px.Y, Px.X) + FMath::DegreesToRadians(Rng.FRandRange(-28.f, 28.f));
			const double D = Lo + (Hi - Lo) * T;
			const double CC = C.X * Px.X + C.Y * Px.Y;
			Origin = Ax * D + Px * CC;
		}
		else if (Kind == 2)
		{
			const double W = Rng.FRandRange(GalleryMin, GalleryMax);
			if (PHi - PLo < W + 1300.0 || Hi - Lo < 2400.0) return false;
			Ang = FMath::Atan2(Ax.Y, Ax.X) + FMath::DegreesToRadians(Rng.FRandRange(-7.f, 7.f));
			const double Off = Rng.FRand() < 0.5f ? PLo + W : PHi - W;
			Origin = Ax * ((Lo + Hi) * 0.5) + Px * Off;
		}
		else if (Kind == 3)
		{
			Ang = Rng.FRandRange(0.f, PI);
			Origin = C + Ax * (Rng.FRandRange(-0.3f, 0.3f) * (Hi - Lo)) + Px * (Rng.FRandRange(-0.3f, 0.3f) * (PHi - PLo));
		}
		const FVector2D N(-FMath::Sin(Ang), FMath::Cos(Ang));
		OutLeft = Clip(Poly, Origin, N);
		OutRight = Clip(Poly, Origin, -N);
		if (OutLeft.Num() == 0 || OutRight.Num() == 0) return false;
		// A piece may still be big (it'll be cut again), but its corners and walls must already be fine.
		for (const FPoly* Half : { &OutLeft, &OutRight })
		{
			const float A = FFloorPlan::PolygonArea(*Half);
			if (A < MinArea || MinAngleOf(*Half) < MinAngle || 2.f * A / Perimeter(*Half) < MinFatness || ShortWall(*Half)) return false;
			if (Span(*Half) > MaxSpan && A < 2.5f * MinArea) return false;   // too long to be a room, too small to cut again
		}
		return true;
	}

	// ---- Who shares wall with whom ----------------------------------------------------------------
	struct FAdjacency
	{
		TMap<FIntPoint, FSeg> Best;      // (i, j) -> the longest stretch they share, running along i
		TArray<float> Shared;            // total wall each room shares
		TArray<TArray<int32>> Near;      // neighbours
		TArray<TArray<int32>> DoorNear;  // neighbours with a stretch long enough for a door
	};

	FAdjacency Adjacency(const TArray<FPoly>& Polys)
	{
		FAdjacency Adj;
		const int32 N = Polys.Num();
		Adj.Shared.Init(0.f, N);
		Adj.Near.SetNum(N);
		Adj.DoorNear.SetNum(N);
		for (int32 i = 0; i < N; ++i)
		{
			for (int32 j = i + 1; j < N; ++j)
			{
				const TArray<FSeg> Segs = FFloorPlan::SharedSegments(Polys[i], Polys[j]);
				if (Segs.Num() == 0) continue;
				FSeg Best = Segs[0];
				float Total = 0.f;
				for (const FSeg& S : Segs)
				{
					Total += static_cast<float>(Dist(S.Key, S.Value));
					if (Dist(S.Key, S.Value) > Dist(Best.Key, Best.Value)) Best = S;
				}
				Adj.Best.Add(FIntPoint(i, j), Best);
				Adj.Best.Add(FIntPoint(j, i), FSeg(Best.Value, Best.Key));
				Adj.Shared[i] += Total;
				Adj.Shared[j] += Total;
				Adj.Near[i].Add(j);
				Adj.Near[j].Add(i);
				if (Dist(Best.Key, Best.Value) >= MinDoorWall)
				{
					Adj.DoorNear[i].Add(j);
					Adj.DoorNear[j].Add(i);
				}
			}
		}
		return Adj;
	}

	bool Connected(int32 N, const FAdjacency& Adj, const TSet<int32>& Removed)
	{
		int32 First = INDEX_NONE, Alive = 0;
		for (int32 i = 0; i < N; ++i)
		{
			if (!Removed.Contains(i)) { ++Alive; if (First == INDEX_NONE) First = i; }
		}
		if (First == INDEX_NONE) return false;
		TSet<int32> Seen;
		TArray<int32> Stack;
		Seen.Add(First);
		Stack.Add(First);
		while (Stack.Num() > 0)
		{
			const int32 i = Stack.Pop();
			for (int32 j : Adj.DoorNear[i])
			{
				if (!Removed.Contains(j) && !Seen.Contains(j)) { Seen.Add(j); Stack.Add(j); }
			}
		}
		return Seen.Num() == Alive;
	}

	float OuterLength(int32 i, const TArray<FPoly>& Polys, const FAdjacency& Adj)
	{
		return Perimeter(Polys[i]) - Adj.Shared[i];
	}

	struct FWorkRoom
	{
		FPoly Poly;
		int32 Pieces = 1;
		bool bOuter = false;
		int32 Parent = INDEX_NONE;
		int32 Depth = 0;
		TArray<int32> Children;
		FVector2D DoorMid = FVector2D(0.0, 0.0);
		FVector2D DoorDir = FVector2D(1.0, 0.0);
		bool bHasDoor = false;
	};

	int32 RoomAtIn(const TArray<FPoly>& Polys, const FVector2D& P, int32 Skip)
	{
		for (int32 k = 0; k < Polys.Num(); ++k)
		{
			if (k != Skip && FFloorPlan::PointInPolygon(P, Polys[k])) return k;
		}
		return INDEX_NONE;
	}

	/** Does the outline cut into any other room (touching along shared walls is fine)? */
	bool CutsInto(const FPoly& Poly, const TArray<FPoly>& Polys, int32 SkipA, int32 SkipB)
	{
		for (int32 k = 0; k < Polys.Num(); ++k)
		{
			if (k == SkipA || k == SkipB) continue;
			const FPoly& Other = Polys[k];
			for (int32 i = 0; i < Poly.Num(); ++i)
			{
				const FVector2D& P1 = Poly[i];
				const FVector2D& P2 = Poly[(i + 1) % Poly.Num()];
				const double L1 = FMath::Max(1.0, Dist(P1, P2));
				for (int32 j = 0; j < Other.Num(); ++j)
				{
					const FVector2D& Q1 = Other[j];
					const FVector2D& Q2 = Other[(j + 1) % Other.Num()];
					const double L2 = FMath::Max(1.0, Dist(Q1, Q2));
					// A proper crossing: each segment's ends clearly on opposite sides of the other (by over 1 cm).
					const double D1 = Cross(P2 - P1, Q1 - P1) / L1, D2 = Cross(P2 - P1, Q2 - P1) / L1;
					const double D3 = Cross(Q2 - Q1, P1 - Q1) / L2, D4 = Cross(Q2 - Q1, P2 - Q1) / L2;
					if (((D1 > 1.0 && D2 < -1.0) || (D1 < -1.0 && D2 > 1.0)) && ((D3 > 1.0 && D4 < -1.0) || (D3 < -1.0 && D4 > 1.0))) return true;
				}
			}
			// Or a corner well inside the other room.
			for (const FVector2D& P : Poly)
			{
				if (!FFloorPlan::PointInPolygon(P, Other)) continue;
				float Edge = MAX_flt;
				for (int32 j = 0; j < Other.Num(); ++j) Edge = FMath::Min(Edge, PointSeg(P, Other[j], Other[(j + 1) % Other.Num()]));
				if (Edge > 2.f) return true;
			}
		}
		return false;
	}

	/** A wall bowed into a room mustn't pinch it: every point of the bow stays this far from the room's other walls. */
	bool LeavesRoom(const FPoly& Poly, const FVector2D& A, const FVector2D& B, const FPoly& Bow, float Clear)
	{
		auto Part = [&](const FVector2D& P)
		{
			if (Dist(P, A) < 1.0 || Dist(P, B) < 1.0) return true;
			for (const FVector2D& Q : Bow) if (Dist(P, Q) < 1.0) return true;
			return false;
		};
		for (int32 e = 0; e < Poly.Num(); ++e)
		{
			const FVector2D& E0 = Poly[e];
			const FVector2D& E1 = Poly[(e + 1) % Poly.Num()];
			if (Part(E0) || Part(E1)) continue;
			for (const FVector2D& Q : Bow)
			{
				if (PointSeg(Q, E0, E1) < Clear) return false;
			}
		}
		return true;
	}

	template<class FShown> bool OkSoft(const FPoly& P, const FShown& Shown)
	{
		const float A = FFloorPlan::PolygonArea(P);
		return P.Num() >= 3 && P.Num() <= MaxSegments && Shown(P) <= MaxShownWalls && A >= MinArea
			&& FFloorPlan::IsSimple(P) && Span(P) <= MaxSpan && 2.f * A / Perimeter(P) >= MinFatness * 0.9f;
	}
}

// ---------------------------------------------------------------------------------------------
// Public geometry

float FFloorPlan::PolygonArea(const TArray<FVector2D>& P)
{
	double A = 0.0;
	for (int32 i = 0; i < P.Num(); ++i) A += Cross(P[i], P[(i + 1) % P.Num()]);
	return static_cast<float>(A * 0.5);
}

bool FFloorPlan::PointInPolygon(const FVector2D& P, const TArray<FVector2D>& Poly)
{
	bool bInside = false;
	for (int32 i = 0, j = Poly.Num() - 1; i < Poly.Num(); j = i++)
	{
		if (((Poly[i].Y > P.Y) != (Poly[j].Y > P.Y))
			&& (P.X < (Poly[j].X - Poly[i].X) * (P.Y - Poly[i].Y) / (Poly[j].Y - Poly[i].Y) + Poly[i].X))
		{
			bInside = !bInside;
		}
	}
	return bInside;
}

bool FFloorPlan::IsSimple(const TArray<FVector2D>& P)
{
	const int32 N = P.Num();
	auto Turn = [](const FVector2D& O, const FVector2D& A, const FVector2D& B) { return Cross(A - O, B - O); };
	for (int32 i = 0; i < N; ++i)
	{
		const FVector2D& A = P[i];
		const FVector2D& B = P[(i + 1) % N];
		for (int32 j = i + 2; j < N; ++j)
		{
			if (i == 0 && j == N - 1) continue;
			const FVector2D& C = P[j];
			const FVector2D& D = P[(j + 1) % N];
			if ((Turn(A, B, C) > 0) != (Turn(A, B, D) > 0) && (Turn(C, D, A) > 0) != (Turn(C, D, B) > 0)) return false;
		}
	}
	return true;
}

bool FFloorPlan::PolygonsOverlap(const TArray<FVector2D>& A, const TArray<FVector2D>& B)
{
	auto Turn = [](const FVector2D& O, const FVector2D& P, const FVector2D& Q) { return Cross(P - O, Q - O); };
	for (int32 i = 0; i < A.Num(); ++i)
	{
		const FVector2D& P1 = A[i];
		const FVector2D& P2 = A[(i + 1) % A.Num()];
		for (int32 j = 0; j < B.Num(); ++j)
		{
			const FVector2D& Q1 = B[j];
			const FVector2D& Q2 = B[(j + 1) % B.Num()];
			if ((Turn(P1, P2, Q1) > 0) != (Turn(P1, P2, Q2) > 0) && (Turn(Q1, Q2, P1) > 0) != (Turn(Q1, Q2, P2) > 0)) return true;
		}
	}
	return PointInPolygon(A[0], B) || PointInPolygon(B[0], A);
}

TArray<TPair<FVector2D, FVector2D>> FFloorPlan::SharedSegments(const TArray<FVector2D>& A, const TArray<FVector2D>& B)
{
	constexpr double Tol = 1.0;
	TArray<FSeg> Out;
	for (int32 i = 0; i < A.Num(); ++i)
	{
		const FVector2D& P1 = A[i];
		const FVector2D& P2 = A[(i + 1) % A.Num()];
		const double L = Dist(P1, P2);
		if (L < 1e-6) continue;
		const FVector2D U = (P2 - P1) / L;
		for (int32 j = 0; j < B.Num(); ++j)
		{
			const FVector2D& Q1 = B[j];
			const FVector2D& Q2 = B[(j + 1) % B.Num()];
			// On the same line, running the other way (both outlines run counter-clockwise).
			if (FMath::Abs((Q1.X - P1.X) * U.Y - (Q1.Y - P1.Y) * U.X) > Tol || FMath::Abs((Q2.X - P1.X) * U.Y - (Q2.Y - P1.Y) * U.X) > Tol) continue;
			const double T1 = (Q1.X - P1.X) * U.X + (Q1.Y - P1.Y) * U.Y;
			const double T2 = (Q2.X - P1.X) * U.X + (Q2.Y - P1.Y) * U.Y;
			if (T2 >= T1) continue;
			const double Lo = FMath::Max(0.0, T2), Hi = FMath::Min(L, T1);
			if (Hi - Lo > Tol)
			{
				Out.Add(FSeg(P1 + U * Lo, P1 + U * Hi));
			}
		}
	}
	return Out;
}

void FFloorPlan::Triangulate(const TArray<FVector2D>& Poly, TArray<int32>& Out)
{
	// Ear clipping: plenty for rooms of a few dozen corners. A first pass is strict (no other corner may
	// even touch the ear); if it gets stuck on a hair-thin spike, a second pass lets corners sit on the
	// ear's edge; only then is the remainder fanned.
	Out.Reset();
	TArray<int32> Idx;
	for (int32 i = 0; i < Poly.Num(); ++i) Idx.Add(i);
	auto TryClip = [&](bool bStrict)
	{
		for (int32 k = 0; k < Idx.Num(); ++k)
		{
			const int32 I0 = Idx[(k + Idx.Num() - 1) % Idx.Num()], I1 = Idx[k], I2 = Idx[(k + 1) % Idx.Num()];
			const FVector2D& A = Poly[I0];
			const FVector2D& B = Poly[I1];
			const FVector2D& C = Poly[I2];
			const double Turn = Cross(B - A, C - B);
			if (Turn <= (bStrict ? 1e-6 * FMath::Max(1.0, Dist(A, B) * Dist(B, C)) : 0.0)) continue;    // not a convex corner
			bool bEmpty = true;
			for (int32 m : Idx)
			{
				if (m == I0 || m == I1 || m == I2) continue;
				const FVector2D& P = Poly[m];
				if (Dist(P, A) < 0.01 || Dist(P, B) < 0.01 || Dist(P, C) < 0.01) continue;   // the same point twice
				// Signed distances (cm) from each side of the ear; the strict pass counts anything within 1 cm as in.
				const double S1 = Cross(B - A, P - A) / FMath::Max(1e-6, Dist(A, B));
				const double S2 = Cross(C - B, P - B) / FMath::Max(1e-6, Dist(B, C));
				const double S3 = Cross(A - C, P - C) / FMath::Max(1e-6, Dist(C, A));
				const bool bInside = bStrict ? (S1 >= -1.0 && S2 >= -1.0 && S3 >= -1.0) : (S1 > 0 && S2 > 0 && S3 > 0);
				if (bInside) { bEmpty = false; break; }
			}
			if (!bEmpty) continue;
			Out.Add(I0); Out.Add(I1); Out.Add(I2);
			Idx.RemoveAt(k);
			return true;
		}
		return false;
	};
	int32 Guard = 0;
	while (Idx.Num() > 3 && Guard++ < 10000)
	{
		if (!TryClip(true) && !TryClip(false))
		{
			break;   // degenerate: fan the rest
		}
	}
	for (int32 k = 1; k + 1 < Idx.Num(); ++k)
	{
		Out.Add(Idx[0]); Out.Add(Idx[k]); Out.Add(Idx[k + 1]);
	}
}

TArray<FVector2D> FFloorPlan::Inset(const TArray<FVector2D>& P, float D)
{
	// Each wall moves in by D; corners go where neighbouring walls meet (capped at sharp corners).
	const int32 N = P.Num();
	TArray<FVector2D> Out;
	for (int32 i = 0; i < N; ++i)
	{
		const FVector2D& Prev = P[(i + N - 1) % N];
		const FVector2D& Here = P[i];
		const FVector2D& Next = P[(i + 1) % N];
		FVector2D E1 = Here - Prev, E2 = Next - Here;
		E1 /= FMath::Max(1e-6, E1.Size());
		E2 /= FMath::Max(1e-6, E2.Size());
		const FVector2D N1(-E1.Y, E1.X), N2(-E2.Y, E2.X);    // inward (counter-clockwise: inside is on the left)
		FVector2D Bis = N1 + N2;
		const double Len = Bis.Size();
		if (Len < 1e-6)
		{
			Out.Add(Here + N1 * D);
			continue;
		}
		Bis /= Len;
		const double CosHalf = FMath::Max(0.3, Bis.X * N1.X + Bis.Y * N1.Y);
		Out.Add(Here + Bis * (D / CosHalf));
	}
	return Out;
}

bool FFloorPlan::IsSoft(const FVector2D& P) const
{
	return SoftPoints.Contains(FIntPoint(FMath::RoundToInt(P.X * 10.0), FMath::RoundToInt(P.Y * 10.0)));
}

void FFloorPlan::MarkSoft(const FVector2D& P)
{
	SoftPoints.Add(FIntPoint(FMath::RoundToInt(P.X * 10.0), FMath::RoundToInt(P.Y * 10.0)));
}

int32 FFloorPlan::ShownWalls(const FPlanRoom& Room)
{
	int32 Hard = 0;
	for (int32 i = 0; i < Room.Outline.Num(); ++i)
	{
		Hard += Room.Soft.IsValidIndex(i) && Room.Soft[i] ? 0 : 1;
	}
	return FMath::Max(1, Hard);
}

FRoomShape FFloorPlan::Analyse(const TArray<FVector2D>& O, const TArray<bool>& Soft)
{
	FRoomShape Shape;
	const int32 N = O.Num();
	if (N < 3)
	{
		return Shape;
	}
	Shape.Area = PolygonArea(O);
	FVector2D PA = O[0], PB = O[0];
	for (const FVector2D& A : O) for (const FVector2D& B : O)
	{
		if (Dist(A, B) > Shape.Span) { Shape.Span = static_cast<float>(Dist(A, B)); PA = A; PB = B; }
	}
	Shape.Axis = Shape.Span > 1.f ? (PB - PA) / Shape.Span : FVector2D(1.0, 0.0);
	const FVector2D Across(-Shape.Axis.Y, Shape.Axis.X);
	double Lo = 1e30, Hi = -1e30, CLo = 1e30, CHi = -1e30;
	for (const FVector2D& P : O)
	{
		const double Al = P.X * Shape.Axis.X + P.Y * Shape.Axis.Y, Ac = P.X * Across.X + P.Y * Across.Y;
		Lo = FMath::Min(Lo, Al); Hi = FMath::Max(Hi, Al);
		CLo = FMath::Min(CLo, Ac); CHi = FMath::Max(CHi, Ac);
	}
	Shape.Length = static_cast<float>(Hi - Lo);
	// Width as the room feels it: floor area over length (a thin gallery stays thin even if it's slanted).
	Shape.Width = Shape.Length > 1.f ? Shape.Area / Shape.Length : 0.f;
	const float M2 = Shape.Area / 1e4f;
	Shape.SizeClass = M2 < 300.f ? 0 : M2 < 600.f ? 1 : M2 < 1000.f ? 2 : 3;
	Shape.bGallery = Shape.Width < 1100.f && Shape.Length > 3.2f * Shape.Width;

	const TArray<float> Angles = CornerAngles(O);
	for (int32 i = 0; i < N; ++i)
	{
		const bool bSoft = Soft.IsValidIndex(i) && Soft[i];
		const bool bNextSoft = Soft.IsValidIndex((i + 1) % N) && Soft[(i + 1) % N];
		if (!bSoft)
		{
			if (Angles[i] > 190.f) Shape.InsideCorners.Add(i);
			else if (Angles[i] < 165.f) Shape.OutsideCorners.Add(i);
		}
		if (!bSoft && !bNextSoft && Dist(O[i], O[(i + 1) % N]) >= 600.0)
		{
			Shape.LongWalls.Add(i);
		}
	}
	return Shape;
}

// ---------------------------------------------------------------------------------------------
// The floor

bool FFloorPlan::Generate(FRandomStream& Rng, int32 Target)
{
	Rooms.Reset();
	SoftPoints.Reset();
	Boss = INDEX_NONE;
	const int32 Joins = FMath::RoundToInt(Target * JoinShare);
	const int32 Trims = FMath::RoundToInt(Target * TrimShare);
	const int32 Want = Target + Joins + Trims;

	// 1. Cut the footprint into pieces, biggest first (weighted, so some big halls survive).
	const FPoly Outline = Footprint(Rng, Want * PieceArea);
	TArray<FPoly> Pieces;
	Pieces.Add(Outline);
	TSet<int32> Stuck;
	for (int32 Iter = 0; Iter < Want * 40; ++Iter)
	{
		TArray<int32> Must;
		for (int32 k = 0; k < Pieces.Num(); ++k)
		{
			const FPoly& P = Pieces[k];
			if ((PolygonArea(P) > MaxArea || Span(P) > MaxSpan || P.Num() > MaxWalls) && !Stuck.Contains(k)) Must.Add(k);
		}
		if (Pieces.Num() >= Want && Must.Num() == 0) break;
		int32 K;
		if (Must.Num() > 0)
		{
			K = Must[Rng.RandRange(0, Must.Num() - 1)];
		}
		else
		{
			TArray<int32> Open;
			TArray<float> Weights;
			for (int32 k = 0; k < Pieces.Num(); ++k)
			{
				if (!Stuck.Contains(k) && PolygonArea(Pieces[k]) >= 2.f * MinArea)
				{
					Open.Add(k);
					Weights.Add(FMath::Pow(PolygonArea(Pieces[k]) / 1e6f, 1.6f));
				}
			}
			if (Open.Num() == 0) break;
			K = Open[WeightedPick(Rng, Weights)];
		}
		bool bCut = false;
		for (int32 Attempt = 0; Attempt < 40 && !bCut; ++Attempt)
		{
			FPoly L, R;
			if (TryCut(Rng, Pieces[K], Outline, L, R))
			{
				Pieces[K] = L;
				Pieces.Insert(R, K + 1);
				Stuck.Reset();
				bCut = true;
			}
		}
		if (!bCut) Stuck.Add(K);
	}
	for (const FPoly& P : Pieces)
	{
		if (!OkRoom(P)) return false;
	}

	// 2. Knock neighbours together into L, T, Z and U shapes.
	TArray<FWorkRoom> Work;
	for (const FPoly& P : Pieces)
	{
		FWorkRoom& W = Work.AddDefaulted_GetRef();
		W.Poly = P;
	}
	{
		auto Polys = [&]() { TArray<FPoly> Out; for (const FWorkRoom& W : Work) Out.Add(W.Poly); return Out; };
		FAdjacency Adj = Adjacency(Polys());
		for (int32 Iter = 0; Iter < Joins * 30 && Work.Num() > Target + Trims; ++Iter)
		{
			TArray<FIntPoint> Pairs;
			for (const auto& It : Adj.Best)
			{
				const FIntPoint& Key = It.Key;
				if (Key.X < Key.Y && Work[Key.X].Pieces + Work[Key.Y].Pieces <= MaxPieces) Pairs.Add(Key);
			}
			if (Pairs.Num() == 0) break;
			Pairs.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X < B.X || (A.X == B.X && A.Y < B.Y); });   // TMap order isn't stable
			const FIntPoint Pick = Pairs[Rng.RandRange(0, Pairs.Num() - 1)];
			const FPoly Joined = Join(Work[Pick.X].Poly, Work[Pick.Y].Poly);
			if (Joined.Num() == 0 || !OkRoom(Joined, true)) continue;
			// The point is a shape you couldn't get from one cut: mostly keep joins that leave an inward corner.
			if (ReflexCount(Joined) == 0 && Rng.FRand() < 0.9f) continue;
			FWorkRoom Merged;
			Merged.Poly = Joined;
			Merged.Pieces = Work[Pick.X].Pieces + Work[Pick.Y].Pieces;
			Work.RemoveAt(Pick.Y);
			Work.RemoveAt(Pick.X);
			Work.Add(Merged);
			Adj = Adjacency(Polys());
		}
	}

	// 3. Take a few rooms off the edge, keeping everything reachable.
	{
		TArray<FPoly> Polys;
		for (const FWorkRoom& W : Work) Polys.Add(W.Poly);
		const FAdjacency Adj = Adjacency(Polys);
		TArray<int32> Edge;
		for (int32 i = 0; i < Work.Num(); ++i)
		{
			if (OuterLength(i, Polys, Adj) > 100.f) Edge.Add(i);
		}
		Shuffle(Rng, Edge);
		TSet<int32> Removed;
		for (int32 i : Edge)
		{
			if (Removed.Num() >= Trims || Work.Num() - Removed.Num() <= Target) break;
			TSet<int32> Test = Removed;
			Test.Add(i);
			if (Connected(Work.Num(), Adj, Test)) Removed.Add(i);
		}
		TArray<FWorkRoom> Kept;
		for (int32 i = 0; i < Work.Num(); ++i)
		{
			if (!Removed.Contains(i)) Kept.Add(Work[i]);
		}
		Work = Kept;
	}
	TArray<FPoly> Polys;
	for (const FWorkRoom& W : Work) Polys.Add(W.Poly);
	FAdjacency Adj = Adjacency(Polys);
	int32 N = Work.Num();
	for (int32 i = 0; i < N; ++i)
	{
		Work[i].bOuter = OuterLength(i, Polys, Adj) > 100.f;
	}
	if (!Connected(N, Adj, TSet<int32>())) return false;

	// 4. The boss: the biggest room on the outside, grown by a neighbour if it's short of an arena.
	int32 BossIdx = INDEX_NONE;
	for (int32 i = 0; i < N; ++i)
	{
		if (Work[i].bOuter && (BossIdx == INDEX_NONE || PolygonArea(Polys[i]) > PolygonArea(Polys[BossIdx]))) BossIdx = i;
	}
	if (BossIdx == INDEX_NONE) return false;
	if (PolygonArea(Polys[BossIdx]) < BossMinArea)
	{
		TArray<int32> Options = Adj.Near[BossIdx];
		Options.Sort([&](int32 A, int32 B) { return PolygonArea(Polys[A]) > PolygonArea(Polys[B]); });
		bool bGrown = false;
		for (int32 j : Options)
		{
			const FPoly Grown = Join(Polys[BossIdx], Polys[j]);
			if (Grown.Num() == 0 || !OkRoom(Grown, true) || PolygonArea(Grown) < BossMinArea) continue;
			TArray<FWorkRoom> Test;
			for (int32 k = 0; k < N; ++k)
			{
				if (k != BossIdx && k != j) Test.Add(Work[k]);
			}
			FWorkRoom Arena;
			Arena.Poly = Grown;
			Arena.bOuter = true;
			Test.Add(Arena);
			TArray<FPoly> TestPolys;
			for (const FWorkRoom& W : Test) TestPolys.Add(W.Poly);
			const FAdjacency TestAdj = Adjacency(TestPolys);
			if (Connected(Test.Num(), TestAdj, TSet<int32>()))
			{
				Work = Test;
				Polys = TestPolys;
				Adj = TestAdj;
				N = Work.Num();
				BossIdx = N - 1;
				bGrown = true;
				break;
			}
		}
		if (!bGrown) return false;
	}

	// 5. Doors: a tree from the entrance (the room furthest from the boss), the boss last at the far end.
	TArray<int32> FromBoss;
	FromBoss.Init(-1, N);
	FromBoss[BossIdx] = 0;
	{
		TArray<int32> Frontier = { BossIdx };
		while (Frontier.Num() > 0)
		{
			TArray<int32> Next;
			for (int32 i : Frontier)
			{
				for (int32 j : Adj.DoorNear[i])
				{
					if (FromBoss[j] < 0) { FromBoss[j] = FromBoss[i] + 1; Next.Add(j); }
				}
			}
			Frontier = Next;
		}
	}
	int32 StartIdx = INDEX_NONE;
	for (int32 i = 0; i < N; ++i)
	{
		if (i == BossIdx) continue;
		if (StartIdx == INDEX_NONE || FromBoss[i] > FromBoss[StartIdx] || (FromBoss[i] == FromBoss[StartIdx] && Work[i].bOuter && !Work[StartIdx].bOuter))
		{
			StartIdx = i;
		}
	}
	bool bTree = false;
	for (int32 Attempt = 0; Attempt < 300 && !bTree; ++Attempt)
	{
		for (FWorkRoom& W : Work)
		{
			W.Parent = INDEX_NONE; W.Depth = 0; W.Children.Reset(); W.bHasDoor = false;
		}
		// Growing tree: mostly carry on from the newest room (long winding routes), sometimes branch.
		TSet<int32> InTree;
		InTree.Add(StartIdx);
		TArray<int32> Active;
		Active.Add(StartIdx);
		while (Active.Num() > 0)
		{
			const int32 i = Rng.FRand() < 0.7f ? Active.Last() : Active[Rng.RandRange(0, Active.Num() - 1)];
			TArray<int32> Options;
			for (int32 j : Adj.DoorNear[i])
			{
				if (!InTree.Contains(j) && j != BossIdx && Work[i].Children.Num() < 3) Options.Add(j);
			}
			if (Options.Num() == 0)
			{
				Active.Remove(i);
				continue;
			}
			const int32 j = Options[Rng.RandRange(0, Options.Num() - 1)];
			Work[j].Parent = i;
			Work[j].Depth = Work[i].Depth + 1;
			Work[i].Children.Add(j);
			InTree.Add(j);
			Active.Add(j);
		}
		if (InTree.Num() != N - 1) continue;
		int32 Host = INDEX_NONE;
		for (int32 j : Adj.DoorNear[BossIdx])
		{
			if (Work[j].Children.Num() < 3 && (Host == INDEX_NONE || Work[j].Depth > Work[Host].Depth)) Host = j;
		}
		if (Host == INDEX_NONE) continue;
		Work[BossIdx].Parent = Host;
		Work[BossIdx].Depth = Work[Host].Depth + 1;
		Work[Host].Children.Add(BossIdx);
		int32 MaxDepth = 0;
		for (const FWorkRoom& W : Work) MaxDepth = FMath::Max(MaxDepth, W.Depth);
		if (Work[BossIdx].Depth >= MaxDepth) bTree = true;
		else Work[Host].Children.Remove(BossIdx);
	}
	if (!bTree) return false;

	// A doorway somewhere along each parent-child wall, clear of the corners, opening into the child.
	TArray<FVector2D> Doors;
	for (int32 i = 0; i < N; ++i)
	{
		FWorkRoom& W = Work[i];
		if (W.Parent == INDEX_NONE) continue;
		const FSeg& S = Adj.Best[FIntPoint(W.Parent, i)];
		const double L = Dist(S.Key, S.Value);
		const double Along = Rng.FRandRange(PlanDoorWidth * 0.5f + 160.f, static_cast<float>(L) - PlanDoorWidth * 0.5f - 160.f);
		const FVector2D U = (S.Value - S.Key) / L;
		W.DoorMid = S.Key + U * Along;
		W.DoorDir = FVector2D(U.Y, -U.X);      // S runs along the parent (counter-clockwise), so the child is on its right
		W.bHasDoor = true;
		Doors.Add(W.DoorMid);
	}

	// 6. Soften: some walls bow, most corners round off; doorways stay on straight wall.
	auto Shown = [this](const FPoly& P)
	{
		int32 Hard = 0;
		for (const FVector2D& V : P) Hard += IsSoft(V) ? 0 : 1;
		return FMath::Max(1, Hard);
	};
	auto DoorOn = [&](const FVector2D& A, const FVector2D& B)
	{
		for (const FVector2D& D : Doors) if (PointSeg(D, A, B) < 50.f) return true;
		return false;
	};
	auto DoorNearPoint = [&](const FVector2D& P, double Reach)
	{
		for (const FVector2D& D : Doors) if (Dist(D, P) < Reach) return true;
		return false;
	};

	// Bowed walls: shared ones bulge into one room or the other (both rooms follow the curve), outside ones in or out.
	{
		struct FJob { int32 I, J; FVector2D A, B; };
		TArray<FJob> Jobs;
		for (int32 i = 0; i < N; ++i)
		{
			for (int32 j = i + 1; j < N; ++j)
			{
				for (const FSeg& S : SharedSegments(Polys[i], Polys[j])) Jobs.Add({ i, j, S.Key, S.Value });
			}
			for (int32 k = 0; k < Polys[i].Num(); ++k) Jobs.Add({ i, INDEX_NONE, Polys[i][k], Polys[i][(k + 1) % Polys[i].Num()] });
		}
		Shuffle(Rng, Jobs);
		for (const FJob& Job : Jobs)
		{
			const double L = Dist(Job.A, Job.B);
			if (L < 1000.0 || Rng.FRand() > CurveShare || DoorOn(Job.A, Job.B)) continue;
			const FPoly& A = Polys[Job.I];
			if (!OnOneEdge(A, Job.A, Job.B)) continue;      // that stretch has changed since
			const FVector2D U = (Job.B - Job.A) / L;
			if (Job.J == INDEX_NONE)
			{
				bool bClear = true;
				for (double T : { 0.1, 0.5, 0.9 })
				{
					const FVector2D P = Job.A + (Job.B - Job.A) * T + FVector2D(U.Y, -U.X) * 8.0;
					bClear &= RoomAtIn(Polys, P, Job.I) == INDEX_NONE;
				}
				if (!bClear) continue;
			}
			const double Depth = L * Rng.FRandRange(CurveDepthMin, CurveDepthMax) * (Rng.FRand() < 0.5f ? 1.0 : -1.0);
			const int32 Segs = FMath::Clamp(FMath::RoundToInt(L / 450.0), 3, 6);
			const FVector2D Nl(-U.Y, U.X);
			FPoly Pts;
			for (int32 s = 1; s < Segs; ++s)
			{
				const double T = static_cast<double>(s) / Segs;
				Pts.Add(Job.A + (Job.B - Job.A) * T + Nl * (4.0 * Depth * T * (1.0 - T)));
			}
			FPoly A2 = InsertPoint(InsertPoint(A, Job.A), Job.B);
			const int32 IA = NearestIndex(A2, Job.A);
			if (Dist(A2[(IA + 1) % A2.Num()], Job.B) > 1.0) continue;
			for (int32 s = 0; s < Pts.Num(); ++s) A2.Insert(Pts[s], IA + 1 + s);
			for (const FVector2D& P : Pts) MarkSoft(P);
			bool bOk = OkSoft(A2, Shown);
			FPoly B2;
			if (bOk && Job.J != INDEX_NONE)
			{
				B2 = InsertPoint(InsertPoint(Polys[Job.J], Job.A), Job.B);
				const int32 IB = NearestIndex(B2, Job.B);
				if (Dist(B2[(IB + 1) % B2.Num()], Job.A) > 1.0) bOk = false;
				else
				{
					for (int32 s = 0; s < Pts.Num(); ++s) B2.Insert(Pts[Pts.Num() - 1 - s], IB + 1 + s);
					bOk = OkSoft(B2, Shown);
				}
			}
			if (bOk)
			{
				// The room the wall bows into loses floor there; it must keep its passages open.
				if (Depth > 0) bOk = LeavesRoom(A2, Job.A, Job.B, Pts, 500.f);
				else if (Job.J != INDEX_NONE) bOk = LeavesRoom(B2, Job.A, Job.B, Pts, 500.f);
			}
			if (bOk)
			{
				bOk = !CutsInto(A2, Polys, Job.I, Job.J) && (Job.J == INDEX_NONE || !CutsInto(B2, Polys, Job.I, Job.J));   // keep clear of everyone else
			}
			if (!bOk)
			{
				for (const FVector2D& P : Pts) SoftPoints.Remove(FIntPoint(FMath::RoundToInt(P.X * 10.0), FMath::RoundToInt(P.Y * 10.0)));
				continue;
			}
			Polys[Job.I] = A2;
			if (Job.J != INDEX_NONE) Polys[Job.J] = B2;
		}
	}

	// Rounded corners: cut off the inside of a corner along a curve.
	{
		TArray<TPair<int32, FVector2D>> Jobs;
		for (int32 i = 0; i < N; ++i) for (const FVector2D& V : Polys[i]) Jobs.Add(TPair<int32, FVector2D>(i, V));
		Shuffle(Rng, Jobs);
		for (const auto& Job : Jobs)
		{
			const int32 i = Job.Key;
			const FVector2D V = Job.Value;
			if (Rng.FRand() > RoundShare || IsSoft(V)) continue;
			const FPoly& A = Polys[i];
			const int32 K = NearestIndex(A, V);
			if (Dist(A[K], V) > 1.0) continue;
			const FVector2D Up = A[(K + A.Num() - 1) % A.Num()];
			const FVector2D Wn = A[(K + 1) % A.Num()];
			const float Ang = CornerAngles(A)[K];
			if (Ang > 160.f) continue;
			const double R = Rng.FRandRange(RoundRadiusMin, RoundRadiusMax);
			double D = R / FMath::Tan(FMath::DegreesToRadians(Ang) * 0.5);
			D = FMath::Min(D, FMath::Min(0.4 * Dist(Up, V), 0.4 * Dist(V, Wn)));
			if (D < 90.0 || DoorNearPoint(V, D + PlanDoorWidth * 0.5 + 80.0)) continue;
			const FVector2D UU = (Up - V) / Dist(Up, V);
			const FVector2D WW = (Wn - V) / Dist(V, Wn);
			const FVector2D P1 = V + UU * D, P2 = V + WW * D;
			const int32 Steps = Ang < 80.f ? 4 : 3;
			FPoly Arc;
			for (int32 s = 1; s < Steps; ++s)
			{
				const double T = static_cast<double>(s) / Steps;
				Arc.Add(P1 * ((1 - T) * (1 - T)) + V * (2 * T * (1 - T)) + P2 * (T * T));
			}
			FPoly NewA = A;
			NewA.RemoveAt(K);
			FPoly Ins = { P1 };
			Ins.Append(Arc);
			Ins.Add(P2);
			for (int32 s = 0; s < Ins.Num(); ++s) NewA.Insert(Ins[s], K + s);
			for (const FVector2D& P : Arc) MarkSoft(P);
			auto Undo = [&]() { for (const FVector2D& P : Arc) SoftPoints.Remove(FIntPoint(FMath::RoundToInt(P.X * 10.0), FMath::RoundToInt(P.Y * 10.0))); };
			if (!OkSoft(NewA, Shown)) { Undo(); continue; }

			// The sliver cut off the corner belongs to no room: it's solid wall between this room's curve and
			// the neighbours' straight walls (which don't change, so they never get a thin spike).
			TMap<int32, FPoly> Updates;
			Updates.Add(i, NewA);
			for (const auto& U : Updates) Polys[U.Key] = U.Value;
		}
	}

	// 7. Hand over, the entrance first and parents before children (breadth first).
	TArray<int32> Order = { StartIdx };
	for (int32 k = 0; k < Order.Num(); ++k)
	{
		for (int32 c : Work[Order[k]].Children) Order.Add(c);
	}
	if (Order.Num() != N) return false;
	TArray<int32> NewIndex;
	NewIndex.Init(INDEX_NONE, N);
	for (int32 k = 0; k < N; ++k) NewIndex[Order[k]] = k;
	for (int32 k = 0; k < N; ++k)
	{
		const FWorkRoom& W = Work[Order[k]];
		FPlanRoom& R = Rooms.AddDefaulted_GetRef();
		R.Outline = Polys[Order[k]];
		for (const FVector2D& P : R.Outline) R.Soft.Add(IsSoft(P));
		R.Area = PolygonArea(R.Outline);
		R.bOuter = W.bOuter;
		R.Pieces = W.Pieces;
		R.Parent = W.Parent == INDEX_NONE ? INDEX_NONE : NewIndex[W.Parent];
		R.Depth = W.Depth;
		for (int32 c : W.Children) R.Children.Add(NewIndex[c]);
		R.DoorMid = W.DoorMid;
		R.DoorDir = W.DoorDir;

		// The roomiest spot: a 1 m grid search, then a finer one around the best.
		double MinX = 1e30, MinY = 1e30, MaxX = -1e30, MaxY = -1e30;
		for (const FVector2D& P : R.Outline)
		{
			MinX = FMath::Min(MinX, P.X); MaxX = FMath::Max(MaxX, P.X);
			MinY = FMath::Min(MinY, P.Y); MaxY = FMath::Max(MaxY, P.Y);
		}
		auto Clearance = [&](const FVector2D& P)
		{
			float M = MAX_flt;
			for (int32 e = 0; e < R.Outline.Num(); ++e) M = FMath::Min(M, PointSeg(P, R.Outline[e], R.Outline[(e + 1) % R.Outline.Num()]));
			return M;
		};
		FVector2D Best = Centroid(R.Outline);
		float BestC = PointInPolygon(Best, R.Outline) ? Clearance(Best) : 0.f;
		for (double X = MinX; X <= MaxX; X += 100.0)
		{
			for (double Y = MinY; Y <= MaxY; Y += 100.0)
			{
				const FVector2D P(X, Y);
				if (!PointInPolygon(P, R.Outline)) continue;
				const float C = Clearance(P);
				if (C > BestC) { BestC = C; Best = P; }
			}
		}
		for (double DX = -50.0; DX <= 50.0; DX += 10.0)
		{
			for (double DY = -50.0; DY <= 50.0; DY += 10.0)
			{
				const FVector2D P = Best + FVector2D(DX, DY);
				if (!PointInPolygon(P, R.Outline)) continue;
				const float C = Clearance(P);
				if (C > BestC) { BestC = C; Best = P; }
			}
		}
		R.Heart = Best;
		R.HeartClearance = BestC;
	}
	Boss = NewIndex[BossIdx];
	return true;
}

bool FFloorPlan::FindOutsideSite(int32 RoomIndex, float GapWidth, float Width, float Depth, FRandomStream& Rng,
	const TArray<TArray<FVector2D>>& Avoid, FOutsideSite& Out) const
{
	if (!Rooms.IsValidIndex(RoomIndex))
	{
		return false;
	}
	const FPlanRoom& R = Rooms[RoomIndex];
	TArray<FVector2D> DoorPoints;
	for (const FPlanRoom& Other : Rooms)
	{
		if (Other.Parent != INDEX_NONE) DoorPoints.Add(Other.DoorMid);
	}
	TArray<int32> Edges;
	for (int32 e = 0; e < R.Outline.Num(); ++e) Edges.Add(e);
	TArray<int32> Order = Edges;
	for (int32 i = Order.Num() - 1; i > 0; --i) Order.Swap(i, Rng.RandRange(0, i));
	for (int32 e : Order)
	{
		const FVector2D A = R.Outline[e];
		const FVector2D B = R.Outline[(e + 1) % R.Outline.Num()];
		const double L = Dist(A, B);
		if (L < Width + 200.0) continue;
		const FVector2D U = (B - A) / L;
		const FVector2D OutN(U.Y, -U.X);
		for (int32 Spot = 0; Spot < 4; ++Spot)
		{
			// Somewhere along the wall with a little stone either side.
			const double Along = Rng.FRandRange(Width * 0.5f + 100.f, static_cast<float>(L) - Width * 0.5f - 100.f);
			const FVector2D Mid = A + U * Along;
			bool bDoor = false;
			for (const FVector2D& D : DoorPoints)
			{
				bDoor |= PointSeg(D, Mid - U * (Width * 0.5 + 300.0), Mid + U * (Width * 0.5 + 300.0)) < 60.f;   // on this wall
				bDoor |= Dist(D, Mid) < GapWidth * 0.5 + PlanDoorWidth * 0.5 + 350.0;                               // or round the corner
			}
			if (bDoor) continue;
			// The space behind: Width along the wall, Depth out from it.
			TArray<FVector2D> Behind = { Mid + U * (Width * 0.5), Mid - U * (Width * 0.5), Mid - U * (Width * 0.5) + OutN * Depth, Mid + U * (Width * 0.5) + OutN * Depth };
			// (counter-clockwise: walking along the wall backwards, then out and across)
			if (PolygonArea(Behind) < 0.f) Algo::Reverse(Behind);
			// Test a slightly bigger copy, lifted off this room's wall so touching it doesn't count.
			TArray<FVector2D> Probe = { Mid + U * (Width * 0.5 + 40.0) + OutN * 20.0, Mid - U * (Width * 0.5 + 40.0) + OutN * 20.0,
				Mid - U * (Width * 0.5 + 40.0) + OutN * (Depth + 80.0), Mid + U * (Width * 0.5 + 40.0) + OutN * (Depth + 80.0) };
			bool bClear = true;
			for (int32 k = 0; k < Rooms.Num() && bClear; ++k) bClear &= !PolygonsOverlap(Probe, Rooms[k].Outline);
			for (const TArray<FVector2D>& Other : Avoid) bClear &= !PolygonsOverlap(Probe, Other);
			if (!bClear) continue;
			Out.Room = RoomIndex;
			Out.A = Mid - U * (GapWidth * 0.5);
			Out.B = Mid + U * (GapWidth * 0.5);
			Out.Out = OutN;
			Out.Behind = Behind;
			return true;
		}
	}
	return false;
}
