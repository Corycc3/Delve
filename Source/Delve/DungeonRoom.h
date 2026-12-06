#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DungeonTypes.h"
#include "DelveNav.h"
#include "DelveSounds.h"
#include "DelveFloorPlan.h"
#include "DelveRoomProps.h"
#include "DelveEnchanter.h"
#include "DelveLevels.h"
#include "DelveStairs.h"
#include "DungeonRoom.generated.h"

class ADungeonGenerator;
class ADungeonDoor;
class ADungeonEnemy;
class ADungeonCharacter;
class ADungeonPickup;
class ADungeonInteractable;
class ADungeonBreakable;
class UStaticMeshComponent;
class UPointLightComponent;
class UInstancedStaticMeshComponent;
class UProceduralMeshComponent;
struct FEnemyDef;
struct FDungeonTheme;

/** How a fight is laid out when it starts. */
enum class ERoomFormation : uint8
{
	Scattered,   // here and there
	FarSide,     // across the room from you
	Hiding,      // out of sight round corners and in wings
	Gallery      // archers at the far end of a long room, the rest between
};

/** An opening in a room's wall: a doorway, or a secret wall (room-relative ends). */
struct FRoomWallGap
{
	FVector2D A = FVector2D(0.0, 0.0);
	FVector2D B = FVector2D(0.0, 0.0);
	bool bSecret = false;
};

/**
 * A single chamber. It builds itself from its outline (any shape the floor plan gives it) in the
 * floor's theme with a random layout, wakes its monsters when the player walks in, seals its gates
 * until everything is dead (sometimes in waves), then drops loot and keys. The boss chamber leaves a
 * hoard, stairs and a portal home.
 */
UCLASS()
class DELVE_API ADungeonRoom : public AActor
{
	GENERATED_BODY()

public:
	/** Every light this room owns (the game mode hands shadows to the nearest few). */
	const TArray<TObjectPtr<UPointLightComponent>>& GetLights() const { return Lights; }
	/** Where its flames are, relative to the room: torches and the pieces that give light (no fill lights). */
	const TArray<FVector>& GetFlameSpots() const { return FlameSpots; }

	// Debug console hooks.
	ADungeonEnemy* DebugSpawn(const FEnemyDef& Def, const FVector& Near, bool bElite);
	void DebugEcho(const FVector& Location);

	ADungeonRoom();

	virtual void Tick(float DeltaSeconds) override;

	/** Builds the room for node InNodeIndex of the generator's floor (its shape, doors and secret). */
	void Setup(ADungeonGenerator* InGenerator, int32 InNodeIndex, int32 InFloor, int32 InThemeIndex, int32 InBossId);
	/** Far enough in (clear of the walls and the doorways) for the room to wake up and seal. */
	bool IsWellInside(const FVector& WorldLocation) const;
	/** The sound of a step here: the floor's own, crunching among rubble, hollow up on a dais. */
	ESfx FootstepAt(const FVector& FeetLocation) const;
	void RegisterDoor(ADungeonDoor* Door);
	void OnPlayerEntered(ADungeonCharacter* Player);
	void OnEnemyKilled(ADungeonEnemy* Enemy, const FVector& Location, bool bGiveLoot);

	/** Spawns an extra enemy that belongs to this room (summons, slime splits). */
	ADungeonEnemy* SpawnMinion(const FEnemyDef& Def, const FVector& Location, bool bIsSummon);
	FVector ClampToInterior(const FVector& Location, float Margin) const;

	// ---- Navigation (world space; the room's walls, pillars and solid props) ---------------
	/** The route for a body of this radius, as waypoints after From. False if there's no way through. */
	bool FindPath(const FVector& From, const FVector& To, float Radius, TArray<FVector>& OutPath) const;
	/** Can a body of this radius walk straight from A to B? */
	bool IsWalkClear(const FVector& From, const FVector& To, float Radius) const;
	/** The nearest spot to Location where a body of this radius fits (Location itself if it does). */
	FVector NearestStandable(const FVector& Location, float Radius) const;
	const FDelveNav& GetNav() const { return Nav; }

