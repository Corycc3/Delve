#include "DungeonGenerator.h"
#include "DungeonRoom.h"
#include "DungeonDoor.h"
#include "DelveAudio.h"
#include "DungeonCharacter.h"
#include "DungeonProjectile.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "DrawDebugHelpers.h"
#include "DungeonEnemy.h"
#include "EngineUtils.h"

namespace
{
	constexpr float HiddenWidth = 1050.f, HiddenDepth = 850.f;    // a hidden chamber behind an outside wall
	constexpr float AlcoveWidth = 500.f, AlcoveDepth = 520.f;     // the nook behind a cracked wall
	constexpr float SecretGap = 380.f;
}

bool ADungeonGenerator::bShowNav = false;
bool ADungeonGenerator::bShowRooms = false;

ADungeonGenerator::ADungeonGenerator()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ADungeonGenerator::Generate(int32 InFloor, int32 Seed, int32 InThemeIndex, int32 InBossId)
{
	ClearDungeon();
	Floor = FMath::Max(1, InFloor);
	ThemeIndex = InThemeIndex;
	BossDefId = InBossId;

	// 20-30 rooms plus the boss chamber.
	FRandomStream Rng(Seed);
	const int32 TargetRooms = Rng.RandRange(21, 31);

	PlanFloor(Rng, TargetRooms);
	ChooseBossAndLocks(Rng);
	PlaceKeys(Rng);
	ChooseSpecialRooms(Rng);
	ChooseSecrets(Rng);
	ChooseRemains(Rng);
	SpawnLayout();
}

FVector ADungeonGenerator::GetStartLocation() const
{
	return Nodes.Num() > 0 ? ToWorld(Nodes[0].Heart, 120.f) : Dungeon::DungeonOrigin() + FVector(0.f, 0.f, 120.f);
}

FVector2D ADungeonGenerator::ToPlan(const FVector& World)
{
	const FVector Local = World - Dungeon::DungeonOrigin();
	return FVector2D(Local.X, Local.Y);
}

FVector ADungeonGenerator::ToWorld(const FVector2D& PlanPoint, float Z)
{
	return Dungeon::DungeonOrigin() + FVector(PlanPoint.X, PlanPoint.Y, Z);
}

bool ADungeonGenerator::PlanFloor(FRandomStream& Rng, int32 TargetRooms)
{
	Nodes.Reset();
	PlanBoss = INDEX_NONE;
	bool bPlanned = false;
	for (int32 Attempt = 0; Attempt < 80 && !bPlanned; ++Attempt)
	{
		bPlanned = Plan.Generate(Rng, TargetRooms);
	}
	if (!bPlanned)
	{
		return false;
	}
	for (const FPlanRoom& R : Plan.Rooms)
	{
		FDungeonNode& Node = Nodes.AddDefaulted_GetRef();
		Node.Parent = R.Parent;
		Node.Depth = R.Depth;
		Node.Children = R.Children;
		Node.Outline = R.Outline;
		Node.Soft = R.Soft;
		FFloorPlan::Triangulate(R.Outline, Node.Triangles);
		Node.Heart = R.Heart;
		Node.HeartClearance = R.HeartClearance;
		Node.bOuter = R.bOuter;
		Node.DoorMid = R.DoorMid;
		Node.DoorDir = R.DoorDir;
	}
	Nodes[0].Type = ERoomType::Start;
	PlanBoss = Plan.Boss;
	return true;
}

void ADungeonGenerator::ChooseBossAndLocks(FRandomStream& Rng)
{
	BossIndex = INDEX_NONE;
	if (Nodes.Num() < 2)
	{
		return;
	}

	// The boss lives in the floor plan's arena: a big room at the far end (always a dead end). If there's
	// no plan, the deepest room.
	int32 MaxDepth = -1;
	TArray<int32> Deepest;
	for (int32 i = 1; i < Nodes.Num(); ++i)
	{
		if (Nodes[i].Depth > MaxDepth)
		{
			MaxDepth = Nodes[i].Depth;
			Deepest.Reset();
			Deepest.Add(i);
		}
		else if (Nodes[i].Depth == MaxDepth)
		{
			Deepest.Add(i);
		}
	}
	BossIndex = Nodes.IsValidIndex(PlanBoss) ? PlanBoss : Deepest[Rng.RandRange(0, Deepest.Num() - 1)];
	Nodes[BossIndex].Type = ERoomType::Boss;
	Nodes[BossIndex].bLocked = true; // the boss is always behind at least one key

	// A few extra locked doors. Doors that gate whole branches are preferred.
	const int32 ExtraLocks = FMath::Clamp(2 + Floor / 3, 2, 5);
	TArray<int32> Candidates;
	for (int32 i = 1; i < Nodes.Num(); ++i)
	{
		if (i != BossIndex)
		{
			Candidates.Add(i);
		}
	}
	for (int32 i = Candidates.Num() - 1; i > 0; --i)
	{
		Candidates.Swap(i, Rng.RandRange(0, i));
	}
	Candidates.StableSort([this](int32 A, int32 B)
	{
		return Nodes[A].Children.Num() > 0 && Nodes[B].Children.Num() == 0;
	});
	for (int32 k = 0; k < ExtraLocks && k < Candidates.Num(); ++k)
	{
		Nodes[Candidates[k]].bLocked = true;
	}
}

