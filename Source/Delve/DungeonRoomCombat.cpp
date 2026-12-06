// A dungeon room: fights (waves, formations, spawning, kills) and rewards (clearing, the boss hoard, drops).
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
#include "DelveNatives.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "ProceduralMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"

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
	return EnemyCatalog::Regular(PickThemeEnemyId());
}

int32 ADungeonRoom::PickThemeEnemyId() const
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
			return Theme.Enemies[i];
		}
	}
	return Theme.Enemies[0];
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
	// Arc Sentries come in pairs (DelveNatives::PairSentries): pick the whole wave first.
	TArray<int32> Picks;
	for (int32 i = 0; i < Count; ++i)
	{
		Picks.Add(PickThemeEnemyId());
	}
	const FDungeonTheme& WaveTheme = EnemyCatalog::Themes()[FMath::Clamp(ThemeIndex, 0, EnemyCatalog::Themes().Num() - 1)];
	DelveNatives::PairSentries(Picks, EnemyCatalog::ArcSentry, WaveTheme.Enemies.Num() > 1 ? WaveTheme.Enemies[1] : EnemyCatalog::Skeleton);
	for (int32 i = 0; i < Count; ++i)
	{
		const FEnemyDef& Def = EnemyCatalog::Regular(Picks[i]);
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
	// Up on the balconies and down in the pits too (they're narrower than the grid can find).
	for (const FVector2D& P : Levels.SamplePoints(150.f))
	{
		bool bNew = Nav.CanStand(P, 100.f);   // (where the biggest monster fits, as every start)
		for (const FVector2D& S : SpawnSpots) bNew &= FVector2D::DistSquared(S, P) > 100.0 * 100.0;
		if (bNew) SpawnSpots.Add(P);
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
		Hidden += IsShotClear(PlayerLocation, GetActorLocation() + FVector(P.X, P.Y, 0.f), 5.f) ? 0 : 1;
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
		const bool bSeen = IsShotClear(PlayerLocation, GetActorLocation() + FVector(P.X, P.Y, 0.f), 5.f);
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
			Score += Levels.HeightAt(P) > 50.f ? 1.5f : 0.f;  // and to be up on a balcony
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

TArray<FItemData> ADungeonRoom::RollMimicHoard(const FEnemyDef& Def) const
{
	// Luck is rolled once for the whole hoard (rolling it in the loop's condition re-rolled it every item).
	TArray<FItemData> Items;
	const int32 Count = Def.BonusLoot + RollLuckExtras();
	for (int32 i = 0; i < Count; ++i)
	{
		Items.Add(Dungeon::RollItem(DropLevel() + 1, Dungeon::EnchantChance * 3.f));
	}
	return Items;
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
				const TArray<FItemData> Items = RollMimicHoard(Def);
				const int32 Gold = FMath::RoundToInt(FMath::FRandRange(40.f, 80.f) * GetPower() * Def.GoldMult);
				if (ADungeonInteractable* Pile = SpawnInteractable(EInteractKind::LootPile, TEXT("Mimic's Hoard"), Location, 320.f))
				{
					Pile->SetLoot(Items, Gold, 0);
				}
				MaybeDropBenchPiece(DelveEnchanter::ESource::Mimic, Location);   // (over the hoard, where the room is surely clear)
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
	const int32 TierBase = Dungeon::SpareGearBase(Floor);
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
	MaybeDropBenchPiece(DelveEnchanter::ESource::Boss, Center);   // (hovering over the hoard)

	// --- The ways on, and the way home ---
	FVector StairsAt[DelveStairs::NumRoutes];
	FVector PortalAt;
	FRotator FacingHoard;
	BossExitSpots(StairsAt, PortalAt, FacingHoard);
	OpenFloorHoles();
	const ADungeonGameMode* StairsGM = GetWorld()->GetAuthGameMode<ADungeonGameMode>();
	for (int32 r = 0; r < DelveStairs::NumRoutes; ++r)
	{
		SpawnStairs(r, StairsGM ? StairsGM->GetStairsRoute(r) : DelveStairs::FRoute(), StairsAt[r], FacingHoard);
	}
	if (ADungeonInteractable* Portal = SpawnInteractable(EInteractKind::Portal, TEXT("Portal to Lanternrest"), PortalAt, 300.f))
	{
		Portal->SetActorRotation(FRotator(0.f, 0.f, 0.f));
	}

	if (Player)
	{
		Player->AddMessage(FString::Printf(TEXT("%s is slain!"), *BossDef.Name), FLinearColor(1.f, 0.8f, 0.3f));
		Player->AddMessage(TEXT("Claim the hoard, then choose a stairway down - or step through the portal to go home."), FLinearColor(0.8f, 0.6f, 1.f));
	}
}

ADungeonPickup* ADungeonRoom::SpawnPickup(EPickupType Type, const FVector& Location, const FItemData& Item, int32 Amount, int32 KeyIndex)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	FVector Ground = ClampToInterior(FVector(Location.X, Location.Y, GetActorLocation().Z), 80.f);
	if (!Levels.IsEmpty())
	{
		// Never right on a drop's edge or in a parapet, where no one can walk to it: off to where you can stand
		// (falling to the floor below, if that's nearer).
		const FVector2D Local = ToNav(Ground);
		if (!Nav.CanStand(Local, 50.f))
		{
			const FVector2D Safe = Nav.NearestStandable(Local, 50.f);
			Ground = FromNav(Safe, static_cast<float>(Ground.Z - GetActorLocation().Z));
		}
	}
	Ground.Z = FloorZAt(Ground);   // up on a balcony, down in a pit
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
		if (Behind.Num() == 0 && !bForce)
		{
			return false;   // caught up everywhere: an echo would be one more piece at your own level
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

void ADungeonRoom::BossExitSpots(FVector (&OutStairs)[DelveStairs::NumRoutes], FVector& OutPortal, FRotator& OutFacing) const
{
	if (bBossExitsPlanned)
	{
		for (int32 r = 0; r < DelveStairs::NumRoutes; ++r)
		{
			OutStairs[r] = BossStairsAt[r];
		}
		OutPortal = BossPortalAt;
		OutFacing = BossExitFacing;
		return;
	}
	// Two stairways side by side one side of the hoard (the room's middle), facing it, and the portal the
	// other side, along whichever line has the most room for all three. A stairwell keeps well off the walls
	// and clear of every doorway (a door swings in, and you come in through it).
	const FVector Center = GetActorLocation();
	auto ClearOfDoors = [this](const FVector2D& P)
	{
		for (const FRoomWallGap& Gap : Gaps)
		{
			if (FDelveNav::PointSegmentDistance(P, Gap.A, Gap.B) < 480.f) return false;
		}
		return true;
	};
	// A stairwell (its parapet and a little more) fits where every corner is well inside the walls.
	auto StairsFit = [this](const FVector2D& At, const FVector2D& Dir)
	{
		DelveStairs::FHole Hole;
		Hole.Centre = At;
		Hole.Yaw = FMath::RadiansToDegrees(FMath::Atan2(-Dir.Y, -Dir.X));
		if (!Nav.CanStand(At, 200.f)) return false;
		for (const FVector2D& C : Hole.Corners(45.f))
		{
			if (!Nav.CanStand(C, 60.f)) return false;
		}
		return true;
	};
	const float HalfGap = DelveStairs::Spacing * 0.5f;
	TArray<TPair<float, FVector2D>> Lines;   // (room, direction), the roomiest first
	for (int32 a = 0; a < 16; ++a)
	{
		const FVector2D D(FMath::Cos(a * PI / 8.f), FMath::Sin(a * PI / 8.f));
		const FVector2D Side(-D.Y, D.X);
		float Room = 0.f;
		for (float R = 200.f; R <= 1200.f; R += 100.f)
		{
			const FVector2D A = D * R + Side * HalfGap, B = D * R - Side * HalfGap;
			if (!StairsFit(A, D) || !StairsFit(B, D) || !Nav.CanStand(-D * R, 200.f) || !ClearOfDoors(A) || !ClearOfDoors(B)) break;
			Room = R;
		}
		Lines.Add(TPair<float, FVector2D>(Room, D));
	}
	Lines.StableSort([](const TPair<float, FVector2D>& L, const TPair<float, FVector2D>& R) { return L.Key > R.Key; });
	// The first line whose stairwells still leave a big monster a way from the middle to every doorway.
	FVector2D Way = Lines[0].Value;
	float Reach = FMath::Clamp(Lines[0].Key, 350.f, 700.f);
	for (const TPair<float, FVector2D>& Line : Lines)
	{
		const float TryReach = FMath::Clamp(Line.Key, 350.f, 700.f);
		const FVector2D Side(-Line.Value.Y, Line.Value.X);
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(-Line.Value.Y, -Line.Value.X));
		FDelveNav With = Nav;
		for (int32 r = 0; r < DelveStairs::NumRoutes; ++r)
		{
			const FVector At = ClampToInterior(Center + FVector(Line.Value.X, Line.Value.Y, 0.f) * TryReach + FVector(Side.X, Side.Y, 0.f) * (r == 0 ? -HalfGap : HalfGap), 220.f);
			DelveStairs::FHole Hole;
			Hole.Centre = FVector2D(At.X - Center.X, At.Y - Center.Y);
			Hole.Yaw = Yaw;
			With.AddObstacle(Hole.Corners(45.f));
		}
		bool bOpen = true;
		TArray<FVector2D> Path;
		for (const FRoomWallGap& Gap : Gaps)
		{
			if (Gap.bSecret) continue;
			const FVector2D U = (Gap.B - Gap.A).GetSafeNormal();
			bOpen = bOpen && With.FindPath(FVector2D(0.0, 0.0), (Gap.A + Gap.B) * 0.5 + FVector2D(-U.Y, U.X) * 150.0, 110.f, Path);
		}
		if (bOpen)
		{
			Way = Line.Value;
			Reach = TryReach;
			break;
		}
	}
	const FVector Ahead(Way.X, Way.Y, 0.f);
	const FVector Side(-Way.Y, Way.X, 0.f);
	for (int32 r = 0; r < DelveStairs::NumRoutes; ++r)
	{
		OutStairs[r] = ClampToInterior(Center + Ahead * Reach + Side * (r == 0 ? -HalfGap : HalfGap), 220.f);
	}
	OutPortal = ClampToInterior(Center - Ahead * Reach, 220.f);
	OutFacing = FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(-Way.Y, -Way.X)), 0.f);   // the open end towards the hoard
}

