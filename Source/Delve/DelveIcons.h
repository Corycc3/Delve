#pragma once

#include "CoreMinimal.h"
#include "DungeonTypes.h"

/** What a piece of an item icon is made of: decides its colour, texture and how it takes the light. */
enum class EIconMat : uint8
{
	Metal,    // in the item's tier colour: blades, heads, plates (leather on soft goods at the Leather and Dragonhide tiers)
	Wood,     // hafts and shield planks, with grain
	Leather,  // grips, straps, belts, cuffs
	Gold,     // fittings: pommels, guards, studs, buckles
	Gem,      // stones (ruby, or the enchantment's colour on magical items)
	Iron,     // dark blackened metal: rivets, soles, the gaps behind mail
	Hole,     // recessed dark: eye slits, neck openings, stitching
	Paint,    // a painted surface in the piece's own Color, worn and chipped to the wood beneath (shield fields)
	Hide,     // leather dyed in the item's tier colour (backpacks)
	Cloth,    // woven fabric in the piece's own Color (bedrolls, padding)
	Mail,     // riveted mail in the tier colour: a fine weave of small interlocking rings
	MailBrass // brass mail rings (hems and cuffs)
};

/** The cross-section of a piece: how its surface rises from its edge. */
enum class EIconProfile : uint8
{
	Bevel,    // rounded edges and a flat top (plates, shield faces, blades with a fuller)
	Dome,     // rounded right across (rods, hafts, pommels, rings: a cylinder or a ball)
	Ridge,    // rises to a sharp crest along the middle (diamond blades, spear points, flanges)
	Pillow,   // rounded edges and a smooth swell across the whole shape (breastplates, greaves, helm skulls)
	Flat      // no relief (stitching, plank seams)
};

/** Poly: any simple outline (convex or not). Stroke: a line through Points whose width follows Radii (a point where it reaches 0). */
enum class EIconShape : uint8 { Poly, Circle, Capsule, Annulus, Stroke };

/** One shape of an icon, in a 100 x 100 box (X right, Y down). Later pieces lie on top of earlier ones. */
struct FIconPiece
{
	EIconShape Shape = EIconShape::Poly;
	TArray<FVector2D> Points;            // Poly: the outline. Stroke: the path
	TArray<float> Radii;                 // Stroke: half-width at each point
	FVector2D A = FVector2D(0.0, 0.0);   // Circle and Annulus: centre. Capsule: one end
	FVector2D B = FVector2D(0.0, 0.0);   // Capsule: the other end
	float R0 = 0.f;                      // Circle and Capsule: radius. Annulus: inner radius
	float R1 = 0.f;                      // Annulus: outer radius
	float SquashY = 1.f;                 // Circle and Annulus: vertical squash (an ellipse seen at a slant)
	EIconMat Mat = EIconMat::Metal;
	EIconProfile Profile = EIconProfile::Bevel;
	float Lift = 0.f;                    // height of its edge above the background
	float Depth = 1.f;                   // how high its relief rises (negative: a groove)
	float BevelWidth = 3.f;              // Bevel: how wide the rounded edge is
	float Grain = -1.f;                  // direction of grain or brushing (radians); below zero: along the piece
	FLinearColor Color = FLinearColor(0.5f, 0.1f, 0.08f);   // Paint and Cloth: the colour
};

/**
 * Inventory pictures for every kind of item, painted at run time (no image files): each piece has a
 * shape, a material and a cross-section, and the painter lights every pixel like a small render.
 *
 *   Height:   each piece's profile gives a surface (ridged blades, domed pommels and helms, round
 *             hafts, torus-shaped rings), so the light picks out real form.
 *   Lighting: a key light from the top left, soft ambient, crevices darkened by occlusion.
 *   Metal:    reflects a studio sky and a bright horizon, tinted by the tier, with a sharp highlight,
 *             brushed along its length and lightly scratched.
 *   Others:   wood grain, pebbled leather, warm polished gold, glossy gems with an inner glow.
 *   Finish:   anti-aliased, a thin dark outline and a soft drop shadow.
 *
 * The HUD paints each icon once per tier, enchantment and size, and keeps it as a texture.
 */
namespace DelveIcons
{
	/** The pieces of an item's icon. Armour has a leather design too (the Leather and Dragonhide tiers). */
	const TArray<FIconPiece>& ForType(EItemType Type, bool bLeather = false);

	struct FPaintInput
	{
		EItemType Type = EItemType::None;
		FLinearColor TierColor = FLinearColor::White;      // as shown on screen
		FLinearColor GemColor = FLinearColor(0.75f, 0.06f, 0.1f);
		bool bLeather = false;                              // Metal pieces are leather (soft goods at Leather/Dragonhide)
	};

	/** The inputs for an item: its tier colour, gem colour (enchantment) and whether it's leather. */
	FPaintInput InputFor(const FItemData& Item);

	/**
	 * Paints the icon into Size x Size pixels, 4 bytes each in B, G, R, A order (sRGB, straight alpha),
	 * ready to copy into a PF_B8G8R8A8 texture.
	 */
	void Paint(const FPaintInput& Input, int32 Size, TArray<uint8>& OutBGRA);
}
