#include "DungeonEnemy.h"
#include "DungeonCharacter.h"
#include "DungeonGameMode.h"
#include "DungeonProjectile.h"
#include "DungeonRoom.h"
#include "DungeonFX.h"
#include "DelveAudio.h"
#include "DungeonGameMode.h"
#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/SceneComponent.h"
#include "ProceduralMeshComponent.h"
#include "DelveTelegraph.h"
#include "EngineUtils.h"

namespace
{
	constexpr float PlayerRadius = 38.f;
	const FLinearColor TelegraphColor(1.f, 0.85f, 0.2f);
	const FLinearColor StaggerColor(0.35f, 0.55f, 1.f);

	float EnemyEaseOut(float X)
	{
		return 1.f - (1.f - X) * (1.f - X);
	}
}

ADungeonEnemy::ADungeonEnemy()
{
	PrimaryActorTick.bCanEverTick = true;

	// A plain AI controller is enough for AddMovementInput to drive the character.
	AIControllerClass = AAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	bUseControllerRotationYaw = false;
	GetCapsuleComponent()->InitCapsuleSize(40.f, 80.f);
	GetCapsuleComponent()->SetGenerateOverlapEvents(true);

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = true;
	Move->RotationRate = FRotator(0.f, 540.f, 0.f);
	Move->MaxAcceleration = 2000.f;

	VisualRoot = CreateDefaultSubobject<USceneComponent>(TEXT("VisualRoot"));
	VisualRoot->SetupAttachment(GetCapsuleComponent());

	WeaponPivot = CreateDefaultSubobject<USceneComponent>(TEXT("WeaponPivot"));
	WeaponPivot->SetupAttachment(VisualRoot);
}

void ADungeonEnemy::InitEnemy(const FEnemyDef& InDef, float InPower, ADungeonRoom* InRoom, bool bInElite)
{
	Def = InDef;
	Power = InPower;
	Room = InRoom;
	bElite = bInElite && !IsBoss();
	SizeScale = bElite ? 1.25f : 1.f;
	Phase = FMath::FRandRange(0.f, 6.f);
	AnimFrameSlot = static_cast<uint64>(FMath::RandRange(0, 1));   // half the far monsters animate on each frame

	if (bElite)
	{
		Def.Color = Dungeon::Opaque(FMath::Lerp(Def.Color, FLinearColor(1.f, 0.85f, 0.4f), 0.25f));
		Def.StaggerThreshold *= 1.8f;
		Def.GoldMult *= 4.f;
	}

	MaxHealth = Def.Health * Power * (bElite ? 2.5f : 1.f);
	Health = MaxHealth;
	StaggerThreshold = Def.StaggerThreshold;

	const float Radius = Def.Radius * SizeScale;
	const float HalfHeight = FMath::Max(Def.HalfHeight * SizeScale, Radius);
	GetCapsuleComponent()->SetCapsuleSize(Radius, HalfHeight);
	GetCharacterMovement()->MaxWalkSpeed = Def.Speed;

	// Stand on the floor at the new size.
	FVector Ground = GetActorLocation();
	Ground.Z = (InRoom ? InRoom->FloorZAt(Ground) : 0.f) + HalfHeight + 5.f;   // (up on a balcony, down in a pit)
	SetActorLocation(Ground, false, nullptr, ETeleportType::TeleportPhysics);

	BuildBody();

	// Short grace period after spawning before anything attacks.
	const float Now = GetWorld()->GetTimeSeconds();
	State = EEnemyState::Recover;
	StateStart = Now;
	StateEnd = Now + 0.9f;
	NextAttackTime = StateEnd + FMath::FRandRange(0.f, 0.8f);
	NextStrafeSwitch = Now + FMath::FRandRange(1.f, 2.f);
	NextHopTime = Now + FMath::FRandRange(0.5f, 1.2f);
	StrafeSign = FMath::RandBool() ? 1.f : -1.f;

	// Native abilities: lurkers start buried, wardens' first ward comes a little after they appear.
	bBuried = Def.Native == ENativeAbility::Ambush;
	BuriedSince = Now;
	NextAwakeCount = Now + 0.5f;    // the rest of the room is still arriving over the next few frames
	ShellBackAt = 0.f;
	if (Def.Native == ENativeAbility::PrismWard)
	{
		WardClockStart = Now + FMath::FRandRange(2.5f, 4.5f);
	}
	bSolid = Def.Native != ENativeAbility::Gloam;   // a stalker starts in the dark until its first look round
	NextLightCheck = Now;
	UpdateNative(Now);

	if (IsBoss())
	{
		if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
		{
			GM->ActiveBoss = this;
		}
	}
}

void ADungeonEnemy::BuildBody()
{
	Rig.Destroy();
	WeaponRig.Destroy();

	// The model was authored for a reference capsule; stretch it to this one.
	ModelId = DelveModels::EnemyModel(Def);
	const DelveModels::FModelData& Model = DelveModels::GetModel(ModelId);
	const float R = GetRadius();
	const float H = GetHalfHeight();
	ModelScale = FVector(R / FMath::Max(Model.RefRadius, 1.f), R / FMath::Max(Model.RefRadius, 1.f), H / FMath::Max(Model.RefHalfHeight, 1.f));
	const FModelPalette Palette = DelveModels::EnemyPalette(Def);
	DelveModels::Build(this, VisualRoot, ModelId, ModelScale, Palette, Rig);

	if (Def.bHasWeapon)
	{
		// Pick a weapon model that matches the old box proportions: bow, club, axe or blade.
		const FVector& W = Def.WeaponScale;
		const bool bBow = W.Z > W.X;
		int32 Weapon = EDelveModel::ShortSword;
		if (bBow)                         Weapon = EDelveModel::Bow;
		else if (W.Y >= 0.3f && W.Z >= 0.3f) Weapon = EDelveModel::TwoHandedWarhammer;
		else if (W.Z >= 0.4f)             Weapon = EDelveModel::BattleAxe;
		else if (W.X >= 2.f)              Weapon = EDelveModel::TwoHandedSword;
		else if (W.X >= 1.f)              Weapon = EDelveModel::Longsword;
		const float Length = (bBow ? W.Z * 100.f / 110.f : W.X * 100.f / DelveModels::ModelLength(Weapon)) * SizeScale;
		DelveModels::Build(this, WeaponPivot, Weapon, FVector(Length), Palette, WeaponRig);
	}
}

float ADungeonEnemy::GetRadius() const       { return GetCapsuleComponent()->GetScaledCapsuleRadius(); }
ADungeonRoom* ADungeonEnemy::GetRoom() const { return Room.Get(); }
bool ADungeonEnemy::IsPackFighter() const    { return !IsBoss() && (Def.Behavior == EEnemyBehavior::Melee || Def.Behavior == EEnemyBehavior::Erratic); }
float ADungeonEnemy::GetHalfHeight() const   { return GetCapsuleComponent()->GetScaledCapsuleHalfHeight(); }

FString ADungeonEnemy::GetDisplayName() const
{
	return bElite ? TEXT("Champion ") + Def.Name : Def.Name;
}

uint8 ADungeonEnemy::GetStatusMask() const
{
	const float Now = GetWorld()->GetTimeSeconds();
	uint8 Mask = 0;
	if (Now < BurnUntil)                     Mask |= 1;
	if (Now < ChillUntil)                    Mask |= 2;
	if (Now < PoisonUntil && PoisonStacks)   Mask |= 4;
	if (Now < BleedUntil && BleedStacks)     Mask |= 8;
	if (IsWet())                             Mask |= 16;
	if (IsFrozen())                          Mask |= 32;
	return Mask;
}

bool ADungeonEnemy::IsWet() const
{
	if (Def.bWet || Def.Shape == EBodyShape::Blob || GetWorld()->GetTimeSeconds() < WetUntil)
	{
		return true;
	}
	const ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>();
	return GM && DelveElements::IsFloodedTheme(GM->GetThemeIndex());
}

bool ADungeonEnemy::IsFrozen() const
{
	return !bDead && State == EEnemyState::Staggered && GetWorld()->GetTimeSeconds() < FrozenUntil;
}

DelveElements::FTargetState ADungeonEnemy::GetElementState() const
{
	const float Now = GetWorld()->GetTimeSeconds();
	DelveElements::FTargetState S;
	S.bWet = IsWet();
	S.bBurning = Now < BurnUntil;
	S.bChilled = Now < ChillUntil;
	S.bFrozen = IsFrozen();
	S.PoisonStacks = Now < PoisonUntil ? PoisonStacks : 0;
	S.bBleeding = Now < BleedUntil && BleedStacks > 0;
	S.bCanFreeze = Now >= FreezeAgainAt;
	return S;
}

void ADungeonEnemy::MakeWet(float Seconds)
{
	WetUntil = FMath::Max(WetUntil, GetWorld()->GetTimeSeconds() + Seconds);
}

void ADungeonEnemy::Freeze(float Seconds)
{
	if (bDead)
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	State = EEnemyState::Staggered;
	StateStart = Now;
	StateEnd = Now + Seconds;
	FrozenUntil = StateEnd;
	FreezeAgainAt = StateEnd + DelveElements::FreezeCooldown;
	HideTelegraph();
	StaggerMeter = 0.f;
	NextAttackTime = StateEnd + 0.3f;
	GetCharacterMovement()->StopMovementImmediately();
	if (bLatched)
	{
		LetGo(Cast<ADungeonCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)), Now, false);
	}
}

float ADungeonEnemy::AttackDamage(float Mult) const
{
	return Def.Damage * Power * Mult * (bElite ? 1.3f : 1.f);
}

float ADungeonEnemy::SpeedFactor() const
{
	float Factor = GetWorld()->GetTimeSeconds() < ChillUntil ? 0.55f : 1.f;
	if (IsBoss() && Health < MaxHealth * 0.5f)
	{
		Factor *= 1.2f; // enraged
	}
	return Factor;
}

// ---------------------------------------------------------------------------------------------
// Frame update

void ADungeonEnemy::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Now = GetWorld()->GetTimeSeconds();
	if (bDead)
	{
		UpdateDeath(Now);
		return;
	}

	StaggerMeter = FMath::Max(0.f, StaggerMeter - StaggerThreshold * 0.15f * DeltaSeconds);
	if (State != EEnemyState::Windup && TeleOutline && TeleOutline->IsVisible())
	{
		HideTelegraph();   // however the wind-up ended, its marks go with it
	}
	UpdateStatuses(DeltaSeconds, Now);
	if (bDead)
	{
		return;
	}
	UpdateNative(Now);
	ADungeonCharacter* Player = Cast<ADungeonCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const bool bPlayerHere = Player && !Player->IsDead() && !Player->IsInTown();

	// Native abilities that need the player.
	if (Def.Native == ENativeAbility::ArcLink)
	{
		UpdateArc(bPlayerHere ? Player : nullptr, Now);
	}
	else if (Def.Native == ENativeAbility::Gloam)
	{
		UpdateGloam(Now);
	}
	else if (Def.Native == ENativeAbility::Echo && bPlayerHere)
	{
		UpdateEcho(Player, Now);
	}
	if (bLatched)
	{
		UpdateLatch(Player, DeltaSeconds, Now);
		if (bLatched)
		{
			UpdateVisuals(Now);
			return;   // clinging on: no walking, no attacks, just drinking
		}
	}
	if (Def.Native == ENativeAbility::Stonewatch)
	{
		const bool bNowWatched = bPlayerHere && CheckWatched(Player) && !bDead;
		if (bNowWatched != bWatched)
		{
			bWatched = bNowWatched;
			Delve::Sfx(this, ESfx::StoneGrind, GetActorLocation(), bWatched ? 0.45f : 0.75f);   // settling, or grinding into motion
		}
		if (bWatched)
		{
			// Holds still, wind-ups and all: every clock waits with it.
			StateStart += DeltaSeconds;
			StateEnd += DeltaSeconds;
			NextAttackTime += DeltaSeconds;
			NextStrafeSwitch += DeltaSeconds;
			NextHopTime += DeltaSeconds;
			GetCharacterMovement()->StopMovementImmediately();
			return;
		}
	}

	// Animation detail: beyond 15 m a monster's pose updates every other frame (half the monsters on
	// each frame); nobody can tell at that distance. Close up, or mid-attack, it's every frame.
	const bool bFarAway = Player && FVector::DistSquared2D(Player->GetActorLocation(), GetActorLocation()) > FMath::Square(1500.f)
		&& State != EEnemyState::Windup && State != EEnemyState::Active;
	if (bFarAway && ((GFrameCounter + AnimFrameSlot) & 1) != 0)
	{
		SkippedAnimTime += DeltaSeconds;
	}
	else
	{
		UpdateVisuals(Now);
		SkippedAnimTime = 0.f;
	}

	if (!Player || Player->IsDead() || Player->IsInTown())
	{
		return;
	}

	FVector ToPlayer = Player->GetActorLocation() - GetActorLocation();
	ToPlayer.Z = 0.f;
	const float Distance = static_cast<float>(ToPlayer.Size());
	const FVector Dir = Distance > 1.f ? ToPlayer / Distance : GetActorForwardVector();
	const float SurfaceDistance = Distance - GetRadius() - PlayerRadius;

	// A buried lurker does nothing but wait for its moment.
	if (bBuried)
	{
		if (Now >= NextAwakeCount)
		{
			CachedOthersAwake = CountOthersAwake();
			NextAwakeCount = Now + 0.5f;
		}
		if (!DelveNatives::ShouldWake(SurfaceDistance, false, CachedOthersAwake, Now - BuriedSince))
		{
			return;
		}
		WakeFromAmbush(Now, SurfaceDistance);
		if (State != EEnemyState::Chase)
		{
			return;   // already winding up its leap
		}
	}

	GetCharacterMovement()->MaxWalkSpeed = Def.Speed * SpeedFactor();

	switch (State)
	{
	case EEnemyState::Staggered:
	case EEnemyState::Recover:
		if (Now >= StateEnd)
		{
			State = EEnemyState::Chase;
		}
		break;

	case EEnemyState::Windup:
		// Track the player for most of the windup, then commit, so a late sidestep or roll makes it miss.
		if (Now - StateStart < (StateEnd - StateStart) * 0.7f)
		{
			FaceTowards(Dir, DeltaSeconds, 360.f);
		}
		UpdateTelegraph(Player, Now);
		if (Now >= StateEnd)
		{
			ExecuteAttack(Player, Now);
		}
		break;

	case EEnemyState::Active:
		UpdateActive(Player, DeltaSeconds, Now);
		break;

	case EEnemyState::Chase:
		if (!TryChooseAttack(SurfaceDistance, Now, CanReachByHeight(Player)))
		{
			UpdateMovement(Player, Dir, Distance, Now);
		}
		break;
	}
}

