#include "DungeonCharacter.h"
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
	// Weapon pivot poses: the sword lies along the pivot's +X axis.
	const FRotator RestPose(55.f, 15.f, 0.f);


	const FVector ShieldRestLocation(4.f, -30.f, 12.f);

	constexpr float RollDuration = 0.55f;
	constexpr float RollIFrameStart = 0.04f;
	constexpr float RollIFrameEnd = 0.42f;
	constexpr float RollSpeed = 950.f;
	constexpr float RollCost = 20.f;
	constexpr float JumpCost = 8.f;
	constexpr float SprintCostPerSecond = 14.f;
	constexpr float SprintMultiplier = 1.6f;
	constexpr float StaminaRegenPerSecond = 32.f;
	constexpr float StaminaRegenDelay = 1.0f;
	constexpr float DoorInteractRange = 400.f;
	constexpr int32 MaxDraughts = 10;
	constexpr int32 EquippedPayload = 1000;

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

	/** "a Bone Warden" style name for whatever hurt you (projectiles are owned by their shooter). */
	FString DescribeAttacker(const AActor* Attacker)
	{
		if (const ADungeonEnemy* Enemy = Cast<ADungeonEnemy>(Attacker))
		{
			return Enemy->IsBoss() ? Enemy->GetDisplayName() : TEXT("a ") + Enemy->GetDisplayName();
		}
		return TEXT("an unseen foe");
	}

	FLinearColor ItemColor(const FItemData& Item)
	{
		if (Item.IsEmpty())
		{
			return FLinearColor(0.45f, 0.45f, 0.45f);
		}
		return Item.IsMagical() ? Dungeon::ItemAccentColor(Item)
			: FMath::Lerp(Dungeon::TierColor(Dungeon::TierOf(Item.Level)), FLinearColor::White, 0.35f);
	}
}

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
	WeaponPivot->SetRelativeRotation(RestPose);

	ShieldPivot = CreateDefaultSubobject<USceneComponent>(TEXT("ShieldPivot"));
	ShieldPivot->SetupAttachment(UpperBody);
	ShieldPivot->SetRelativeLocation(ShieldRestLocation);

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
		if (SpendStamina(JumpCost, Now))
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
		Speed = RollSpeed;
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
		Speed *= SprintMultiplier;
		if (!bInTown)
		{
			Stamina = FMath::Max(0.f, Stamina - SprintCostPerSecond * DeltaSeconds);
			LastStaminaUse = Now;
		}
	}
	Move->MaxWalkSpeed = Speed;

	// Face the camera while fighting; face where you run otherwise.
	const bool bFaceCamera = (bBlocking || bAttacking) && !bRolling;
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
	if (Now - LastStaminaUse >= StaminaRegenDelay)
	{
		float Rate = (bBlocking ? StaminaRegenPerSecond * 0.5f : StaminaRegenPerSecond) * Stats.StaminaRegenMult;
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

	// Swings snap toward where the camera is looking.
	if (const AController* C = GetController())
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
	if (!SpendStamina(RollCost, Now))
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
	if (T >= RollDuration)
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
		if (T >= RollIFrameStart && T <= RollIFrameEnd)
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

// ---------------------------------------------------------------------------------------------
// Visuals

void ADungeonCharacter::UpdateVisuals(float DeltaSeconds, float Now)
{
	// Layers, from the ground up: locomotion (stride, bob, lean, banking), then actions on top
	// (attacks, blocking, drinking, digging), then reactions (flinches, stagger, landing), and
	// finally the special full-body moves (dodge roll, death) which override the rest.
	const bool bThrust = Stats.Weapon.bThrust;
	const FRotator Rest = bThrust ? FRotator(25.f, 0.f, 0.f) : RestPose;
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
	FVector ShieldLoc = ShieldRestLocation;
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
		const float A = FMath::Clamp((Now - RollStart) / RollDuration, 0.f, 1.f);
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

// ---------------------------------------------------------------------------------------------
// Interaction

void ADungeonCharacter::UpdateInteractTarget()
{
	InteractDoor.Reset();
	InteractThing.Reset();
	InteractPickup.Reset();
	float Best = 1.f; // distance relative to each target's interaction radius

	// Gear lying on the ground.
	for (TActorIterator<ADungeonPickup> It(GetWorld()); It; ++It)
	{
		if (It->GetPickupType() != EPickupType::Gear)
		{
			continue;
		}
		const float Score = static_cast<float>(FVector::Dist2D(It->GetActorLocation(), GetActorLocation())) / 170.f;
		if (Score < Best && FMath::Abs(It->GetActorLocation().Z - GetActorLocation().Z) < 300.f)
		{
			Best = Score;
			InteractPickup = *It;
		}
	}

	for (TActorIterator<ADungeonInteractable> It(GetWorld()); It; ++It)
	{
		const float Distance = static_cast<float>(FVector::Dist2D(It->GetActorLocation(), GetActorLocation()));
		const float Score = Distance / FMath::Max(It->GetRadius(), 1.f);
		if (Score < Best && !It->GetPrompt(this).IsEmpty() && FMath::Abs(It->GetActorLocation().Z - GetActorLocation().Z) < 500.f)
		{
			Best = Score;
			InteractThing = *It;
			InteractPickup.Reset();
		}
	}
	if (!bInTown)
	{
		for (TActorIterator<ADungeonDoor> It(GetWorld()); It; ++It)
		{
			if (!It->IsLocked())
			{
				continue;
			}
			const float Score = static_cast<float>(FVector::Dist2D(It->GetActorLocation(), GetActorLocation())) / DoorInteractRange;
			if (Score < Best)
			{
				Best = Score;
				InteractDoor = *It;
				InteractThing.Reset();
				InteractPickup.Reset();
			}
		}
	}
}

FString ADungeonCharacter::GetInteractPrompt(FLinearColor& OutColor) const
{
	if (bDead || IsMenuOpen())
	{
		return FString();
	}
	if (const ADungeonPickup* Pickup = InteractPickup.Get())
	{
		const FItemData& Item = Pickup->GetItem();
		OutColor = ItemColor(Item);
		return FString::Printf(TEXT("[%s]  Pick up %s%s"), *DelveInput::Hint(GetSettingsRef(), EDelveAction::Interact), *Dungeon::ItemName(Item), IsPackFull() ? TEXT("   (pack full)") : TEXT(""));
	}
	if (const ADungeonInteractable* Thing = InteractThing.Get())
	{
		OutColor = Thing->GetKind() == EInteractKind::Portal ? FLinearColor(0.8f, 0.6f, 1.f) : FLinearColor(1.f, 0.92f, 0.7f);
		// Prompts are written with [E]; show whatever Interact is actually bound to.
		return Thing->GetPrompt(this).Replace(TEXT("[E]"), *FString::Printf(TEXT("[%s]"), *DelveInput::Hint(GetSettingsRef(), EDelveAction::Interact)));
	}
	if (const ADungeonDoor* Door = InteractDoor.Get())
	{
		const int32 Key = Door->GetKeyIndex();
		OutColor = Dungeon::KeyColor(Key);
		return HasKey(Key)
			? FString::Printf(TEXT("[%s]  Unseal the gate with the %s key"), *DelveInput::Hint(GetSettingsRef(), EDelveAction::Interact), *Dungeon::KeyName(Key))
			: FString::Printf(TEXT("Sealed gate  -  requires the %s key"), *Dungeon::KeyName(Key));
	}
	return FString();
}

void ADungeonCharacter::Interact()
{
	if (ADungeonPickup* Pickup = InteractPickup.Get())
	{
		PickUpGear(Pickup);
		return;
	}
	if (ADungeonInteractable* Thing = InteractThing.Get())
	{
		Thing->Interact(this);
		return;
	}
	ADungeonDoor* Door = InteractDoor.Get();
	if (!Door)
	{
		return;
	}
	const int32 Key = Door->GetKeyIndex();
	if (HasKey(Key))
	{
		ConsumeKey(Key);
		Door->Unlock();
		Delve::Sfx(this, ESfx::GateUnlock, Door->GetActorLocation());
		AddMessage(FString::Printf(TEXT("The %s seal breaks. The gate grinds open."), *Dungeon::KeyName(Key)), Dungeon::KeyColor(Key));
	}
	else
	{
		AddMessage(FString::Printf(TEXT("You need the %s key."), *Dungeon::KeyName(Key)), Dungeon::KeyColor(Key));
		Delve::UiSfx(this, ESfx::UiError);
	}
}

// ---------------------------------------------------------------------------------------------
// Loot

EGearSlot ADungeonCharacter::TargetSlotFor(const FItemData& Item) const
{
	if (Item.Type == EItemType::Ring)
	{
		// Fill an empty ring slot first, otherwise replace the weaker ring.
		const FItemData& R1 = GetEquippedItem(EGearSlot::Ring1);
		const FItemData& R2 = GetEquippedItem(EGearSlot::Ring2);
		if (R1.IsEmpty()) return EGearSlot::Ring1;
		if (R2.IsEmpty()) return EGearSlot::Ring2;
		return R2.Level < R1.Level ? EGearSlot::Ring2 : EGearSlot::Ring1;
	}
	return Dungeon::TypeInfo(Item.Type).Slot;
}

bool ADungeonCharacter::EquipItem(FItemData Item, int32 FromPackIndex)
{
	if (Item.IsEmpty())
	{
		return false;
	}
	const bool bWeapon = Dungeon::TypeInfo(Item.Type).bWeapon;
	const bool bTwoHander = bWeapon && Dungeon::WeaponProfile(Item.Type).bTwoHanded;
	if (Dungeon::IsShield(Item.Type) && Stats.Weapon.bTwoHanded)
	{
		AddMessage(TEXT("You're holding a two-handed weapon - equip a one-handed weapon first."), FLinearColor(0.9f, 0.7f, 0.5f));
		return false;
	}

	const EGearSlot Slot = TargetSlotFor(Item);

	// Make sure whatever comes off will fit in the pack (a smaller backpack shrinks it).
	{
		TArray<FItemData> After = Equipped;
		int32 ComingOff = After[static_cast<int32>(Slot)].IsEmpty() ? 0 : 1;
		After[static_cast<int32>(Slot)] = Item;
		if (bTwoHander && !After[static_cast<int32>(EGearSlot::OffHand)].IsEmpty())
		{
			++ComingOff;
			After[static_cast<int32>(EGearSlot::OffHand)] = FItemData();
		}
		const int32 Freed = (Pack.IsValidIndex(FromPackIndex) && !Pack[FromPackIndex].IsEmpty()) ? 1 : 0;
		if (GetPackCount() - Freed + ComingOff > Dungeon::ComputeStats(After).PackCapacity)
		{
			AddMessage(TEXT("Not enough room in your pack for what you'd take off."), FLinearColor(1.f, 0.6f, 0.4f));
			return false;
		}
	}

	const float OldMaxHealth = GetMaxHealth();
	const bool bFromPack = Pack.IsValidIndex(FromPackIndex);
	if (bFromPack)
	{
		Pack[FromPackIndex] = FItemData();
	}

	// Whatever comes off goes into the pack. It was already yours, so it is safe.
	TArray<FItemData> Displaced;
	FItemData& SlotItem = Equipped[static_cast<int32>(Slot)];
	if (!SlotItem.IsEmpty())
	{
		Displaced.Add(SlotItem);
	}
	Item.bUnbanked = false; // worn gear stays with you even if you fall
	SlotItem = Item;
	if (bTwoHander)
	{
		FItemData& Off = Equipped[static_cast<int32>(EGearSlot::OffHand)];
		if (!Off.IsEmpty())
		{
			Displaced.Add(Off);
			Off = FItemData();
		}
	}
	RecalcStats();
	FitPackToCapacity();
	// What comes off lands in the cell the new item came from, so swapping feels natural.
	for (FItemData& Old : Displaced)
	{
		Old.bUnbanked = false;
		if (bFromPack && Pack.IsValidIndex(FromPackIndex) && Pack[FromPackIndex].IsEmpty())
		{
			Pack[FromPackIndex] = Old;
		}
		else
		{
			AddToPack(Old);
		}
	}

	Health += FMath::Max(0.f, GetMaxHealth() - OldMaxHealth);
	ClampVitals();
	RefreshGearVisuals();
	Delve::UiSfx(this, ESfx::Equip);
	AddMessage(FString::Printf(TEXT("Equipped %s  (%s)"), *Dungeon::ItemName(Item), *Dungeon::ItemStatText(Item)), ItemColor(Item));
	return true;
}

bool ADungeonCharacter::CollectItem(const FItemData& InItem, bool bKeepBankState)
{
	if (IsPackFull())
	{
		return false;
	}
	FItemData Item = InItem;
	if (!bKeepBankState)
	{
		Item.bUnbanked = !bInTown; // expedition finds are only yours once you bring them home
	}
	AddToPack(Item);
	const FString Name = Dungeon::ItemName(Item);
	if (Item.IsRare())
	{
		AddMessage(FString::Printf(TEXT("A rare find: %s!"), *Name), Dungeon::ItemAccentColor(Item));
	}
	else
	{
		AddMessage(FString::Printf(TEXT("Picked up %s  (%dg)"), *Name, Dungeon::ItemValue(Item)), FLinearColor(0.75f, 0.75f, 0.75f));
	}
	return true;
}

bool ADungeonCharacter::PickUpGear(ADungeonPickup* Pickup)
{
	if (!Pickup || Pickup->GetPickupType() != EPickupType::Gear)
	{
		return false;
	}
	if (!CollectItem(Pickup->GetItem(), Pickup->IsPlayerDropped()))
	{
		AddMessage(FString::Printf(TEXT("Your pack is full (%d/%d). Drop something (I, then X) or find a bigger backpack."), GetPackCount(), GetPackCapacity()),
			FLinearColor(1.f, 0.6f, 0.4f));
		Delve::UiSfx(this, ESfx::UiError);
		return false;
	}
	Delve::Sfx(this, ESfx::GearPickup, GetActorLocation());
	Pickup->Destroy();
	return true;
}

bool ADungeonCharacter::UnequipSlot(EGearSlot Slot)
{
	FItemData& Item = Equipped[static_cast<int32>(Slot)];
	if (Item.IsEmpty())
	{
		return false;
	}
	TArray<FItemData> After = Equipped;
	After[static_cast<int32>(Slot)] = FItemData();
	if (GetPackCount() + 1 > Dungeon::ComputeStats(After).PackCapacity)
	{
		AddMessage(Slot == EGearSlot::Back
			? TEXT("Your pack is too full to take the backpack off.")
			: TEXT("No room in your pack."), FLinearColor(1.f, 0.6f, 0.4f));
		return false;
	}
	AddMessage(FString::Printf(TEXT("Unequipped %s"), *Dungeon::ItemName(Item)), FLinearColor(0.8f, 0.8f, 0.8f));
	Delve::UiSfx(this, ESfx::Unequip);
	FItemData Removed = Item;
	Removed.bUnbanked = false;
	Item = FItemData();
	RecalcStats();
	FitPackToCapacity();
	AddToPack(Removed);
	ClampVitals();
	RefreshGearVisuals();
	return true;
}

void ADungeonCharacter::DropFromPack(int32 PackIndex)
{
	if (!Pack.IsValidIndex(PackIndex) || Pack[PackIndex].IsEmpty())
	{
		return;
	}
	const FItemData Item = Pack[PackIndex];
	Pack[PackIndex] = FItemData();
	Delve::UiSfx(this, ESfx::ItemDrop);
	if (HeldContainer == 0 && HeldIndex == PackIndex)
	{
		HeldContainer = HeldIndex = INDEX_NONE;
	}

	// Drop it on the ground in front of you, where you can pick it up again later.
	FVector Spot = GetActorLocation() + GetActorForwardVector() * 110.f;
	Spot.Z = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ADungeonPickup* Dropped = GetWorld()->SpawnActor<ADungeonPickup>(ADungeonPickup::StaticClass(), Spot, FRotator::ZeroRotator, Params))
	{
		Dropped->InitPickup(EPickupType::Gear, Item, 0, INDEX_NONE);
		Dropped->SetPlayerDropped(true);
		if (!bInTown)
		{
			// Belongs to this dungeon: cleared away with the floor.
			if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
			{
				if (ADungeonGenerator* Gen = GM->GetGenerator())
				{
					Gen->TrackActor(Dropped);
				}
			}
		}
	}
	AddMessage(FString::Printf(TEXT("Dropped %s"), *Dungeon::ItemName(Item)), FLinearColor(0.7f, 0.7f, 0.7f));
}

void ADungeonCharacter::SortContainer(TArray<FItemData>& Items, int32 Capacity)
{
	// Group by where it's worn, then by kind, best first; empty cells go to the end.
	TArray<FItemData> Filled;
	for (const FItemData& Item : Items)
	{
		if (!Item.IsEmpty())
		{
			Filled.Add(Item);
		}
	}
	Filled.StableSort([](const FItemData& A, const FItemData& B)
	{
		const int32 SA = static_cast<int32>(Dungeon::TypeInfo(A.Type).Slot);
		const int32 SB = static_cast<int32>(Dungeon::TypeInfo(B.Type).Slot);
		if (SA != SB) return SA < SB;
		if (A.Type != B.Type) return static_cast<int32>(A.Type) < static_cast<int32>(B.Type);
		return A.Level > B.Level;
	});
	const int32 Size = Items.Num();
	Items.Reset();
	for (const FItemData& Item : Filled)
	{
		Items.Add(Item);
	}
	while (Items.Num() < FMath::Max(Size, Capacity))
	{
		Items.Add(FItemData());
	}
	HeldContainer = HeldIndex = INDEX_NONE;
}

int32 ADungeonCharacter::FindFreeSlot(const TArray<FItemData>& Items, int32 Capacity)
{
	for (int32 i = 0; i < Capacity && i < Items.Num(); ++i)
	{
		if (Items[i].IsEmpty())
		{
			return i;
		}
	}
	return INDEX_NONE;
}

int32 ADungeonCharacter::GetPackCount() const
{
	int32 Count = 0;
	for (const FItemData& Item : Pack)
	{
		Count += Item.IsEmpty() ? 0 : 1;
	}
	return Count;
}

int32 ADungeonCharacter::GetBankCount() const
{
	int32 Count = 0;
	for (const FItemData& Item : Bank)
	{
		Count += Item.IsEmpty() ? 0 : 1;
	}
	return Count;
}

int32 ADungeonCharacter::AddToPack(const FItemData& Item)
{
	const int32 Slot = FindFreeSlot(Pack, Stats.PackCapacity);
	if (Slot != INDEX_NONE)
	{
		Pack[Slot] = Item;
	}
	return Slot;
}

void ADungeonCharacter::FitPackToCapacity()
{
	const int32 Capacity = Stats.PackCapacity;
	while (Pack.Num() < Capacity)
	{
		Pack.Add(FItemData());
	}
	// If the pack shrank, move anything from the lost cells into free ones below.
	for (int32 i = Capacity; i < Pack.Num(); ++i)
	{
		if (!Pack[i].IsEmpty())
		{
			const int32 Free = FindFreeSlot(Pack, Capacity);
			if (Free != INDEX_NONE)
			{
				Pack[Free] = Pack[i];
				Pack[i] = FItemData();
			}
		}
	}
	// Trim empty cells beyond capacity (anything that couldn't move stays, never lost).
	while (Pack.Num() > Capacity && Pack.Last().IsEmpty())
	{
		Pack.Pop();
	}
	if (HeldContainer == 0 && !Pack.IsValidIndex(HeldIndex))
	{
		HeldContainer = HeldIndex = INDEX_NONE;
	}
}

void ADungeonCharacter::EnsureBankSize()
{
	while (Bank.Num() < Dungeon::BankCapacity)
	{
		Bank.Add(FItemData());
	}
}

void ADungeonCharacter::GrabOrPlace(int32 Container, int32 Index)
{
	Delve::UiSfx(this, ESfx::UiConfirm, 0.7f);
	TArray<FItemData>& Target = ContainerArray(Container);
	if (!Target.IsValidIndex(Index))
	{
		return;
	}
	if (HeldContainer == INDEX_NONE)
	{
		if (!Target[Index].IsEmpty())
		{
			HeldContainer = Container;
			HeldIndex = Index;
		}
		return;
	}
	TArray<FItemData>& Source = ContainerArray(HeldContainer);
	if (Source.IsValidIndex(HeldIndex))
	{
		// Swap: dropping onto an occupied cell trades places, onto an empty one just moves.
		const FItemData Moving = Source[HeldIndex];
		Source[HeldIndex] = Target[Index];
		Target[Index] = Moving;
	}
	HeldContainer = HeldIndex = INDEX_NONE;
}

int32 ADungeonCharacter::MoveGridCursor(int32& Index, int32 Cells, int32 Cols, int32 DX, int32 DY)
{
	const int32 Col = Index % Cols;
	if (DX < 0 && Col == 0) return -1;
	if (DX > 0 && (Col == Cols - 1 || Index + 1 >= Cells)) return 1;
	const int32 Next = Index + DX + DY * Cols;
	if (Next >= 0 && Next < Cells)
	{
		Index = Next;
	}
	return 0;
}

const FItemData* ADungeonCharacter::GetBankSelection() const
{
	const TArray<FItemData>& Items = BankPanel == 0 ? Pack : Bank;
	const int32 Index = BankPanel == 0 ? BankPackIndex : BankIndex;
	return Items.IsValidIndex(Index) && !Items[Index].IsEmpty() ? &Items[Index] : nullptr;
}

void ADungeonCharacter::HandleBankInput(APlayerController* PC)
{
	if (MenuPressed(PC, EMenuInput::Back) || DelveInput::WasPressed(PC, GetSettingsRef(), EDelveAction::Inventory))
	{
		HeldContainer = HeldIndex = INDEX_NONE;
		CloseMenu();
		return;
	}

	auto Move = [this](int32 DX, int32 DY)
	{
		int32& Index = BankPanel == 0 ? BankPackIndex : BankIndex;
		const int32 Cells = BankPanel == 0 ? Pack.Num() : Bank.Num();
		const int32 Exit = MoveGridCursor(Index, Cells, Dungeon::PackGridCols, DX, DY);
		if (Exit > 0 && BankPanel == 0)
		{
			// Right edge of the pack: over to the bank, same row.
			BankPanel = 1;
			BankIndex = FMath::Min((BankPackIndex / Dungeon::PackGridCols) * Dungeon::PackGridCols, Bank.Num() - 1);
		}
		else if (Exit < 0 && BankPanel == 1)
		{
			BankPanel = 0;
			BankPackIndex = FMath::Min((BankIndex / Dungeon::PackGridCols) * Dungeon::PackGridCols + Dungeon::PackGridCols - 1, Pack.Num() - 1);
		}
	};
	if (MenuPressed(PC, EMenuInput::Up))    Move(0, -1);
	if (MenuPressed(PC, EMenuInput::Down))  Move(0, 1);
	if (MenuPressed(PC, EMenuInput::Left))  Move(-1, 0);
	if (MenuPressed(PC, EMenuInput::Right)) Move(1, 0);

	bool bChanged = false;
	const int32 Cursor = BankPanel == 0 ? BankPackIndex : BankIndex;

	// E: send the item to the other side (deposit / withdraw).
	if (PC->WasInputKeyJustPressed(EKeys::E) || PC->WasInputKeyJustPressed(EKeys::Enter) || DelveInput::MenuPadPressed(PC, EMenuInput::Confirm))
	{
		TArray<FItemData>& From = ContainerArray(BankPanel);
		TArray<FItemData>& To = ContainerArray(1 - BankPanel);
		const int32 ToCapacity = BankPanel == 0 ? Dungeon::BankCapacity : GetPackCapacity();
		if (From.IsValidIndex(Cursor) && !From[Cursor].IsEmpty())
		{
			const int32 Free = FindFreeSlot(To, ToCapacity);
			if (Free == INDEX_NONE)
			{
				AddMessage(BankPanel == 0 ? TEXT("The bank is full.") : TEXT("Your pack is full."), FLinearColor(1.f, 0.6f, 0.4f));
			}
			else
			{
				To[Free] = From[Cursor];
				To[Free].bUnbanked = false;
				From[Cursor] = FItemData();
				HeldContainer = HeldIndex = INDEX_NONE;
				bChanged = true;
			}
		}
	}
	// F: pick up / put down to rearrange freely, within or across the two grids.
	if (MenuPressed(PC, EMenuInput::Grab) || PC->WasInputKeyJustPressed(EKeys::SpaceBar))
	{
		GrabOrPlace(BankPanel, Cursor);
		bChanged = true;
	}
	// Q: deposit everything in the pack.
	if (MenuPressed(PC, EMenuInput::Alt))
	{
		int32 Moved = 0;
		for (FItemData& Item : Pack)
		{
			if (Item.IsEmpty())
			{
				continue;
			}
			const int32 Free = FindFreeSlot(Bank, Dungeon::BankCapacity);
			if (Free == INDEX_NONE)
			{
				break;
			}
			Bank[Free] = Item;
			Bank[Free].bUnbanked = false;
			Item = FItemData();
			++Moved;
		}
		HeldContainer = HeldIndex = INDEX_NONE;
		AddMessage(FString::Printf(TEXT("Deposited %d items"), Moved), FLinearColor(1.f, 0.85f, 0.4f));
		bChanged = true;
	}
	// R: sort whichever side the cursor is on.
	if (MenuPressed(PC, EMenuInput::Sort))
	{
		if (BankPanel == 0)
		{
			SortPack();
		}
		else
		{
			SortContainer(Bank, Dungeon::BankCapacity);
		}
		bChanged = true;
	}

	BankPackIndex = FMath::Clamp(BankPackIndex, 0, FMath::Max(0, Pack.Num() - 1));
	BankIndex = FMath::Clamp(BankIndex, 0, FMath::Max(0, Bank.Num() - 1));
	if (bChanged)
	{
		SaveIfInTown();
	}
}

const FItemData* ADungeonCharacter::GetInventorySelection() const
{
	if (InvPanel == 0)
	{
		const int32 Slot = Dungeon::EquipGridSlot(InvEquipCell);
		if (Equipped.IsValidIndex(Slot) && !Equipped[Slot].IsEmpty())
		{
			return &Equipped[Slot];
		}
		return nullptr;
	}
	return Pack.IsValidIndex(InvPackIndex) && !Pack[InvPackIndex].IsEmpty() ? &Pack[InvPackIndex] : nullptr;
}

// ---- Shops and the anvil ----------------------------------------------------------------------

int32 ADungeonCharacter::GetSpendableGold() const
{
	return bInTown ? Gold : Gold + HaulGold;
}

bool ADungeonCharacter::SpendGold(int32 Cost)
{
	if (GetSpendableGold() < Cost)
	{
		return false;
	}
	if (!bInTown)
	{
		// Down here the haul goes first: it's the coin you're carrying.
		const int32 FromHaul = FMath::Min(HaulGold, Cost);
		HaulGold -= FromHaul;
		Cost -= FromHaul;
	}
	Gold -= Cost;
	return true;
}

void ADungeonCharacter::ReceiveSaleGold(int32 Amount)
{
	// Sold in the dungeon, it's haul like any other gold you find: only yours once you're home.
	if (bInTown)
	{
		Gold += Amount;
	}
	else
	{
		HaulGold += Amount;
	}
}

int32 ADungeonCharacter::GetShopSellPrice(const FItemData& Item) const
{
	if (Item.IsEmpty())
	{
		return 0;
	}
	const int32 Value = Dungeon::ItemValue(Item);
	return ActiveMenu == EDelveMenu::Trader ? DelveTrade::SellPrice(Value) : Value;
}

void ADungeonCharacter::GetShopWares(TArray<FShopWare>& Out) const
{
	Out.Reset();
	const ADungeonGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ADungeonGameMode>() : nullptr;
	const FLinearColor Dim(0.55f, 0.55f, 0.55f);
	const bool bTrader = ActiveMenu == EDelveMenu::Trader;

	FShopWare Draught;
	Draught.Action = EMenuAction::BuyDraught;
	Draught.Label = TEXT("Healing draught");
	if (bTrader)
	{
		const int32 Price = GM ? GM->GetTraderDraughtPrice() : 30;
		const int32 Stock = GM ? GM->GetTraderStock() : 0;
		Draught.Right = Stock > 0 ? FString::Printf(TEXT("%dg   (%d left)"), Price, Stock) : FString(TEXT("sold out"));
		Draught.bAvailable = Stock > 0 && Draughts < MaxDraughts && GetSpendableGold() >= Price;
		Draught.Note = FString::Printf(TEXT("Dearer than in town, but town is a long way up. You carry %d of %d."), Draughts, MaxDraughts);
	}
	else
	{
		const int32 Price = GM ? GM->GetDraughtCost() : 20;
		Draught.Right = FString::Printf(TEXT("%dg"), Price);
		Draught.bAvailable = Draughts < MaxDraughts && Gold >= Price;
		Draught.Note = FString::Printf(TEXT("Restores health. You carry %d of %d."), Draughts, MaxDraughts);
	}
	Draught.Color = Draught.bAvailable ? FLinearColor(1.f, 0.55f, 0.55f) : Dim;
	Out.Add(Draught);

	int32 PlainValue = 0;
	int32 PlainCount = 0;
	for (const FItemData& Item : Pack)
	{
		if (!Item.IsEmpty() && !Item.IsMagical())
		{
			PlainValue += GetShopSellPrice(Item);
			++PlainCount;
		}
	}
	FShopWare SellPlain;
	SellPlain.Action = EMenuAction::SellAllPlain;
	SellPlain.Label = TEXT("Sell all plain gear");
	SellPlain.Right = FString::Printf(TEXT("+%dg"), PlainValue);
	SellPlain.bAvailable = PlainCount > 0;
	SellPlain.Color = SellPlain.bAvailable ? FLinearColor(1.f, 0.85f, 0.4f) : Dim;
	SellPlain.Note = bTrader
		? FString::Printf(TEXT("%d plain items from your pack, at half their worth. The coin joins your haul (lost if you fall)."), PlainCount)
		: FString::Printf(TEXT("%d plain items from your pack. Magical gear is kept: sell it one piece at a time."), PlainCount);
	Out.Add(SellPlain);
}

bool ADungeonCharacter::BuyDraught()
{
	ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>();
	const bool bTrader = ActiveMenu == EDelveMenu::Trader;
	const int32 Cost = bTrader ? (GM ? GM->GetTraderDraughtPrice() : 30) : (GM ? GM->GetDraughtCost() : 20);
	if (bTrader && (!GM || GM->GetTraderStock() <= 0))
	{
		AddMessage(TEXT("The wanderer has no draughts left."), FLinearColor(0.8f, 0.8f, 0.8f));
		Delve::UiSfx(this, ESfx::UiError);
		return false;
	}
	if (Draughts >= MaxDraughts)
	{
		AddMessage(TEXT("You can't carry any more draughts."), FLinearColor(0.8f, 0.8f, 0.8f));
		Delve::UiSfx(this, ESfx::UiError);
		return false;
	}
	if (!SpendGold(Cost))
	{
		AddMessage(TEXT("Not enough gold."), FLinearColor(1.f, 0.5f, 0.4f));
		Delve::UiSfx(this, ESfx::UiError);
		return false;
	}
	++Draughts;
	if (bTrader)
	{
		GM->TakeTraderDraught();
	}
	Delve::UiSfx(this, ESfx::Coin);
	AddMessage(FString::Printf(TEXT("Bought a healing draught (-%dg)"), Cost), FLinearColor(1.f, 0.85f, 0.4f));
	SaveIfInTown();
	return true;
}

void ADungeonCharacter::SellAllPlain()
{
	int32 Earned = 0;
	int32 Count = 0;
	for (FItemData& Item : Pack)
	{
		if (!Item.IsEmpty() && !Item.IsMagical())
		{
			Earned += GetShopSellPrice(Item);
			++Count;
			Item = FItemData();
		}
	}
	ReceiveSaleGold(Earned);
	Delve::UiSfx(this, Count > 0 ? ESfx::Coin : ESfx::UiError);
	AddMessage(FString::Printf(TEXT("Sold %d items for %d gold"), Count, Earned), FLinearColor(1.f, 0.85f, 0.4f));
	SaveIfInTown();
}

bool ADungeonCharacter::SellPackItem(int32 Index)
{
	if (!Pack.IsValidIndex(Index) || Pack[Index].IsEmpty())
	{
		return false;
	}
	const int32 Price = GetShopSellPrice(Pack[Index]);
	AddMessage(FString::Printf(TEXT("Sold %s for %d gold"), *Dungeon::ItemName(Pack[Index]), Price), FLinearColor(1.f, 0.85f, 0.4f));
	ReceiveSaleGold(Price);
	Pack[Index] = FItemData();
	Delve::UiSfx(this, ESfx::Coin);
	SaveIfInTown();
	return true;
}

int32 ADungeonCharacter::GetTemperCost(const FItemData& Item) const
{
	const ADungeonGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ADungeonGameMode>() : nullptr;
	if (Item.IsEmpty() || Item.Level + 1 > Dungeon::TemperCap(GM ? GM->GetDeepestFloor() : 1))
	{
		return INDEX_NONE;
	}
	return Dungeon::TemperCost(Item);
}

bool ADungeonCharacter::TemperItem(FItemData& Item, bool bWorn)
{
	if (Item.IsEmpty())
	{
		return false;
	}
	const int32 Cost = GetTemperCost(Item);
	if (Cost == INDEX_NONE)
	{
		AddMessage(TEXT("Hadda: \"I can't work metal you've never seen. Go deeper first.\""), FLinearColor(0.9f, 0.7f, 0.5f));
		Delve::UiSfx(this, ESfx::UiError);
		return false;
	}
	if (!SpendGold(Cost))
	{
		AddMessage(TEXT("Not enough gold."), FLinearColor(1.f, 0.5f, 0.4f));
		Delve::UiSfx(this, ESfx::UiError);
		return false;
	}
	Item.Level += 1;
	if (bWorn)
	{
		RecalcStats();
		FitPackToCapacity(); // a tempered backpack holds more
		RefreshGearVisuals();
		Health = GetMaxHealth();
		Stamina = GetMaxStamina();
	}
	AddMessage(FString::Printf(TEXT("Hadda hammers it into a %s"), *Dungeon::ItemName(Item)), ItemColor(Item));
	Delve::UiSfx(this, ESfx::Anvil);
	SaveIfInTown();
	return true;
}

const FItemData* ADungeonCharacter::GetShopSelection() const
{
	return InvPanel == 1 && Pack.IsValidIndex(InvPackIndex) && !Pack[InvPackIndex].IsEmpty() ? &Pack[InvPackIndex] : nullptr;
}

const FItemData* ADungeonCharacter::GetForgeSelection() const
{
	if (InvPanel == 2)
	{
		return SecondSet.IsValidIndex(MenuCell) && !SecondSet[MenuCell].IsEmpty() ? &SecondSet[MenuCell] : nullptr;
	}
	return GetInventorySelection();
}

FItemData* ADungeonCharacter::GetForgeSelectionMutable()
{
	return const_cast<FItemData*>(GetForgeSelection());
}

void ADungeonCharacter::MoveShopCursor(int32 DX, int32 DY)
{
	if (InvPanel == 0)
	{
		Delve::UiSfx(this, ESfx::UiMove);
		TArray<FShopWare> Wares;
		GetShopWares(Wares);
		if (DX > 0)
		{
			InvPanel = 1;   // across into the pack
			InvPackIndex = FMath::Clamp(InvPackIndex, 0, FMath::Max(0, Pack.Num() - 1));
		}
		else if (DY != 0)
		{
			MenuCell = FMath::Clamp(MenuCell + DY, 0, FMath::Max(0, Wares.Num() - 1));
		}
		return;
	}
	MoveInventoryCursor(DX, DY);   // off the pack's left edge lands back on panel 0: the wares
}

void ADungeonCharacter::HandleShopInput(APlayerController* PC)
{
	if (MenuPressed(PC, EMenuInput::Back))
	{
		CloseMenu();
		return;
	}
	if (MenuPressed(PC, EMenuInput::Up))    MoveShopCursor(0, -1);
	if (MenuPressed(PC, EMenuInput::Down))  MoveShopCursor(0, 1);
	if (MenuPressed(PC, EMenuInput::Left))  MoveShopCursor(-1, 0);
	if (MenuPressed(PC, EMenuInput::Right)) MoveShopCursor(1, 0);
	if (MenuPressed(PC, EMenuInput::Confirm))
	{
		if (InvPanel == 0)
		{
			TArray<FShopWare> Wares;
			GetShopWares(Wares);
			if (Wares.IsValidIndex(MenuCell))
			{
				if (Wares[MenuCell].Action == EMenuAction::BuyDraught)
				{
					BuyDraught();
				}
				else if (Wares[MenuCell].Action == EMenuAction::SellAllPlain)
				{
					SellAllPlain();
				}
			}
		}
		else if (!SellPackItem(InvPackIndex))
		{
			Delve::UiSfx(this, ESfx::UiError);
		}
	}
}

void ADungeonCharacter::MoveForgeCursor(int32 DX, int32 DY)
{
	using namespace Dungeon;
	if (InvPanel == 2)
	{
		// The second weapon set, two cells under the doll.
		Delve::UiSfx(this, ESfx::UiMove);
		if (DY < 0)
		{
			InvPanel = 0;
			const int32 Col = MenuCell == 0 ? 0 : 1;
			for (int32 Row = EquipGridRows - 1; Row >= 0; --Row)
			{
				if (EquipGridSlot(Row * EquipGridCols + Col) != INDEX_NONE)
				{
					InvEquipCell = Row * EquipGridCols + Col;
					break;
				}
			}
		}
		else if (DX > 0)
		{
			if (MenuCell == 0)
			{
				MenuCell = 1;
			}
			else
			{
				InvPanel = 1;
				InvPackIndex = FMath::Clamp((EquipGridRows - 1) * PackGridCols, 0, FMath::Max(0, Pack.Num() - 1));
			}
		}
		else if (DX < 0)
		{
			MenuCell = 0;
		}
		return;
	}
	if (InvPanel == 0 && DY > 0)
	{
		// Below the doll's last cell in this column: down to the second set.
		const int32 Col = InvEquipCell % EquipGridCols;
		bool bBelow = false;
		for (int32 Row = InvEquipCell / EquipGridCols + 1; Row < EquipGridRows; ++Row)
		{
			bBelow |= EquipGridSlot(Row * EquipGridCols + Col) != INDEX_NONE;
		}
		if (!bBelow)
		{
			Delve::UiSfx(this, ESfx::UiMove);
			InvPanel = 2;
			MenuCell = Col == 0 ? 0 : 1;
			return;
		}
	}
	MoveInventoryCursor(DX, DY);
}

void ADungeonCharacter::HandleForgeInput(APlayerController* PC)
{
	if (MenuPressed(PC, EMenuInput::Back))
	{
		CloseMenu();
		return;
	}
	if (MenuPressed(PC, EMenuInput::Up))    MoveForgeCursor(0, -1);
	if (MenuPressed(PC, EMenuInput::Down))  MoveForgeCursor(0, 1);
	if (MenuPressed(PC, EMenuInput::Left))  MoveForgeCursor(-1, 0);
	if (MenuPressed(PC, EMenuInput::Right)) MoveForgeCursor(1, 0);
	if (MenuPressed(PC, EMenuInput::Confirm))
	{
		if (FItemData* Item = GetForgeSelectionMutable())
		{
			TemperItem(*Item, InvPanel == 0);
		}
		else
		{
			Delve::UiSfx(this, ESfx::UiError);
		}
	}
}

void ADungeonCharacter::MoveInventoryCursor(int32 DX, int32 DY)
{
	Delve::UiSfx(this, ESfx::UiMove);
	using namespace Dungeon;
	if (InvPanel == 0)
	{
		const int32 Col = InvEquipCell % EquipGridCols;
		const int32 Row = InvEquipCell / EquipGridCols;
		if (DX != 0)
		{
			int32 C = Col + DX;
			while (C >= 0 && C < EquipGridCols && EquipGridSlot(Row * EquipGridCols + C) == INDEX_NONE)
			{
				C += DX;
			}
			if (C >= EquipGridCols)
			{
				// Off the right edge of the doll: into the pack, at the same height.
				InvPanel = 1;
				const int32 Cells = Pack.Num();
				InvPackIndex = FMath::Clamp(Row * PackGridCols, 0, FMath::Max(0, Cells - 1));
			}
			else if (C >= 0)
			{
				InvEquipCell = Row * EquipGridCols + C;
			}
		}
		if (DY != 0)
		{
			int32 R = Row + DY;
			while (R >= 0 && R < EquipGridRows && EquipGridSlot(R * EquipGridCols + Col) == INDEX_NONE)
			{
				R += DY;
			}
			if (R >= 0 && R < EquipGridRows)
			{
				InvEquipCell = R * EquipGridCols + Col;
			}
		}
		return;
	}

	const int32 Cells = Pack.Num();
	const int32 Col = InvPackIndex % PackGridCols;
	if (DX < 0 && Col == 0)
	{
		// Off the left edge of the pack: back to the doll's right-hand column.
		InvPanel = 0;
		const int32 Row = FMath::Min(InvPackIndex / PackGridCols, EquipGridRows - 1);
		int32 C = EquipGridCols - 1;
		while (C > 0 && EquipGridSlot(Row * EquipGridCols + C) == INDEX_NONE)
		{
			--C;
		}
		InvEquipCell = Row * EquipGridCols + C;
		return;
	}
	if (DX > 0 && Col == PackGridCols - 1)
	{
		return;
	}
	const int32 Next = InvPackIndex + DX + DY * PackGridCols;
	if (Next >= 0 && Next < Cells)
	{
		InvPackIndex = Next;
	}
}

void ADungeonCharacter::HandleInventoryInput(APlayerController* PC)
{
	if (MenuPressed(PC, EMenuInput::Back) || DelveInput::WasPressed(PC, GetSettingsRef(), EDelveAction::Inventory))
	{
		HeldContainer = HeldIndex = INDEX_NONE;
		CloseMenu();
		return;
	}
	if (MenuPressed(PC, EMenuInput::Up))    MoveInventoryCursor(0, -1);
	if (MenuPressed(PC, EMenuInput::Down))  MoveInventoryCursor(0, 1);
	if (MenuPressed(PC, EMenuInput::Left))  MoveInventoryCursor(-1, 0);
	if (MenuPressed(PC, EMenuInput::Right)) MoveInventoryCursor(1, 0);

	bool bChanged = false;
	if (MenuPressed(PC, EMenuInput::SwapSet))
	{
		bChanged |= SwapWeaponSets(GetWorld()->GetTimeSeconds(), true);
	}
	if (MenuPressed(PC, EMenuInput::Confirm))
	{
		if (InvPanel == 0)
		{
			const int32 Slot = Dungeon::EquipGridSlot(InvEquipCell);
			bChanged = Slot != INDEX_NONE && UnequipSlot(static_cast<EGearSlot>(Slot));
		}
		else if (Pack.IsValidIndex(InvPackIndex) && !Pack[InvPackIndex].IsEmpty())
		{
			HeldContainer = HeldIndex = INDEX_NONE;
			bChanged = EquipItem(Pack[InvPackIndex], InvPackIndex);
		}
	}
	// F: pick up / put down to rearrange the pack freely.
	if (MenuPressed(PC, EMenuInput::Grab) && InvPanel == 1)
	{
		GrabOrPlace(0, InvPackIndex);
		bChanged = true;
	}
	if (MenuPressed(PC, EMenuInput::Drop) && InvPanel == 1 && Pack.IsValidIndex(InvPackIndex) && !Pack[InvPackIndex].IsEmpty())
	{
		DropFromPack(InvPackIndex);
		bChanged = true;
	}
	if (MenuPressed(PC, EMenuInput::Sort))
	{
		SortPack();
		bChanged = true;
	}

	const int32 Cells = Pack.Num();
	InvPackIndex = FMath::Clamp(InvPackIndex, 0, FMath::Max(0, Cells - 1));
	if (bChanged)
	{
		SaveIfInTown();
	}
}

bool ADungeonCharacter::TryCollect(ADungeonPickup* Pickup)
{
	if (!Pickup || bDead)
	{
		return false;
	}

	switch (Pickup->GetPickupType())
	{
	case EPickupType::Gear:
		return false; // picked up deliberately with E (see PickUpGear)

	case EPickupType::Gold:
		Delve::Sfx(this, ESfx::GoldPickup, GetActorLocation());
		if (bInTown)
		{
			Gold += Pickup->GetAmount();
		}
		else
		{
			HaulGold += Pickup->GetAmount();
		}
		return true;

	case EPickupType::Draught:
		if (Draughts >= MaxDraughts)
		{
			return false;
		}
		++Draughts;
		Delve::Sfx(this, ESfx::DraughtPickup, GetActorLocation());
		AddMessage(TEXT("Picked up a healing draught"), FLinearColor(1.f, 0.4f, 0.45f));
		return true;

	case EPickupType::Key:
	{
		const int32 KeyIndex = Pickup->GetKeyIndex();
		Keys.Add(KeyIndex);
		Delve::Sfx(this, ESfx::KeyPickup, GetActorLocation());
		AddMessage(FString::Printf(TEXT("Picked up the %s key"), *Dungeon::KeyName(KeyIndex)), Dungeon::KeyColor(KeyIndex));
		return true;
	}
	}
	return false;
}

void ADungeonCharacter::GatherLoot(const TArray<FItemData>& Items, int32 InGold, int32 InDraughts, TArray<FItemData>& OutLeftovers)
{
	OutLeftovers.Reset();
	int32 Taken = 0;
	for (const FItemData& Item : Items)
	{
		if (CollectItem(Item))
		{
			++Taken;
		}
		else
		{
			OutLeftovers.Add(Item);
		}
	}
	HaulGold += InGold;
	Draughts = FMath::Min(Draughts + InDraughts, MaxDraughts);
	if (InGold > 0 || Taken > 0)
	{
		Delve::Sfx(this, ESfx::GoldPickup, GetActorLocation());
		Delve::Sfx(this, ESfx::GearPickup, GetActorLocation());
		AddMessage(FString::Printf(TEXT("You gather from the hoard: %d items and %d gold"), Taken, InGold), FLinearColor(1.f, 0.8f, 0.3f));
	}
	if (OutLeftovers.Num() > 0)
	{
		AddMessage(FString::Printf(TEXT("Your pack is full - %d items remain in the hoard."), OutLeftovers.Num()), FLinearColor(1.f, 0.6f, 0.4f));
	}
}

void ADungeonCharacter::ReceiveBlessing()
{
	Blessing = static_cast<EBlessing>(FMath::RandRange(1, 4));
	Delve::UiSfx(this, ESfx::ShrineBless);
	Health = GetMaxHealth();
	AddMessage(GetBlessingText(), FLinearColor(1.f, 0.9f, 0.55f));
}

// ---------------------------------------------------------------------------------------------
// Run flow and profile

void ADungeonCharacter::TeleportTo(const FVector& Location, float Yaw)
{
	SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
	SetActorRotation(FRotator(0.f, Yaw, 0.f));
	GetCharacterMovement()->StopMovementImmediately();
	if (AController* C = GetController())
	{
		C->SetControlRotation(FRotator(-15.f, Yaw, 0.f));
	}
}

TArray<FItemData> ADungeonCharacter::GetEquippedForSave() const
{
	TArray<FItemData> Out = Equipped;
	Out.Append(SecondSet);
	return Out;
}

bool ADungeonCharacter::SwapWeaponSets(float Now, bool bFromMenu)
{
	if (bDead || (!bFromMenu && (bAttacking || bRolling || bStaggered || Now < SwapUntil)))
	{
		return false;
	}
	FItemData& Main = Equipped[static_cast<int32>(EGearSlot::MainHand)];
	FItemData& Off = Equipped[static_cast<int32>(EGearSlot::OffHand)];
	if (Main.IsEmpty() && Off.IsEmpty() && SecondSet[0].IsEmpty() && SecondSet[1].IsEmpty())
	{
		Delve::UiSfx(this, ESfx::UiError);
		return false;
	}
	// Both sets were valid when they were in hand (a two-hander never shares a set with a shield),
	// so swapping them whole keeps them valid.
	const FItemData OldMain = Main;
	const FItemData OldOff = Off;
	Main = SecondSet[0];
	Off = SecondSet[1];
	SecondSet[0] = OldMain;
	SecondSet[1] = OldOff;

	RecalcStats();
	RefreshGearVisuals();
	Health = FMath::Min(Health, GetMaxHealth());
	Stamina = FMath::Min(Stamina, GetMaxStamina());
	ComboIndex = 0;
	bQueuedLight = false;
	bBlocking = false;
	if (!bFromMenu)
	{
		SwapUntil = Now + 0.4f;   // a moment to draw the other weapons: can't strike or block yet
		Delve::Sfx(this, ESfx::Equip, GetActorLocation());
	}
	else
	{
		Delve::UiSfx(this, ESfx::Equip);
	}

	FString Held = Main.IsEmpty() ? FString(TEXT("bare hands")) : Dungeon::ItemName(Main);
	if (!Off.IsEmpty())
	{
		Held += TEXT(" and ") + Dungeon::ItemName(Off);
	}
	AddMessage(TEXT("Switched to ") + Held, Main.IsEmpty() ? FLinearColor(0.8f, 0.8f, 0.8f) : ItemColor(Main));
	if (Main.IsEmpty() && Off.IsEmpty())
	{
		AddMessage(TEXT("This set is empty: whatever you equip now fills it"), FLinearColor(0.75f, 0.75f, 0.75f));
	}
	return true;
}

void ADungeonCharacter::GiveStarterKit()
{
	for (FItemData& Item : Equipped)
	{
		Item = FItemData();
	}
	for (FItemData& Item : SecondSet)
	{
		Item = FItemData();
	}
	// Wood 1 everything you'd walk out of the house with.
	Equipped[static_cast<int32>(EGearSlot::MainHand)] = Dungeon::MakeItem(EItemType::Longsword, 0, 0.f);
	Equipped[static_cast<int32>(EGearSlot::OffHand)] = Dungeon::MakeItem(EItemType::SmallShield, 0, 0.f);
	Equipped[static_cast<int32>(EGearSlot::Body)] = Dungeon::MakeItem(EItemType::ChainArmour, 0, 0.f);
	Equipped[static_cast<int32>(EGearSlot::Feet)] = Dungeon::MakeItem(EItemType::Boots, 0, 0.f);
	Equipped[static_cast<int32>(EGearSlot::Back)] = Dungeon::MakeItem(EItemType::Backpack, 0, 0.f);
	Pack.Reset();
	Bank.Reset();
	Gold = 25;
	Draughts = 3;
	RecalcStats();
	FitPackToCapacity();
	EnsureBankSize();
	RefreshGearVisuals();
	Health = GetMaxHealth();
	Stamina = GetMaxStamina();
}

void ADungeonCharacter::ApplyProfile(int32 InGold, int32 InDraughts, const TArray<FItemData>& InEquipped, const TArray<FItemData>& InPack, const TArray<FItemData>& InBank)
{
	Gold = InGold;
	Draughts = InDraughts;
	for (int32 s = 0; s < Dungeon::NumGearSlots; ++s)
	{
		Equipped[s] = InEquipped.IsValidIndex(s) ? InEquipped[s] : FItemData();
		if (!Equipped[s].IsEmpty() && !Dungeon::FitsSlot(Equipped[s].Type, static_cast<EGearSlot>(s)))
		{
			Equipped[s] = FItemData(); // ignore anything malformed
		}
		Equipped[s].bUnbanked = false;
	}
	// The second weapon set is saved after the worn gear (older saves simply don't have one).
	for (int32 i = 0; i < 2; ++i)
	{
		const int32 From = Dungeon::NumGearSlots + i;
		const EGearSlot Slot = i == 0 ? EGearSlot::MainHand : EGearSlot::OffHand;
		SecondSet[i] = InEquipped.IsValidIndex(From) ? InEquipped[From] : FItemData();
		if (!SecondSet[i].IsEmpty() && !Dungeon::FitsSlot(SecondSet[i].Type, Slot))
		{
			SecondSet[i] = FItemData();
		}
		SecondSet[i].bUnbanked = false;
	}
	if (!SecondSet[0].IsEmpty() && Dungeon::WeaponProfile(SecondSet[0].Type).bTwoHanded && !SecondSet[1].IsEmpty())
	{
		SecondSet[1] = FItemData();   // malformed: a two-hander can't share a set with a shield
	}
	Pack = InPack;   // cell layout is preserved, gaps and all
	for (FItemData& Item : Pack)
	{
		Item.bUnbanked = false;
	}
	Bank = InBank;
	EnsureBankSize();
	RecalcStats();
	FitPackToCapacity();
	RefreshGearVisuals();
	Health = GetMaxHealth();
	Stamina = GetMaxStamina();
}

void ADungeonCharacter::OnEnterDungeon()
{
	bInTown = false;
	Keys.Reset();
	HaulGold = 0;
	Blessing = EBlessing::None;
	CloseMenu();
	AddMessage(TEXT("The stairwell twists shut behind you. The dungeon has changed again."), FLinearColor(0.7f, 0.85f, 1.f));
}

void ADungeonCharacter::OnNewFloor(int32 Floor)
{
	Keys.Reset();        // keys never leave their floor
	Blessing = EBlessing::None;
	if (Floor > 1)
	{
		Heal(GetMaxHealth() * 0.3f);
		Stamina = GetMaxStamina();
	}
	FString Theme;
	if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
	{
		Theme = GM->GetThemeName();
	}
	AddMessage(FString::Printf(TEXT("Floor %d: %s"), Floor, *Theme), FLinearColor(0.8f, 0.6f, 1.f));
}

void ADungeonCharacter::ArriveInTown(bool bDied, bool bFirstArrival)
{
	bInTown = true;
	bMapOpen = false;
	Keys.Reset();
	Blessing = EBlessing::None;
	HealPool = 0.f;
	for (float& Until : StatusUntil)
	{
		Until = 0.f;
	}
	CloseMenu();

	int32 HaulItems = 0;
	for (const FItemData& Item : Pack)
	{
		HaulItems += Item.bUnbanked ? 1 : 0;
	}

	if (bDied)
	{
		// Death costs you everything you found on this expedition (equipped gear is kept).
		for (FItemData& Item : Pack)
		{
			if (Item.bUnbanked)
			{
				Item = FItemData();
			}
		}
		const int32 LostGold = HaulGold;
		HaulGold = 0;
		bDead = false;
		bStaggered = bRolling = bAttacking = false;
		GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		VisualRoot->SetRelativeRotation(FRotator::ZeroRotator);
		AddMessage(TEXT("You wake by the hearth of the Salted Lantern. Someone dragged you out."), FLinearColor(1.f, 0.75f, 0.5f));
		if (HaulItems > 0 || LostGold > 0)
		{
			AddMessage(FString::Printf(TEXT("The dungeon kept your haul: %d items and %d gold."), HaulItems, LostGold), FLinearColor(1.f, 0.4f, 0.4f));
		}
	}
	else if (!bFirstArrival)
	{
		for (FItemData& Item : Pack)
		{
			Item.bUnbanked = false;
		}
		AddMessage(FString::Printf(TEXT("Home to Lanternrest with %d items and %d gold."), HaulItems, HaulGold), FLinearColor(1.f, 0.85f, 0.4f));
		Gold += HaulGold;
		HaulGold = 0;
	}
	else
	{
		AddMessage(TEXT("Welcome to Lanternrest. The Shifting Dungeon waits beyond the north gate."), FLinearColor(1.f, 0.9f, 0.6f));
	}

	Health = GetMaxHealth();
	Stamina = GetMaxStamina();
	TeleportTo(Dungeon::TownSpawn(), 0.f);
}

void ADungeonCharacter::SaveIfInTown()
{
	if (!bInTown)
	{
		return;
	}
	if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
	{
		GM->SaveProfile();
	}
}

// ---------------------------------------------------------------------------------------------
// Menus

void ADungeonCharacter::OpenMenu(EDelveMenu Menu)
{
	if (bDead)
	{
		return;
	}
	const bool bWasOpen = ActiveMenu != EDelveMenu::None;
	ActiveMenu = Menu;
	bMapOpen = false;
	MenuOpenRealTime = GetWorld()->GetRealTimeSeconds();
	MenuIndex = 0;
	HeldContainer = HeldIndex = INDEX_NONE;
	bCapturingKey = false;
	SetGamePaused(IsPauseMenu());
	Delve::UiSfx(this, bWasOpen ? ESfx::UiConfirm : ESfx::UiOpen);
	if (Menu == EDelveMenu::Bank)
	{
		EnsureBankSize();
		BankPanel = 0;
		BankPackIndex = 0;
		BankIndex = 0;
	}
	if (Menu == EDelveMenu::Inventory)
	{
		InvPanel = 1;
		InvPackIndex = 0;
		InvEquipCell = 7; // body
	}
	if (Menu == EDelveMenu::Merchant || Menu == EDelveMenu::Trader)
	{
		InvPanel = 0;      // the wares
		MenuCell = 0;
		InvPackIndex = 0;
	}
	if (Menu == EDelveMenu::Blacksmith)
	{
		InvPanel = 0;
		InvEquipCell = 6;  // main hand
		InvPackIndex = 0;
		MenuCell = 0;
	}
	TArray<FMenuEntry> Entries;
	BuildMenuEntries(Entries);
	while (Entries.IsValidIndex(MenuIndex) && !Entries[MenuIndex].bSelectable)
	{
		++MenuIndex;
	}
	bBlocking = false;
	bAttacking = false;
}

void ADungeonCharacter::CloseMenu()
{
	if (ActiveMenu != EDelveMenu::None)
	{
		Delve::UiSfx(this, ESfx::UiClose);
	}
	ActiveMenu = EDelveMenu::None;
	bCapturingKey = false;
	SetGamePaused(false);
}

void ADungeonCharacter::SetGamePaused(bool bPaused)
{
	if (UGameplayStatics::IsGamePaused(this) != bPaused)
	{
		UGameplayStatics::SetGamePaused(this, bPaused);
	}
}

const FDelveSettings& ADungeonCharacter::GetSettingsRef() const
{
	static const FDelveSettings Defaults;
	const ADungeonGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ADungeonGameMode>() : nullptr;
	return GM ? GM->GetSettings() : Defaults;
}

bool ADungeonCharacter::MenuPressed(const APlayerController* PC, EMenuInput Input) const
{
	return DelveInput::MenuKeyPressed(PC, Input) || DelveInput::MenuPadPressed(PC, Input);
}

void ADungeonCharacter::ApplySettings(const FDelveSettings& InSettings)
{
	Camera->SetFieldOfView(InSettings.FieldOfView);
}

void ADungeonCharacter::HandleKeyCapture(APlayerController* PC)
{
	// The press that opened the capture is still "just pressed" on the first frame, so wait one.
	if (!bCaptureArmed)
	{
		bCaptureArmed = true;
		return;
	}
	TArray<FMenuEntry> Entries;
	BuildMenuEntries(Entries);
	if (!Entries.IsValidIndex(MenuIndex) || Entries[MenuIndex].Action != EMenuAction::Rebind)
	{
		bCapturingKey = false;
		return;
	}
	ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>();
	if (!GM)
	{
		bCapturingKey = false;
		return;
	}
	const int32 Action = Entries[MenuIndex].Payload;
	// Escape cancels (except on the pause row, where it's a sensible key); Delete clears the binding.
	if (PC->WasInputKeyJustPressed(EKeys::Escape) && static_cast<EDelveAction>(Action) != EDelveAction::Pause && ControlColumn != FDelveSettings::GamepadColumn)
	{
		bCapturingKey = false;
		Delve::UiSfx(this, ESfx::UiBack);
		return;
	}
	if (PC->WasInputKeyJustPressed(EKeys::Delete))
	{
		GM->EditSettings().Bindings[Action][ControlColumn] = FKey();
		GM->SettingsChanged();
		bCapturingKey = false;
		Delve::UiSfx(this, ESfx::UiBack);
		return;
	}
	FKey Pressed;
	if (DelveInput::CaptureKey(PC, ControlColumn, Pressed))
	{
		// A key can only do one job: take it off anything else first.
		for (int32 a = 0; a < static_cast<int32>(EDelveAction::Num); ++a)
		{
			for (int32 c = 0; c < FDelveSettings::NumColumns; ++c)
			{
				if (GM->EditSettings().Bindings[a][c] == Pressed)
				{
					GM->EditSettings().Bindings[a][c] = FKey();
				}
			}
		}
		GM->EditSettings().Bindings[Action][ControlColumn] = Pressed;
		GM->SettingsChanged();
		bCapturingKey = false;
		Delve::UiSfx(this, ESfx::UiConfirm);
	}
}

void ADungeonCharacter::HandleMenuInput(APlayerController* PC)
{
	if (ActiveMenu == EDelveMenu::RunSummary)
	{
		// Any confirm or back closes it, once the numbers have had a moment to count up.
		const bool bReady = GetWorld()->GetRealTimeSeconds() - MenuOpenRealTime > 0.4f;
		if (bReady && (MenuPressed(PC, EMenuInput::Confirm) || MenuPressed(PC, EMenuInput::Back)
			|| DelveInput::WasPressed(PC, GetSettingsRef(), EDelveAction::Pause)))
		{
			CloseMenu();
		}
		return;
	}
	if (ActiveMenu == EDelveMenu::Inventory)
	{
		HandleInventoryInput(PC);
		return;
	}
	if (ActiveMenu == EDelveMenu::Bank)
	{
		HandleBankInput(PC);
		return;
	}
	if (ActiveMenu == EDelveMenu::Merchant || ActiveMenu == EDelveMenu::Trader)
	{
		HandleShopInput(PC);
		return;
	}
	if (ActiveMenu == EDelveMenu::Blacksmith)
	{
		HandleForgeInput(PC);
		return;
	}
	TArray<FMenuEntry> Entries;
	BuildMenuEntries(Entries);
	if (Entries.Num() == 0)
	{
		CloseMenu();
		return;
	}

	auto Step = [&](int32 Delta)
	{
		for (int32 Tries = 0; Tries < Entries.Num(); ++Tries)
		{
			MenuIndex = (MenuIndex + Delta + Entries.Num()) % Entries.Num();
			if (Entries[MenuIndex].bSelectable)
			{
				return;
			}
		}
	};

	MenuIndex = FMath::Clamp(MenuIndex, 0, Entries.Num() - 1);
	if (!Entries[MenuIndex].bSelectable)
	{
		Step(1);
	}

	if (bCapturingKey)
	{
		HandleKeyCapture(PC);
		return;
	}
	if (MenuPressed(PC, EMenuInput::Up))
	{
		Step(-1);
		Delve::UiSfx(this, ESfx::UiMove);
	}
	if (MenuPressed(PC, EMenuInput::Down))
	{
		Step(1);
		Delve::UiSfx(this, ESfx::UiMove);
	}
	if (MenuPressed(PC, EMenuInput::Back) || (ActiveMenu == EDelveMenu::Pause && DelveInput::WasPressed(PC, GetSettingsRef(), EDelveAction::Pause)))
	{
		// Settings and controls step back to the pause menu; everything else closes.
		if (ActiveMenu == EDelveMenu::Settings || ActiveMenu == EDelveMenu::Controls)
		{
			OpenMenu(EDelveMenu::Pause);
		}
		else
		{
			CloseMenu();
		}
		return;
	}
	const FMenuEntry& Current = Entries[MenuIndex];
	const int32 Horizontal = MenuPressed(PC, EMenuInput::Right) ? 1 : MenuPressed(PC, EMenuInput::Left) ? -1 : 0;
	if (Horizontal != 0)
	{
		if (Current.Action == EMenuAction::Setting)
		{
			if (ADungeonGameMode* Mode = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
			{
				Mode->EditSettings().AdjustSetting(static_cast<ESettingId>(Current.Payload), Horizontal);
				Mode->SettingsChanged();
				Delve::UiSfx(this, ESfx::UiMove);
			}
		}
		else if (Current.Action == EMenuAction::Rebind)
		{
			ControlColumn = (ControlColumn + Horizontal + FDelveSettings::NumColumns) % FDelveSettings::NumColumns;
			Delve::UiSfx(this, ESfx::UiMove);
		}
	}
	if (MenuPressed(PC, EMenuInput::Confirm))
	{
		ConfirmMenuEntry(Entries[MenuIndex]);
	}
}

void ADungeonCharacter::ConfirmMenuEntry(const FMenuEntry& Entry)
{
	ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>();

	switch (Entry.Action)
	{
	case EMenuAction::Close:
	case EMenuAction::Resume:
		CloseMenu();
		break;

	case EMenuAction::OpenSettings:
		OpenMenu(EDelveMenu::Settings);
		break;

	case EMenuAction::OpenControls:
		OpenMenu(EDelveMenu::Controls);
		ControlColumn = 0;
		break;

	case EMenuAction::BackToPause:
		OpenMenu(EDelveMenu::Pause);
		break;

	case EMenuAction::QuitGame:
		if (GM && GM->IsInTown())
		{
			GM->SaveProfile(true);
		}
		SetGamePaused(false);
		UKismetSystemLibrary::QuitGame(this, Cast<APlayerController>(GetController()), EQuitPreference::Quit, false);
		break;

	case EMenuAction::Setting:
		if (GM)
		{
			GM->EditSettings().AdjustSetting(static_cast<ESettingId>(Entry.Payload), 1);
			GM->SettingsChanged();
		}
		break;

	case EMenuAction::Rebind:
		bCapturingKey = true;
		bCaptureArmed = false;
		break;

	case EMenuAction::ResetControls:
		if (GM)
		{
			GM->EditSettings().ResetControls();
			GM->SettingsChanged();
			AddMessage(TEXT("Controls reset to defaults."), FLinearColor(0.8f, 0.85f, 1.f));
		}
		break;

	case EMenuAction::ResetSettings:
		if (GM)
		{
			GM->EditSettings().ResetOptions();
			GM->SettingsChanged();
			AddMessage(TEXT("Settings reset to defaults."), FLinearColor(0.8f, 0.85f, 1.f));
		}
		break;

	case EMenuAction::Rest:
		Health = GetMaxHealth();
		Stamina = GetMaxStamina();
		AddMessage(TEXT("You rest by the hearth and feel restored. (Progress saved.)"), FLinearColor(1.f, 0.8f, 0.5f));
		Delve::UiSfx(this, ESfx::ShrineBless, 0.6f);
		SaveIfInTown();
		break;

	case EMenuAction::BuyDraught:
		BuyDraught();
		break;

	case EMenuAction::SellAllPlain:
		SellAllPlain();
		break;

	case EMenuAction::SellItem:
		SellPackItem(Entry.Payload);
		break;

	case EMenuAction::Temper:
		if (Equipped.IsValidIndex(Entry.Payload - EquippedPayload))
		{
			TemperItem(Equipped[Entry.Payload - EquippedPayload], true);
		}
		break;

	case EMenuAction::EnterDungeon:
		CloseMenu();
		if (GM)
		{
			GM->EnterDungeon();
		}
		break;

	case EMenuAction::EquipItem:
		if (Pack.IsValidIndex(Entry.Payload))
		{
			EquipItem(Pack[Entry.Payload], Entry.Payload);
			SaveIfInTown();
		}
		break;

	default:
		break;
	}
}

FString ADungeonCharacter::GetMenuTitle() const
{
	switch (ActiveMenu)
	{
	case EDelveMenu::Inventory:  return TEXT("Inventory");
	case EDelveMenu::Inn:        return TEXT("The Salted Lantern");
	case EDelveMenu::Merchant:   return TEXT("Brine & Barter");
	case EDelveMenu::Blacksmith: return TEXT("Hadda's Anvil");
	case EDelveMenu::Trader:     return TEXT("The Wanderer's Cart");
	case EDelveMenu::Gate:       return TEXT("The Shifting Dungeon");
	case EDelveMenu::Bank:       return TEXT("Lanternrest Strongroom");
	case EDelveMenu::Pause:      return TEXT("Paused");
	case EDelveMenu::Settings:   return TEXT("Settings");
	case EDelveMenu::Controls:   return TEXT("Controls");
	default:                     return FString();
	}
}

FString ADungeonCharacter::GetMenuSubtitle() const
{
	switch (ActiveMenu)
	{
	case EDelveMenu::Inventory:
		return bInTown
			? FString::Printf(TEXT("Gold %d     Healing draughts %d     Pack %d/%d"), Gold, Draughts, GetPackCount(), GetPackCapacity())
			: FString::Printf(TEXT("Gold %d  (+%d haul, lost if you fall)     Draughts %d     Pack %d/%d"), Gold, HaulGold, Draughts, GetPackCount(), GetPackCapacity());
	case EDelveMenu::Inn:        return TEXT("Innkeeper Maren: \"Sit, warm up. The dungeon will still be hungry tomorrow.\"");
	case EDelveMenu::Merchant:   return FString::Printf(TEXT("Trader Osk: \"Anything that glints, I'll buy.\"     Your gold: %d"), Gold);
	case EDelveMenu::Trader:     return FString::Printf(TEXT("The wanderer: \"Not many get this far. Fewer still come back. I'll pay half, mind.\"     Gold %d  (+%d haul)"), Gold, HaulGold);
	case EDelveMenu::Blacksmith: return FString::Printf(TEXT("Smith Hadda: \"Bring me gold and I'll make that steel sing.\"     Your gold: %d"), Gold);
	case EDelveMenu::Gate:       return TEXT("Cold air breathes up from the stairwell. It never smells the same twice.");
	case EDelveMenu::Bank:       return FString::Printf(TEXT("Banker Ilse: \"Safe as the bedrock.\"     Stored %d / %d     Pack %d / %d"), GetBankCount(), Dungeon::BankCapacity, GetPackCount(), GetPackCapacity());
	case EDelveMenu::Pause:      return TEXT("The dungeon holds its breath.");
	case EDelveMenu::Settings:   return TEXT("Left / right to change. Changes are saved straight away.");
	case EDelveMenu::Controls:
		return bCapturingKey
			? TEXT("Press the new key or button.   Esc cancels, Delete clears.")
			: TEXT("Up / down to pick an action, left / right to pick a column, E or Pad A to rebind.");
	default:                     return FString();
	}
}

int32 ADungeonCharacter::GetHaulItemCount() const
{
	int32 Count = 0;
	for (const FItemData& Item : Pack)
	{
		Count += (!Item.IsEmpty() && Item.bUnbanked) ? 1 : 0;
	}
	return Count;
}

FString ADungeonCharacter::GetMenuFooter() const
{
	switch (ActiveMenu)
	{
	case EDelveMenu::Inventory: return TEXT("WASD / D-pad move    E (A) equip / unequip    F (X) pick up / place    X (Y) drop    R (RB) sort    I (B) close");
	case EDelveMenu::Merchant:
	case EDelveMenu::Trader:    return TEXT("WASD / D-pad move    E (A) buy / sell    Tab (B) close");
	case EDelveMenu::Blacksmith: return TEXT("WASD / D-pad move    E (A) temper    Tab (B) close");
	case EDelveMenu::Bank:      return TEXT("WASD / D-pad move    E (A) deposit / withdraw    F (X) pick up / place    Q (LB) deposit all    R (RB) sort    Tab (B) close");
	case EDelveMenu::Settings:  return TEXT("W/S select    A/D change    Tab (B) back");
	case EDelveMenu::Controls:  return TEXT("W/S action    A/D column    E (A) rebind    Tab (B) back");
	case EDelveMenu::Pause:     return TEXT("W/S select    E (A) confirm    Esc (B) resume");
	default:                    return TEXT("W/S select    E (A) confirm    Tab (B) close");
	}
}

const FItemData* ADungeonCharacter::GetPreviewItem(const FMenuEntry& Entry) const
{
	if (Entry.Payload >= EquippedPayload && Equipped.IsValidIndex(Entry.Payload - EquippedPayload))
	{
		return &Equipped[Entry.Payload - EquippedPayload];
	}
	if ((Entry.Action == EMenuAction::EquipItem || Entry.Action == EMenuAction::SellItem) && Pack.IsValidIndex(Entry.Payload) && !Pack[Entry.Payload].IsEmpty())
	{
		return &Pack[Entry.Payload];
	}
	return nullptr;
}

void ADungeonCharacter::BuildMenuEntries(TArray<FMenuEntry>& Out) const
{
	Out.Reset();
	const ADungeonGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ADungeonGameMode>() : nullptr;
	const FLinearColor Info(0.65f, 0.65f, 0.65f);
	const FLinearColor Header(0.95f, 0.85f, 0.6f);

	auto Add = [&Out](const FString& Label, const FString& Right, const FLinearColor& Color, bool bSelectable, EMenuAction Action, int32 Payload)
	{
		FMenuEntry E;
		E.Label = Label; E.Right = Right; E.Color = Color; E.bSelectable = bSelectable; E.Action = Action; E.Payload = Payload;
		Out.Add(E);
	};

	switch (ActiveMenu)
	{
	case EDelveMenu::Pause:
		Add(TEXT("Resume"), FString(), FLinearColor::White, true, EMenuAction::Resume, INDEX_NONE);
		Add(TEXT("Settings"), TEXT("sound, camera, display"), FLinearColor::White, true, EMenuAction::OpenSettings, INDEX_NONE);
		Add(TEXT("Controls"), TEXT("rebind keys and buttons"), FLinearColor::White, true, EMenuAction::OpenControls, INDEX_NONE);
		Add(FString(), FString(), Info, false, EMenuAction::None, INDEX_NONE);
		if (GM)
		{
			Add(GM->IsInTown() ? FString(TEXT("In Lanternrest")) : FString::Printf(TEXT("Floor %d  -  %s"), GM->GetFloor(), *GM->GetThemeName()), FString(), Info, false, EMenuAction::None, INDEX_NONE);
			if (!GM->IsInTown())
			{
				Add(FString::Printf(TEXT("Unbanked haul: %d gold and %d items (lost if you fall)"), HaulGold, GetHaulItemCount()), FString(), Info, false, EMenuAction::None, INDEX_NONE);
			}
		}
		Add(FString(), FString(), Info, false, EMenuAction::None, INDEX_NONE);
		Add(TEXT("Quit game"), GM && GM->IsInTown() ? TEXT("progress is saved") : TEXT("your unbanked haul will be lost"), FLinearColor(1.f, 0.7f, 0.6f), true, EMenuAction::QuitGame, INDEX_NONE);
		break;

	case EDelveMenu::Settings:
		if (GM)
		{
			for (int32 i = 0; i < static_cast<int32>(ESettingId::Num); ++i)
			{
				const ESettingId Id = static_cast<ESettingId>(i);
				Add(FDelveSettings::SettingName(Id), GM->GetSettings().SettingValueText(Id), FLinearColor::White, true, EMenuAction::Setting, i);
			}
		}
		Add(FString(), FString(), Info, false, EMenuAction::None, INDEX_NONE);
		Add(TEXT("Reset to defaults"), FString(), Info, true, EMenuAction::ResetSettings, INDEX_NONE);
		Add(TEXT("Back"), FString(), Info, true, EMenuAction::BackToPause, INDEX_NONE);
		break;

	case EDelveMenu::Controls:
		Add(TEXT("Action"), TEXT("Key        Alternate        Gamepad"), Header, false, EMenuAction::None, INDEX_NONE);
		if (GM)
		{
			for (int32 a = 0; a < static_cast<int32>(EDelveAction::Num); ++a)
			{
				const EDelveAction Action = static_cast<EDelveAction>(a);
				FString Columns;
				for (int32 c = 0; c < FDelveSettings::NumColumns; ++c)
				{
					const bool bSelectedColumn = MenuIndex == Out.Num() && c == ControlColumn;
					FString Name = DelveInput::KeyName(GM->GetSettings().Key(Action, c));
					if (bSelectedColumn)
					{
						Name = bCapturingKey ? TEXT("[ press... ]") : FString::Printf(TEXT("[ %s ]"), *Name);
					}
					Columns += (c > 0 ? TEXT("     ") : TEXT("")) + Name;
				}
				Add(FDelveSettings::ActionName(Action), Columns, FLinearColor::White, true, EMenuAction::Rebind, a);
			}
		}
		Add(FString(), FString(), Info, false, EMenuAction::None, INDEX_NONE);
		Add(TEXT("Reset controls to defaults"), FString(), Info, true, EMenuAction::ResetControls, INDEX_NONE);
		Add(TEXT("Back"), FString(), Info, true, EMenuAction::BackToPause, INDEX_NONE);
		break;

	case EDelveMenu::Inn:
		Add(TEXT("Rest by the hearth"), TEXT("restore health, save"), FLinearColor::White, true, EMenuAction::Rest, INDEX_NONE);
		if (GM)
		{
			Add(FString::Printf(TEXT("Deepest floor reached: %d"), GM->GetDeepestFloor()), FString(), Info, false, EMenuAction::None, INDEX_NONE);
			Add(FString::Printf(TEXT("Expeditions: %d"), GM->GetExpeditions()), FString(), Info, false, EMenuAction::None, INDEX_NONE);
			Add(FString::Printf(TEXT("Bosses slain: %d / %d"), GM->GetBossesDefeatedCount(), EnemyCatalog::NumBosses()), FString(), Info, false, EMenuAction::None, INDEX_NONE);
		}
		Add(TEXT("Leave"), FString(), Info, true, EMenuAction::Close, INDEX_NONE);
		break;

	case EDelveMenu::Gate:
		Add(TEXT("Descend into the Shifting Dungeon"), TEXT("floor 1"), FLinearColor(0.7f, 0.85f, 1.f), true, EMenuAction::EnterDungeon, INDEX_NONE);
		Add(TEXT("It reshapes itself every time you enter. Every floor ends in a boss."), FString(), Info, false, EMenuAction::None, INDEX_NONE);
		Add(TEXT("What you find is only yours once you bring it home. Fall, and it stays below."), FString(), Info, false, EMenuAction::None, INDEX_NONE);
		Add(TEXT("Not yet"), FString(), Info, true, EMenuAction::Close, INDEX_NONE);
		break;

	default:
		break;
	}
}

void ADungeonCharacter::AddMessage(const FString& Text, const FLinearColor& Color)
{
	FDungeonMessage Msg;
	Msg.Text = Text;
	Msg.Color = Color;
	Msg.Time = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	Messages.Add(Msg);
	if (Messages.Num() > 8)
	{
		Messages.RemoveAt(0);
	}
}

// ---------------------------------------------------------------------------------------------
// Digging

void ADungeonCharacter::StartDig(ADungeonInteractable* Cache)
{
	if (!Cache || DigTarget.IsValid() || bAttacking || bRolling)
	{
		return;
	}
	DigTarget = Cache;
	DigStart = GetWorld()->GetTimeSeconds();
	DigStartLocation = GetActorLocation();
	NextDigSound = 0.f;
	AddMessage(TEXT("You start digging..."), FLinearColor(0.85f, 0.75f, 0.55f));
}

float ADungeonCharacter::GetDigProgress() const
{
	if (!DigTarget.IsValid())
	{
		return -1.f;
	}
	return FMath::Clamp((GetWorld()->GetTimeSeconds() - DigStart) / DigDuration, 0.f, 1.f);
}

void ADungeonCharacter::CancelDig(const TCHAR* Reason)
{
	if (DigTarget.IsValid())
	{
		DigTarget.Reset();
		AddMessage(Reason, FLinearColor(0.9f, 0.6f, 0.45f));
	}
}

void ADungeonCharacter::UpdateDig(float Now)
{
	if (!DigTarget.IsValid())
	{
		return;
	}
	if (bDead || IsMenuOpen() || bAttacking || bRolling || FVector::Dist2D(GetActorLocation(), DigStartLocation) > 40.f)
	{
		CancelDig(TEXT("You stop digging."));
		return;
	}
	if (Now >= NextDigSound)
	{
		NextDigSound = Now + 0.6f;
		Delve::Sfx(this, ESfx::Dig, GetActorLocation() - FVector(0.f, 0.f, 80.f));
	}
	if (Now - DigStart >= DigDuration)
	{
		ADungeonInteractable* Cache = DigTarget.Get();
		DigTarget.Reset();
		Cache->CompleteDig(this);
	}
}

// ---------------------------------------------------------------------------------------------
// Debug console

namespace
{
	/** "Two-Handed Sword", "twohandedsword" and "TwoHanded_Sword" all match. */
	FString Squash(const FString& In)
	{
		FString Out;
		for (const TCHAR C : In)
		{
			if (FChar::IsAlnum(C))
			{
				Out.AppendChar(FChar::ToLower(C));
			}
		}
		return Out;
	}
}

void ADungeonCharacter::DebugSay(const FString& Text)
{
	AddMessage(Text, FLinearColor(0.55f, 0.85f, 1.f));
	UE_LOG(LogTemp, Display, TEXT("[Delve] %s"), *Text);
}

void ADungeonCharacter::DelveHelp()
{
	static const TCHAR* const Lines[] =
	{
		TEXT("DelveFloor <n>             jump to floor n"),
		TEXT("DelveDeepest <n>           set your deepest floor"),
		TEXT("DelveTown                  return to town (haul banked)"),
		TEXT("DelveGod / DelveStamina    no damage / endless stamina (toggles)"),
		TEXT("DelveHeal                  full health and stamina"),
		TEXT("DelveGold <n> / DelveDraughts <n>"),
		TEXT("DelveGive <item> <level>   e.g. DelveGive Longsword 40"),
		TEXT("DelveGear <level>          equip a full set at that level"),
		TEXT("DelveBoss <id>             spawn boss 0-249 (-1 = random)"),
		TEXT("DelveSpawn <name> <n> [elite]   e.g. DelveSpawn Skeleton 3"),
		TEXT("DelveKill                  kill everything on the floor"),
		TEXT("DelveEcho                  drop an echo item"),
		TEXT("DelveReveal                show the whole map (toggle)"),
		TEXT("DelveStats                 performance overlay (toggle)"),
		TEXT("DelveSpeed <x>             game speed, 0.1 - 4"),
		TEXT("DelveShowNav               draw the room as monsters see it (toggle)"),
		TEXT("DelveShowRooms             draw every room outline and doorway (toggle)"),
		TEXT("DelveSelfTest              check this floor and log any problems"),
	};
	for (const TCHAR* Line : Lines)
	{
		UE_LOG(LogTemp, Display, TEXT("%s"), Line);
	}
	DebugSay(TEXT("Delve debug commands are listed in the log (and the README)."));
}

void ADungeonCharacter::DelveShowNav()
{
	ADungeonGenerator::bShowNav = !ADungeonGenerator::bShowNav;
	DebugSay(ADungeonGenerator::bShowNav
		? TEXT("Nav view on: green walkable, red props, yellow doorways, cyan routes, orange pack slots")
		: TEXT("Nav view off"));
}

void ADungeonCharacter::DelveShowRooms()
{
	ADungeonGenerator::bShowRooms = !ADungeonGenerator::bShowRooms;
	DebugSay(ADungeonGenerator::bShowRooms ? TEXT("Room outlines on") : TEXT("Room outlines off"));
}

void ADungeonCharacter::DelveSelfTest()
{
	ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>();
	ADungeonGenerator* Gen = GM ? GM->GetGenerator() : nullptr;
	if (!Gen)
	{
		DebugSay(TEXT("No dungeon to test"));
		return;
	}
	TArray<FString> Lines;
	const int32 Problems = Gen->SelfTest(Lines);
	UE_LOG(LogTemp, Display, TEXT("Delve self-test, floor %d: %d rooms, %d problem(s)"), Gen->GetFloor(), Gen->GetNodes().Num(), Problems);
	for (const FString& Line : Lines)
	{
		UE_LOG(LogTemp, Warning, TEXT("  %s"), *Line);
	}
	DebugSay(Problems == 0 ? FString::Printf(TEXT("Self-test passed: %d rooms, no problems"), Gen->GetNodes().Num())
		: FString::Printf(TEXT("Self-test: %d problem(s), see the log (first: %s)"), Problems, *Lines[0]));
}

void ADungeonCharacter::DelveFloor(int32 Floor)
{
	if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
	{
		GM->DebugJumpToFloor(FMath::Max(1, Floor));
		DebugSay(FString::Printf(TEXT("Floor %d."), FMath::Max(1, Floor)));
	}
}

void ADungeonCharacter::DelveDeepest(int32 Floor)
{
	if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
	{
		GM->DebugSetDeepest(FMath::Max(1, Floor));
		DebugSay(FString::Printf(TEXT("Deepest floor set to %d."), FMath::Max(1, Floor)));
	}
}

void ADungeonCharacter::DelveTown()
{
	if (ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>())
	{
		GM->RequestReturnToTown();
	}
}

void ADungeonCharacter::DelveGod()
{
	bDebugGod = !bDebugGod;
	DebugSay(bDebugGod ? TEXT("God mode on.") : TEXT("God mode off."));
}

void ADungeonCharacter::DelveStamina()
{
	bDebugStamina = !bDebugStamina;
	DebugSay(bDebugStamina ? TEXT("Endless stamina on.") : TEXT("Endless stamina off."));
}

void ADungeonCharacter::DelveHeal()
{
	Health = GetMaxHealth();
	Stamina = GetMaxStamina();
	DebugSay(TEXT("Healed."));
}

void ADungeonCharacter::DelveGold(int32 Amount)
{
	Gold = FMath::Max(0, Gold + Amount);
	DebugSay(FString::Printf(TEXT("Gold: %d"), Gold));
}

void ADungeonCharacter::DelveDraughts(int32 Count)
{
	Draughts = FMath::Clamp(Count, 0, 99);
	DebugSay(FString::Printf(TEXT("Draughts: %d"), Draughts));
}

void ADungeonCharacter::DelveGive(const FString& ItemName, int32 Level)
{
	const FString Wanted = Squash(ItemName);
	for (int32 i = 1; i < Dungeon::NumItemTypes; ++i)
	{
		const EItemType Type = static_cast<EItemType>(i);
		if (Squash(Dungeon::ItemShortName(Type)) == Wanted)
		{
			const FItemData Item = Dungeon::MakeItem(Type, FMath::Max(0, Level), 0.f);
			if (CollectItem(Item))
			{
				DebugSay(FString::Printf(TEXT("Given: %s"), *Dungeon::ItemName(Item)));
			}
			else
			{
				DebugSay(TEXT("Your pack is full."));
			}
			return;
		}
	}
	FString Names;
	for (int32 i = 1; i < Dungeon::NumItemTypes; ++i)
	{
		Names += (i > 1 ? TEXT(", ") : TEXT("")) + Squash(Dungeon::ItemShortName(static_cast<EItemType>(i)));
	}
	DebugSay(FString::Printf(TEXT("Unknown item. Try: %s"), *Names));
}

void ADungeonCharacter::DelveGear(int32 Level)
{
	Level = FMath::Max(0, Level);
	struct FPick { EGearSlot Slot; EItemType Type; };
	const FPick Set[] =
	{
		{ EGearSlot::MainHand, EItemType::Longsword }, { EGearSlot::OffHand, EItemType::SmallShield },
		{ EGearSlot::Head, EItemType::Helmet }, { EGearSlot::Body, EItemType::ChainArmour },
		{ EGearSlot::Legs, EItemType::PlateLegs }, { EGearSlot::Feet, EItemType::Boots },
		{ EGearSlot::Hands, EItemType::Gloves }, { EGearSlot::Ring1, EItemType::Ring },
		{ EGearSlot::Ring2, EItemType::Ring }, { EGearSlot::Neck, EItemType::Necklace },
		{ EGearSlot::Wrist, EItemType::Bracelet }, { EGearSlot::Back, EItemType::Backpack },
	};
	for (const FPick& Pick : Set)
	{
		const int32 Index = static_cast<int32>(Pick.Slot);
		if (Equipped.IsValidIndex(Index))
		{
			Equipped[Index] = Dungeon::MakeItem(Pick.Type, Level, 0.f);
		}
	}
	RecalcStats();
	RefreshGearVisuals();
	Health = GetMaxHealth();
	DebugSay(FString::Printf(TEXT("Full set equipped at level %d."), Level));
}

void ADungeonCharacter::DelveBoss(int32 BossId)
{
	ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>();
	ADungeonRoom* Room = GM && GM->GetGenerator() ? GM->GetGenerator()->GetCurrentRoom() : nullptr;
	if (!Room || bInTown)
	{
		DebugSay(TEXT("Stand in a dungeon room first."));
		return;
	}
	const int32 Id = BossId < 0 ? FMath::RandRange(0, EnemyCatalog::NumBosses() - 1) : FMath::Clamp(BossId, 0, EnemyCatalog::NumBosses() - 1);
	const FEnemyDef& Def = EnemyCatalog::Boss(Id);
	Room->DebugSpawn(Def, GetActorLocation() + GetActorForwardVector() * 500.f, false);
	DebugSay(FString::Printf(TEXT("Boss %d: %s, %s"), Id, *Def.Name, *Def.Title));
}

void ADungeonCharacter::DelveSpawn(const FString& Name, int32 Count, const FString& Elite)
{
	ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>();
	ADungeonRoom* Room = GM && GM->GetGenerator() ? GM->GetGenerator()->GetCurrentRoom() : nullptr;
	if (!Room || bInTown)
	{
		DebugSay(TEXT("Stand in a dungeon room first."));
		return;
	}
	const FString Wanted = Squash(Name);
	const TArray<FEnemyDef>& Regulars = EnemyCatalog::Regulars();
	for (const FEnemyDef& Def : Regulars)
	{
		if (Squash(Def.Name).Contains(Wanted))
		{
			const bool bElite = Squash(Elite) == TEXT("elite");
			for (int32 i = 0; i < FMath::Clamp(Count, 1, 20); ++i)
			{
				Room->DebugSpawn(Def, GetActorLocation() + FRotator(0.f, i * 40.f, 0.f).RotateVector(GetActorForwardVector()) * 450.f, bElite);
			}
			DebugSay(FString::Printf(TEXT("Spawned %d x %s%s."), FMath::Clamp(Count, 1, 20), *Def.Name, bElite ? TEXT(" (champion)") : TEXT("")));
			return;
		}
	}
	FString Names;
	for (const FEnemyDef& Def : Regulars)
	{
		Names += (Names.IsEmpty() ? TEXT("") : TEXT(", ")) + Squash(Def.Name);
	}
	DebugSay(FString::Printf(TEXT("Unknown monster. Try: %s"), *Names));
}

void ADungeonCharacter::DelveKill()
{
	int32 Killed = 0;
	for (TActorIterator<ADungeonEnemy> It(GetWorld()); It; ++It)
	{
		if (!It->IsDying())
		{
			It->DebugKill();
			++Killed;
		}
	}
	DebugSay(FString::Printf(TEXT("Killed %d."), Killed));
}

void ADungeonCharacter::DelveEcho()
{
	ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>();
	ADungeonRoom* Room = GM && GM->GetGenerator() ? GM->GetGenerator()->GetCurrentRoom() : nullptr;
	if (!Room || bInTown)
	{
		DebugSay(TEXT("Stand in a dungeon room first."));
		return;
	}
	Room->DebugEcho(GetActorLocation() + GetActorForwardVector() * 150.f);
}

void ADungeonCharacter::DelveReveal()
{
	bDebugReveal = !bDebugReveal;
	DebugSay(bDebugReveal ? TEXT("Whole map revealed.") : TEXT("Map back to normal."));
}

void ADungeonCharacter::DelveStats()
{
	bDebugStats = !bDebugStats;
}

void ADungeonCharacter::DelveSpeed(float Scale)
{
	UGameplayStatics::SetGlobalTimeDilation(this, FMath::Clamp(Scale, 0.1f, 4.f));
	DebugSay(FString::Printf(TEXT("Game speed x%.2f"), FMath::Clamp(Scale, 0.1f, 4.f)));
}
