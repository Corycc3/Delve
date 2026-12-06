// The player character: attacking, rolling, taking hits, elements, draughts and death.
#include "DungeonCharacter.h"
#include "DungeonCharacterShared.h"
#include "DelveTrade.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/CameraComponent.h"
#include "DungeonRoom.h"
#include "DungeonDoor.h"
#include "DungeonEnemy.h"
#include "DungeonGameMode.h"
#include "DungeonGenerator.h"
#include "DungeonInteractable.h"
#include "DungeonBreakable.h"
#include "DungeonFX.h"
#include "DelveAudio.h"
#include "Kismet/KismetSystemLibrary.h"
#include "DungeonPickup.h"
#include "EnemyCatalog.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputCoreTypes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RotationMatrix.h"
#include "UObject/ConstructorHelpers.h"
#include "Components/SceneComponent.h"

namespace
{
	/** "a Bone Warden" style name for whatever hurt you (projectiles are owned by their shooter). */
	FString DescribeAttacker(const AActor* Attacker)
	{
		if (const ADungeonEnemy* Enemy = Cast<ADungeonEnemy>(Attacker))
		{
			return Enemy->IsBoss() ? Enemy->GetDisplayName() : TEXT("a ") + Enemy->GetDisplayName();
		}
		return TEXT("an unseen foe");
	}
}

// ---------------------------------------------------------------------------------------------
// Offence

void ADungeonCharacter::StartAttack(bool bHeavy, float Now)
{
	if (bAttacking || bRolling || bStaggered || bDead || Now < SwapUntil)
	{
		return;
	}
	const FMoveSet& Set = GetMoveSet();
	const int32 ComboLength = FMath::Max(Set.Light.Num(), 1);
	if (!bHeavy && (Now - LastAttackEnd > 0.5f || ComboIndex >= ComboLength))
	{
		ComboIndex = 0; // combo resets if you pause
	}

	// The weapon's own move, shaped by its handling.
	const FWeaponMove& Base = bHeavy || Set.Light.Num() == 0 ? Set.Heavy : Set.Light[ComboIndex];
	const FMeleeAttackSpec Spec = DelveMoves::Scaled(Base, Stats.Weapon, Stats.AttackSpeedMult, Stats.StaggerMult);

	if (!SpendStamina(Spec.StaminaCost, Now))
	{
		return;
	}

	ActiveSpec = Spec;
	bHeavyAttack = bHeavy;
	bAttacking = true;
	if (Spec.Lunge >= 200.f)
	{
		Delve::Sfx(this, ESfx::SwingRush, GetActorLocation());   // dashes and charges
	}
	bBlocking = false;
	AttackStart = Now;
	HitThisSwing.Reset();
	ActiveHitWindow = INDEX_NONE;
	bImpactShown = false;
	ComboIndex = bHeavy ? 0 : (ComboIndex + 1) % ComboLength;

	// Swings snap toward the locked foe, or else toward where the camera is looking.
	const ADungeonEnemy* Locked = GetLockTarget();
	const FVector ToLocked = Locked ? (Locked->GetActorLocation() - GetActorLocation()).GetSafeNormal2D() : FVector::ZeroVector;
	if (!ToLocked.IsNearlyZero())
	{
		SetActorRotation(FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(ToLocked.Y), static_cast<float>(ToLocked.X))), 0.f));
	}
	else if (const AController* C = GetController())
	{
		SetActorRotation(FRotator(0.f, C->GetControlRotation().Yaw, 0.f));
	}
	LungeDirection = GetActorForwardVector().GetSafeNormal2D();
}

