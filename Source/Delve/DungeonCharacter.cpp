// The player character: construction, stats and the frame update. Combat, visuals, interaction,
// loot, run flow, menus and the debug console are in the DungeonCharacter*.cpp files beside this one.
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

ADungeonCharacter::ADungeonCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(38.f, 92.f);
	GetCapsuleComponent()->SetGenerateOverlapEvents(true);

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = true;
	Move->RotationRate = FRotator(0.f, 600.f, 0.f);
	Move->MaxWalkSpeed = 420.f;
	Move->MaxAcceleration = 2400.f;
	Move->BrakingDecelerationWalking = 2400.f;
	Move->GroundFriction = 8.f;
	Move->JumpZVelocity = 520.f;
	Move->AirControl = 0.3f;

	// Over-the-shoulder camera.
	SpringArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("SpringArm"));
	SpringArm->SetupAttachment(GetCapsuleComponent());
	SpringArm->SetRelativeLocation(FVector(0.f, 0.f, 50.f));
	SpringArm->TargetArmLength = 420.f;
	SpringArm->SocketOffset = FVector(0.f, 60.f, 70.f);
	SpringArm->bUsePawnControlRotation = true;
	SpringArm->bEnableCameraLag = true;
	SpringArm->CameraLagSpeed = 15.f;
	SpringArm->ProbeSize = 16.f;
	SpringArm->bDoCollisionTest = true;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(SpringArm, USpringArmComponent::SocketName);
	Camera->bUsePawnControlRotation = false;
	Camera->SetFieldOfView(85.f);

	PrimaryActorTick.bTickEvenWhenPaused = true; // the pause menu is driven from here

	VisualRoot = CreateDefaultSubobject<USceneComponent>(TEXT("VisualRoot"));
	VisualRoot->SetupAttachment(GetCapsuleComponent());


	UpperBody = CreateDefaultSubobject<USceneComponent>(TEXT("UpperBody"));
	UpperBody->SetupAttachment(VisualRoot);

	WeaponPivot = CreateDefaultSubobject<USceneComponent>(TEXT("WeaponPivot"));
	WeaponPivot->SetupAttachment(UpperBody);
	WeaponPivot->SetRelativeLocation(WeaponBaseLocation);
	WeaponPivot->SetRelativeRotation(DelveHero::RestPose);

	ShieldPivot = CreateDefaultSubobject<USceneComponent>(TEXT("ShieldPivot"));
	ShieldPivot->SetupAttachment(UpperBody);
	ShieldPivot->SetRelativeLocation(DelveHero::ShieldRestLocation);

	DrinkPivot = CreateDefaultSubobject<USceneComponent>(TEXT("DrinkPivot"));
	DrinkPivot->SetupAttachment(UpperBody);


	Equipped.SetNum(Dungeon::NumGearSlots);
	SecondSet.SetNum(2);
}

void ADungeonCharacter::BeginPlay()
{
	Super::BeginPlay();

	DelveModels::Build(this, VisualRoot, EDelveModel::Adventurer, FVector(1.f), DelveModels::AdventurerPalette(), BodyRig);
	// Everything above the hips moves with the upper body (its origin is the hips, so the rest positions still hold).
	for (const TCHAR* Slot : { TEXT("Torso"), TEXT("Head"), TEXT("ArmL"), TEXT("ArmR") })
	{
		if (USceneComponent* Piece = BodyRig.Find(Slot))
		{
			Piece->AttachToComponent(UpperBody, FAttachmentTransformRules::KeepRelativeTransform);
		}
	}
	FModelPalette DraughtPalette;
	DraughtPalette[EModelRole::Gem] = FLinearColor(0.9f, 0.08f, 0.12f);
	DraughtPalette[EModelRole::Metal] = FLinearColor(0.75f, 0.85f, 0.9f);
	DraughtPalette[EModelRole::Trim] = FLinearColor(0.5f, 0.33f, 0.18f);
	DelveModels::BuildDisplay(this, DrinkPivot, EDelveModel::Draught, 0.9f, DraughtPalette, DrinkRig);
	DrinkRig.SetVisible(false);
	PrevYaw = GetActorRotation().Yaw;
	RecalcStats();
	FitPackToCapacity();
	EnsureBankSize();
	RefreshGearVisuals();
	Health = GetMaxHealth();
	Stamina = GetMaxStamina();

	if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
	{
		GM->OnPlayerReady(this);
	}
}

