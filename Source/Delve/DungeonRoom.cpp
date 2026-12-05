#include "DungeonRoom.h"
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

namespace
{
	constexpr float HalfWall = Dungeon::WallThickness * 0.5f;   // each room builds its own half of a shared wall

	FVector2D Perp(const FVector2D& V) { return FVector2D(-V.Y, V.X); }   // to the left: into a counter-clockwise room

	float PointSegDist(const FVector2D& P, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D AB = B - A;
		const double L2 = AB.X * AB.X + AB.Y * AB.Y;
		double T = L2 > 0.0 ? ((P.X - A.X) * AB.X + (P.Y - A.Y) * AB.Y) / L2 : 0.0;
		T = FMath::Clamp(T, 0.0, 1.0);
		return static_cast<float>(FVector2D::Distance(P, FVector2D(A.X + AB.X * T, A.Y + AB.Y * T)));
	}

	float YawOf(const FVector2D& V) { return FMath::RadiansToDegrees(FMath::Atan2(V.Y, V.X)); }
}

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
		const FVector2D Along = Perp(Owner.DoorDir) * (Dungeon::DoorWidth * 0.5f);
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
	const FVector2D P = ToNav(WorldLocation);
	if (!Nav.CanStand(P, 200.f))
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
	AddLight(DelveProps::PlacePoint(DelveProps::TorchLightSpot(), WallPoint, Yaw), FlameColor, 380.f, 1700.f, true);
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
	auto Build = [&](TObjectPtr<UProceduralMeshComponent>& Mesh, float Z, float NormalZ, const FLinearColor& Color)
	{
		Mesh = NewObject<UProceduralMeshComponent>(this);
		Mesh->SetupAttachment(Root);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->RegisterComponent();
		TArray<FVector> Vertices;
		TArray<FVector> Normals;
		TArray<FVector2D> UVs;
		for (const FVector2D& P : Outline)
		{
			Vertices.Add(FVector(P.X, P.Y, Z));
			Normals.Add(FVector(0.f, 0.f, NormalZ));
			UVs.Add(FVector2D(P.X / 400.0, P.Y / 400.0));
		}
		// Both windings, so it shows whichever way the engine faces triangles (the far side is never seen).
		TArray<int32> Both = Tris;
		for (int32 t = 0; t + 2 < Tris.Num(); t += 3)
		{
			Both.Add(Tris[t]); Both.Add(Tris[t + 2]); Both.Add(Tris[t + 1]);
		}
		Mesh->CreateMeshSection(0, Vertices, Both, Normals, UVs, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
		Dungeon::ApplySurface(Mesh, Color, Z > 1.f ? CeilingSurface : FloorSurface);
	};
	Build(FloorMesh, 0.f, 1.f, FloorColor);
	Build(CeilingMesh, Dungeon::WallHeight, -1.f, CeilingColor);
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
		const FVector2D In = Perp(U);
		const bool bOutside = IsOutside((A + B) * 0.5 - In * 10.0);
		// At an inward corner the inside faces of two slabs leave a notch; stretch the ends to close it.
		auto Stretch = [&](int32 Corner)
		{
			const float Ang = Angles[Corner];
			return Ang > 180.5f ? HalfWall * FMath::Tan(FMath::DegreesToRadians((Ang - 180.f) * 0.5f)) : 0.f;
		};
		const double StartExtra = Stretch(e), EndExtra = Stretch((e + 1) % N);

		// The gaps on this edge, as distances along it.
		struct FSpan { double From, To; bool bDoor; };
		TArray<FSpan> Holes;
		for (const FRoomWallGap& Gap : Gaps)
		{
			if (PointSegDist(Gap.A, A, B) < 3.f && PointSegDist(Gap.B, A, B) < 3.f)
			{
				double T0 = (Gap.A - A).X * U.X + (Gap.A - A).Y * U.Y;
				double T1 = (Gap.B - A).X * U.X + (Gap.B - A).Y * U.Y;
				if (T0 > T1) Swap(T0, T1);
				Holes.Add({ T0, T1, !Gap.bSecret });
			}
		}
		Holes.Sort([](const FSpan& X, const FSpan& Y) { return X.From < Y.From; });

		const float Thick = bOutside ? WallThickness : HalfWall;
		const double Offset = bOutside ? 0.0 : HalfWall * 0.5;     // slab centre, in from the line
		auto Piece = [&](double From, double To, float ZBottom, float ZTop)
		{
			if (To - From < 1.0 || ZTop - ZBottom < 1.f) return;
			const FVector2D C = A + U * ((From + To) * 0.5) + In * Offset;
			AddSlab(FVector(C.X, C.Y, (ZBottom + ZTop) * 0.5f), YawOf(U), FVector(To - From, Thick, ZTop - ZBottom), WallColor, true, WallSurface);
		};
		// A plinth along the foot of the wall and a cornice under the ceiling, standing a little proud of it.
		auto Trim = [&](double From, double To)
		{
			if (To - From < 20.0) return;
			const FVector2D Foot = A + U * ((From + To) * 0.5) + In * (HalfWall + DelveProps::PlinthDepth * 0.5f);
			AddSlab(FVector(Foot.X, Foot.Y, DelveProps::PlinthTop * 0.5f), YawOf(U), FVector(To - From, DelveProps::PlinthDepth, DelveProps::PlinthTop), TrimColor, false, WallSurface == DelveSurfaces::ESurface::Rock ? WallSurface : DelveSurfaces::ESurface::Stone);
			const FVector2D Top = A + U * ((From + To) * 0.5) + In * (HalfWall + 8.0);
			AddSlab(FVector(Top.X, Top.Y, WallHeight - 16.f), YawOf(U), FVector(To - From, 16.f, 32.f), CorniceColor, false, WallSurface == DelveSurfaces::ESurface::Rock ? WallSurface : DelveSurfaces::ESurface::Stone);
		};
		// A doorway gets jambs either side and a header over it, in paler dressed stone.
		auto Frame = [&](double From, double To)
		{
			for (const double At : { From - 22.0, To + 22.0 })
			{
				const FVector2D J = A + U * At + In * (HalfWall * 0.5 + 8.0);
				AddSlab(FVector(J.X, J.Y, DoorHeight * 0.5f), YawOf(U), FVector(44.f, HalfWall + 16.f, DoorHeight), FrameColor, false, WallSurface == DelveSurfaces::ESurface::Rock ? WallSurface : DelveSurfaces::ESurface::Stone);
			}
			const FVector2D H = A + U * ((From + To) * 0.5) + In * (HalfWall * 0.5 + 8.0);
			AddSlab(FVector(H.X, H.Y, DoorHeight + 22.f), YawOf(U), FVector(To - From + 88.0, HalfWall + 16.f, 44.f), FrameColor, false, WallSurface == DelveSurfaces::ESurface::Rock ? WallSurface : DelveSurfaces::ESurface::Stone);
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
				bClear &= PointSegDist(P, Gap.A, Gap.B) > 260.f;
			}
			if (bClear) Candidates.Add({ P, Perp(U) });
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
		const FVector2D WP = Chosen[t].Point + Chosen[t].In * HalfWall;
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
	AddLight(FVector(0.f, 0.f, WallHeight - 80.f), bBoss ? FLinearColor(1.f, 0.3f, 0.25f) : Theme.Fill, bBoss ? 300.f : 150.f, FillRadius);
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
		AddLight(FVector(Far.X, Far.Y, WallHeight - 80.f), bBoss ? FLinearColor(1.f, 0.3f, 0.25f) : Theme.Fill, bBoss ? 200.f : 100.f, 1600.f);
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
		Nav.SetOutline(FFloorPlan::Inset(Outline, HalfWall));
	}
	Shape = FFloorPlan::Analyse(Outline, Soft);

	BuildFloorAndCeiling(FloorColor, CeilingColor);
	BuildWalls(WallColor);
	PlaceTorchesAndLights(Theme);
	BuildCeiling(Theme);   // before the detail: banners keep clear of where its ribs and struts meet the walls
	BuildDetail(Theme, FloorColor);

	const FLinearColor Accent = Opaque(Theme.Wall * 1.5f);
	switch (RoomType)
	{
	case ERoomType::Normal:
	{
		// A quarter of combat rooms are set pieces (furnished in DressRoom); they skip the random layout
		// clutter, except a collapsed hall, which welcomes more rubble.
		if (FMath::FRand() < 0.25f)
		{
			const TArray<DelveProps::ESetPiece> Options = DelveProps::SetPiecesFor(Theme.Name);
			SetPiece = Options[FMath::RandRange(0, Options.Num() - 1)];
		}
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
	const DelveProps::FProp Ceiling = DelveProps::Ceiling(DelveProps::CeilingFor(Theme.Name), Outline, Shape.Axis, Doorways, HalfWall, Dungeon::WallHeight,
		DelveProps::MakeStyle(Theme), RoomType == ERoomType::Boss, TorchSpots, &CeilingFeet);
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
		OutInward = (Perp(E1) + Perp(E2)).GetSafeNormal();
		OutPoint = P;
	};
	auto NearGap = [&](const FVector2D& P, float Reach)
	{
		for (const FRoomWallGap& Gap : Gaps) if (PointSegDist(P, Gap.A, Gap.B) < Reach) return true;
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
		AddSlab(FVector(P.X, P.Y, WallHeight * 0.5f), YawOf(Inward) + 45.f, FVector(76.f, 76.f, WallHeight), Stone);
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
		const FVector2D C = P + Inward * (HalfWall + 30.0);
		AddSlab(FVector(C.X, C.Y, WallHeight * 0.5f), YawOf(Inward) + 45.f, FVector(44.f, 44.f, WallHeight), Stone, false);
		ColumnCorners.Add(i);
		// Now and then a little fallen rubble at its foot.
		if (FMath::FRand() < 0.3f)
		{
			for (int32 r = 0; r < FMath::RandRange(2, 4); ++r)
			{
				const FVector2D Bit = C + Inward * FMath::FRandRange(40.f, 110.f) + Perp(Inward) * FMath::FRandRange(-70.f, 70.f);
				RubbleSpots.Add(Bit);
				const float Size = FMath::FRandRange(18.f, 38.f);
				AddSlab(FVector(Bit.X, Bit.Y, Size * 0.4f), FMath::FRandRange(0.f, 90.f), FVector(Size, Size * 0.8f, Size * 0.8f), Opaque(Theme.Wall * 0.9f), false);
			}
		}
	}

	// Flagstones: patches of slightly lighter and darker stone set in the floor, squared to the room.
	const float AxisYaw = YawOf(Shape.Axis);
	const FVector2D Ax = Shape.Axis, Ac = Perp(Shape.Axis);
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
			}
			if (!bClear) continue;
			const DelveProps::FProp Banner = DelveProps::Banner(Style, Colour, FMath::FRand() < TornChance, WallHeight);
			const FVector2D Spot = P + Perp(U) * (HalfWall + Banner.HalfDepth);
			AddProp(Banner, FVector(Spot.X, Spot.Y, 0.f), YawOf(Perp(U)));
			BannerSpots.Add(P);
			++Hung;
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Room pieces