FVector ADungeonEnemy::SteerTowards(const FVector& Goal, float Now)
{
	const FVector Here = GetActorLocation();
	auto Flat = [](FVector V) { V.Z = 0.f; return V.GetSafeNormal(); };
	if (!Room.IsValid() || !Room->GetNav().HasOutline())
	{
		return Flat(Goal - Here);
	}
	const float R = GetRadius();

	// Nothing in the way: straight there, and forget any old route.
	if (Room->IsWalkClear(Here, Goal, R * 0.95f))
	{
		PathPoints.Reset();
		return Flat(Goal - Here);
	}

	// Re-plan a few times a second, or straight away if the target has moved off.
	if (PathPoints.Num() == 0 || Now >= NextRepath || FVector::Dist2D(Goal, PathGoal) > 150.f)
	{
		Room->FindPath(Here, Goal, R, PathPoints);
		PathIndex = 0;
		PathGoal = Goal;
		NextRepath = Now + 0.25f + FMath::FRand() * 0.1f;   // a little jitter, so a pack doesn't all plan on one frame
	}
	if (PathPoints.Num() == 0)
	{
		return AvoidWalls(Flat(Goal - Here));   // no way through: press on and slide along whatever's there
	}

	// Skip waypoints already reached, and any that the next one can be seen past (cuts corners smoothly).
	while (PathIndex < PathPoints.Num() - 1
		&& (FVector::Dist2D(Here, PathPoints[PathIndex]) < R + 40.f
			|| Room->IsWalkClear(Here, PathPoints[PathIndex + 1], R * 0.95f)))
	{
		++PathIndex;
	}
	return Flat(PathPoints[PathIndex] - Here);
}

FVector ADungeonEnemy::AvoidWalls(const FVector& Dir) const
{
	if (!Room.IsValid() || Dir.IsNearlyZero())
	{
		return Dir;
	}
	const FVector Here = GetActorLocation();
	const float R = GetRadius();
	const float Probe = 120.f;
	if (Room->IsWalkClear(Here, Here + Dir * Probe, R * 0.9f))
	{
		return Dir;
	}
	// Try turning a bit at a time either way; take the first clear one.
	for (float Turn = 25.f; Turn <= 135.f; Turn += 25.f)
	{
		for (float Sign : { 1.f, -1.f })
		{
			const FVector Try = Dir.RotateAngleAxis(Turn * Sign, FVector::UpVector);
			if (Room->IsWalkClear(Here, Here + Try * Probe, R * 0.9f))
			{
				return Try;
			}
		}
	}
	return Dir;
}

void ADungeonEnemy::UpdateMovement(ADungeonCharacter* Player, const FVector& Dir, float Distance, float Now)
{
	const float SurfaceDistance = Distance - GetRadius() - PlayerRadius;
	const FVector Target = Player->GetActorLocation();
	const FVector Here = GetActorLocation();

	switch (Def.Behavior)
	{
	case EEnemyBehavior::Melee:
	case EEnemyBehavior::Erratic:
	{
		// A pack spreads out as it closes in, each heading for its own side of you, so they come at you
		// from all round rather than in a line. Nobody holds back: once it's close, it goes for you.
		const bool bErratic = Def.Behavior == EEnemyBehavior::Erratic;
		const float Reach = bErratic ? 40.f : 50.f;
		FVector Move = FVector::ZeroVector;
		DebugSlot = Target;
		if (!CanReachByHeight(Player))
		{
			Move = SteerTowards(Target, Now);   // on another level: round by the stairs, however close it looks
		}
		else if (SurfaceDistance > 300.f && Room.IsValid())
		{
			const FVector Slot = Room->GetPackSlot(this, Target, GetRadius() + PlayerRadius + 60.f);
			DebugSlot = Slot;
			Move = SteerTowards(Slot, Now);
		}
		else if (SurfaceDistance > Reach)
		{
			Move = SteerTowards(Target, Now);
		}
		if (!Move.IsNearlyZero())
		{
			if (bErratic)
			{
				Move = AvoidWalls(Move.RotateAngleAxis(FMath::Sin(Now * 4.f + Phase) * 55.f, FVector::UpVector));
			}
			AddMovementInput(Move);
		}
		break;
	}

	case EEnemyBehavior::Ranged:
	{
		// Archers want a clear shot: if a pillar is in the way, they walk round until they have one.
		const bool bClearShot = !Room.IsValid() || Room->IsShotClear(Here, Target, 25.f);   // (over a drop is fine)
		if (Distance > 1300.f || !bClearShot)
		{
			AddMovementInput(SteerTowards(Target, Now));
		}
		else if (Distance < 650.f)
		{
			AddMovementInput(AvoidWalls(-Dir));
		}
		else
		{
			if (Now >= NextStrafeSwitch)
			{
				StrafeSign *= -1.f;
				NextStrafeSwitch = Now + FMath::FRandRange(1.2f, 2.5f);
			}
			FVector Strafe = FVector::CrossProduct(Dir, FVector::UpVector) * StrafeSign;
			if (Room.IsValid() && !Room->IsWalkClear(Here, Here + Strafe * 120.f, GetRadius() * 0.9f))
			{
				StrafeSign *= -1.f;   // sidestep the other way rather than grind into a wall
				Strafe = -Strafe;
			}
			AddMovementInput(Strafe);
		}
		break;
	}


	case EEnemyBehavior::Hopper:
		if (Now >= NextHopTime && !GetCharacterMovement()->IsFalling())
		{
			// Hop towards the next waypoint (or the player, when there's a clear line).
			const FVector HopDir = SteerTowards(Target, Now);
			const bool bDirect = PathPoints.Num() == 0;
			const float Reach = bDirect ? Distance : FVector::Dist2D(Here, PathPoints[PathIndex]) + 60.f;
			const float Horizontal = FMath::Min(Reach * 1.2f, 550.f) * SpeedFactor();
			LaunchCharacter(HopDir * Horizontal + FVector(0.f, 0.f, 420.f), true, true);
			NextHopTime = Now + FMath::FRandRange(1.f, 1.6f);
		}
		break;

	case EEnemyBehavior::Boss:
		if (SurfaceDistance > 150.f)
		{
			AddMovementInput(SteerTowards(Target, Now));
		}
		break;
	}
}

bool ADungeonEnemy::CanReachByHeight(const ADungeonCharacter* Player) const
{
	if (!Player)
	{
		return false;
	}
	const float PlayerHalf = Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float MyFeet = static_cast<float>(GetActorLocation().Z) - GetHalfHeight();
	const float PlayerFeet = static_cast<float>(Player->GetActorLocation().Z) - PlayerHalf;
	return Dungeon::WithinReachHeight(MyFeet, GetHalfHeight() * 2.f, PlayerFeet, PlayerHalf * 2.f);
}

bool ADungeonEnemy::TryChooseAttack(float SurfaceDistance, float Now, bool bCanReach)
{
	if (Now < NextAttackTime || Def.Attacks.Num() == 0)
	{
		return false;
	}

	float TotalWeight = 0.f;
	TArray<int32, TInlineAllocator<8>> Candidates;
	for (int32 i = 0; i < Def.Attacks.Num(); ++i)
	{
		const FEnemyAttack& A = Def.Attacks[i];
		if (SurfaceDistance < A.MinRange || SurfaceDistance > A.MaxRange)
		{
			continue;
		}
		if (A.Kind == EAttackKind::Summon && (Def.SummonPool.Num() == 0 || !Room.IsValid() || Room->GetAliveCount() >= 8))
		{
			continue;
		}
		const bool bBlow = A.Kind == EAttackKind::Melee || A.Kind == EAttackKind::Sweep || A.Kind == EAttackKind::Slam || A.Kind == EAttackKind::Charge;
		if (bBlow && !bCanReach)
		{
			continue;   // you're up on a balcony or down in a pit: no swinging at thin air
		}
		Candidates.Add(i);
		TotalWeight += A.Weight;
	}
	if (Candidates.Num() == 0)
	{
		return false;
	}

	float Roll = FMath::FRand() * TotalWeight;
	for (int32 Index : Candidates)
	{
		Roll -= Def.Attacks[Index].Weight;
		if (Roll <= 0.f)
		{
			BeginAttack(Index, Now);
			return true;
		}
	}
	BeginAttack(Candidates.Last(), Now);
	return true;
}

void ADungeonEnemy::BeginAttack(int32 AttackIndex, float Now)
{
	CurrentAttack = Def.Attacks[AttackIndex];
	float Windup = CurrentAttack.Windup;
	if (Now < ChillUntil)
	{
		Windup *= 1.3f;
	}
	if (IsBoss() && Health < MaxHealth * 0.5f)
	{
		Windup *= 0.8f; // enraged: faster tells
	}
	State = EEnemyState::Windup;
	StateStart = Now;
	StateEnd = Now + Windup;
	GetCharacterMovement()->StopMovementImmediately();

	// Roll now what the attack will do, so the marks on the floor tell the truth.
	RolledRingOffset = FMath::FRandRange(0.f, 30.f);
	RolledSpawnAngles.Reset();
	if (CurrentAttack.Kind == EAttackKind::Summon)
	{
		for (int32 i = 0; i < CurrentAttack.Count; ++i) RolledSpawnAngles.Add(FMath::FRandRange(0.f, 360.f));
	}
	ShowTelegraph();

	// A cry before some attacks, and every wind-up has a sound of its own kind, so you can hear what's
	// coming from behind you too.
	if (FMath::FRand() < (IsBoss() ? 0.5f : 0.35f))
	{
		Delve::Sfx(this, GetVoice(), GetActorLocation(), IsBoss() ? 1.2f : 0.9f);
	}
	ESfx Tell = ESfx::Windup;
	switch (CurrentAttack.Kind)
	{
	case EAttackKind::Melee:
	case EAttackKind::Sweep:   Tell = ESfx::WindupSwing; break;
	case EAttackKind::Slam:    Tell = ESfx::WindupSlam; break;
	case EAttackKind::Shot:
	case EAttackKind::Volley:
	case EAttackKind::Barrage: Tell = ESfx::WindupDraw; break;
	case EAttackKind::Charge:  Tell = ESfx::WindupCharge; break;
	case EAttackKind::Leap:    Tell = ESfx::WindupLeap; break;
	default:                   Tell = ESfx::WindupCast; break;
	}
	const float Loud = IsBoss() ? 1.3f : Def.bHeavy ? 1.05f : 0.8f;
	Delve::Sfx(this, Tell, GetActorLocation(), Loud);
	if (IsBoss() || Def.bHeavy)
	{
		Delve::Sfx(this, ESfx::Windup, GetActorLocation(), 0.8f);
	}
	// Archers' and casters' aim glints the moment they draw.
	if (Tell == ESfx::WindupDraw)
	{
		const FVector Hand = GetActorLocation() + GetActorForwardVector() * (GetRadius() + 20.f) + FVector(0.f, 0.f, GetHalfHeight() * 0.4f);
		ADungeonFX::Burst(GetWorld(), Hand, GetActorForwardVector(), FLinearColor(1.f, 0.95f, 0.75f), EBurstStyle::Sparks, 6, 0.6f);
		Delve::Sfx(this, ESfx::Glint, Hand, 0.9f);
	}
}