void ADungeonGenerator::PlaceKeys(FRandomStream& Rng)
{
	// Walk the dungeon the way a player would: work out which rooms are reachable, pick a
	// locked door on the edge of that area, and hide its key somewhere already reachable.
	// Then treat that door as open and repeat. This guarantees every floor can be solved.
	const int32 Num = Nodes.Num();
	TArray<bool> Reached;
	Reached.Init(false, Num);
	TArray<int32> NewlyReached;

	auto IsPending = [this](int32 i) { return Nodes[i].bLocked && Nodes[i].LockKey == INDEX_NONE; };

	auto Expand = [&](int32 From)
	{
		TArray<int32> Stack;
		Stack.Add(From);
		while (Stack.Num() > 0)
		{
			const int32 Cur = Stack.Pop();
			if (Reached[Cur])
			{
				continue;
			}
			Reached[Cur] = true;
			NewlyReached.Add(Cur);
			for (int32 Child : Nodes[Cur].Children)
			{
				if (!IsPending(Child))
				{
					Stack.Add(Child);
				}
			}
		}
	};

	Expand(0);
	int32 KeyCounter = 0;

	while (true)
	{
		TArray<int32> Frontier;
		TArray<int32> FrontierNonBoss;
		for (int32 i = 1; i < Num; ++i)
		{
			if (IsPending(i) && Reached[Nodes[i].Parent])
			{
				Frontier.Add(i);
				if (Nodes[i].Type != ERoomType::Boss)
				{
					FrontierNonBoss.Add(i);
				}
			}
		}
		if (Frontier.Num() == 0)
		{
			break;
		}

		// Save the boss door for last so the other puzzles are part of the route.
		const TArray<int32>& Pool = FrontierNonBoss.Num() > 0 ? FrontierNonBoss : Frontier;
		const int32 LockRoom = Pool[Rng.RandRange(0, Pool.Num() - 1)];

		// Prefer rooms that only just became reachable, so keys chain into each other.
		TArray<int32> KeyCandidates;
		for (int32 r : NewlyReached)
		{
			if (r != 0 && Nodes[r].Keys.Num() == 0) KeyCandidates.Add(r);
		}
		if (KeyCandidates.Num() == 0)
		{
			for (int32 r = 1; r < Num; ++r)
			{
				if (Reached[r] && Nodes[r].Keys.Num() == 0) KeyCandidates.Add(r);
			}
		}
		if (KeyCandidates.Num() == 0)
		{
			for (int32 r = 1; r < Num; ++r)
			{
				if (Reached[r]) KeyCandidates.Add(r);
			}
		}
		if (KeyCandidates.Num() == 0)
		{
			KeyCandidates.Add(0);
		}

		const int32 KeyRoom = KeyCandidates[Rng.RandRange(0, KeyCandidates.Num() - 1)];
		const int32 KeyIndex = KeyCounter++ % Dungeon::NumKeyColors;

		Nodes[LockRoom].LockKey = KeyIndex;
		Nodes[KeyRoom].Keys.Add(KeyIndex);

		NewlyReached.Reset();
		Expand(LockRoom);
	}
}

void ADungeonGenerator::ChooseSpecialRooms(FRandomStream& Rng)
{
	// Dead ends without keys can become treasure chambers or shrines.
	TArray<int32> Candidates;
	for (int32 i = 1; i < Nodes.Num(); ++i)
	{
		const FDungeonNode& N = Nodes[i];
		if (N.Type == ERoomType::Normal && N.Children.Num() == 0 && N.Keys.Num() == 0 && N.Depth >= 2)
		{
			Candidates.Add(i);
		}
	}
	for (int32 i = Candidates.Num() - 1; i > 0; --i)
	{
		Candidates.Swap(i, Rng.RandRange(0, i));
	}

	int32 Next = 0;
	if (bWantTrader)
	{
		// The trader camps in a quiet dead end if there is one, otherwise any keyless room off the start.
		int32 Camp = Next < Candidates.Num() ? Candidates[Next++] : INDEX_NONE;
		if (Camp == INDEX_NONE)
		{
			TArray<int32> Fallback;
			for (int32 i = 1; i < Nodes.Num(); ++i)
			{
				if (Nodes[i].Type == ERoomType::Normal && Nodes[i].Keys.Num() == 0 && Nodes[i].Depth >= 1)
				{
					Fallback.Add(i);
				}
			}
			Camp = Fallback.Num() > 0 ? Fallback[Rng.RandRange(0, Fallback.Num() - 1)] : INDEX_NONE;
		}
		if (Camp != INDEX_NONE)
		{
			Nodes[Camp].Type = ERoomType::Trader;
		}
	}
	const int32 Treasures = Rng.FRand() < 0.5f ? 2 : 1;
	for (int32 t = 0; t < Treasures && Next < Candidates.Num(); ++t)
	{
		Nodes[Candidates[Next++]].Type = ERoomType::Treasure;
	}
	if (Next < Candidates.Num() && Rng.FRand() < 0.45f)
	{
		Nodes[Candidates[Next++]].Type = ERoomType::Shrine;
	}
}