	// ---- Levels: balconies and pits (DungeonRoomLevels.cpp) ---------------------------------
	const DelveLevels::FLevels& GetLevels() const { return Levels; }
	/** The world height of the floor here: the room's own, up on a balcony, down in a pit, or partway up stairs. */
	float FloorZAt(const FVector& WorldLocation) const;
	/** Is there a clear line for a shot or a look? (Drops don't block one, as they do anyone walking.) */
	bool IsShotClear(const FVector& From, const FVector& To, float Radius) const;
	/** Can every part of every balcony and pit be walked to from every doorway? Problems says what can't. */
	bool LevelsReachable(TArray<FString>* Problems = nullptr) const;
	const FRoomShape& GetShape() const { return Shape; }

	// ---- Pack tactics --------------------------------------------------------------------
	/**
	 * Where this monster should be to help surround the player: melee monsters share out the ring round
	 * the player by the way they're coming at it, so they spread out instead of queueing.
	 */
	FVector GetPackSlot(const ADungeonEnemy* Enemy, const FVector& PlayerLocation, float Ring);

	// ---- Debug views ----------------------------------------------------------------------
	ERoomFormation GetLastFormation() const { return LastFormation; }
	const TArray<FVector2D>& GetSpawnSpots() const { return SpawnSpots; }
	const TArray<FVector2D>& GetLastPicks() const { return LastPicks; }
	const TArray<FRoomWallGap>& GetGaps() const { return Gaps; }
	const TArray<FVector2D>& GetOutline() const { return Outline; }

	// ---- Chests and secrets (called by interactables and breakables) ----------------------
	/** Spills a chest's loot in front of it. Tier: 0 wooden, 1 iron-bound, 2 ornate. */
	void OpenChest(ADungeonInteractable* Chest, int32 Tier);
	/** Searches a fallen delver's remains: spills their kit, purse and draughts in front of them (see DelveRemains). */
	void SearchRemains(ADungeonInteractable* Remains);
	/** Reveals a chest in a floor vault (lever torch, rune plates, trial reward). */
	void RevealVault(const FVector& Location, int32 Tier);
	/** Starts a fight that seals the room even though it's already cleared (mimic, ambush, trial). */
	ADungeonEnemy* SpawnSecretFight(const FEnemyDef& Def, const FVector& Location);
	void StartTrial(ADungeonInteractable* Plinth);
	/** Rooms only tick while there's something to do: torches to flicker in sight, a wave still
	 *  arriving, or a trial running. Most of a floor's rooms cost nothing per frame. */
	void RefreshTicking();
	void RuneAmbush(const FVector& Location);
	void DigUpCache(const FVector& Location);
	void BreakableLoot(const FVector& Location);
	bool IsTrialActive() const { return bTrialActive; }
	int32 GetSecretAliveCount() const { return SecretAlive; }
	float GetTrialRemaining() const;
	/** Chests stay sealed until the room is cleared and no secret fight is going on. */
	bool AreChestsUnsealed() const { return bCleared && SecretAlive == 0; }