void ADungeonEnemy::ShowTelegraph()
{
	const DelveTelegraph::FShape Shape = DelveTelegraph::Build(CurrentAttack, GetRadius(), RolledRingOffset, RolledSpawnAngles);
	if (Shape.IsEmpty())
	{
		HideTelegraph();
		return;
	}
	auto Make = [this](TObjectPtr<UProceduralMeshComponent>& Mesh, const FLinearColor& Color)
	{
		if (!Mesh)
		{
			Mesh = NewObject<UProceduralMeshComponent>(this);
			Mesh->SetupAttachment(RootComponent);
			Mesh->SetUsingAbsoluteLocation(true);
			Mesh->SetUsingAbsoluteRotation(true);
			Mesh->SetUsingAbsoluteScale(true);
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->SetCastShadow(false);
			Mesh->RegisterComponent();
			Dungeon::ApplyColor(Mesh, Color, 0);
		}
	};
	Make(TeleOutline, FLinearColor(0.32f, 0.03f, 0.02f));
	Make(TeleFill, FLinearColor(0.95f, 0.22f, 0.07f));
	auto Build = [](UProceduralMeshComponent* Mesh, const TArray<TArray<FVector2D>>& Pieces, float Z)
	{
		TArray<FVector> Vertices, Normals;
		TArray<int32> Triangles;
		for (const TArray<FVector2D>& Piece : Pieces)
		{
			const int32 Base = Vertices.Num();
			for (const FVector2D& P : Piece)
			{
				Vertices.Add(FVector(P.X, P.Y, Z));
				Normals.Add(FVector::UpVector);
			}
			for (int32 i = 1; i + 1 < Piece.Num(); ++i)
			{
				Triangles.Add(Base); Triangles.Add(Base + i); Triangles.Add(Base + i + 1);     // both windings
				Triangles.Add(Base); Triangles.Add(Base + i + 1); Triangles.Add(Base + i);
			}
		}
		Mesh->CreateMeshSection(0, Vertices, Triangles, Normals, TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), false);
	};
	Build(TeleOutline, Shape.Outline, 3.f);   // the outline sits a hair above the fill
	Build(TeleFill, Shape.Fill, 2.f);
	bTeleGrowAlong = Shape.bGrowAlong;
	bTeleOnPlayer = Shape.bOnPlayer;
	TeleOutline->SetVisibility(true);
	TeleFill->SetVisibility(true);
	TeleFill->SetWorldScale3D(FVector(0.01f, bTeleGrowAlong ? 1.f : 0.01f, 1.f));
}

void ADungeonEnemy::UpdateTelegraph(const ADungeonCharacter* Player, float Now)
{
	if (!TeleOutline || !TeleFill || !TeleOutline->IsVisible())
	{
		return;
	}
	const float Progress = FMath::Clamp((Now - StateStart) / FMath::Max(0.05f, StateEnd - StateStart), 0.f, 1.f);
	// On the floor: the room's floor if we know it (flyers hover), otherwise under our feet.
	const float FloorZ = Room.IsValid() ? static_cast<float>(Room->GetActorLocation().Z) : static_cast<float>(GetActorLocation().Z) - GetHalfHeight();
	FVector Anchor = GetActorLocation();
	float Yaw = GetActorRotation().Yaw;
	if (bTeleOnPlayer && Player)
	{
		Anchor = Player->GetActorLocation();
		Yaw = Player->GetActorRotation().Yaw;
	}
	Anchor.Z = Room.IsValid() ? Room->FloorZAt(Anchor) : FloorZ;
	for (UProceduralMeshComponent* Mesh : { TeleOutline.Get(), TeleFill.Get() })
	{
		Mesh->SetWorldLocationAndRotation(Anchor, FRotator(0.f, Yaw, 0.f));
	}
	// The fill grows to the edge as the blow comes: when it's full, it lands.
	const float Grow = FMath::Max(0.01f, Progress);
	TeleFill->SetWorldScale3D(bTeleGrowAlong ? FVector(Grow, 1.f, 1.f) : FVector(Grow, Grow, 1.f));
}

void ADungeonEnemy::HideTelegraph()
{
	if (TeleOutline) TeleOutline->SetVisibility(false);
	if (TeleFill) TeleFill->SetVisibility(false);
}

ESfx ADungeonEnemy::GetHitSound() const
{
	switch (ModelId)
	{
	case EDelveModel::Skeleton:
	case EDelveModel::Golem:
	case EDelveModel::PrismWarden:
	case EDelveModel::Stonewatch:
	case EDelveModel::Mimic:     return ESfx::HitBone;
	case EDelveModel::Slagback:  return IsShellOn() ? ESfx::HitBone : ESfx::HitFlesh;   // the crust, or the hide under it
	case EDelveModel::Knight:
	case EDelveModel::ArcSentry: return ESfx::HitMetal;
	case EDelveModel::Slime:
	case EDelveModel::VeinLeech: return ESfx::Squelch;
	default:                     return ESfx::HitFlesh;
	}
}

ESfx ADungeonEnemy::GetVoice() const
{
	switch (ModelId)
	{
	case EDelveModel::Zombie:        return ESfx::Groan;
	case EDelveModel::Skeleton:      return ESfx::Rattle;
	case EDelveModel::Slime:
	case EDelveModel::VeinLeech:
	case EDelveModel::Mushroom:      return ESfx::Squelch;
	case EDelveModel::Bat:
	case EDelveModel::Imp:
	case EDelveModel::Moth:          return ESfx::Screech;
	case EDelveModel::Spider:
	case EDelveModel::Serpent:
	case EDelveModel::Slagback:      return ESfx::Hiss;
	case EDelveModel::Golem:
	case EDelveModel::Stonewatch:    return ESfx::Rumble;
	case EDelveModel::PrismWarden:   return ESfx::RuneTone;
	case EDelveModel::ArcSentry:     return ESfx::LeverClick;    // a clockwork tick, not a voice
	case EDelveModel::Cultist:
	case EDelveModel::Wraith:
	case EDelveModel::Echo:          return ESfx::Chant;
	case EDelveModel::GloamStalker:  return ESfx::Hiss;
	default:                         return IsBoss() ? ESfx::Roar : ESfx::Growl;
	}
}

void ADungeonEnemy::ExecuteAttack(ADungeonCharacter* Player, float Now)
{
	HideTelegraph();
	LastStrikeTime = Now;
	const FVector Forward = GetActorForwardVector();
	const float Mult = CurrentAttack.DamageMult;

	switch (CurrentAttack.Kind)
	{
	case EAttackKind::Melee:
		if (!IsBoss() && Def.Speed >= 400.f)
		{
			LaunchCharacter(Forward * 400.f, true, false); // quick critters pounce
		}
		HitPlayerInRadius(Player, CurrentAttack.HitRange, CurrentAttack.HalfAngle, Mult);
		FinishAttack(Now);
		break;

	case EAttackKind::Sweep:
		HitPlayerInRadius(Player, CurrentAttack.HitRange, 180.f, Mult);
		FinishAttack(Now);
		break;

	case EAttackKind::Slam:
		Delve::Sfx(this, ESfx::Explosion, GetActorLocation(), 0.8f);
		ADungeonFX::Ring(GetWorld(), GetActorLocation() - FVector(0.f, 0.f, GetHalfHeight() - 3.f), FLinearColor(0.8f, 0.7f, 0.5f), CurrentAttack.HitRange);
		HitPlayerInRadius(Player, CurrentAttack.HitRange, 180.f, Mult);
		if (CurrentAttack.Count > 0)
		{
			FireRing(CurrentAttack.Count, CurrentAttack.Speed, GetActorRotation().Yaw + RolledRingOffset, Mult * 0.45f);
		}
		FinishAttack(Now);
		break;

	case EAttackKind::Shot:
	case EAttackKind::Volley:
		for (int32 i = 0; i < CurrentAttack.Count; ++i)
		{
			const float Angle = (i - (CurrentAttack.Count - 1) * 0.5f) * CurrentAttack.Spread;
			FireProjectile(Forward.RotateAngleAxis(Angle, FVector::UpVector), CurrentAttack.Speed, Mult);
		}
		FinishAttack(Now);
		break;

	case EAttackKind::Nova:
		FireRing(CurrentAttack.Count, CurrentAttack.Speed, GetActorRotation().Yaw + RolledRingOffset, Mult);
		FinishAttack(Now);
		break;

	case EAttackKind::Summon:
		Delve::Sfx(this, ESfx::Summon, GetActorLocation());
		if (ADungeonRoom* OwningRoom = Room.Get())
		{
			for (int32 i = 0; i < CurrentAttack.Count && Def.SummonPool.Num() > 0; ++i)
			{
				const FEnemyDef& Minion = EnemyCatalog::Regular(Def.SummonPool[FMath::RandRange(0, Def.SummonPool.Num() - 1)]);
				const float Angle = GetActorRotation().Yaw + (RolledSpawnAngles.IsValidIndex(i) ? RolledSpawnAngles[i] : FMath::FRandRange(0.f, 360.f));
				const FVector Offset = FVector::ForwardVector.RotateAngleAxis(Angle, FVector::UpVector) * (GetRadius() + 180.f);
				OwningRoom->SpawnMinion(Minion, GetActorLocation() + Offset, true);
			}
		}
		FinishAttack(Now);
		break;

	case EAttackKind::Blink:
	{
		// Vanish and reappear behind the player.
		FVector Target = Player->GetActorLocation() - Player->GetActorForwardVector() * (GetRadius() + 160.f);
		if (ADungeonRoom* OwningRoom = Room.Get())
		{
			Target = OwningRoom->ClampToInterior(Target, GetRadius() + 100.f);
		}
		Target.Z = (Room.IsValid() ? Room->FloorZAt(Target) : static_cast<float>(GetActorLocation().Z) - GetHalfHeight()) + GetHalfHeight() + 5.f;
		const FVector Face = (Player->GetActorLocation() - Target).GetSafeNormal2D();
		Delve::Sfx(this, ESfx::Portal, GetActorLocation(), 0.6f);
		TeleportTo(Target, Face.Rotation());
		State = EEnemyState::Recover;
		StateStart = Now;
		StateEnd = Now + CurrentAttack.Recover;
		NextAttackTime = StateEnd; // follow up immediately
		break;
	}

	case EAttackKind::Charge:
		LockedDirection = Forward;
		State = EEnemyState::Active;
		StateStart = Now;
		StateEnd = Now + CurrentAttack.Duration;
		bActiveHitDone = false;
		break;

	case EAttackKind::Leap:
	{
		FVector ToTarget = Player->GetActorLocation() - GetActorLocation();
		ToTarget.Z = 0.f;
		const float Flight = CurrentAttack.Duration;
		const float VerticalSpeed = 0.5f * 980.f * Flight;
		LaunchCharacter(ToTarget / Flight + FVector(0.f, 0.f, VerticalSpeed), true, true);
		State = EEnemyState::Active;
		StateStart = Now;
		StateEnd = Now + Flight + 0.15f;
		bActiveHitDone = false;
		break;
	}

	case EAttackKind::Barrage:
	case EAttackKind::Spiral:
		State = EEnemyState::Active;
		StateStart = Now;
		StateEnd = Now + CurrentAttack.Duration;
		NextPulseTime = Now;
		PulsesFired = 0;
		SpiralAngle = FMath::FRandRange(0.f, 360.f);
		break;
	}
}

