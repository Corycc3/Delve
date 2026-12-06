// The player character: what is in reach, interacting, and digging up caches.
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
		const float Feet = static_cast<float>(GetActorLocation().Z) - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		if (Score < Best && FMath::Abs(static_cast<float>(It->GetActorLocation().Z) - Feet) < Dungeon::SameLevelHeight)   // on your level (not up on a balcony)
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
			const float Score = static_cast<float>(FVector::Dist2D(It->GetActorLocation(), GetActorLocation())) / DelveHero::DoorInteractRange;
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
		OutColor = DelveHero::ItemColor(Item);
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
