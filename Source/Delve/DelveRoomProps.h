#pragma once

#include "CoreMinimal.h"
#include "DungeonTypes.h"

struct FDungeonTheme;

/**
 * Room pieces: the architecture and clutter that dress a room (pilasters, columns, bookshelves,
 * braziers, sarcophagi, bone piles, crystal clusters, roots...). Each piece is assembled from the
 * engine's basic shapes, so it is drawn with the room's instanced meshes: a room full of pieces still
 * costs only a few dozen draw calls. Pieces are described in their own space (X out from the wall
 * into the room, Y along the wall, Z up, origin on the floor under the piece's middle); the room
 * turns and places them.
 */
namespace DelveProps
{
	enum class EShape : uint8 { Cube, Cylinder, Sphere, Cone };

	const TCHAR* MeshPath(EShape Shape);

	struct FPart
	{
		EShape Shape = EShape::Cube;
		FVector Location = FVector::ZeroVector;   // centre of the shape, in the piece's space
		FRotator Rotation = FRotator::ZeroRotator;
		FVector Size = FVector(100.0, 100.0, 100.0);   // centimetres (the basic shapes are 100 cm)
		FLinearColor Color = FLinearColor::White;
		DelveSurfaces::ESurface Surface = DelveSurfaces::ESurface::Plain;
		bool bSolid = false;                      // blocks the player
	};

	struct FPropLight
	{
		FVector Location = FVector::ZeroVector;
		FLinearColor Color = FLinearColor::White;
		float Candelas = 100.f;
		float Radius = 600.f;
	};

	/** The colours a floor's pieces are made in (few, so pieces share instanced meshes). */
	struct FStyle
	{
		FLinearColor Stone, DarkStone, Wood, DarkWood, Iron, Cloth, Wax, Flame, Bone, Plant, Crystal, Water, Gold, Straw, Ember, Brass, Copper, Vein;
	};

	enum class EKind : uint8
	{
		// Against a wall
		Bookshelf, WeaponRack, Shelf, Barrels, Sarcophagus, Altar, Bench, Workbench, SkullNiche,
		// Standing in the room
		Brazier, Candles, FallenColumn, BrokenColumn, Urn, Anvil, Table, RitualCircle, Well,
		// Heaped in corners
		Rubble, Bones, Mushrooms, Crystals, Hay, Sacks, Stalagmites, GoldPile,
		// Hung on walls (no footprint)
		Chains, Icicles, Roots, Pilaster,
		// Flat on the floor
		Puddle,
		// Furniture for set-piece rooms
		Lectern, ArmourStand, LongTable, Pew,
		// The deep themes: the engine halls' machinery, the gloam's basalt and shrouded mirrors, the petrified
		// court's statues, the heartstone's veins and the unmade deep's loose masonry
		Gearwork, Piston, Pipes, Coil, Scrap, Basalt, Mirror, Ash, Statue, Fountain, Throne, Veins, HeartMass, FloatingStones, BrokenArch,
		// Finishing touches (placed by the room itself, not drawn from the kits)
		Cobweb, Rug, Banner,
		Num
	};

	enum class EPlace : uint8 { Wall, Floor, Corner, Hung, Flat };

	struct FProp
	{
		EKind Kind = EKind::Rubble;
		TArray<FPart> Parts;
		TArray<FPropLight> Lights;
		float HalfDepth = 30.f;    // out from the wall (X)
		float HalfWidth = 30.f;    // along the wall (Y)
		bool bBlocks = false;      // monsters walk round it (and the room checks it can't cut a doorway off)
	};

	const TCHAR* Name(EKind Kind);
	EPlace PlaceOf(EKind Kind);

	FStyle MakeStyle(const FDungeonTheme& Theme);

	/** Builds one piece (with a little random variety). */
	FProp Make(EKind Kind, const FStyle& Style);

	/**
	 * A banner on its rod, hung against the wall (X out from the wall face, which is at X = -HalfDepth).
	 * Torn banners hang in ragged strips of different lengths; whole ones end in a point and carry an emblem.
	 */
	FProp Banner(const FStyle& Style, const FLinearColor& Cloth, bool bTorn, float WallHeight);
	/** A cobweb strung across the top of a corner. The corner is at the origin, X bisects it, CornerAngle is its inside angle. */
	FProp Cobweb(const FStyle& Style, float CornerAngle, float Size, float WallHeight);
	/** A rug flat on the floor, Length along X: border, field, medallion and fringe. Worn rugs are faded and frayed. */
	FProp Rug(const FStyle& Style, float Length, float Width, bool bWorn, bool bRound);
	/**
	 * A wall torch, in two pieces so a lever torch can tilt its handle: the sconce (an iron plate and
	 * bracket holding a cup, with soot on the wall above) and the torch in it (a wooden handle, a pitch-
	 * soaked head bound with iron, embers and a layered flame throwing sparks). Both are in the wall's
	 * frame: X out from the wall face (at X = 0), the torch's height at Z = 0.
	 */
	FProp TorchSconce(const FStyle& Style);
	FProp TorchHandle(const FStyle& Style, const FLinearColor& Flame);
	/** Where the cup the torch sits in is (the lever torch tilts about it), and where its light goes. */
	FVector TorchCup();
	FVector TorchLightSpot();
	/** Whether a flame part is a spark (rises and dies) rather than a flame (licks and sways). */
	bool IsSpark(const FPart& Part);
	/** Whether a part moves as fire: a tongue of flame or a spark (embers, lit windows and lantern glass glow but keep still). */
	bool IsLivingFlame(const FPart& Part);
	/** How a flame part moves at a moment, from where it rests: flames lick and sway about their base,
	 *  sparks rise and die away. Phase spreads them out so no two move together. */
	FTransform AnimateFlame(const FTransform& Rest, bool bSpark, float Phase, float Time);