void ADungeonRoom::AddParts(const DelveProps::FProp& Prop, const FVector& Spot, float Yaw)
{
	for (const DelveProps::FPart& Part : Prop.Parts)
	{
		// Solid parts collide and cast shadows; small decoration does neither (cheaper, and fewer meshes).
		const FTransform Where = DelveProps::PlacePart(Part, Spot, Yaw);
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
		for (const FRoomWallGap& Gap : Gaps) if (PointSegDist(P, Gap.A, Gap.B) < Reach) return true;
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
		|| SetPiece == ESetPiece::BoneVault || SetPiece == ESetPiece::ForgeHall;
	if (HasMasonry(Theme.Name) && RoomType != ERoomType::Hidden && !bLinedWalls)
	{
		FDelveNav Test = Nav;
		TArray<TPair<FVector, float>> Spots;
		for (int32 e = 0; e < N; ++e)
		{
			const FVector2D A = Outline[e], B = Outline[(e + 1) % N];
			const double L = FVector2D::Distance(A, B);
			if (L < 600.0) continue;
			const FVector2D U = (B - A) / L, In = Perp(U);
			const int32 Bays = FMath::Max(1, FMath::RoundToInt(static_cast<float>(L) / 440.f));
			for (int32 k = 1; k < Bays; ++k)
			{
				const FVector2D OnWall = A + U * (L * k / Bays);
				if (NearGap(OnWall, 260.f) || NearAny(TorchSpots, OnWall, 90.f) || NearAny(BannerSpots, OnWall, 110.f)) continue;
				const FVector2D P = OnWall + In * (HalfWall + 17.0);
				Spots.Add(TPair<FVector, float>(FVector(P.X, P.Y, 0.f), YawOf(In)));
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
		const float Yaw = YawOf(FVector2D(Inward.X, Inward.Y));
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
			const FVector2D In = (Perp(E1) + Perp(E2)).GetSafeNormal();
			if (NearGap(P, 320.f)) continue;
			const FVector2D C = P + In * (HalfWall + 40.0 + Prop.HalfDepth);
			const FVector Spot(C.X, C.Y, 0.f);
			if (!Nav.CanStand(C, 20.f) || !IsSpotFree(Spot, Prop.HalfWidth + 40.f) || !RunesClear(Spot, Prop.HalfWidth)) continue;
			AddProp(Prop, Spot, YawOf(In));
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
		AddProp(Prop, Spot, YawOf(FVector2D(Inward.X, Inward.Y)));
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
			const FVector2D U = (B - A) / FMath::Max(L, 1.0), In = Perp(U);
			for (double D = HW + 150.0; D <= L - HW - 150.0 && Placed < Max; D += 2.0 * HW + 45.0)
			{
				const FVector2D OnWall = A + U * D;
				if (NearGap(OnWall, HW + 140.f) || NearAny(TorchSpots, OnWall, HW + 40.f) || NearAny(BannerSpots, OnWall, HW + 60.f) || NearAny(PilasterSpots, OnWall, HW + 45.f)) continue;
				const FVector2D P = OnWall + In * (HalfWall + HD + 3.0);
				const FVector Spot(P.X, P.Y, 0.f);
				if (!Nav.CanStand(P, FMath::Min(HD, HW) * 0.8f) || !IsSpotFree(Spot, HW + 20.f) || !RunesClear(Spot, HW)) continue;
				if (Footprinted(Make(Kind, Style), Spot, YawOf(In))) ++Placed;
			}
		}
		return Placed;
	};
	// Rows of a piece set out along the room's length: Across columns either side of an aisle, Along rows.
	auto Rows = [&](EKind Kind, int32 Along, float AlongGap, float Aisle, float Shift, float Yaw, bool bTwoColumns)
	{
		const FVector2D Ax = Shape.Axis, Ac = Perp(Shape.Axis);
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
		return BestScore > -1e8f && Footprinted(Prop, Best, YawOf(FVector2D(BestIn.X, BestIn.Y)));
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
		const float AlongYaw = YawOf(Shape.Axis);   // facing down the room's length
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
					const float A = FMath::DegreesToRadians(YawOf(Shape.Axis) + 45.f + k * 90.f);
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
		default:
			break;
		}
		FloorMinFromHeart = 350.f;
	}

	auto CapOf = [](EKind Kind) { return (Kind == EKind::Candles || Kind == EKind::Rubble || Kind == EKind::Puddle || Kind == EKind::Roots || Kind == EKind::Crystals || Kind == EKind::Mushrooms) ? 3 : 2; };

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
			const FVector2D Face = P + In * (HalfWall / FMath::Max(0.3f, FMath::Sin(FMath::DegreesToRadians(Angle * 0.5f))));
			AddProp(Cobweb(Style, Angle, FMath::FRandRange(70.f, 130.f), Dungeon::WallHeight), FVector(Face.X, Face.Y, 0.f), YawOf(In));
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
			if (PointSegDist(Q, Outline[a], Outline[b]) < HalfWall + 25.f) return false;
		}
		return bIn;
	};
	auto LayRug = [&](const FVector2D& Centre, float Length, float Width, float Yaw, bool bRound)
	{
		const FVector2D Ax(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw))), Ac = Perp(Ax);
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
		if (SetPiece == ESetPiece::Chapel || SetPiece == ESetPiece::Library)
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
			const float Width = SetPiece == ESetPiece::Chapel ? 120.f : 200.f;
			for (float L = FMath::Clamp(static_cast<float>(Span) * 0.6f, 300.f, 1400.f); L >= 300.f && !LayRug(Centre, L, Width, YawOf(Shape.Axis), false); L -= 150.f) {}
		}
		else if (RoomType == ERoomType::Shrine || RoomType == ERoomType::Trader)
		{
			LayRug(FVector2D(0.0, 0.0), 340.f, 340.f, 0.f, true);
		}
		else if (RoomType == ERoomType::Start)
		{
			LayRug(FVector2D(0.0, 0.0), 380.f, 250.f, YawOf(Shape.Axis), false);
		}
	}

	// Age and wear: damp, moss and seeping water on the walls, stones fallen out of them, soot round the
	// braziers, old blood, scattered stones and bones, cracks in the floor. (Never on a secret wall, never
	// cracks on any wall, never over rune plates.)
	const FWear Wear = WearFor(Theme.Name, RoomType);
	auto ClearOfSecrets = [&](const FVector2D& P)
	{
		return !bHasSecretGap || PointSegDist(P, SecretA, SecretB) > 260.f;
	};
	for (int32 e = 0; e < N; ++e)
	{
		const FVector2D A = Outline[e], B = Outline[(e + 1) % N];
		const double L = FVector2D::Distance(A, B);
		if (L < 260.0) continue;
		const FVector2D U = (B - A) / L, In = Perp(U);
		const int32 Stretches = FMath::Max(1, FMath::FloorToInt(static_cast<float>(L) / 380.f));
		for (int32 k = 0; k < Stretches; ++k)
		{
			const FVector2D OnWall = A + U * (L * (k + FMath::FRandRange(0.3f, 0.7f)) / Stretches);
			if (NearGap(OnWall, 220.f) || NearAny(TorchSpots, OnWall, 130.f) || NearAny(BannerSpots, OnWall, 150.f) || NearAny(PilasterSpots, OnWall, 70.f) || !ClearOfSecrets(OnWall)) continue;
			const FVector2D Face = OnWall + In * HalfWall;
			const FVector Spot(Face.X, Face.Y, 0.f);
			if (!IsSpotFree(Spot, 150.f)) continue;   // furniture against the wall here
			const float Yaw = YawOf(In);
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

bool ADungeonRoom::KeepsWaysOpen(const FDelveNav& WithObstacle) const
{
	// From just inside each doorway, a big monster must still be able to reach every other doorway and
	// the middle of the room.
	TArray<FVector2D> Points = { FVector2D(0.0, 0.0) };
	for (const FRoomWallGap& Gap : Gaps)
	{
		const FVector2D U = (Gap.B - Gap.A).GetSafeNormal();
		Points.Add((Gap.A + Gap.B) * 0.5 + Perp(U) * 150.0);
	}
	TArray<FVector2D> Path;
	for (int32 i = 1; i < Points.Num(); ++i)
	{
		if (!WithObstacle.FindPath(Points[0], Points[i], 110.f, Path))
		{
			return false;
		}
	}
	return true;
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
		const FVector2D In = Perp(U);
		const FVector2D OnWall = A + U * FMath::FRandRange(Clearance + 40.f, static_cast<float>(L) - Clearance - 40.f);
		bool bClear = true;
		for (const FRoomWallGap& Gap : Gaps)
		{
			bClear &= PointSegDist(OnWall, Gap.A, Gap.B) > 300.f;
		}
		const FVector2D P = OnWall + In * (HalfWall + Inset);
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
		const FVector2D Side = Perp(Ax);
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
		if (HeartClearance > 800.f && Secret != ESecretKind::RunePlates)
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

// ---------------------------------------------------------------------------------------------
// Combat

void ADungeonRoom::OnPlayerEntered(ADungeonCharacter* Player)
{
	bVisited = true;
	if (bActivated)
	{
		return;
	}
	bActivated = true;

	switch (RoomType)
	{
	case ERoomType::Start:
		OnCleared(false);
		return;

	case ERoomType::Treasure:
		if (Player)
		{
			Player->AddMessage(TEXT("A treasure chamber!"), FLinearColor(1.f, 0.85f, 0.3f));
		}
		OnCleared(true);
		return;

	case ERoomType::Hidden:
		if (Player)
		{
			Player->AddMessage(TEXT("You've found a hidden chamber!"), FLinearColor(0.85f, 0.65f, 1.f));
			Delve::SecretFound(this);
		}
		OnCleared(false);
		return;

	case ERoomType::Trader:
		SpawnInteractable(EInteractKind::Trader, TEXT("Wandering Trader"), ClampToInterior(GetActorLocation(), 260.f), 340.f);
		if (Player)
		{
			Player->AddMessage(TEXT("A wandering trader has made camp here. Draughts to sell, and coin for your spare gear."), FLinearColor(1.f, 0.8f, 0.45f));
		}
		OnCleared(false);
		return;

	case ERoomType::Shrine:
		SpawnInteractable(EInteractKind::Shrine, TEXT("Forgotten Shrine"), GetActorLocation(), 300.f);
		if (Player)
		{
			Player->AddMessage(TEXT("A quiet shrine. Its blessing lasts until you leave this floor."), FLinearColor(1.f, 0.9f, 0.6f));
		}
		OnCleared(false);
		return;

	case ERoomType::Boss:
	{
		const FEnemyDef& BossDef = EnemyCatalog::Boss(BossId);
		const FVector Rise = ClampToInterior(GetActorLocation() + FVector(450.f, 0.f, 0.f), BossDef.Radius * 1.5f + 60.f);
		SpawnEnemy(BossDef, Rise, false, false);
		Delve::Sfx(this, ESfx::Roar, Rise + FVector(0.f, 0.f, 100.f), 1.3f);
		if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
		{
			GM->UpdateMusic(true);
		}
		if (Player)
		{
			Player->AddMessage(FString::Printf(TEXT("%s, %s, awakens!"), *BossDef.Name, *BossDef.Title), FLinearColor(1.f, 0.25f, 0.2f));
		}
		break;
	}

	default:
	{
		if (SetPiece != DelveProps::ESetPiece::None && Player)
		{
			Player->AddMessage(DelveProps::SetPieceName(SetPiece), FLinearColor(0.85f, 0.8f, 0.7f));
		}
		// Small rooms hold one fewer, huge halls one more (still at most nine).
		const int32 SizeBonus = Shape.SizeClass == 0 ? -1 : Shape.SizeClass == 3 ? 1 : 0;
		const int32 Count = FMath::Clamp(3 + FMath::RandRange(0, 2) + Floor / 3 + Depth / 6 + SizeBonus, 3, 9);
		// Some rooms are ambushes: a second wave pours in once the first falls (more likely where there
		// are wings and corners to come from).
		const float AmbushChance = Shape.InsideCorners.Num() >= 2 ? 0.2f : 0.15f;
		if (FMath::FRand() < AmbushChance)
		{
			PendingWave = Count / 2 + 1;
			SpawnWave(Player, Count - Count / 3);
		}
		else
		{
			SpawnWave(Player, Count);
		}
		break;
	}
	}

	if (AliveEnemies <= 0)
	{
		OnCleared(true);
	}
	else
	{
		RefreshDoors(); // seal the room (each door slams itself shut, where it is)
	}
}

const FEnemyDef& ADungeonRoom::PickThemeEnemy() const
{
	const FDungeonTheme& Theme = EnemyCatalog::Themes()[FMath::Clamp(ThemeIndex, 0, EnemyCatalog::Themes().Num() - 1)];
	const bool bHeavyAllowed = Floor > 1 || Depth >= 4;

	float Total = 0.f;
	for (int32 i = 0; i < Theme.Enemies.Num(); ++i)
	{
		if (bHeavyAllowed || !EnemyCatalog::Regular(Theme.Enemies[i]).bHeavy)
		{
			Total += Theme.Weights[i];
		}
	}
	float Roll = FMath::FRand() * Total;
	for (int32 i = 0; i < Theme.Enemies.Num(); ++i)
	{
		const FEnemyDef& Def = EnemyCatalog::Regular(Theme.Enemies[i]);
		if (!bHeavyAllowed && Def.bHeavy)
		{
			continue;
		}
		Roll -= Theme.Weights[i];
		if (Roll <= 0.f)
		{
			return Def;
		}
	}
	return EnemyCatalog::Regular(Theme.Enemies[0]);
}

void ADungeonRoom::SpawnWave(ADungeonCharacter* Player, int32 Count, bool bAmbushWave)
{
	// Big rooms are a touch likelier to hold a champion.
	const float ChampionChance = 0.12f + 0.01f * Floor + 0.04f * FMath::Max(0, Shape.SizeClass - 1);
	const int32 EliteIndex = FMath::FRand() < ChampionChance ? FMath::RandRange(0, Count - 1) : INDEX_NONE;
	// An ambush wave comes from wherever you can't see; a first wave is laid out by the room's shape.
	const FVector PlayerAt = Player ? Player->GetActorLocation() : GetActorLocation();
	const FVector PlayerFacing = Player ? Player->GetActorForwardVector() : FVector::ForwardVector;
	LastFormation = bAmbushWave ? ERoomFormation::Hiding : ChooseFormation(PlayerAt);
	LastPicks.Reset();
	for (int32 i = 0; i < Count; ++i)
	{
		const FEnemyDef& Def = PickThemeEnemy();
		const FVector Spot = PickSpawnSpot(Def, PlayerAt, PlayerFacing, LastFormation, bAmbushWave);
		if (i < SpawnsPerFrame)
		{
			SpawnEnemy(Def, Spot, i == EliteIndex, false);
		}
		else
		{
			// The rest follow over the next few frames (spots are picked now, so the formation holds).
			FQueuedSpawn& Queued = QueuedSpawns.AddDefaulted_GetRef();
			Queued.Def = &Def;
			Queued.Location = Spot;
			Queued.bElite = i == EliteIndex;
			++AliveEnemies;
		}
	}
	RefreshTicking();
}

void ADungeonRoom::FindSpawnSpots()
{
	SpawnSpots.Reset();
	double MinX = 1e30, MinY = 1e30, MaxX = -1e30, MaxY = -1e30;
	for (const FVector2D& P : Outline) { MinX = FMath::Min(MinX, P.X); MaxX = FMath::Max(MaxX, P.X); MinY = FMath::Min(MinY, P.Y); MaxY = FMath::Max(MaxY, P.Y); }
	for (double X = MinX + 80.0; X <= MaxX; X += 160.0)
	{
		for (double Y = MinY + 80.0; Y <= MaxY; Y += 160.0)
		{
			const FVector2D P(X, Y);
			if (!Nav.CanStand(P, 110.f))
			{
				continue;   // room for a big monster
			}
			bool bClear = true;
			for (const FRoomWallGap& Gap : Gaps)
			{
				bClear &= FVector2D::Distance(P, (Gap.A + Gap.B) * 0.5) > 450.0;
			}
			if (bClear)
			{
				SpawnSpots.Add(P);
			}
		}
	}
}

ERoomFormation ADungeonRoom::ChooseFormation(const FVector& PlayerLocation) const
{
	if (Shape.bGallery && FMath::FRand() < 0.7f)
	{
		return ERoomFormation::Gallery;
	}
	// Hiding needs places out of the player's sight.
	int32 Hidden = 0;
	const FVector2D From = ToNav(PlayerLocation);
	for (const FVector2D& P : SpawnSpots)
	{
		Hidden += Nav.IsClear(From, P, 5.f) ? 0 : 1;
	}
	const float Roll = FMath::FRand();
	if (Hidden >= 6 && Roll < 0.35f)
	{
		return ERoomFormation::Hiding;
	}
	return Roll < 0.7f ? ERoomFormation::FarSide : ERoomFormation::Scattered;
}

FVector ADungeonRoom::PickSpawnSpot(const FEnemyDef& Def, const FVector& PlayerLocation, const FVector& PlayerFacing, ERoomFormation Formation, bool bAmbushWave)
{
	if (SpawnSpots.Num() == 0)
	{
		return RandomInteriorPoint(nullptr, 700.f);
	}
	const FVector2D From = ToNav(PlayerLocation);
	FVector2D Facing(PlayerFacing.X, PlayerFacing.Y);
	Facing = Facing.GetSafeNormal();
	const bool bRanged = Def.Behavior == EEnemyBehavior::Ranged;
	const float MinDist = bAmbushWave ? 500.f : 700.f;
	// How far along the room's long axis the player stands (for galleries).
	const double PlayerAlong = From.X * Shape.Axis.X + From.Y * Shape.Axis.Y;
	double FarAlong = 0.0;
	for (const FVector2D& P : SpawnSpots) FarAlong = FMath::Max(FarAlong, FMath::Abs(P.X * Shape.Axis.X + P.Y * Shape.Axis.Y - PlayerAlong));

	int32 Best = INDEX_NONE;
	float BestScore = -1e9f;
	const int32 Samples = FMath::Min(SpawnSpots.Num(), 60);
	for (int32 s = 0; s < Samples; ++s)
	{
		const int32 k = Samples == SpawnSpots.Num() ? s : FMath::RandRange(0, SpawnSpots.Num() - 1);
		const FVector2D& P = SpawnSpots[k];
		const float D = static_cast<float>(FVector2D::Distance(P, From));
		float Score = FMath::FRand() * 0.6f;
		if (D < MinDist)
		{
			Score -= 5.f;                                   // never right on top of you (unless there's nowhere else)
		}
		const bool bSeen = Nav.IsClear(From, P, 5.f);
		switch (Formation)
		{
		case ERoomFormation::FarSide:
			Score += D / 1000.f;
			break;
		case ERoomFormation::Hiding:
			Score += bSeen ? 0.f : 2.f;
			Score += D < 1800.f ? 0.5f : 0.f;               // close enough to pounce
			break;
		case ERoomFormation::Gallery:
		{
			const float Along = static_cast<float>(FMath::Abs(P.X * Shape.Axis.X + P.Y * Shape.Axis.Y - PlayerAlong) / FMath::Max(1.0, FarAlong));
			Score += bRanged ? Along * 3.f : (1.f - FMath::Abs(Along - 0.55f) * 2.f) * 1.5f;   // archers at the far end, the rest between
			break;
		}
		default:
			break;
		}
		if (bRanged)
		{
			Score += D / 1500.f + (bSeen ? 1.f : -0.5f);    // archers want range and a clear shot
		}
		if (bAmbushWave)
		{
			const FVector2D To = (P - From).GetSafeNormal();
			Score += (To.X * Facing.X + To.Y * Facing.Y) < -0.2 ? 1.f : 0.f;   // and from behind
		}
		// A little room from the others in this wave.
		float Near = 2000.f;
		for (const FVector2D& T : LastPicks) Near = FMath::Min(Near, static_cast<float>(FVector2D::Distance(T, P)));
		Score += FMath::Min(Near, 600.f) / 600.f - (Near < 220.f ? 3.f : 0.f);
		if (Score > BestScore)
		{
			BestScore = Score;
			Best = k;
		}
	}
	LastPicks.Add(SpawnSpots[Best]);
	return GetActorLocation() + FVector(SpawnSpots[Best].X, SpawnSpots[Best].Y, 0.f);
}

FVector ADungeonRoom::GetPackSlot(const ADungeonEnemy* Enemy, const FVector& PlayerLocation, float Ring)
{
	// Every so often, share the ring round the player out between the melee monsters, in the order they're
	// coming at it, so each heads for its own side rather than all piling in from the front.
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	if (Now - SlotsTime > 0.5f || !SlotAngles.Contains(Enemy))
	{
		SlotsTime = Now;
		SlotAngles.Reset();
		TArray<TPair<float, const ADungeonEnemy*>> Pack;
		for (const TWeakObjectPtr<ADungeonEnemy>& Weak : Spawned)
		{
			const ADungeonEnemy* E = Weak.Get();
			if (!E || E->IsDying() || E->IsBoss() || !E->IsPackFighter())
			{
				continue;
			}
			const FVector To = E->GetActorLocation() - PlayerLocation;
			Pack.Add(TPair<float, const ADungeonEnemy*>(FMath::RadiansToDegrees(FMath::Atan2(To.Y, To.X)), E));
		}
		Pack.Sort([](const TPair<float, const ADungeonEnemy*>& A, const TPair<float, const ADungeonEnemy*>& B) { return A.Key < B.Key; });
		if (Pack.Num() > 0)
		{
			// Keep the average bearing where it is (nobody runs round the whole player), spread evenly.
			const float Step = 360.f / Pack.Num();
			float Mean = 0.f;
			for (int32 i = 0; i < Pack.Num(); ++i) Mean += Pack[i].Key - i * Step;
			Mean /= Pack.Num();
			for (int32 i = 0; i < Pack.Num(); ++i) SlotAngles.Add(Pack[i].Value, Mean + i * Step);
		}
	}
	const float* Angle = SlotAngles.Find(Enemy);
	if (!Angle)
	{
		return PlayerLocation;
	}
	const float Rad = FMath::DegreesToRadians(*Angle);
	const FVector Slot = PlayerLocation + FVector(FMath::Cos(Rad), FMath::Sin(Rad), 0.f) * Ring;
	return ClampToInterior(Slot, Enemy ? Enemy->GetRadius() + 20.f : 80.f);
}

ADungeonEnemy* ADungeonRoom::SpawnEnemy(const FEnemyDef& Def, const FVector& Location, bool bElite, bool bIsSummon, bool bSecretFight)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

	const FVector SpawnLocation(Location.X, Location.Y, GetActorLocation().Z + 300.f);
	ADungeonEnemy* Enemy = GetWorld()->SpawnActor<ADungeonEnemy>(ADungeonEnemy::StaticClass(), SpawnLocation, FRotator::ZeroRotator, Params);
	if (Enemy)
	{
		Enemy->SetMinion(bIsSummon);
		Enemy->SetSecretFight(bSecretFight);
		Enemy->InitEnemy(Def, GetPower(), this, bElite);
		if (bSecretFight)
		{
			++SecretAlive;
		}
		else
		{
			++AliveEnemies;
		}
		Spawned.Add(Enemy);
		if (Generator.IsValid())
		{
			Generator->TrackActor(Enemy);
		}
	}
	return Enemy;
}

ADungeonEnemy* ADungeonRoom::SpawnMinion(const FEnemyDef& Def, const FVector& Location, bool bIsSummon)
{
	if (bCleared)
	{
		return nullptr;
	}
	return SpawnEnemy(Def, ClampToInterior(Location, Def.Radius + 60.f), false, bIsSummon);
}

FVector ADungeonRoom::RandomInteriorPoint(const ADungeonCharacter* Player, float MinDistanceFromPlayer) const
{
	const FVector Center = GetActorLocation();
	double MinX = 1e30, MinY = 1e30, MaxX = -1e30, MaxY = -1e30;
	for (const FVector2D& P : Outline) { MinX = FMath::Min(MinX, P.X); MaxX = FMath::Max(MaxX, P.X); MinY = FMath::Min(MinY, P.Y); MaxY = FMath::Max(MaxY, P.Y); }
	FVector Candidate = Center;
	FVector Fallback = Center;
	for (int32 Try = 0; Try < 40; ++Try)
	{
		const FVector2D P(FMath::FRandRange(MinX, MaxX), FMath::FRandRange(MinY, MaxY));
		if (!Nav.CanStand(P, 90.f))
		{
			continue;   // outside the walls, or inside a pillar or a prop
		}
		Candidate = Center + FVector(P.X, P.Y, 0.f);
		Fallback = Candidate;
		if (!Player || FVector::Dist2D(Candidate, Player->GetActorLocation()) >= MinDistanceFromPlayer)
		{
			return Candidate;
		}
	}
	return Fallback;
}

void ADungeonRoom::OnEnemyKilled(ADungeonEnemy* Enemy, const FVector& Location, bool bGiveLoot)
{
	if (Enemy && Enemy->IsSecretFight())
	{
		SecretAlive = FMath::Max(0, SecretAlive - 1);
		if (bGiveLoot)
		{
			const FEnemyDef& Def = Enemy->GetDef();
			if (Def.BonusLoot > 0)
			{
				// A mimic leaves a proper hoard behind.
				TArray<FItemData> Items;
				for (int32 i = 0; i < Def.BonusLoot + RollLuckExtras(); ++i)
				{
					Items.Add(Dungeon::RollItem(DropLevel() + 1, Dungeon::EnchantChance * 3.f));
				}
				const int32 Gold = FMath::RoundToInt(FMath::FRandRange(40.f, 80.f) * GetPower() * Def.GoldMult);
				if (ADungeonInteractable* Pile = SpawnInteractable(EInteractKind::LootPile, TEXT("Mimic's Hoard"), Location, 320.f))
				{
					Pile->SetLoot(Items, Gold, 0);
				}
			}
			else
			{
				SpawnGold(Location, FMath::Max(1, FMath::RoundToInt(FMath::FRandRange(1.f, 3.f) * Def.GoldMult * Enemy->GetPower())));
			}
		}
		if (SecretAlive == 0)
		{
			RefreshDoors();
			if (bTrialActive)
			{
				TrialSucceeded();
			}
		}
		return;
	}

	AliveEnemies = FMath::Max(0, AliveEnemies - 1);
	if (bCleared || !Enemy)
	{
		return;
	}

	if (Enemy->IsBoss())
	{
		// Everything else in the chamber crumbles with its master.
		bCleared = true;
		if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
		{
			GM->RecordBossKill(Enemy->GetDef().BossId);
		}
		for (const TWeakObjectPtr<ADungeonEnemy>& Other : Spawned)
		{
			if (Other.IsValid() && Other.Get() != Enemy)
			{
				Other->Dismiss();
			}
		}
		RefreshDoors();
		SpawnBossRewards(Enemy->GetDef());
		return;
	}

	// Regular drops (summoned minions don't drop anything, so bosses can't be farmed).
	if (bGiveLoot && !Enemy->IsMinion())
	{
		const float GoldRoll = FMath::FRandRange(1.f, 3.f) * Enemy->GetDef().GoldMult * Enemy->GetPower();
		SpawnGold(Location, FMath::Max(1, FMath::RoundToInt(GoldRoll)));

		const float GearChance = Enemy->IsElite() ? 1.f : 0.06f;
		FItemData Echo;
		if (RollEcho(Dungeon::EEchoSource::Kill, Echo))
		{
			SpawnGearWithLuck(Location + FVector(60.f, 0.f, 0.f), Echo);
		}
		else if (FMath::FRand() < GearChance)
		{
			const int32 Level = DropLevel() + (Enemy->IsElite() ? 2 : 0);
			SpawnGearWithLuck(Location + FVector(60.f, 0.f, 0.f), Dungeon::RollItem(Level, Dungeon::EnchantChance * (Enemy->IsElite() ? 3.f : 1.f)));
		}
		else if (FMath::FRand() < 0.05f)
		{
			SpawnPickup(EPickupType::Draught, Location + FVector(-60.f, 0.f, 0.f));
		}
	}

	if (AliveEnemies == 0 && bActivated)
	{
		if (PendingWave > 0)
		{
			const int32 Count = PendingWave;
			PendingWave = 0;
			ADungeonCharacter* Player = Cast<ADungeonCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
			if (Player)
			{
				Player->AddMessage(TEXT("Ambush! More foes pour in!"), FLinearColor(1.f, 0.4f, 0.2f));
				Delve::Sfx(this, ESfx::GateSlam, Player->GetActorLocation());
			}
			SpawnWave(Player, Count, true);
		}
		else
		{
			OnCleared(true);
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Rewards

void ADungeonRoom::OnCleared(bool bGiveReward)
{
	const bool bWasFight = bActivated && RoomType != ERoomType::Start && RoomType != ERoomType::Shrine && RoomType != ERoomType::Trader && RoomType != ERoomType::Hidden && RoomType != ERoomType::Treasure;
	bCleared = true;
	RefreshDoors();
	if (bWasFight)
	{
		if (FRunStats* RunStats = Delve::ActiveRun(this))
		{
			++RunStats->RoomsCleared;
		}
		Delve::UiSfx(this, ESfx::RoomClear);   // (the doors creak open by themselves)
	}
	else if (RoomType == ERoomType::Treasure)
	{
		Delve::UiSfx(this, ESfx::KeyPickup);
	}

	const FVector Center = GetActorLocation();
	ADungeonCharacter* Player = Cast<ADungeonCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));

	// Keys appear once the room is safe. In the start room they sit off to the side.
	const float KeyOffsetY = (RoomType == ERoomType::Start) ? 500.f : 0.f;
	for (int32 i = 0; i < KeysToDrop.Num(); ++i)
	{
		const float Spread = 160.f * (i - (KeysToDrop.Num() - 1) * 0.5f);
		SpawnPickup(EPickupType::Key, Center + FVector(150.f, KeyOffsetY + Spread, 0.f), FItemData(), 0, KeysToDrop[i]);
	}
	if (KeysToDrop.Num() > 0 && Player && RoomType != ERoomType::Start)
	{
		Player->AddMessage(TEXT("Something glints in the middle of the chamber..."), Dungeon::KeyColor(KeysToDrop[0]));
	}
	KeysToDrop.Reset();

	if (!bGiveReward || !Player)
	{
		return;
	}

	if (RoomType == ERoomType::Treasure)
	{
		// A guaranteed upgrade for something you wear, plus some extras.
		SpawnGearWithLuck(Center, UpgradeFor(Player, FMath::RandRange(1, 2), Dungeon::EnchantChance * 3.f));
		SpawnPickup(EPickupType::Gear, Center + FVector(-200.f, 150.f, 0.f), Dungeon::RollItem(DropLevel(), Dungeon::EnchantChance));
		SpawnGold(Center + FVector(-200.f, -150.f, 0.f), FMath::RoundToInt(FMath::FRandRange(20.f, 40.f) * GetPower()));
		return;
	}

	// A cleared combat room pays out gear or a pile of gold.
	if (FMath::FRand() < 0.45f)
	{
		SpawnGearWithLuck(Center + FVector(-150.f, 0.f, 0.f), Dungeon::RollItem(DropLevel(), Dungeon::EnchantChance));
	}
	else
	{
		SpawnGold(Center + FVector(-150.f, 0.f, 0.f), FMath::RoundToInt(FMath::FRandRange(5.f, 10.f) * GetPower()));
	}
	Player->AddMessage(TEXT("Chamber cleared"), FLinearColor(0.7f, 1.f, 0.7f));
}

void ADungeonRoom::SpawnBossRewards(const FEnemyDef& BossDef)
{
	Delve::UiSfx(this, ESfx::BossDefeated);
	if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
	{
		GM->UpdateMusic(false);
	}
	ADungeonCharacter* Player = Cast<ADungeonCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const FVector Center = GetActorLocation();

	// --- The hoard ---
	TArray<FItemData> Hoard;

	// 0-3 pieces of "next level" gear: the same kind of item you wear, one rating higher
	// (rating 9 rolls over into the next tier). Each piece targets a different slot.
	const float Roll = FMath::FRand();
	const int32 NextLevelCount = Roll < 0.15f ? 0 : Roll < 0.55f ? 1 : Roll < 0.85f ? 2 : 3;
	if (Player)
	{
		TArray<int32> Worn;
		for (int32 s = 0; s < Dungeon::NumGearSlots; ++s)
		{
			if (!Player->GetEquippedItem(static_cast<EGearSlot>(s)).IsEmpty())
			{
				Worn.Add(s);
			}
		}
		for (int32 i = Worn.Num() - 1; i > 0; --i)
		{
			Worn.Swap(i, FMath::RandRange(0, i));
		}
		for (int32 i = 0; i < NextLevelCount && i < Worn.Num(); ++i)
		{
			const FItemData& Current = Player->GetEquippedItem(static_cast<EGearSlot>(Worn[i]));
			Hoard.Add(Dungeon::MakeItem(Current.Type, CappedUpgradeLevel(Current.Level, 1), Dungeon::EnchantChance * 2.f));
		}
	}

	// A bunch of gear from the floor's current tier, any rating (mostly for selling).
	const int32 TierBase = Dungeon::TierOf(Dungeon::FloorItemLevel(Floor)) * Dungeon::RatingsPerTier;
	const int32 Fodder = FMath::RandRange(3, 6);
	for (int32 i = 0; i < Fodder; ++i)
	{
		Hoard.Add(Dungeon::RollItem(TierBase + FMath::RandRange(0, Dungeon::RatingsPerTier - 1), Dungeon::EnchantChance));
	}

	FItemData Echo;
	if (RollEcho(Dungeon::EEchoSource::Boss, Echo))
	{
		Hoard.Add(Echo);
	}

	// Luck can add a couple of extra pieces to the pile.
	const int32 LuckExtras = RollLuckExtras();
	for (int32 i = 0; i < LuckExtras; ++i)
	{
		Hoard.Add(Dungeon::RollItem(TierBase + FMath::RandRange(0, Dungeon::RatingsPerTier - 1), Dungeon::EnchantChance));
	}
	if (LuckExtras > 0 && Player)
	{
		Player->AddMessage(FString::Printf(TEXT("Fortune smiles: the hoard holds %d extra item%s!"), LuckExtras, LuckExtras > 1 ? TEXT("s") : TEXT("")), FLinearColor(0.6f, 1.f, 0.5f));
	}

	const int32 Gold = FMath::RoundToInt(FMath::FRandRange(60.f, 120.f) * GetPower() * BossDef.GoldMult);
	const int32 Draughts = FMath::RandBool() ? 1 : 0;

	if (ADungeonInteractable* Pile = SpawnInteractable(EInteractKind::LootPile, TEXT("The Hoard"), Center, 320.f))
	{
		Pile->SetLoot(Hoard, Gold, Draughts);
	}

	// --- The way on, and the way home ---
	// Stairs one side of the hoard and the portal the other, along whichever line has the most room.
	FVector2D Way(1.0, 0.0);
	float BestRoom = -1.f;
	for (int32 a = 0; a < 16; ++a)
	{
		const FVector2D D(FMath::Cos(a * PI / 8.f), FMath::Sin(a * PI / 8.f));
		float Room = 0.f;
		for (float R = 200.f; R <= 1200.f; R += 100.f)
		{
			if (!Nav.CanStand(D * R, 200.f) || !Nav.CanStand(-D * R, 200.f)) break;
			Room = R;
		}
		if (Room > BestRoom) { BestRoom = Room; Way = D; }
	}
	const float Reach = FMath::Clamp(BestRoom, 350.f, 700.f);
	const FVector StairsAt = ClampToInterior(Center + FVector(Way.X, Way.Y, 0.f) * Reach, 220.f);
	const FVector PortalAt = ClampToInterior(Center - FVector(Way.X, Way.Y, 0.f) * Reach, 220.f);
	SpawnInteractable(EInteractKind::Stairs, TEXT("Stairs Down"), StairsAt, 320.f);
	if (ADungeonInteractable* Portal = SpawnInteractable(EInteractKind::Portal, TEXT("Portal to Lanternrest"), PortalAt, 300.f))
	{
		Portal->SetActorRotation(FRotator(0.f, 0.f, 0.f));
	}

	if (Player)
	{
		Player->AddMessage(FString::Printf(TEXT("%s is slain!"), *BossDef.Name), FLinearColor(1.f, 0.8f, 0.3f));
		Player->AddMessage(TEXT("Claim the hoard, then descend - or step through the portal to go home."), FLinearColor(0.8f, 0.6f, 1.f));
	}
}

ADungeonPickup* ADungeonRoom::SpawnPickup(EPickupType Type, const FVector& Location, const FItemData& Item, int32 Amount, int32 KeyIndex)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	const FVector Ground = ClampToInterior(FVector(Location.X, Location.Y, GetActorLocation().Z), 80.f);
	ADungeonPickup* Pickup = GetWorld()->SpawnActor<ADungeonPickup>(ADungeonPickup::StaticClass(), Ground, FRotator::ZeroRotator, Params);
	if (Pickup)
	{
		Pickup->InitPickup(Type, Item, Amount, KeyIndex);
		if (Generator.IsValid())
		{
			Generator->TrackActor(Pickup);
		}
	}
	return Pickup;
}

ADungeonEnemy* ADungeonRoom::DebugSpawn(const FEnemyDef& Def, const FVector& Near, bool bElite)
{
	return SpawnEnemy(Def, ClampToInterior(Near, Def.Radius + 60.f), bElite, false);
}

void ADungeonRoom::DebugEcho(const FVector& Location)
{
	FItemData Echo;
	if (RollEcho(Dungeon::EEchoSource::Boss, Echo, true))
	{
		SpawnGearWithLuck(Location, Echo);
	}
}

bool ADungeonRoom::RollEcho(Dungeon::EEchoSource Source, FItemData& OutItem, bool bForce) const
{
	const ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>();
	if (!GM)
	{
		return false;
	}
	const int32 Deepest = GM->GetDeepestFloor();
	if (!bForce && (Floor > Deepest - Dungeon::EchoMinFloorGap || FMath::FRand() >= Dungeon::EchoChance(Source, Deepest)))
	{
		return false;
	}
	const int32 Level = FMath::Max(0, Dungeon::FloorItemLevel(Deepest) + FMath::RandRange(0, 1));

	// For a slot where you're behind (empty slots too), the further behind the likelier.
	// The type within the slot is random, so a weapon echo can be any weapon.
	EGearSlot Slot = static_cast<EGearSlot>(FMath::RandRange(0, Dungeon::NumGearSlots - 1));
	if (const ADungeonCharacter* Player = Cast<ADungeonCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		const FItemData& Main = Player->GetEquippedItem(EGearSlot::MainHand);
		const bool bTwoHanded = !Main.IsEmpty() && Dungeon::WeaponProfile(Main.Type).bTwoHanded;
		TArray<EGearSlot> Behind;
		TArray<float> Weights;
		float Total = 0.f;
		for (int32 s = 0; s < Dungeon::NumGearSlots; ++s)
		{
			const EGearSlot Candidate = static_cast<EGearSlot>(s);
			if (Candidate == EGearSlot::OffHand && bTwoHanded)
			{
				continue;
			}
			const FItemData& Worn = Player->GetEquippedItem(Candidate);
			const int32 Gap = Worn.IsEmpty() ? Level + 2 : Level - Worn.Level;
			if (Gap > 1)
			{
				Behind.Add(Candidate);
				Weights.Add(static_cast<float>(FMath::Min(Gap, 10)));
				Total += Weights.Last();
			}
		}
		float Pick = FMath::FRand() * Total;
		for (int32 i = 0; i < Behind.Num(); ++i)
		{
			Pick -= Weights[i];
			if (Pick <= 0.f || i == Behind.Num() - 1)
			{
				Slot = Behind[i];
				break;
			}
		}
	}
	OutItem = Dungeon::RollItemForSlot(Slot, Level, Dungeon::EnchantChance);
	return true;
}

int32 ADungeonRoom::CappedUpgradeLevel(int32 CurrentLevel, int32 Bonus) const
{
	return Dungeon::CappedUpgradeLevel(CurrentLevel, Bonus, Floor);
}

FItemData ADungeonRoom::UpgradeFor(const ADungeonCharacter* Player, int32 Bonus, float InEnchantChance) const
{
	// Pick something the player wears and make a better one; fill an empty slot if there's nothing worn.
	if (Player)
	{
		TArray<int32> Worn;
		TArray<int32> Empty;
		for (int32 s = 0; s < Dungeon::NumGearSlots; ++s)
		{
			(Player->GetEquippedItem(static_cast<EGearSlot>(s)).IsEmpty() ? Empty : Worn).Add(s);
		}
		if (Worn.Num() > 0 && (Empty.Num() == 0 || FMath::FRand() < 0.75f))
		{
			const FItemData& Current = Player->GetEquippedItem(static_cast<EGearSlot>(Worn[FMath::RandRange(0, Worn.Num() - 1)]));
			return Dungeon::MakeItem(Current.Type, CappedUpgradeLevel(Current.Level, Bonus), InEnchantChance);
		}
		if (Empty.Num() > 0)
		{
			return Dungeon::RollItemForSlot(static_cast<EGearSlot>(Empty[FMath::RandRange(0, Empty.Num() - 1)]), DropLevel() + Bonus, InEnchantChance);
		}
	}
	return Dungeon::RollItem(DropLevel() + Bonus, InEnchantChance);
}

int32 ADungeonRoom::RollLuckExtras() const
{
	const ADungeonCharacter* Player = Cast<ADungeonCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Player || FMath::FRand() >= Player->GetStats().Luck)
	{
		return 0;
	}
	return FMath::RandRange(1, 2);
}

void ADungeonRoom::SpawnGearWithLuck(const FVector& Location, const FItemData& Item)
{
	SpawnPickup(EPickupType::Gear, Location, Item);
	const int32 Extras = RollLuckExtras();
	for (int32 i = 0; i < Extras; ++i)
	{
		const FVector Offset = FVector::ForwardVector.RotateAngleAxis(FMath::FRandRange(0.f, 360.f), FVector::UpVector) * 140.f;
		SpawnPickup(EPickupType::Gear, Location + Offset, Dungeon::RollItem(DropLevel(), Dungeon::EnchantChance));
	}
	if (Extras > 0)
	{
		if (ADungeonCharacter* Player = Cast<ADungeonCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
		{
			Player->AddMessage(FString::Printf(TEXT("Fortune smiles: %d extra item%s!"), Extras, Extras > 1 ? TEXT("s") : TEXT("")), FLinearColor(0.6f, 1.f, 0.5f));
		}
	}
}

void ADungeonRoom::SpawnGold(const FVector& Location, int32 Amount)
{
	SpawnPickup(EPickupType::Gold, Location, FItemData(), FMath::Max(1, Amount));
}

ADungeonInteractable* ADungeonRoom::SpawnInteractable(EInteractKind Kind, const FString& Name, const FVector& Location, float Radius,
	int32 Tier, bool bMimic, bool bVault, const FLinearColor& Tint, const FRotator& Rotation)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// Lever torches hang on the wall; everything else stands on the floor.
	const float Z = Kind == EInteractKind::LeverTorch ? Location.Z : GetActorLocation().Z;
	ADungeonInteractable* Thing = GetWorld()->SpawnActor<ADungeonInteractable>(ADungeonInteractable::StaticClass(),
		FVector(Location.X, Location.Y, Z), Rotation, Params);
	if (Thing)
	{
		Thing->Configure(this, Tier, bMimic, bVault, Tint);
		Thing->Init(Kind, Name, Radius, true);
		if (Generator.IsValid())
		{
			Generator->TrackActor(Thing);
		}
	}
	return Thing;
}

// =============================================================================================
// Chests and secrets

void ADungeonRoom::RefreshTicking()
{
	const bool bNeeded = (!IsHidden() && (TorchLightIndices.Num() > 0 || Flames.Num() > 0)) || QueuedSpawns.Num() > 0 || bTrialActive;
	if (IsActorTickEnabled() != bNeeded)
	{
		SetActorTickEnabled(bNeeded);
	}
}

void ADungeonRoom::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// The rest of a wave, a couple a frame.
	for (int32 n = 0; n < SpawnsPerFrame && QueuedSpawns.Num() > 0; ++n)
	{
		const FQueuedSpawn Next = QueuedSpawns[0];
		QueuedSpawns.RemoveAt(0);
		--AliveEnemies;   // SpawnEnemy counts it again
		if (Next.Def && !bCleared)
		{
			SpawnEnemy(*Next.Def, Next.Location, Next.bElite, false);
		}
	}
	// Torch flames flicker (only in rooms being drawn). Two out-of-step waves plus a little jitter
	// read as fire without any per-frame noise texture.
	if (!IsHidden() && TorchLightIndices.Num() > 0)
	{
		const float Now = GetWorld()->GetTimeSeconds();
		for (int32 i = 0; i < TorchLightIndices.Num(); ++i)
		{
			UPointLightComponent* Light = Lights.IsValidIndex(TorchLightIndices[i]) ? Lights[TorchLightIndices[i]].Get() : nullptr;
			if (Light)
			{
				const float Seed = i * 1.7f;
				const float Flicker = 0.88f + 0.07f * FMath::Sin(Now * 7.3f + Seed) + 0.04f * FMath::Sin(Now * 17.9f + Seed * 2.3f) + FMath::FRandRange(-0.02f, 0.02f);
				Light->SetIntensity(TorchBaseIntensity[i] * Flicker);
			}
		}
	}
	// And the flames themselves lick and sway, throwing sparks.
	if (!IsHidden() && Flames.Num() > 0)
	{
		const float Now = GetWorld()->GetTimeSeconds();
		TArray<int32, TInlineAllocator<8>> Touched;
		for (const FFlame& F : Flames)
		{
			UInstancedStaticMeshComponent* Mesh = Slabs.IsValidIndex(F.Slab) ? Slabs[F.Slab].Get() : nullptr;
			if (!Mesh)
			{
				continue;
			}
			Mesh->UpdateInstanceTransform(F.Instance, DelveProps::AnimateFlame(F.Rest, F.bSpark, F.Phase, Now), false, false, true);
			Touched.AddUnique(F.Slab);
		}
		for (const int32 Slab : Touched)
		{
			Slabs[Slab]->MarkRenderStateDirty();
		}
	}
	if (bTrialActive)
	{
		// The last ten seconds tick away audibly.
		const int32 SecondsLeft = FMath::CeilToInt(TrialDeadline - GetWorld()->GetTimeSeconds());
		if (SecondsLeft <= 10 && SecondsLeft != LastTrialTick && SecondsLeft > 0)
		{
			LastTrialTick = SecondsLeft;
			Delve::UiSfx(this, ESfx::TrialTick, SecondsLeft <= 3 ? 1.f : 0.7f);
		}
	}
	if (bTrialActive && GetWorld()->GetTimeSeconds() > TrialDeadline)
	{
		bTrialActive = false;
		Delve::UiSfx(this, ESfx::TrialFail);
		if (ADungeonCharacter* Player = Cast<ADungeonCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
		{
			Player->AddMessage(TEXT("The plinth's light gutters out. The trial is lost."), FLinearColor(1.f, 0.5f, 0.4f));
		}
	}
	RefreshTicking();   // e.g. the wave has all arrived, or the trial ended
}

float ADungeonRoom::GetTrialRemaining() const
{
	return bTrialActive ? FMath::Max(0.f, TrialDeadline - GetWorld()->GetTimeSeconds()) : 0.f;
}

bool ADungeonRoom::IsSpotFree(const FVector& RelativeLocation, float Clearance) const
{
	for (const FVector& Used : UsedSpots)
	{
		if (FVector::Dist2D(Used, RelativeLocation) < Clearance)
		{
			return false;
		}
	}
	return true;
}

int32 ADungeonRoom::RollChestTier(float IronWeight, float OrnateWeight) const
{
	const float Roll = FMath::FRand() * (1.f + IronWeight + OrnateWeight);
	return Roll < 1.f ? 0 : Roll < 1.f + IronWeight ? 1 : 2;
}

void ADungeonRoom::SpawnChest(const FVector& RelativeLocation, int32 Tier, bool bMimic, bool bVault)
{
	static const TCHAR* const Names[3] = { TEXT("Wooden Chest"), TEXT("Iron-Bound Chest"), TEXT("Ornate Chest") };
	// Face the middle of the room.
	const FVector ToCenter = (-RelativeLocation).GetSafeNormal2D();
	const FRotator Facing = ToCenter.IsNearlyZero() ? FRotator::ZeroRotator : ToCenter.Rotation();
	SpawnInteractable(EInteractKind::Chest, Names[FMath::Clamp(Tier, 0, 2)], GetActorLocation() + RelativeLocation, 200.f, Tier, bMimic, bVault, FLinearColor::White, Facing);
	UsedSpots.Add(RelativeLocation);
}

ADungeonBreakable* ADungeonRoom::SpawnBreakable(int32 Kind, const FVector& RelativeLocation, const FVector& Size, const FLinearColor& Color, float Yaw)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADungeonBreakable* Thing = GetWorld()->SpawnActor<ADungeonBreakable>(ADungeonBreakable::StaticClass(), GetActorLocation() + RelativeLocation, FRotator(0.f, Yaw, 0.f), Params);
	if (Thing)
	{
		Thing->Init(static_cast<EBreakableKind>(Kind), this, Size, Color);
		if (Generator.IsValid())
		{
			Generator->TrackActor(Thing);
		}
	}
	return Thing;
}

