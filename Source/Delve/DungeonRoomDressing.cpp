// A dungeon room: dressing it with props, blocks and layout variants, and finding spots for them.
#include "DungeonRoom.h"
#include "DelveRemains.h"
#include "DungeonRoomShared.h"
#include "DungeonGenerator.h"
#include "DungeonDoor.h"
#include "DungeonEnemy.h"
#include "DungeonCharacter.h"
#include "DungeonGameMode.h"
#include "DungeonInteractable.h"
#include "DungeonPickup.h"
#include "DungeonBreakable.h"
#include "DelveAudio.h"
#include "EnemyCatalog.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "ProceduralMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

// ---------------------------------------------------------------------------------------------
// Room pieces

void ADungeonRoom::AddParts(const DelveProps::FProp& Prop, const FVector& Spot, float Yaw)
{
	for (const DelveProps::FPart& Part : Prop.Parts)
	{
		// Solid parts collide and cast shadows; small decoration does neither (cheaper, and fewer meshes).
		const FTransform Where = DelveProps::PlacePart(Part, Spot, Yaw);
		if (Where.T.Z < 4.0 && Part.Size.Z < 4.f && Levels.IsOver(FVector2D(Where.T.X, Where.T.Y), 10.f))
		{
			continue;   // a mark on the floor (scorch, stain) that would reach in under a balcony or out over a pit
		}
		const int32 Slab = AddInstance(DelveProps::MeshPath(Part.Shape), Where, Dungeon::Opaque(Part.Color), Part.bSolid, Part.bSolid, Part.Surface);
		if (DelveProps::IsLivingFlame(Part) && Slabs.IsValidIndex(Slab) && Slabs[Slab])
		{
			FFlame& F = Flames.AddDefaulted_GetRef();
			F.Slab = Slab;
			F.Instance = Slabs[Slab]->GetInstanceCount() - 1;
			F.Rest = Where;
			F.bSpark = DelveProps::IsSpark(Part);
			F.Phase = FMath::FRand();
		}
	}
}

void ADungeonRoom::AddProp(const DelveProps::FProp& Prop, const FVector& Spot, float Yaw)
{
	AddParts(Prop, Spot, Yaw);
	if (Prop.Kind == DelveProps::EKind::Brazier)
	{
		BrazierSpots.Add(FVector2D(Spot.X, Spot.Y));   // (soot round it later)
	}
	if (Prop.Kind == DelveProps::EKind::Rug || Prop.Kind == DelveProps::EKind::Puddle || Prop.Kind == DelveProps::EKind::RitualCircle)
	{
		FlatSpots.Add(FVector(Spot.X, Spot.Y, FMath::Sqrt(Prop.HalfDepth * Prop.HalfDepth + Prop.HalfWidth * Prop.HalfWidth)));
	}
	constexpr int32 MaxPropLights = 2;
	for (const DelveProps::FPropLight& L : Prop.Lights)
	{
		if (PropLights >= MaxPropLights)
		{
			break;
		}
		AddLight(DelveProps::PlacePoint(L.Location, Spot, Yaw), L.Color, L.Candelas, L.Radius, Prop.Kind == DelveProps::EKind::Brazier);
		FlameSpots.Add(DelveProps::PlacePoint(L.Location, Spot, Yaw));
		++PropLights;
	}
	PropNames.Add(DelveProps::Name(Prop.Kind));
}

void ADungeonRoom::AddPropFootprint(FDelveNav& InNav, const DelveProps::FProp& Prop, const FVector& Spot, float Yaw) const
{
	const float R = FMath::Max(20.f, FMath::Min(Prop.HalfDepth, Prop.HalfWidth)) + 12.f;
	const float Span = FMath::Max(0.f, FMath::Max(Prop.HalfDepth, Prop.HalfWidth) - R + 12.f);
	const bool bAlongY = Prop.HalfWidth >= Prop.HalfDepth;
	const int32 Count = 1 + FMath::CeilToInt(Span * 2.f / (R * 1.4f));
	for (int32 k = 0; k < Count; ++k)
	{
		const float T = Count == 1 ? 0.f : -Span + 2.f * Span * k / (Count - 1);
		const FVector Local = bAlongY ? FVector(0.f, T, 0.f) : FVector(T, 0.f, 0.f);
		const FVector P = DelveProps::PlacePoint(Local, Spot, Yaw);
		InNav.AddCircle(FVector2D(P.X, P.Y), R, 8);
	}
}