	bool IsInCombat() const { return (bActivated && !bCleared) || SecretAlive > 0; }
	int32 GetThemeIndex() const { return ThemeIndex; }
	int32 GetCeilingParts() const { return CeilingParts; }
	bool IsVisited() const { return bVisited; }
	bool IsCleared() const { return bCleared; }
	int32 GetAliveCount() const { return AliveEnemies; }
	ERoomType GetRoomType() const { return RoomType; }
	int32 GetNodeIndex() const { return NodeIndex; }
	const TArray<int32>& GetKeysToDrop() const { return KeysToDrop; }

private:
	void BuildGeometry();
	void BuildAlcove(const FLinearColor& WallColor, const FLinearColor& FloorColor);
	void SpawnSecretWall(const FLinearColor& WallColor, bool bIllusory);
	void BuildFloorAndCeiling(const FLinearColor& FloorColor, const FLinearColor& CeilingColor);
	void BuildWalls(const FLinearColor& WallColor);
	void PlaceTorchesAndLights(const FDungeonTheme& Theme);
	/** Masonry and dressing: pillars at corners, flagstones, banners, rubble (after torches, before layouts). */
	void BuildDetail(const FDungeonTheme& Theme, const FLinearColor& FloorColor);
	void BuildCeiling(const FDungeonTheme& Theme);
	/** A slab of wall, floor or ceiling: centre (room-relative), turned Yaw degrees, and its size. */
	void AddSlab(const FVector& Center, float Yaw, const FVector& Size, const FLinearColor& Color, bool bCollide = true,
		DelveSurfaces::ESurface Surface = DelveSurfaces::ESurface::Stone);
	void SpawnFurniture();
	/** Dresses the room with pieces from its theme's kit: pilasters, shelves, braziers, bones... */
	void DressRoom();
	/** Builds one piece at a room-relative spot, turned to Yaw. */
	void AddProp(const DelveProps::FProp& Prop, const FVector& Spot, float Yaw);
	/** Monster-blocking footprint of a piece: circles along its width. */
	void AddPropFootprint(FDelveNav& InNav, const DelveProps::FProp& Prop, const FVector& Spot, float Yaw) const;
	void SpawnChest(const FVector& RelativeLocation, int32 Tier, bool bMimic, bool bVault);
	/** A spot against a straight stretch of wall, Inset from its face, clear of doorways (room-relative). */
	bool FindWallSpot(float Inset, float Clearance, FVector& OutSpot, FVector* OutInward = nullptr) const;
	/** A spot on open floor with this much clearance, away from doorways and things already placed. */
	bool FindFloorSpot(float Clearance, FVector& OutSpot, float MinFromHeart = 0.f, float MaxFromHeart = 1e9f) const;
	/** Would an obstacle (added to a copy of the nav) still leave every doorway, and the stairs to every level, reachable? */
	bool KeepsWaysOpen(const FDelveNav& WithObstacle) const;
	bool WaysOpen(const FDelveNav& WithObstacle, const DelveLevels::FLevels& WithLevels) const;

	/** Rolls this room's balconies and pits (if any) and keeps their ground solid while the room is dressed. */
	void PlanLevels();
	bool LevelFits(const DelveLevels::FFeature& Feature) const;
	void BuildLevels(const FDungeonTheme& Theme, const FLinearColor& WallColor, const FLinearColor& FloorColor);
	/** Once the room is dressed: the levels become walkable, their drops walls in the pathfinding. */
	void OpenLevels();
	bool TryPillar(const FVector& RelativeBase, float Radius, const FLinearColor& Color);
	/** How a layout's block is drawn (its footprint is the same box either way). */
	enum class EBlockLook : uint8 { Plain, Rubble, Masonry, BrokenWall };
	bool TryBox(const FVector& RelativeCenter, const FVector& Size, const FLinearColor& Color, EBlockLook Look = EBlockLook::Plain);
	/** Draws a layout block in the given look, filling the box Size centred at RelativeCenter. */
	void AddBlock(const FVector& RelativeCenter, const FVector& Size, const FLinearColor& Color, EBlockLook Look);
	bool IsSpotFree(const FVector& RelativeLocation, float Clearance) const;
	int32 RollChestTier(float IronWeight, float OrnateWeight) const;
	void TrialSucceeded();
	void BuildLayoutVariant(const FLinearColor& Accent);
	/** A fixed prop piece: added to the room's instanced mesh for that shape and colour. */
	void AddMesh(const TCHAR* MeshPath, const FVector& RelativeLocation, const FVector& Scale, const FLinearColor& Color, bool bCollide);
	void AddBox(const FVector& RelativeCenter, const FVector& Size, const FLinearColor& Color);
	/** One instance of MeshPath in Color; pieces sharing a shape, colour and collision are drawn as one mesh. */
	/** Returns which instanced mesh it went into. */
	int32 AddInstance(const TCHAR* MeshPath, const FTransform& Transform, const FLinearColor& Color, bool bCollide, bool bCastShadow,
		DelveSurfaces::ESurface Surface);
	void AddPillar(const FVector& RelativeBase, float Radius, const FLinearColor& Color);
	void AddLight(const FVector& RelativeLocation, const FLinearColor& Color, float Candelas, float Radius, bool bTorch = false);
	void AddTorch(const FVector& WallPoint, const FVector& Inward, const FLinearColor& FlameColor);

