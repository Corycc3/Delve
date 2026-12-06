#include "DelveNav.h"
#include "Algo/Reverse.h"

namespace
{
	float NavCross(const FVector2D& A, const FVector2D& B)
	{
		return static_cast<float>(A.X * B.Y - A.Y * B.X);
	}

	/** Signed area: positive for counter-clockwise. */
	float NavSignedArea(const TArray<FVector2D>& Poly)
	{
		float Sum = 0.f;
		for (int32 i = 0; i < Poly.Num(); ++i)
		{
			Sum += NavCross(Poly[i], Poly[(i + 1) % Poly.Num()]);
		}
		return Sum * 0.5f;
	}

	bool NavSegmentsCross(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D)
	{
		const float D1 = NavCross(B - A, C - A), D2 = NavCross(B - A, D - A);
		const float D3 = NavCross(D - C, A - C), D4 = NavCross(D - C, B - C);
		return ((D1 > 0.f) != (D2 > 0.f)) && ((D3 > 0.f) != (D4 > 0.f));
	}

	FVector2D NavSafeNormal(const FVector2D& V)
	{
		const double Len = FMath::Sqrt(V.X * V.X + V.Y * V.Y);
		return Len > 1e-6 ? FVector2D(V.X / Len, V.Y / Len) : FVector2D(0.0, 0.0);
	}
}

// ---------------------------------------------------------------------------------------------
// Geometry

bool FDelveNav::PointInPolygon(const FVector2D& P, const TArray<FVector2D>& Poly)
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

float FDelveNav::PointSegmentDistance(const FVector2D& P, const FVector2D& A, const FVector2D& B)
{
	const FVector2D AB = B - A;
	const double LenSq = AB.X * AB.X + AB.Y * AB.Y;
	double T = LenSq > 0.0 ? ((P.X - A.X) * AB.X + (P.Y - A.Y) * AB.Y) / LenSq : 0.0;
	T = FMath::Clamp(T, 0.0, 1.0);
	const FVector2D Closest(A.X + AB.X * T, A.Y + AB.Y * T);
	return static_cast<float>(FVector2D::Distance(P, Closest));
}

float FDelveNav::SegmentDistance(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D)
{
	if (NavSegmentsCross(A, B, C, D))
	{
		return 0.f;
	}
	return FMath::Min(FMath::Min(PointSegmentDistance(A, C, D), PointSegmentDistance(B, C, D)),
		FMath::Min(PointSegmentDistance(C, A, B), PointSegmentDistance(D, A, B)));
}

// ---------------------------------------------------------------------------------------------
// Building

void FDelveNav::Reset()
{
	Outline.Reset();
	Obstacles.Reset();
	Walls.Reset();
	CornerPoints.Reset();
	CornerDirs.Reset();
	CornerSpread.Reset();
	Graphs.Reset();
}

void FDelveNav::AddLoop(const TArray<FVector2D>& InPoly, bool bSolid)
{
	// Work in a known winding: the outline counter-clockwise (walkable on the left of each wall), each
	// obstacle clockwise (so walkable is on the left of its walls too). Then one rule finds every corner
	// that juts into the walkable space: a right turn when walking along with walkable on the left.
	TArray<FVector2D> Poly = InPoly;
	const bool bCCW = NavSignedArea(Poly) > 0.f;
	if (bCCW == bSolid)
	{
		Algo::Reverse(Poly);
	}
	const int32 N = Poly.Num();
	for (int32 i = 0; i < N; ++i)
	{
		Walls.Add({ Poly[i], Poly[(i + 1) % N] });
	}
	for (int32 i = 0; i < N; ++i)
	{
		const FVector2D& Prev = Poly[(i + N - 1) % N];
		const FVector2D& Here = Poly[i];
		const FVector2D& Next = Poly[(i + 1) % N];
		const FVector2D In1 = Here - Prev;
		const FVector2D In2 = Next - Here;
		if (NavCross(In1, In2) >= 0.f)
		{
			continue;   // a left turn: an inside corner of the walkable space, nothing to go round
		}
		// Walkable-side normals of the two walls (left of travel), averaged: the way out from the corner.
		const FVector2D N1 = NavSafeNormal(FVector2D(-In1.Y, In1.X));
		const FVector2D N2 = NavSafeNormal(FVector2D(-In2.Y, In2.X));
		const FVector2D Bisector = NavSafeNormal(N1 + N2);
		CornerPoints.Add(Here);
		CornerDirs.Add(Bisector);
		CornerSpread.Add(static_cast<float>(Bisector.X * N1.X + Bisector.Y * N1.Y));
	}
	Graphs.Reset();
}

void FDelveNav::SetOutline(const TArray<FVector2D>& InOutline)
{
	Reset();
	Outline = InOutline;
	if (NavSignedArea(Outline) < 0.f)
	{
		Algo::Reverse(Outline);
	}
	AddLoop(Outline, false);
}