void ADungeonEnemy::UpdateActive(ADungeonCharacter* Player, float DeltaSeconds, float Now)
{
	const float Mult = CurrentAttack.DamageMult;
	FVector ToPlayer = Player->GetActorLocation() - GetActorLocation();
	ToPlayer.Z = 0.f;
	const float SurfaceDistance = static_cast<float>(ToPlayer.Size()) - GetRadius() - PlayerRadius;

	switch (CurrentAttack.Kind)
	{
	case EAttackKind::Charge:
		GetCharacterMovement()->MaxWalkSpeed = CurrentAttack.Speed * SpeedFactor();
		AddMovementInput(LockedDirection);
		if (!bActiveHitDone && SurfaceDistance <= CurrentAttack.HitRange && CanReachByHeight(Player))
		{
			bActiveHitDone = true;
			Player->ReceiveAttack(AttackDamage(Mult), this, GetActorLocation(), CurrentAttack.Element);
		}
		// Bait a charge into a pillar or a wall and it slams in and reels: a free opening.
		if (!bActiveHitDone && Now - StateStart > 0.15f && Room.IsValid()
			&& !Room->IsWalkClear(GetActorLocation(), GetActorLocation() + LockedDirection * 30.f, GetRadius() * 0.98f))
		{
			bActiveHitDone = true;
			Delve::Sfx(this, ESfx::Explosion, GetActorLocation(), 0.5f);
			ADungeonFX::Ring(GetWorld(), GetActorLocation() + LockedDirection * GetRadius(), FLinearColor(0.75f, 0.7f, 0.6f), GetRadius() * 1.5f);
			Stagger(false);
			break;
		}
		if (Now >= StateEnd)
		{
			GetCharacterMovement()->StopMovementImmediately();
			FinishAttack(Now);
		}
		break;

	case EAttackKind::Leap:
		if (Now >= StateEnd || (Now - StateStart > 0.3f && !GetCharacterMovement()->IsFalling()))
		{
			Delve::Sfx(this, ESfx::Explosion, GetActorLocation(), 0.7f);
			ADungeonFX::Ring(GetWorld(), GetActorLocation() - FVector(0.f, 0.f, GetHalfHeight() - 3.f), FLinearColor(0.8f, 0.7f, 0.5f), CurrentAttack.HitRange);
			HitPlayerInRadius(Player, CurrentAttack.HitRange, 180.f, Mult);
			if (CurrentAttack.Count > 0)
			{
				FireRing(CurrentAttack.Count, 650.f, FMath::FRandRange(0.f, 30.f), Mult * 0.45f);
			}
			GetCharacterMovement()->StopMovementImmediately();
			FinishAttack(Now);
		}
		break;

	case EAttackKind::Barrage:
	{
		FaceTowards(ToPlayer.GetSafeNormal(), DeltaSeconds, 720.f);
		const float Interval = CurrentAttack.Duration / FMath::Max(1, CurrentAttack.Count);
		while (Now >= NextPulseTime && PulsesFired < CurrentAttack.Count)
		{
			const FVector Aim = ToPlayer.GetSafeNormal().RotateAngleAxis(FMath::FRandRange(-CurrentAttack.Spread, CurrentAttack.Spread), FVector::UpVector);
			FireProjectile(Aim, CurrentAttack.Speed, Mult);
			++PulsesFired;
			NextPulseTime += Interval;
		}
		if (Now >= StateEnd)
		{
			FinishAttack(Now);
		}
		break;
	}

	case EAttackKind::Spiral:
		while (Now >= NextPulseTime)
		{
			for (int32 s = 0; s < FMath::Max(1, CurrentAttack.Count); ++s)
			{
				const float Angle = SpiralAngle + 360.f * s / FMath::Max(1, CurrentAttack.Count);
				FireProjectile(FVector::ForwardVector.RotateAngleAxis(Angle, FVector::UpVector), CurrentAttack.Speed, Mult);
			}
			SpiralAngle += 17.f;
			NextPulseTime += 0.1f;
		}
		if (Now >= StateEnd)
		{
			FinishAttack(Now);
		}
		break;

	default:
		FinishAttack(Now);
		break;
	}
}

void ADungeonEnemy::FinishAttack(float Now)
{
	float Recover = CurrentAttack.Recover;
	if (Now < ChillUntil)
	{
		Recover *= 1.2f;
	}
	State = EEnemyState::Recover;
	StateStart = Now;
	StateEnd = Now + Recover;
	NextAttackTime = StateEnd + (IsBoss() ? FMath::FRandRange(0.1f, 0.5f) : FMath::FRandRange(0.3f, 1.f));
}

bool ADungeonEnemy::HitPlayerInRadius(ADungeonCharacter* Player, float Radius, float HalfAngle, float DamageMult)
{
	if (!CanReachByHeight(Player))
	{
		return false;   // up on a balcony or down in a pit, out of reach
	}
	FVector ToPlayer = Player->GetActorLocation() - GetActorLocation();
	ToPlayer.Z = 0.f;
	const float SurfaceDistance = static_cast<float>(ToPlayer.Size()) - GetRadius() - PlayerRadius;
	if (SurfaceDistance > Radius)
	{
		return false;
	}
	if (HalfAngle < 180.f)
	{
		const float Cos = static_cast<float>(FVector::DotProduct(GetActorForwardVector(), ToPlayer.GetSafeNormal()));
		if (FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Cos, -1.f, 1.f))) > HalfAngle)
		{
			return false;
		}
	}
	const bool bLanded = Player->ReceiveAttack(AttackDamage(DamageMult), this, GetActorLocation(), CurrentAttack.Element);
	if (bLanded && Def.Native == ENativeAbility::Latch)
	{
		TryLatch(Player, GetWorld()->GetTimeSeconds());
	}
	return bLanded;
}

void ADungeonEnemy::FaceTowards(const FVector& Dir, float DeltaSeconds, float DegreesPerSecond)
{
	if (Dir.IsNearlyZero())
	{
		return;
	}
	const FRotator Target(0.f, Dir.Rotation().Yaw, 0.f);
	SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), Target, DeltaSeconds, DegreesPerSecond));
}

void ADungeonEnemy::FireProjectile(const FVector& Direction, float Speed, float DamageMult)
{
	Delve::Sfx(this, ESfx::ProjectileFire, GetActorLocation(), 0.8f);
	const bool bArrow = CurrentAttack.Kind == EAttackKind::Shot && CurrentAttack.Element == EElement::None;
	FLinearColor Color = bArrow ? FLinearColor(0.8f, 0.75f, 0.6f) : Dungeon::ElementColor(CurrentAttack.Element);
	if (Def.Native == ENativeAbility::PrismWard && CurrentAttack.Element == EElement::None)
	{
		Color = Def.Accent;   // crystal shards, not fire
	}
	SpawnShot(Direction, Speed, AttackDamage(DamageMult), Color, bArrow, CurrentAttack.Element);
}

void ADungeonEnemy::SpawnShot(const FVector& Direction, float Speed, float Damage, const FLinearColor& Color, bool bArrow, EElement Element)
{
	// Shots fly at chest height so they can be blocked with the shield: level, unless you're on another
	// level (a balcony, a pit), when a shot aimed your way dips or climbs to meet you.
	FVector Dir = Direction.GetSafeNormal2D();
	FVector Start = GetActorLocation() + Dir * (GetRadius() + 40.f);
	Start.Z = GetActorLocation().Z - GetHalfHeight() + 100.f;
	if (const ADungeonCharacter* Player = Cast<ADungeonCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		const FVector Chest = Player->GetActorLocation() - FVector(0.f, 0.f, Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 100.f);
		const FVector ToChest = Chest - Start;
		const double Across = ToChest.Size2D();
		if (FMath::Abs(ToChest.Z) > 40.0 && Across > 1.0 && FVector::DotProduct(Dir, ToChest.GetSafeNormal2D()) > 0.7f)
		{
			Dir = (Dir * Across + FVector(0.f, 0.f, ToChest.Z)).GetSafeNormal();
		}
	}
	const FTransform SpawnTransform(Dir.Rotation(), Start);

	ADungeonProjectile* Shot = GetWorld()->SpawnActorDeferred<ADungeonProjectile>(
		ADungeonProjectile::StaticClass(), SpawnTransform, this, this, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Shot)
	{
		Shot->InitProjectile(Damage, Speed, Color, IsBoss() ? 1.6f : 1.f, bArrow, Element);
		Shot->FinishSpawning(SpawnTransform);
	}
}

void ADungeonEnemy::FireRing(int32 Count, float Speed, float AngleOffset, float DamageMult)
{
	Delve::Sfx(this, ESfx::ProjectileFire, GetActorLocation(), 1.1f);
	for (int32 i = 0; i < Count; ++i)
	{
		const float Angle = AngleOffset + 360.f * i / FMath::Max(1, Count);
		FireProjectile(FVector::ForwardVector.RotateAngleAxis(Angle, FVector::UpVector), Speed, DamageMult);
	}
}

// ---------------------------------------------------------------------------------------------
// Damage and statuses

void ADungeonEnemy::UpdateStatuses(float DeltaSeconds, float Now)
{
	float Dps = 0.f;
	if (Now < BurnUntil)
	{
		Dps += BurnDps;
	}
	if (Now < PoisonUntil)
	{
		Dps += PoisonDpsPerStack * PoisonStacks;
	}
	else
	{
		PoisonStacks = 0;
	}
	if (Now < BleedUntil)
	{
		Dps += BleedDpsPerStack * BleedStacks;
	}
	else
	{
		BleedStacks = 0;
	}

	if (Dps > 0.f)
	{
		Health -= Dps * DeltaSeconds;
		if (FRunStats* RunStats = Delve::ActiveRun(this))
		{
			RunStats->DamageDealt += Dps * DeltaSeconds;
		}
		// Damage over time pops up in small numbers twice a second, coloured by its source.
		DotAccumulated += Dps * DeltaSeconds;
		if (Now >= NextDotNumber)
		{
			NextDotNumber = Now + 0.5f;
			const FLinearColor DotColor = Now < BurnUntil ? FLinearColor(1.f, 0.55f, 0.15f)
				: (Now < PoisonUntil && PoisonStacks > 0) ? FLinearColor(0.45f, 1.f, 0.25f) : FLinearColor(0.95f, 0.15f, 0.15f);
			if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
			{
				GM->AddDamageNumber(GetActorLocation() + FVector(0.f, 0.f, GetHalfHeight()), DotAccumulated, DotColor, 0.7f);
			}
			DotAccumulated = 0.f;
		}
		if (Health <= 0.f)
		{
			Die(true);
		}
	}
}