void ADungeonRoom::PlanBossExits()
{
	bBossExitsPlanned = false;
	FloorHoles.Reset();
	BossExitSpots(BossStairsAt, BossPortalAt, BossExitFacing);   // (from the walls alone: nothing else is built yet)
	bBossExitsPlanned = true;
	const FVector Origin = GetActorLocation();
	for (int32 r = 0; r < DelveStairs::NumRoutes; ++r)
	{
		DelveStairs::FHole& Hole = FloorHoles.AddDefaulted_GetRef();
		Hole.Centre = FVector2D(BossStairsAt[r].X - Origin.X, BossStairsAt[r].Y - Origin.Y);
		Hole.Yaw = BossExitFacing.Yaw;
		// Monsters, pillars and props keep off the stairwell (its parapet included) from the start.
		Nav.AddObstacle(Hole.Corners(45.f));
	}
}

void ADungeonRoom::OpenFloorHoles()
{
	for (UStaticMeshComponent* Lid : HoleLids)
	{
		if (Lid)
		{
			Lid->SetVisibility(false);
			Lid->SetHiddenInGame(true);
		}
	}
	// Anything that fell on a lid (a minion's drop, a key) moves to the floor just past the stairwell's lip.
	const FVector Origin = GetActorLocation();
	for (TActorIterator<ADungeonPickup> It(GetWorld()); It; ++It)
	{
		for (const DelveStairs::FHole& Hole : FloorHoles)
		{
			const FVector At = It->GetActorLocation();
			const FVector2D Local = FVector2D(At.X - Origin.X, At.Y - Origin.Y);
			if (Hole.Contains(Local, 60.f))
			{
				const FVector2D L = Hole.ToLocal(Local);
				const FVector2D Lip = Hole.ToRoom(FVector2D(DelveStairs::HoleHalf.X + 90.0, FMath::Clamp(L.Y, -DelveStairs::HoleHalf.Y, DelveStairs::HoleHalf.Y)));
				It->SetActorLocation(FVector(Origin.X + Lip.X, Origin.Y + Lip.Y, At.Z));
			}
		}
	}
}