bool ADungeonGenerator::HasTrader() const
{
	for (const FDungeonNode& N : Nodes)
	{
		if (N.Type == ERoomType::Trader)
		{
			return true;
		}
	}
	return false;
}

bool ADungeonGenerator::HasRemains() const
{
	for (const FDungeonNode& N : Nodes)
	{
		if (N.bRemains)
		{
			return true;
		}
	}
	return false;
}

void ADungeonGenerator::ChooseRemains(FRandomStream& Rng)
{
	// An ordinary combat room off the beaten track: one without a secret if there is one, never the first room.
	// (Draws nothing from Rng unless remains were asked for, so every other floor is laid out just as before.)
	if (!bWantRemains)
	{
		return;
	}
	TArray<int32> Quiet, Any;
	for (int32 i = 1; i < Nodes.Num(); ++i)
	{
		const FDungeonNode& N = Nodes[i];
		if (N.Type == ERoomType::Normal && N.Depth >= 1)
		{
			Any.Add(i);
			if (N.Secret == ESecretKind::None && N.Depth >= 2)
			{
				Quiet.Add(i);
			}
		}
	}
	const TArray<int32>& From = Quiet.Num() > 0 ? Quiet : Any;
	if (From.Num() > 0)
	{
		Nodes[From[Rng.RandRange(0, From.Num() - 1)]].bRemains = true;
	}
}