void ADungeonCharacter::UpdateAttack(float DeltaSeconds, float Now)
{
	if (!bAttacking)
	{
		return;
	}
	const FMeleeAttackSpec& Spec = ActiveSpec;
	const float T = Now - AttackStart;

	// Lunges, dashes and charges carry you forward (stopping at walls and bodies).
	if (Spec.Lunge > 0.f)
	{
		const float From = Spec.GetLungeStart();
		const float Span = FMath::Max(Spec.ActiveEnd - From, 0.05f);
		const float Step = FMath::Clamp(T, From, Spec.ActiveEnd) - FMath::Clamp(T - DeltaSeconds, From, Spec.ActiveEnd);
		if (Step > 0.f)
		{
			AddActorWorldOffset(LungeDirection * Spec.Lunge * Step / Span, true);
		}
	}

	const int32 Window = DelveMoves::HitWindow(Spec, T);
	if (Window != INDEX_NONE)
	{
		if (Window != ActiveHitWindow)
		{
			// A fresh hit (spins and flurries strike more than once).
			ActiveHitWindow = Window;
			HitThisSwing.Reset();
			// The whoosh as the weapon comes through (again for each turn of a spin or jab of a flurry).
			if (Window == 0 || Spec.Hits > 1)
			{
				Delve::Sfx(this, Delve::WeaponSwingSound(GetEquippedItem(EGearSlot::MainHand).Type, Spec, bHeavyAttack), GetActorLocation());
			}
			if (Spec.Shape == EMoveShape::Slam && !bImpactShown)
			{
				bImpactShown = true;
				const FVector Impact = GetActorLocation() + GetActorForwardVector() * Spec.Reach - FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 5.f);
				ADungeonFX::Ring(GetWorld(), Impact, FLinearColor(0.85f, 0.75f, 0.55f), Spec.HalfArc);
				ADungeonFX::Burst(GetWorld(), Impact, FVector::UpVector, FLinearColor(0.45f, 0.4f, 0.35f), EBurstStyle::Chips, 14, 1.3f);
				Delve::Sfx(this, ESfx::ImpactSlam, Impact);
			}
		}
		ApplyMeleeHits();
	}
	if (T >= Spec.Duration)
	{
		bAttacking = false;
		LastAttackEnd = Now;
		if (bQueuedLight)
		{
			bQueuedLight = false;
			StartAttack(false, Now);
		}
	}
}