void ADungeonRoom::DressRoom()
{
	using namespace DelveProps;
	const FDungeonTheme& Theme = EnemyCatalog::Themes()[FMath::Clamp(ThemeIndex, 0, EnemyCatalog::Themes().Num() - 1)];
	const FStyle Style = MakeStyle(Theme);
	const TArray<TPair<EKind, float>> Kit = DelveProps::Kit(Theme.Name, RoomType);
	const int32 N = Outline.Num();
	if (N < 3 || Kit.Num() == 0)
	{
		return;
	}
	auto NearGap = [&](const FVector2D& P, float Reach)
	{
		for (const FRoomWallGap& Gap : Gaps) if (DelveRoomGeo::PointSegDist(P, Gap.A, Gap.B) < Reach) return true;
		return false;
	};
	auto NearAny = [](const TArray<FVector2D>& Spots, const FVector2D& P, float Reach)
	{
		for (const FVector2D& S : Spots) if (FVector2D::Distance(S, P) < Reach) return true;
		return false;
	};
	auto RunesClear = [&](const FVector& P, float Reach)
	{
		return Secret != ESecretKind::RunePlates || FVector2D(P.X, P.Y).Size() > 600.0 + Reach;
	};
	const float AreaM2 = Shape.Area / 1e4f;

	TArray<FVector2D> PilasterSpots;
	// Pilasters: dressed stone piers along the walls, every few metres, framing the room.
	// (Set pieces that line their walls with shelves or racks do without: the furniture takes their place.)
	const bool bLinedWalls = SetPiece == ESetPiece::Library || SetPiece == ESetPiece::Armoury || SetPiece == ESetPiece::Storeroom
		|| SetPiece == ESetPiece::BoneVault || SetPiece == ESetPiece::ForgeHall || SetPiece == ESetPiece::EngineRoom || SetPiece == ESetPiece::MirrorHall;
	if (HasMasonry(Theme.Name) && RoomType != ERoomType::Hidden && !bLinedWalls)
	{
		FDelveNav Test = Nav;
		TArray<TPair<FVector, float>> Spots;
		for (int32 e = 0; e < N; ++e)
		{
			const FVector2D A = Outline[e], B = Outline[(e + 1) % N];
			const double L = FVector2D::Distance(A, B);
			if (L < 600.0) continue;
			const FVector2D U = (B - A) / L, In = DelveRoomGeo::Perp(U);
			const int32 Bays = FMath::Max(1, FMath::RoundToInt(static_cast<float>(L) / 440.f));
			for (int32 k = 1; k < Bays; ++k)
			{
				const FVector2D OnWall = A + U * (L * k / Bays);
				if (NearGap(OnWall, 260.f) || NearAny(TorchSpots, OnWall, 90.f) || NearAny(BannerSpots, OnWall, 110.f)) continue;
				const FVector2D P = OnWall + In * (DelveRoomGeo::HalfWall + 17.0);
				if (Levels.IsOver(P, 60.f)) continue;   // not behind a balcony or its stairs
				if (bRemainsPlaced && FVector2D::Distance(P, FVector2D(RemainsSpot.X, RemainsSpot.Y)) < DelveRemains::HalfWidth + 60.f) continue;   // (a fallen delver sits here)
				Spots.Add(TPair<FVector, float>(FVector(P.X, P.Y, 0.f), DelveRoomGeo::YawOf(In)));
				Test.AddCircle(P, 26.f, 6);
			}
		}
		if (Spots.Num() && KeepsWaysOpen(Test))
		{
			Nav = Test;
			for (const TPair<FVector, float>& S : Spots)
			{
				AddProp(Make(EKind::Pilaster, Style), S.Key, S.Value);
				PilasterSpots.Add(FVector2D(S.Key.X, S.Key.Y));
			}
		}
	}

	// The pieces themselves: a budget by floor area, drawn from the kit by weight, no more than two or
	// three of any one kind, each placed where its kind belongs.
	auto PlaceWall = [&](const FProp& Prop)
	{
		FVector Spot, Inward;
		if (!FindWallSpot(Prop.HalfDepth + 3.f, Prop.HalfWidth + 30.f, Spot, &Inward)) return false;
		const FVector2D P2(Spot.X, Spot.Y);
		if (NearAny(TorchSpots, P2, Prop.HalfWidth + 50.f) || NearAny(BannerSpots, P2, Prop.HalfWidth + 70.f) || !RunesClear(Spot, Prop.HalfWidth)) return false;
		const float Yaw = DelveRoomGeo::YawOf(FVector2D(Inward.X, Inward.Y));
		if (Prop.bBlocks)
		{
			FDelveNav Test = Nav;
			AddPropFootprint(Test, Prop, Spot, Yaw);
			if (!KeepsWaysOpen(Test)) return false;
			Nav = Test;
		}
		AddProp(Prop, Spot, Yaw);
		UsedSpots.Add(Spot);
		return true;
	};
	float FloorMinFromHeart = 350.f;   // set pieces let furniture further in
	auto PlaceFloor = [&](const FProp& Prop)
	{
		if (Prop.Kind == EKind::Well && HeartClearance < 700.f) return false;
		const float Clear = FMath::Max(Prop.HalfDepth, Prop.HalfWidth) + 70.f;
		FVector Spot;
		const float MinFromHeart = RoomType == ERoomType::Boss ? 750.f : FloorMinFromHeart;
		if (!FindFloorSpot(Clear, Spot, MinFromHeart) || !RunesClear(Spot, Clear)) return false;
		const float Yaw = FMath::FRandRange(0.f, 360.f);
		if (Prop.bBlocks)
		{
			FDelveNav Test = Nav;
			AddPropFootprint(Test, Prop, Spot, Yaw);
			if (!KeepsWaysOpen(Test)) return false;
			Nav = Test;
		}
		AddProp(Prop, Spot, Yaw);
		UsedSpots.Add(Spot);
		if (Prop.Kind == EKind::FallenColumn || Prop.Kind == EKind::BrokenColumn) RubbleSpots.Add(FVector2D(Spot.X, Spot.Y));
		return true;
	};
	TArray<int32> FreeCorners = Shape.OutsideCorners;
	auto PlaceCorner = [&](const FProp& Prop)
	{
		while (FreeCorners.Num())
		{
			const int32 Pick = FMath::RandRange(0, FreeCorners.Num() - 1);
			const int32 i = FreeCorners[Pick];
			FreeCorners.RemoveAt(Pick);
			const FVector2D P = Outline[i];
			const FVector2D E1 = (P - Outline[(i + N - 1) % N]).GetSafeNormal();
			const FVector2D E2 = (Outline[(i + 1) % N] - P).GetSafeNormal();
			const FVector2D In = (DelveRoomGeo::Perp(E1) + DelveRoomGeo::Perp(E2)).GetSafeNormal();
			if (NearGap(P, 320.f)) continue;
			const FVector2D C = P + In * (DelveRoomGeo::HalfWall + 40.0 + Prop.HalfDepth);
			const FVector Spot(C.X, C.Y, 0.f);
			if (!Nav.CanStand(C, 20.f) || !IsSpotFree(Spot, Prop.HalfWidth + 40.f) || !RunesClear(Spot, Prop.HalfWidth)) continue;
			AddProp(Prop, Spot, DelveRoomGeo::YawOf(In));
			UsedSpots.Add(Spot);
			if (Prop.Kind == EKind::Rubble || Prop.Kind == EKind::Bones) RubbleSpots.Add(C);
			return true;
		}
		// No corner left: a heap against a wall will do.
		return PlaceWall(Prop);
	};
	auto PlaceHung = [&](const FProp& Prop)
	{
		FVector Spot, Inward;
		if (!FindWallSpot(Prop.HalfDepth + 2.f, Prop.HalfWidth + 20.f, Spot, &Inward)) return false;
		const FVector2D P2(Spot.X, Spot.Y);
		if (NearAny(TorchSpots, P2, Prop.HalfWidth + 60.f) || NearAny(BannerSpots, P2, Prop.HalfWidth + 80.f)) return false;
		AddProp(Prop, Spot, DelveRoomGeo::YawOf(FVector2D(Inward.X, Inward.Y)));
		return true;
	};
	auto PlaceFlat = [&](const FProp& Prop)
	{
		FVector Spot;
		if (!FindFloorSpot(140.f, Spot, 0.f) || !RunesClear(Spot, 140.f)) return false;
		AddProp(Prop, Spot, FMath::FRandRange(0.f, 360.f));
		return true;
	};
	auto Place = [&](EKind Kind)
	{
		const FProp Prop = Make(Kind, Style);
		switch (PlaceOf(Kind))
		{
		case EPlace::Wall: return PlaceWall(Prop);
		case EPlace::Floor: return PlaceFloor(Prop);
		case EPlace::Corner: return PlaceCorner(Prop);
		case EPlace::Flat: return PlaceFlat(Prop);
		default: return PlaceHung(Prop);
		}
	};

	// Set pieces: now and then a room is furnished as a whole, as a recognisable place.
	auto Footprinted = [&](const FProp& Prop, const FVector& Spot, float Yaw)
	{
		if (Prop.bBlocks)
		{
			FDelveNav Test = Nav;
			AddPropFootprint(Test, Prop, Spot, Yaw);
			if (!KeepsWaysOpen(Test)) return false;
			Nav = Test;
		}
		AddProp(Prop, Spot, Yaw);
		UsedSpots.Add(Spot);
		return true;
	};
	// A kind of piece lined up along the walls, evenly spaced.
	auto LineWalls = [&](EKind Kind, int32 Max)
	{
		TArray<int32> Edges;
		for (int32 e = 0; e < N; ++e) Edges.Add(e);
		Edges.Sort([&](int32 A, int32 B) { return FVector2D::Distance(Outline[A], Outline[(A + 1) % N]) > FVector2D::Distance(Outline[B], Outline[(B + 1) % N]); });
		const FProp Sample = Make(Kind, Style);
		const float HW = Sample.HalfWidth, HD = Sample.HalfDepth;
		int32 Placed = 0;
		for (int32 e : Edges)
		{
			const FVector2D A = Outline[e], B = Outline[(e + 1) % N];
			const double L = FVector2D::Distance(A, B);
			const FVector2D U = (B - A) / FMath::Max(L, 1.0), In = DelveRoomGeo::Perp(U);
			for (double D = HW + 150.0; D <= L - HW - 150.0 && Placed < Max; D += 2.0 * HW + 45.0)
			{
				const FVector2D OnWall = A + U * D;
				if (NearGap(OnWall, HW + 140.f) || NearAny(TorchSpots, OnWall, HW + 40.f) || NearAny(BannerSpots, OnWall, HW + 60.f) || NearAny(PilasterSpots, OnWall, HW + 45.f)) continue;
				const FVector2D P = OnWall + In * (DelveRoomGeo::HalfWall + HD + 3.0);
				const FVector Spot(P.X, P.Y, 0.f);
				if (Levels.IsOver(P, FMath::Max(HW, HD) + 20.f)) continue;
				if (!Nav.CanStand(P, FMath::Min(HD, HW) * 0.8f) || !IsSpotFree(Spot, HW + 20.f) || !RunesClear(Spot, HW)) continue;
				if (Footprinted(Make(Kind, Style), Spot, DelveRoomGeo::YawOf(In))) ++Placed;
			}
		}
		return Placed;
	};
	// Rows of a piece set out along the room's length: Across columns either side of an aisle, Along rows.
	auto Rows = [&](EKind Kind, int32 Along, float AlongGap, float Aisle, float Shift, float Yaw, bool bTwoColumns)
	{
		const FVector2D Ax = Shape.Axis, Ac = DelveRoomGeo::Perp(Shape.Axis);
		const FProp Sample = Make(Kind, Style);
		int32 Placed = 0;
		for (int32 r = 0; r < Along; ++r)
		{
			const float T = (r - (Along - 1) * 0.5f) * AlongGap + Shift;
			for (int32 c = 0; c < (bTwoColumns ? 2 : 1); ++c)
			{
				const float Side = bTwoColumns ? (c ? 1.f : -1.f) * (Aisle * 0.5f + Sample.HalfWidth) : 0.f;
				const FVector2D P = Ax * T + Ac * Side;
				const FVector Spot(P.X, P.Y, 0.f);
				if (!Nav.CanStand(P, FMath::Min(Sample.HalfDepth, Sample.HalfWidth)) || !IsSpotFree(Spot, FMath::Min(Sample.HalfWidth, 120.f)) || !RunesClear(Spot, Sample.HalfWidth)) continue;
				// Every corner of its footprint must be on the floor, too.
				bool bFits = true;
				for (const FVector& Corner : { FVector(Sample.HalfDepth, Sample.HalfWidth, 0.f), FVector(-Sample.HalfDepth, Sample.HalfWidth, 0.f), FVector(Sample.HalfDepth, -Sample.HalfWidth, 0.f), FVector(-Sample.HalfDepth, -Sample.HalfWidth, 0.f) })
				{
					const FVector W = DelveProps::PlacePoint(Corner, Spot, Yaw);
					bFits &= Nav.CanStand(FVector2D(W.X, W.Y), 15.f);
				}
				if (bFits && Footprinted(Make(Kind, Style), Spot, Yaw)) ++Placed;
			}
		}
		return Placed;
	};
	// A piece against the wall at the far end of the room (an altar).
	auto AtEnd = [&](EKind Kind)
	{
		const FProp Prop = Make(Kind, Style);
		FVector Best, BestIn;
		float BestScore = -1e9f;
		for (int32 Try = 0; Try < 30; ++Try)
		{
			FVector Spot, Inward;
			if (!FindWallSpot(Prop.HalfDepth + 3.f, Prop.HalfWidth + 40.f, Spot, &Inward)) continue;
			const float Score = Spot.X * Shape.Axis.X + Spot.Y * Shape.Axis.Y;
			if ((Inward.X * Shape.Axis.X + Inward.Y * Shape.Axis.Y) < -0.6f && Score > BestScore) { BestScore = Score; Best = Spot; BestIn = Inward; }
		}
		return BestScore > -1e8f && Footprinted(Prop, Best, DelveRoomGeo::YawOf(FVector2D(BestIn.X, BestIn.Y)));
	};
	auto Some = [&](EKind Kind, int32 Count)
	{
		int32 Placed = 0;
		for (int32 i = 0; i < Count * 2 && Placed < Count; ++i) Placed += Place(Kind) ? 1 : 0;
		return Placed;
	};

	if (SetPiece != ESetPiece::None)
	{
		FloorMinFromHeart = 200.f;
		const int32 Lengthwise = FMath::Clamp(FMath::FloorToInt(Shape.Length * 0.6f / 450.f), 2, 5);   // rows that fit down the room
		const float AlongYaw = DelveRoomGeo::YawOf(Shape.Axis);   // facing down the room's length
		switch (SetPiece)
		{
		case ESetPiece::Library:
			LineWalls(EKind::Bookshelf, 16);
			Rows(EKind::Table, Lengthwise, 420.f, 0.f, 0.f, AlongYaw - 90.f, false);
			Some(EKind::Lectern, 2);
			Some(EKind::Candles, 3);
			break;
		case ESetPiece::Armoury:
			LineWalls(EKind::WeaponRack, 7);
			LineWalls(EKind::ArmourStand, 7);
			Some(EKind::Workbench, 1);
			Some(EKind::Barrels, 2);
			break;
		case ESetPiece::MessHall:
			Rows(EKind::LongTable, FMath::Min(Lengthwise, 3), 520.f, 260.f, 0.f, AlongYaw - 90.f, true);
			LineWalls(EKind::Barrels, 3);
			Some(EKind::Sacks, 2);
			Some(EKind::Candles, 2);
			break;
		case ESetPiece::Storeroom:
			LineWalls(EKind::Barrels, 12);
			LineWalls(EKind::Shelf, 4);
			Some(EKind::Sacks, 3);
			Some(EKind::Hay, 1);
			break;
		case ESetPiece::Chapel:
		case ESetPiece::FloodedChapel:
			AtEnd(EKind::Altar);
			Rows(EKind::Pew, Lengthwise + 2, 180.f, 150.f, -150.f, AlongYaw, true);
			if (SetPiece == ESetPiece::FloodedChapel)
			{
				Some(EKind::Puddle, 5);
				Some(EKind::Roots, 3);
				Some(EKind::BrokenColumn, 2);
			}
			else
			{
				Some(EKind::Candles, 4);
				Some(EKind::Urn, 2);
			}
			break;
		case ESetPiece::CollapsedHall:
			Some(EKind::FallenColumn, 4);
			Some(EKind::BrokenColumn, 3);
			Some(EKind::Rubble, 6);
			if (Theme.Name.Contains(TEXT("Overgrown")) || Theme.Name.Contains(TEXT("Flooded"))) Some(EKind::Roots, 3);
			break;
		case ESetPiece::BoneVault:
			LineWalls(EKind::SkullNiche, 12);
			Some(EKind::Bones, 7);
			Some(EKind::Sarcophagus, 2);
			Some(EKind::Candles, 3);
			break;
		case ESetPiece::MushroomGrove:
			Some(EKind::Mushrooms, 9);
			Some(EKind::Puddle, 3);
			Some(EKind::Roots, 3);
			break;
		case ESetPiece::IceCave:
			LineWalls(EKind::Icicles, 12);
			Some(EKind::Crystals, 5);
			Some(EKind::Stalagmites, 4);
			break;
		case ESetPiece::CrystalCavern:
			Some(EKind::Crystals, 9);
			Some(EKind::Stalagmites, 4);
			Some(EKind::Puddle, 2);
			break;
		case ESetPiece::RitualChamber:
			if (Secret != ESecretKind::RunePlates && HeartClearance > 450.f)
			{
				Footprinted(Make(EKind::RitualCircle, Style), FVector::ZeroVector, FMath::FRandRange(0.f, 360.f));
				for (int32 k = 0; k < 4; ++k)
				{
					const float A = FMath::DegreesToRadians(DelveRoomGeo::YawOf(Shape.Axis) + 45.f + k * 90.f);
					const FVector2D P(FMath::Cos(A) * 330.0, FMath::Sin(A) * 330.0);
					if (Nav.CanStand(P, 60.f)) Footprinted(Make(EKind::Brazier, Style), FVector(P.X, P.Y, 0.f), 0.f);
				}
			}
			AtEnd(EKind::Altar);
			Some(EKind::Candles, 4);
			Some(EKind::Chains, 3);
			break;
		case ESetPiece::ForgeHall:
			Some(EKind::Brazier, 2);
			Some(EKind::Anvil, 3);
			LineWalls(EKind::Workbench, 2);
			LineWalls(EKind::WeaponRack, 2);
			Some(EKind::Chains, 3);
			Some(EKind::Barrels, 2);
			break;
		case ESetPiece::EngineRoom:
			LineWalls(EKind::Gearwork, 6);
			LineWalls(EKind::Piston, 4);
			Some(EKind::Coil, 2);
			Some(EKind::Pipes, 3);
			Some(EKind::Scrap, 2);
			break;
		case ESetPiece::MirrorHall:
			LineWalls(EKind::Mirror, 10);
			Some(EKind::Candles, 4);
			Some(EKind::Basalt, 2);
			Some(EKind::Ash, 2);
			break;
		case ESetPiece::ThroneRoom:
			AtEnd(EKind::Throne);
			Rows(EKind::Statue, Lengthwise + 1, 320.f, 300.f, -100.f, AlongYaw, true);
			Some(EKind::Urn, 2);
			Some(EKind::Candles, 2);
			break;
		case ESetPiece::HeartChamber:
			Some(EKind::HeartMass, 3);
			Some(EKind::Veins, 4);
			Some(EKind::Puddle, 4);
			Some(EKind::Stalagmites, 2);
			break;
		case ESetPiece::BrokenStair:
			Some(EKind::FloatingStones, 6);
			LineWalls(EKind::BrokenArch, 3);
			Some(EKind::Rubble, 5);
			break;
		default:
			break;
		}
		FloorMinFromHeart = 350.f;
	}

	auto CapOf = [](EKind Kind) { return (Kind == EKind::Candles || Kind == EKind::Rubble || Kind == EKind::Puddle || Kind == EKind::Roots || Kind == EKind::Crystals || Kind == EKind::Mushrooms
		|| Kind == EKind::Veins || Kind == EKind::Basalt || Kind == EKind::FloatingStones) ? 3 : 2; };

	TMap<int32, int32> Counts;
	int32 Placed = 0;
	if (RoomType == ERoomType::Boss)
	{
		for (int32 b = 0; b < 2; ++b) if (Place(EKind::Brazier)) { ++Placed; ++Counts.FindOrAdd(static_cast<int32>(EKind::Brazier)); }
	}
	const int32 Budget = SetPiece != ESetPiece::None ? Placed + 3   // a set piece is furnished already: just a few odds and ends
		: FMath::Clamp(FMath::RoundToInt(AreaM2 / 12.f), 5, 18) + (RoomType == ERoomType::Trader ? 2 : 0);
	float Total = 0.f;
	for (const TPair<EKind, float>& E : Kit) Total += E.Key == EKind::Pilaster ? 0.f : E.Value;
	for (int32 Attempt = 0; Attempt < Budget * 3 && Placed < Budget && Total > 0.f; ++Attempt)
	{
		float R = FMath::FRandRange(0.f, Total);
		EKind Kind = Kit[0].Key;
		for (const TPair<EKind, float>& E : Kit)
		{
			if (E.Key == EKind::Pilaster) continue;
			R -= E.Value;
			if (R <= 0.f) { Kind = E.Key; break; }
		}
		int32& Have = Counts.FindOrAdd(static_cast<int32>(Kind));
		if (Have >= CapOf(Kind)) continue;
		if (Place(Kind))
		{
			++Have;
			++Placed;
		}
	}

	// Finishing touches. Cobwebs across the tops of corners, where the theme suits spiders.
	if (FMath::FRand() < CobwebChance(Theme.Name))
	{
		TArray<int32> Corners = Shape.OutsideCorners;
		for (int32 i = Corners.Num() - 1; i > 0; --i) Corners.Swap(i, FMath::RandRange(0, i));
		int32 Webs = 0;
		const int32 MaxWebs = FMath::RandRange(2, IsDecayed(Theme.Name) ? 5 : 3);
		for (const int32 i : Corners)
		{
			if (Webs >= MaxWebs) break;
			const FVector2D P = Outline[i];
			const FVector2D E1 = (Outline[(i + N - 1) % N] - P).GetSafeNormal();
			const FVector2D E2 = (Outline[(i + 1) % N] - P).GetSafeNormal();
			const float Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(E1.X * E2.X + E1.Y * E2.Y), -1.f, 1.f)));
			if (Angle > 150.f || Angle < 45.f || ColumnCorners.Contains(i) || NearGap(P, 260.f) || NearAny(TorchSpots, P, 150.f)) continue;
			const FVector2D In = (E1 + E2).GetSafeNormal();
			const FVector2D Face = P + In * (DelveRoomGeo::HalfWall / FMath::Max(0.3f, FMath::Sin(FMath::DegreesToRadians(Angle * 0.5f))));
			AddProp(Cobweb(Style, Angle, FMath::FRandRange(70.f, 130.f), Dungeon::WallHeight), FVector(Face.X, Face.Y, 0.f), DelveRoomGeo::YawOf(In));
			++Webs;
		}
	}

	// Rugs: a runner down a chapel's aisle or under a library's reading tables, and a rug at the heart of a
	// shrine, the trader's room or the room you start in. (Never over rune plates, which must be seen.)
	const bool bWorn = IsDecayed(Theme.Name);
	auto WellIn = [&](const FVector2D& Q)
	{
		bool bIn = false;
		for (int32 a = 0, b = N - 1; a < N; b = a++)
		{
			if ((Outline[a].Y > Q.Y) != (Outline[b].Y > Q.Y) && Q.X < (Outline[b].X - Outline[a].X) * (Q.Y - Outline[a].Y) / (Outline[b].Y - Outline[a].Y) + Outline[a].X) bIn = !bIn;
			if (DelveRoomGeo::PointSegDist(Q, Outline[a], Outline[b]) < DelveRoomGeo::HalfWall + 25.f) return false;
		}
		return bIn;
	};
	auto LayRug = [&](const FVector2D& Centre, float Length, float Width, float Yaw, bool bRound)
	{
		const FVector2D Ax(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw))), Ac = DelveRoomGeo::Perp(Ax);
		for (const FVector2D& Corner : { Centre + Ax * (Length * 0.5) + Ac * (Width * 0.5), Centre + Ax * (-Length * 0.5) + Ac * (Width * 0.5),
				 Centre + Ax * (Length * 0.5) - Ac * (Width * 0.5), Centre + Ax * (-Length * 0.5) - Ac * (Width * 0.5) })
		{
			if (!WellIn(Corner)) return false;
		}
		AddProp(Rug(Style, Length, Width, bWorn, bRound), FVector(Centre.X, Centre.Y, 0.f), Yaw);
		return true;
	};
	if (Secret != ESecretKind::RunePlates)
	{
		if (SetPiece == ESetPiece::Chapel || SetPiece == ESetPiece::Library || SetPiece == ESetPiece::ThroneRoom)
		{
			// Down the middle of the room's length through its heart (where the pews and tables are lined up).
			FVector2D Centre(0.0, 0.0);
			double Span = Shape.Length;
			for (const TPair<double, double>& Run : InsideAlong(Outline, FVector2D(0.0, 0.0), Shape.Axis))
			{
				if (Run.Key < 0.0 && Run.Value > 0.0)
				{
					Centre = Shape.Axis * ((Run.Key + Run.Value) * 0.5);
					Span = Run.Value - Run.Key;
				}
			}
			const float Width = SetPiece == ESetPiece::Chapel ? 120.f : SetPiece == ESetPiece::ThroneRoom ? 160.f : 200.f;
			for (float L = FMath::Clamp(static_cast<float>(Span) * 0.6f, 300.f, 1400.f); L >= 300.f && !LayRug(Centre, L, Width, DelveRoomGeo::YawOf(Shape.Axis), false); L -= 150.f) {}
		}
		else if (RoomType == ERoomType::Shrine || RoomType == ERoomType::Trader)
		{
			LayRug(FVector2D(0.0, 0.0), 340.f, 340.f, 0.f, true);
		}
		else if (RoomType == ERoomType::Start)
		{
			LayRug(FVector2D(0.0, 0.0), 380.f, 250.f, DelveRoomGeo::YawOf(Shape.Axis), false);
		}
	}

	// Age and wear: damp, moss and seeping water on the walls, stones fallen out of them, soot round the
	// braziers, old blood, scattered stones and bones, cracks in the floor. (Never on a secret wall, never
	// cracks on any wall, never over rune plates.)
	const FWear Wear = WearFor(Theme.Name, RoomType);
	auto ClearOfSecrets = [&](const FVector2D& P)
	{
		return !bHasSecretGap || DelveRoomGeo::PointSegDist(P, SecretA, SecretB) > 260.f;
	};
	for (int32 e = 0; e < N; ++e)
	{
		const FVector2D A = Outline[e], B = Outline[(e + 1) % N];
		const double L = FVector2D::Distance(A, B);
		if (L < 260.0) continue;
		const FVector2D U = (B - A) / L, In = DelveRoomGeo::Perp(U);
		const int32 Stretches = FMath::Max(1, FMath::FloorToInt(static_cast<float>(L) / 380.f));
		for (int32 k = 0; k < Stretches; ++k)
		{
			const FVector2D OnWall = A + U * (L * (k + FMath::FRandRange(0.3f, 0.7f)) / Stretches);
			if (NearGap(OnWall, 220.f) || NearAny(TorchSpots, OnWall, 130.f) || NearAny(BannerSpots, OnWall, 150.f) || NearAny(PilasterSpots, OnWall, 70.f) || !ClearOfSecrets(OnWall)) continue;
			const FVector2D Face = OnWall + In * DelveRoomGeo::HalfWall;
			const FVector Spot(Face.X, Face.Y, 0.f);
			if (Levels.IsOver(Face, 300.f)) continue;   // the wall behind a balcony is hidden by it
			if (!IsSpotFree(Spot, 150.f)) continue;   // furniture against the wall here
			const float Yaw = DelveRoomGeo::YawOf(In);
			if (FMath::FRand() < Wear.Damp) AddParts(DampPatch(Style, FMath::FRandRange(120.f, 260.f), FMath::FRand() < Wear.Moss), Spot, Yaw);
			else if (FMath::FRand() < Wear.Moss * 0.5f) AddParts(DampPatch(Style, FMath::FRandRange(80.f, 160.f), true), Spot, Yaw);
			if (FMath::FRand() < Wear.Seep) AddParts(Seep(Style, Dungeon::WallHeight, Wear.bRime), Spot + FVector(U.X, U.Y, 0.f) * FMath::FRandRange(-60.f, 60.f), Yaw);
			if (FMath::FRand() < Wear.Missing * 0.6f) AddParts(MissingStones(Style, Dungeon::WallHeight), Spot + FVector(U.X, U.Y, 0.f) * FMath::FRandRange(-80.f, 80.f), Yaw);
		}
	}
	for (const FVector2D& B : BrazierSpots)
	{
		AddParts(Scorch(FMath::FRandRange(70.f, 100.f)), FVector(B.X, B.Y, 0.f), FMath::FRandRange(0.f, 360.f));
	}
	auto FloorSpot = [&](float Clear, FVector& Out)
	{
		for (int32 Try = 0; Try < 12; ++Try)
		{
			if (!FindFloorSpot(Clear, Out, 0.f) || !RunesClear(Out, Clear)) continue;
			bool bOffFlats = true;   // (a stain or crack on a rug or through a puddle would flicker in and out of it)
			for (const FVector& F : FlatSpots) bOffFlats &= FVector2D::Distance(FVector2D(F.X, F.Y), FVector2D(Out.X, Out.Y)) > F.Z + Clear;
			if (bOffFlats) return true;
		}
		return false;
	};
	auto Count = [](float Expected) { return FMath::FloorToInt(Expected) + (FMath::FRand() < FMath::Frac(Expected) ? 1 : 0); };
	// How far a piece reaches from its middle (a crack wanders and a stain can trail a drag mark, well past their
	// nominal size), so it's given room enough never to run under a wall.
	auto Reach = [](const FProp& Prop)
	{
		float Far = 0.f;
		for (const FPart& Part : Prop.Parts) Far = FMath::Max(Far, static_cast<float>(FVector2D(Part.Location.X, Part.Location.Y).Size() + FMath::Max(Part.Size.X, Part.Size.Y) * 0.5f));
		return Far;
	};
	for (int32 k = Count(Wear.Blood); k > 0; --k)
	{
		const FProp Stain = Bloodstain(FMath::FRandRange(25.f, 55.f));
		FVector Spot;
		if (FloorSpot(FMath::Max(80.f, Reach(Stain) + 10.f), Spot)) AddParts(Stain, Spot, 0.f);
	}
	for (int32 k = Count(Wear.FloorCracks); k > 0; --k)
	{
		const FProp Crack = FloorCrack(Style, FMath::FRandRange(140.f, 320.f));
		FVector Spot;
		if (FloorSpot(FMath::Max(120.f, Reach(Crack) + 10.f), Spot)) AddParts(Crack, Spot, 0.f);
	}
	const bool bBones = Theme.Name.Contains(TEXT("Ossuary")) || Theme.Name.Contains(TEXT("Crypt")) || Theme.Name.Contains(TEXT("Rat")) || RoomType == ERoomType::Boss;
	for (int32 k = Count(Wear.Debris); k > 0; --k)
	{
		// Mostly along the walls, where things get kicked.
		FVector Spot, Inward;
		if (FindWallSpot(70.f, 60.f, Spot, &Inward))
		{
			const FVector2D P(Spot.X, Spot.Y);
			if (!NearGap(P, 200.f) && RunesClear(Spot, 60.f)) AddParts(Debris(Style, bBones && FMath::FRand() < 0.6f), Spot, FMath::FRandRange(0.f, 360.f));
		}
	}
}