float ADungeonEnemy::ReceiveHit(const FPlayerHit& Hit)
{
	if (bDead)
	{
		return 0.f;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	const bool bWasStaggered = State == EEnemyState::Staggered;

	float Mult = bWasStaggered ? 2.f : 1.f;    // stunned (and frozen) enemies take double damage

	// Native abilities: a slag shell or a prism ward soaks most of it; a buried lurker is caught unawares.
	const bool bShellOn = IsShellOn();
	const bool bWardUp = IsWardUp();
	const bool bWasBuried = bBuried;
	const bool bWasSolid = IsSolid();
	const float NativeMult = DelveNatives::DamageTakenMult(Def.Native, bShellOn, bWasBuried, bWardUp, bWasSolid);
	Mult *= NativeMult;

	// Element reactions: the first element on the hit that reacts with what this foe carries.
	const DelveElements::FTargetState Carrying = GetElementState();
	EElementCombo Combo = EElementCombo::None;
	EEnchant ComboElement = EEnchant::None;
	for (EEnchant Element : { Hit.Enchant, Hit.ProcStatus })
	{
		if (Combo == EElementCombo::None && Element != EEnchant::None)
		{
			Combo = DelveElements::Find(Element, Carrying);
			ComboElement = Combo != EElementCombo::None ? Element : EEnchant::None;
		}
	}
	const bool bShatter = DelveElements::Shatters(Hit.bHeavy, Carrying);
	float FlareDamage = 0.f;
	switch (Combo)
	{
	case EElementCombo::Steam:   Mult *= 1.f + DelveElements::SteamBonus; break;
	case EElementCombo::Conduct: Mult *= DelveElements::ConductMult; break;
	case EElementCombo::Flare:   FlareDamage = PoisonDpsPerStack * PoisonStacks * FMath::Max(0.f, PoisonUntil - Now) * DelveElements::FlareMult; break;
	default: break;
	}
	if (bShatter)
	{
		Mult *= 1.f + DelveElements::ShatterBonus;
	}
	float StaggerMult = 1.f;
	if (Hit.Enchant == EEnchant::Light)
	{
		Mult *= Def.bUndead ? 1.75f : 1.1f;
		StaggerMult *= Def.bUndead ? 1.5f : 1.f;
	}
	if (Now < ChillUntil)
	{
		StaggerMult *= 1.5f;
	}
	if (BleedStacks > 0 && Now < BleedUntil)
	{
		Mult *= 1.1f;                             // open wounds hurt more
	}

	const float Dealt = Hit.Damage * Mult + FlareDamage;
	Health -= Dealt;
	FlashUntil = Now + 0.08f;

	// Feedback: the body reels, bits fly, a number pops up.
	LastHitTime = Now;
	LastHitDirection = (GetActorLocation() - Hit.FromLocation).GetSafeNormal2D();
	const float Severity = FMath::Clamp(Dealt / FMath::Max(MaxHealth, 1.f), 0.f, 1.f);
	SpawnGore(GetActorLocation() + FVector(0.f, 0.f, GetHalfHeight() * 0.3f) - LastHitDirection * GetRadius() * 0.5f, LastHitDirection,
		3 + FMath::RoundToInt(Severity * 10.f) + (Hit.bHeavy ? 3 : 0), FMath::Clamp(GetRadius() / 45.f, 0.7f, 2.2f));
	if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
	{
		FLinearColor NumberColor(1.f, 0.95f, 0.8f);
		float NumberScale = Hit.bHeavy ? 1.3f : 1.f;
		if (Hit.ProcStatus != EEnchant::None || Hit.Enchant != EEnchant::None)
		{
			FItemData Probe;
			Probe.Enchant = Hit.ProcStatus != EEnchant::None ? Hit.ProcStatus : Hit.Enchant;
			NumberColor = FMath::Lerp(NumberColor, Dungeon::ItemAccentColor(Probe), 0.6f);
		}
		if (bWasStaggered)
		{
			NumberColor = FLinearColor(1.f, 0.8f, 0.2f);   // double damage on a staggered foe
			NumberScale *= 1.35f;
		}
		if (NativeMult < 1.f)
		{
			NumberColor = FLinearColor(0.6f, 0.6f, 0.66f);  // soaked up by a shell or a ward
			NumberScale *= 0.85f;
		}
		if (NativeMult <= 0.f)
		{
			GM->AddPopup(GetActorLocation() + FVector(0.f, 0.f, GetHalfHeight() + 50.f), TEXT("Through shadow"), FLinearColor(0.55f, 0.6f, 0.8f), 0.8f);
		}
		GM->AddDamageNumber(GetActorLocation() + FVector(0.f, 0.f, GetHalfHeight() + 20.f), Dealt, NumberColor, NumberScale);
		GM->NoteDamageDealt(Dealt);
	}

	auto ApplyStatus = [&](EEnchant Status)
	{
		switch (Status)
		{
		case EEnchant::Fire:
			BurnDps = FMath::Max(Now < BurnUntil ? BurnDps : 0.f, Hit.Damage * 0.3f);
			BurnUntil = Now + 4.f;
			break;
		case EEnchant::Ice:
			ChillUntil = Now + 3.f;
			break;
		case EEnchant::Poison:
			PoisonStacks = FMath::Min(PoisonStacks + 1, 5);
			PoisonDpsPerStack = Hit.Damage * 0.12f;
			PoisonUntil = Now + 6.f;
			break;
		case EEnchant::Bloody:
			BleedStacks = FMath::Min(BleedStacks + 1, 5);
			BleedDpsPerStack = Hit.Damage * 0.1f;
			BleedUntil = Now + 5.f;
			break;
		default:
			break;
		}
	};
	const bool bConsumed = !DelveElements::KeepsStatus(Combo);
	if (!(bConsumed && Hit.Enchant == ComboElement))
	{
		ApplyStatus(Hit.Enchant);
	}
	if (Hit.ProcStatus != Hit.Enchant && !(bConsumed && Hit.ProcStatus == ComboElement))
	{
		ApplyStatus(Hit.ProcStatus);
	}
	ApplyCombo(Combo, bShatter, Hit.Damage, FlareDamage);

	if (!bWasStaggered && bWasSolid)   // a blow through shadow staggers nothing
	{
		StaggerMeter += Hit.StaggerDamage * StaggerMult;
		if (StaggerMeter >= StaggerThreshold)
		{
			Stagger(false);
		}
	}

	if (Def.Native == ENativeAbility::SlagShell && bShellOn && DelveNatives::CracksShell(Hit.bHeavy, Hit.Enchant, Hit.ProcStatus, false))
	{
		CrackShell(Now);
	}
	if (bWasBuried)
	{
		WakeFromAmbush(Now, -1.f);
	}

	if (!bWasBuried && bWasSolid && !bLatched && !IsBoss() && !Def.bHeavy && Def.Radius < 60.f && State != EEnemyState::Active)
	{
		const FVector Push = (GetActorLocation() - Hit.FromLocation).GetSafeNormal2D();
		LaunchCharacter(Push * 300.f, true, false);
	}

	if (Health <= 0.f)
	{
		Die(true);
	}
	else if (bWardUp)
	{
		ReflectShards(Hit.FromLocation, Now);
	}
	else if (Def.Native == ENativeAbility::Echo && BlinkAt < 0.f && DelveNatives::ShouldBlink(Now, LastBlink, bDead))
	{
		// Struck: it marks where you stood a few seconds ago, and arrives there a moment later.
		FVector Past;
		if (DelveNatives::PastPosition(EchoRing, EchoNext, EchoCount, DelveNatives::EchoDelay, Past) && Room.IsValid())
		{
			Past.Z = GetActorLocation().Z;
			BlinkTo = Room->NearestStandable(Past, GetRadius());
			BlinkTo.Z = Room->FloorZAt(BlinkTo) + GetHalfHeight() + 5.f;   // (up on a balcony, down in a pit)
			BlinkAt = Now + DelveNatives::EchoTell;
			LastBlink = Now;
			ADungeonFX::Ring(GetWorld(), BlinkTo - FVector(0.f, 0.f, GetHalfHeight() - 3.f), Def.Accent, GetRadius() * 2.4f);
			Delve::Sfx(this, ESfx::RuneTone, BlinkTo, 0.8f);
		}
	}
	return Dealt;
}

void ADungeonEnemy::ApplyCombo(EElementCombo Combo, bool bShatter, float HitDamage, float FlareDamage)
{
	const float Now = GetWorld()->GetTimeSeconds();
	const FVector Here = GetActorLocation();
	ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>();
	auto Callout = [&](EElementCombo Which, float Scale)
	{
		if (GM)
		{
			GM->AddPopup(Here + FVector(0.f, 0.f, GetHalfHeight() + 60.f), DelveElements::Callout(Which), DelveElements::Color(Which), Scale);
		}
		Delve::Sfx(this, Delve::ComboSound(Which), Here);
	};
	// Splash damage to everyone else close by (plain hits: no element, so no chain reactions).
	auto Splash = [&](float Radius, float Damage, bool bSoak)
	{
		TArray<ADungeonEnemy*> Near;
		for (TActorIterator<ADungeonEnemy> It(GetWorld()); It; ++It)
		{
			if (*It != this && !(*It)->IsDying() && FVector::Dist2D((*It)->GetActorLocation(), Here) - (*It)->GetRadius() < Radius)
			{
				Near.Add(*It);
			}
		}
		for (ADungeonEnemy* Other : Near)
		{
			if (bSoak)
			{
				Other->MakeWet(DelveElements::WetSeconds);
			}
			FPlayerHit Spill;
			Spill.Damage = Damage;
			Spill.StaggerDamage = 6.f;
			Spill.FromLocation = Here;
			Other->ReceiveHit(Spill);
		}
	};

	if (bShatter)
	{
		FrozenUntil = 0.f;
		StateEnd = FMath::Min(StateEnd, Now + 0.3f);
		ADungeonFX::Burst(GetWorld(), Here, FVector::UpVector, DelveElements::Color(EElementCombo::Shatter), EBurstStyle::Chips, 16, 1.2f);
		Callout(EElementCombo::Shatter, 1.4f);
	}

	switch (Combo)
	{
	case EElementCombo::Steam:
		BurnUntil = 0.f;
		ChillUntil = 0.f;
		if (IsFrozen())
		{
			FrozenUntil = 0.f;
			StateEnd = FMath::Min(StateEnd, Now + 0.3f);
		}
		MakeWet(DelveElements::WetSeconds);
		ADungeonFX::Burst(GetWorld(), Here, FVector::UpVector, DelveElements::Color(Combo), EBurstStyle::Wisps, 18, 1.6f);
		ADungeonFX::Ring(GetWorld(), Here - FVector(0.f, 0.f, GetHalfHeight() - 5.f), DelveElements::Color(Combo), DelveElements::SteamRadius);
		Callout(Combo, 1.3f);
		Splash(DelveElements::SteamRadius, HitDamage * DelveElements::SteamSplash, true);
		break;
	case EElementCombo::Freeze:
		ChillUntil = 0.f;
		Freeze(IsBoss() ? DelveElements::FreezeBossSeconds : DelveElements::FreezeSeconds);
		ADungeonFX::Burst(GetWorld(), Here, FVector::UpVector, DelveElements::Color(Combo), EBurstStyle::Sparks, 12);
		Callout(Combo, 1.3f);
		break;
	case EElementCombo::Conduct:
		ADungeonFX::Burst(GetWorld(), Here, FVector::UpVector, DelveElements::Color(Combo), EBurstStyle::Sparks, 14);
		Callout(Combo, 1.2f);
		break;
	case EElementCombo::Flare:
		PoisonStacks = 0;
		PoisonUntil = 0.f;
		ADungeonFX::Burst(GetWorld(), Here, FVector::UpVector, DelveElements::Color(Combo), EBurstStyle::Goo, 16, 1.4f);
		ADungeonFX::Ring(GetWorld(), Here - FVector(0.f, 0.f, GetHalfHeight() - 5.f), DelveElements::Color(Combo), DelveElements::FlareRadius);
		Callout(Combo, 1.3f);
		Splash(DelveElements::FlareRadius, FlareDamage * DelveElements::FlareSplash, false);
		break;
	case EElementCombo::Cauterise:
		BleedStacks = 0;
		BleedUntil = 0.f;
		Callout(Combo, 0.9f);
		break;
	case EElementCombo::Douse:
	{
		// Dries off. A flooded floor or a slimy body stays wet, so there it's just a sizzle on every
		// fire hit, without a callout each time.
		const bool bWasSoaked = Now < WetUntil;
		WetUntil = 0.f;
		ADungeonFX::Burst(GetWorld(), Here, FVector::UpVector, DelveElements::Color(Combo), EBurstStyle::Wisps, 8);
		if (bWasSoaked && !IsWet())
		{
			Callout(Combo, 0.9f);
		}
		else
		{
			Delve::Sfx(this, ESfx::ComboDouse, Here, 0.6f);
		}
		break;
	}
	default:
		break;
	}
}

void ADungeonEnemy::Stagger(bool bFromParry)
{
	if (bDead)
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	float Duration = bFromParry ? 2.f : 1.5f;
	if (IsBoss())
	{
		Duration *= 0.7f;
	}
	State = EEnemyState::Staggered;
	StateStart = Now;
	StateEnd = Now + Duration;
	HideTelegraph();   // interrupted: the blow never comes
	if (Def.Native == ENativeAbility::SlagShell && IsShellOn())
	{
		CrackShell(Now);   // reeling, the crust splits
	}
	StaggerMeter = 0.f;
	NextAttackTime = StateEnd + 0.3f;
	GetCharacterMovement()->StopMovementImmediately();
	if (bLatched)
	{
		LetGo(Cast<ADungeonCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)), Now, false);
	}
}

void ADungeonEnemy::Dismiss()
{
	if (!bDead)
	{
		Die(false);
	}
}

void ADungeonEnemy::Die(bool bGiveLoot)
{
	if (bDead)
	{
		return;
	}
	bDead = true;
	HideTelegraph();
	if (bLatched)
	{
		LetGo(Cast<ADungeonCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)), GetWorld()->GetTimeSeconds(), false);
	}
	if (ADungeonEnemy* Partner = ArcPartner.Get())
	{
		Partner->ArcPartner.Reset();   // the arc goes out
		ArcPartner.Reset();
	}

	if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
	{
		if (GM->ActiveBoss.Get() == this)
		{
			GM->ActiveBoss.Reset();
		}
	}

	const FVector Location = GetActorLocation();
	ADungeonRoom* OwningRoom = Room.Get();

	Delve::Sfx(this, ESfx::EnemyDeath, Location, IsBoss() ? 1.3f : 1.f);
	if (IsBoss())
	{
		Delve::Sfx(this, ESfx::Roar, Location, 1.2f);
	}

	// A last big burst and a ring on the floor.
	const float Size = FMath::Clamp(GetRadius() / 40.f, 0.8f, 3.f);
	SpawnGore(Location + FVector(0.f, 0.f, GetHalfHeight() * 0.2f), FVector::ZeroVector, IsBoss() ? 40 : 16, Size);
	ADungeonFX::Ring(GetWorld(), Location - FVector(0.f, 0.f, GetHalfHeight() - 3.f), Dungeon::Opaque(Def.Color * 0.6f), GetRadius() * 2.2f);

	// Slimes burst into smaller slimes (spawned before we're counted as dead so the room stays sealed).
	if (bGiveLoot && OwningRoom && Def.SplitCount > 0 && Def.SplitInto != INDEX_NONE)
	{
		for (int32 i = 0; i < Def.SplitCount; ++i)
		{
			const FVector Offset = FVector::ForwardVector.RotateAngleAxis(FMath::FRandRange(0.f, 360.f), FVector::UpVector) * 80.f;
			OwningRoom->SpawnMinion(EnemyCatalog::Regular(Def.SplitInto), Location + Offset, bMinion);
		}
	}

	if (bGiveLoot)
	{
		if (ADungeonCharacter* Player = Cast<ADungeonCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
		{
			Player->NotifyKill();
		}
		if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
		{
			GM->NoteKill(this);
		}
	}

	if (OwningRoom)
	{
		OwningRoom->OnEnemyKilled(this, Location, bGiveLoot);
	}

	// The body stays for a moment to fall over (it no longer blocks or fights), then goes.
	DeathTime = GetWorld()->GetTimeSeconds();
	NextDeathGore = DeathTime + 0.3f;
	const FVector LocalPush = GetActorTransform().InverseTransformVectorNoScale(LastHitDirection);
	DeathFallSign = LocalPush.X > 0.f ? -1.f : 1.f;   // falls the way the killing blow pushed it
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	VisualRoot->SetRelativeScale3D(FVector(1.f));
}

