#pragma once

#include "CoreMinimal.h"

/**
 * The shape of a floor: rooms of 3-16 walls that share their walls, carved out of one outline.
 *
 * The outline is cut again and again by straight walls (across, off-centre, along the length into
 * galleries, at a slant into wedges, and along outside walls so some rooms end up in the middle).
 * Neighbouring pieces are then knocked together into L, T, Z and U shapes, a few edge rooms are left
 * out so the outline is ragged, and the boss gets a big room on the edge. Doors go in shared walls long
 * enough for one, as a tree from the entrance with the boss at the far end. Last, walls bow and corners
 * round off; the room on the other side of a wall always follows the same curve, so rooms still meet
 * everywhere, and doorways always stay on straight wall. A rounded corner is carved out of solid wall
 * (the rooms next door keep their straight walls).
 *
 * Pure geometry (no engine objects), so the logic tests can run it. Units: centimetres in floor-plan
 * space, X and Y as in the world, with (0, 0) at the dungeon origin.
 */
struct FPlanRoom
{
	/** Counter-clockwise. */
	TArray<FVector2D> Outline;
	/** Per corner: true if it's partway along a curve (so it doesn't end a wall). */
	TArray<bool> Soft;
	/** The roomiest spot: the point furthest from every wall, and how far that is. */
	FVector2D Heart = FVector2D(0.0, 0.0);
	float HeartClearance = 0.f;
	float Area = 0.f;
	bool bOuter = false;
	int32 Pieces = 1;

	int32 Parent = INDEX_NONE;
	int32 Depth = 0;
	TArray<int32> Children;
	/** The doorway from the parent: its middle (on the shared wall) and the way into this room. */
	FVector2D DoorMid = FVector2D(0.0, 0.0);
	FVector2D DoorDir = FVector2D(1.0, 0.0);
};

/**
 * What a room's shape is like, worked out once and used by everything that cares: where fights start,
 * how the room echoes, where the masonry goes.
 */
struct FRoomShape
{
	float Area = 0.f;               // cm2
	float Span = 0.f;               // furthest corner to corner
	FVector2D Axis = FVector2D(1.0, 0.0);   // the long way
	float Length = 0.f;             // along Axis
	float Width = 0.f;              // across it
	/** 0 small (< 300 m2), 1 medium (< 600), 2 large (< 1,000), 3 huge. */
	int32 SizeClass = 1;
	/** Long and narrow: a gallery. */
	bool bGallery = false;
	/** Corners that stick out into the room (where it bends round into a wing). */
	TArray<int32> InsideCorners;
	/** Ordinary corners (not partway along a curve). */
	TArray<int32> OutsideCorners;
	/** Straight walls at least 6 m long (index of their first corner). */
	TArray<int32> LongWalls;
};

/** A stretch of straight outside wall with clear space behind it (alcoves and hidden chambers). */
struct FOutsideSite
{
	int32 Room = INDEX_NONE;
	FVector2D A = FVector2D(0.0, 0.0);
	FVector2D B = FVector2D(0.0, 0.0);
	/** Away from the room. */
	FVector2D Out = FVector2D(1.0, 0.0);
	/** What sits behind the wall (the alcove or chamber), counter-clockwise. */
	TArray<FVector2D> Behind;
};

class DELVE_API FFloorPlan
{
public:
	/** Room 0 is the entrance; parents always come before their children. */
	TArray<FPlanRoom> Rooms;
	int32 Boss = INDEX_NONE;

	/** One attempt at a floor of about this many rooms; false if this roll didn't work out (try again). */
	bool Generate(FRandomStream& Rng, int32 TargetRooms);

	/**
	 * A gap of GapWidth in a straight outside wall of Room, clear of doorways, with a Width x Depth space
	 * behind it that overlaps no room (nor anything in Avoid). Width >= GapWidth.
	 */
	bool FindOutsideSite(int32 Room, float GapWidth, float Width, float Depth, FRandomStream& Rng,
		const TArray<TArray<FVector2D>>& Avoid, FOutsideSite& Out) const;


	// Geometry helpers (also used by rooms, the map and the tests).
	static float PolygonArea(const TArray<FVector2D>& Poly);
	static bool PointInPolygon(const FVector2D& Point, const TArray<FVector2D>& Poly);
	static bool IsSimple(const TArray<FVector2D>& Poly);
	static bool PolygonsOverlap(const TArray<FVector2D>& A, const TArray<FVector2D>& B);
	/** Triangles (index triples) covering a simple counter-clockwise polygon. */
	static void Triangulate(const TArray<FVector2D>& Poly, TArray<int32>& OutTriangles);
	/** The polygon moved in by Distance on every side (small distances; for wall thickness). */
	static TArray<FVector2D> Inset(const TArray<FVector2D>& Poly, float Distance);
	/** Size, long axis, gallery or not, its kinds of corner and its long walls. */
	static FRoomShape Analyse(const TArray<FVector2D>& Outline, const TArray<bool>& Soft);
	/** Walls as you'd count them standing in the room: a curve or a rounded corner is one wall. */
	static int32 ShownWalls(const FPlanRoom& Room);
	/** Stretches of wall two outlines share. */
	static TArray<TPair<FVector2D, FVector2D>> SharedSegments(const TArray<FVector2D>& A, const TArray<FVector2D>& B);

private:
	TSet<FIntPoint> SoftPoints;
	bool IsSoft(const FVector2D& P) const;
	void MarkSoft(const FVector2D& P);
};