bool ADungeonRoom::TryPillar(const FVector& RelativeBase, float Radius, const FLinearColor& Color)
{
	if (Secret == ESecretKind::RunePlates && FVector2D(RelativeBase.X, RelativeBase.Y).Size() < 560.0 + Radius)
	{
		return false;   // the rune plates sit round the middle
	}
	FDelveNav Test = Nav;
	Test.AddCircle(FVector2D(RelativeBase.X, RelativeBase.Y), Radius + 10.f, 8);
	if (!KeepsWaysOpen(Test))
	{
		return false;
	}
	AddPillar(RelativeBase, Radius, Color);
	UsedSpots.Add(RelativeBase);
	return true;
}

bool ADungeonRoom::TryBox(const FVector& RelativeCenter, const FVector& Size, const FLinearColor& Color, EBlockLook Look)
{
	if (Secret == ESecretKind::RunePlates && FVector2D(RelativeCenter.X, RelativeCenter.Y).Size() < 560.0 + FMath::Max(Size.X, Size.Y) * 0.5)
	{
		return false;   // the rune plates sit round the middle
	}
	FDelveNav Test = Nav;
	Test.AddBox(FVector2D(RelativeCenter.X, RelativeCenter.Y), FVector2D(Size.X * 0.5f, Size.Y * 0.5f));
	if (Size.Z > 50.f && !KeepsWaysOpen(Test))
	{
		return false;
	}
	if (Look == EBlockLook::Plain)
	{
		AddBox(RelativeCenter, Size, Color);
	}
	else
	{
		NoteObstacleBox(RelativeCenter, Size);
		AddBlock(RelativeCenter, Size, Color, Look);
	}
	UsedSpots.Add(FVector(RelativeCenter.X, RelativeCenter.Y, 0.f));
	return true;
}

