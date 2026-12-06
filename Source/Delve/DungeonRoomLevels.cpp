// A dungeon room: balconies and pits (DelveLevels), planned before the room is dressed, opened after it.
#include "DungeonRoom.h"
#include "DungeonRoomShared.h"
#include "EnemyCatalog.h"
#include "DungeonGenerator.h"
#include "DelveFloorPlan.h"
#include "Components/InstancedStaticMeshComponent.h"

namespace
{
	/** Shortest distance from a rectangle to a segment (0 if they touch). */
	float RectSegDist(const DelveLevels::FRect& R, const FVector2D& A, const FVector2D& B)
	{
		if (R.Contains(A) || R.Contains(B))
		{
			return 0.f;
		}
		const TArray<FVector2D> P = R.Poly();
		float Best = 1e9f;
		for (int32 e = 0; e < 4; ++e)
		{
			Best = FMath::Min(Best, FDelveNav::SegmentDistance(P[e], P[(e + 1) % 4], A, B));
		}
		return Best;
	}

	/** The floor kept clear at the open end of a flight. */
	DelveLevels::FRect ApronOf(const DelveLevels::FFlight& Fl)
	{
		DelveLevels::FRect Foot;
		Foot.U = Fl.OutDir();
		Foot.HU = DelveLevels::Apron * 0.5f;
		Foot.HV = Fl.Area.HV;
		Foot.C = Fl.FloorEnd() + Foot.U * Foot.HU;
		return Foot;
	}

	constexpr float LevelChance = 0.4f;        // of an ordinary combat room (not a set piece)
	constexpr float SecondLevelChance = 0.35f; // a big room may have a balcony and a pit
	constexpr float PitChance = 0.4f;          // a pit rather than a balcony
}

