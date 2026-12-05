#pragma once

// Shared by the DungeonCharacter*.cpp files (the player character is split by subject):
// the combat-feel tuning and a few helpers more than one of them needs. Not a UCLASS header.

#include "CoreMinimal.h"
#include "DungeonTypes.h"

namespace DelveHero
{
	// Weapon pivot poses: the sword lies along the pivot's +X axis.
	const FRotator RestPose(55.f, 15.f, 0.f);

	const FVector ShieldRestLocation(4.f, -30.f, 12.f);

	constexpr float RollDuration = 0.55f;
	constexpr float RollIFrameStart = 0.04f;
	constexpr float RollIFrameEnd = 0.42f;
	constexpr float RollSpeed = 950.f;
	constexpr float RollCost = 20.f;
	constexpr float JumpCost = 8.f;
	constexpr float SprintCostPerSecond = 14.f;
	constexpr float SprintMultiplier = 1.6f;
	constexpr float StaminaRegenPerSecond = 32.f;
	constexpr float StaminaRegenDelay = 1.0f;
	constexpr float DoorInteractRange = 400.f;
	constexpr int32 MaxDraughts = 10;
	constexpr int32 EquippedPayload = 1000;

	/** The colour an item's name is shown in: its enchantment accent, else its tier colour, grey for an empty slot. */
	inline FLinearColor ItemColor(const FItemData& Item)
	{
		if (Item.IsEmpty())
		{
			return FLinearColor(0.45f, 0.45f, 0.45f);
		}
		return Item.IsMagical() ? Dungeon::ItemAccentColor(Item)
			: FMath::Lerp(Dungeon::TierColor(Dungeon::TierOf(Item.Level)), FLinearColor::White, 0.35f);
	}
}
