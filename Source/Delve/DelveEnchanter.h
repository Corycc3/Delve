#pragma once

#include "CoreMinimal.h"
#include "DungeonTypes.h"
#include "DelveRoomProps.h"

/**
 * The Enchanter's Bench, in Lanternrest. An old enchanter's eight tools lie scattered through the Shifting
 * Dungeon, as rare finds in boss hoards, mimics' hoards and ornate chests. Each one is haul until you bring it
 * home (the dungeon keeps it if you fall, and it can turn up again). Once all eight are on the bench, it offers
 * two services, for gold:
 *  - reroll one property of a ring, necklace or bracelet (the other lines stay as they are), and
 *  - move an enchantment from one item onto an unenchanted one (the item it comes from crumbles to dust).
 * Owned pieces are a bit mask: bit N is piece N.
 */
namespace DelveEnchanter
{
	constexpr int32 NumPieces = 8;
	constexpr int32 AllPieces = (1 << NumPieces) - 1;

	/** Where a piece can turn up. */
	enum class ESource : uint8 { Boss, Mimic, HiddenChest, OrnateChest };

	/** Chance that one boss hoard, mimic's hoard or chest brings a piece (while any are still missing). */
	float DropChance(ESource Source);

	/** "Etching Stylus" (say "the Etching Stylus"). */
	FString PieceName(int32 Piece);
	int32 Count(int32 Mask);
	bool IsComplete(int32 Mask);
	bool Has(int32 Mask, int32 Piece);

	/** Which piece a drop brings, or INDEX_NONE: Roll and Pick are uniform in [0, 1). Never a piece in Owned
	 *  (owned, carried, or already lying on this floor), and nothing at all once every piece is in Owned. */
	int32 RollPiece(ESource Source, int32 Owned, float Roll, float Pick);

	/** A piece's little model, standing on z = 0 at its middle (about 10-20 cm across). */
	DelveProps::FProp PieceProp(int32 Piece);

	/** The bench's pavilion (in its own space: the bench's front faces +X, origin on the ground at the middle). */
	DelveProps::FProp Pavilion();
	/** The tools are drawn this much larger on the bench, so they read from a few steps away. */
	constexpr float BenchToolScale = 1.8f;
	/** Where each tool lies on the bench top (in the pavilion's space). */
	FVector PieceSpot(int32 Piece);
	/** Lit only once the bench is whole: the rune ring on the floor, the lamp's glass and the crystal over the bench. */
	DelveProps::FProp Awakened();
	/** The lamp's light (in the pavilion's space), lit once the bench is whole. */
	FVector LampPoint();
	FLinearColor GlowColor();
	/** Where you stand to use the bench (in the pavilion's space). */
	FVector UsePoint();

	// ---- The services ---------------------------------------------------------------------------
	/** Each reroll of the same item costs this much more than the last. */
	constexpr float RerollGrowth = 1.5f;
	/** The growth stops counting after this many rerolls. */
	constexpr int32 RerollGrowthCap = 10;

	/** Can this line of this item be rerolled? (jewellery, and a line it has) */
	bool CanReroll(const FItemData& Item, int32 Line);
	/** The gold the next reroll of this item costs (grows with its level and how often it has been rerolled). */
	int32 RerollCost(const FItemData& Item);

	enum class EMoveCheck : uint8
	{
		Ok,
		NoEnchant,         // the source carries no enchantment
		SameItem,
		NoTarget,          // nothing in that cell
		TargetEnchanted,   // the target already carries one
		TargetJewellery    // rings, necklaces and bracelets carry properties, never enchantments
	};
	/** Can From's enchantment go onto To? bSameItem: they're the same cell. */
	EMoveCheck CheckMove(const FItemData& From, const FItemData& To, bool bSameItem);
	FString MoveCheckText(EMoveCheck Check);
	/** The gold it costs to move From's enchantment onto To. */
	int32 MoveCost(const FItemData& From, const FItemData& To);
}