	void SpawnWave(ADungeonCharacter* Player, int32 Count, bool bAmbushWave = false);
	/** Picks how this fight is laid out, from the room's shape and where the player is. */
	ERoomFormation ChooseFormation(const FVector& PlayerLocation) const;
	ADungeonEnemy* SpawnEnemy(const FEnemyDef& Def, const FVector& Location, bool bElite, bool bIsSummon, bool bSecretFight = false);
	const FEnemyDef& PickThemeEnemy() const;
	/** A theme monster's id, by the theme's weights (heavy monsters kept off the first rooms). */
	int32 PickThemeEnemyId() const;
	FVector RandomInteriorPoint(const ADungeonCharacter* Player, float MinDistanceFromPlayer) const;
	/** Places where a monster can start a fight: open floor, clear of the doorways (room-relative). */
	void FindSpawnSpots();
	/**
	 * Where this monster starts, by the fight's formation and its own role: archers want distance and a
	 * clear shot, ambushers want to be out of sight, everyone wants a little space from the others.
	 */
	FVector PickSpawnSpot(const FEnemyDef& Def, const FVector& PlayerLocation, const FVector& PlayerFacing, ERoomFormation Formation, bool bAmbushWave);
	float GetPower() const;
	int32 DropLevel() const;

	void OnCleared(bool bGiveReward);
	void SpawnBossRewards(const FEnemyDef& BossDef);
	void RefreshDoors();

	ADungeonPickup* SpawnPickup(EPickupType Type, const FVector& Location, const FItemData& Item = FItemData(), int32 Amount = 0, int32 KeyIndex = INDEX_NONE);
	/** Where a boss room puts its two stairways (facing the hoard in the middle) and the portal home. Planned
	 *  when the room is built (PlanBossExits), so the floor has the stairwells' holes cut from the start. */
	void BossExitSpots(FVector (&OutStairs)[DelveStairs::NumRoutes], FVector& OutPortal, FRotator& OutFacing) const;
	/** The holes in this room's floor (room-relative), where the stairwells go down. */
	const TArray<DelveStairs::FHole>& GetFloorHoles() const { return FloorHoles; }
	/** Works out the exits from the walls alone, cuts holes for the stairwells, and keeps everything else out. */
	void PlanBossExits();
	/** Takes the lids off the holes as the stairs appear, and moves anything lying over them to the lip. */
	void OpenFloorHoles();
	/** One of the boss room's two stairways, built for where it leads. */
	ADungeonInteractable* SpawnStairs(int32 RouteIndex, const DelveStairs::FRoute& Route, const FVector& Location, const FRotator& Rotation);
	ADungeonInteractable* SpawnInteractable(EInteractKind Kind, const FString& Name, const FVector& Location, float Radius,
		int32 Tier = 0, bool bMimic = false, bool bVault = false, const FLinearColor& Tint = FLinearColor::White, const FRotator& Rotation = FRotator::ZeroRotator);
	ADungeonBreakable* SpawnBreakable(int32 Kind, const FVector& RelativeLocation, const FVector& Size, const FLinearColor& Color, float Yaw = 0.f);
	void SpawnGold(const FVector& Location, int32 Amount);
	FItemData UpgradeFor(const ADungeonCharacter* Player, int32 Bonus, float InEnchantChance) const;
	/** Rolls the player's luck: 0, or 1-2 extra items for a drop. */
	int32 RollLuckExtras() const;
	/** What a mimic leaves behind: its bonus loot plus whatever luck adds (rolled once). */
	TArray<FItemData> RollMimicHoard(const FEnemyDef& Def) const;
	/** Spawns a gear drop plus any extra items luck adds, scattered around the spot. */
	void SpawnGearWithLuck(const FVector& Location, const FItemData& Item);
	/** Now and then, one of the Enchanter's Bench's missing tools (see DelveEnchanter::DropChance). Returns which, or INDEX_NONE. */
	int32 MaybeDropBenchPiece(DelveEnchanter::ESource Source, const FVector& Location);

