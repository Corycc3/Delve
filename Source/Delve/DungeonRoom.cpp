// A dungeon room: setup, building the chamber (floor, walls, torches, ceiling, detail), doors and paths.
// Dressing, fights and rewards, and chests and secrets are in the DungeonRoom*.cpp files beside this one.
#include "DungeonRoom.h"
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

ADungeonRoom::ADungeonRoom()
{
	PrimaryActorTick.bCanEverTick = true; // only does work while a trial is running

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;
}

void ADungeonRoom::Setup(ADungeonGenerator* InGenerator, int32 InNodeIndex, int32 InFloor, int32 InThemeIndex, int32 InBossId)
{
	Generator = InGenerator;
	NodeIndex = InNodeIndex;
	Floor = InFloor;
	ThemeIndex = InThemeIndex;
	BossId = InBossId;
	if (!InGenerator || !InGenerator->GetNodes().IsValidIndex(InNodeIndex))
	{
		return;
	}
	const TArray<FDungeonNode>& Nodes = InGenerator->GetNodes();
	const FDungeonNode& Node = Nodes[InNodeIndex];
	RoomType = Node.Type;
	Depth = Node.Depth;
	KeysToDrop = Node.Keys;
	Secret = Node.Secret;
	HeartClearance = Node.HeartClearance;

	// Everything is built room-relative, around the roomiest spot (where the actor stands).
	const FVector2D Heart = Node.Heart;
	auto Rel = [&](const FVector2D& P) { return P - Heart; };
	for (const FVector2D& P : Node.Outline) Outline.Add(Rel(P));
	Soft = Node.Soft;

	// Openings: the doorway from the parent, the doorways to the children, and any secret wall.
	auto AddDoorGap = [&](const FDungeonNode& Owner)
	{
		const FVector2D Along = DelveRoomGeo::Perp(Owner.DoorDir) * (Dungeon::DoorWidth * 0.5f);
		Gaps.Add({ Rel(Owner.DoorMid - Along), Rel(Owner.DoorMid + Along), false });
	};
	if (Node.Parent != INDEX_NONE && Node.Type != ERoomType::Hidden)
	{
		AddDoorGap(Node);
	}
	for (int32 Child : Node.Children)
	{
		AddDoorGap(Nodes[Child]);
	}
	if (Node.Secret == ESecretKind::CrackedWall || Node.Secret == ESecretKind::HiddenEntrance)
	{
		bHasSecretGap = true;
		SecretA = Rel(Node.SecretA);
		SecretB = Rel(Node.SecretB);
		SecretOut = Node.SecretOut;
		for (const FVector2D& P : Node.SecretBehind) SecretBehind.Add(Rel(P));
		Gaps.Add({ SecretA, SecretB, true });
	}
	if (Node.Type == ERoomType::Hidden && Nodes.IsValidIndex(Node.Parent))
	{
		const FDungeonNode& Host = Nodes[Node.Parent];
		Gaps.Add({ Rel(Host.SecretA), Rel(Host.SecretB), true });   // the host builds the wall that fills it
	}

	BuildGeometry();
	SpawnFurniture();
	DressRoom();
	OpenLevels();
	FindSpawnSpots();
}

ESfx ADungeonRoom::FootstepAt(const FVector& FeetLocation) const
{
	// Up on a dais or a block: a deeper, hollow step.
	if (FeetLocation.Z - GetActorLocation().Z > 25.0)
	{
		return ESfx::FootstepHollow;
	}
	// Among rubble: grit crunching.
	const FVector2D P = ToNav(FeetLocation);
	for (const FVector2D& R : RubbleSpots)
	{
		if (FVector2D::DistSquared(P, R) < 150.0 * 150.0)
		{
			return ESfx::FootstepGravel;
		}
	}
	return DelveSounds::FootstepForTheme(ThemeIndex);
}

bool ADungeonRoom::IsWellInside(const FVector& WorldLocation) const
{
	// Two metres from the walls, not from every prop: a room furnished with rubble, shelves or pews would
	// otherwise only notice you on a scrap of floor between them, or nowhere (the floor bot found rooms
	// that woke on under 0.2 m2, so they could be walked through without a fight and their keys never fell).
	const FVector2D P = ToNav(WorldLocation);
	if (!Nav.IsDeepInside(P, 200.f))
	{
		return false;
	}
	for (const FRoomWallGap& Gap : Gaps)
	{
		if (FVector2D::Distance(P, (Gap.A + Gap.B) * 0.5) < 420.0)
		{
			return false;
		}
	}
	return true;
}

float ADungeonRoom::GetPower() const
{
	return Dungeon::EnemyPower(Floor, Depth);
}

int32 ADungeonRoom::DropLevel() const
{
	return FMath::Max(0, Dungeon::FloorItemLevel(Floor) + Depth / 6 + FMath::RandRange(-2, 1));
}

// ---------------------------------------------------------------------------------------------
// Construction

void ADungeonRoom::AddMesh(const TCHAR* MeshPath, const FVector& RelativeLocation, const FVector& Scale, const FLinearColor& Color, bool bCollide)
{
	// Small decorative pieces (no collision) don't cast shadows; solid ones do.
	AddInstance(MeshPath, FTransform(FRotator::ZeroRotator, RelativeLocation, Scale), Color, bCollide, bCollide, DelveSurfaces::GuessFromColor(Color));
}

void ADungeonRoom::AddBox(const FVector& RelativeCenter, const FVector& Size, const FLinearColor& Color)
{
	NoteObstacleBox(RelativeCenter, Size);
	AddMesh(Dungeon::CubePath, RelativeCenter, Size / 100.f, Color, true);
}

