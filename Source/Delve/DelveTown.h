#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DungeonTypes.h"
#include "DelveModels.h"
#include "DelveRoomProps.h"
#include "DelveAudio.h"
#include "DelveTownsfolk.h"
#include "DelveTownKit.h"
#include "DelveTownLife.h"
#include "DelveDayNight.h"
#include "DelveTown.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class UInstancedStaticMeshComponent;
class ADungeonInteractable;

/**
 * Builds Lanternrest, the island town above the dungeon: an inn to rest at, a trading post,
 * a blacksmith, the dungeon gate, houses, trees, a dock, and the sea around it all.
 */
UCLASS()
class DELVE_API ADelveTown : public AActor
{
	GENERATED_BODY()

public:
	ADelveTown();

	void Build();
	/** The buildings, trees, paths and props (everything but the townsfolk and their stations). */
	void BuildScenery();
	/** The sea, the island and its sloping shore, and the invisible bounds in the shallows and along the dock. */
	void BuildShore();
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> SeaPlane;
	/** The places in town that make their own sounds: the smithy, the inn and the dock. */
	static TArray<FDelveSpot> SoundSpots();
	/** Where the townsfolk go when they leave their posts (stalls, benches, the well, the dock, the gate). */
	static TArray<DelveTownsfolk::FSpot> TownSpots();
	/** Waypoints for their walks: rings round the plaza and steps along every path. */
	static TArray<FVector2D> TownWaypoints();
	/** The height of the ground underfoot (the dock's planks stand a little lower than the grass). */
	static float GroundHeight(const FVector2D& At);
	/** The height of the shore at a distance from the middle (0 on the flat of the island). */
	static float ShoreHeight(float Radius);
	/** Where each path from the plaza leads (doors, the gate, the dock). */
	static TArray<FVector2D> PathTargets();
	/** The way a path runs from the plaza's edge to its end (most go straight; one turns down the lane between the bank and the trading post). */
	static TArray<FVector2D> PathRoute(const FVector2D& End);

	virtual void Tick(float DeltaSeconds) override;

	/** The time of day (0-24): lanterns, windows and doorway lights glow after dusk; villagers go indoors
	 *  at night and the keepers stay at their stations. */
	void ApplyHour(float Hour);
	float GetHour() const { return Hour; }

	/** The Enchanter's Bench: where its pavilion stands, and which way the bench faces (towards the plaza). */
	static FVector BenchAt();
	static float BenchYaw();
	/** Lays the tools you've brought home on the bench (bit N: piece N), and wakes it once all eight are there. */
	void ShowBenchPieces(int32 Mask);
	int32 GetShownBenchPieces() const { return ShownBenchPieces; }

private:
	UStaticMeshComponent* AddPart(const TCHAR* MeshPath, const FVector& Location, const FVector& Size, const FLinearColor& Color, bool bCollide = true, const FRotator& Rotation = FRotator::ZeroRotator);
	void AddLight(const FVector& Location, const FLinearColor& Color, float Candelas, float Radius, bool bNightLight = false);
	void AddHouse(const FVector& Center, const FVector& Size, float Yaw, const FLinearColor& Wall, int32 Roof, bool bStone = false, bool bWindowBoxes = true);
	void AddTree(const FVector& Base, float Scale);
	/** Scenery is instanced: one mesh per shape, colour, surface and collision for the whole town. */
	/** Returns which instanced mesh it went into. */
	int32 AddScenery(const TCHAR* MeshPath, const FTransform& Transform, const FLinearColor& Color, DelveSurfaces::ESurface Surface, bool bCollide, bool bMoving = false);
	void AddScenery(const TCHAR* MeshPath, const FVector& Location, const FVector& Size, const FLinearColor& Color, DelveSurfaces::ESurface Surface, bool bCollide, const FRotator& Rotation = FRotator::ZeroRotator);
	/** Captured: if given, gets every part's (mesh, instance) so the piece can be moved later. */
	/** MovesBelowZ: parts lower than this (in the piece's own frame) will be animated, so they go in meshes of their own. */
	void AddProp(const DelveProps::FProp& Prop, const FVector& Location, float Yaw, TArray<FIntPoint>* Captured = nullptr, float MovesBelowZ = -1e9f);
	/** A townsperson (Scale under 1: a child). Returns their index in Folk. */
	int32 AddNPC(const FVector& Base, float Yaw, const FLinearColor& Clothes, const FLinearColor& Hat, float Scale = 1.f);
	/** A thing they hold while at their work (a fishing rod, a hoe), shown only then. */
	void AddTool(int32 Person, bool bRod);
	void AddLamp(const FVector& Base);
	ADungeonInteractable* AddStation(EInteractKind Kind, const FString& Name, const FVector& Location, float Radius);
	/** The bench's pavilion (scenery), and its tools and glow (parts of their own, shown as you bring them home). */
	void BuildBench();
	/** A piece's shapes as parts of their own (so they can be shown and hidden), each tagged with Tag in BenchPartTags. */
	void AddBenchParts(const DelveProps::FProp& Prop, const FVector& Location, float Yaw, int32 Tag);
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> BenchParts;
	/** Per bench part: which tool it belongs to (0-7), or -1 for the glow that comes when the bench is whole. */
	TArray<int8> BenchPartTags;
	/** And where each one stands (in the town's space). */
	TArray<FTransform> BenchPartWhere;
	UPROPERTY()
	TObjectPtr<UPointLightComponent> BenchLight;
	int32 ShownBenchPieces = -1;