void ADungeonRoom::BuildAlcove(const FLinearColor& WallColor, const FLinearColor& FloorColor)
{
	// A small chamber behind the cracked wall, in the empty space outside the room.
	using namespace Dungeon;
	if (SecretBehind.Num() != 4)
	{
		return;
	}
	const float T = WallThickness, H = WallHeight;
	const FVector2D Mid = (SecretA + SecretB) * 0.5;
	const FVector2D Along = (SecretB - SecretA).GetSafeNormal();
	const FVector2D Out = SecretOut;
	const float Width = static_cast<float>(FVector2D::Distance(SecretBehind[0], SecretBehind[1]));
	const float Reach = static_cast<float>(FVector2D::Distance(SecretBehind[1], SecretBehind[2]));   // how far back it goes
	const float Yaw = YawOf(Out);
	auto At = [&](float OutDist, float AlongDist, float Z) { const FVector2D P = Mid + Out * OutDist + Along * AlongDist; return FVector(P.X, P.Y, Z); };
	AddSlab(At(Reach * 0.5f, 0.f, -10.f), Yaw, FVector(Reach, Width, 20.f), FloorColor, true, FloorSurface);                       // floor
	AddSlab(At(Reach * 0.5f, 0.f, H + 20.f), Yaw, FVector(Reach, Width, 40.f), Opaque(WallColor * 0.6f), true, CeilingSurface);       // ceiling
	AddSlab(At(Reach + T * 0.5f, 0.f, H * 0.5f), Yaw, FVector(T, Width, H), WallColor, true, WallSurface);                         // back wall
	AddSlab(At(Reach * 0.5f, Width * 0.5f - T * 0.5f, H * 0.5f), Yaw, FVector(Reach, T, H), WallColor, true, WallSurface);       // side walls
	AddSlab(At(Reach * 0.5f, -(Width * 0.5f - T * 0.5f), H * 0.5f), Yaw, FVector(Reach, T, H), WallColor, true, WallSurface);
	AddLight(At(Reach * 0.5f, 0.f, 300.f), FLinearColor(1.f, 0.8f, 0.5f), 120.f, 600.f);

	// The prize: usually a good chest, facing back into the room.
	const FVector ChestAt = At(Reach * 0.55f, 0.f, 0.f);
	static const TCHAR* const Names[3] = { TEXT("Wooden Chest"), TEXT("Iron-Bound Chest"), TEXT("Ornate Chest") };
	const int32 Tier = RollChestTier(2.f, 1.f);
	SpawnInteractable(EInteractKind::Chest, Names[Tier], GetActorLocation() + ChestAt, 200.f, Tier, false, false, FLinearColor::White,
		FVector(-Out.X, -Out.Y, 0.f).Rotation());
	UsedSpots.Add(ChestAt);
}