void ADungeonRoom::PlanLevels()
{
	using namespace DelveLevels;
	Levels = FLevels();
	ReservedObstacles = 0;
	if (RoomType != ERoomType::Normal || SetPiece != DelveProps::ESetPiece::None || !Nav.HasOutline() || FMath::FRand() >= LevelChance)
	{
		return;
	}
	const int32 N = Outline.Num();
	auto Curved = [&](int32 e) { return (Soft.IsValidIndex(e) && Soft[e]) || (Soft.IsValidIndex((e + 1) % N) && Soft[(e + 1) % N]); };

	auto RollBalcony = [&](FFeature& Out)
	{
		if (Shape.LongWalls.Num() == 0) return false;
		const int32 e = Shape.LongWalls[FMath::RandRange(0, Shape.LongWalls.Num() - 1)];
		if (Curved(e)) return false;
		const FVector2D A = Outline[e], B = Outline[(e + 1) % N];
		const float L = static_cast<float>(FVector2D::Distance(A, B));
		const float Flight = FlightLength(LedgeHeight);
		// The stretches of this wall clear of its doorways (and secret walls), 3 m either side.
		const FVector2D Along = (B - A) / L;
		TArray<FVector2D> Free = { FVector2D(120.0, L - 120.0) };
		for (const FRoomWallGap& Gap : Gaps)
		{
			if (FMath::Abs(DelveRoomGeo::Perp(Along).X * (Gap.A - A).X + DelveRoomGeo::Perp(Along).Y * (Gap.A - A).Y) > 40.0
				|| FMath::Abs(DelveRoomGeo::Perp(Along).X * (Gap.B - A).X + DelveRoomGeo::Perp(Along).Y * (Gap.B - A).Y) > 40.0) continue;
			const double T0 = FMath::Min(FVector2D::DotProduct(Gap.A - A, Along), FVector2D::DotProduct(Gap.B - A, Along)) - 300.0;
			const double T1 = FMath::Max(FVector2D::DotProduct(Gap.A - A, Along), FVector2D::DotProduct(Gap.B - A, Along)) + 300.0;
			TArray<FVector2D> Next;
			for (const FVector2D& Iv : Free)
			{
				if (T1 <= Iv.X || T0 >= Iv.Y) { Next.Add(Iv); continue; }
				if (T0 > Iv.X) Next.Add(FVector2D(Iv.X, T0));
				if (T1 < Iv.Y) Next.Add(FVector2D(T1, Iv.Y));
			}
			Free = Next;
		}
		if (Free.Num() == 0) return false;
		const FVector2D Span = Free[FMath::RandRange(0, Free.Num() - 1)];
		const int32 Mode = FMath::RandRange(0, 3);   // stairs past its far end, its near end, out of its face, or both ends
		const float AtEnd = (Mode == 0 || Mode == 3) ? Flight : 0.f, AtStart = (Mode == 1 || Mode == 3) ? Flight : 0.f;
		const float Deep = FMath::FRandRange(320.f, 440.f);
		const float Room = static_cast<float>(Span.Y - Span.X);
		float Length = FMath::FRandRange(500.f, 1300.f);
		Length = FMath::Min(Length, Room - AtEnd - AtStart);
		if (Length < (Mode == 2 ? FlightWidth + 240.f : 450.f)) return false;
		const float Lo = static_cast<float>(Span.X) + AtStart, Hi = static_cast<float>(Span.Y) - AtEnd - Length;
		if (Hi < Lo) return false;
		const float Start = FMath::FRandRange(Lo, Hi);
		const int32 Bits = Mode == 0 ? 1 : Mode == 1 ? 2 : Mode == 2 ? 4 : 3;
		const float FrontAt = FMath::FRandRange(Start + FlightWidth * 0.5f + 80.f, Start + Length - FlightWidth * 0.5f - 80.f);
		Out = MakeBalcony(A, B, DelveRoomGeo::HalfWall, Start, Start + Length, Deep, Bits, FrontAt);
		Out.Wall = e;
		return true;
	};

	auto RollPit = [&](FFeature& Out)
	{
		// Square to the room's longest straight wall.
		double Longest = 0.0;
		FVector2D Dir(1.0, 0.0);
		for (int32 e = 0; e < N; ++e)
		{
			const double L = FVector2D::Distance(Outline[e], Outline[(e + 1) % N]);
			if (!Curved(e) && L > Longest) { Longest = L; Dir = (Outline[(e + 1) % N] - Outline[e]) / L; }
		}
		const FVector2D U = FMath::RandBool() ? Dir : DelveRoomGeo::Perp(Dir);
		const float HU = FMath::FRandRange(300.f, 480.f), HV = FMath::FRandRange(260.f, 400.f);
		int32 Bits = 1 << FMath::RandRange(0, 3);
		const bool bPair = HU >= 400.f && FMath::RandBool();   // a big pit: stairs down from both long sides, at opposite ends
		if (bPair) Bits = 1 | 2;
		const float EdgeHalf = (Bits & 3) ? HU : HV;
		const float Slack = FMath::Max(0.f, EdgeHalf - FlightWidth * 0.5f - 60.f);
		const float Offset = bPair ? FMath::FRandRange(FMath::Min(FlightWidth * 0.5f + 60.f, Slack), Slack) : FMath::FRandRange(-Slack, Slack);
		double MinX = 1e30, MinY = 1e30, MaxX = -1e30, MaxY = -1e30;
		for (const FVector2D& P : Outline) { MinX = FMath::Min(MinX, P.X); MaxX = FMath::Max(MaxX, P.X); MinY = FMath::Min(MinY, P.Y); MaxY = FMath::Max(MaxY, P.Y); }
		const FVector2D C(FMath::FRandRange(MinX, MaxX), FMath::FRandRange(MinY, MaxY));
		if (!Nav.CanStand(C, FMath::Min(HU, HV))) return false;
		Out = MakePit(C, U, HU, HV, Bits, Offset);
		return true;
	};

	const int32 Want = (Shape.SizeClass >= 2 && FMath::FRand() < SecondLevelChance) ? 2 : 1;
	const bool bPitFirst = FMath::FRand() < PitChance;
	for (int32 n = 0; n < Want; ++n)
	{
		const bool bPit = (n == 0) == bPitFirst;
		for (int32 Try = 0; Try < 40; ++Try)
		{
			FFeature F;
			if ((bPit ? RollPit(F) : RollBalcony(F)) && LevelFits(F))
			{
				Levels.Features.Add(F);
				break;
			}
		}
	}
	// Until the room is dressed, the levels are solid ground nothing else may stand on.
	for (const TArray<FVector2D>& Poly : Levels.Reserved())
	{
		Nav.AddObstacle(Poly);
	}
	ReservedObstacles = Nav.NumObstacles();
}

