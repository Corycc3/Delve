#pragma once

#include "CoreMinimal.h"

/**
 * Day and night in Lanternrest. The clock runs all the time (a day lasts 24 minutes, so an expedition
 * of twenty minutes brings you home most of a day later); the sun climbs and sets, the sky and the sea
 * mist change colour with it, and after dusk the lanterns and windows glow and a cool moon lights the
 * town. The townsfolk keep hours too.
 */
namespace DelveDayNight
{
	/** Real seconds per hour of the town's day. */
	constexpr float SecondsPerHour = 60.f;
	/** The hour when you first arrive. */
	constexpr float StartHour = 9.f;

	/** The hour (0-24) after this many seconds of play. */
	float HourAt(double Seconds);

	/** How the sky looks at an hour. */
	struct FSky
	{
		/** The directional light: the sun by day, the moon by night (pitch below zero points it down). */
		float LightPitch = -35.f;
		float LightYaw = 40.f;
		float LightIntensity = 8.f;
		FLinearColor LightColor = FLinearColor::White;
		bool bMoon = false;
		float SkyIntensity = 1.f;
		FLinearColor FogColor = FLinearColor(0.45f, 0.55f, 0.7f);
		/** 0 by day, 1 at night: how lit the lanterns and windows are. */
		float Lamps = 0.f;
		/** Darker and cooler at night (so eye adaptation doesn't turn night into a dull day). */
		float ExposureBias = 0.f;
		float Saturation = 1.f;
		FLinearColor Grade = FLinearColor::White;
	};
	FSky SkyAt(float Hour);

	/** The part of the day, for a word on arriving: "Morning", "Afternoon", "Evening" or "Night". */
	const TCHAR* PartOfDay(float Hour);

	/** Whether the keepers wander from their stations at this hour (not at night). */
	bool KeepersWander(float Hour);
	/** Whether a villager is out: the fisherman from first light till late, the gardener by day, the children from breakfast till supper. */
	enum class EVillager : uint8 { Fisherman, Gardener, Child };
	bool VillagerOut(EVillager Who, float Hour);
}
