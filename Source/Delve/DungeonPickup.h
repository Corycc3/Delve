#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DungeonTypes.h"
#include "DelveModels.h"
#include "DungeonPickup.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;

/** Gear, gold, healing draughts and keys. Gold, draughts and keys are collected by walking over them;
 *  gear waits on the ground until you choose to pick it up (E). */
UCLASS()
class DELVE_API ADungeonPickup : public AActor
{
	GENERATED_BODY()

public:
	ADungeonPickup();

	virtual void Tick(float DeltaSeconds) override;

	void InitPickup(EPickupType InType, const FItemData& InItem, int32 InAmount, int32 InKeyIndex);

	EPickupType GetPickupType() const { return PickupType; }
	const FItemData& GetItem() const { return Item; }
	int32 GetAmount() const { return Amount; }
	int32 GetKeyIndex() const { return KeyIndex; }
	FString GetDisplayName() const;

	/** Dropped by the player: keeps the item's banked/haul status when picked back up. */
	void SetPlayerDropped(bool bIn) { bPlayerDropped = bIn; }
	bool IsPlayerDropped() const { return bPlayerDropped; }

private:
	UPROPERTY(VisibleAnywhere, Category = "Dungeon")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Dungeon")
	TObjectPtr<UStaticMeshComponent> Mesh;

	/** Spinning holder for multi-part item models. */
	UPROPERTY()
	TObjectPtr<USceneComponent> Holder;

	/** The pickup's model (gear, coins, draught or key). */
	UPROPERTY()
	FDelveRig Model;

	/** A key is its own design, built as a solid. */
	UPROPERTY()
	TObjectPtr<class UProceduralMeshComponent> KeyMesh;

	/** Magical items glow in their enchantment's colour. */
	UPROPERTY()
	TObjectPtr<UPointLightComponent> MagicGlow;

	EPickupType PickupType = EPickupType::Gold;
	FItemData Item;
	int32 Amount = 0;
	int32 KeyIndex = INDEX_NONE;
	bool bPlayerDropped = false;

	float ArmTime = 0.f;
	float BaseHeight = 90.f;
	float BobPhase = 0.f;
};