void ADungeonCharacter::ApplyMeleeHits()
{
	const FMeleeAttackSpec& Spec = ActiveSpec;
	const FVector Origin = GetActorLocation();
	const FVector Forward = GetActorForwardVector().GetSafeNormal2D();
	const FVector2D Origin2D(Origin.X, Origin.Y);
	const FVector2D Forward2D(Forward.X, Forward.Y);
	const EEnchant Enchant = GetEquippedItem(EGearSlot::MainHand).Enchant;

	// Gather first, then apply: a hit can kill and destroy the enemy.
	TArray<ADungeonEnemy*> Targets;
	for (TActorIterator<ADungeonEnemy> It(GetWorld()); It; ++It)
	{
		ADungeonEnemy* Enemy = *It;
		if (!Enemy || Enemy->IsDying() || HitThisSwing.Contains(Enemy))
		{
			continue;
		}
		const FVector L = Enemy->GetActorLocation();
		// Not down off a balcony's edge or up out of a pit beyond your reach (a tall foe's head still is).
		const float MyHalf = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		if (!Dungeon::WithinReachHeight(static_cast<float>(Origin.Z) - MyHalf, MyHalf * 2.f, static_cast<float>(L.Z) - Enemy->GetHalfHeight(), Enemy->GetHalfHeight() * 2.f))
		{
			continue;
		}
		if (DelveMoves::InShape(Spec, Origin2D, Forward2D, FVector2D(L.X, L.Y), Enemy->GetRadius()))
		{
			Targets.Add(Enemy);
		}
	}

	// Pots, crates and cracked walls in the blow.
	TArray<ADungeonBreakable*> Smash;
	for (TActorIterator<ADungeonBreakable> It(GetWorld()); It; ++It)
	{
		ADungeonBreakable* Thing = *It;
		if (!Thing || Thing->IsBroken() || HitThisSwing.Contains(Thing) || FMath::Abs(Thing->GetActorLocation().Z - Origin.Z) > 400.f)
		{
			continue;
		}
		const FVector L = Thing->GetActorLocation();
		if (DelveMoves::InShape(Spec, Origin2D, Forward2D, FVector2D(L.X, L.Y), Thing->GetHitRadius(), 15.f))
		{
			Smash.Add(Thing);
		}
	}
	for (ADungeonBreakable* Thing : Smash)
	{
		HitThisSwing.Add(Thing);
		Thing->ReceiveHit(bHeavyAttack, this);
	}

	if (Targets.Num() == 0)
	{
		return;
	}

	float TotalDealt = 0.f;
	for (ADungeonEnemy* Enemy : Targets)
	{
		HitThisSwing.Add(Enemy);
	}
	for (ADungeonEnemy* Enemy : Targets)
	{
		if (Enemy->IsDying())
		{
			continue;   // a reaction from an earlier target already finished it
		}
		FPlayerHit Hit;
		Hit.Damage = GetDamage() * Spec.DamageMult;
		Hit.StaggerDamage = Spec.StaggerDamage;
		Hit.FromLocation = Origin;
		Hit.Enchant = Enchant;
		Hit.bHeavy = bHeavyAttack;

		// Jewellery's elemental damage: extra damage of that element, with a chance to inflict it.
		// Light only truly bites the undead.
		const float WeaponHit = Hit.Damage;
		for (const FElementalBonus& Bonus : Stats.ElementalBonuses)
		{
			float Extra = WeaponHit * Bonus.Fraction;
			if (Bonus.Element == EEnchant::Light)
			{
				Extra *= Enemy->IsUndead() ? 2.f : 0.5f;
			}
			Hit.Damage += Extra;
			if (Hit.ProcStatus == EEnchant::None && FMath::FRand() < 0.15f)
			{
				Hit.ProcStatus = Bonus.Element;
			}
		}
		const FVector EnemyLocation = Enemy->GetActorLocation();
		const bool bWasWet = Enemy->IsWet();
		Delve::Sfx(this, Enemy->GetHitSound(), EnemyLocation, Hit.bHeavy ? 1.1f : 0.9f);
		const ESfx WeaponLayer = Delve::WeaponHitSound(GetEquippedItem(EGearSlot::MainHand).Type, Spec);
		if (WeaponLayer != ESfx::Num)
		{
			Delve::Sfx(this, WeaponLayer, EnemyLocation, Hit.bHeavy ? 0.95f : 0.8f);
		}
		TotalDealt += Enemy->ReceiveHit(Hit);

		// Shoves and hauls, for foes light enough to move.
		if (!Enemy->IsDying() && Enemy->CanBeShoved())
		{
			if (Spec.Pull > 0.f)
			{
				const FVector Toward = (Origin - EnemyLocation).GetSafeNormal2D();
				const float Gap = FMath::Max(0.f, static_cast<float>(FVector::Dist2D(Origin, EnemyLocation)) - Enemy->GetRadius() - 90.f);
				Enemy->LaunchCharacter(Toward * FMath::Min(Spec.Pull, Gap * 4.f) + FVector(0.f, 0.f, 120.f), true, true);
			}
			else if (Spec.Knockback > 0.f)
			{
				const FVector Away = Spec.Shape == EMoveShape::Slam || Spec.Shape == EMoveShape::Spin
					? (EnemyLocation - (Spec.Shape == EMoveShape::Slam ? Origin + Forward * Spec.Reach : Origin)).GetSafeNormal2D()
					: Forward;
				Enemy->LaunchCharacter((Away.IsNearlyZero() ? Forward : Away) * Spec.Knockback + FVector(0.f, 0.f, 200.f), true, true);
			}
		}

		// Lightning arcs to the two nearest other foes for half damage. On a wet target it conducts
		// instead: every wet body nearby takes the arc too.
		const bool bLightning = Enchant == EEnchant::Lightning || Hit.ProcStatus == EEnchant::Lightning;
		if (bLightning && (Enchant == EEnchant::Lightning || bWasWet))
		{
			TArray<ADungeonEnemy*> Nearby;
			for (TActorIterator<ADungeonEnemy> It(GetWorld()); It; ++It)
			{
				ADungeonEnemy* Other = *It;
				if (!Other || Other->IsDying() || HitThisSwing.Contains(Other))
				{
					continue;
				}
				const float Distance = static_cast<float>(FVector::Dist2D(Other->GetActorLocation(), EnemyLocation));
				if (Distance < 500.f || (bWasWet && Other->IsWet() && Distance < DelveElements::ConductRadius))
				{
					Nearby.Add(Other);
				}
			}
			Nearby.Sort([&EnemyLocation](const ADungeonEnemy& A, const ADungeonEnemy& B)
			{
				return FVector::DistSquared2D(A.GetActorLocation(), EnemyLocation) < FVector::DistSquared2D(B.GetActorLocation(), EnemyLocation);
			});
			int32 Arcs = 0;
			for (ADungeonEnemy* Other : Nearby)
			{
				const bool bConducts = bWasWet && Other->IsWet();
				if (!bConducts && (Arcs >= 2 || Enchant != EEnchant::Lightning))
				{
					continue;
				}
				FPlayerHit Arc;
				Arc.Damage = Hit.Damage * (bConducts ? 0.5f * DelveElements::ConductMult : 0.5f);
				Arc.StaggerDamage = Hit.StaggerDamage * 0.5f;
				Arc.FromLocation = EnemyLocation;
				HitThisSwing.Add(Other);
				ADungeonFX::Streak(GetWorld(), EnemyLocation + FVector(0.f, 0.f, 40.f), Other->GetActorLocation() + FVector(0.f, 0.f, 40.f), FLinearColor(0.75f, 0.7f, 1.f), 5.f, 0.2f);
				TotalDealt += Other->ReceiveHit(Arc);
				if (!bConducts)
				{
					++Arcs;
				}
			}
		}
	}

	if (Enchant == EEnchant::Vampiric)
	{
		Heal(TotalDealt * 0.08f);
	}
}