void ADungeonRoom::AddBlock(const FVector& C, const FVector& Size, const FLinearColor& Color, EBlockLook Look)
{
	const DelveSurfaces::ESurface Stone = DelveSurfaces::ESurface::Stone;
	const FLinearColor Dark = Dungeon::Opaque(Color * 0.78f);
	const FVector Base(C.X, C.Y, 0.f);
	auto Cube = [&](const FVector& At, const FVector& S, const FRotator& R, const FLinearColor& Col, bool bSolid)
	{
		AddInstance(Dungeon::CubePath, FTransform(R, At, S / 100.f), Col, bSolid, bSolid, Stone);
	};
	switch (Look)
	{
	case EBlockLook::Rubble:
	{
		// Fallen masonry: a big broken block and a few pieces knocked off it, tumbled at angles.
		Cube(Base + FVector(0.f, 0.f, Size.Z * 0.42f), Size * FVector(0.82f, 0.82f, 0.85f), FRotator(FMath::FRandRange(-12.f, 12.f), FMath::FRandRange(0.f, 90.f), FMath::FRandRange(-12.f, 12.f)), Color, true);
		for (int32 k = 0; k < FMath::RandRange(2, 4); ++k)
		{
			const float S = FMath::Min(Size.X, Size.Y) * FMath::FRandRange(0.22f, 0.4f);
			const float A = FMath::FRandRange(0.f, 360.f);
			const FVector Off(FMath::Cos(FMath::DegreesToRadians(A)) * Size.X * 0.5f, FMath::Sin(FMath::DegreesToRadians(A)) * Size.Y * 0.5f, S * 0.3f);
			Cube(Base + Off, FVector(S, S * FMath::FRandRange(0.6f, 1.f), S * FMath::FRandRange(0.5f, 0.9f)), FRotator(FMath::FRandRange(-30.f, 30.f), FMath::FRandRange(0.f, 90.f), FMath::FRandRange(-30.f, 30.f)), FMath::RandBool() ? Color : Dark, false);
		}
		break;
	}
	case EBlockLook::Masonry:
	{
		// A great dressed block on a plinth, with a moulded cap and a band of carving round it.
		Cube(Base + FVector(0.f, 0.f, 15.f), FVector(Size.X + 24.f, Size.Y + 24.f, 30.f), FRotator::ZeroRotator, Dark, true);
		Cube(Base + FVector(0.f, 0.f, Size.Z * 0.5f), FVector(Size.X, Size.Y, Size.Z - 30.f), FRotator::ZeroRotator, Color, true);
		Cube(Base + FVector(0.f, 0.f, Size.Z - 12.f), FVector(Size.X + 18.f, Size.Y + 18.f, 24.f), FRotator::ZeroRotator, Dark, false);
		Cube(Base + FVector(0.f, 0.f, Size.Z * 0.62f), FVector(Size.X + 6.f, Size.Y + 6.f, 14.f), FRotator::ZeroRotator, Dark, false);
		break;
	}
	case EBlockLook::BrokenWall:
	{
		// A ruined wall in courses of stone, its top broken away unevenly.
		const bool bAlongX = Size.X >= Size.Y;
		const float Long = bAlongX ? Size.X : Size.Y, Thick = bAlongX ? Size.Y : Size.X;
		constexpr float Course = 40.f;
		const int32 Courses = FMath::Max(1, FMath::RoundToInt(Size.Z / Course));
		for (int32 c = 0; c < Courses; ++c)
		{
			const float Stagger = (c & 1) ? 0.5f : 0.f;
			float Along = -Long * 0.5f;
			int32 k = 0;
			while (Along < Long * 0.5f - 1.f)
			{
				float L = FMath::Min(FMath::FRandRange(70.f, 110.f) * ((k == 0 && Stagger > 0.f) ? 0.5f : 1.f), Long * 0.5f - Along);
				// Higher courses lose stones towards one end: the broken top.
				const float Broken = static_cast<float>(c) / Courses;
				const float T = (Along + L * 0.5f) / Long + 0.5f;
				if (c > 0 && Broken > 0.35f && FMath::FRand() < Broken * T * 1.2f) { Along += L; ++k; continue; }
				const FVector Local = bAlongX ? FVector(Along + L * 0.5f, 0.f, Course * (c + 0.5f)) : FVector(0.f, Along + L * 0.5f, Course * (c + 0.5f));
				const FVector S = bAlongX ? FVector(L - 3.f, Thick + FMath::FRandRange(-4.f, 4.f), Course - 3.f) : FVector(Thick + FMath::FRandRange(-4.f, 4.f), L - 3.f, Course - 3.f);
				Cube(Base + Local, S, FRotator(0.f, FMath::FRandRange(-1.5f, 1.5f), 0.f), (k + c) % 3 == 0 ? Dark : Color, true);
				Along += L;
				++k;
			}
		}
		// A few fallen stones at its foot.
		for (int32 r = 0; r < FMath::RandRange(2, 4); ++r)
		{
			const float S = FMath::FRandRange(25.f, 45.f);
			const FVector Off = bAlongX ? FVector(FMath::FRandRange(-Long * 0.5f, Long * 0.5f), (FMath::RandBool() ? 1.f : -1.f) * (Thick * 0.5f + S * 0.8f), S * 0.3f)
				: FVector((FMath::RandBool() ? 1.f : -1.f) * (Thick * 0.5f + S * 0.8f), FMath::FRandRange(-Long * 0.5f, Long * 0.5f), S * 0.3f);
			Cube(Base + Off, FVector(S, S * 0.8f, S * 0.6f), FRotator(FMath::FRandRange(-20.f, 20.f), FMath::FRandRange(0.f, 90.f), FMath::FRandRange(-20.f, 20.f)), Dark, false);
		}
		break;
	}
	default:
		AddBox(C, Size, Color);
		break;
	}
}