void FDelveNav::AddObstacle(const TArray<FVector2D>& Polygon)
{
	if (Polygon.Num() < 3)
	{
		return;
	}
	Obstacles.Add(Polygon);
	AddLoop(Polygon, true);
}

void FDelveNav::RemoveFirstObstacles(int32 Count)
{
	Count = FMath::Clamp(Count, 0, Obstacles.Num());
	if (Count == 0)
	{
		return;
	}
	const TArray<FVector2D> KeepOutline = Outline;
	TArray<TArray<FVector2D>> Keep;
	for (int32 i = Count; i < Obstacles.Num(); ++i) Keep.Add(Obstacles[i]);
	SetOutline(KeepOutline);
	for (const TArray<FVector2D>& Poly : Keep) AddObstacle(Poly);
}

void FDelveNav::AddCircle(const FVector2D& Centre, float Radius, int32 Sides)
{
	// Circumscribed, so the polygon fully covers the round pillar.
	const float R = Radius / FMath::Cos(PI / Sides);
	TArray<FVector2D> Poly;
	for (int32 i = 0; i < Sides; ++i)
	{
		const float A = 2.f * PI * i / Sides;
		Poly.Add(Centre + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R);
	}
	AddObstacle(Poly);
}

void FDelveNav::AddBox(const FVector2D& Centre, const FVector2D& Half)
{
	AddObstacle({ Centre + FVector2D(-Half.X, -Half.Y), Centre + FVector2D(Half.X, -Half.Y),
		Centre + FVector2D(Half.X, Half.Y), Centre + FVector2D(-Half.X, Half.Y) });
}

// ---------------------------------------------------------------------------------------------
// Queries

bool FDelveNav::CanStand(const FVector2D& P, float Radius) const
{
	if (!HasOutline() || !PointInPolygon(P, Outline))
	{
		return false;
	}
	for (const TArray<FVector2D>& Obstacle : Obstacles)
	{
		if (PointInPolygon(P, Obstacle))
		{
			return false;
		}
	}
	for (const FWall& Wall : Walls)
	{
		if (PointSegmentDistance(P, Wall.A, Wall.B) < Radius)
		{
			return false;
		}
	}
	return true;
}

bool FDelveNav::IsDeepInside(const FVector2D& P, float WallClearance) const
{
	if (!HasOutline() || !PointInPolygon(P, Outline))
	{
		return false;
	}
	for (const TArray<FVector2D>& Obstacle : Obstacles)
	{
		if (PointInPolygon(P, Obstacle))
		{
			return false;
		}
	}
	for (int32 i = 0; i < Outline.Num(); ++i)
	{
		if (PointSegmentDistance(P, Outline[i], Outline[(i + 1) % Outline.Num()]) < WallClearance)
		{
			return false;
		}
	}
	return true;
}

bool FDelveNav::IsClear(const FVector2D& A, const FVector2D& B, float Radius) const
{
	for (const FWall& Wall : Walls)
	{
		if (SegmentDistance(A, B, Wall.A, Wall.B) < Radius)
		{
			return false;
		}
	}
	// Clear of every wall and starting inside means the whole line is inside.
	return PointInPolygon(A, Outline);
}

FVector2D FDelveNav::NearestStandable(const FVector2D& P, float Radius) const
{
	if (CanStand(P, Radius))
	{
		return P;
	}
	// Spiral outwards a few rings; rooms are small, so this always finds somewhere close. First only spots
	// in plain view of P, so a body by a thin wall (a balcony's edge) stays on its own side of it; then any.
	const bool bSeeing = CanStand(P, 1.f);
	for (int32 Pass = bSeeing ? 0 : 1; Pass < 2; ++Pass)
	{
		for (float Ring = 25.f; Ring <= 1200.f; Ring += 25.f)
		{
			const int32 Steps = FMath::Max(8, FMath::RoundToInt(Ring / 20.f));
			for (int32 s = 0; s < Steps; ++s)
			{
				const float Ang = 2.f * PI * s / Steps;
				const FVector2D Q = P + FVector2D(FMath::Cos(Ang), FMath::Sin(Ang)) * Ring;
				if (CanStand(Q, Radius) && (Pass == 1 || IsClear(P, Q, 1.f)))
				{
					return Q;   // (every spot on a ring is as near as the others: the first will do)
				}
			}
		}
	}
	return P;
}