// ---------------------------------------------------------------------------------------------
// Visuals

void ADungeonEnemy::UpdateVisuals(float Now)
{
	const float Span = FMath::Max(StateEnd - StateStart, KINDA_SMALL_NUMBER);
	const float Alpha = FMath::Clamp((Now - StateStart) / Span, 0.f, 1.f);

	// Status and telegraph colours tint the whole body; a hit flashes it white.
	FLinearColor Tint = FLinearColor::White;
	float TintAlpha = 0.f;
	auto AddTint = [&](const FLinearColor& Color, float Amount)
	{
		if (Amount > TintAlpha)
		{
			Tint = Color;
			TintAlpha = Amount;
		}
	};
	if (Now < BurnUntil)  AddTint(FLinearColor(1.f, 0.45f, 0.05f), 0.3f + 0.15f * FMath::Sin(Now * 20.f));
	if (Now < ChillUntil) AddTint(FLinearColor(0.6f, 0.85f, 1.f), 0.45f);
	if (IsFrozen())       AddTint(FLinearColor(0.85f, 0.95f, 1.f), 0.7f);
	if (Now < PoisonUntil && PoisonStacks > 0) AddTint(FLinearColor(0.35f, 0.9f, 0.15f), 0.3f);
	if (Now < BleedUntil && BleedStacks > 0)   AddTint(FLinearColor(0.8f, 0.02f, 0.02f), 0.3f);
	if (Def.Native == ENativeAbility::PrismWard)
	{
		// The ward's tell: the crystal brightens and pulses; while it's up it stays lit.
		const DelveNatives::EWardPhase Ward = WardPhase(Now);
		if (Ward == DelveNatives::EWardPhase::Tell) AddTint(FLinearColor(0.95f, 0.9f, 1.f), 0.35f + 0.3f * FMath::Abs(FMath::Sin(Now * 14.f)));
		if (IsWardUp())                            AddTint(Def.Accent, 0.3f);
	}
	if (Def.Native == ENativeAbility::ArcLink && ArcPartner.IsValid())
	{
		AddTint(Def.Accent, 0.12f + 0.08f * FMath::Abs(FMath::Sin(Now * 23.f)));   // charged
	}
	if (Def.Native == ENativeAbility::Latch && bLatched)
	{
		AddTint(FLinearColor(0.9f, 0.1f, 0.08f), 0.25f + 0.2f * FMath::Abs(FMath::Sin(Now * 6.f)));   // swelling as it drinks
	}

	float WeaponPitch = 20.f;
	switch (State)
	{
	case EEnemyState::Windup:
		// The tell: glow and raise the weapon as the strike approaches.
		AddTint(TelegraphColor, Alpha * 0.85f);
		WeaponPitch = FMath::Lerp(20.f, 130.f, EnemyEaseOut(Alpha));
		break;
	case EEnemyState::Active:
		AddTint(TelegraphColor, 0.45f);
		WeaponPitch = -30.f;
		break;
	case EEnemyState::Recover:
		WeaponPitch = FMath::Lerp(-40.f, 20.f, Alpha);
		break;
	case EEnemyState::Staggered:
		AddTint(StaggerColor, 0.75f);
		WeaponPitch = -60.f;
		break;
	default:
		break;
	}
	if (Now < FlashUntil)
	{
		Tint = FLinearColor::White;
		TintAlpha = 0.9f;
	}
	Rig.TintAll(Tint, TintAlpha);

	// Hit reaction: a quick squash, a shove away from the blow, and a flinch that springs back.
	const float SinceHit = Now - LastHitTime;
	const float Punch = SinceHit < 0.35f ? FMath::Exp(-SinceHit * 14.f) * FMath::Cos(SinceHit * 30.f) : 0.f;
	const float Flinch = SinceHit < 0.8f ? FMath::Exp(-SinceHit * 8.f) * FMath::Sin(SinceHit * 15.f) : 0.f;
	const FVector LocalDir = GetActorTransform().InverseTransformVectorNoScale(LastHitDirection);
	FVector RootOffset = LocalDir * 14.f * Punch;

	// Body language: gather on the windup, lunge into the strike, settle back after it.
	static const FName LegLSlot(TEXT("LegL"));
	const bool bBiped = Rig.IndexOf(LegLSlot) != INDEX_NONE;
	const bool bHovers = Def.Shape == EBodyShape::Flyer || Def.Shape == EBodyShape::Wisp;
	const float Lean = bBiped ? 1.f : (Def.Shape == EBodyShape::Blob ? 0.f : 0.5f);
	const float Speed2D = static_cast<float>(GetVelocity().Size2D());
	const float Stride = FMath::Clamp(Speed2D / FMath::Max(Def.Speed, 100.f), 0.f, 1.f);
	float LeanPitch = 0.f;
	float LeanRoll = 0.f;
	float Squat = 0.f;      // positive crouches down and out, negative stretches up
	switch (State)
	{
	case EEnemyState::Windup:
		LeanPitch = 11.f * EnemyEaseOut(Alpha);
		Squat = 0.08f * EnemyEaseOut(Alpha);
		break;
	case EEnemyState::Active:
	{
		const float T = Now - StateStart;
		LeanPitch = -12.f;
		Squat = -0.09f * FMath::Exp(-T * 8.f);
		break;
	}
	case EEnemyState::Recover:
		if (StateStart - LastStrikeTime < 4.f)
		{
			// Back from the lunge with a little overshoot.
			const float X = Alpha - 1.f;
			const float Settle = 1.f + X * X * (2.2f * X + 1.2f);
			LeanPitch = FMath::Lerp(-12.f, 0.f, Settle);
		}
		break;
	case EEnemyState::Staggered:
		LeanPitch = 12.f + FMath::Sin(Now * 7.f + Phase) * 4.f;
		LeanRoll = FMath::Sin(Now * 5.f + Phase) * 9.f;
		break;
	default:
		break;
	}
	LeanPitch = LeanPitch * Lean - static_cast<float>(LocalDir.X) * 14.f * Flinch;
	LeanRoll = LeanRoll * Lean + static_cast<float>(LocalDir.Y) * 12.f * Flinch;
	if (bBiped)
	{
		// A waddle while walking and a slow sway at rest; the body dips each step.
		LeanRoll += FMath::Sin(WalkPhase) * 3.f * Stride + FMath::Sin(Now * 1.3f + Phase) * 1.5f * (1.f - Stride);
		RootOffset.Z -= FMath::Abs(FMath::Sin(WalkPhase)) * GetHalfHeight() * 0.05f * Stride;
	}

	// Flyers and wisps hover (and so pivot about their middle); everything else leans from the feet.
	const FRotator LeanRot(LeanPitch, 0.f, LeanRoll);
	if (Def.Shape == EBodyShape::Flyer)
	{
		RootOffset.Z += FMath::Sin(Now * 5.f + Phase) * 12.f;
	}
	else if (Def.Shape == EBodyShape::Wisp)
	{
		RootOffset.Z += FMath::Sin(Now * 3.f + Phase) * 15.f;
	}
	if (!bHovers)
	{
		const FVector Feet(0.f, 0.f, -GetHalfHeight());
		RootOffset += Feet - LeanRot.RotateVector(Feet);
	}
	// Squash and stretch about the feet so the body stays on the floor.
	const float ScaleZ = 1.f - 0.2f * Punch - Squat;
	const float ScaleXY = 1.f + 0.16f * Punch + Squat * 0.6f;
	if (!bHovers)
	{
		RootOffset.Z -= GetHalfHeight() * (1.f - ScaleZ);
	}
	if (Def.Native == ENativeAbility::Ambush)
	{
		// Buried with only the ice on its back above the floor; it bursts up when it wakes.
		const float Rise = bBuried ? 0.f : EnemyEaseOut(FMath::Clamp((Now - WokeAt) / 0.35f, 0.f, 1.f));
		RootOffset.Z -= (1.f - Rise) * GetHalfHeight() * 2.f * DelveNatives::AmbushSink;
	}
	VisualRoot->SetRelativeScale3D(FVector(ScaleXY, ScaleXY, ScaleZ));
	VisualRoot->SetRelativeRotation(LeanRot);
	VisualRoot->SetRelativeLocation(RootOffset);

	AnimateRig(Now, WeaponPitch, Alpha);
}

void ADungeonEnemy::AnimateRig(float Now, float WeaponPitch, float Alpha)
{
	const float Speed2D = static_cast<float>(GetVelocity().Size2D());
	const float Stride = FMath::Clamp(Speed2D / FMath::Max(Def.Speed, 100.f), 0.f, 1.f);
	WalkPhase += (GetWorld()->GetDeltaSeconds() + SkippedAnimTime) * (4.f + Speed2D * 0.03f);   // includes frames skipped far away
	const float Swing = FMath::Sin(WalkPhase) * 28.f * Stride;
	const bool bWindup = State == EEnemyState::Windup;
	const bool bStrike = State == EEnemyState::Active;

	auto Rotate = [this](const FName& Slot, const FRotator& Rotation)
	{
		if (USceneComponent* Pivot = Rig.Find(Slot))
		{
			Pivot->SetRelativeRotation(Rotation);
		}
	};
	// Names made once, not looked up in the name table every frame for every monster.
	static const FName LegL(TEXT("LegL")), LegR(TEXT("LegR")), WingL(TEXT("WingL")), WingR(TEXT("WingR")), Tail(TEXT("Tail")),
		LidSlot(TEXT("Lid")), Head(TEXT("Head")), Head2(TEXT("Head2")), BodySlot(TEXT("Body")), ArmR(TEXT("ArmR")), ArmL(TEXT("ArmL"));

	// Legs: bipeds alternate left and right; four-legged beasts trot diagonally; spiders ripple.
	Rotate(LegL, FRotator(Swing, 0.f, 0.f));
	Rotate(LegR, FRotator(-Swing, 0.f, 0.f));
	static const FName LegNames[8] = { FName(TEXT("Leg0")), FName(TEXT("Leg1")), FName(TEXT("Leg2")), FName(TEXT("Leg3")),
		FName(TEXT("Leg4")), FName(TEXT("Leg5")), FName(TEXT("Leg6")), FName(TEXT("Leg7")) };
	for (int32 i = 0; i < 8; ++i)
	{
		const bool bSpider = ModelId == EDelveModel::Spider;
		const float Sign = bSpider ? ((i / 2 + i) % 2 == 0 ? 1.f : -1.f) : ((i == 0 || i == 3) ? 1.f : -1.f);
		const float Amount = bSpider ? FMath::Max(Stride, 0.25f) * 14.f : 28.f * Stride;
		Rotate(LegNames[i], bSpider ? FRotator(0.f, Sign * FMath::Sin(WalkPhase * 1.6f) * Amount, 0.f) : FRotator(Sign * FMath::Sin(WalkPhase) * Amount, 0.f, 0.f));
	}

	// Wings flap, tails sway, mimic lids chomp, heads bob.
	const float Flap = FMath::Sin(Now * (ModelId == EDelveModel::Moth ? 7.f : 16.f) + Phase) * 35.f;
	Rotate(WingL, FRotator(0.f, 0.f, -Flap));
	Rotate(WingR, FRotator(0.f, 0.f, Flap));
	Rotate(Tail, FRotator(0.f, FMath::Sin(Now * 3.f + Phase) * 22.f, 0.f));
	float Lid = 6.f + 4.f * FMath::Sin(Now * 1.3f);
	if (Stride > 0.1f) Lid = 14.f + 14.f * FMath::Sin(WalkPhase * 1.5f);
	if (bWindup)       Lid = FMath::Lerp(Lid, 55.f, Alpha);
	if (bStrike)       Lid = 0.f;
	Rotate(LidSlot, FRotator(Lid, 0.f, 0.f));
	const float Nod = FMath::Sin(Now * 2.f + Phase) * 4.f + (bWindup ? -10.f * Alpha : 0.f);
	Rotate(Head, FRotator(Nod, 0.f, 0.f));
	Rotate(Head2, FRotator(-Nod, FMath::Sin(Now * 1.5f) * 10.f, 0.f));

	// Slimes wobble.
	if (Def.Shape == EBodyShape::Blob)
	{
		if (USceneComponent* Body = Rig.Find(BodySlot))
		{
			const float Squash = 1.f + 0.07f * FMath::Sin(Now * 6.f + Phase) + (bWindup ? -0.15f * Alpha : 0.f);
			Body->SetRelativeScale3D(FVector(1.f / Squash, 1.f / Squash, Squash));
		}
	}

	// Arms. Armed monsters raise the weapon arm with the attack and the weapon sits in that hand.
	const bool bZombie = ModelId == EDelveModel::Zombie;
	float RightPitch = bZombie ? 80.f + Swing * 0.2f : -Swing * 0.8f;
	float LeftPitch = bZombie ? 85.f - Swing * 0.2f : Swing * 0.8f;
	if (Def.bHasWeapon)
	{
		const bool bBow = Def.WeaponScale.Z > Def.WeaponScale.X;
		RightPitch = bBow ? 85.f : FMath::Clamp(40.f + (WeaponPitch - 20.f), 0.f, 165.f);
	}
	else if (bWindup || bStrike)
	{
		// Claws and fists come up for the strike, then slam down.
		const float Raise = bWindup ? FMath::Lerp(0.f, 120.f, EnemyEaseOut(Alpha)) : 20.f;
		RightPitch = FMath::Max(RightPitch, Raise);
		LeftPitch = FMath::Max(LeftPitch, Raise);
	}
	Rotate(ArmR, FRotator(RightPitch, 0.f, 0.f));
	Rotate(ArmL, FRotator(LeftPitch, 0.f, 0.f));

	if (WeaponRig.IsBuilt())
	{
		const bool bBow = Def.WeaponScale.Z > Def.WeaponScale.X;
		const int32 ArmIndex = Rig.IndexOf(ArmR);
		FVector Hand(0.f, GetRadius(), GetHalfHeight() * 0.3f);
		if (ArmIndex != INDEX_NONE)
		{
			// Hands sit about 46 cm down the arm at the adventurer's scale.
			Hand = Rig.RestLocations[ArmIndex] + FRotator(RightPitch, 0.f, 0.f).RotateVector(DelveModels::HandOffset * ModelScale);
		}
		WeaponPivot->SetRelativeLocation(Hand);
		WeaponPivot->SetRelativeRotation(FRotator(bBow ? 0.f : WeaponPitch, 0.f, 0.f));
	}
}