bool ADungeonRoom::FindFloorSpot(float Clearance, FVector& OutSpot, float MinFromHeart, float MaxFromHeart) const
{
	double MinX = 1e30, MinY = 1e30, MaxX = -1e30, MaxY = -1e30;
	for (const FVector2D& P : Outline) { MinX = FMath::Min(MinX, P.X); MaxX = FMath::Max(MaxX, P.X); MinY = FMath::Min(MinY, P.Y); MaxY = FMath::Max(MaxY, P.Y); }
	for (int32 Try = 0; Try < 60; ++Try)
	{
		const FVector2D P(FMath::FRandRange(MinX, MaxX), FMath::FRandRange(MinY, MaxY));
		const double FromHeart = P.Size();
		if (FromHeart < MinFromHeart || FromHeart > MaxFromHeart || !Nav.CanStand(P, Clearance))
		{
			continue;
		}
		bool bClear = true;
		for (const FRoomWallGap& Gap : Gaps)
		{
			bClear &= FVector2D::Distance(P, (Gap.A + Gap.B) * 0.5) > 500.0;
		}
		bClear &= !Levels.IsOver(P, Clearance) && !Levels.NearApproach(P, Clearance);   // off the levels and the feet of their stairs
		if (bClear && IsSpotFree(FVector(P.X, P.Y, 0.f), Clearance + 120.f))
		{
			OutSpot = FVector(P.X, P.Y, 0.f);
			return true;
		}
	}
	return false;
}