// ---------------------------------------------------------------------------------------------
// Stats

float ADungeonCharacter::GetMaxHealth() const  { return Stats.MaxHealth; }
float ADungeonCharacter::GetMaxStamina() const { return Stats.MaxStamina; }
float ADungeonCharacter::GetDamage() const     { return Stats.Damage * (Blessing == EBlessing::Might ? 1.25f : 1.f); }
float ADungeonCharacter::GetBlockPower() const { return Stats.Block * (Blessing == EBlessing::Bulwark ? 1.5f : 1.f); }
float ADungeonCharacter::GetArmor() const      { return Stats.Armor * (Blessing == EBlessing::Bulwark ? 1.5f : 1.f); }

void ADungeonCharacter::RecalcStats()
{
	Stats = Dungeon::ComputeStats(Equipped);
}

float ADungeonCharacter::GetStatusRemaining(EPlayerStatus Status) const
{
	const int32 Index = static_cast<int32>(Status);
	if (Index < 0 || Index >= static_cast<int32>(EPlayerStatus::Count))
	{
		return 0.f;
	}
	return FMath::Max(0.f, StatusUntil[Index] - GetWorld()->GetTimeSeconds());
}

bool ADungeonCharacter::IsWet() const
{
	if (GetStatusRemaining(EPlayerStatus::Wet) > 0.f)
	{
		return true;
	}
	if (bInTown)
	{
		return false;
	}
	const ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>();
	return GM && DelveElements::IsFloodedTheme(GM->GetThemeIndex());
}

DelveElements::FTargetState ADungeonCharacter::GetElementState() const
{
	DelveElements::FTargetState S;
	S.bWet = IsWet();
	S.bBurning = GetStatusRemaining(EPlayerStatus::Burning) > 0.f;
	S.bChilled = GetStatusRemaining(EPlayerStatus::Chilled) > 0.f;
	S.bFrozen = GetStatusRemaining(EPlayerStatus::Frozen) > 0.f;
	S.PoisonStacks = GetStatusRemaining(EPlayerStatus::Poisoned) > 0.f ? DelveElements::FlareMinStacks : 0;
	S.bBleeding = GetStatusRemaining(EPlayerStatus::Bleeding) > 0.f;
	S.bCanFreeze = GetWorld()->GetTimeSeconds() >= FreezeAgainAt;
	return S;
}

const FMoveSet& ADungeonCharacter::GetMoveSet() const
{
	return DelveMoves::ForWeapon(GetEquippedItem(EGearSlot::MainHand).Type);
}

void ADungeonCharacter::ShowCombo(EElementCombo Combo, const FVector& Where)
{
	if (Combo == EElementCombo::None)
	{
		return;
	}
	if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
	{
		GM->AddPopup(Where + FVector(0.f, 0.f, 120.f), DelveElements::Callout(Combo), DelveElements::Color(Combo), 1.2f);
	}
	Delve::Sfx(this, Delve::ComboSound(Combo), Where);
}

FString ADungeonCharacter::GetBlessingText() const
{
	switch (Blessing)
	{
	case EBlessing::Might:     return TEXT("Blessing of Might: +25% damage");
	case EBlessing::Vigor:     return TEXT("Blessing of Vigor: regenerating");
	case EBlessing::Swiftness: return TEXT("Blessing of Swiftness: faster stamina and stride");
	case EBlessing::Bulwark:   return TEXT("Blessing of the Bulwark: +50% armour and block");
	default:                   return FString();
	}
}

