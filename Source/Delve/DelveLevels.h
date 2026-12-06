#pragma once

#include "CoreMinimal.h"
#include "DelveRoomProps.h"

/**
 * Multi-level rooms: raised balconies along a wall and sunken pits in the floor, each reached by its own
 * flight of stairs. The room is still one walkable plane seen from above: a balcony is solid underneath and a
 * pit has nothing over it, so no two levels ever share the same spot on the map. That keeps the room's 2D
 * pathfinding exact: each level's open edges (where it drops away) are walls to anything walking, the only
 * ways between levels are the stairs, and the floor's height is a function of where you stand.
 *
 * Every raised or sunken part has at least one flight of stairs, and the room checks that every part of it
 * can be walked to from every doorway (ADungeonRoom::LevelsReachable). Dropping off a ledge is a shortcut,
 * never the only way.
 *
 * Pure geometry (no engine objects), room-relative, in centimetres.
 */
namespace DelveLevels
{
	constexpr float LedgeHeight = 180.f;   // a balcony's floor (too high to jump onto: the hero's jump peaks at about 1.4 m)
	constexpr float PitDepth = 160.f;      // a pit's floor below the room's (too deep to jump out of)
	constexpr float StepRun = 40.f;        // each stair's tread
	constexpr float MaxRise = 23.f;        // each stair's rise at most (well under a body's 45 cm step)
	constexpr float FlightWidth = 260.f;   // wide enough for the biggest monster that paths round rooms (110 cm)
	constexpr float Apron = 200.f;         // clear floor kept at the open end of each flight
	constexpr float CliffHalf = 6.f;       // half the thickness of a drop's edge, as a wall in the pathfinding

	enum class EKind : uint8 { Balcony, Pit };

	/** A rectangle: centre, its own unit axis U (V is U turned left), and half-sizes along each. */
	struct FRect
	{
		FVector2D C = FVector2D(0.0, 0.0);
		FVector2D U = FVector2D(1.0, 0.0);
		float HU = 100.f;
		float HV = 100.f;

		FVector2D V() const { return FVector2D(-U.Y, U.X); }
		FVector2D At(float LU, float LV) const { return C + U * LU + V() * LV; }
		/** (along U, along V) from the centre. */
		FVector2D Local(const FVector2D& P) const;
		bool Contains(const FVector2D& P, float Grow = 0.f) const;
		/** Counter-clockwise corners, grown by Grow on every side. */
		TArray<FVector2D> Poly(float Grow = 0.f) const;
		float Yaw() const { return FMath::RadiansToDegrees(FMath::Atan2(U.Y, U.X)); }
	};

	/**
	 * A straight flight of stairs. Its rectangle's U runs up the stairs: the low end is at -HU, the high
	 * end at +HU; it rises from LowZ to HighZ.
	 */
	struct FFlight
	{
		FRect Area;
		float LowZ = 0.f;
		float HighZ = 0.f;
		int32 Steps = 8;

		FVector2D LowEnd() const { return Area.At(-Area.HU, 0.f); }
		FVector2D HighEnd() const { return Area.At(Area.HU, 0.f); }
		/** The end at the room's own floor level, and the way out from it onto that floor. */
		FVector2D FloorEnd() const { return LowZ == 0.f ? LowEnd() : HighEnd(); }
		FVector2D OutDir() const { return LowZ == 0.f ? -Area.U : Area.U; }
		float Rise() const { return (HighZ - LowZ) / FMath::Max(1, Steps); }
	};

	/** A balcony (Area raised to Z) or a pit (Area sunk to Z, negative), and the stairs that reach it. */
	struct FFeature
	{
		EKind Kind = EKind::Balcony;
		FRect Area;
		float Z = LedgeHeight;
		TArray<FFlight> Flights;
		/** A balcony's back edge stands against this wall (the outline corner it starts at). */
		int32 Wall = INDEX_NONE;
	};

	/** A stretch of edge where a level drops away (as seen walking along it). */
	struct FCliff
	{
		FVector2D A = FVector2D(0.0, 0.0);
		FVector2D B = FVector2D(0.0, 0.0);
		/** Part of a level's own edge (false: the side of a flight). */
		bool bRim = true;
	};

	/** A drop as a thin wall for the pathfinding: CliffHalf either side of it and past its ends. */
	TArray<FVector2D> CliffStrip(const FCliff& Cliff);

	/** Everything above or below a room's own floor. */
	struct FLevels
	{
		TArray<FFeature> Features;

