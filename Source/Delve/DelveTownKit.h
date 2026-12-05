#pragma once

#include "CoreMinimal.h"
#include "DelveRoomProps.h"

/**
 * The town's buildings and furniture, assembled from basic shapes like the dungeon's room pieces
 * (DelveProps::FProp), so the whole town is drawn with a few dozen instanced meshes.
 * Each piece is described in its own space: its front faces +Y, origin on the ground at its middle.
 */
namespace DelveTownKit
{
	/** The warm colour of lit windows and lantern glass (the town dims and lights them by the hour). */
	FLinearColor WindowGlow();

	using DelveProps::FProp;

	enum class ERoof : uint8 { Thatch, Slate, Tile };

	struct FHouse
	{
		float Length = 800.f;       // along X
		float Depth = 600.f;        // along Y (the door is on the +Y face)
		float WallHeight = 400.f;
		FLinearColor Wall = FLinearColor(0.82f, 0.78f, 0.68f);   // plaster
		FLinearColor Timber = FLinearColor(0.16f, 0.1f, 0.055f);
		ERoof Roof = ERoof::Thatch;
		bool bStone = false;        // dressed stone walls instead of timber and plaster
		bool bWindowBoxes = false;
		int32 Seed = 1;
	};

	/** A timber-framed house: stone plinth, plastered panels between posts, beams and braces, a steep
	 *  gabled roof (thatch, slate or red tile), a chimney, a planked door, shuttered windows that glow. */
	FProp House(const FHouse& Spec);
	/** Where the warm light by a house's door goes (in its own space). */
	FVector HouseDoorLight(const FHouse& Spec);

	/** A market stall: posts, a counter of produce, a striped awning. */
	FProp MarketStall(const FLinearColor& Stripe, int32 Seed);
	/** A lantern on a post with a bracket arm (the light goes at LanternLight). */
	FProp LanternPost();
	FVector LanternLight();
	/** A post-and-rail fence from A to B (ground positions, in the town's space; build at the origin). */
	FProp Fence(const FVector2D& A, const FVector2D& B, const FLinearColor& Wood);
	/** Trees: a broad-leafed one (layered canopy) or a conifer. */
	FProp Tree(bool bConifer, float Scale, int32 Seed);
	/** A small rowing boat, lying in the water. */
	FProp Boat();
	/** The smith's open forge: a brick hearth with a hood and chimney, bellows, a quench tub. */
	FProp Forge();
	/** A strip of beaten earth path from A to B. */
	FProp Path(const FVector2D& A, const FVector2D& B, float Width);
	/** A hanging sign on a bracket (inn, smithy...). */
	/** Where on a house: the top of its chimney, a point on its ridge (AlongX from the middle), and the sill
	 *  under a ground-floor front window at X (all in the house's own frame). */
	FVector ChimneyTop(const FHouse& H);
	FVector RidgeTop(const FHouse& H, float AlongX);
	FVector FrontSill(const FHouse& H, float X);

	/** Little creatures, facing +X with their feet at Z = 0, in pieces for their moving parts. */
	FProp Hen(const FLinearColor& Feathers);
	FProp CatBody(const FLinearColor& Fur);
	FProp CatHead(const FLinearColor& Fur);   // about the neck
	FProp CatTail(const FLinearColor& Fur);   // about the root of the tail
	FVector CatNeck();
	FVector CatTailRoot();
	FProp BirdBody(const FLinearColor& Feathers);
	FProp BirdWing(const FLinearColor& Feathers, float Side);   // about the shoulder
	FVector BirdShoulder(float Side);

	/** What a shop's sign shows. */
	enum class ESign : uint8 { Tankard, Anvil, CoinPurse, Coins };
	/** A carved sign hanging from an iron arm (the arm runs out along +Y from the wall; the board hangs below
	 *  it, the emblem carved on both faces). Its swinging parts are those below Z = 0 (the arm's height). */
	FProp HangingSign(const FLinearColor& Board, ESign Emblem);
}