void ADungeonRoom::SpawnSecretWall(const FLinearColor& WallColor, bool bIllusory)
{
	using namespace Dungeon;
	if (!bHasSecretGap)
	{
		return;
	}
	const FVector2D Mid = (SecretA + SecretB) * 0.5;
	const float Gap = static_cast<float>(FVector2D::Distance(SecretA, SecretB));
	const FVector Center(Mid.X, Mid.Y, WallHeight * 0.5f);
	const FVector Size(WallThickness, Gap, WallHeight);   // X across the wall, Y along it
	const float Yaw = YawOf(SecretOut);

	if (bIllusory)
	{
		// Looks exactly like wall, but you can walk straight through it.
		AddSlab(Center, Yaw, Size, WallColor, false, WallSurface);
	}
	else
	{
		SpawnBreakable(static_cast<int32>(EBreakableKind::CrackedWall), Center, Size, WallColor, Yaw);
	}
}

void ADungeonRoom::SpawnFurniture()
{
	const FLinearColor WallColor = Dungeon::Opaque(EnemyCatalog::Themes()[FMath::Clamp(ThemeIndex, 0, EnemyCatalog::Themes().Num() - 1)].Wall);

	auto ChestSpot = [&](FVector& Out) { return FindWallSpot(120.f, 160.f, Out); };
	auto NearHeart = [&](const FVector& Offset, float Clearance) { return ClampToInterior(GetActorLocation() + Offset, Clearance) - GetActorLocation(); };

	// --- Secrets ---
	FVector Spot;
	switch (Secret)
	{
	case ESecretKind::CrackedWall:
		SpawnSecretWall(WallColor, false);
		BuildAlcove(WallColor, RoomFloorColor);
		break;
	case ESecretKind::HiddenEntrance:
		SpawnSecretWall(WallColor, FMath::FRand() < 0.4f);
		break;
	case ESecretKind::RunePlates:
		SpawnInteractable(EInteractKind::RunePlates, TEXT("Runes"), GetActorLocation(), 0.f, 0, false, false, RoomFloorColor);
		UsedSpots.Add(FVector::ZeroVector);
		break;
	case ESecretKind::Mimic:
		if (ChestSpot(Spot))
		{
			SpawnChest(Spot, FMath::RandBool() ? 0 : 1, true, false);
		}
		break;
	case ESecretKind::BuriedCache:
		if (FindFloorSpot(150.f, Spot, 0.f, 1200.f) || FindFloorSpot(120.f, Spot))
		{
			SpawnInteractable(EInteractKind::BuriedCache, TEXT("Disturbed earth"), GetActorLocation() + Spot, 120.f, 0, false, false, RoomFloorColor);
			UsedSpots.Add(Spot);
		}
		break;
	case ESecretKind::TrialPlinth:
		if (FindWallSpot(170.f, 170.f, Spot) || FindFloorSpot(170.f, Spot))
		{
			SpawnInteractable(EInteractKind::TrialPlinth, TEXT("Plinth"), GetActorLocation() + Spot, 220.f);
			UsedSpots.Add(Spot);
		}
		break;
	default:
		break;
	}

	// --- Chests ---
	if (RoomType == ERoomType::Hidden)
	{
		SpawnChest(NearHeart(FVector(250.f, 0.f, 0.f), 120.f), 2, false, false);
		SpawnChest(NearHeart(FVector(-250.f, 250.f, 0.f), 120.f), RollChestTier(2.f, 1.f), false, false);
		SpawnGold(GetActorLocation() + NearHeart(FVector(-250.f, -250.f, 0.f), 80.f), FMath::RoundToInt(FMath::FRandRange(40.f, 80.f) * GetPower()));
	}
	else if (RoomType == ERoomType::Normal && FMath::FRand() < 0.25f && ChestSpot(Spot))
	{
		SpawnChest(Spot, RollChestTier(0.45f, 0.1f), false, false);
	}

	// --- Pots and crates (scenery with the odd coin inside; not secrets), tucked against the walls ---
	if (RoomType == ERoomType::Normal && FMath::FRand() < 0.45f)
	{
		const int32 Count = FMath::RandRange(2, 5);
		for (int32 i = 0; i < Count; ++i)
		{
			if (!FindWallSpot(60.f, 75.f, Spot))
			{
				continue;
			}
			UsedSpots.Add(Spot);
			if (FMath::RandBool())
			{
				SpawnBreakable(static_cast<int32>(EBreakableKind::Pot), Spot + FVector(0.f, 0.f, 35.f), FVector(60.f, 60.f, 70.f), FLinearColor(0.6f, 0.32f, 0.18f));
			}
			else
			{
				SpawnBreakable(static_cast<int32>(EBreakableKind::Crate), Spot + FVector(0.f, 0.f, 40.f), FVector(80.f, 80.f, 80.f), FLinearColor(0.42f, 0.28f, 0.15f));
			}
		}
	}
}

