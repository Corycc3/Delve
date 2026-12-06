#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DungeonTypes.h"
#include "DelveModels.h"
#include "DelveRoomProps.h"
#include "DelveStairs.h"
#include "DungeonInteractable.generated.h"

class ADungeonCharacter;
class ADungeonRoom;
class UStaticMeshComponent;
class UPointLightComponent;

/**
 * Anything the player walks up to and presses E on: town services (inn, merchant,
 * blacksmith, dungeon gate) and dungeon objects (boss hoard, stairs, portal home, shrine),
 * plus chests and the floor's secrets (lever torch, rune plates, buried cache, trial plinth).
 */
UCLASS()
class DELVE_API ADungeonInteractable : public AActor
{
	GENERATED_BODY()

public:
	ADungeonInteractable();

	virtual void Tick(float DeltaSeconds) override;

	/** Dungeon objects that belong to a room call this before Init. Tier is the chest tier (0-2). */
	void Configure(ADungeonRoom* InRoom, int32 InTier, bool bInMimic, bool bInVault, const FLinearColor& InTint);
	/** Town stations pass bBuildVisual = false because the town builds their scenery. */
	void Init(EInteractKind InKind, const FString& InName, float InRadius, bool bBuildVisual);
	void SetLoot(const TArray<FItemData>& Items, int32 Gold, int32 Draughts);
	/** A boss room's stairways call this before Init: which of the two this is, and where it leads. */
	void SetStairsRoute(int32 InRouteIndex, const DelveStairs::FRoute& InRoute);
	int32 GetStairsRouteIndex() const { return RouteIndex; }
	const DelveStairs::FRoute& GetStairsRoute() const { return Route; }

	EInteractKind GetKind() const { return Kind; }
	const FString& GetDisplayName() const { return DisplayName; }
	float GetRadius() const { return Radius; }
	bool IsUsed() const { return bUsed; }
	FVector GetLabelLocation() const { return GetActorLocation() + FVector(0.f, 0.f, LabelHeight); }
	/** Smaller lines under the floating name (a stairway's omen of the boss below), or none. */
	TArray<FString> GetSubLabel() const;
	FLinearColor GetSubLabelColor() const;
	FString GetPrompt(const ADungeonCharacter* Player) const;
	void Interact(ADungeonCharacter* Player);
	/** Called when the player finishes digging up a buried cache. */
	void CompleteDig(ADungeonCharacter* Player);
	/** Secrets never get a floating name tag. */
	bool ShowsLabel() const;

private:
	void BuildVisual();
	UStaticMeshComponent* AddPart(const TCHAR* MeshPath, const FVector& Location, const FVector& Size, const FLinearColor& Color, bool bCollide = false, const FRotator& Rotation = FRotator::ZeroRotator);
	void AddLight(const FVector& Location, const FLinearColor& Color, float Candelas, float LightRadius);
	/** Adds a room piece's parts (with their own surfaces) at Offset; its flames are remembered to animate. */
	void AddPropParts(const DelveProps::FProp& Prop, const FVector& Offset);
	/** The lever torch's flames and light, moving just like a wall torch's (or it would give itself away). */
	void TickTorch(float Now);
	void TickChest(float Now);
	void TickRunePlates(float Now);
	void SetPlateColor(int32 Plate, const FLinearColor& Color);

	UPROPERTY(VisibleAnywhere, Category = "Dungeon")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Parts;

	UPROPERTY()
	TArray<TObjectPtr<UPointLightComponent>> Lights;

	/** Animated centrepiece (portal disc, shrine orb). */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Glow;

	EInteractKind Kind = EInteractKind::Shrine;
	FString DisplayName;
	float Radius = 300.f;
	float LabelHeight = 250.f;
	bool bUsed = false;

	// ---- Chests and secrets ----
	TWeakObjectPtr<ADungeonRoom> Room;
	int32 Tier = 0;
	bool bMimic = false;
	bool bVault = false;
	FLinearColor Tint = FLinearColor::White;

	/** Chest lid (hinged at the back) and the glowing seal shown while the room is uncleared. */
	UPROPERTY()
	TObjectPtr<USceneComponent> LidPivot;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Seal;
	float LidAngle = 0.f;

	/** Rune plates: four floor plates, a demonstration, then the player repeats the order. */
	enum class ERuneState : uint8 { Idle, Demo, Input, Failed, Done };
	ERuneState RuneState = ERuneState::Idle;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Plates;
	TArray<FVector> PlateOffsets;
	TArray<int32> RuneOrder;
	int32 RuneProgress = 0;
	int32 PlateUnderfoot = INDEX_NONE;
	float RuneTimer = 0.f;

	/** Flames and sparks to animate (the lever torch), with where they rest. */
	struct FFlamePart
	{
		TWeakObjectPtr<UStaticMeshComponent> Part;
		FTransform Rest;
		bool bSpark = false;
		float Phase = 0.f;
	};
	TArray<FFlamePart> FlameParts;
	float TorchBase = 0.f;

	/** Where AddPart attaches new parts (the root, or the chest lid's hinge while building it). */
	UPROPERTY()
	TObjectPtr<USceneComponent> PartParent;

	/** A fallen delver: the first of Parts that is their kit (hidden once searched). */
	int32 GearFrom = 0;

	/** The wandering trader's body. */
	UPROPERTY()
	FDelveRig TraderRig;

	TArray<FItemData> LootItems;
	int32 LootGold = 0;
	int32 LootDraughts = 0;

	// ---- Stairways ----
	int32 RouteIndex = INDEX_NONE;   // which of the boss room's two stairways (none: a plain stairwell)
	DelveStairs::FRoute Route;
};