ADungeonInteractable* ADungeonRoom::SpawnStairs(int32 RouteIndex, const DelveStairs::FRoute& Route, const FVector& Location, const FRotator& Rotation)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADungeonInteractable* Stairs = GetWorld()->SpawnActor<ADungeonInteractable>(ADungeonInteractable::StaticClass(),
		FVector(Location.X, Location.Y, GetActorLocation().Z), Rotation, Params);
	if (Stairs)
	{
		Stairs->Configure(this, 0, false, false, FLinearColor::White);
		Stairs->SetStairsRoute(RouteIndex, Route);   // (before Init, which builds it in the next floor's stone)
		Stairs->Init(EInteractKind::Stairs, Route.IsSet() ? DelveStairs::StairsName(Route.Theme) : FString(TEXT("Stairs Down")), 320.f, true);
		if (Generator.IsValid())
		{
			Generator->TrackActor(Stairs);
		}
	}
	return Stairs;
}

int32 ADungeonRoom::MaybeDropBenchPiece(DelveEnchanter::ESource Source, const FVector& Location)
{
	ADungeonCharacter* Player = Cast<ADungeonCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Player || DelveEnchanter::IsComplete(Player->GetPiecesAccountedFor()))
	{
		return INDEX_NONE;   // (no dice rolled: the bench is whole, or every missing tool is already in hand or on the floor)
	}
	const float Roll = FMath::FRand();
	if (Roll >= DelveEnchanter::DropChance(Source))
	{
		return INDEX_NONE;
	}
	const int32 Piece = DelveEnchanter::RollPiece(Source, Player->GetPiecesAccountedFor(), Roll, FMath::FRand());
	if (Piece != INDEX_NONE)
	{
		SpawnPickup(EPickupType::BenchPiece, Location, FItemData(), Piece);
		Player->NoteFloorPiece(Piece);
	}
	return Piece;
}