void ADungeonRoom::OpenChest(ADungeonInteractable* Chest, int32 Tier)
{
	if (!Chest)
	{
		return;
	}
	if (FRunStats* RunStats = Delve::ActiveRun(this))
	{
		++RunStats->ChestsOpened;
	}
	ADungeonCharacter* Player = Cast<ADungeonCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const int32 T = FMath::Clamp(Tier, 0, 2);
	static const int32 MinItems[3] = { 1, 2, 3 };
	static const int32 MaxItems[3] = { 2, 3, 4 };
	static const float EnchantMult[3] = { 1.f, 2.f, 5.f };
	static const float GoldMin[3] = { 10.f, 20.f, 40.f };
	static const float GoldMax[3] = { 20.f, 35.f, 70.f };

	Delve::Sfx(this, ESfx::ChestOpen, Chest->GetActorLocation());
	TArray<FItemData> Items;
	const int32 Count = FMath::RandRange(MinItems[T], MaxItems[T]);
	for (int32 i = 0; i < Count; ++i)
	{
		Items.Add(Dungeon::RollItem(DropLevel() + (T == 2 ? 1 : 0), Dungeon::EnchantChance * EnchantMult[T]));
	}
	// Better chests hold something one step above what you wear.
	if (T == 2 || (T == 1 && FMath::FRand() < 0.3f))
	{
		Items[0] = UpgradeFor(Player, 1, Dungeon::EnchantChance * EnchantMult[T]);
	}
	FItemData Echo;
	if (RollEcho(Dungeon::EEchoSource::Chest, Echo))
	{
		Items.Add(Echo);
	}
	const int32 Extras = RollLuckExtras();
	for (int32 i = 0; i < Extras; ++i)
	{
		Items.Add(Dungeon::RollItem(DropLevel(), Dungeon::EnchantChance));
	}
	if (Extras > 0 && Player)
	{
		Player->AddMessage(FString::Printf(TEXT("Fortune smiles: %d extra item%s!"), Extras, Extras > 1 ? TEXT("s") : TEXT("")), FLinearColor(0.6f, 1.f, 0.5f));
	}

	// Spill it out in an arc in front of the chest.
	const FVector Front = Chest->GetActorLocation() + Chest->GetActorForwardVector() * 150.f;
	for (int32 i = 0; i < Items.Num(); ++i)
	{
		const float Angle = (i - (Items.Num() - 1) * 0.5f) * 32.f;
		const FVector Offset = Chest->GetActorForwardVector().RotateAngleAxis(Angle, FVector::UpVector) * 60.f;
		SpawnPickup(EPickupType::Gear, Front + Offset, Items[i]);
	}
	SpawnGold(Front - Chest->GetActorForwardVector() * 40.f, FMath::RoundToInt(FMath::FRandRange(GoldMin[T], GoldMax[T]) * GetPower()));
	if (T == 2 && FMath::RandBool())
	{
		SpawnPickup(EPickupType::Draught, Front + Chest->GetActorForwardVector() * 70.f);
	}
}