void ADungeonCharacter::ClampVitals()
{
	Health = FMath::Min(Health, GetMaxHealth());
	Stamina = FMath::Min(Stamina, GetMaxStamina());
}

void ADungeonCharacter::RefreshGearVisuals()
{
	// Everything you wear shows on the body in its tier's colour.
	GearRig.Destroy();
	WeaponRig.Destroy();
	ShieldRig.Destroy();
	BackWeaponRig.Destroy();
	BackShieldRig.Destroy();
	if (!BodyRig.IsBuilt())
	{
		return;
	}
	bool bBackpack = false;
	for (const FItemData& Item : Equipped)
	{
		if (!Item.IsEmpty() && DelveModels::IsWornOnBody(Item.Type))
		{
			DelveModels::BuildOnto(this, BodyRig, DelveModels::ItemModel(Item.Type), FVector(1.f), DelveModels::ItemPalette(Item), GearRig);
			bBackpack |= Item.Type == EItemType::Backpack;
		}
	}

	// Two-handed weapons are held closer to the centre of the body.
	WeaponBaseLocation = Stats.Weapon.bTwoHanded ? FVector(26.f, 14.f, 6.f) : FVector(16.f, 30.f, 0.f);
	WeaponPivot->SetRelativeLocation(WeaponBaseLocation);
	const FItemData& Main = GetEquippedItem(EGearSlot::MainHand);
	if (!Main.IsEmpty())
	{
		DelveModels::Build(this, WeaponPivot, DelveModels::ItemModel(Main.Type), FVector(1.f), DelveModels::ItemPalette(Main), WeaponRig);
		WeaponLength = DelveModels::ModelLength(DelveModels::ItemModel(Main.Type));
	}
	const FItemData& Off = GetEquippedItem(EGearSlot::OffHand);
	if (Stats.bHasShield && !Off.IsEmpty())
	{
		DelveModels::Build(this, ShieldPivot, DelveModels::ItemModel(Off.Type), FVector(1.f), DelveModels::ItemPalette(Off), ShieldRig, FVector(16.f, 0.f, 0.f));
	}
	RefreshBackGear(bBackpack);
}

void ADungeonCharacter::RefreshBackGear(bool bBackpack)
{
	// The second weapon set rides on your back, so you can see what a swap will give you: the weapon
	// slung diagonally (grip low on the right, head up over the left shoulder), a shield over it.
	BackWeaponRig.Destroy();
	BackShieldRig.Destroy();
	USceneComponent* Torso = BodyRig.Find(TEXT("Torso"));
	if (!Torso)
	{
		return;
	}
	auto Pivot = [this, Torso](TObjectPtr<USceneComponent>& Out)
	{
		if (!Out)
		{
			Out = NewObject<USceneComponent>(this);
			Out->SetMobility(EComponentMobility::Movable);
			Out->SetupAttachment(Torso);
			Out->RegisterComponent();
		}
		else if (Out->GetAttachParent() != Torso)
		{
			Out->AttachToComponent(Torso, FAttachmentTransformRules::KeepRelativeTransform);
		}
		return Out.Get();
	};
	const float BackX = bBackpack ? -32.f : -15.f;     // the back of the torso, or the back of the pack
	const FItemData& Spare = SecondSet[0];
	const FItemData& SpareOff = SecondSet[1];
	if (!Spare.IsEmpty())
	{
		const int32 Model = DelveModels::ItemModel(Spare.Type);
		const bool bLong = DelveModels::ModelLength(Model) > 120.f;
		const FVector Across = FVector(0.f, -0.45f, 0.89f).GetSafeNormal();
		USceneComponent* P = Pivot(BackWeaponPivot);
		P->SetRelativeLocation(FVector(BackX, 12.f, bLong ? -6.f : 12.f));
		P->SetRelativeRotation(FRotationMatrix::MakeFromXZ(Across, FVector(-1.f, 0.f, 0.f)).Rotator());
		DelveModels::Build(this, P, Model, FVector(1.f), DelveModels::ItemPalette(Spare), BackWeaponRig);
	}
	if (!SpareOff.IsEmpty() && Dungeon::TypeInfo(SpareOff.Type).Slot == EGearSlot::OffHand)
	{
		USceneComponent* P = Pivot(BackShieldPivot);
		P->SetRelativeLocation(FVector(BackX - (Spare.IsEmpty() ? 0.f : 6.f), 0.f, 26.f));
		P->SetRelativeRotation(FRotator(0.f, 180.f, 0.f));   // its face turned outwards
		DelveModels::Build(this, P, DelveModels::ItemModel(SpareOff.Type), FVector(1.f), DelveModels::ItemPalette(SpareOff), BackShieldRig);
	}
}

