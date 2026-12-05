#pragma once

#include "CoreMinimal.h"
#include "DungeonTypes.h"

/**
 * Elements react with each other. When an element lands on someone already carrying another condition,
 * the two can combine into something bigger, for monsters and for you alike:
 *
 *   Steam      fire on someone chilled or frozen (or frost on someone burning): a scalding burst that hurts
 *              the target and everyone close by, ends both conditions and leaves them all soaked.
 *   Freeze     frost on someone wet: frozen solid for a moment, helpless.
 *   Shatter    a heavy blow on someone frozen: the ice breaks for big extra damage.
 *   Conduct    lightning on someone wet: hits much harder, and arcs through every wet body nearby.
 *   Flare      fire on someone carrying two or more doses of venom: the poison goes up at once.
 *   Cauterise  fire on an open wound: the bleeding stops (a trade: good for you, bad on a monster).
 *   Douse      fire on someone wet: it fizzles out and doesn't catch, and the target dries off.
 *
 * Wet comes from flooded floors (everyone there is soaked, you included), from slimes and bog corpses
 * (always wet), and from steam. Pure rules, no engine, so the tests can check them.
 */
enum class EElementCombo : uint8
{
	None,
	Steam,
	Freeze,
	Shatter,
	Conduct,
	Flare,
	Cauterise,
	Douse
};

namespace DelveElements
{
	/** What someone is carrying when a new element lands on them. */
	struct FTargetState
	{
		bool bWet = false;
		bool bBurning = false;
		bool bChilled = false;
		bool bFrozen = false;
		int32 PoisonStacks = 0;   // the player counts as 2 when poisoned at all
		bool bBleeding = false;
		bool bCanFreeze = true;   // false for a short while after thawing, so nothing stays frozen forever
	};

	/** A monster's attack element as the matching weapon element (Blood is Bloody; Shadow has no partner). */
	EEnchant FromElement(EElement Element);

	/** The reaction a new element sets off, if any. One per hit, checked in the order listed above. */
	EElementCombo Find(EEnchant Incoming, const FTargetState& Target);

	/** A heavy blow on a frozen target shatters it (separate from elements: any weapon does it). */
	bool Shatters(bool bHeavy, const FTargetState& Target);

	/** Whether the incoming element still leaves its own condition after the reaction. */
	bool KeepsStatus(EElementCombo Combo);

	/** Shown over the target ("STEAM!"), and its colour. */
	const TCHAR* Callout(EElementCombo Combo);
	FLinearColor Color(EElementCombo Combo);
	/** One line for menus and notes. */
	const TCHAR* Describe(EElementCombo Combo);

	/** Flooded floors soak everyone on them. */
	bool IsFloodedTheme(int32 ThemeIndex);

	// Tuning ------------------------------------------------------------------------------------
	constexpr float SteamBonus = 0.6f;        // extra damage to the target, as a share of the hit
	constexpr float SteamSplash = 0.4f;       // damage to others caught in it, as a share of the hit
	constexpr float SteamRadius = 260.f;
	constexpr float WetSeconds = 8.f;         // how long steam (or anything else) leaves you soaked
	constexpr float FreezeSeconds = 1.6f;
	constexpr float FreezeBossSeconds = 0.6f;
	constexpr float FreezePlayerSeconds = 0.8f;
	constexpr float FreezeCooldown = 4.f;     // can't be frozen again this soon after thawing
	constexpr float ShatterBonus = 0.5f;      // extra damage on top of a frozen target's double damage
	constexpr float ConductMult = 1.5f;
	constexpr float ConductRadius = 700.f;    // conducted lightning reaches every wet foe this close
	constexpr float FlareMult = 1.5f;         // the poison left to run, dealt at once, times this
	constexpr float FlareSplash = 0.5f;       // share of that to others nearby
	constexpr float FlareRadius = 250.f;
	constexpr int32 FlareMinStacks = 2;
}