	UPROPERTY(VisibleAnywhere, Category = "Town")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Parts;

	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Scenery;
	/** bMoving: animated instances (signs, boats, foam, smoke, flames) get meshes of their own, so moving them each
	 *  frame never makes Unreal re-upload a big batch of still ones. */
	struct FSceneryKey { const TCHAR* Mesh; FLinearColor Color; DelveSurfaces::ESurface Surface; bool bCollide; bool bMoving = false; };
	TArray<FSceneryKey> SceneryKeys;

	UPROPERTY()
	TArray<TObjectPtr<UPointLightComponent>> Lights;

	UPROPERTY()
	TArray<TObjectPtr<ADungeonInteractable>> Stations;

	/** Townsfolk bodies (built from the model library). */
	UPROPERTY()
	TArray<FDelveRig> NPCRigs;

	/** Each townsperson's body (posed each frame) and the pillar that keeps you from walking through them. */
	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> NPCAnchors;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> NPCBlockers;
	/** Per person: the tool they hold at their work (or none). */
	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> NPCTools;

	/** Lights that only burn after dark (lanterns, doorways), with their full brightness. */
	UPROPERTY()
	TArray<TObjectPtr<UPointLightComponent>> NightLights;
	TArray<float> NightLightBase;
	/** The material of the windows and lantern glass (one, so the whole town lights up together). */
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> LampMaterials;
	/** Per person: which villager they are (-1: a keeper), for their hours. */
	TArray<int8> VillagerKinds;
	float Hour = DelveDayNight::StartHour;
	float AppliedLamps = -1.f;

	/** Things moved by the water: foam running up the beach and back, and boats rocking at their moorings. */
	struct FInstanceRef { int32 Mesh = INDEX_NONE; int32 Instance = INDEX_NONE; FTransform Rest; };
	struct FFoam { FInstanceRef Ref; float Angle = 0.f; };
	TArray<FFoam> Foam;
	struct FFloater { TArray<FInstanceRef> Parts; FVector Centre = FVector::ZeroVector; float Yaw = 0.f; float Phase = 0.f; float Size = 1.f; };
	TArray<FFloater> Floaters;
	/** The houses as built (for their chimneys, ridges and sills), and the middles of the vegetable gardens. */
	struct FHouseRecord { FVector Center = FVector::ZeroVector; float Yaw = 0.f; DelveTownKit::FHouse H; };
	TArray<FHouseRecord> Houses;
	TArray<FVector> GardenCentres;

	/** Small life: hens, birds, a cat, chimney smoke. */
	TArray<DelveTownLife::FHen> Hens;
	TArray<DelveTownLife::FBird> Birds;
	DelveTownLife::FCat Cat;
	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> HenRigs;
	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> BirdRigs;
	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> BirdWings;   // two per bird: left, right
	UPROPERTY()
	TObjectPtr<USceneComponent> CatRig;
	UPROPERTY()
	TObjectPtr<USceneComponent> CatHeadPivot;
	UPROPERTY()
	TObjectPtr<USceneComponent> CatTailPivot;
	struct FSmoke { FVector Top = FVector::ZeroVector; float Phase = 0.f; TArray<FInstanceRef> Puffs; };
	TArray<FSmoke> Smoke;
	FVector PlayerAt = FVector::ZeroVector;
	/** Builds the creatures and the chimney smoke (after the houses and gardens). */
	void BuildLife();
	/** Moves them on (Player: where you are, or null). */
	void AnimateLife(float DeltaSeconds, const FVector* Player);
	/** A little model's moving part: an empty pivot under Parent, and the shapes of a piece on one. */
	USceneComponent* NewPivot(USceneComponent* Parent, const FVector& At, const FRotator& Rot);
	void AddRigParts(USceneComponent* Pivot, const DelveProps::FProp& Prop);

	/** Shop signs swinging on their rings. */
	struct FSwinger { TArray<FInstanceRef> Parts; FVector Hinge = FVector::ZeroVector; float Yaw = 0.f; float Phase = 0.f; };
	TArray<FSwinger> Swingers;
	/** A shop's carved sign at At (on the wall or post), its arm pointing out along Yaw's +Y. */
	void AddSign(DelveTownKit::ESign Emblem, const FVector& At, float Yaw);
	/** Where the sea meets the sand. */
	static float ShoreLine();
	/** Foam and boats at this moment (Time: seconds). */
	void AnimateWater(float Time);
	/** Sets an instance's transform, remembering which meshes need redrawing. */
	void MoveInstance(const FInstanceRef& Ref, const FTransform& Where, TArray<int32, TInlineAllocator<8>>& Touched);
	FInstanceRef Capture(int32 Mesh, const FTransform& Where) const;

	/** The forge's flames and sparks, moved each frame while you're in town. */
	struct FTownFlame { int32 Mesh = INDEX_NONE; int32 Instance = INDEX_NONE; FTransform Rest; bool bSpark = false; float Phase = 0.f; };
	TArray<FTownFlame> Flames;

	/** Their day: where they are and what they're doing. */
	TArray<DelveTownsfolk::FPerson> Folk;
	DelveTownsfolk::FPlanner Planner;
	/** The footprints of everything solid in town, for their walks. */
	TArray<DelveTownsfolk::FBlock> Blocks;
	FRandomStream FolkRng = FRandomStream(4242);
	float FolkTime = 0.f;
	/** Moves the townsfolk on and poses them (Player: where you are, null when you're not in town). */
	void StepFolk(float DeltaSeconds, const FVector2D* Player);

	bool bBuilt = false;
};