bool ADungeonRoom::LevelFits(const DelveLevels::FFeature& F) const
{
	using namespace DelveLevels;
	const TArray<FVector2D>& Walk = Nav.GetOutline();
	TArray<FRect> Rects = { F.Area };
	TArray<FRect> Aprons;
	for (const FFlight& Fl : F.Flights)
	{
		Rects.Add(Fl.Area);
		Aprons.Add(ApronOf(Fl));
	}
	// Wholly inside the walls (sampled every 40 cm), with no corner of the room poking in.
	for (const TArray<FRect>* Set : { &Rects, &Aprons })
	{
		for (const FRect& R : *Set)
		{
			const int32 NU = FMath::CeilToInt(2.f * R.HU / 40.f), NV = FMath::CeilToInt(2.f * R.HV / 40.f);
			for (int32 i = 0; i <= NU; ++i)
			{
				for (int32 j = 0; j <= NV; ++j)
				{
					if (!FDelveNav::PointInPolygon(R.At(-R.HU + 2.f + (2.f * R.HU - 4.f) * i / NU, -R.HV + 2.f + (2.f * R.HV - 4.f) * j / NV), Walk)) return false;
				}
			}
			for (const FVector2D& W : Walk)
			{
				if (R.Contains(W, -2.f)) return false;
			}
			// Doorways and secret walls keep a clear landing.
			for (const FRoomWallGap& Gap : Gaps)
			{
				if (RectSegDist(R, Gap.A, Gap.B) < (Set == &Rects ? 300.f : 150.f)) return false;
			}
			// Clear of the square pillars at corners jutting into the room, and of the room's heart (where
			// the rune plates lie, and the room's own ways are measured from).
			for (int32 c : Shape.InsideCorners)
			{
				if (R.Contains(Outline[c], 150.f)) return false;
			}
			if (R.Contains(FVector2D(0.0, 0.0), Secret == ESecretKind::RunePlates ? 750.f : 250.f)) return false;
			// Clear of the other levels.
			for (const FFeature& G : Levels.Features)
			{
				if (FFloorPlan::PolygonsOverlap(R.Poly(250.f), G.Area.Poly())) return false;
				for (const FFlight& Fl : G.Flights)
				{
					if (FFloorPlan::PolygonsOverlap(R.Poly(150.f), Fl.Area.Poly()) || FFloorPlan::PolygonsOverlap(R.Poly(), ApronOf(Fl).Poly())) return false;
				}
			}
		}
	}
	// A pit keeps its distance from the pits in rooms already built (the floor's collision is cut round each
	// pit in a cell of its own).
	if (F.Kind == EKind::Pit && Generator.IsValid() && Generator->GetNodes().IsValidIndex(NodeIndex))
	{
		const TArray<FDungeonNode>& Nodes = Generator->GetNodes();
		FRect Mine = F.Area;
		Mine.C += Nodes[NodeIndex].Heart;
		for (int32 j = 0; j < Nodes.Num(); ++j)
		{
			const ADungeonRoom* Other = j == NodeIndex ? nullptr : Nodes[j].Room.Get();
			if (!Other) continue;
			for (FRect Pit : Other->GetLevels().Holes())
			{
				Pit.C += Nodes[j].Heart;
				if (!PitsApart(Mine, Pit)) return false;
			}
		}
	}
	// Every part of it can be walked to by its stairs alone (its drops walled off), from the floor at the
	// foot of any of them.
	{
		FLevels Just;
		Just.Features.Add(F);
		FDelveNav Walled = Nav;
		for (const FCliff& C : Just.Cliffs()) Walled.AddObstacle(CliffStrip(C));
		for (const FCliff& Run : Parapets(Just.Features[0])) Walled.AddObstacle(ParapetStrip(Run));
		const TArray<FVector2D> Feet = Just.Approaches();
		if (Feet.Num() == 0) return false;
		TArray<FVector2D> Path;
		TArray<FVector2D> Goals = Just.SamplePoints(120.f);
		Goals.Append(Feet);
		for (const FVector2D& P : Goals)
		{
			if (!Walled.CanStand(P, 50.f)) continue;
			if (!Walled.FindPath(Feet[0], P, 50.f, Path) || Path.Num() == 0 || FVector2D::Distance(Path.Last(), P) > 1.0) return false;
		}
	}
	// And the room still works round it: every doorway and the foot of every flight reachable by a big monster.
	FLevels With = Levels;
	With.Features.Add(F);
	FDelveNav Test = Nav;
	for (const TArray<FVector2D>& Poly : With.Reserved())
	{
		Test.AddObstacle(Poly);
	}
	return WaysOpen(Test, With);
}

void ADungeonRoom::BuildLevels(const FDungeonTheme& Theme, const FLinearColor& WallColor, const FLinearColor& FloorColor)
{
	const DelveProps::FStyle Style = DelveProps::MakeStyle(Theme);
	for (const DelveLevels::FFeature& F : Levels.Features)
	{
		const DelveProps::FProp Prop = DelveLevels::Build(F, Style, WallColor, FloorColor, WallSurface, FloorSurface);
		for (const DelveProps::FPart& Part : Prop.Parts)
		{
			const int32 Slab = AddInstance(DelveProps::MeshPath(Part.Shape), DelveProps::PlacePart(Part, FVector::ZeroVector, 0.f), Dungeon::Opaque(Part.Color), Part.bSolid, Part.bSolid, Part.Surface);
			if (Slabs.IsValidIndex(Slab) && Slabs[Slab])
			{
				LevelParts.Add(FIntPoint(Slab, Slabs[Slab]->GetInstanceCount() - 1));
			}
		}
	}
}