void ADungeonGenerator::ChooseSecrets(FRandomStream& Rng)
{
	// Ordinary combat rooms can each hide one secret. Nothing tells the player which.
	TArray<int32> Candidates;
	for (int32 i = 1; i < Nodes.Num(); ++i)
	{
		if (Nodes[i].Type == ERoomType::Normal)
		{
			Candidates.Add(i);
		}
	}
	for (int32 i = Candidates.Num() - 1; i > 0; --i)
	{
		Candidates.Swap(i, Rng.RandRange(0, i));
	}

	TArray<TArray<FVector2D>> Claimed;   // what's already behind an outside wall (alcoves, the hidden chamber)
	bool bHiddenRoomPlaced = false;
	int32 Placed = 0;

	for (int32 c = 0; c < Candidates.Num() && Placed < 4; ++c)
	{
		const int32 Index = Candidates[c];

		// Secrets behind walls need a straight outside wall with clear space beyond it.
		FOutsideSite HiddenSite, AlcoveSite;
		const bool bCanHide = !bHiddenRoomPlaced && Nodes[Index].Depth >= 2 && Nodes[Index].bOuter
			&& Plan.FindOutsideSite(Index, SecretGap, HiddenWidth, HiddenDepth, Rng, Claimed, HiddenSite);
		const bool bCanAlcove = Nodes[Index].bOuter && Plan.FindOutsideSite(Index, SecretGap, AlcoveWidth, AlcoveDepth, Rng, Claimed, AlcoveSite);

		// Weighted pick among the secrets this room can host.
		TArray<ESecretKind> Kinds;
		TArray<float> Weights;
		auto Offer = [&](ESecretKind Kind, float Weight) { Kinds.Add(Kind); Weights.Add(Weight); };
		if (bCanHide) Offer(ESecretKind::HiddenEntrance, 3.f);   // (sites are scarcer now rooms pack together, so take one when it comes)
		if (bCanAlcove) Offer(ESecretKind::CrackedWall, 1.2f);
		Offer(ESecretKind::LeverTorch, 1.f);
		if (Nodes[Index].HeartClearance >= 560.f) Offer(ESecretKind::RunePlates, 1.f);   // four plates round the middle need room
		Offer(ESecretKind::Mimic, 1.f);
		Offer(ESecretKind::BuriedCache, 1.f);
		Offer(ESecretKind::TrialPlinth, 1.f);

		float Total = 0.f;
		for (float W : Weights) Total += W;
		float Roll = Rng.FRand() * Total;
		ESecretKind Kind = Kinds.Last();
		for (int32 k = 0; k < Kinds.Num(); ++k)
		{
			Roll -= Weights[k];
			if (Roll <= 0.f)
			{
				Kind = Kinds[k];
				break;
			}
		}

		FDungeonNode& Node = Nodes[Index];
		Node.Secret = Kind;
		if (Kind == ESecretKind::CrackedWall || Kind == ESecretKind::HiddenEntrance)
		{
			const FOutsideSite& Site = Kind == ESecretKind::CrackedWall ? AlcoveSite : HiddenSite;
			Node.SecretA = Site.A;
			Node.SecretB = Site.B;
			Node.SecretOut = Site.Out;
			Node.SecretBehind = Site.Behind;
			Claimed.Add(Site.Behind);
		}
		if (Kind == ESecretKind::HiddenEntrance)
		{
			// A whole extra chamber behind the wall. It is not part of the key puzzle and doesn't appear on
			// the map until you walk into it. Its far end narrows a little, so it isn't a plain box.
			FDungeonNode Hidden;
			Hidden.Parent = Index;
			Hidden.Depth = Node.Depth + 1;
			Hidden.Type = ERoomType::Hidden;
			Hidden.Outline = HiddenSite.Behind;
			if (Hidden.Outline.Num() == 4)
			{
				const FVector2D Along = (Hidden.Outline[3] - Hidden.Outline[2]).GetSafeNormal();
				Hidden.Outline[2] += Along * Rng.FRandRange(0.f, 220.f);
				Hidden.Outline[3] -= Along * Rng.FRandRange(0.f, 220.f);
			}
			Hidden.Soft.Init(false, Hidden.Outline.Num());
			FFloorPlan::Triangulate(Hidden.Outline, Hidden.Triangles);
			Hidden.DoorMid = (HiddenSite.A + HiddenSite.B) * 0.5;
			Hidden.DoorDir = HiddenSite.Out;
			// Its roomiest spot: a little way in from the middle of the opening.
			Hidden.Heart = Hidden.DoorMid + HiddenSite.Out * (HiddenDepth * 0.5f);
			Hidden.HeartClearance = FMath::Min(HiddenDepth, HiddenWidth) * 0.4f;
			Nodes.Add(Hidden); // note: not added to the host's Children, so no gate is built
			bHiddenRoomPlaced = true;
		}
		++Placed;
	}
}