FVector ADungeonCharacter::AimArm(FName Slot, const FVector& Target)
{
	constexpr float ArmReach = DelveModels::ArmReach;
	USceneComponent* Arm = BodyRig.Find(Slot);
	const FVector Shoulder = BodyRig.RestLocation(Slot);
	if (!Arm)
	{
		return Target;
	}
	FVector Dir = Target - Shoulder;
	if (!Dir.Normalize())
	{
		Dir = FVector(0.f, 0.f, -1.f);
	}
	// The arm hangs along -Z in its own space: turn that axis toward the target, keeping its front facing forward.
	const FVector Front = FMath::Abs(FVector::DotProduct(Dir, FVector::ForwardVector)) > 0.95f ? FVector::UpVector : FVector::ForwardVector;
	Arm->SetRelativeRotation(FRotationMatrix::MakeFromZX(-Dir, Front).Rotator());
	return Shoulder + Dir * ArmReach;
}

void ADungeonCharacter::SwingLimb(FName Slot, float Pitch)
{
	if (USceneComponent* Limb = BodyRig.Find(Slot))
	{
		Limb->SetRelativeRotation(FRotator(Pitch, 0.f, 0.f));
	}
}

bool ADungeonCharacter::SpendStamina(float Amount, float Now)
{
	if (Stamina < Amount)
	{
		LastStaminaFailTime = Now;
		return false;
	}
	Stamina -= Amount;
	LastStaminaUse = Now;
	return true;
}

void ADungeonCharacter::Heal(float Amount)
{
	if (GetStatusRemaining(EPlayerStatus::Withered) > 0.f)
	{
		Amount *= 0.5f;
	}
	Health = FMath::Min(Health + Amount, GetMaxHealth());
}

// ---------------------------------------------------------------------------------------------
// Frame update

void ADungeonCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const float Now = GetWorld()->GetTimeSeconds();
	Messages.RemoveAll([Now](const FDungeonMessage& Msg) { return Now - Msg.Time > 6.f; });
	if (bDebugStamina)
	{
		Stamina = GetMaxStamina();
	}

	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC)
	{
		return;
	}
	if (GetWorld()->IsPaused())
	{
		if (IsMenuOpen())
		{
			HandleMenuInput(PC);
		}
		return;
	}

	// Fell off the island into the sea: wash back up on shore.
	if (bInTown && GetActorLocation().Z < -300.f)
	{
		TeleportTo(Dungeon::TownSpawn(), 0.f);
		AddMessage(TEXT("You splash back to shore."), FLinearColor(0.5f, 0.8f, 1.f));
	}

	if (bDead)
	{
		HandleLook(PC);
		UpdateVisuals(GetWorld()->GetDeltaSeconds(), Now);
		if (PC->WasInputKeyJustPressed(EKeys::R) || MenuPressed(PC, EMenuInput::Confirm))
		{
			if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
			{
				GM->RespawnAfterDeath();
			}
		}
		return;
	}

	if (bStaggered && Now >= StaggerEnd)
	{
		bStaggered = false;
	}

	if (IsMenuOpen())
	{
		HandleMenuInput(PC);
		bBlocking = false;
		bSprinting = false;
		GetCharacterMovement()->MaxWalkSpeed = 0.f;
	}
	else
	{
		HandleLook(PC);
		HandleActions(PC, Now);
		HandleMovement(PC, DeltaSeconds, Now);
	}

	UpdateLockOn(PC);
	UpdateAttack(DeltaSeconds, Now);
	UpdateRoll(Now);
	UpdateStamina(DeltaSeconds, Now);
	UpdateStatuses(DeltaSeconds, Now);
	UpdateInteractTarget();
	UpdateDig(Now);
	UpdateVisuals(DeltaSeconds, Now);

	// Healing over time from draughts, slow natural regeneration, and the Vigor blessing.
	if (HealPool > 0.f)
	{
		const float Step = FMath::Min(HealPool, GetMaxHealth() * 0.15f * DeltaSeconds);
		HealPool -= Step;
		Heal(Step);
	}
	if (bInTown)
	{
		Heal(GetMaxHealth() * 0.05f * DeltaSeconds);
	}
	else if (Now - LastHurtTime > 6.f)
	{
		Heal(GetMaxHealth() * 0.015f * DeltaSeconds);
	}
	if (Blessing == EBlessing::Vigor)
	{
		Heal(GetMaxHealth() * 0.01f * DeltaSeconds);
	}
	if (Stats.HealthRegenFraction > 0.f && !bInTown)
	{
		Heal(GetMaxHealth() * Stats.HealthRegenFraction * DeltaSeconds);
	}
}

void ADungeonCharacter::HandleLook(APlayerController* PC)
{
	const FDelveSettings& Settings = GetSettingsRef();
	float DeltaX = 0.f, DeltaY = 0.f;
	PC->GetInputMouseDelta(DeltaX, DeltaY);
	DeltaX *= LookSensitivity * Settings.MouseSensitivity;
	DeltaY *= LookSensitivity * Settings.MouseSensitivity;

	// Right stick: degrees per second at full tilt.
	const FVector2D Stick = DelveInput::LookAxis(PC);
	const float Dt = GetWorld()->GetDeltaSeconds();
	DeltaX += static_cast<float>(Stick.X) * 160.f * Settings.GamepadSensitivity * Dt;
	DeltaY += static_cast<float>(Stick.Y) * 110.f * Settings.GamepadSensitivity * Dt;
	if (Settings.bInvertY)
	{
		DeltaY = -DeltaY;
	}

	// Locked on: the camera holds the target, and a sideways flick of the mouse or stick switches foe.
	if (bLockedOn && LockTarget.IsValid() && !bDead)
	{
		SteerLockOn(PC, DeltaX, static_cast<float>(Stick.X), Dt);
		return;
	}

	FRotator Control = PC->GetControlRotation();
	Control.Yaw += DeltaX;
	Control.Pitch = FMath::Clamp(static_cast<float>(FRotator::NormalizeAxis(Control.Pitch)) + DeltaY, -65.f, 40.f);
	Control.Roll = 0.f;
	PC->SetControlRotation(Control);
}

FVector ADungeonCharacter::GetMoveInput(APlayerController* PC) const
{
	const FVector2D Axis = DelveInput::MoveAxis(PC, GetSettingsRef());
	const FRotator YawOnly(0.f, PC->GetControlRotation().Yaw, 0.f);
	const FRotationMatrix Basis(YawOnly);
	// Keeps analogue magnitude (a half-tilted stick walks), clamped to 1.
	FVector Move = Basis.GetUnitAxis(EAxis::X) * Axis.X + Basis.GetUnitAxis(EAxis::Y) * Axis.Y;
	return Move.Size() > 1.f ? Move.GetSafeNormal() : Move;
}