bool ADungeonRoom::FindWallSpot(float Inset, float Clearance, FVector& OutSpot, FVector* OutInward) const
{
	const int32 N = Outline.Num();
	for (int32 Try = 0; Try < 40 && N >= 3; ++Try)
	{
		const int32 e = FMath::RandRange(0, N - 1);
		const FVector2D A = Outline[e];
		const FVector2D B = Outline[(e + 1) % N];
		const double L = FVector2D::Distance(A, B);
		if (L < 2.0 * Clearance + 100.0)
		{
			continue;
		}
		const FVector2D U = (B - A) / L;
		const FVector2D In = DelveRoomGeo::Perp(U);
		const FVector2D OnWall = A + U * FMath::FRandRange(Clearance + 40.f, static_cast<float>(L) - Clearance - 40.f);
		bool bClear = true;
		for (const FRoomWallGap& Gap : Gaps)
		{
			bClear &= DelveRoomGeo::PointSegDist(OnWall, Gap.A, Gap.B) > 300.f;
		}
		const FVector2D P = OnWall + In * (DelveRoomGeo::HalfWall + Inset);
		bClear &= !Levels.IsOver(P, Clearance) && !Levels.NearApproach(P, Clearance);
		if (!bClear || !Nav.CanStand(P, FMath::Min(Clearance, Inset) * 0.8f) || !IsSpotFree(FVector(P.X, P.Y, 0.f), Clearance * 2.f))
		{
			continue;
		}
		OutSpot = FVector(P.X, P.Y, 0.f);
		if (OutInward)
		{
			*OutInward = FVector(In.X, In.Y, 0.f);
		}
		return true;
	}
	return false;
}