void ADungeonRoom::RevealVault(const FVector& Location, int32 Tier)
{
	Delve::Sfx(this, ESfx::StoneGrind, Location);
	Delve::SecretFound(this);
	SpawnChest(ClampToInterior(Location, 150.f) - GetActorLocation(), Tier, false, true);
}

ADungeonEnemy* ADungeonRoom::SpawnSecretFight(const FEnemyDef& Def, const FVector& Location)
{
	ADungeonEnemy* Enemy = SpawnEnemy(Def, ClampToInterior(Location, Def.Radius + 60.f), false, false, true);
	RefreshDoors();
	return Enemy;
}

void ADungeonRoom::StartTrial(ADungeonInteractable* Plinth)
{
	if (bTrialActive || SecretAlive > 0)
	{
		return;
	}
	const int32 Count = FMath::Clamp(4 + Floor / 3, 4, 8);
	ADungeonCharacter* Player = Cast<ADungeonCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	for (int32 i = 0; i < Count; ++i)
	{
		SpawnEnemy(PickThemeEnemy(), RandomInteriorPoint(Player, 600.f), i == 0, false, true);
	}
	bTrialActive = true;
	RefreshTicking();
	TrialDeadline = GetWorld()->GetTimeSeconds() + 35.f + Count * 2.5f;
	Delve::UiSfx(this, ESfx::TrialStart);
	TrialPlinth = Plinth;
	RefreshDoors();
	if (Player)
	{
		Player->AddMessage(TEXT("The plinth flares. Defeat them all before its light fades!"), FLinearColor(1.f, 0.85f, 0.4f));
	}
}