	/**
	 * Age and wear. Wall pieces are in the wall's frame (X out from the face at X = 0); floor pieces lie
	 * flat, centred on their spot. Walls get no cracks: hairline cracks are how a breakable secret wall
	 * gives itself away, and that tell has to stay readable.
	 */
	struct FWear
	{
		float Damp = 0.f;        // chance per wall stretch of a damp stain at its foot
		float Moss = 0.f;        // of moss with it
		float Seep = 0.f;        // of water streaking down from above
		float Missing = 0.f;     // of stones fallen out (rubble below)
		float Blood = 0.f;       // old bloodstains: expected per room
		float Debris = 0.f;      // scattered stones and bones: piles per room
		float FloorCracks = 0.f; // per room
		bool bRime = false;      // seeping water freezes to pale rime
	};
	FWear WearFor(const FString& ThemeName, ERoomType RoomType);
	/** The walls' foot has a plinth this deep and tall standing proud of the face (wear works round it). */
	constexpr float PlinthDepth = 12.f, PlinthTop = 28.f;
	FProp DampPatch(const FStyle& Style, float Width, bool bMoss);
	FProp Seep(const FStyle& Style, float WallHeight, bool bRime);
	FProp MissingStones(const FStyle& Style, float WallHeight);
	FProp Scorch(float Radius);
	FProp Bloodstain(float Size);
	FProp Debris(const FStyle& Style, bool bBones);
	FProp FloorCrack(const FStyle& Style, float Length);
	/** The dark of grime, damp and gaps in the masonry (one colour, so it all shares a mesh). */
	FLinearColor Grime(const FStyle& Style);

	/** Whether a theme's furnishings are old and decaying (torn banners, worn rugs, more cobwebs). */
	bool IsDecayed(const FString& ThemeName);
	/** How likely a room in this theme is to have cobwebs (0 where it's too hot, wet or frozen for spiders). */
	float CobwebChance(const FString& ThemeName);

	/** The pieces a theme and room type favour, with weights. */
	TArray<TPair<EKind, float>> Kit(const FString& ThemeName, ERoomType RoomType);

	/** Set-piece rooms: now and then a room is a recognisable place, furnished as a whole. */
	enum class ESetPiece : uint8 { None, Library, Armoury, MessHall, Storeroom, Chapel, FloodedChapel, CollapsedHall, BoneVault, MushroomGrove, IceCave, CrystalCavern, RitualChamber, ForgeHall,
		EngineRoom, MirrorHall, ThroneRoom, HeartChamber, BrokenStair, Num };
	const TCHAR* SetPieceName(ESetPiece Piece);
	/** The set pieces that suit a theme. */
	TArray<ESetPiece> SetPiecesFor(const FString& ThemeName);

	/** How bright a theme's torches and fill lights burn, as a share of the usual (the Gloam's burn low). */
	float LightScale(const FString& ThemeName);

	/** Whether this theme's walls are dressed masonry (pilasters) rather than rough cave. */
	bool HasMasonry(const FString& ThemeName);

	/** What holds a room's ceiling up: timber beams, stone ribs, or (in caves) nothing: stalactites, icicles or crystal spires hang from the rock. */
	enum class ECeiling : uint8 { Flat, Beams, Ribs, Stalactites, Icicles, CrystalSpires, Girders, BasaltColumns, Sinews, Drift };
	ECeiling CeilingFor(const FString& ThemeName);
	/**
	 * The ceiling's structure for a room, in the room's own space (place it at the origin, unturned).
	 * Outline runs counter-clockwise along the middle of the walls; Axis is the room's long way; Doorways
	 * are wall segments to keep corbels off. bGrand (boss rooms) gives a deeper vault and longer stalactites
	 * kept higher up, clear of a big boss's head. Torches: spots on the walls where torches hang, which no
	 * corbel or strut comes down onto. OutFeet (if given) collects where the structure meets the walls, so
	 * banners can keep clear of it.
	 */
	FProp Ceiling(ECeiling Kind, const TArray<FVector2D>& Outline, const FVector2D& Axis, const TArray<TPair<FVector2D, FVector2D>>& Doorways,
		float HalfWall, float WallHeight, const FStyle& Style, bool bGrand, const TArray<FVector2D>& Torches = TArray<FVector2D>(), TArray<FVector2D>* OutFeet = nullptr);
	/** Where a line through Origin along Dir crosses into and out of the outline: pairs of distances along Dir. */
	TArray<TPair<double, double>> InsideAlong(const TArray<FVector2D>& Outline, const FVector2D& Origin, const FVector2D& Dir);

	/** Where a part ends up, for a piece standing at Location turned to Yaw (degrees). */
	FTransform PlacePart(const FPart& Part, const FVector& Location, float Yaw);
	FVector PlacePoint(const FVector& Local, const FVector& Location, float Yaw);
	/** Rotates a vector by a rotator (Unreal's convention), without the engine's maths types. */
	FVector RotateBy(const FRotator& R, const FVector& V);
}
