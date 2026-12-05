#pragma once

#include "CoreMinimal.h"

/**
 * The eight floor keys, each an old iron key of its own design: an ornate bow (the handle), collars
 * on the shank, and a bit whose wards are cut its own way. A key's design matches its gate's emblem
 * and its icon on the map, so a key can be told apart by shape as well as by colour.
 *
 * A design is a flat silhouette made of small convex pieces (bands of arcs, bars, teeth), drawn as is
 * by the HUD and given thickness for the key you pick up and the emblem on its gate. Units: centimetres
 * of a key about 40 cm long, the shank along +X (bow at the left, bit at the right), the bit hanging
 * down (-Y), centred on the middle of the shank.
 */
namespace DelveKeys
{
	constexpr int32 NumDesigns = 8;

	/** The pieces of a key's silhouette: each a convex polygon, counter-clockwise. */
	const TArray<TArray<FVector2D>>& Silhouette(int32 KeyIndex);

	/** The design's name: Trefoil, Quatrefoil, Heart, Crown, Fleur, Twin-Loop, Gothic, Sunwheel. */
	const TCHAR* DesignName(int32 KeyIndex);

	/** The silhouette's bounds (for fitting icons). */
	FBox2D Bounds(int32 KeyIndex);

	/**
	 * The key as a solid: every piece extruded Thickness deep (centred on Z = 0), scaled by Scale.
	 * Faces are wound both ways, so they show whichever way the engine culls.
	 */
	void BuildSolid(int32 KeyIndex, float Scale, float Thickness, TArray<FVector>& OutVertices, TArray<int32>& OutTriangles, TArray<FVector>& OutNormals);
}
