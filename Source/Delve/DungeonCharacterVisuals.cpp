// The player character: the body, weapon and shield poses frame by frame.
#include "DungeonCharacter.h"
#include "DungeonCharacterShared.h"
#include "DelveTrade.h"
#include "Kismet/GameplayStatics.h"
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
	FRotator LerpRot(const FRotator& A, const FRotator& B, float Alpha)
	{
		// Component-wise on purpose: FMath::Lerp on rotators takes the shortest path,
		// which would make wide sword swings spin the wrong way round.
		return FRotator(FMath::Lerp(A.Pitch, B.Pitch, Alpha), FMath::Lerp(A.Yaw, B.Yaw, Alpha), FMath::Lerp(A.Roll, B.Roll, Alpha));
	}

	float EaseOut(float X)
	{
		X = FMath::Clamp(X, 0.f, 1.f);
		return 1.f - (1.f - X) * (1.f - X);
	}

	/** Smoothstep on 0-1 (clamped). */
	float Smooth01(float X)
	{
		X = FMath::Clamp(X, 0.f, 1.f);
		return X * X * (3.f - 2.f * X);
	}

	/** Eases out past 1 and back: a settle with a little overshoot. */
	float EaseOutBack(float X, float Overshoot)
	{
		X = FMath::Clamp(X, 0.f, 1.f) - 1.f;
		return 1.f + X * X * ((Overshoot + 1.f) * X + Overshoot);
	}

	/** 1 at T = 0, ringing down to 0 (a jolt that springs back). 0 for times in the future or long past. */
	float Spring(float T, float Damping, float Frequency)
	{
		return (T < 0.f || T > 1.5f) ? 0.f : FMath::Exp(-T * Damping) * FMath::Cos(T * Frequency);
	}

	/** 0 at T = 0, swinging up quickly and settling back to 0 (a flinch or a dip). */
	float Kick(float T, float Damping, float Frequency)
	{
		return (T < 0.f || T > 1.5f) ? 0.f : FMath::Exp(-T * Damping) * FMath::Sin(T * Frequency);
	}
}

// ---------------------------------------------------------------------------------------------
// Visuals

