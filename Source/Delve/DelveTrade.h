#pragma once

#include "CoreMinimal.h"

/**
 * The wandering trader: a rare camp on some floors that sells healing draughts and buys your spare gear.
 * Early on one turns up every 3-5 floors; deeper down the gaps stretch, since fewer adventurers (and
 * fewer traders) make it that far. Pure rules, so the tests can check them.
 */
namespace DelveTrade
{
	/** Floors from this one to the next trader. Rand01 picks within the 3-5 range (scaled by depth). */
	int32 FloorsUntilNext(int32 Floor, float Rand01);

	/** The first floor of an expedition with a trader. */
	inline int32 FirstFloor(float Rand01) { return FloorsUntilNext(1, Rand01); }

	/** How many draughts the trader has (2-4). */
	int32 RollStock(float Rand01);

	/** Prices down here: draughts cost more than in town, and gear sells for half its value. */
	int32 DraughtPrice(int32 TownPrice);
	int32 SellPrice(int32 Value);

	constexpr float DraughtMarkup = 1.5f;
	constexpr float SellShare = 0.5f;
	constexpr int32 MinGap = 3;
	constexpr int32 MaxGap = 5;
	constexpr float GapGrowthFloors = 30.f;   // the gap doubles by floor 31, triples by 61, and so on
}