const FDelveNav::FGraph& FDelveNav::GraphFor(float Radius) const
{
	const float Key = FMath::RoundToFloat(Radius / 10.f) * 10.f;
	for (const FGraph& G : Graphs)
	{
		if (G.Radius == Key)
		{
			return G;
		}
	}
	FGraph& G = Graphs.AddDefaulted_GetRef();
	G.Radius = Key;
	// Each jutting corner, pushed out far enough that the body can stand there and turn past it.
	// Each node sits out from its corner far enough to be that clear of BOTH walls meeting there (on the
	// bisector of a square corner that's clearance x 1.41 from the tip), so the straight run from one
	// corner's node to the next along a wall keeps its distance. In a tight spot (a pillar close to a
	// wall) that can land too near something else, so try smaller margins down to just clearing it.
	for (int32 i = 0; i < CornerPoints.Num(); ++i)
	{
		const float Spread = FMath::Max(0.25f, CornerSpread[i]);   // cos of the angle between bisector and each wall's normal
		for (const float Clearance : { Key * 1.2f + 12.f, Key * 1.08f + 6.f, Key * 1.01f + 2.f })
		{
			const FVector2D Node = CornerPoints[i] + CornerDirs[i] * (Clearance / Spread);
			if (CanStand(Node, Key * 0.98f))
			{
				G.Corners.Add(Node);
				break;
			}
		}
	}
	G.Links.SetNum(G.Corners.Num());
	for (int32 i = 0; i < G.Corners.Num(); ++i)
	{
		for (int32 j = i + 1; j < G.Corners.Num(); ++j)
		{
			if (IsClear(G.Corners[i], G.Corners[j], Key * 0.98f))
			{
				G.Links[i].Add(j);
				G.Links[j].Add(i);
			}
		}
	}
	return G;
}

bool FDelveNav::FindPath(const FVector2D& InFrom, const FVector2D& InTo, float Radius, TArray<FVector2D>& OutPath) const
{
	OutPath.Reset();
	if (!HasOutline())
	{
		return false;
	}
	// A body pressed against a wall, or a target tucked into a corner, is moved to the nearest spot it fits.
	const FVector2D From = NearestStandable(InFrom, Radius * 0.9f);
	const FVector2D To = NearestStandable(InTo, Radius);
	if (IsClear(From, To, Radius * 0.95f))
	{
		OutPath.Add(To);
		return true;
	}

	const FGraph& G = GraphFor(Radius);
	const int32 NumC = G.Corners.Num();
	const int32 StartNode = NumC, GoalNode = NumC + 1;
	auto Pos = [&](int32 Node) { return Node == StartNode ? From : Node == GoalNode ? To : G.Corners[Node]; };

	// Who the start and the goal can see.
	TArray<int32> FromLinks, ToLinks;
	for (int32 i = 0; i < NumC; ++i)
	{
		if (IsClear(From, G.Corners[i], Radius * 0.9f)) FromLinks.Add(i);
		if (IsClear(To, G.Corners[i], Radius * 0.95f)) ToLinks.Add(i);
	}
	TArray<bool> SeesGoal;
	SeesGoal.Init(false, NumC);
	for (int32 i : ToLinks) SeesGoal[i] = true;

	// A* over corners.
	TArray<float> Cost, Estimate;
	TArray<int32> Came;
	TArray<bool> Done;
	Cost.Init(MAX_flt, NumC + 2);
	Estimate.Init(MAX_flt, NumC + 2);
	Came.Init(INDEX_NONE, NumC + 2);
	Done.Init(false, NumC + 2);
	Cost[StartNode] = 0.f;
	Estimate[StartNode] = static_cast<float>(FVector2D::Distance(From, To));
	while (true)
	{
		int32 Cur = INDEX_NONE;
		float Best = MAX_flt;
		for (int32 n = 0; n < NumC + 2; ++n)
		{
			if (!Done[n] && Estimate[n] < Best)
			{
				Best = Estimate[n];
				Cur = n;
			}
		}
		if (Cur == INDEX_NONE)
		{
			return false;   // no way through
		}
		if (Cur == GoalNode)
		{
			break;
		}
		Done[Cur] = true;
		auto Relax = [&](int32 Next)
		{
			if (Done[Next]) return;
			const float C = Cost[Cur] + static_cast<float>(FVector2D::Distance(Pos(Cur), Pos(Next)));
			if (C < Cost[Next])
			{
				Cost[Next] = C;
				Came[Next] = Cur;
				Estimate[Next] = C + static_cast<float>(FVector2D::Distance(Pos(Next), To));
			}
		};
		if (Cur == StartNode)
		{
			for (int32 n : FromLinks) Relax(n);
		}
		else
		{
			for (int32 n : G.Links[Cur]) Relax(n);
			if (SeesGoal[Cur]) Relax(GoalNode);
		}
	}
	for (int32 n = GoalNode; n != StartNode && n != INDEX_NONE; n = Came[n])
	{
		OutPath.Insert(Pos(n), 0);
	}
	return OutPath.Num() > 0;
}