void ADungeonRoom::AddPillar(const FVector& RelativeBase, float Radius, const FLinearColor& Color)
{
	// A proper column: a square plinth, a moulded base, the shaft, and a capital carrying the ceiling.
	const float H = Dungeon::WallHeight;
	const float D = Radius * 2.f;
	const FLinearColor Dark = Dungeon::Opaque(Color * 0.78f);
	const DelveSurfaces::ESurface Stone = DelveSurfaces::ESurface::Stone;
	Nav.AddCircle(FVector2D(RelativeBase.X, RelativeBase.Y), Radius + 10.f, 8);   // the column (its plinth can be stepped onto)
	auto Part = [&](const TCHAR* Mesh, float Z, float Width, float Height, const FLinearColor& C, bool bSolid)
	{
		AddInstance(Mesh, FTransform(FRotator::ZeroRotator, RelativeBase + FVector(0.f, 0.f, Z), FVector(Width, Width, Height) / 100.f), C, bSolid, bSolid, Stone);
	};
	Part(Dungeon::CubePath, 20.f, D * 1.3f, 40.f, Dark, true);                      // plinth
	Part(Dungeon::CylinderPath, 47.f, D * 1.16f, 14.f, Color, false);               // base mouldings
	Part(Dungeon::CylinderPath, 58.f, D * 1.06f, 8.f, Color, false);
	Part(Dungeon::CylinderPath, (62.f + H - 46.f) * 0.5f, D, H - 46.f - 62.f, Color, true);   // shaft
	Part(Dungeon::CylinderPath, H - 40.f, D * 1.1f, 12.f, Color, false);            // capital
	Part(Dungeon::CubePath, H - 18.f, D * 1.34f, 32.f, Dark, false);
}

void ADungeonRoom::AddLight(const FVector& RelativeLocation, const FLinearColor& Color, float Candelas, float Radius, bool bTorch)
{
	UPointLightComponent* Light = NewObject<UPointLightComponent>(this);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetupAttachment(Root);
	Light->SetRelativeLocation(RelativeLocation);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(Candelas);
	Light->SetAttenuationRadius(Radius);
	Light->SetLightColor(Color);
	// Shadows are handed out by the game mode to the few lights nearest the player, so most stay cheap.
	Light->SetCastShadows(false);
	Light->SetSourceRadius(bTorch ? 6.f : 20.f);              // soft shadow edges when they do cast
	Light->SetVolumetricScatteringIntensity(bTorch ? 2.5f : 1.f);  // halos in the volumetric fog
	Light->RegisterComponent();
	if (bTorch)
	{
		TorchLightIndices.Add(Lights.Num());
		TorchBaseIntensity.Add(Candelas);
	}
	Lights.Add(Light);
}

void ADungeonRoom::AddTorch(const FVector& WallPoint, const FVector& Inward, const FLinearColor& FlameColor)
{
	// An iron sconce with a pitch torch in it (the same pieces as the lever torch, which must look no different).
	const FDungeonTheme& Theme = EnemyCatalog::Themes()[FMath::Clamp(ThemeIndex, 0, EnemyCatalog::Themes().Num() - 1)];
	const DelveProps::FStyle Style = DelveProps::MakeStyle(Theme);
	const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Inward.Y, Inward.X));
	AddParts(DelveProps::TorchSconce(Style), WallPoint, Yaw);
	AddParts(DelveProps::TorchHandle(Style, Dungeon::Opaque(FlameColor)), WallPoint, Yaw);
	const float Dim = DelveProps::LightScale(Theme.Name);   // the Gloam's torches burn low
	const FVector LightSpot = DelveProps::PlacePoint(DelveProps::TorchLightSpot(), WallPoint, Yaw);
	AddLight(LightSpot, FlameColor, 380.f * Dim, 1700.f * FMath::Sqrt(Dim), true);
	FlameSpots.Add(LightSpot);
}

void ADungeonRoom::AddSlab(const FVector& Center, float Yaw, const FVector& Size, const FLinearColor& Color, bool bCollide, DelveSurfaces::ESurface Surface)
{
	// Slabs are the room's masonry: walls, trims, door frames, pillars, floor patterns.
	AddInstance(Dungeon::CubePath, FTransform(FRotator(0.f, Yaw, 0.f), Center, Size / 100.f), Color, bCollide, true, Surface);
}