		bool IsEmpty() const { return Features.Num() == 0; }
		int32 Count(EKind Kind) const;
		/** The floor's height here (0 on the room's own floor). Stairs rise evenly. */
		float HeightAt(const FVector2D& P) const;
		/** The open edges: where a level drops away. The pathfinding walls them off. */
		TArray<FCliff> Cliffs() const;
		/** Would a step from A to B go over a drop (or up one)? */
		bool Crosses(const FVector2D& A, const FVector2D& B) const;
		/** On a level or its stairs (grown by Grow). */
		bool IsOver(const FVector2D& P, float Grow = 0.f) const;
		/** On the room's floor, just beyond the open end of each flight: the way onto it. */
		TArray<FVector2D> Approaches() const;
		/** Within Reach of the floor at the open end of a flight (kept clear of furniture). */
		bool NearApproach(const FVector2D& P, float Reach) const;
		/** Kept solid while the room is dressed (so nothing is put on them): every level with its rim, and every flight. */
		TArray<TArray<FVector2D>> Reserved() const;
		/** Spots spread over every level and flight (every part someone might want to reach). */
		TArray<FVector2D> SamplePoints(float Spacing) const;
		/** Pits, for the hole in the floor (and the floor's collision). */
		TArray<FRect> Holes() const;
	};

	/** The steps a flight of this height needs (each no more than MaxRise), and so its length. */
	int32 StepsFor(float Height);
	float FlightLength(float Height);

	/**
	 * A balcony against the wall from WallA to WallB (counter-clockwise, so the room is on the left), from
	 * Start to End along it (cm from WallA), Depth deep, its face HalfWall in from the wall line. Flights:
	 * bit 0 stairs down along the wall past End, bit 1 past Start, bit 2 straight out of the face at FrontAt
	 * (cm from WallA).
	 */
	FFeature MakeBalcony(const FVector2D& WallA, const FVector2D& WallB, float HalfWall, float Start, float End, float Depth, int32 Flights, float FrontAt);
	/**
	 * A pit centred on C, U its long way, HU x HV half-sizes. Flights go down into it from its +V edge
	 * (bit 0), its -V edge (bit 1), its +U edge (bit 2) or its -U edge (bit 3), each Offset along that edge
	 * from its middle (the second flight of a pair the other way, so two never meet in the middle).
	 */
	FFeature MakePit(const FVector2D& C, const FVector2D& U, float HU, float HV, int32 Flights, float Offset = 0.f);

	/** Parapet height on a balcony's drop: low enough to see over, with gaps to drop through. */
	constexpr float ParapetHeight = 62.f;
	constexpr float ParapetGap = 150.f;
	/**
	 * Where a balcony's low parapet runs: along its drops, broken by gaps of ParapetGap (one every 6 m or
	 * so) to drop through. A short stretch is walled whole; a stub beside the stairs is left open.
	 */
	TArray<FCliff> Parapets(const FFeature& F);
	/** A parapet run's footprint on the deck, for the pathfinding (posts included). */
	TArray<FVector2D> ParapetStrip(const FCliff& Run);

	/** The pieces of one feature (room space): the solid body, its floor, stairs, kerbs and carving. */
	DelveProps::FProp Build(const FFeature& F, const DelveProps::FStyle& Style, const FLinearColor& Wall, const FLinearColor& Floor,
		DelveSurfaces::ESurface WallSurface, DelveSurfaces::ESurface FloorSurface);

	/**
	 * A floor's triangles with the holes cut out: each triangle (Verts / Tris) less every hole, as new
	 * triangles over new vertices. With no holes, a copy.
	 */
	void CutHoles(const TArray<FVector2D>& Verts, const TArray<int32>& Tris, const TArray<FRect>& Holes, TArray<FVector2D>& OutVerts, TArray<int32>& OutTris);

	/** A box of floor seen from above: its centre, half-sizes and turn. */
	struct FFloorBox
	{
		FVector2D C = FVector2D(0.0, 0.0);
		FVector2D Half = FVector2D(0.0, 0.0);
		float Yaw = 0.f;
		bool Contains(const FVector2D& P) const;
	};

	/**
	 * Boxes covering the rectangle Min-Max except the pits: a floor with holes in it, for the floor's
	 * collision. Each pit gets a square cell of its own; outside the cells the boxes are square to the
	 * world, inside one they're square to its pit, and reach no further than PitReach from its centre.
	 * Pits must be PitsApart.
	 */
	TArray<FFloorBox> FloorPieces(const FVector2D& Min, const FVector2D& Max, const TArray<FRect>& Holes);
	float PitReach(const FRect& Pit);
	/** Far enough apart for FloorPieces (neither one's boxes reach the other's hole). */
	bool PitsApart(const FRect& A, const FRect& B);
}