void ADungeonCharacter::UpdateVisuals(float DeltaSeconds, float Now)
{
	// Layers, from the ground up: locomotion (stride, bob, lean, banking), then actions on top
	// (attacks, blocking, drinking, digging), then reactions (flinches, stagger, landing), and
	// finally the special full-body moves (dodge roll, death) which override the rest.
	const bool bThrust = Stats.Weapon.bThrust;
	const FRotator Rest = bThrust ? FRotator(25.f, 0.f, 0.f) : DelveHero::RestPose;
	const bool bAirborne = GetCharacterMovement()->IsFalling();
	FRotator Pose = Rest;
	float Push = 0.f;
	if (Now < SwapUntil)
	{
		// Drawing the other weapons: up from the hip into guard.
		const float A = EaseOut(1.f - (SwapUntil - Now) / 0.4f);
		Pose = LerpRot(FRotator(-70.f, 40.f, 0.f), Rest, A);
	}

	float BodyPitch = 0.f;     // upper-body lean at the hips (negative = forward)
	float BodyTwist = 0.f;     // upper-body yaw
	float BodyRoll = 0.f;
	float HeadPitch = 0.f;
	float HeadYaw = 0.f;
	float RootPitch = 0.f;     // whole body (rolls, deaths)
	float RootRoll = 0.f;
	FVector RootOffset = FVector::ZeroVector;
	float StanceWeight = 0.f;  // feet planted fore and aft
	bool bTrailActive = false;

	// ---- Attacks: gather, whip through, follow through and settle ------------------------
	float RootYaw = 0.f;       // whole-body spin (whirlwinds)
	if (bAttacking)
	{
		const FMeleeAttackSpec& Spec = ActiveSpec;
		const bool bStab = Spec.IsStab();
		const float T = Now - AttackStart;
		const float Lunge = 70.f * Stats.Weapon.Reach;
		const float Heavy = bHeavyAttack ? 1.f : 0.f;
		const bool bOverhead = Spec.StartPose.Pitch > 60.f;
		const float CoilYaw = bStab ? -6.f : Spec.StartPose.Yaw * 0.28f;
		const float FollowYaw = bStab ? 4.f : Spec.EndPose.Yaw * 0.28f;
		const float GatherLean = (bOverhead ? 8.f : 3.f) + 4.f * Heavy;
		const float StrikeLean = bOverhead ? -16.f : -7.f - 5.f * Heavy - (bStab ? 6.f : 0.f);
		const float StepIn = 14.f + 10.f * Heavy + (bStab ? 10.f : 0.f);
		if (T < Spec.ActiveStart)
		{
			const float A = EaseOut(T / FMath::Max(Spec.ActiveStart, 0.01f));
			Pose = LerpRot(Rest, Spec.StartPose, A);
			Push = bStab ? FMath::Lerp(0.f, -40.f, A) : 0.f;
			BodyTwist = CoilYaw * A;
			BodyPitch = GatherLean * A;
			RootOffset.X = -6.f * A;              // weight rocks back
			StanceWeight = A;
		}
		else if (T < Spec.ActiveEnd)
		{
			const float Raw = (T - Spec.ActiveStart) / FMath::Max(Spec.ActiveEnd - Spec.ActiveStart, 0.01f);
			const float A = Smooth01(Raw);        // slow out of the windup, fastest through the middle
			Pose = LerpRot(Spec.StartPose, Spec.EndPose, A);
			if (bStab && Spec.Hits > 1)
			{
				// A flurry: in and out once per hit.
				const float Sub = FMath::Frac(Raw * Spec.Hits);
				Push = FMath::Lerp(-30.f, Lunge, FMath::Sin(Sub * PI));
			}
			else
			{
				Push = bStab ? FMath::Lerp(-40.f, Lunge, EaseOut(Raw)) : 0.f;
			}
			BodyTwist = FMath::Lerp(CoilYaw, FollowYaw, A);
			BodyPitch = FMath::Lerp(GatherLean, StrikeLean, A);
			RootOffset.X = FMath::Lerp(-6.f, StepIn, A);
			RootYaw = -360.f * Spec.Spin * Raw;
			StanceWeight = 1.f;
			bTrailActive = true;
		}
		else
		{
			const float Raw = FMath::Clamp((T - Spec.ActiveEnd) / FMath::Max(Spec.Duration - Spec.ActiveEnd, 0.01f), 0.f, 1.f);
			const float A = EaseOutBack(Raw, 1.2f); // settles back with a little overshoot
			Pose = LerpRot(Spec.EndPose, Rest, A);
			Push = bStab ? FMath::Lerp(Lunge, 0.f, EaseOut(Raw)) : 0.f;
			BodyTwist = FMath::Lerp(FollowYaw, 0.f, A);
			BodyPitch = FMath::Lerp(StrikeLean, 0.f, A);
			RootOffset.X = FMath::Lerp(StepIn, 0.f, EaseOut(Raw));
			StanceWeight = 1.f - Raw;
		}
		if (Spec.Hop > 0.f)
		{
			// Leaping slams: up off the floor while travelling, down on the impact.
			const float From = Spec.GetLungeStart();
			const float Air = FMath::Clamp((T - From) / FMath::Max(Spec.ActiveStart - From, 0.05f), 0.f, 1.f);
			RootOffset.Z += Spec.Hop * FMath::Sin(Air * PI);
		}
	}

	// ---- Shield: raised to cover, rocked by blocked blows, punched out on a parry -----------
	ShieldBlend = FMath::FInterpTo(ShieldBlend, bBlocking ? 1.f : 0.f, DeltaSeconds, 18.f);
	FRotator ShieldRot = LerpRot(FRotator(0.f, -70.f, 0.f), FRotator(0.f, 32.f, 0.f), ShieldBlend);
	FVector ShieldLoc = DelveHero::ShieldRestLocation;
	const float BlockJolt = Spring(Now - LastBlockTime, 12.f, 26.f);
	const float ParryPunch = Kick(Now - LastParryTime, 9.f, 11.f);
	ShieldLoc.X += 10.f * ShieldBlend - 9.f * BlockJolt + 16.f * ParryPunch;
	ShieldRot.Yaw += 12.f * ParryPunch;
	BodyPitch += -6.f * ShieldBlend + 8.f * BlockJolt - 4.f * ParryPunch;
	RootOffset.Z += -6.f * ShieldBlend;
	StanceWeight = FMath::Max(StanceWeight, ShieldBlend);

	// ---- Locomotion: stride, bob, forward lean, banking into turns, breathing --------------
	const float Speed2D = static_cast<float>(GetVelocity().Size2D());
	const float Stride = bRolling || bDead ? 0.f : FMath::Clamp(Speed2D / 350.f, 0.f, 1.f);
	SprintBlend = FMath::FInterpTo(SprintBlend, bSprinting && Stride > 0.5f ? 1.f : 0.f, DeltaSeconds, 6.f);
	WalkPhase += DeltaSeconds * Speed2D * 0.032f;
	const float LegSwing = FMath::Sin(WalkPhase) * (30.f + 10.f * SprintBlend) * Stride;
	RootOffset.Z += -FMath::Abs(FMath::Sin(WalkPhase)) * (2.5f + 3.5f * SprintBlend) * Stride; // lowest mid-stride
	BodyPitch += -(3.f + 9.f * SprintBlend) * Stride * (1.f - 0.5f * StanceWeight);
	BodyTwist += FMath::Sin(WalkPhase) * 4.f * Stride * (1.f - StanceWeight);                // shoulders counter the hips

	const float Yaw = GetActorRotation().Yaw;
	const float YawRate = static_cast<float>(FRotator::NormalizeAxis(Yaw - PrevYaw)) / FMath::Max(DeltaSeconds, 0.001f);
	PrevYaw = Yaw;
	BankRoll = FMath::FInterpTo(BankRoll, FMath::Clamp(YawRate * 0.025f, -9.f, 9.f) * Stride, DeltaSeconds, 8.f); // positive roll tips the top to the right
	RootRoll += BankRoll;

	const float Idle = 1.f - Stride;
	const float Breath = FMath::Sin(Now * 1.7f);
	BodyPitch += Breath * 1.2f * Idle;
	RootOffset.Z += Breath * 0.6f * Idle;

	// Footsteps and landings.
	const float NewStepSign = FMath::Sin(WalkPhase) >= 0.f ? 1.f : -1.f;
	if (NewStepSign != StepSign && Stride > 0.3f && !bAirborne)
	{
		// What you're walking on: grass and earth in town; in the dungeon the floor's own, rubble, or a dais.
		const FVector Feet = GetActorLocation() - FVector(0.f, 0.f, 85.f);
		ESfx Step = ESfx::FootstepSoft;
		if (!bInTown)
		{
			Step = ESfx::Footstep;
			if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
			{
				const ADungeonGenerator* Gen = GM->GetGenerator();
				const ADungeonRoom* Here = Gen ? Gen->GetCurrentRoom() : nullptr;
				Step = Here ? Here->FootstepAt(Feet) : DelveSounds::FootstepForTheme(GM->GetThemeIndex());
			}
		}
		Delve::Sfx(this, Step, Feet, bSprinting ? 1.2f : 0.9f);
	}
	StepSign = NewStepSign;
	if (bWasFalling && !bAirborne && !bDead)
	{
		Delve::Sfx(this, ESfx::Land, GetActorLocation() - FVector(0.f, 0.f, 85.f));
		LandTime = Now;
	}
	bWasFalling = bAirborne;
	const float LandDip = Kick(Now - LandTime, 9.f, 10.f);
	RootOffset.Z += -12.f * LandDip;
	BodyPitch += -6.f * LandDip;

	// Legs: stride, or a planted stance (left foot forward) while fighting.
	const float Stance = StanceWeight * (1.f - 0.7f * Stride);
	float LegL = FMath::Lerp(LegSwing, 14.f, Stance);
	float LegR = FMath::Lerp(-LegSwing, -12.f, Stance);
	if (bAirborne)
	{
		LegL = 26.f;
		LegR = -8.f;
	}

	// ---- Reactions: flinch away from a blow, reel when staggered ---------------------------
	const FVector HurtLocal = GetActorTransform().InverseTransformVectorNoScale(LastHurtDirection);
	const float Flinch = Kick(Now - LastHurtTime, 8.f, 14.f);
	BodyPitch += -static_cast<float>(HurtLocal.X) * 14.f * Flinch;
	BodyRoll += static_cast<float>(HurtLocal.Y) * 12.f * Flinch;
	HeadPitch += 10.f * Flinch;
	if (bStaggered)
	{
		BodyPitch += 12.f + FMath::Sin(Now * 9.f) * 5.f;
		BodyRoll += FMath::Sin(Now * 6.5f) * 7.f;
		HeadPitch += -12.f;
		LegL = 18.f + FMath::Sin(Now * 7.f) * 10.f;
		LegR = -10.f;
	}

	// ---- Drinking: left hand to the mouth, head tips back ----------------------------------
	const float SinceDrink = Now - DrinkStart;
	float DrinkW = 0.f;
	if (SinceDrink >= 0.f && SinceDrink < 1.2f && !bDead)
	{
		DrinkW = Smooth01(SinceDrink / 0.25f) * Smooth01((1.2f - SinceDrink) / 0.3f);
	}
	HeadPitch += 18.f * DrinkW;
	if (Stats.bHasShield)
	{
		// The shield is slung low at your side for the moment.
		ShieldLoc = FMath::Lerp(ShieldLoc, FVector(-2.f, -34.f, -12.f), DrinkW);
		ShieldRot = LerpRot(ShieldRot, FRotator(-10.f, -95.f, 0.f), DrinkW);
	}

	// ---- Digging: hunched over, both arms working ------------------------------------------
	const float Dig = GetDigProgress();
	const bool bDigging = Dig >= 0.f;
	if (bDigging)
	{
		BodyPitch += -32.f;
		RootOffset.Z += -16.f;
		LegL = 30.f;
		LegR = -6.f;
		HeadPitch += 20.f;
	}

	// ---- Dodge roll: tuck and tumble, slow-fast-slow ----------------------------------------
	float RollTuck = 0.f;
	if (bRolling)
	{
		const float A = FMath::Clamp((Now - RollStart) / DelveHero::RollDuration, 0.f, 1.f);
		const float Curve = A - FMath::Sin(2.f * PI * A) / (2.f * PI);
		RollTuck = FMath::Sin(PI * A);
		RootPitch = -360.f * Curve;
		RootOffset.Z += -30.f * RollTuck;
		RootOffset.X = 0.f;
		BodyPitch = -25.f * RollTuck;
		BodyTwist = 0.f;
		LegL = LegR = 80.f * RollTuck;
		HeadPitch = -25.f * RollTuck;
	}

	// ---- Death: knees buckle, then a heavy fall onto the back (or face, if struck from behind) -
	if (bDead)
	{
		const float T = Now - DeathTime;
		const float FallSign = HurtLocal.X > 0.2f ? -1.f : 1.f;
		const float Buckle = Smooth01(T / 0.3f);
		const float FallRaw = FMath::Clamp((T - 0.2f) / 0.55f, 0.f, 1.f);
		const float Fall = FallRaw * FallRaw;                 // accelerating, like gravity
		const float Bounce = T > 0.75f ? FMath::Sin(FMath::Min((T - 0.75f) / 0.4f, 1.f) * PI) * FMath::Exp(-(T - 0.75f) * 3.f) * 7.f : 0.f;
		RootPitch = FallSign * (86.f * Fall - Bounce);
		RootRoll = 0.f;
		RootOffset = FVector(0.f, 0.f, -16.f * Buckle * (1.f - Fall));
		BodyPitch = -16.f * Buckle * (1.f - Fall);
		BodyTwist = 6.f * Fall;
		BodyRoll = 0.f;
		HeadPitch = -20.f * Buckle + 10.f * Fall;
		HeadYaw = 25.f * Fall;
		LegL = 22.f * Buckle * (1.f - 0.6f * Fall);
		LegR = 8.f * Buckle;
		Pose = LerpRot(Rest, FRotator(-30.f, 40.f, 0.f), Buckle);
	}

	// ---- Head looks where the camera looks (a little), and stays level-ish -----------------
	if (!bDead && !bRolling)
	{
		if (const AController* C = GetController())
		{
			const FRotator Control = C->GetControlRotation();
			const float RelYaw = static_cast<float>(FRotator::NormalizeAxis(Control.Yaw - Yaw)) - BodyTwist;
			HeadYaw += FMath::Clamp(RelYaw, -70.f, 70.f) * 0.5f;
			HeadPitch += FMath::Clamp(static_cast<float>(FRotator::NormalizeAxis(Control.Pitch)), -40.f, 25.f) * 0.35f;
		}
		HeadPitch -= BodyPitch * 0.5f;
	}

	// ---- Apply the body ---------------------------------------------------------------------
	// The whole body pivots about the feet (except the roll, which tumbles about its middle).
	const FRotator RootRot(RootPitch, RootYaw, RootRoll);
	if (!bRolling)
	{
		const FVector Feet(0.f, 0.f, -92.f);
		RootOffset += Feet - RootRot.RotateVector(Feet);
		if (bDead)
		{
			RootOffset.Z += 14.f * FMath::Clamp((Now - DeathTime - 0.2f) / 0.55f, 0.f, 1.f); // lie on the floor, not in it
		}
	}
	VisualRoot->SetRelativeRotation(RootRot);
	VisualRoot->SetRelativeLocation(RootOffset);
	UpperBody->SetRelativeRotation(FRotator(BodyPitch, BodyTwist, BodyRoll));
	if (USceneComponent* Head = BodyRig.Find(TEXT("Head")))
	{
		Head->SetRelativeRotation(FRotator(HeadPitch, HeadYaw, -BodyRoll * 0.5f));
	}
	SwingLimb(TEXT("LegL"), LegL);
	SwingLimb(TEXT("LegR"), LegR);

	// ---- Arms and what they hold ------------------------------------------------------------
	// The grip travels in a short arc with the swing; the right arm reaches for it and the weapon sits in the hand.
	const FVector Arc = Pose.RotateVector(FVector(22.f, 0.f, 0.f)) - Rest.RotateVector(FVector(22.f, 0.f, 0.f));
	FVector HandTarget = WeaponBaseLocation + FVector(Push, 0.f, 0.f) + Arc * 0.6f;
	if (bDigging)
	{
		HandTarget = FVector(40.f, 12.f, -28.f + 22.f * FMath::Sin(Now * 7.f));
	}
	if (bRolling)
	{
		HandTarget = FMath::Lerp(HandTarget, FVector(22.f, 18.f, 8.f), RollTuck);
	}
	const FVector Hand = AimArm(TEXT("ArmR"), HandTarget);
	WeaponPivot->SetRelativeRotation(Pose);
	WeaponPivot->SetRelativeLocation(Hand);
	ShieldPivot->SetRelativeRotation(ShieldRot);
	ShieldPivot->SetRelativeLocation(ShieldLoc);

	const FVector ShoulderL = BodyRig.RestLocation(TEXT("ArmL"));
	FVector LeftTarget = ShoulderL + FRotator(-LegSwing * 0.8f, 0.f, 0.f).RotateVector(FVector(1.5f, -5.f, -57.f));
	if (bAirborne)
	{
		LeftTarget = ShoulderL + FVector(5.f, -28.f, -45.f);  // arm out for balance
	}
	if (Stats.bHasShield && ShieldRig.IsBuilt())
	{
		LeftTarget = ShieldLoc + ShieldRot.RotateVector(FVector(13.f, 0.f, 0.f));
	}
	else if (Stats.Weapon.bTwoHanded && WeaponRig.IsBuilt())
	{
		LeftTarget = Hand + Pose.RotateVector(FVector(-13.f, 0.f, 0.f));
	}
	else
	{
		// The free arm swings back to balance a one-handed strike.
		LeftTarget = FMath::Lerp(LeftTarget, ShoulderL + FVector(-28.f, -22.f, -44.f), StanceWeight * (1.f - ShieldBlend));
	}
	if (bStaggered)
	{
		LeftTarget = ShoulderL + FVector(10.f * FMath::Sin(Now * 8.f), -40.f, -20.f);
	}
	if (bDigging)
	{
		LeftTarget = FVector(40.f, -12.f, -28.f + 22.f * FMath::Sin(Now * 7.f));
	}
	if (bRolling)
	{
		LeftTarget = FMath::Lerp(LeftTarget, FVector(22.f, -18.f, 8.f), RollTuck);
	}
	if (bDead)
	{
		LeftTarget = FMath::Lerp(LeftTarget, ShoulderL + FVector(-10.f, -45.f, -30.f), Smooth01((Now - DeathTime) / 0.6f));
	}
	LeftTarget = FMath::Lerp(LeftTarget, FVector(16.f, -6.f, 50.f), DrinkW); // the draught to your lips
	const FVector LeftHand = AimArm(TEXT("ArmL"), LeftTarget);

	DrinkRig.SetVisible(DrinkW > 0.05f);
	if (DrinkW > 0.05f)
	{
		DrinkPivot->SetRelativeLocation(LeftHand + FVector(0.f, 0.f, 4.f));
		DrinkPivot->SetRelativeRotation(FRotator(FMath::Lerp(0.f, -70.f, Smooth01((SinceDrink - 0.25f) / 0.4f)), 0.f, 0.f));
	}

	// ---- Weapon trail while the blow is live ------------------------------------------------
	if (bTrailActive && WeaponRig.IsBuilt())
	{
		const FVector Tip = WeaponPivot->GetComponentTransform().TransformPosition(FVector(WeaponLength * 0.9f, 0.f, 0.f));
		if (bHadTrailTip)
		{
			const FItemData& Main = GetEquippedItem(EGearSlot::MainHand);
			const FLinearColor TrailColor = Main.IsMagical() ? Dungeon::ItemAccentColor(Main) : FLinearColor(0.85f, 0.88f, 0.95f);
			ADungeonFX::Streak(GetWorld(), LastTrailTip, Tip, TrailColor, bHeavyAttack ? 9.f : 6.f, bHeavyAttack ? 0.18f : 0.13f);
		}
		LastTrailTip = Tip;
	}
	bHadTrailTip = bTrailActive;

	// ---- Flash red when hurt; tint while afflicted ------------------------------------------
	FLinearColor Tint = FLinearColor::White;
	float TintAlpha = 0.f;
	if (GetStatusRemaining(EPlayerStatus::Burning) > 0.f)  { Tint = FLinearColor(1.f, 0.4f, 0.05f); TintAlpha = 0.25f + 0.12f * FMath::Sin(Now * 20.f); }
	if (GetStatusRemaining(EPlayerStatus::Chilled) > 0.f)  { Tint = FLinearColor(0.6f, 0.85f, 1.f); TintAlpha = 0.35f; }
	if (GetStatusRemaining(EPlayerStatus::Poisoned) > 0.f) { Tint = FLinearColor(0.35f, 0.9f, 0.15f); TintAlpha = 0.25f; }
	if (GetStatusRemaining(EPlayerStatus::Frozen) > 0.f)   { Tint = FLinearColor(0.8f, 0.95f, 1.f); TintAlpha = 0.6f; }
	const float HurtAlpha = FMath::Clamp(1.f - (Now - LastHurtTime) / 0.15f, 0.f, 1.f);
	if (HurtAlpha > 0.f)
	{
		Tint = FLinearColor(1.f, 0.1f, 0.1f);
		TintAlpha = FMath::Max(TintAlpha, HurtAlpha * 0.75f);
	}
	BodyRig.TintAll(Tint, TintAlpha);
	GearRig.TintAll(Tint, TintAlpha);
}