void ADungeonEnemy::UpdateDeath(float Now)
{
	const float T = Now - DeathTime;
	const float H = GetHalfHeight();
	const float R = GetRadius();
	const bool bBoss = IsBoss();
	const float Total = bBoss ? 2.6f : 1.5f;
	if (T >= Total)
	{
		Destroy();
		return;
	}

	FRotator Rot = FRotator::ZeroRotator;
	FVector Offset = FVector::ZeroVector;
	FVector Scale(1.f);
	auto Clamp01 = [](float X) { return FMath::Clamp(X, 0.f, 1.f); };

	if (Def.Shape == EBodyShape::Blob)
	{
		// Splat: flattens and spreads into a puddle.
		const float A = EnemyEaseOut(Clamp01(T / 0.3f));
		Scale = FVector(1.f + 0.7f * A, 1.f + 0.7f * A, 1.f - 0.85f * A);
		Offset.Z = -H * (1.f - Scale.Z);
	}
	else if (Def.Shape == EBodyShape::Wisp)
	{
		// Unravels upward.
		Offset.Z = 140.f * T;
		Scale = FVector(FMath::Max(0.05f, 1.f - T / Total));
		Rot.Yaw = 360.f * T;
	}
	else if (Def.Shape == EBodyShape::Flyer)
	{
		// Drops out of the air and tips onto its side.
		const float Fall = FMath::Square(Clamp01(T / 0.45f));
		Offset.Z = -(H - R * 0.4f) * Fall;
		Rot.Roll = DeathFallSign * 100.f * Fall;
	}
	else
	{
		// Bosses shudder before they go down; everything else buckles and topples.
		const float Shudder = bBoss ? Clamp01(1.f - T / 1.0f) : 0.f;
		const float FallStart = bBoss ? 0.9f : 0.15f;
		const float Buckle = Clamp01((T - (FallStart - 0.15f)) / 0.25f);
		const float FallRaw = Clamp01((T - FallStart) / (bBoss ? 0.7f : 0.5f));
		const float Fall = FallRaw * FallRaw;
		const float BounceT = T - FallStart - (bBoss ? 0.7f : 0.5f);
		const float Bounce = BounceT > 0.f ? FMath::Sin(FMath::Min(BounceT / 0.35f, 1.f) * PI) * FMath::Exp(-BounceT * 3.f) * 6.f : 0.f;
		Rot.Pitch = DeathFallSign * (84.f * Fall - Bounce);
		Rot.Roll = DeathFallSign * 8.f * Fall;
		const FVector Feet(0.f, 0.f, -H);
		Offset = Feet - Rot.RotateVector(Feet);
		Offset.Z += R * 0.45f * Fall - H * 0.08f * Buckle * (1.f - Fall);
		if (Shudder > 0.f)
		{
			Offset += FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), 0.f) * 5.f * Shudder;
			if (Now >= NextDeathGore)
			{
				NextDeathGore = Now + 0.22f;
				SpawnGore(GetActorLocation() + FVector(FMath::FRandRange(-R, R), FMath::FRandRange(-R, R), FMath::FRandRange(0.f, H)), FVector::ZeroVector, 8, FMath::Clamp(R / 45.f, 0.8f, 2.2f));
			}
		}
	}

	// Limbs go slack.
	for (const TCHAR* Slot : { TEXT("ArmL"), TEXT("ArmR") })
	{
		if (USceneComponent* Arm = Rig.Find(Slot))
		{
			Arm->SetRelativeRotation(FMath::Lerp(Arm->GetRelativeRotation(), FRotator(DeathFallSign > 0.f ? 178.f : 20.f, 0.f, 0.f), 0.12f));
		}
	}

	// The last half second: sink through the floor and shrink away.
	const float Fade = Clamp01((Total - T) / 0.5f);
	Offset.Z -= (1.f - Fade) * H * 0.7f;
	Scale *= FMath::Lerp(0.35f, 1.f, Fade);

	VisualRoot->SetRelativeRotation(Rot);
	VisualRoot->SetRelativeLocation(Offset);
	VisualRoot->SetRelativeScale3D(Scale);
	Rig.TintAll(FLinearColor(0.12f, 0.12f, 0.12f), 0.45f * Clamp01(T / 0.6f));
}

void ADungeonEnemy::SpawnGore(const FVector& Where, const FVector& Direction, int32 Count, float Size) const
{
	// What comes out depends on what the monster is made of.
	EBurstStyle Style = EBurstStyle::Blood;
	FLinearColor Color(0.5f, 0.03f, 0.03f);
	switch (ModelId)
	{
	case EDelveModel::Skeleton:  Style = EBurstStyle::Chips; Color = Def.Color; break;
	case EDelveModel::Golem:     Style = EBurstStyle::Chips; Color = Def.Color; break;
	case EDelveModel::Mimic:     Style = EBurstStyle::Chips; Color = FLinearColor(0.42f, 0.26f, 0.14f); break;
	case EDelveModel::Knight:    Style = EBurstStyle::Sparks; Color = FLinearColor(1.f, 0.75f, 0.3f); break;
	case EDelveModel::Slime:     Style = EBurstStyle::Goo; Color = Def.Color; break;
	case EDelveModel::Wraith:    Style = EBurstStyle::Wisps; Color = Dungeon::Opaque(FMath::Lerp(Def.Color, FLinearColor::White, 0.4f)); break;
	case EDelveModel::Mushroom:  Style = EBurstStyle::Wisps; Color = Def.Accent; break;
	case EDelveModel::Zombie:    Color = FLinearColor(0.25f, 0.3f, 0.08f); break;
	case EDelveModel::Spider:    Color = FLinearColor(0.35f, 0.6f, 0.15f); break;
	default: break;
	}
	ADungeonFX::Burst(GetWorld(), Where, Direction, Color, Style, Count, Size);
}


// ---------------------------------------------------------------------------------------------
// Native abilities (rules in DelveNatives)

DelveNatives::EWardPhase ADungeonEnemy::WardPhase(float Now) const
{
	if (Def.Native != ENativeAbility::PrismWard || bDead || State == EEnemyState::Staggered || IsFrozen())
	{
		return DelveNatives::EWardPhase::Down;   // a stagger or a freeze breaks the ward
	}
	return DelveNatives::WardPhaseAt(Now - WardClockStart);
}

bool ADungeonEnemy::IsWardUp() const
{
	return WardPhase(GetWorld()->GetTimeSeconds()) == DelveNatives::EWardPhase::Up;
}

bool ADungeonEnemy::IsShellOn() const
{
	return Def.Native == ENativeAbility::SlagShell && GetWorld()->GetTimeSeconds() >= ShellBackAt;
}

void ADungeonEnemy::UpdateNative(float Now)
{
	static const FName ShellSlot(TEXT("Shell")), WardSlot(TEXT("Ward"));
	if (Def.Native == ENativeAbility::SlagShell)
	{
		const bool bOn = IsShellOn();
		if (bOn != bShellShown)
		{
			bShellShown = bOn;
			if (USceneComponent* Shell = Rig.Find(ShellSlot))
			{
				Shell->SetVisibility(bOn, true);
			}
			if (bOn)
			{
				Delve::Sfx(this, ESfx::StoneGrind, GetActorLocation(), 0.7f);   // the crust sets again
			}
		}
	}
	else if (Def.Native == ENativeAbility::PrismWard)
	{
		const DelveNatives::EWardPhase WardNow = WardPhase(Now);
		const bool bUp = WardNow == DelveNatives::EWardPhase::Up;
		if (WardNow != LastWardPhase)
		{
			if (WardNow == DelveNatives::EWardPhase::Tell)
			{
				Delve::Sfx(this, ESfx::WindupCast, GetActorLocation(), 0.9f);
			}
			else if (bUp)
			{
				Delve::Sfx(this, ESfx::RuneTone, GetActorLocation(), 1.f);
				ADungeonFX::Burst(GetWorld(), GetActorLocation(), FVector::UpVector, Def.Accent, EBurstStyle::Sparks, 10, 0.8f);
			}
			else if (LastWardPhase == DelveNatives::EWardPhase::Up && State == EEnemyState::Staggered)
			{
				Delve::Sfx(this, ESfx::PotShatter, GetActorLocation(), 0.9f);   // knocked down mid-ward
			}
			LastWardPhase = WardNow;
		}
		if (USceneComponent* Ward = Rig.Find(WardSlot))
		{
			if (bUp != bWardShown)
			{
				bWardShown = bUp;
				Ward->SetVisibility(bUp, true);
			}
			if (bUp)
			{
				Ward->SetRelativeRotation(FRotator(0.f, FMath::Fmod(Now * 50.f, 360.f), 0.f));
			}
		}
	}
}

void ADungeonEnemy::CrackShell(float Now)
{
	ShellBackAt = Now + DelveNatives::ShellRegrowSeconds;
	const FVector Back = GetActorLocation() + FVector(0.f, 0.f, GetHalfHeight() * 0.4f);
	ADungeonFX::Burst(GetWorld(), Back, FVector::UpVector, FLinearColor(0.28f, 0.26f, 0.24f), EBurstStyle::Chips, 12, 1.1f);
	ADungeonFX::Burst(GetWorld(), Back, FVector::UpVector, Def.Accent, EBurstStyle::Sparks, 10, 0.9f);
	Delve::Sfx(this, ESfx::WallCrumble, Back, 0.8f);
	UpdateNative(Now);
}