void ADungeonCharacter::NotifyKill()
{
	// A vampiric ward (any enchanted non-weapon piece) feeds on kills.
	for (int32 s = 1; s < Dungeon::NumGearSlots; ++s)
	{
		if (Equipped[s].Enchant == EEnchant::Vampiric)
		{
			Heal(GetMaxHealth() * 0.03f);
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Defence

void ADungeonCharacter::StartRoll(APlayerController* PC, float Now)
{
	if (bRolling || bStaggered || bDead || GetCharacterMovement()->IsFalling())
	{
		return;
	}
	if (!SpendStamina(DelveHero::RollCost, Now))
	{
		return;
	}

	FVector Dir = GetMoveInput(PC);
	if (Dir.IsNearlyZero())
	{
		Dir = -GetActorForwardVector(); // no direction held: hop backwards
	}
	RollDirection = Dir.GetSafeNormal2D();
	RollStart = Now;
	bRolling = true;
	bRollDodgeCounted = false;
	Delve::Sfx(this, ESfx::Roll, GetActorLocation());
	bBlocking = false;
	bAttacking = false;
	bQueuedLight = false;
	SetActorRotation(RollDirection.Rotation());
}

void ADungeonCharacter::UpdateRoll(float Now)
{
	if (!bRolling)
	{
		return;
	}
	const float T = Now - RollStart;
	if (T >= DelveHero::RollDuration)
	{
		bRolling = false; // the tumble itself is drawn in UpdateVisuals
	}
}

void ADungeonCharacter::StaggerSelf(float Duration, float Now)
{
	bStaggered = true;
	StaggerEnd = FMath::Max(StaggerEnd, Now + Duration);
	bBlocking = false;
	bAttacking = false;
	bQueuedLight = false;
}

bool ADungeonCharacter::HasWard(EElement Element) const
{
	if (Element == EElement::None)
	{
		return false;
	}
	for (int32 s = 1; s < Dungeon::NumGearSlots; ++s)
	{
		if (Dungeon::WardElement(Equipped[s].Enchant) == Element)
		{
			return true;
		}
	}
	return false;
}

void ADungeonCharacter::ApplyElement(EElement Element, float Damage, float Now, EElementCombo Combo)
{
	if (Element == EElement::None || HasWard(Element))
	{
		return;
	}
	auto Set = [this, Now](EPlayerStatus Status, float Duration)
	{
		float& Until = StatusUntil[static_cast<int32>(Status)];
		Until = FMath::Max(Until, Now + Duration);
	};
	auto Clear = [this](EPlayerStatus Status)
	{
		StatusUntil[static_cast<int32>(Status)] = 0.f;
	};

	// Reactions first; some replace the element's own effect entirely.
	ShowCombo(Combo, GetActorLocation());
	switch (Combo)
	{
	case EElementCombo::Steam:
		Clear(EPlayerStatus::Chilled);
		Clear(EPlayerStatus::Burning);
		Clear(EPlayerStatus::Frozen);
		Set(EPlayerStatus::Wet, DelveElements::WetSeconds);
		return;
	case EElementCombo::Freeze:
		Set(EPlayerStatus::Frozen, DelveElements::FreezePlayerSeconds);
		FreezeAgainAt = Now + DelveElements::FreezePlayerSeconds + DelveElements::FreezeCooldown;
		StaggerSelf(DelveElements::FreezePlayerSeconds, Now);
		AddMessage(TEXT("Frozen solid!"), DelveElements::Color(Combo));
		return;
	case EElementCombo::Douse:
		Clear(EPlayerStatus::Wet);
		return;
	case EElementCombo::Flare:
		Clear(EPlayerStatus::Poisoned);
		PoisonDps = 0.f;
		break;
	case EElementCombo::Cauterise:
		Clear(EPlayerStatus::Bleeding);
		BleedDps = 0.f;
		break;
	case EElementCombo::Conduct:
		Set(EPlayerStatus::Shocked, 2.5f);  // a longer jolt than usual
		break;
	default:
		break;
	}

	switch (Element)
	{
	case EElement::Fire:
		BurnDps = FMath::Max(GetStatusRemaining(EPlayerStatus::Burning) > 0.f ? BurnDps : 0.f, Damage * 0.15f);
		Set(EPlayerStatus::Burning, 4.f);
		break;
	case EElement::Ice:
		Set(EPlayerStatus::Chilled, 3.f);
		break;
	case EElement::Lightning:
		Stamina = FMath::Max(0.f, Stamina - 15.f);
		Set(EPlayerStatus::Shocked, 1.5f);
		break;
	case EElement::Poison:
		PoisonDps = FMath::Min(PoisonDps + Damage * 0.06f, Damage * 0.18f);
		Set(EPlayerStatus::Poisoned, 8.f);
		break;
	case EElement::Blood:
		BleedDps = FMath::Max(GetStatusRemaining(EPlayerStatus::Bleeding) > 0.f ? BleedDps : 0.f, Damage * 0.1f);
		Set(EPlayerStatus::Bleeding, 5.f);
		break;
	case EElement::Shadow:
		Set(EPlayerStatus::Withered, 6.f);
		break;
	default:
		break;
	}
}

float ADungeonCharacter::ApplyDrain(float Amount, AActor* By)
{
	if (bDead || bInTown || bDebugGod || Amount <= 0.f)
	{
		return 0.f;
	}
	const float Taken = FMath::Min(Amount, Health);
	Health -= Taken;
	if (FRunStats* RunStats = Delve::ActiveRun(this))
	{
		RunStats->DamageTaken += Taken;
	}
	if (Health <= 0.f)
	{
		Health = 0.f;
		LastHurtBy = DescribeAttacker(By);
		Die();
	}
	return Taken;
}

void ADungeonCharacter::GetView(FVector& OutLocation, FVector& OutForward) const
{
	if (Camera)
	{
		OutLocation = Camera->GetComponentLocation();
		OutForward = Camera->GetForwardVector();
		return;
	}
	OutLocation = GetActorLocation();
	OutForward = GetActorForwardVector();
}

bool ADungeonCharacter::ReceiveAttack(float Damage, AActor* Attacker, const FVector& Origin, EElement Element)
{
	if (bDead || bInTown || Damage <= 0.f || bDebugGod)
	{
		return false;
	}
	const float Now = GetWorld()->GetTimeSeconds();

	// Dodge roll invulnerability.
	if (bRolling)
	{
		const float T = Now - RollStart;
		if (T >= DelveHero::RollIFrameStart && T <= DelveHero::RollIFrameEnd)
		{
			if (!bRollDodgeCounted)
			{
				bRollDodgeCounted = true;
				if (FRunStats* RunStats = Delve::ActiveRun(this))
				{
					++RunStats->Dodges;
				}
			}
			return false;
		}
	}
	if (Now < InvulnerableUntil)
	{
		return false;
	}

	// Wards blunt their element.
	if (HasWard(Element))
	{
		Damage *= 0.7f;
	}

	const FVector ToSource = (Origin - GetActorLocation()).GetSafeNormal2D();
	const bool bShieldFacing = FVector::DotProduct(GetActorForwardVector(), ToSource) > Stats.ShieldFacingDot;

	if (bBlocking && bShieldFacing && GetBlockPower() > 0.f)
	{
		// Perfect timing: parry. No damage, no stamina, and the attacker is left wide open.
		if (Now - BlockStartTime <= Stats.ParryWindow)
		{
			LastParryTime = Now;
			if (FRunStats* RunStats = Delve::ActiveRun(this))
			{
				++RunStats->Parries;
			}
			AddMessage(TEXT("Parried!"), FLinearColor(1.f, 0.95f, 0.5f));
			Delve::Sfx(this, ESfx::Parry, GetActorLocation());
			if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
			{
				GM->AddPopup(GetActorLocation() + FVector(0.f, 0.f, 110.f), TEXT("PARRY!"), FLinearColor(1.f, 0.95f, 0.5f), 1.3f);
			}
			ADungeonFX::Burst(GetWorld(), GetActorLocation() + GetActorForwardVector() * 50.f + FVector(0.f, 0.f, 20.f), GetActorForwardVector(), FLinearColor(1.f, 0.85f, 0.4f), EBurstStyle::Sparks, 14);
			if (ADungeonEnemy* Enemy = Cast<ADungeonEnemy>(Attacker))
			{
				Enemy->Stagger(true);
			}
			return false;
		}

		// Normal block: the shield soaks up to its block power, paid for in stamina.
		const float Blocked = FMath::Min(Damage, GetBlockPower());
		LastBlockTime = Now;
		if (FRunStats* RunStats = Delve::ActiveRun(this))
		{
			++RunStats->Blocks;
		}
		Stamina -= 25.f * Stats.BlockStaminaMult * Blocked / FMath::Max(GetBlockPower(), 1.f);
		LastStaminaUse = Now;
		Damage -= Blocked;
		if (Stamina <= 0.f)
		{
			Stamina = 0.f;
			StaggerSelf(1.0f, Now);
			AddMessage(TEXT("Guard broken!"), FLinearColor(1.f, 0.5f, 0.2f));
		}
		ADungeonFX::Burst(GetWorld(), GetActorLocation() + GetActorForwardVector() * 45.f + FVector(0.f, 0.f, 15.f), GetActorForwardVector(), FLinearColor(1.f, 0.8f, 0.45f), EBurstStyle::Sparks, 6);
		Delve::Sfx(this, Stamina <= 0.f ? ESfx::GuardBreak : ESfx::Block, GetActorLocation());
		if (Damage <= 0.5f)
		{
			if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
			{
				GM->AddPopup(GetActorLocation() + FVector(0.f, 0.f, 100.f), TEXT("Blocked"), FLinearColor(0.75f, 0.8f, 0.9f), 0.8f);
			}
			return false;
		}
	}

	// Element reactions: steam scalds, lightning conducts through a soaked body, fire sets off venom.
	const EElementCombo Combo = HasWard(Element) ? EElementCombo::None : DelveElements::Find(DelveElements::FromElement(Element), GetElementState());
	switch (Combo)
	{
	case EElementCombo::Steam:   Damage *= 1.f + DelveElements::SteamBonus; break;
	case EElementCombo::Conduct: Damage *= DelveElements::ConductMult; break;
	case EElementCombo::Flare:   Damage += PoisonDps * GetStatusRemaining(EPlayerStatus::Poisoned) * DelveElements::FlareMult; break;
	default: break;
	}

	const float RawDamage = Damage;
	Damage = Dungeon::ApplyArmor(Damage, GetArmor());
	Health -= Damage;
	LastHurtBy = DescribeAttacker(Attacker);
	LastHurtDirection = -ToSource;
	if (FRunStats* RunStats = Delve::ActiveRun(this))
	{
		RunStats->DamageTaken += Damage;
	}
	if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
	{
		GM->AddDamageNumber(GetActorLocation() + FVector(0.f, 0.f, 100.f), Damage, FLinearColor(1.f, 0.3f, 0.25f), 1.1f);
	}
	ADungeonFX::Burst(GetWorld(), GetActorLocation() + ToSource * 25.f, -ToSource, FLinearColor(0.55f, 0.03f, 0.03f), EBurstStyle::Blood, 5);
	if (Health > 0.f)
	{
		Delve::Sfx(this, ESfx::PlayerHurt, GetActorLocation());
	}
	CancelDig(TEXT("You're struck and lose your grip on the dig."));
	LastHurtTime = Now;
	InvulnerableUntil = Now + 0.3f;
	ApplyElement(Element, RawDamage, Now, Combo);

	if (Health <= 0.f)
	{
		Health = 0.f;
		Die();
	}
	else if (Damage >= GetMaxHealth() * 0.25f && !(bAttacking && ActiveSpec.bArmoured) && !bStaggered)
	{
		StaggerSelf(0.6f, Now); // heavy blows knock you off balance (unless you're mid heavy-weapon move)
	}
	return true;
}

void ADungeonCharacter::DrinkDraught(float Now)
{
	if (Now < DraughtReadyTime)
	{
		return;
	}
	if (Draughts <= 0)
	{
		AddMessage(TEXT("You're out of healing draughts."), FLinearColor(0.8f, 0.5f, 0.5f));
		return;
	}
	if (Health >= GetMaxHealth())
	{
		AddMessage(TEXT("You're already in good health."), FLinearColor(0.8f, 0.8f, 0.8f));
		return;
	}
	--Draughts;
	HealPool += GetMaxHealth() * 0.45f;
	DrinkStart = Now;
	if (FRunStats* RunStats = Delve::ActiveRun(this))
	{
		++RunStats->DraughtsDrunk;
	}
	Delve::Sfx(this, ESfx::Drink, GetActorLocation());
	DraughtReadyTime = Now + 3.f;
	AddMessage(FString::Printf(TEXT("You drink a healing draught (%d left)"), Draughts), FLinearColor(1.f, 0.4f, 0.45f));
}

void ADungeonCharacter::Die()
{
	if (bDead)
	{
		return;
	}
	bDead = true;
	DeathTime = GetWorld()->GetTimeSeconds();
	if (FRunStats* RunStats = Delve::ActiveRun(this))
	{
		RunStats->KilledBy = LastHurtBy;
	}
	bBlocking = bAttacking = bRolling = bStaggered = false;
	ReleaseLock();
	CloseMenu();
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	Delve::Sfx(this, ESfx::PlayerDeath, GetActorLocation());
	AddMessage(TEXT("You have fallen..."), FLinearColor(1.f, 0.2f, 0.2f));
	if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
	{
		GM->HandlePlayerDeath();
	}
}