void ADungeonRoom::BuildLayoutVariant(const FLinearColor& Accent)
{
	// Every combat room gets one of several arrangements, so floors don't feel copy-pasted. Nothing is
	// placed that would cut a doorway off from the rest of the room.
	FVector Spot;
	switch (FMath::RandRange(0, 6))
	{
	case 0: // open hall with a little rubble
		for (int32 i = 0; i < 4; ++i)
		{
			const float Size = FMath::FRandRange(60.f, 110.f);
			if (FindFloorSpot(Size + 120.f, Spot))
			{
				if (TryBox(Spot + FVector(0.f, 0.f, Size * 0.3f), FVector(Size, Size * 1.3f, Size * 0.6f), Accent, EBlockLook::Rubble))
				{
					RubbleSpots.Add(FVector2D(Spot.X, Spot.Y));
				}
			}
		}
		break;

	case 1: // scattered pillars
		for (int32 i = 0; i < FMath::RandRange(2, 5); ++i)
		{
			if (FindFloorSpot(300.f, Spot, 300.f))
			{
				TryPillar(Spot, 85.f, Accent);
			}
		}
		break;

	case 2: // a colonnade: two rows of pillars along the room's length
	{
		FVector2D PA = Outline[0], PB = Outline[0];
		double Best = 0.0;
		for (const FVector2D& A : Outline) for (const FVector2D& B : Outline)
		{
			if (FVector2D::Distance(A, B) > Best) { Best = FVector2D::Distance(A, B); PA = A; PB = B; }
		}
		const FVector2D Ax = (PB - PA).GetSafeNormal();
		const FVector2D Side = DelveRoomGeo::Perp(Ax);
		const float Gap = FMath::FRandRange(380.f, 520.f);
		for (float Along = -1500.f; Along <= 1500.f; Along += 500.f)
		{
			for (float S : { -1.f, 1.f })
			{
				const FVector2D P = Ax * Along + Side * (Gap * S);
				if (Nav.CanStand(P, 230.f))
				{
					TryPillar(FVector(P.X, P.Y, 0.f), 70.f, Accent);
				}
			}
		}
		break;
	}

	case 3: // a few heavy blocks
		for (int32 i = 0; i < 4; ++i)
		{
			if (FindFloorSpot(420.f, Spot, 500.f))
			{
				TryBox(Spot + FVector(0.f, 0.f, 150.f), FVector(380.f, 380.f, 300.f), Accent, EBlockLook::Masonry);
			}
		}
		break;

	case 4: // raised dais in the middle (low enough to step onto), if there's room
		if (HeartClearance > 800.f && Secret != ESecretKind::RunePlates && Levels.IsEmpty())
		{
			AddBox(FVector(0.f, 0.f, 20.f), FVector(800.f, 800.f, 40.f), Accent);
			for (int32 i = 0; i < 4; ++i)
			{
				TryPillar(FVector::ForwardVector.RotateAngleAxis(45.f + i * 90.f, FVector::UpVector) * 720.f, 55.f, Accent);
			}
		}
		else
		{
			for (int32 i = 0; i < 3; ++i)
			{
				if (FindFloorSpot(300.f, Spot)) TryPillar(Spot, 75.f, Accent);
			}
		}
		break;

	case 5: // rubble field
		for (int32 i = 0; i < 10; ++i)
		{
			const float Size = FMath::FRandRange(70.f, 160.f);
			if (FindFloorSpot(Size + 60.f, Spot))
			{
				if (TryBox(Spot + FVector(0.f, 0.f, Size * 0.35f), FVector(Size, Size * 0.8f, Size * 0.7f), Accent, EBlockLook::Rubble))
				{
					RubbleSpots.Add(FVector2D(Spot.X, Spot.Y));
				}
			}
		}
		break;

	default: // broken half-walls standing out into the room
		for (int32 i = 0; i < 4; ++i)
		{
			if (FindFloorSpot(420.f, Spot, 400.f))
			{
				const bool bAlongX = FMath::RandBool();
				TryBox(Spot + FVector(0.f, 0.f, 120.f), bAlongX ? FVector(600.f, 50.f, 240.f) : FVector(50.f, 600.f, 240.f), Accent, EBlockLook::BrokenWall);
			}
		}
		break;
	}
}