int32 ADungeonRoom::AddInstance(const TCHAR* MeshPath, const FTransform& Transform, const FLinearColor& Color, bool bCollide, bool bCastShadow,
	DelveSurfaces::ESurface Surface)
{
	// One instanced mesh per shape, colour and collision keeps a room of forty wall pieces and its
	// props to a handful of components and draw calls.
	int32 Index = INDEX_NONE;
	// Nothing lies on the floor over a stairwell's hole: flagstones, rugs, puddles, stains and wear there
	// would hang in the air once it opens. (Props and pillars keep out through the room's walking map.)
	if (FloorHoles.Num() > 0)
	{
		const FVector At = Transform.GetLocation();
		const FVector Half = Transform.GetScale3D() * 50.f;
		if (At.Z - Half.Z < 40.f && Half.Z < 20.f)   // flat and on the floor (never a wall or a pillar)
		{
			const float Reach = FMath::Sqrt(Half.X * Half.X + Half.Y * Half.Y);
			for (const DelveStairs::FHole& Hole : FloorHoles)
			{
				if (Hole.Contains(FVector2D(At.X, At.Y), Reach))
				{
					return INDEX_NONE;
				}
			}
		}
	}
	for (int32 i = 0; i < SlabKeys.Num(); ++i)
	{
		const FSlabKey& Key = SlabKeys[i];
		if (Key.bCollide == bCollide && Key.bCastShadow == bCastShadow && Key.Surface == Surface && Key.Color.Equals(Color) && Slabs[i]
			&& (Key.Mesh == MeshPath || FCString::Strcmp(Key.Mesh, MeshPath) == 0))
		{
			Index = i;
			break;
		}
	}
	if (Index == INDEX_NONE)
	{
		UInstancedStaticMeshComponent* Mesh = NewObject<UInstancedStaticMeshComponent>(this);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetStaticMesh(Dungeon::LoadMesh(MeshPath));
		Mesh->SetupAttachment(Root);
		if (bCollide)
		{
			Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		}
		else
		{
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		Mesh->SetCastShadow(bCastShadow);
		Mesh->RegisterComponent();
		Dungeon::ApplySurface(Mesh, Color, Surface);
		Index = Slabs.Add(Mesh);
		FSlabKey& Key = SlabKeys.AddDefaulted_GetRef();
		Key.Mesh = MeshPath;
		Key.Color = Color;
		Key.Surface = Surface;
		Key.bCollide = bCollide;
		Key.bCastShadow = bCastShadow;
	}
	Slabs[Index]->AddInstance(Transform);
	return Index;
}

void ADungeonRoom::BuildFloorAndCeiling(const FLinearColor& FloorColor, const FLinearColor& CeilingColor)
{
	// The floor and ceiling are the room's own shape. (Walking and bumping heads use one big floor and
	// ceiling under and over the whole level, which the generator owns.)
	TArray<int32> Tris;
	FFloorPlan::Triangulate(Outline, Tris);
	// The floor has a hole where each pit is (the pit builds its own floor below), and where a boss room's
	// stairwells go down. (Boss rooms never have levels, but nothing here relies on that.)
	TArray<FVector2D> FloorVerts = Outline;
	TArray<int32> FloorTris = Tris;
	if (Levels.Holes().Num() > 0)
	{
		DelveLevels::CutHoles(Outline, Tris, Levels.Holes(), FloorVerts, FloorTris);
	}
	if (FloorHoles.Num() > 0)
	{
		const TArray<FVector2D> PitVerts = FloorVerts;
		const TArray<int32> PitTris = FloorTris;
		DelveStairs::CutHoles(PitVerts, PitTris, FloorHoles, FloorVerts, FloorTris);
	}
	auto Build = [&](TObjectPtr<UProceduralMeshComponent>& Mesh, float Z, float NormalZ, const FLinearColor& Color, const TArray<FVector2D>& Verts, const TArray<int32>& Faces)
	{
		Mesh = NewObject<UProceduralMeshComponent>(this);
		Mesh->SetupAttachment(Root);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->RegisterComponent();
		TArray<FVector> Vertices;
		TArray<FVector> Normals;
		TArray<FVector2D> UVs;
		for (const FVector2D& P : Verts)
		{
			Vertices.Add(FVector(P.X, P.Y, Z));
			Normals.Add(FVector(0.f, 0.f, NormalZ));
			UVs.Add(FVector2D(P.X / 400.0, P.Y / 400.0));
		}
		// Both windings, so it shows whichever way the engine faces triangles (the far side is never seen).
		TArray<int32> Both = Faces;
		for (int32 t = 0; t + 2 < Faces.Num(); t += 3)
		{
			Both.Add(Faces[t]); Both.Add(Faces[t + 2]); Both.Add(Faces[t + 1]);
		}
		Mesh->CreateMeshSection(0, Vertices, Both, Normals, UVs, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
		Dungeon::ApplySurface(Mesh, Color, Z > 1.f ? CeilingSurface : FloorSurface);
	};
	Build(FloorMesh, 0.f, 1.f, FloorColor, FloorVerts, FloorTris);
	Build(CeilingMesh, Dungeon::WallHeight, -1.f, CeilingColor, Outline, Tris);

	// Lids of floor over the holes, until the boss falls and the stairs appear.
	for (const DelveStairs::FHole& Hole : FloorHoles)
	{
		UStaticMeshComponent* Lid = NewObject<UStaticMeshComponent>(this);
		Lid->SetMobility(EComponentMobility::Movable);
		Lid->SetStaticMesh(Dungeon::LoadMesh(Dungeon::CubePath));
		Lid->SetupAttachment(Root);
		Lid->SetRelativeLocation(FVector(Hole.Centre.X, Hole.Centre.Y, -1.f));
		Lid->SetRelativeRotation(FRotator(0.f, Hole.Yaw, 0.f));
		Lid->SetRelativeScale3D(FVector(DelveStairs::HoleHalf.X * 2.0 + 2.0, DelveStairs::HoleHalf.Y * 2.0 + 2.0, 2.0) / 100.0);
		Lid->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Lid->RegisterComponent();
		Dungeon::ApplySurface(Lid, FloorColor, FloorSurface);
		HoleLids.Add(Lid);
	}
}

void ADungeonRoom::BuildWalls(const FLinearColor& WallColor)
{
	// Each wall is a slab along one edge of the outline. Walls shared with another room are built half by
	// each (from the line inwards), so they meet in the middle; outside walls get both halves. Doorways
	// leave a gap with a lintel over it; secret walls leave a full-height gap (filled in SpawnFurniture).
	using namespace Dungeon;
	const int32 N = Outline.Num();
	const TArray<FDungeonNode>* Nodes = Generator.IsValid() ? &Generator->GetNodes() : nullptr;
	const FVector2D Heart = Nodes && Nodes->IsValidIndex(NodeIndex) ? (*Nodes)[NodeIndex].Heart : FVector2D(0.0, 0.0);
	auto IsOutside = [&](const FVector2D& RelPoint)
	{
		if (!Nodes)
		{
			return true;
		}
		const FVector2D PlanPoint = RelPoint + Heart;
		for (int32 i = 0; i < Nodes->Num(); ++i)
		{
			if (i != NodeIndex && FFloorPlan::PointInPolygon(PlanPoint, (*Nodes)[i].Outline)) return false;
		}
		return true;
	};
	const FLinearColor TrimColor = Opaque(WallColor * 0.72f);
	const FLinearColor CorniceColor = Opaque(WallColor * 0.85f);
	const FLinearColor FrameColor = Opaque(WallColor * 1.3f);
	const TArray<float> Angles = [&]()
	{
		TArray<float> Out;
		for (int32 i = 0; i < N; ++i)
		{
			const FVector2D V1 = Outline[(i + N - 1) % N] - Outline[i];
			const FVector2D V2 = Outline[(i + 1) % N] - Outline[i];
			const double A = FMath::RadiansToDegrees(FMath::Atan2(V1.X * V2.Y - V1.Y * V2.X, V1.X * V2.X + V1.Y * V2.Y));
			Out.Add(static_cast<float>(A > 0 ? 360.0 - A : -A));
		}
		return Out;
	}();

	for (int32 e = 0; e < N; ++e)
	{
		const FVector2D A = Outline[e];
		const FVector2D B = Outline[(e + 1) % N];
		const double L = FVector2D::Distance(A, B);
		if (L < 1.0)
		{
			continue;
		}
		const FVector2D U = (B - A) / L;
		const FVector2D In = DelveRoomGeo::Perp(U);
		const bool bOutside = IsOutside((A + B) * 0.5 - In * 10.0);
		// At an inward corner the inside faces of two slabs leave a notch; stretch the ends to close it.
		auto Stretch = [&](int32 Corner)
		{
			const float Ang = Angles[Corner];
			return Ang > 180.5f ? DelveRoomGeo::HalfWall * FMath::Tan(FMath::DegreesToRadians((Ang - 180.f) * 0.5f)) : 0.f;
		};
		const double StartExtra = Stretch(e), EndExtra = Stretch((e + 1) % N);

		// The gaps on this edge, as distances along it.
		struct FSpan { double From, To; bool bDoor; };
		TArray<FSpan> Holes;
		for (const FRoomWallGap& Gap : Gaps)
		{
			if (DelveRoomGeo::PointSegDist(Gap.A, A, B) < 3.f && DelveRoomGeo::PointSegDist(Gap.B, A, B) < 3.f)
			{
				double T0 = (Gap.A - A).X * U.X + (Gap.A - A).Y * U.Y;
				double T1 = (Gap.B - A).X * U.X + (Gap.B - A).Y * U.Y;
				if (T0 > T1) Swap(T0, T1);
				Holes.Add({ T0, T1, !Gap.bSecret });
			}
		}
		Holes.Sort([](const FSpan& X, const FSpan& Y) { return X.From < Y.From; });

		const float Thick = bOutside ? WallThickness : DelveRoomGeo::HalfWall;
		const double Offset = bOutside ? 0.0 : DelveRoomGeo::HalfWall * 0.5;     // slab centre, in from the line
		auto Piece = [&](double From, double To, float ZBottom, float ZTop)
		{
			if (To - From < 1.0 || ZTop - ZBottom < 1.f) return;
			const FVector2D C = A + U * ((From + To) * 0.5) + In * Offset;
			AddSlab(FVector(C.X, C.Y, (ZBottom + ZTop) * 0.5f), DelveRoomGeo::YawOf(U), FVector(To - From, Thick, ZTop - ZBottom), WallColor, true, WallSurface);
		};
		// A plinth along the foot of the wall and a cornice under the ceiling, standing a little proud of it.
		auto Trim = [&](double From, double To)
		{
			if (To - From < 20.0) return;
			const FVector2D Foot = A + U * ((From + To) * 0.5) + In * (DelveRoomGeo::HalfWall + DelveProps::PlinthDepth * 0.5f);
			AddSlab(FVector(Foot.X, Foot.Y, DelveProps::PlinthTop * 0.5f), DelveRoomGeo::YawOf(U), FVector(To - From, DelveProps::PlinthDepth, DelveProps::PlinthTop), TrimColor, false, WallSurface == DelveSurfaces::ESurface::Rock ? WallSurface : DelveSurfaces::ESurface::Stone);
			const FVector2D Top = A + U * ((From + To) * 0.5) + In * (DelveRoomGeo::HalfWall + 8.0);
			AddSlab(FVector(Top.X, Top.Y, WallHeight - 16.f), DelveRoomGeo::YawOf(U), FVector(To - From, 16.f, 32.f), CorniceColor, false, WallSurface == DelveSurfaces::ESurface::Rock ? WallSurface : DelveSurfaces::ESurface::Stone);
		};
		// A doorway gets jambs either side and a header over it, in paler dressed stone.
		auto Frame = [&](double From, double To)
		{
			for (const double At : { From - 22.0, To + 22.0 })
			{
				const FVector2D J = A + U * At + In * (DelveRoomGeo::HalfWall * 0.5 + 8.0);
				AddSlab(FVector(J.X, J.Y, DoorHeight * 0.5f), DelveRoomGeo::YawOf(U), FVector(44.f, DelveRoomGeo::HalfWall + 16.f, DoorHeight), FrameColor, false, WallSurface == DelveSurfaces::ESurface::Rock ? WallSurface : DelveSurfaces::ESurface::Stone);
			}
			const FVector2D H = A + U * ((From + To) * 0.5) + In * (DelveRoomGeo::HalfWall * 0.5 + 8.0);
			AddSlab(FVector(H.X, H.Y, DoorHeight + 22.f), DelveRoomGeo::YawOf(U), FVector(To - From + 88.0, DelveRoomGeo::HalfWall + 16.f, 44.f), FrameColor, false, WallSurface == DelveSurfaces::ESurface::Rock ? WallSurface : DelveSurfaces::ESurface::Stone);
		};
		// The wall runs solid between openings; the trim stops short of a door's jambs.
		double WallCursor = -StartExtra, TrimCursor = 0.0;
		for (const FSpan& Hole : Holes)
		{
			Piece(WallCursor, Hole.From, 0.f, WallHeight);
			Trim(TrimCursor, Hole.From - (Hole.bDoor ? 44.0 : 0.0));
			if (Hole.bDoor)
			{
				Piece(Hole.From, Hole.To, DoorHeight, WallHeight);   // lintel
				Frame(Hole.From, Hole.To);
			}
			WallCursor = Hole.To;
			TrimCursor = Hole.To + (Hole.bDoor ? 44.0 : 0.0);
		}
		Piece(WallCursor, L + EndExtra, 0.f, WallHeight);
		Trim(TrimCursor, L);
	}
}

void ADungeonRoom::PlaceTorchesAndLights(const FDungeonTheme& Theme)
{
	using namespace Dungeon;
	const int32 N = Outline.Num();
	const bool bBoss = RoomType == ERoomType::Boss;

	// Torches along straight walls, spread out, clear of the openings: about one per 11 m of wall.
	struct FTorchSpot { FVector2D Point; FVector2D In; };
	TArray<FTorchSpot> Candidates;
	double Perimeter = 0.0;
	for (int32 e = 0; e < N; ++e)
	{
		const FVector2D A = Outline[e];
		const FVector2D B = Outline[(e + 1) % N];
		const double L = FVector2D::Distance(A, B);
		Perimeter += L;
		const bool bCurve = (Soft.IsValidIndex(e) && Soft[e]) || (Soft.IsValidIndex((e + 1) % N) && Soft[(e + 1) % N]);
		if (L < 450.0 || bCurve)
		{
			continue;
		}
		const FVector2D U = (B - A) / L;
		for (double T = 200.0; T <= L - 200.0; T += 150.0)
		{
			const FVector2D P = A + U * T;
			bool bClear = true;
			for (const FRoomWallGap& Gap : Gaps)
			{
				bClear &= DelveRoomGeo::PointSegDist(P, Gap.A, Gap.B) > 260.f;
			}
			bClear &= !Levels.IsOver(P + DelveRoomGeo::Perp(U) * (DelveRoomGeo::HalfWall + 40.f), 80.f);   // not over a balcony or its stairs
			if (bClear) Candidates.Add({ P, DelveRoomGeo::Perp(U) });
		}
	}
	const int32 Want = FMath::Clamp(FMath::RoundToInt(Perimeter / 1100.0), 3, 7);
	TArray<FTorchSpot> Chosen;
	for (int32 Pick = 0; Pick < Want && Candidates.Num() > 0; ++Pick)
	{
		// Each new torch goes as far as it can from the ones already up (with a little randomness).
		int32 Best = FMath::RandRange(0, Candidates.Num() - 1);
		if (Chosen.Num() > 0)
		{
			double BestScore = -1.0;
			for (int32 c = 0; c < Candidates.Num(); ++c)
			{
				double Near = 1e30;
				for (const FTorchSpot& T : Chosen) Near = FMath::Min(Near, FVector2D::Distance(T.Point, Candidates[c].Point));
				const double Score = Near * FMath::FRandRange(0.85f, 1.f);
				if (Score > BestScore) { BestScore = Score; Best = c; }
			}
			if (BestScore < 600.0) break;
		}
		Chosen.Add(Candidates[Best]);
		Candidates.RemoveAt(Best);
	}
	const int32 LeverIndex = Secret == ESecretKind::LeverTorch && Chosen.Num() > 0 ? FMath::RandRange(0, Chosen.Num() - 1) : INDEX_NONE;
	for (int32 t = 0; t < Chosen.Num(); ++t)
	{
		TorchSpots.Add(Chosen[t].Point);
		const FVector2D WP = Chosen[t].Point + Chosen[t].In * DelveRoomGeo::HalfWall;
		const FVector WallPoint(WP.X, WP.Y, 270.f);
		const FVector Inward(Chosen[t].In.X, Chosen[t].In.Y, 0.f);
		if (t == LeverIndex)
		{
			// One torch is a lever. Its flame is a hair warmer than the rest - that's the only tell.
			FLinearColor LeverFlame = Theme.Torch;
			LeverFlame.G *= 0.88f;
			SpawnInteractable(EInteractKind::LeverTorch, TEXT("Torch"), GetActorLocation() + WallPoint + Inward * 25.f, 170.f,
				0, false, false, LeverFlame, Inward.Rotation());
		}
		else
		{
			AddTorch(WallPoint, Inward, Theme.Torch);
		}
	}

	// A dim fill light over the roomiest spot, and in a big or sprawling room one or two more where the
	// floor is furthest from it.
	double Span = 0.0;
	for (const FVector2D& P : Outline) for (const FVector2D& Q : Outline) Span = FMath::Max(Span, FVector2D::Distance(P, Q));
	const float FillRadius = FMath::Clamp(static_cast<float>(Span) * 0.6f, 1600.f, 3200.f);
	const float FillDim = DelveProps::LightScale(Theme.Name);
	AddLight(FVector(0.f, 0.f, WallHeight - 80.f), bBoss ? FLinearColor(1.f, 0.3f, 0.25f) : Theme.Fill, (bBoss ? 300.f : 150.f) * FillDim, FillRadius);
	TArray<FVector2D> Fills = { FVector2D(0.0, 0.0) };
	for (int32 Extra = 0; Extra < 2; ++Extra)
	{
		FVector2D Far(0.0, 0.0);
		double FarDist = 0.0;
		double MinX = 1e30, MinY = 1e30, MaxX = -1e30, MaxY = -1e30;
		for (const FVector2D& P : Outline) { MinX = FMath::Min(MinX, P.X); MaxX = FMath::Max(MaxX, P.X); MinY = FMath::Min(MinY, P.Y); MaxY = FMath::Max(MaxY, P.Y); }
		for (double X = MinX; X <= MaxX; X += 200.0)
		{
			for (double Y = MinY; Y <= MaxY; Y += 200.0)
			{
				const FVector2D P(X, Y);
				if (!Nav.CanStand(P, 250.f)) continue;
				double Near = 1e30;
				for (const FVector2D& F : Fills) Near = FMath::Min(Near, FVector2D::Distance(P, F));
				if (Near > FarDist) { FarDist = Near; Far = P; }
			}
		}
		if (FarDist < 1400.0) break;
		Fills.Add(Far);
		AddLight(FVector(Far.X, Far.Y, WallHeight - 80.f), bBoss ? FLinearColor(1.f, 0.3f, 0.25f) : Theme.Fill, (bBoss ? 200.f : 100.f) * FillDim, 1600.f);
	}
}

void ADungeonRoom::BuildGeometry()
{
	using namespace Dungeon;
	const FDungeonTheme& Theme = EnemyCatalog::Themes()[FMath::Clamp(ThemeIndex, 0, EnemyCatalog::Themes().Num() - 1)];
	const float H = WallHeight;

	FLinearColor FloorColor = Theme.Floor * FMath::FRandRange(0.9f, 1.1f);
	switch (RoomType)
	{
	case ERoomType::Start:    FloorColor = FloorColor * 0.8f + FLinearColor(0.03f, 0.05f, 0.09f); break;
	case ERoomType::Treasure: FloorColor = FLinearColor(0.30f, 0.24f, 0.10f); break;
	case ERoomType::Shrine:   FloorColor = FLinearColor(0.26f, 0.25f, 0.22f); break;
	case ERoomType::Trader:   FloorColor = FLinearColor(0.27f, 0.23f, 0.19f); break;
	case ERoomType::Boss:     FloorColor = FMath::Lerp(Theme.Floor, FLinearColor(0.3f, 0.04f, 0.04f), 0.5f); break;
	default: break;
	}
	if (RoomType == ERoomType::Hidden)
	{
		FloorColor = FLinearColor(0.22f, 0.17f, 0.26f);
	}
	FloorColor = Opaque(FloorColor);
	RoomFloorColor = FloorColor;
	RoomTorchColor = Theme.Torch;
	const FLinearColor WallColor = Opaque(Theme.Wall);
	const FLinearColor CeilingColor = Opaque(Theme.Ceiling);
	WallSurface = Theme.WallSurface;
	FloorSurface = Theme.FloorSurface;
	CeilingSurface = Theme.CeilingSurface;

	// The walkable area: the outline less the half-thickness of the walls. (Doorways lead out, but
	// monsters stay home.)
	if (Outline.Num() >= 3)
	{
		Nav.SetOutline(FFloorPlan::Inset(Outline, DelveRoomGeo::HalfWall));
	}
	Shape = FFloorPlan::Analyse(Outline, Soft);
	if (RoomType == ERoomType::Boss)
	{
		PlanBossExits();   // before the floor, which leaves holes for the stairwells
	}

	// A quarter of combat rooms are set pieces (furnished in DressRoom); the rest may have a balcony or a
	// pit, decided first so everything after keeps off them.
	if (RoomType == ERoomType::Normal && FMath::FRand() < 0.25f)
	{
		const TArray<DelveProps::ESetPiece> Options = DelveProps::SetPiecesFor(Theme.Name);
		SetPiece = Options[FMath::RandRange(0, Options.Num() - 1)];
	}
	PlanLevels();

	BuildFloorAndCeiling(FloorColor, CeilingColor);
	BuildWalls(WallColor);
	BuildLevels(Theme, WallColor, FloorColor);
	PlaceTorchesAndLights(Theme);
	BuildCeiling(Theme);   // before the detail: banners keep clear of where its ribs and struts meet the walls
	BuildDetail(Theme, FloorColor);

	const FLinearColor Accent = Opaque(Theme.Wall * 1.5f);
	switch (RoomType)
	{
	case ERoomType::Normal:
	{
		// Set pieces skip the random layout clutter, except a collapsed hall, which welcomes more rubble.
		if (SetPiece == DelveProps::ESetPiece::None || SetPiece == DelveProps::ESetPiece::CollapsedHall)
		{
			BuildLayoutVariant(Accent);
		}
		break;
	}

	case ERoomType::Boss:
	{
		// A few great pillars to fight around, kept off the middle where the boss rises.
		const int32 Count = FMath::RandRange(3, 6);
		for (int32 i = 0; i < Count; ++i)
		{
			FVector Spot;
			if (FindFloorSpot(380.f, Spot, 750.f))
			{
				TryPillar(Spot, 110.f, Accent);
			}
		}
		break;
	}

	case ERoomType::Treasure:
		AddLight(FVector(0.f, 0.f, 250.f), FLinearColor(1.f, 0.85f, 0.4f), 250.f, 900.f);
		break;

	case ERoomType::Hidden:
		AddLight(FVector(0.f, 0.f, 250.f), FLinearColor(0.8f, 0.6f, 1.f), 220.f, 1200.f);
		break;

	case ERoomType::Trader:
		AddLight(FVector(0.f, 0.f, 260.f), FLinearColor(1.f, 0.7f, 0.4f), 240.f, 1100.f);
		break;

	case ERoomType::Shrine:
		for (int32 i = 0; i < 4; ++i)
		{
			const FVector P = FVector::ForwardVector.RotateAngleAxis(45.f + i * 90.f, FVector::UpVector) * 500.f;
			if (Nav.CanStand(FVector2D(P.X, P.Y), 180.f))
			{
				TryPillar(P, 60.f, Opaque(FLinearColor(0.5f, 0.48f, 0.42f)));
			}
		}
		break;

	default:
		break;
	}
}

void ADungeonRoom::BuildCeiling(const FDungeonTheme& Theme)
{
	// Beams, ribs or stalactites, so the ceiling isn't a bare flat lid. All decoration: no collision, no
	// shadows, high enough to clear every monster.
	TArray<TPair<FVector2D, FVector2D>> Doorways;
	for (const FRoomWallGap& Gap : Gaps)
	{
		Doorways.Add(TPair<FVector2D, FVector2D>(Gap.A, Gap.B));
	}
	// Struts and corbels come down the walls well below head height up on a balcony: they keep clear of
	// balconies as they do of torches.
	TArray<FVector2D> KeepClear = TorchSpots;
	for (const DelveLevels::FFeature& F : Levels.Features)
	{
		if (F.Kind != DelveLevels::EKind::Balcony) continue;
		const DelveLevels::FRect& R = F.Area;
		for (float U = -R.HU - 120.f; U <= R.HU + 120.f; U += 60.f) KeepClear.Add(R.At(U, -R.HV - DelveRoomGeo::HalfWall));
	}
	const DelveProps::FProp Ceiling = DelveProps::Ceiling(DelveProps::CeilingFor(Theme.Name), Outline, Shape.Axis, Doorways, DelveRoomGeo::HalfWall, Dungeon::WallHeight,
		DelveProps::MakeStyle(Theme), RoomType == ERoomType::Boss, KeepClear, &CeilingFeet);
	for (const DelveProps::FPart& Part : Ceiling.Parts)
	{
		AddInstance(DelveProps::MeshPath(Part.Shape), DelveProps::PlacePart(Part, FVector::ZeroVector, 0.f), Dungeon::Opaque(Part.Color), false, false, Part.Surface);
	}
	CeilingParts = Ceiling.Parts.Num();
}

void ADungeonRoom::BuildDetail(const FDungeonTheme& Theme, const FLinearColor& FloorColor)
{
	using namespace Dungeon;
	const int32 N = Outline.Num();
	if (N < 3)
	{
		return;
	}
	const FLinearColor Stone = Opaque(Theme.Wall * 1.15f);
	auto CornerAt = [&](int32 i, FVector2D& OutPoint, FVector2D& OutInward)
	{
		const FVector2D P = Outline[i];
		const FVector2D E1 = (P - Outline[(i + N - 1) % N]).GetSafeNormal();
		const FVector2D E2 = (Outline[(i + 1) % N] - P).GetSafeNormal();
		OutInward = (DelveRoomGeo::Perp(E1) + DelveRoomGeo::Perp(E2)).GetSafeNormal();
		OutPoint = P;
	};
	auto NearGap = [&](const FVector2D& P, float Reach)
	{
		for (const FRoomWallGap& Gap : Gaps) if (DelveRoomGeo::PointSegDist(P, Gap.A, Gap.B) < Reach) return true;
		return false;
	};

	// Square pillars wrapping the corners that jut into the room (where it bends into a wing), and slim
	// half-columns tucked into the ordinary corners.
	for (int32 i : Shape.InsideCorners)
	{
		FVector2D P, Inward;
		CornerAt(i, P, Inward);
		if (NearGap(P, 380.f))
		{
			continue;
		}
		AddSlab(FVector(P.X, P.Y, WallHeight * 0.5f), DelveRoomGeo::YawOf(Inward) + 45.f, FVector(76.f, 76.f, WallHeight), Stone);
		Nav.AddCircle(P, 56.f, 8);
	}
	for (int32 i : Shape.OutsideCorners)
	{
		FVector2D P, Inward;
		CornerAt(i, P, Inward);
		if (NearGap(P, 300.f) || FMath::FRand() < 0.35f)
		{
			continue;
		}
		const FVector2D C = P + Inward * (DelveRoomGeo::HalfWall + 30.0);
		AddSlab(FVector(C.X, C.Y, WallHeight * 0.5f), DelveRoomGeo::YawOf(Inward) + 45.f, FVector(44.f, 44.f, WallHeight), Stone, false);
		ColumnCorners.Add(i);
		// Now and then a little fallen rubble at its foot.
		if (FMath::FRand() < 0.3f)
		{
			for (int32 r = 0; r < FMath::RandRange(2, 4); ++r)
			{
				const FVector2D Bit = C + Inward * FMath::FRandRange(40.f, 110.f) + DelveRoomGeo::Perp(Inward) * FMath::FRandRange(-70.f, 70.f);
				if (Levels.IsOver(Bit, 30.f)) continue;   // not buried in a balcony
				RubbleSpots.Add(Bit);
				const float Size = FMath::FRandRange(18.f, 38.f);
				AddSlab(FVector(Bit.X, Bit.Y, Size * 0.4f), FMath::FRandRange(0.f, 90.f), FVector(Size, Size * 0.8f, Size * 0.8f), Opaque(Theme.Wall * 0.9f), false);
			}
		}
	}

	// Flagstones: patches of slightly lighter and darker stone set in the floor, squared to the room.
	const float AxisYaw = DelveRoomGeo::YawOf(Shape.Axis);
	const FVector2D Ax = Shape.Axis, Ac = DelveRoomGeo::Perp(Shape.Axis);
	const int32 Stones = FMath::Clamp(FMath::RoundToInt(Shape.Area / 1e4f / 25.f), 6, 40);
	double MinX = 1e30, MinY = 1e30, MaxX = -1e30, MaxY = -1e30;
	for (const FVector2D& P : Outline) { MinX = FMath::Min(MinX, P.X); MaxX = FMath::Max(MaxX, P.X); MinY = FMath::Min(MinY, P.Y); MaxY = FMath::Max(MaxY, P.Y); }
	for (int32 k = 0, Tries = 0; k < Stones && Tries < Stones * 6; ++Tries)
	{
		const FVector2D C(FMath::FRandRange(MinX, MaxX), FMath::FRandRange(MinY, MaxY));
		const float SX = FMath::FRandRange(140.f, 340.f), SY = FMath::FRandRange(120.f, 260.f);
		// (Never near the rune plates: a lighter flagstone there would pass for one.)
		bool bInside = Secret != ESecretKind::RunePlates || C.Size() > 600.0 + FMath::Max(SX, SY);
		for (const FVector2D& Corner : { C + Ax * (SX * 0.5) + Ac * (SY * 0.5), C - Ax * (SX * 0.5) + Ac * (SY * 0.5), C + Ax * (SX * 0.5) - Ac * (SY * 0.5), C - Ax * (SX * 0.5) - Ac * (SY * 0.5) })
		{
			bInside &= Nav.CanStand(Corner, 10.f);
		}
		if (!bInside)
		{
			continue;
		}
		const float Tone = FMath::RandBool() ? 0.9f : 1.08f;
		AddSlab(FVector(C.X, C.Y, 0.6f), AxisYaw, FVector(SX, SY, 1.2f), Opaque(FloorColor * Tone), false, FloorSurface);
		++k;
	}

	// Banners on some long walls, clear of torches and doorways. In old, decaying places most hang in tatters.
	if (RoomType != ERoomType::Hidden && FMath::FRand() < 0.65f)
	{
		static const FLinearColor Cloth[4] = { FLinearColor(0.32f, 0.04f, 0.04f), FLinearColor(0.05f, 0.09f, 0.28f), FLinearColor(0.18f, 0.12f, 0.04f), FLinearColor(0.12f, 0.2f, 0.08f) };
		const DelveProps::FStyle Style = DelveProps::MakeStyle(Theme);
		const FLinearColor Colour = Opaque(Theme.Name.Contains(TEXT("Cultist")) ? Style.Cloth : Cloth[FMath::RandRange(0, 3)]);
		const float TornChance = DelveProps::IsDecayed(Theme.Name) ? 0.75f : 0.25f;
		const int32 MaxBanners = RoomType == ERoomType::Boss ? 3 : 2;
		int32 Hung = 0;
		TArray<int32> Walls = Shape.LongWalls;
		for (int32 i = Walls.Num() - 1; i > 0; --i) Walls.Swap(i, FMath::RandRange(0, i));
		for (int32 e : Walls)
		{
			if (Hung >= MaxBanners) break;
			const FVector2D A = Outline[e];
			const FVector2D B = Outline[(e + 1) % N];
			const FVector2D U = (B - A).GetSafeNormal();
			// A few tries along the wall for a stretch clear of doorways, torches, other banners and where the
			// ceiling's ribs or struts come down (the rod is 1.5 m long).
			FVector2D P;
			bool bClear = false;
			for (int32 Try = 0; Try < 8 && !bClear; ++Try)
			{
				P = A + (B - A) * FMath::FRandRange(0.25f, 0.75f);
				bClear = !NearGap(P, 400.f);
				for (const FVector2D& T : TorchSpots) bClear &= FVector2D::Distance(T, P) > 220.0;
				for (const FVector2D& Other : BannerSpots) bClear &= FVector2D::Distance(Other, P) > 300.0;
				for (const FVector2D& Foot : CeilingFeet) bClear &= FVector2D::Distance(Foot, P) > 125.0;
				bClear &= !Levels.IsOver(P + DelveRoomGeo::Perp(U) * (DelveRoomGeo::HalfWall + 40.f), 120.f);   // nor down over a balcony
			}
			if (!bClear) continue;
			const DelveProps::FProp Banner = DelveProps::Banner(Style, Colour, FMath::FRand() < TornChance, WallHeight);
			const FVector2D Spot = P + DelveRoomGeo::Perp(U) * (DelveRoomGeo::HalfWall + Banner.HalfDepth);
			AddProp(Banner, FVector(Spot.X, Spot.Y, 0.f), DelveRoomGeo::YawOf(DelveRoomGeo::Perp(U)));
			BannerSpots.Add(P);
			++Hung;
		}
	}
}


// ---------------------------------------------------------------------------------------------
// Doors

void ADungeonRoom::RegisterDoor(ADungeonDoor* Door)
{
	if (Door)
	{
		Doors.AddUnique(Door);
	}
}

void ADungeonRoom::RefreshDoors()
{
	for (ADungeonDoor* Door : Doors)
	{
		if (Door)
		{
			Door->Refresh();
		}
	}
}

FVector ADungeonRoom::ClampToInterior(const FVector& Location, float Margin) const
{
	// The nearest spot inside the walls, off any pillar or prop, so nothing spawns stuck.
	return Nav.HasOutline() ? NearestStandable(Location, FMath::Max(40.f, Margin * 0.6f)) : Location;
}

void ADungeonRoom::NoteObstacleBox(const FVector& C, const FVector& Size)
{
	// Only solid things standing on the floor that a body can't step over: not low daises, nothing
	// hanging overhead.
	const float Bottom = C.Z - Size.Z * 0.5f;
	const float Top = C.Z + Size.Z * 0.5f;
	if (!Nav.HasOutline() || Size.Z <= 50.f || Top <= 50.f || Bottom > 120.f || !FFloorPlan::PointInPolygon(FVector2D(C.X, C.Y), Outline))
	{
		return;
	}
	Nav.AddBox(FVector2D(C.X, C.Y), FVector2D(Size.X * 0.5f, Size.Y * 0.5f));
}

FVector2D ADungeonRoom::ToNav(const FVector& World) const
{
	const FVector Local = World - GetActorLocation();
	return FVector2D(Local.X, Local.Y);
}

FVector ADungeonRoom::FromNav(const FVector2D& Local, float Z) const
{
	const FVector Center = GetActorLocation();
	return FVector(Center.X + Local.X, Center.Y + Local.Y, Z);
}

bool ADungeonRoom::FindPath(const FVector& From, const FVector& To, float Radius, TArray<FVector>& OutPath) const
{
	OutPath.Reset();
	TArray<FVector2D> Local;
	if (!Nav.FindPath(ToNav(From), ToNav(To), Radius, Local))
	{
		return false;
	}
	for (const FVector2D& P : Local)
	{
		OutPath.Add(FromNav(P, From.Z));
	}
	return true;
}

bool ADungeonRoom::IsWalkClear(const FVector& From, const FVector& To, float Radius) const
{
	return !Nav.HasOutline() || Nav.IsClear(ToNav(From), ToNav(To), Radius);
}

FVector ADungeonRoom::NearestStandable(const FVector& Location, float Radius) const
{
	if (!Nav.HasOutline())
	{
		return Location;
	}
	return FromNav(Nav.NearestStandable(ToNav(Location), Radius), Location.Z);
}