void ADungeonRoom::OpenLevels()
{
	if (Levels.IsEmpty())
	{
		return;
	}
	Nav.RemoveFirstObstacles(ReservedObstacles);
	ReservedObstacles = 0;
	SightNav = Nav;
	// Each drop is a thin wall to anyone walking (a shot or a look goes over it).
	for (const DelveLevels::FCliff& C : Levels.Cliffs())
	{
		Nav.AddObstacle(DelveLevels::CliffStrip(C));
	}
	// And the balconies' parapets stand on the deck along them.
	for (const DelveLevels::FFeature& F : Levels.Features)
	{
		for (const DelveLevels::FCliff& Run : DelveLevels::Parapets(F))
		{
			Nav.AddObstacle(DelveLevels::ParapetStrip(Run));
		}
	}
}

bool ADungeonRoom::WaysOpen(const FDelveNav& WithObstacle, const DelveLevels::FLevels& WithLevels) const
{
	// From the middle, a big monster must still be able to reach just inside every doorway and the foot of
	// every flight of stairs.
	TArray<FVector2D> Points;
	for (const FRoomWallGap& Gap : Gaps)
	{
		const FVector2D U = (Gap.B - Gap.A).GetSafeNormal();
		Points.Add((Gap.A + Gap.B) * 0.5 + DelveRoomGeo::Perp(U) * 150.0);
	}
	for (const FVector2D& P : WithLevels.Approaches())
	{
		if (!WithObstacle.CanStand(P, 110.f))
		{
			return false;
		}
		Points.Add(P);
	}
	TArray<FVector2D> Path;
	for (const FVector2D& P : Points)
	{
		if (!WithObstacle.FindPath(FVector2D(0.0, 0.0), P, 110.f, Path))
		{
			return false;
		}
	}
	return true;
}

bool ADungeonRoom::KeepsWaysOpen(const FDelveNav& WithObstacle) const
{
	return WaysOpen(WithObstacle, Levels);
}

float ADungeonRoom::FloorZAt(const FVector& WorldLocation) const
{
	return static_cast<float>(GetActorLocation().Z) + (Levels.IsEmpty() ? 0.f : Levels.HeightAt(ToNav(WorldLocation)));
}

bool ADungeonRoom::IsShotClear(const FVector& From, const FVector& To, float Radius) const
{
	const FDelveNav& Sight = Levels.IsEmpty() || ReservedObstacles > 0 ? Nav : SightNav;
	return !Sight.HasOutline() || Sight.IsClear(ToNav(From), ToNav(To), Radius);
}

bool ADungeonRoom::LevelsReachable(TArray<FString>* Problems) const
{
	// Someone the hero's size (with a little to spare) walks from just inside each doorway to every part of
	// every level: every spot on it, sampled every 1.2 m, that such a body can stand on. Drops are walls to
	// the pathfinding, so only the stairs count as a way up or down.
	constexpr float Body = 50.f;
	bool bOk = true;
	auto Fail = [&](const FString& Text) { bOk = false; if (Problems) Problems->Add(Text); };
	if (Levels.IsEmpty())
	{
		return true;
	}
	for (int32 f = 0; f < Levels.Features.Num(); ++f)
	{
		if (Levels.Features[f].Flights.Num() == 0) Fail(FString::Printf(TEXT("level %d has no stairs"), f));
	}
	TArray<FVector2D> From;
	for (const FRoomWallGap& Gap : Gaps)
	{
		if (Gap.bSecret) continue;
		// Just inside the doorway (whichever way round its ends are), where someone coming in stands.
		const FVector2D U = (Gap.B - Gap.A).GetSafeNormal();
		FVector2D In = (Gap.A + Gap.B) * 0.5 + DelveRoomGeo::Perp(U) * 150.0;
		if (!FDelveNav::PointInPolygon(In, Nav.GetOutline())) In = (Gap.A + Gap.B) * 0.5 - DelveRoomGeo::Perp(U) * 150.0;
		From.Add(Nav.NearestStandable(In, Body));
	}
	if (From.Num() == 0)
	{
		From.Add(FVector2D(0.0, 0.0));
	}
	int32 Standable = 0;
	TArray<FVector2D> Path;
	for (const FVector2D& P : Levels.SamplePoints(120.f))
	{
		if (!Nav.CanStand(P, Body)) continue;
		++Standable;
		for (const FVector2D& S : From)
		{
			if (!Nav.FindPath(S, P, Body, Path) || Path.Num() == 0 || FVector2D::Distance(Path.Last(), P) > 1.0)
			{
				Fail(FString::Printf(TEXT("(%.0f, %.0f) on a level can't be walked to from (%.0f, %.0f)"), P.X, P.Y, S.X, S.Y));
				break;
			}
		}
	}
	if (Standable == 0) Fail(TEXT("nowhere on its levels to stand"));
	return bOk;
}
