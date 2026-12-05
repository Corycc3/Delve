#pragma once

// Shared by the DungeonRoom*.cpp files (the room is split by subject): small outline geometry helpers. Not a UCLASS header.

#include "CoreMinimal.h"
#include "DungeonTypes.h"

namespace DelveRoomGeo
{
	constexpr float HalfWall = Dungeon::WallThickness * 0.5f;   // each room builds its own half of a shared wall

	inline FVector2D Perp(const FVector2D& V) { return FVector2D(-V.Y, V.X); }   // to the left: into a counter-clockwise room

	inline float PointSegDist(const FVector2D& P, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D AB = B - A;
		const double L2 = AB.X * AB.X + AB.Y * AB.Y;
		double T = L2 > 0.0 ? ((P.X - A.X) * AB.X + (P.Y - A.Y) * AB.Y) / L2 : 0.0;
		T = FMath::Clamp(T, 0.0, 1.0);
		return static_cast<float>(FVector2D::Distance(P, FVector2D(A.X + AB.X * T, A.Y + AB.Y * T)));
	}

	inline float YawOf(const FVector2D& V) { return FMath::RadiansToDegrees(FMath::Atan2(V.Y, V.X)); }
}
