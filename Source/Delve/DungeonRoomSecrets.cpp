// A dungeon room: chests and secrets (ticking, furniture, secret walls and alcoves, vaults, trials, caches).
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
#include "DelveRemains.h"
#include "EnemyCatalog.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "ProceduralMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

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
	const float Yaw = DelveRoomGeo::YawOf(Out);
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
	const float Yaw = DelveRoomGeo::YawOf(SecretOut);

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

	// --- A fallen delver (very rare), slumped against a wall where nothing stands yet ---
	if (Generator.IsValid() && Generator->GetNodes().IsValidIndex(NodeIndex) && Generator->GetNodes()[NodeIndex].bRemains)
	{
		auto Clear = [&](const FVector& At, const FVector& Facing)
		{
			// Nothing of the room's (its layout, its detail) in their footprint but flat things on the floor.
			for (const UInstancedStaticMeshComponent* Slab : Slabs)
			{
				for (int32 i = 0; Slab && i < Slab->GetInstanceCount(); ++i)
				{
					FTransform X;
					Slab->GetInstanceTransform(i, X, false);
					const FVector D = X.GetLocation() - At;
					const double Out = D.X * Facing.X + D.Y * Facing.Y, Along = D.Y * Facing.X - D.X * Facing.Y;
					if (Out > -DelveRemains::HalfDepth + DelveProps::PlinthDepth && Out < DelveRemains::FrontReach + 5.0
						&& FMath::Abs(Along) < DelveRemains::HalfWidth + 10.0 && D.Z > 3.0 && D.Z < 160.0)
					{
						return false;
					}
				}
			}
			return true;
		};
		FVector Inward;
		for (int32 Try = 0; Try < 16; ++Try)
		{
			if (!FindWallSpot(DelveRemains::HalfDepth, DelveRemains::HalfWidth + (Try < 8 ? 40.f : 10.f), Spot, &Inward) || !Clear(Spot, Inward))
			{
				continue;
			}
			// Never beside a doorway (the looser tries could land one there).
			bool bByDoor = false;
			for (const FRoomWallGap& Gap : Gaps)
			{
				bByDoor |= DelveRoomGeo::PointSegDist(FVector2D(Spot.X, Spot.Y), Gap.A, Gap.B) < 250.f;
			}
			if (bByDoor)
			{
				continue;
			}
			SpawnInteractable(EInteractKind::FallenDelver, TEXT("Fallen Delver"), GetActorLocation() + Spot, 220.f, 0, false, false, FLinearColor::White, Inward.Rotation());
			// Their whole length along the wall is taken, so the room's pieces and heaps keep off them.
			const FVector Along(-Inward.Y, Inward.X, 0.f);
			UsedSpots.Add(Spot);
			UsedSpots.Add(Spot + Along * (DelveRemains::HalfWidth - 20.f));
			UsedSpots.Add(Spot - Along * (DelveRemains::HalfWidth - 20.f));
			bRemainsPlaced = true;
			RemainsSpot = Spot;
			RemainsFacing = Inward;
			break;
		}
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
	if (T == 2)
	{
		// Ornate chests sometimes hold one of the enchanter's tools (more often in a hidden chamber).
		MaybeDropBenchPiece(RoomType == ERoomType::Hidden ? DelveEnchanter::ESource::HiddenChest : DelveEnchanter::ESource::OrnateChest,
			Front + Chest->GetActorForwardVector() * 120.f);
	}
}

void ADungeonRoom::SearchRemains(ADungeonInteractable* Remains)
{
	if (!Remains)
	{
		return;
	}
	ADungeonCharacter* Player = Cast<ADungeonCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>();
	TArray<FItemData> Worn;
	for (int32 s = 0; s < Dungeon::NumGearSlots; ++s)
	{
		Worn.Add(Player ? Player->GetEquippedItem(static_cast<EGearSlot>(s)) : FItemData());
	}
	const TArray<FItemData> Kit = DelveRemains::RollKit(Worn, Floor, GM ? GM->GetDeepestFloor() : Floor);
	if (GM)
	{
		GM->NoteRemainsFound();
	}
	Delve::Sfx(this, ESfx::CacheFound, Remains->GetActorLocation());

	// Their kit in an arc in front of them, the purse and the draughts nearer.
	const FVector Forward = Remains->GetActorForwardVector();
	const FVector Front = Remains->GetActorLocation() + Forward * 170.f;
	for (int32 i = 0; i < Kit.Num(); ++i)
	{
		const float Angle = (i - (Kit.Num() - 1) * 0.5f) * 30.f;
		SpawnPickup(EPickupType::Gear, Front + Forward.RotateAngleAxis(Angle, FVector::UpVector) * 70.f, Kit[i]);
	}
	SpawnGold(Front - Forward * 60.f, DelveRemains::PurseGold(GetPower()));
	for (int32 d = 0; d < DelveRemains::Draughts; ++d)
	{
		SpawnPickup(EPickupType::Draught, Front - Forward * 40.f + Forward.RotateAngleAxis(90.f, FVector::UpVector) * (d ? 70.f : -70.f));
	}
	if (Player)
	{
		const FString Name = DelveRemains::DelverName(FMath::RandRange(0, DelveRemains::NumNames - 1));
		Player->AddMessage(FString::Printf(TEXT("Scratched inside the shield: \"%s\". A delver who never made it home."), *Name), FLinearColor(0.85f, 0.8f, 0.65f));
		Player->AddMessage(TEXT("Their gear is yours now. Carry it home."), FLinearColor(1.f, 0.85f, 0.4f));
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