void ADungeonGenerator::SpawnLayout()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	for (int32 i = 0; i < Nodes.Num(); ++i)
	{
		FDungeonNode& Node = Nodes[i];
		ADungeonRoom* Room = World->SpawnActor<ADungeonRoom>(ADungeonRoom::StaticClass(), ToWorld(Node.Heart), FRotator::ZeroRotator, Params);
		if (!Room)
		{
			continue;
		}
		Node.Room = Room;
		Room->Setup(this, i, Floor, ThemeIndex, Node.Type == ERoomType::Boss ? BossDefId : INDEX_NONE);
		TrackActor(Room);
	}

	// One floor and one ceiling for the whole level, for walking on and bumping into. Rooms draw their own
	// (shaped) floors and ceilings without collision. Where a room has a pit, the floor is cut into boxes
	// round its hole (pits are square to the world, so the boxes are too); the pit has its own floor below.
	double MinX = 1e30, MinY = 1e30, MaxX = -1e30, MaxY = -1e30;
	TArray<DelveLevels::FRect> Holes;
	for (const FDungeonNode& Node : Nodes)
	{
		for (const FVector2D& P : Node.Outline)
		{
			MinX = FMath::Min(MinX, P.X); MaxX = FMath::Max(MaxX, P.X);
			MinY = FMath::Min(MinY, P.Y); MaxY = FMath::Max(MaxY, P.Y);
		}
		if (const ADungeonRoom* Room = Node.Room.Get())
		{
			for (DelveLevels::FRect Pit : Room->GetLevels().Holes())
			{
				Pit.C += Node.Heart;
				Holes.Add(Pit);
			}
		}
	}
	FloorBoxes.Reset();
	if (MinX < MaxX)
	{
		const FVector2D Mid((MinX + MaxX) * 0.5, (MinY + MaxY) * 0.5);
		const FVector Extent((MaxX - MinX) * 0.5 + 2000.0, (MaxY - MinY) * 0.5 + 2000.0, 50.0);
		auto MakeSlab = [&](TObjectPtr<UBoxComponent>& Box, const TCHAR* Name, const FVector2D& Centre, const FVector& Half, float Yaw, float TopOrBottomZ, bool bTop)
		{
			if (!Box)
			{
				Box = Name ? NewObject<UBoxComponent>(this, Name) : NewObject<UBoxComponent>(this);
				Box->SetupAttachment(RootComponent);
				Box->RegisterComponent();
			}
			Box->SetBoxExtent(Half);
			Box->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
			Box->SetWorldLocation(ToWorld(Centre, bTop ? TopOrBottomZ - 50.f : TopOrBottomZ + 50.f));
			Box->SetWorldRotation(FRotator(0.f, Yaw, 0.f));
		};
		FloorBoxes = DelveLevels::FloorPieces(Mid - FVector2D(Extent.X, Extent.Y), Mid + FVector2D(Extent.X, Extent.Y), Holes);
		for (int32 b = 0; b < FloorBoxes.Num(); ++b)
		{
			if (b > 0 && FloorPieces.Num() < b)
			{
				FloorPieces.Add(nullptr);
			}
			const DelveLevels::FFloorBox& Piece = FloorBoxes[b];
			MakeSlab(b == 0 ? FloorCollision : FloorPieces[b - 1], b == 0 ? TEXT("FloorCollision") : nullptr, Piece.C, FVector(Piece.Half.X, Piece.Half.Y, 50.0), Piece.Yaw, 0.f, true);
		}
		// Pieces left over from a floor with more pits: out of the way.
		for (int32 b = FMath::Max(0, FloorBoxes.Num() - 1); b < FloorPieces.Num(); ++b)
		{
			if (FloorPieces[b]) FloorPieces[b]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		MakeSlab(CeilingCollision, TEXT("CeilingCollision"), Mid, Extent, 0.f, Dungeon::WallHeight, false);
	}

	for (int32 i = 1; i < Nodes.Num(); ++i)
	{
		FDungeonNode& Node = Nodes[i];
		if (Node.Type == ERoomType::Hidden || Node.Parent == INDEX_NONE)
		{
			continue; // reached through a secret wall, not a gate
		}
		ADungeonRoom* ParentRoom = Nodes[Node.Parent].Room.Get();
		ADungeonRoom* ChildRoom = Node.Room.Get();
		if (!ParentRoom || !ChildRoom)
		{
			continue;
		}
		// The gate sits in the doorway, its face across the way through.
		const FVector DoorLocation = ToWorld(Node.DoorMid, Dungeon::DoorHeight * 0.5f);
		const FRotator Facing(0.f, FMath::RadiansToDegrees(FMath::Atan2(Node.DoorDir.Y, Node.DoorDir.X)), 0.f);
		ADungeonDoor* Door = World->SpawnActor<ADungeonDoor>(ADungeonDoor::StaticClass(), DoorLocation, Facing, Params);
		if (!Door)
		{
			continue;
		}
		Door->Setup(ParentRoom, ChildRoom, Node.bLocked ? Node.LockKey : INDEX_NONE);
		ParentRoom->RegisterDoor(Door);
		ChildRoom->RegisterDoor(Door);
		Node.DoorToParent = Door;
		TrackActor(Door);
	}
}

void ADungeonGenerator::ClearDungeon()
{
	for (TWeakObjectPtr<AActor>& Actor : Tracked)
	{
		if (Actor.IsValid())
		{
			Actor->Destroy();
		}
	}
	Tracked.Reset();
	Nodes.Reset();
	BossIndex = INDEX_NONE;
	CurrentRoomIndex = INDEX_NONE;

	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ADungeonProjectile> It(World); It; ++It)
		{
			It->Destroy();
		}
	}
}

void ADungeonGenerator::TrackActor(AActor* Actor)
{
	if (Actor)
	{
		Tracked.Add(Actor);
	}
}

void ADungeonGenerator::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (Nodes.Num() == 0)
	{
		return;
	}
	ADungeonCharacter* Player = Cast<ADungeonCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Player)
	{
		return;
	}

	// Work out which room the player is standing in.
	if (Player->IsInTown())
	{
		return;
	}
	const FVector Location = Player->GetActorLocation();
	const int32 Index = RoomIndexAt(Location, CurrentRoomIndex);
	if (Index == INDEX_NONE)
	{
		return;
	}
	ADungeonRoom* Room = Nodes[Index].Room.Get();
	if (!Room)
	{
		return;
	}
	if (CurrentRoomIndex != Index)
	{
		CurrentRoomIndex = Index;
		UpdateRoomVisibility();
		Delve::RoomAcoustics(this, &Room->GetShape());   // the echo follows you room to room
	}

	// The room only wakes up (and seals its doors) once you are properly inside,
	// so the archway never closes on top of you.
	if (Room->IsWellInside(Location))
	{
		Room->OnPlayerEntered(Player);
	}
	if (bShowNav || bShowRooms)
	{
		DrawDebugViews();
	}
}

