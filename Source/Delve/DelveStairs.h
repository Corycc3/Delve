#pragma once

#include "CoreMinimal.h"
#include "DelveRoomProps.h"

/**
 * Choose your stairs. A slain boss leaves two stairways down instead of one. Each is built in the next floor's
 * stone and lit by its torches, and carries an omen of the boss waiting at the bottom: a line that hints at the
 * boss (what the air smells of, what you hear) without naming it, and a lantern in that boss's colour. The
 * game mode rolls both routes when the floor is built; whichever stairway you take decides the next floor's
 * theme and boss.
 */
namespace DelveStairs
{
	constexpr int32 NumRoutes = 2;

	/** Where a stairway leads: the next floor's theme and its boss. */
	struct FRoute
	{
		int32 Theme = INDEX_NONE;
		int32 BossId = INDEX_NONE;
		bool IsSet() const { return Theme != INDEX_NONE && BossId != INDEX_NONE; }
	};

	/** The floating name over a stairway: "Down to the Ember Forge". */
	FString StairsName(int32 Theme);
	/** Two short sentences hinting at a boss: one from its variant, one from its build. Never its name.
	 *  (Lines: the two apart, as the HUD stacks them under the stairway's name; empty for no boss.) */
	TArray<FString> BossOmenLines(int32 BossId);
	FString BossOmen(int32 BossId);
	/** The omen's colour (the boss variant's tint, brightened so it reads on a dark lantern). */
	FLinearColor OmenColor(int32 BossId);

	/** How far apart the two stairways stand (centre to centre), side by side facing the hoard. */
	constexpr float Spacing = 600.f;

	/** The whole stairwell, in its own space (the open end faces +X): the pit, four steps and three low walls
	 *  (bSolid), built in the next floor's stone and lit by its torch colour, plus the Marker. A plain
	 *  stairwell (Route not set) is grey stone with a cold light and no marker. Lights[0] is the well's light. */
	DelveProps::FProp Stairwell(const FRoute& Route);

	/** The archway and lantern added over a route's stairwell, in the stairwell's own space (the open end faces
	 *  +X, the back wall is at -X): two pillars and a lintel in the next floor's wall stone, a hanging banner in
	 *  its torch colour, and a lantern in the omen's colour. */
	DelveProps::FProp Marker(const FRoute& Route);
	/** Where the marker's lantern light sits (stairwell space). */
	FVector LanternPoint();
}