	UPROPERTY(VisibleAnywhere, Category = "Dungeon")
	TObjectPtr<USceneComponent> Root;

	/** Walkable outline and obstacles, room-relative (built alongside the geometry). */
	FDelveNav Nav;
	/** Balconies and pits, room-relative. */
	DelveLevels::FLevels Levels;
	/** While the room is dressed, Nav's first obstacles are the levels' ground, kept solid. */
	int32 ReservedObstacles = 0;
	/** The nav without the drops: for lines of sight and shots. */
	FDelveNav SightNav;
	/** Which instanced pieces the levels themselves are (slab, instance), for the tests. */
	TArray<FIntPoint> LevelParts;
	/** Solid boxes standing on the floor become obstacles the monsters path around. */
	void NoteObstacleBox(const FVector& RelativeCenter, const FVector& Size);
	FVector2D ToNav(const FVector& World) const;
	FVector FromNav(const FVector2D& Local, float Z) const;

	/** Every fixed piece of the room (walls, trim, pillars, props, torches): one instanced mesh per
	 *  shape, colour and collision, so a room of hundreds of pieces is a handful of components. */
	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Slabs;
	struct FSlabKey
	{
		const TCHAR* Mesh = nullptr;
		FLinearColor Color;
		DelveSurfaces::ESurface Surface = DelveSurfaces::ESurface::Plain;
		bool bCollide = true;
		bool bCastShadow = true;
	};
	TArray<FSlabKey> SlabKeys;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> FloorMesh;

	/** Boss rooms: where the exits go (world space), the holes cut for the stairwells (room-relative), and the
	 *  floor-coloured lids over them until the boss falls. */
	bool bBossExitsPlanned = false;
	FVector BossStairsAt[DelveStairs::NumRoutes];
	FVector BossPortalAt = FVector::ZeroVector;
	FRotator BossExitFacing = FRotator::ZeroRotator;
	TArray<DelveStairs::FHole> FloorHoles;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> HoleLids;
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> CeilingMesh;

	/** The room's shape, room-relative (counter-clockwise), and which corners sit partway along a curve. */
	TArray<FVector2D> Outline;
	TArray<bool> Soft;
	/** Openings in the walls: doorways and secret walls (room-relative ends). */
	TArray<FRoomWallGap> Gaps;
	/** Cracked wall or hidden entrance in this room's own wall: its ends, the way out, and what's behind. */
	bool bHasSecretGap = false;
	FVector2D SecretA = FVector2D(0.0, 0.0);
	FVector2D SecretB = FVector2D(0.0, 0.0);
	FVector2D SecretOut = FVector2D(1.0, 0.0);
	TArray<FVector2D> SecretBehind;
	float HeartClearance = 0.f;
	FRoomShape Shape;
	TArray<FVector2D> TorchSpots;        // where the torches hang (banners keep clear of them)
	TArray<FVector> FlameSpots;          // every flame that lights the room (torches, braziers, candles), relative to it
	TArray<FVector2D> BannerSpots;       // where banners hang (pieces on the wall keep clear)
	int32 PropLights = 0;                // lights added by pieces (braziers, altars), capped per room
	/** Every flame and spark in the room (torches, braziers, candles), moved each frame while it's drawn. */
	struct FFlame
	{
		int32 Slab = INDEX_NONE;
		int32 Instance = INDEX_NONE;
		FTransform Rest;
		bool bSpark = false;
		float Phase = 0.f;
	};
	TArray<FFlame> Flames;
	TArray<FVector2D> BrazierSpots;      // where braziers stand (the floor is scorched round them)
	/** Adds a piece's parts to the room's instanced meshes (its flames to Flames) without naming it. */
	void AddParts(const DelveProps::FProp& Prop, const FVector& Spot, float Yaw);
	/** What this room's walls, floor and ceiling are made of (from its theme). */
	DelveSurfaces::ESurface WallSurface = DelveSurfaces::ESurface::Stone;
	DelveSurfaces::ESurface FloorSurface = DelveSurfaces::ESurface::Stone;
	DelveSurfaces::ESurface CeilingSurface = DelveSurfaces::ESurface::Stone;
	int32 CeilingParts = 0;              // beams, ribs or stalactites under the ceiling
	TArray<FVector2D> CeilingFeet;       // where ribs and struts come down to the walls (banners keep clear)
	TArray<int32> ColumnCorners;         // outline corners with a half-column in them (no cobweb across those)
	TArray<FVector> FlatSpots;           // rugs, puddles and ritual circles on the floor: (x, y, radius); stains and cracks keep off
	TArray<FString> PropNames;           // what this room was dressed with (for the tests and the debug console)
	DelveProps::ESetPiece SetPiece = DelveProps::ESetPiece::None;   // furnished as a recognisable place (a library, a chapel...)
	TArray<FVector2D> RubbleSpots;       // where loose stone lies (footsteps crunch there)
	TArray<FVector2D> SpawnSpots;
	TArray<FVector2D> LastPicks;         // this wave's starting spots (also used to spread the next one out)
	ERoomFormation LastFormation = ERoomFormation::Scattered;
	// Pack tactics: the ring round the player, shared out every so often.
	TMap<const ADungeonEnemy*, float> SlotAngles;   // (keys are only compared, never followed)
	float SlotsTime = -10.f;

