#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Engine/HitResult.h"
#include "DungeonTypes.h"
#include "DungeonProjectile.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UProjectileMovementComponent;

/** An enemy arrow or elemental orb. Blockable and parryable with the shield, dodgeable by rolling. */
UCLASS()
class DELVE_API ADungeonProjectile : public AActor
{
	GENERATED_BODY()

public:
	ADungeonProjectile();

	/** Call between SpawnActorDeferred and FinishSpawning. */
	void InitProjectile(float InDamage, float InSpeed, const FLinearColor& InColor, float InScale, bool bInArrow, EElement InElement);

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION()
	void OnOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void OnStop(const FHitResult& ImpactResult);

	UPROPERTY(VisibleAnywhere, Category = "Dungeon")
	TObjectPtr<USphereComponent> Sphere;

	UPROPERTY(VisibleAnywhere, Category = "Dungeon")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, Category = "Dungeon")
	TObjectPtr<UProjectileMovementComponent> Movement;

	FLinearColor Color = FLinearColor::White;
	float Damage = 10.f;
	EElement Element = EElement::None;
	bool bSpent = false;
};
