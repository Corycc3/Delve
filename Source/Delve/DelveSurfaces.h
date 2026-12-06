#pragma once

#include "CoreMinimal.h"

class UTexture2D;
class UMaterialInterface;

/**
 * Surfaces: real materials for everything in the game. Each surface is a pair of tiling textures made
 * in code (a detail map: colour variation and roughness; a normal map: the fine relief), applied by one
 * of the project's master materials (built by Content/Python/init_unreal.py when the editor opens).
 * The textures are projected from three sides in the material, so the procedural models need no UVs.
 * Without the master materials the game falls back to flat colours on the engine's basic material.
 */
namespace DelveSurfaces
{
	enum class ESurface : uint8
	{
		Plain,     // painted, glazed or otherwise smooth
		Stone,     // dungeon walls and floors, golems
		Wood,
		Metal,
		Cloth,
		Leather,
		Skin,
		Hair,      // also fur
		Bone,
		Brick,     // dressed masonry: blocks in courses with mortar (built walls)
		Rock,      // rough natural rock (cave walls and ceilings)
		Earth,     // packed dirt and pebbles (cave floors)
		Flame,     // fire, embers and lit windows: glows by itself
		Water,     // the sea, the well, puddles: ripples drifting across it (its own master material)
		// Creature and gear surfaces (the generated models):
		Scales,    // overlapping rows of domed scales: serpents, lizard-like beasts
		Chitin,    // glossy shell plates with fine seams and pits: spiders and other crawlers
		Crystal,   // flat facets with bright edges and inner streaks: crystal creatures
		Slime,     // wet, glossy ooze with bubbles caught in it
		Mist,      // soft wisps drifting down, faintly glowing: wraiths and other spirits
		Fungus,    // spongy, pitted and flecked: mushroom folk
		Mail,      // rows of riveted iron rings: mail armour
		Iron,      // blackened, hammered iron: dimpled by the hammer, patched with forge scale (guards, bands, fittings)
		Gem,       // a cut stone: the crystal's facets at a jeweller's scale, glinting
		Num
	};

	struct FSurfaceInfo
	{
		const TCHAR* Name;
		float Roughness;        // base roughness (the detail map varies it)
		float Metallic;
		float TileCm;           // how many centimetres one repeat of the texture covers
		float NormalStrength;
		bool bSkin;             // uses the skin master material (light scatters through it)
		float Glow = 0.f;       // light of its own (emissive, as a multiple of its colour)
		bool bWater = false;    // uses the water master material (rippling, glossy)
	};

	const FSurfaceInfo& Info(ESurface Surface);

	constexpr int32 TextureSize = 256;

	/** The detail map, BGRA: colour as a multiplier on the tint (sRGB-encoded, 188 = x1), roughness
	 *  multiplier in alpha (128 = x1). Tiles seamlessly. */
	void PaintDetail(ESurface Surface, int32 Size, TArray<uint8>& OutBGRA);

	/** The normal map, BGRA with X in red and Y in green (Unreal's convention), Z in blue. Tiles seamlessly. */
	void PaintNormal(ESurface Surface, int32 Size, TArray<uint8>& OutBGRA);

	/** A box-filtered half-size copy of a square BGRA image (normals are renormalised). */
	void Downsample(const TArray<uint8>& In, int32 Size, bool bNormal, TArray<uint8>& Out);

	/** A best guess at a surface for scenery that only has a colour: browns are wood, greys are stone. */
	ESurface GuessFromColor(const FLinearColor& Color);

	/** The body surface for a monster, from its name (skeletons are bone, golems stone, rats fur...). */
	ESurface ForMonster(const FString& Name);

	// ---- Engine side -------------------------------------------------------------------------------

	/** Starts painting every surface's textures on worker threads. */
	void Prewarm();

	/** The master material for a surface (skin or general), or nullptr if the project has none yet. */
	UMaterialInterface* MasterMaterial(bool bSkin);
	/** The master material for a surface: water, skin or the ordinary one. */
	UMaterialInterface* MasterFor(ESurface Surface);

	/** A surface's texture (made on first use; kept for the rest of the session). */
	UTexture2D* Texture(ESurface Surface, bool bNormal);
}