void ADungeonRoom::TrialSucceeded()
{
	bTrialActive = false;
	Delve::UiSfx(this, ESfx::TrialSuccess);
	const FVector Where = TrialPlinth.IsValid() ? TrialPlinth->GetActorLocation() : GetActorLocation();
	RevealVault(Where + (GetActorLocation() - Where).GetSafeNormal2D() * 220.f, 2);
	if (ADungeonCharacter* Player = Cast<ADungeonCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		Player->AddMessage(TEXT("Trial complete! A vault opens beside the plinth."), FLinearColor(1.f, 0.85f, 0.4f));
	}
}

void ADungeonRoom::RuneAmbush(const FVector& Location)
{
	const int32 Count = FMath::RandRange(2, 3);
	for (int32 i = 0; i < Count; ++i)
	{
		const FVector Offset = FVector::ForwardVector.RotateAngleAxis(FMath::FRandRange(0.f, 360.f), FVector::UpVector) * 500.f;
		SpawnSecretFight(PickThemeEnemy(), Location + Offset);
	}
}

void ADungeonRoom::DigUpCache(const FVector& Location)
{
	Delve::Sfx(this, ESfx::CacheFound, Location);
	Delve::SecretFound(this);
	SpawnGold(Location + FVector(80.f, 0.f, 0.f), FMath::RoundToInt(FMath::FRandRange(30.f, 60.f) * GetPower()));
	const int32 Count = FMath::RandRange(1, 2);
	for (int32 i = 0; i < Count; ++i)
	{
		SpawnGearWithLuck(Location + FVector(-60.f, (i - 0.5f) * 140.f, 0.f), Dungeon::RollItem(DropLevel() + 1, Dungeon::EnchantChance * 2.f));
	}
	if (FMath::FRand() < 0.3f)
	{
		SpawnPickup(EPickupType::Draught, Location + FVector(0.f, 120.f, 0.f));
	}
}