void ADungeonCharacter::HandleActions(APlayerController* PC, float Now)
{
	const FDelveSettings& Settings = GetSettingsRef();
	if (DelveInput::WasPressed(PC, Settings, EDelveAction::Pause))
	{
		OpenMenu(EDelveMenu::Pause);
		return;
	}
	if (DelveInput::WasPressed(PC, Settings, EDelveAction::Inventory))
	{
		bMapOpen = false;
		OpenMenu(EDelveMenu::Inventory);
		return;
	}
	if (DelveInput::WasPressed(PC, Settings, EDelveAction::Map) && !bInTown)
	{
		bMapOpen = !bMapOpen;
		Delve::UiSfx(this, bMapOpen ? ESfx::UiOpen : ESfx::UiClose);
	}
	if (DelveInput::WasPressed(PC, Settings, EDelveAction::Interact))
	{
		Interact();
		if (IsMenuOpen())
		{
			return;
		}
	}
	if (DelveInput::WasPressed(PC, Settings, EDelveAction::Drink))
	{
		DrinkDraught(Now);
	}

	// No fighting in town.
	if (bInTown)
	{
		bBlocking = false;
		bSprinting = DelveInput::IsDown(PC, Settings, EDelveAction::Sprint);
		if (DelveInput::WasPressed(PC, Settings, EDelveAction::Jump) && !GetCharacterMovement()->IsFalling())
		{
			Jump();
			Delve::Sfx(this, ESfx::Jump, GetActorLocation());
		}
		return;
	}

	const bool bCanAct = !bStaggered && !bRolling;

	// Lock on to the foe you're looking at (R / R3), or let go.
	if (DelveInput::WasPressed(PC, Settings, EDelveAction::LockOn))
	{
		ToggleLockOn(PC);
	}

	// Block (RMB). Raising the shield restarts the parry window.
	bWantsBlock = DelveInput::IsDown(PC, Settings, EDelveAction::Block);
	const bool bShouldBlock = bWantsBlock && bCanAct && !bAttacking && Now >= SwapUntil && Stamina > 0.f;
	if (bShouldBlock && !bBlocking)
	{
		BlockStartTime = Now;
	}
	bBlocking = bShouldBlock;

	// Dodge: block + jump (as in Valheim) or Left Alt.
	const bool bJumpPressed = DelveInput::WasPressed(PC, Settings, EDelveAction::Jump);
	if ((bJumpPressed && bWantsBlock) || DelveInput::WasPressed(PC, Settings, EDelveAction::Dodge))
	{
		StartRoll(PC, Now);
	}
	else if (bJumpPressed && bCanAct && !bAttacking && !GetCharacterMovement()->IsFalling())
	{
		if (SpendStamina(DelveHero::JumpCost, Now))
		{
			Jump();
			Delve::Sfx(this, ESfx::Jump, GetActorLocation());
		}
	}

	// Light attack (LMB) chains into a three-hit combo; pressing during a swing queues the next.
	if (DelveInput::WasPressed(PC, Settings, EDelveAction::LightAttack))
	{
		if (bAttacking && !bHeavyAttack && Now - AttackStart >= ActiveSpec.ActiveStart)
		{
			bQueuedLight = true;
		}
		else if (bCanAct)
		{
			StartAttack(false, Now);
		}
	}

	// Heavy attack (middle mouse or F).
	if (DelveInput::WasPressed(PC, Settings, EDelveAction::HeavyAttack) && bCanAct)
	{
		StartAttack(true, Now);
	}

	// Switch to the other weapon set (C / D-pad right).
	if (DelveInput::WasPressed(PC, Settings, EDelveAction::SwapWeapons) && bCanAct && !bAttacking)
	{
		SwapWeaponSets(Now, false);
	}

	bSprinting = DelveInput::IsDown(PC, Settings, EDelveAction::Sprint) && !bBlocking && !bAttacking && !bRolling && !bStaggered && Stamina > 0.f;
}

