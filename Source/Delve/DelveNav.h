#pragma once

#include "CoreMinimal.h"

/**
 * Pathfinding inside one room, on the room's own geometry (no navigation mesh to bake).
 *
 * A room is a walkable outline - any simple polygon, inward corners and all - with solid obstacles
 * inside it (pillars, altars, crates). To get from A to B, a body of a given radius goes straight if
 * nothing is within its radius of the line; otherwise it goes via the corners that stick out into the
 * walkable space, each pushed out by the radius. The shortest route through those corners is found
 * with A*. Rooms have a few dozen corners at most, so a search is a fraction of a millisecond, and the
 * corner-to-corner visibility is worked out once per body size and kept.
 *
 * Everything is 2D (X, Y) in world centimetres.
 */
class DELVE_API FDelveNav
{
public:
	/** Forget everything (keeps no geometry). */
	void Reset();

	/** The walkable area: a simple polygon, either winding. Replaces any earlier outline. */
	void SetOutline(const TArray<FVector2D>& Outline);
	/** A solid polygon inside the outline, either winding. */
	void AddObstacle(const TArray<FVector2D>& Polygon);
	/** A solid circle (pillars), as a polygon with this many sides (round enough to path around). */
	void AddCircle(const FVector2D& Centre, float Radius, int32 Sides = 8);
	/** A solid axis-aligned box (props). */
	void AddBox(const FVector2D& Centre, const FVector2D& HalfSize);

	bool HasOutline() const { return Outline.Num() >= 3; }
	int32 NumObstacles() const { return Obstacles.Num(); }
	/** Takes away the first Count obstacles (in the order they were added); the rest stay. */
	void RemoveFirstObstacles(int32 Count);

	/** Can a body of this radius stand here (inside the outline, clear of every wall and obstacle)? */
	bool CanStand(const FVector2D& Point, float Radius) const;
	/** Inside the outline, at least WallClearance from its walls, and not inside an obstacle (however close to one). */
	bool IsDeepInside(const FVector2D& Point, float WallClearance) const;
	/** Can a body of this radius walk straight from A to B without touching anything? */
	bool IsClear(const FVector2D& A, const FVector2D& B, float Radius) const;
	/** The nearest point to Point where a body of this radius can stand (Point itself if it already can). */
	FVector2D NearestStandable(const FVector2D& Point, float Radius) const;

	/**
	 * The route from From to To for a body of this radius: waypoints after From, ending at To (or at
	 * the nearest standable point to it). False if there's no way through, in which case OutPath is empty.
	 */
	bool FindPath(const FVector2D& From, const FVector2D& To, float Radius, TArray<FVector2D>& OutPath) const;

	/** The walkable outline and the obstacles in it (for the debug view). */
	const TArray<FVector2D>& GetOutline() const { return Outline; }
	const TArray<TArray<FVector2D>>& GetObstacles() const { return Obstacles; }


	// Geometry helpers (public so the tests can check them).
	static bool PointInPolygon(const FVector2D& Point, const TArray<FVector2D>& Polygon);
	static float SegmentDistance(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D);
	static float PointSegmentDistance(const FVector2D& P, const FVector2D& A, const FVector2D& B);

private:
	struct FWall
	{
		FVector2D A;
		FVector2D B;
	};

	/** Corners and who can see whom, for one body size. */
	struct FGraph
	{
		float Radius = 0.f;
		TArray<FVector2D> Corners;
		TArray<TArray<int32>> Links;
	};

	const FGraph& GraphFor(float Radius) const;
	void AddLoop(const TArray<FVector2D>& Polygon, bool bSolid);

	TArray<FVector2D> Outline;
	TArray<TArray<FVector2D>> Obstacles;
	TArray<FWall> Walls;

	/** Corner candidates with the direction that points into the walkable space. */
	TArray<FVector2D> CornerPoints;
	TArray<FVector2D> CornerDirs;
	/** How sharp each corner is: the cosine between its way-out and either wall's normal. */
	TArray<float> CornerSpread;

	/** One graph per body size (rounded to 10 cm), built on first use. */
	mutable TArray<FGraph> Graphs;
};
