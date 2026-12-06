#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DungeonDoor.generated.h"

class ADungeonRoom;
class UBoxComponent;
class UStaticMeshComponent;
class UProceduralMeshComponent;
class UInstancedStaticMeshComponent;

/**
 * A pair of heavy wooden doors in the archway between two rooms: oak planks, iron straps and studs,
 * ring pulls. They swing open into the next room and stand back against its wall; while either room
 * is in combat they swing shut, and a locked pair stays shut (with an iron seal wearing its key's
 * design) until the player uses the matching key on it (E).
 */
UCLASS()
class DELVE_API ADungeonDoor : public AActor
{
	GENERATED_BODY()

public:
	ADungeonDoor();

	/** The gate fills a doorway; the actor faces across it (its X axis is the way through). */
	void Setup(ADungeonRoom* InRoomA, ADungeonRoom* InRoomB, int32 InKeyIndex);
	void Refresh();
	void Unlock();
	virtual void Tick(float DeltaSeconds) override;

	/** How far open the doors are (0 shut, 1 wide open), and where they're heading. */
	float GetOpenness() const { return Openness; }
	float GetTargetOpenness() const { return TargetOpenness; }

	/** The look of a floor's doors: weathered, scorched, frosted, overgrown... */
	struct FDoorLook
	{
		FLinearColor Wood, DarkWood, Iron;
		bool bMoss = false, bIcicles = false, bSigil = false, bBoneStuds = false, bBroken = false, bVines = false, bHeavyIron = false, bAlgae = false;
		bool bGears = false, bStone = false, bVeins = false;   // the deep themes: brass gearing, petrified planks, glowing veins
	};
	static FDoorLook LookFor(const FString& ThemeName);

	/** How far the doors swing when wide open (degrees): back against the next room's wall. */
	static constexpr float OpenAngle = 172.f;

	bool IsLocked() const { return bLocked; }
	int32 GetKeyIndex() const { return KeyIndex; }

private:
	UPROPERTY(VisibleAnywhere, Category = "Dungeon")
	TObjectPtr<UBoxComponent> Blocker;

	/** The two leaves turn on hinges at either side of the archway. */
	UPROPERTY()
	TObjectPtr<USceneComponent> HingeL;

	UPROPERTY()
	TObjectPtr<USceneComponent> HingeR;

	/** Each leaf's planks, iron (straps, studs, plates) and round iron (hinge knuckles, ring pulls). */
	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> LeafParts;
	/** For each part: which leaf (0 left, 1 right), its colour and surface (for previews and tests). */
	TArray<int32> PartSide;
	TArray<int32> PartMesh;       // 0 cube, 1 cylinder, 2 sphere, 3 cone
	TArray<FLinearColor> PartColor;
	TArray<int32> PartSurface;

	UPROPERTY(VisibleAnywhere, Category = "Dungeon")
	TObjectPtr<UStaticMeshComponent> LockMesh;

	/** A locked gate wears its key's design on both faces. */
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Emblem;

	TWeakObjectPtr<ADungeonRoom> RoomA;
	TWeakObjectPtr<ADungeonRoom> RoomB;

	int32 KeyIndex = INDEX_NONE;
	bool bLocked = false;
	float Openness = 1.f;
	float TargetOpenness = 1.f;

	void BuildLeaves(const FString& ThemeName);
	void PoseLeaves();
	/** Set once the doors have been built, so the first pose makes no sound. */
	bool bReady = false;
};