void ADungeonCharacter::HandleMovement(APlayerController* PC, float DeltaSeconds, float Now)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const FVector Input = GetMoveInput(PC);

	float Speed = Stats.Speed;
	if (Blessing == EBlessing::Swiftness)
	{
		Speed *= 1.1f;
	}
	if (GetStatusRemaining(EPlayerStatus::Chilled) > 0.f)
	{
		Speed *= 0.65f;
	}

	if (bRolling)
	{
		Speed = DelveHero::RollSpeed;
	}
	else if (bAttacking)
	{
		Speed *= 0.3f;
	}
	else if (bBlocking)
	{
		Speed *= Stats.BlockMoveMult;
	}
	else if (bSprinting && !Input.IsNearlyZero())
	{
		Speed *= DelveHero::SprintMultiplier;
		if (!bInTown)
		{
			Stamina = FMath::Max(0.f, Stamina - DelveHero::SprintCostPerSecond * DeltaSeconds);
			LastStaminaUse = Now;
		}
	}
	Move->MaxWalkSpeed = Speed;

	// Face the camera while fighting or locked on (the camera holds the target, so you face it and
	// strafe round it); face where you run otherwise, and when sprinting away from a locked foe.
	const bool bFaceCamera = (bBlocking || bAttacking || (bLockedOn && !bSprinting)) && !bRolling;
	Move->bOrientRotationToMovement = !bFaceCamera;
	Move->bUseControllerDesiredRotation = bFaceCamera;

	if (bStaggered)
	{
		return;
	}
	if (bRolling)
	{
		AddMovementInput(RollDirection);
	}
	else if (!Input.IsNearlyZero())
	{
		AddMovementInput(Input);
	}
}

void ADungeonCharacter::UpdateStamina(float DeltaSeconds, float Now)
{
	if (GetStatusRemaining(EPlayerStatus::Shocked) > 0.f)
	{
		return;
	}
	if (Now - LastStaminaUse >= DelveHero::StaminaRegenDelay)
	{
		float Rate = (bBlocking ? DelveHero::StaminaRegenPerSecond * 0.5f : DelveHero::StaminaRegenPerSecond) * Stats.StaminaRegenMult;
		if (Blessing == EBlessing::Swiftness)
		{
			Rate *= 1.25f;
		}
		if (GetStatusRemaining(EPlayerStatus::Chilled) > 0.f)
		{
			Rate *= 0.5f;
		}
		Stamina = FMath::Min(Stamina + Rate * DeltaSeconds, GetMaxStamina());
	}
}

void ADungeonCharacter::UpdateStatuses(float DeltaSeconds, float Now)
{
	float Dps = 0.f;
	if (Now < StatusUntil[static_cast<int32>(EPlayerStatus::Burning)])  Dps += BurnDps;
	if (Now < StatusUntil[static_cast<int32>(EPlayerStatus::Poisoned)]) Dps += PoisonDps; else PoisonDps = 0.f;
	if (Now < StatusUntil[static_cast<int32>(EPlayerStatus::Bleeding)]) Dps += BleedDps;
	if (Dps > 0.f && !bDead && !bDebugGod)
	{
		Health -= Dps * DeltaSeconds;
		if (FRunStats* RunStats = Delve::ActiveRun(this))
		{
			RunStats->DamageTaken += Dps * DeltaSeconds;
		}
		if (Health <= 0.f)
		{
			// Whatever ticked you down last gets the credit.
			if (Now < StatusUntil[static_cast<int32>(EPlayerStatus::Burning)] && BurnDps > 0.f)          LastHurtBy = TEXT("flames");
			else if (Now < StatusUntil[static_cast<int32>(EPlayerStatus::Poisoned)] && PoisonDps > 0.f) LastHurtBy = TEXT("poison");
			else                                                                                         LastHurtBy = TEXT("blood loss");
			Health = 0.f;
			Die();
		}
	}
}
