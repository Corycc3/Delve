#pragma once

#include "CoreMinimal.h"
#include "DelveLevels.h"
#include "GameFramework/Actor.h"
#include "DungeonTypes.h"
#include "DelveFloorPlan.h"
#include "DungeonGenerator.generated.h"

class ADungeonRoom;
class ADungeonDoor;

/** One room of the floor. The rooms form a tree (through their doorways) rooted at the entrance. */
struct FDungeonNode
{
	int32 Parent = INDEX_NONE;
	int32 Depth = 0;
	TArray<int32> Children;

	// Its shape, in floor-plan space (centimetres from the dungeon origin, X and Y as in the world).
	TArray<FVector2D> Outline;     // counter-clockwise
	TArray<bool> Soft;             // per corner: partway along a curve
	TArray<int32> Triangles;       // the floor, as index triples into Outline (for the map)
	FVector2D Heart = FVector2D(0.0, 0.0);   // the roomiest spot (the room actor sits here)
	float HeartClearance = 0.f;
	bool bOuter = false;

	/** The doorway from the parent: its middle on the shared wall, and the way into this room. */
	FVector2D DoorMid = FVector2D(0.0, 0.0);
	FVector2D DoorDir = FVector2D(1.0, 0.0);

	bool bLocked = false;           // the door to the parent needs a key
	int32 LockKey = INDEX_NONE;     // which key opens it
	TArray<int32> Keys;             // keys that drop in this room once it is cleared

	ERoomType Type = ERoomType::Normal;
	/** A fallen delver's remains lie here (very rare; see DelveRemains). */
	bool bRemains = false;

	ESecretKind Secret = ESecretKind::None;
	/** Cracked walls and hidden entrances: the gap in an outside wall, and what's behind it. */
	FVector2D SecretA = FVector2D(0.0, 0.0);
	FVector2D SecretB = FVector2D(0.0, 0.0);
	FVector2D SecretOut = FVector2D(1.0, 0.0);
	TArray<FVector2D> SecretBehind;

	TWeakObjectPtr<ADungeonRoom> Room;
	TWeakObjectPtr<ADungeonDoor> DoorToParent;
};

/**
 * Builds a floor Dungeoneering-style: 21-31 rooms of all shapes sharing their walls (see FFloorPlan),
 * joined by doorways in a tree from the entrance, the boss at the far end, and a chain of key/gate
 * puzzles that is always solvable.
 */
UCLASS()
class DELVE_API ADungeonGenerator : public AActor
{
	GENERATED_BODY()

public:
	ADungeonGenerator();

	virtual void Tick(float DeltaSeconds) override;

	void Generate(int32 InFloor, int32 Seed, int32 InThemeIndex, int32 InBossId);
	/** Ask for a wandering trader's camp on the next floor generated (it may not fit; check HasTrader). */
	void SetWantTrader(bool bWant) { bWantTrader = bWant; }
	bool HasTrader() const;
	/** Ask for a fallen delver's remains on the next floor generated (in an ordinary combat room; check HasRemains). */
	void SetWantRemains(bool bWant) { bWantRemains = bWant; }
	bool HasRemains() const;
	FVector GetStartLocation() const;
	void ClearDungeon();
	void TrackActor(AActor* Actor);

	const TArray<FDungeonNode>& GetNodes() const { return Nodes; }
	/** Hides rooms you can't possibly see from the one you're in. */
	void UpdateRoomVisibility();
	int32 GetVisibleRoomCount() const { return VisibleRooms; }
	ADungeonRoom* GetCurrentRoom() const { return Nodes.IsValidIndex(CurrentRoomIndex) ? Nodes[CurrentRoomIndex].Room.Get() : nullptr; }
	/** Which room a world location is in (INDEX_NONE if none). Checks Hint first, then its neighbours. */
	int32 RoomIndexAt(const FVector& WorldLocation, int32 Hint = INDEX_NONE) const;
	/** Rooms joined to this one by a doorway (or a secret wall). */
	TArray<int32> LinkedRooms(int32 Index) const;
	static FVector2D ToPlan(const FVector& World);
	static FVector ToWorld(const FVector2D& Plan, float Z = 0.f);

	int32 GetCurrentRoomIndex() const { return CurrentRoomIndex; }
private:
	bool bWantTrader = false;
	bool bWantRemains = false;
public:

	// ---- Debug views (console: DelveShowNav, DelveShowRooms, DelveSelfTest) ----------------------
	static bool bShowNav;     // the room you're in: walkable area, props, openings, spawn spots, routes, pack slots
	static bool bShowRooms;   // every room's outline, doorway and number
	/** Checks the floor you're on (shapes, doorways, reachability, gates, light, keys); returns the problems found. */
	int32 SelfTest(TArray<FString>& OutLines) const;
	int32 GetFloor() const { return Floor; }

private:
	/** Lays out the rooms (the floor plan) and copies them into Nodes. */
	bool PlanFloor(FRandomStream& Rng, int32 TargetRooms);
	void ChooseBossAndLocks(FRandomStream& Rng);
	void PlaceKeys(FRandomStream& Rng);
	void ChooseSpecialRooms(FRandomStream& Rng);
	/** Hides exactly four secrets on the floor (when there are enough suitable rooms). */
	void ChooseSecrets(FRandomStream& Rng);
	/** Picks the room for a fallen delver's remains, if they were asked for. */
	void ChooseRemains(FRandomStream& Rng);
	void SpawnLayout();
	void DrawDebugViews() const;

	TArray<FDungeonNode> Nodes;
	FFloorPlan Plan;
	int32 PlanBoss = INDEX_NONE;
	TArray<TWeakObjectPtr<AActor>> Tracked;

	int32 Floor = 1;
	int32 ThemeIndex = 0;
	int32 BossDefId = 0;
	int32 BossIndex = INDEX_NONE;
	int32 CurrentRoomIndex = INDEX_NONE;
	int32 VisibleRooms = 0;

	/** One floor and one ceiling under and over the whole level (rooms only draw theirs). */
	UPROPERTY()
	TObjectPtr<class UBoxComponent> FloorCollision;
	/** With pits on the floor, the floor is several boxes around their holes (FloorCollision is the first). */
	UPROPERTY()
	TArray<TObjectPtr<class UBoxComponent>> FloorPieces;
	/** The boxes (plan space) the floor's collision is made of: for the tests. */
	TArray<DelveLevels::FFloorBox> FloorBoxes;
	UPROPERTY()
	TObjectPtr<class UBoxComponent> CeilingCollision;
};