void ADungeonGenerator::DrawDebugViews() const
{
#if ENABLE_DRAW_DEBUG
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const float Z = 12.f;   // just above the floor
	auto Line = [&](const FVector& A, const FVector& B, const FColor& Colour, float Thick = 3.f) { DrawDebugLine(World, A, B, Colour, false, -1.f, 0, Thick); };
	auto Poly = [&](const TArray<FVector2D>& P, const FVector& Offset, const FColor& Colour, float Thick = 3.f)
	{
		for (int32 i = 0; i < P.Num(); ++i)
		{
			Line(FVector(P[i].X, P[i].Y, 0.f) + Offset, FVector(P[(i + 1) % P.Num()].X, P[(i + 1) % P.Num()].Y, 0.f) + Offset, Colour, Thick);
		}
	};

	if (bShowRooms)
	{
		for (int32 i = 0; i < Nodes.Num(); ++i)
		{
			const FDungeonNode& Node = Nodes[i];
			Poly(Node.Outline, ToWorld(FVector2D(0.0, 0.0), Z), i == CurrentRoomIndex ? FColor(255, 230, 120) : FColor(200, 200, 200), i == CurrentRoomIndex ? 6.f : 3.f);
			DrawDebugString(World, ToWorld(Node.Heart, 250.f), FString::Printf(TEXT("%d %s d%d%s"), i,
				Node.Type == ERoomType::Boss ? TEXT("BOSS") : Node.Type == ERoomType::Start ? TEXT("START") : Node.Type == ERoomType::Hidden ? TEXT("HIDDEN") : TEXT(""),
				Node.Depth, Node.bLocked ? TEXT(" locked") : TEXT("")), nullptr, FColor::White, 0.f, true);
			if (Node.Parent != INDEX_NONE)
			{
				const FVector Mid = ToWorld(Node.DoorMid, Z);
				Line(Mid, Mid + FVector(Node.DoorDir.X, Node.DoorDir.Y, 0.f) * 150.f, FColor(255, 200, 80), 6.f);   // points into the child
			}
		}
	}

	const ADungeonRoom* Room = GetCurrentRoom();
	if (!bShowNav || !Room)
	{
		return;
	}
	const FVector Base = Room->GetActorLocation() + FVector(0.f, 0.f, Z);
	const FDelveNav& Nav = Room->GetNav();
	Poly(Nav.GetOutline(), Base, FColor(60, 220, 90));                     // where monsters can walk (green)
	for (const TArray<FVector2D>& Obstacle : Nav.GetObstacles())
	{
		Poly(Obstacle, Base, FColor(230, 60, 50));                    // pillars and props (red)
	}
	for (const FRoomWallGap& Gap : Room->GetGaps())
	{
		Line(Base + FVector(Gap.A.X, Gap.A.Y, 40.f), Base + FVector(Gap.B.X, Gap.B.Y, 40.f), Gap.bSecret ? FColor(190, 120, 255) : FColor(255, 220, 60), 8.f);
	}
	for (const FVector2D& P : Room->GetSpawnSpots())
	{
		DrawDebugPoint(World, Base + FVector(P.X, P.Y, 0.f), 4.f, FColor(150, 150, 150), false, -1.f);
	}
	for (const FVector2D& P : Room->GetLastPicks())
	{
		DrawDebugPoint(World, Base + FVector(P.X, P.Y, 0.f), 12.f, FColor(80, 220, 255), false, -1.f);
	}
	static const TCHAR* const Formations[] = { TEXT("scattered"), TEXT("far side"), TEXT("hiding"), TEXT("gallery") };
	const FRoomShape& Shape = Room->GetShape();
	DrawDebugString(World, Room->GetActorLocation() + FVector(0.f, 0.f, 300.f), FString::Printf(TEXT("%.0f m2  %s%s  fight: %s"),
		Shape.Area / 1e4f, Shape.SizeClass == 0 ? TEXT("small") : Shape.SizeClass == 1 ? TEXT("medium") : Shape.SizeClass == 2 ? TEXT("large") : TEXT("huge"),
		Shape.bGallery ? TEXT(" gallery") : TEXT(""), Formations[FMath::Clamp(static_cast<int32>(Room->GetLastFormation()), 0, 3)]), nullptr, FColor(255, 240, 200), 0.f, true);

	// Each monster: its route (cyan) and the side of you it's heading for in the pack (orange).
	for (TActorIterator<ADungeonEnemy> It(World); It; ++It)
	{
		const ADungeonEnemy* Enemy = *It;
		if (!Enemy || Enemy->IsDying() || RoomIndexAt(Enemy->GetActorLocation(), CurrentRoomIndex) != CurrentRoomIndex)
		{
			continue;
		}
		FVector From = Enemy->GetActorLocation();
		From.Z = Base.Z;
		const TArray<FVector>& Path = Enemy->GetPathPoints();
		for (int32 k = Enemy->GetPathIndex(); k < Path.Num(); ++k)
		{
			const FVector To(Path[k].X, Path[k].Y, Base.Z);
			Line(From, To, FColor(60, 200, 255), 4.f);
			From = To;
		}
		if (Enemy->IsPackFighter())
		{
			const FVector Slot(Enemy->GetDebugSlot().X, Enemy->GetDebugSlot().Y, Base.Z);
			Line(FVector(Enemy->GetActorLocation().X, Enemy->GetActorLocation().Y, Base.Z + 5.f), Slot + FVector(0.f, 0.f, 5.f), FColor(255, 150, 40), 2.f);
		}
	}
#endif
}