void ADungeonRoom::BreakableLoot(const FVector& Location)
{
	const float Roll = FMath::FRand();
	if (Roll < 0.005f)
	{
		// The rare pot that someone hid their savings in.
		for (int32 i = 0; i < 3; ++i)
		{
			SpawnGold(Location + FVector::ForwardVector.RotateAngleAxis(i * 120.f, FVector::UpVector) * 80.f, FMath::RoundToInt(FMath::FRandRange(8.f, 14.f) * GetPower()));
		}
		SpawnGearWithLuck(Location, Dungeon::RollItem(DropLevel() + 1, Dungeon::EnchantChance * 2.f));
		if (ADungeonCharacter* Player = Cast<ADungeonCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
		{
			Player->AddMessage(TEXT("Someone's secret stash!"), FLinearColor(1.f, 0.85f, 0.4f));
		}
	}
	else if (Roll < 0.035f)
	{
		SpawnGearWithLuck(Location, Dungeon::RollItem(DropLevel(), Dungeon::EnchantChance));
	}
	else if (Roll < 0.075f)
	{
		SpawnPickup(EPickupType::Draught, Location);
	}
	else if (Roll < 0.255f)
	{
		SpawnGold(Location, FMath::Max(1, FMath::RoundToInt(FMath::FRandRange(2.f, 6.f) * GetPower())));
	}
}
