#pragma once

#include "CoreMinimal.h"
#include "EnemyCatalog.h"

/**
 * The marks a monster paints on the floor while it winds up an attack: the whole danger area outlined
 * in dark red, and a brighter fill that grows to the edge as the blow lands. Where the outline is, you
 * get hit; when the fill reaches the edge, it happens.
 *
 * Every attack shows its real shape and size: a cone for a strike, a circle for a sweep or slam, a lane
 * for a charge, lines for arrows and bolts (the actual directions each will fly), a circle where a leap
 * will land, spots where summoned things will appear. Pure geometry, in the monster's frame (X forward,
 * centimetres, on the floor), so the tests can check it.
 */
namespace DelveTelegraph
{
	struct FShape
	{
		/** Convex pieces, counter-clockwise. */
		TArray<TArray<FVector2D>> Outline;
		TArray<TArray<FVector2D>> Fill;
		/** The fill grows along X only (lanes and lines), rather than outwards from the origin. */
		bool bGrowAlong = false;
		/** Centred on the player rather than the monster (leaps and blinks). */
		bool bOnPlayer = false;
		/** Nothing to paint (the attack has no area). */
		bool IsEmpty() const { return Outline.Num() == 0 && Fill.Num() == 0; }
	};

	/** How far the player's centre can be from the monster's and still be hit by a blow of this reach. */
	float Reach(float HitRange, float EnemyRadius);

	/**
	 * The marks for one attack. RingOffset is the angle (degrees) the attack's ring of projectiles will be
	 * fired at; SpawnAngles are where its summons will appear - rolled before the wind-up so the marks
	 * tell the truth.
	 */
	FShape Build(const FEnemyAttack& Attack, float EnemyRadius, float RingOffset, const TArray<float>& SpawnAngles);
}