int32 ADungeonGenerator::SelfTest(TArray<FString>& Out) const
{
	int32 Problems = 0;
	auto Fail = [&](const FString& Text) { ++Problems; Out.Add(Text); };
	if (Nodes.Num() == 0)
	{
		Fail(TEXT("No floor built."));
		return Problems;
	}
	int32 Bosses = 0;
	for (int32 i = 0; i < Nodes.Num(); ++i)
	{
		const FDungeonNode& Node = Nodes[i];
		const FString Name = FString::Printf(TEXT("Room %d"), i);
		if (Node.Outline.Num() < 3 || !FFloorPlan::IsSimple(Node.Outline) || FFloorPlan::PolygonArea(Node.Outline) <= 0.f)
		{
			Fail(Name + TEXT(": broken outline"));
			continue;
		}
		if (!FFloorPlan::PointInPolygon(Node.Heart, Node.Outline)) Fail(Name + TEXT(": its middle is outside it"));
		Bosses += Node.Type == ERoomType::Boss ? 1 : 0;
		const ADungeonRoom* Room = Node.Room.Get();
		if (!Room)
		{
			Fail(Name + TEXT(": no room actor"));
			continue;
		}
		if (!Room->GetNav().HasOutline()) Fail(Name + TEXT(": no walkable area"));
		if (Room->GetLights().Num() == 0) Fail(Name + TEXT(": no lights"));
		// Every part of every balcony and pit can be walked to, by stairs, from every doorway.
		TArray<FString> LevelProblems;
		if (!Room->LevelsReachable(&LevelProblems))
		{
			for (const FString& Problem : LevelProblems) Fail(Name + TEXT(": ") + Problem);
		}
		// From the middle (with every pillar and prop in place) a big monster reaches every doorway.
		TArray<FVector2D> Path;
		for (const FRoomWallGap& Gap : Room->GetGaps())
		{
			if (Gap.bSecret) continue;
			const FVector2D U = (Gap.B - Gap.A).GetSafeNormal();
			const FVector2D Inside = (Gap.A + Gap.B) * 0.5 + FVector2D(-U.Y, U.X) * 150.0;
			if (!Room->GetNav().FindPath(FVector2D(0.0, 0.0), Inside, 110.f, Path))
			{
				Fail(Name + FString::Printf(TEXT(": a doorway at (%.0f, %.0f) can't be reached from the middle"), Inside.X, Inside.Y));
			}
		}
		// Every child (bar the hidden chamber) has a gate.
		for (int32 Child : Node.Children)
		{
			if (Nodes.IsValidIndex(Child) && Nodes[Child].Type != ERoomType::Hidden && !Nodes[Child].DoorToParent.IsValid())
			{
				Fail(FString::Printf(TEXT("Room %d: no gate to room %d"), i, Child));
			}
		}
		// No other room overlaps it (its middle is in it alone).
		for (int32 j = 0; j < Nodes.Num(); ++j)
		{
			if (j != i && FFloorPlan::PointInPolygon(Node.Heart, Nodes[j].Outline)) Fail(FString::Printf(TEXT("Rooms %d and %d overlap"), i, j));
		}
	}
	if (Bosses != 1) Fail(FString::Printf(TEXT("%d boss rooms"), Bosses));
	// Play the key route: every room must be reachable by picking up keys and opening their doors.
	// Walk everywhere open, pick up every key found, open every locked door you hold the key for; repeat.
	TArray<bool> Reached, Opened;
	Opened.Init(false, Nodes.Num());
	for (bool bOpenedOne = true; bOpenedOne;)
	{
		bOpenedOne = false;
		Reached.Init(false, Nodes.Num());
		TArray<int32> Held;
		TArray<int32> Stack;
		Stack.Add(0);
		while (Stack.Num() > 0)
		{
			const int32 Cur = Stack.Pop();
			if (Reached[Cur]) continue;
			Reached[Cur] = true;
			for (int32 K : Nodes[Cur].Keys) Held.AddUnique(K);
			for (int32 C : Nodes[Cur].Children) if (!Nodes[C].bLocked || Opened[C]) Stack.Add(C);
		}
		for (int32 i = 0; i < Nodes.Num(); ++i)
		{
			if (Nodes[i].bLocked && !Opened[i] && Nodes.IsValidIndex(Nodes[i].Parent) && Reached[Nodes[i].Parent] && Held.Contains(Nodes[i].LockKey))
			{
				Opened[i] = true;
				bOpenedOne = true;
			}
		}
	}
	for (int32 i = 0; i < Nodes.Num(); ++i)
	{
		if (Nodes[i].Type != ERoomType::Hidden && !Reached[i]) Fail(FString::Printf(TEXT("Room %d can't be reached with the keys on this floor"), i));
	}
	return Problems;
}