void ADungeonEnemy::WakeFromAmbush(float Now, float SurfaceDistance)
{
	if (!bBuried)
	{
		return;
	}
	bBuried = false;
	WokeAt = Now;
	const FVector Feet = GetActorLocation() - FVector(0.f, 0.f, GetHalfHeight() * 0.8f);
	ADungeonFX::Burst(GetWorld(), Feet, FVector::UpVector, Def.Accent, EBurstStyle::Chips, 14, 1.f);
	Delve::Sfx(this, ESfx::ComboShatter, Feet, 0.9f);
	Delve::Sfx(this, GetVoice(), GetActorLocation(), 1.f);
	State = EEnemyState::Chase;
	NextAttackTime = Now;
	// Out of the ice with a leap, if the player is in reach of one.
	for (int32 i = 0; i < Def.Attacks.Num() && SurfaceDistance >= 0.f; ++i)
	{
		const FEnemyAttack& A = Def.Attacks[i];
		if (A.Kind == EAttackKind::Leap && SurfaceDistance >= A.MinRange && SurfaceDistance <= A.MaxRange)
		{
			BeginAttack(i, Now);
			break;
		}
	}
}

void ADungeonEnemy::ReflectShards(const FVector& Towards, float Now)
{
	if (Now < NextReflectTime)
	{
		return;
	}
	NextReflectTime = Now + DelveNatives::ReflectCooldown;
	const FVector Dir = (Towards - GetActorLocation()).GetSafeNormal2D();
	const FVector Aim = Dir.IsNearlyZero() ? GetActorForwardVector() : Dir;
	Delve::Sfx(this, ESfx::Glint, GetActorLocation(), 1.f);
	Delve::Sfx(this, ESfx::ProjectileFire, GetActorLocation(), 0.9f);
	for (int32 i = 0; i < DelveNatives::ReflectShards; ++i)
	{
		const float Angle = (i - (DelveNatives::ReflectShards - 1) * 0.5f) * DelveNatives::ReflectSpread;
		SpawnShot(Aim.RotateAngleAxis(Angle, FVector::UpVector), DelveNatives::ReflectSpeed, AttackDamage(DelveNatives::ReflectDamageMult), Def.Accent, false, EElement::None);
	}
}

int32 ADungeonEnemy::CountOthersAwake() const
{
	int32 Awake = 0;
	for (TActorIterator<ADungeonEnemy> It(GetWorld()); It; ++It)
	{
		const ADungeonEnemy* Other = *It;
		if (Other && Other != this && !Other->IsDying() && !Other->IsBuried() && Other->Room == Room)
		{
			++Awake;
		}
	}
	return Awake;
}

void ADungeonEnemy::UpdateArc(ADungeonCharacter* Player, float Now)
{
	ADungeonEnemy* Partner = ArcPartner.Get();
	if (Partner && (Partner->IsDying() || Partner->ArcPartner.Get() != this))
	{
		ArcPartner.Reset();
		Partner = nullptr;
	}
	// No partner: pair up every free sentry in the room, closest pairs first (all at once, so both ends agree).
	if (!Partner && Now >= NextArcPairing)
	{
		NextArcPairing = Now + 0.5f;
		TArray<ADungeonEnemy*> Free;
		TArray<FVector> Where;
		for (TActorIterator<ADungeonEnemy> It(GetWorld()); It; ++It)
		{
			ADungeonEnemy* Other = *It;
			if (Other && !Other->IsDying() && Other->Def.Native == ENativeAbility::ArcLink && Other->Room == Room && !Other->ArcPartner.IsValid())
			{
				Free.Add(Other);
				Where.Add(Other->GetActorLocation());
			}
		}
		const TArray<int32> Pairs = DelveNatives::PairUp(Where);
		for (int32 i = 0; i < Free.Num(); ++i)
		{
			if (Pairs[i] != INDEX_NONE)
			{
				Free[i]->ArcPartner = Free[Pairs[i]];
			}
		}
		Partner = ArcPartner.Get();
		if (Partner)
		{
			Delve::Sfx(this, ESfx::ComboConduct, GetActorLocation(), 0.6f);
		}
	}
	// One end of each pair (the lower address) draws the arc and does the shocking.
	if (!Partner || Partner < this)
	{
		return;
	}
	const FVector A = GetActorLocation() + FVector(0.f, 0.f, GetHalfHeight() * 0.5f);
	const FVector B = Partner->GetActorLocation() + FVector(0.f, 0.f, Partner->GetHalfHeight() * 0.5f);
	if (!DelveNatives::ArcHolds(A, B) || IsFrozen() || Partner->IsFrozen())
	{
		return;   // stretched too far, or one end frozen: the arc drops until they close up again
	}
	if (Now >= NextArcDraw)
	{
		NextArcDraw = Now + 0.07f;
		FVector Prev = A;
		const int32 Segments = 7;
		for (int32 k = 1; k <= Segments; ++k)
		{
			const float T = static_cast<float>(k) / Segments;
			FVector Next = FMath::Lerp(A, B, T);
			if (k < Segments)
			{
				Next += FVector(FMath::FRandRange(-18.f, 18.f), FMath::FRandRange(-18.f, 18.f), FMath::FRandRange(-22.f, 22.f));
			}
			ADungeonFX::Streak(GetWorld(), Prev, Next, FLinearColor(0.75f, 0.9f, 1.f), 3.5f, 0.1f);
			Prev = Next;
		}
	}
	if (Player && Now >= NextArcShock && CanReachByHeight(Player) && DelveNatives::TouchesArc(Player->GetActorLocation(), PlayerRadius, A, B))
	{
		NextArcShock = Now + DelveNatives::ArcShockCooldown;
		const FVector P = Player->GetActorLocation();
		const FVector AB = B - A;
		const float T = FMath::Clamp(static_cast<float>(FVector::DotProduct(P - A, AB) / FMath::Max(AB.SizeSquared(), 1.0)), 0.f, 1.f);
		const FVector OnArc = A + AB * T;
		if (Player->ReceiveAttack(AttackDamage(DelveNatives::ArcDamageMult), this, OnArc, EElement::Lightning))
		{
			Delve::Sfx(this, ESfx::ComboConduct, OnArc, 1.f);
			ADungeonFX::Burst(GetWorld(), OnArc, FVector::UpVector, FLinearColor(0.75f, 0.9f, 1.f), EBurstStyle::Sparks, 10, 0.9f);
		}
	}
}

void ADungeonEnemy::UpdateGloam(float Now)
{
	if (Now >= NextLightCheck)
	{
		NextLightCheck = Now + 0.2f;
		TArray<FVector> Lights;
		if (ADungeonRoom* Home = Room.Get())
		{
			for (const FVector& Flame : Home->GetFlameSpots())
			{
				Lights.Add(Home->GetActorLocation() + Flame);   // torches, braziers and candles, not the dim fill
			}
		}
		bSolid = DelveNatives::IsSolid(DelveNatives::IsLit(GetActorLocation(), Lights), Now < BurnUntil);
	}
	else if (Now < BurnUntil)
	{
		bSolid = true;   // set alight: solid at once
	}
	if (bSolid != bSolidShown)
	{
		// In the dark only its head is there (a dark skull and two pale eyes); in the light, all of it.
		bSolidShown = bSolid;
		// Each piece's mesh hangs off its own pivot, so hiding a mesh (without its children) leaves the rest.
		static const FName HeadSlot(TEXT("Head"));
		const USceneComponent* Head = Rig.Find(HeadSlot);
		for (UProceduralMeshComponent* Mesh : Rig.Meshes)
		{
			if (Mesh && (!Head || Mesh->GetAttachParent() != Head))
			{
				Mesh->SetVisibility(bSolid, false);
			}
		}
		Delve::Sfx(this, bSolid ? ESfx::Hiss : ESfx::Groan, GetActorLocation(), 0.5f);
	}
}

bool ADungeonEnemy::CheckWatched(const ADungeonCharacter* Player) const
{
	FVector Eye, Forward;
	Player->GetView(Eye, Forward);
	return DelveNatives::IsWatched(Eye, Forward, GetActorLocation(), Player->GetLockTarget() == this);
}

void ADungeonEnemy::TryLatch(ADungeonCharacter* Player, float Now)
{
	if (bLatched || bDead || !Player || !DelveNatives::CanLatch(Player->HasLeech(), Player->IsRolling()))
	{
		return;
	}
	bLatched = true;
	LatchedAt = Now;
	Player->SetLeech(this);
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetCharacterMovement()->StopMovementImmediately();
	HideTelegraph();
	Player->AddMessage(TEXT("A leech is drinking your blood! Roll to throw it off."), FLinearColor(0.95f, 0.3f, 0.25f));
	Delve::Sfx(this, ESfx::Squelch, GetActorLocation(), 1.f);
}

void ADungeonEnemy::UpdateLatch(ADungeonCharacter* Player, float DeltaSeconds, float Now)
{
	const bool bPlayerGone = !Player || Player->IsDead() || Player->IsInTown();
	if (DelveNatives::ShouldLetGo(!bPlayerGone && Player->IsRolling(), Now - LatchedAt, State == EEnemyState::Staggered || IsFrozen(), bPlayerGone))
	{
		LetGo(bPlayerGone ? nullptr : Player, Now, !bPlayerGone && Player->IsRolling());
		return;
	}
	// Clinging to the player's back, drinking.
	const FVector Back = Player->GetActorLocation() - Player->GetActorForwardVector() * (PlayerRadius + GetRadius() * 0.6f) + FVector(0.f, 0.f, 25.f);
	SetActorLocation(Back, false, nullptr, ETeleportType::TeleportPhysics);
	SetActorRotation(Player->GetActorRotation());
	const float Drunk = Player->ApplyDrain(DelveNatives::LatchDrain(AttackDamage(1.f), DeltaSeconds), this);
	Health = FMath::Min(MaxHealth, Health + Drunk * DelveNatives::LatchHealShare);
}

void ADungeonEnemy::LetGo(ADungeonCharacter* Player, float Now, bool bThrown)
{
	if (!bLatched)
	{
		return;
	}
	bLatched = false;
	if (Player && Player->GetLeech() == this)
	{
		Player->SetLeech(nullptr);
	}
	if (!bDead)
	{
		GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		FVector Land = GetActorLocation();
		if (Player)
		{
			Land = Player->GetActorLocation() - Player->GetActorForwardVector() * DelveNatives::ThrownOffDistance;
		}
		if (ADungeonRoom* Home = Room.Get())
		{
			Land = Home->NearestStandable(Land, GetRadius());
		}
		Land.Z = (Room.IsValid() ? Room->GetActorLocation().Z : Land.Z) + GetHalfHeight() + 5.f;
		SetActorLocation(Land, false, nullptr, ETeleportType::TeleportPhysics);
		if (bThrown)
		{
			State = EEnemyState::Staggered;
			StateStart = Now;
			StateEnd = Now + DelveNatives::ThrownOffStagger;
			NextAttackTime = StateEnd + 0.4f;
			Delve::Sfx(this, ESfx::Squelch, Land, 0.9f);
			ADungeonFX::Burst(GetWorld(), Land, FVector::UpVector, Def.Accent, EBurstStyle::Blood, 8, 0.8f);
		}
	}
}

void ADungeonEnemy::UpdateEcho(ADungeonCharacter* Player, float Now)
{
	if (Now >= NextEchoSample)
	{
		NextEchoSample = Now + DelveNatives::EchoSampleEvery;
		DelveNatives::RecordPosition(EchoRing, EchoNext, EchoCount, Player->GetActorLocation());
	}
	if (BlinkAt >= 0.f && Now >= BlinkAt && !bDead)
	{
		BlinkAt = -1.f;
		const FVector From = GetActorLocation();
		ADungeonFX::Burst(GetWorld(), From, FVector::UpVector, Def.Accent, EBurstStyle::Wisps, 12, 1.f);
		SetActorLocation(BlinkTo, false, nullptr, ETeleportType::TeleportPhysics);
		ADungeonFX::Burst(GetWorld(), BlinkTo, FVector::UpVector, Def.Accent, EBurstStyle::Wisps, 12, 1.f);
		Delve::Sfx(this, ESfx::Portal, BlinkTo, 0.6f);
		HideTelegraph();
		State = EEnemyState::Recover;   // a breath to get its bearings
		StateStart = Now;
		StateEnd = Now + 0.35f;
		PathPoints.Reset();
	}
}

void ADungeonEnemy::PrewarmModel(const FEnemyDef& Def)
{
	const int32 Id = DelveModels::EnemyModel(Def);
	const DelveModels::FModelData& Model = DelveModels::GetModel(Id);
	for (const float Size : { 1.f, 1.25f })
	{
		const float R = Def.Radius * Size;
		const float H = FMath::Max(Def.HalfHeight * Size, R);
		DelveModels::Prewarm(Id, FVector(R / FMath::Max(Model.RefRadius, 1.f), R / FMath::Max(Model.RefRadius, 1.f), H / FMath::Max(Model.RefHalfHeight, 1.f)));
	}
}