	UPROPERTY()
	TArray<TObjectPtr<UPointLightComponent>> Lights;
	/** Torches flicker; these are indices into Lights with each one's steady brightness. */
	TArray<int32> TorchLightIndices;
	TArray<float> TorchBaseIntensity;

	UPROPERTY()
	TArray<TObjectPtr<ADungeonDoor>> Doors;

	TArray<TWeakObjectPtr<ADungeonEnemy>> Spawned;
	TWeakObjectPtr<ADungeonGenerator> Generator;
	TArray<int32> KeysToDrop;

	ERoomType RoomType = ERoomType::Normal;
	int32 NodeIndex = INDEX_NONE;
	int32 Depth = 0;
	int32 Floor = 1;
	/** An upgrade of an item at CurrentLevel by Bonus, capped relative to this floor. */
	int32 CappedUpgradeLevel(int32 CurrentLevel, int32 Bonus) const;
	/** The rare echo drop: true (with the item) if this floor is well above your deepest and the roll succeeds. */
	bool RollEcho(Dungeon::EEchoSource Source, FItemData& OutItem, bool bForce = false) const;
	int32 ThemeIndex = 0;
	int32 BossId = INDEX_NONE;
	int32 AliveEnemies = 0;
	int32 PendingWave = 0;
	/** A wave's monsters still to spawn, a couple a frame so a big wave doesn't hitch. Counted as alive. */
	struct FQueuedSpawn
	{
		const FEnemyDef* Def = nullptr;
		FVector Location = FVector::ZeroVector;
		bool bElite = false;
	};
	TArray<FQueuedSpawn> QueuedSpawns;
	static constexpr int32 SpawnsPerFrame = 2;

	ESecretKind Secret = ESecretKind::None;
	int32 SecretAlive = 0;
	bool bTrialActive = false;
	float TrialDeadline = 0.f;
	int32 LastTrialTick = 0;
	TWeakObjectPtr<ADungeonInteractable> TrialPlinth;
	TArray<FVector> UsedSpots;     // room-relative spots taken by chests, plinths and pots
	/** A fallen delver's remains here: where (room-relative) and which way they face (see DelveRemains). */
	bool bRemainsPlaced = false;
	FVector RemainsSpot = FVector::ZeroVector;
	FVector RemainsFacing = FVector::ForwardVector;
	FLinearColor RoomFloorColor = FLinearColor::Gray;
	FLinearColor RoomTorchColor = FLinearColor::White;

	bool bVisited = false;
	bool bActivated = false;
	bool bCleared = false;
};