int32 ADungeonGenerator::RoomIndexAt(const FVector& WorldLocation, int32 Hint) const
{
	const FVector2D P = ToPlan(WorldLocation);
	if (Nodes.IsValidIndex(Hint))
	{
		if (FFloorPlan::PointInPolygon(P, Nodes[Hint].Outline))
		{
			return Hint;
		}
		for (int32 Next : LinkedRooms(Hint))
		{
			if (FFloorPlan::PointInPolygon(P, Nodes[Next].Outline))
			{
				return Next;
			}
		}
	}
	for (int32 i = 0; i < Nodes.Num(); ++i)
	{
		if (FFloorPlan::PointInPolygon(P, Nodes[i].Outline))
		{
			return i;
		}
	}
	return INDEX_NONE;
}

TArray<int32> ADungeonGenerator::LinkedRooms(int32 Index) const
{
	TArray<int32> Out;
	if (!Nodes.IsValidIndex(Index))
	{
		return Out;
	}
	const FDungeonNode& Node = Nodes[Index];
	if (Node.Parent != INDEX_NONE)
	{
		Out.Add(Node.Parent);
	}
	Out.Append(Node.Children);
	if (Node.Secret == ESecretKind::HiddenEntrance)
	{
		for (int32 i = 0; i < Nodes.Num(); ++i)
		{
			if (Nodes[i].Type == ERoomType::Hidden && Nodes[i].Parent == Index)
			{
				Out.Add(i);
			}
		}
	}
	return Out;
}

void ADungeonGenerator::UpdateRoomVisibility()
{
	// Rooms are walled boxes, so from inside one you can only ever see its neighbours (through the
	// doorways) and, through two lined-up doorways, the room beyond. Everything else is hidden, which
	// takes its walls, props and torch lights out of rendering entirely.
	VisibleRooms = 0;
	if (!Nodes.IsValidIndex(CurrentRoomIndex))
	{
		for (FDungeonNode& Node : Nodes)
		{
			if (ADungeonRoom* Room = Node.Room.Get())
			{
				Room->SetActorHiddenInGame(false);
				Room->RefreshTicking();
				++VisibleRooms;
			}
		}
		return;
	}
	// From inside a room you only ever see through its doorways: the rooms next door, and a room beyond
	// one of those when the two doorways line up across it.
	auto DoorPoint = [this](int32 A, int32 B, int32 Into)
	{
		// The doorway between rooms A and B belongs to whichever is the child; nudge it into room Into.
		const FDungeonNode& DoorRoom = Nodes[B].Parent == A ? Nodes[B] : Nodes[A];
		const int32 OwnerIndex = Nodes[B].Parent == A ? B : A;
		const double Sign = OwnerIndex == Into ? 1.0 : -1.0;
		return ToWorld(DoorRoom.DoorMid + DoorRoom.DoorDir * (80.0 * Sign), 150.f);
	};
	TSet<int32> Visible;
	Visible.Add(CurrentRoomIndex);
	for (int32 Next : LinkedRooms(CurrentRoomIndex))
	{
		Visible.Add(Next);
		const ADungeonRoom* Middle = Nodes[Next].Room.Get();
		if (!Middle)
		{
			continue;
		}
		for (int32 Beyond : LinkedRooms(Next))
		{
			if (Beyond != CurrentRoomIndex && Middle->IsWalkClear(DoorPoint(CurrentRoomIndex, Next, Next), DoorPoint(Next, Beyond, Next), 5.f))
			{
				Visible.Add(Beyond);
			}
		}
	}
	for (int32 i = 0; i < Nodes.Num(); ++i)
	{
		ADungeonRoom* Room = Nodes[i].Room.Get();
		if (!Room)
		{
			continue;
		}
		const bool bVisible = Visible.Contains(i);
		Room->SetActorHiddenInGame(!bVisible);
		Room->RefreshTicking();
		VisibleRooms += bVisible ? 1 : 0;
	}
}
