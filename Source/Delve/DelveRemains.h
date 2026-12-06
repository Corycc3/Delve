#pragma once

#include "CoreMinimal.h"
#include "DungeonTypes.h"
#include "DelveRoomProps.h"

/**
 * A fallen delver: the bones of an adventurer who got this far and no further, slumped against a wall with their
 * kit about them. Very rare: once you find one, the next can't turn up for FirstFloor floors, and it surely has by
 * LastFloor (every floor in between is equally likely to be the one). The floors count across expeditions and are
 * saved. Searching the remains (once the room is clear) spills their pack: KitPieces pieces of gear above anything
 * the floor gives, every weapon and armour piece enchanted, a heavy purse and draughts. Like all loot it is haul
 * until you take the portal home.
 */
namespace DelveRemains
{
	constexpr int32 FirstFloor = 50;
	constexpr int32 LastFloor = 100;

	/** Chance that the next floor holds remains, after FloorsSince floors without finding any (the next floor is
	 *  number FloorsSince + 1): 0 before FirstFloor, then 1 / (floors left up to LastFloor), so each floor from
	 *  FirstFloor to LastFloor is equally likely to be where they lie; 1 from LastFloor on. */
	float Chance(int32 FloorsSince);

	// ---- What they carried ----------------------------------------------------------------
	constexpr int32 KitPieces = 4;
	/** The kit's level is this far above the item level of the floor (or your deepest floor, if deeper). One past
	 *  the cap on boss and chest upgrades: nothing else in the dungeon drops gear this good for the floor. */
	constexpr int32 LevelAboveFloor = 3;
	constexpr int32 Draughts = 2;

	int32 KitLevel(int32 Floor, int32 Deepest);
	/**
	 * The slots the kit fills: the KitPieces worn slots furthest behind Level (empty ones first; the off hand is
	 * skipped behind a two-handed weapon). Equipped is indexed by EGearSlot.
	 */
	TArray<EGearSlot> ChooseSlots(const TArray<FItemData>& Equipped, int32 Level);
	/** One piece for a slot: the same kind of item you wear there (any kind for an empty slot), at Level.
	 *  Weapons and armour are always enchanted; jewellery carries its best of three rolls of properties. */
	FItemData KitPiece(const TArray<FItemData>& Equipped, EGearSlot Slot, int32 Level);
	/** Everything in their pack, for a player wearing Equipped. */
	TArray<FItemData> RollKit(const TArray<FItemData>& Equipped, int32 Floor, int32 Deepest);
	/** Gold in their purse (Power: the room's power, as for chests). About five ornate chests' worth. */
	int32 PurseGold(float Power);

	/** Who they were (scratched inside their shield). */
	constexpr int32 NumNames = 16;
	FString DelverName(int32 Index);

	// ---- How they look --------------------------------------------------------------------
	/** In the piece's own space: their back to a wall at X = -HalfDepth, facing +X, origin on the floor. */
	/** The bones (sitting slumped against the wall, one leg out), the cloak under them and their burnt-out lantern. */
	DelveProps::FProp Bones();
	/** Their kit lying about them: helmet, broken sword, shield against the wall, pack. Hidden once searched. */
	DelveProps::FProp Gear();
	constexpr float HalfDepth = 55.f;
	constexpr float HalfWidth = 105.f;
	/** How far out from their origin their outstretched leg and sword reach. */
	constexpr float FrontReach = 105.f;
}
