#include "DelveDayNight.h"

namespace DelveDayNight
{
	float HourAt(double Seconds)
	{
		const double Hours = StartHour + Seconds / SecondsPerHour;
		return static_cast<float>(Hours - FMath::FloorToDouble(Hours / 24.0) * 24.0);
	}

	FSky SkyAt(float Hour)
	{
		FSky S;
		// The sun is up from six till six, highest at noon; the moon takes the other half of the day.
		const float Sun = FMath::Sin(PI * (Hour - 6.f) / 12.f);   // -1..1, above the horizon when positive
		const float Day = FMath::SmoothStep(-0.08f, 0.22f, Sun);   // 0 night .. 1 full day
		const float Low = 1.f - FMath::SmoothStep(0.05f, 0.45f, Sun);   // the sun near the horizon: golden
		S.bMoon = Sun < 0.f;
		if (!S.bMoon)
		{
			S.LightPitch = -(8.f + 57.f * Sun);
			S.LightYaw = -90.f + (Hour - 6.f) / 12.f * 180.f;     // east to west
			S.LightIntensity = 8.f * FMath::SmoothStep(-0.02f, 0.25f, Sun);
			S.LightColor = FMath::Lerp(FLinearColor(1.f, 0.97f, 0.92f), FLinearColor(1.f, 0.58f, 0.32f), Low);
		}
		else
		{
			const float Moon = -Sun;
			const float MoonHour = Hour >= 18.f ? Hour - 18.f : Hour + 6.f;
			S.LightPitch = -(10.f + 45.f * Moon);
			S.LightYaw = -90.f + MoonHour / 12.f * 180.f;
			S.LightIntensity = 0.45f * FMath::SmoothStep(0.f, 0.3f, Moon);
			S.LightColor = FLinearColor(0.55f, 0.66f, 1.f);
		}
		S.SkyIntensity = FMath::Lerp(0.12f, 1.f, Day);
		const FLinearColor DayFog(0.45f, 0.55f, 0.7f), DuskFog(0.62f, 0.46f, 0.4f), NightFog(0.04f, 0.06f, 0.11f);
		S.FogColor = Day < 0.5f ? FMath::Lerp(NightFog, DuskFog, Day * 2.f) : FMath::Lerp(DuskFog, DayFog, 1.f - Low);
		S.Lamps = 1.f - FMath::SmoothStep(0.02f, 0.2f, Sun);
		S.ExposureBias = -1.1f * (1.f - Day);
		S.Saturation = FMath::Lerp(0.72f, 1.f, Day);
		S.Grade = FMath::Lerp(FLinearColor(0.82f, 0.9f, 1.12f), FLinearColor::White, Day);
		return S;
	}

	const TCHAR* PartOfDay(float Hour)
	{
		if (Hour >= 5.f && Hour < 12.f) return TEXT("Morning");
		if (Hour >= 12.f && Hour < 17.f) return TEXT("Afternoon");
		if (Hour >= 17.f && Hour < 21.f) return TEXT("Evening");
		return TEXT("Night");
	}

	bool KeepersWander(float Hour)
	{
		return Hour >= 7.f && Hour < 21.f;
	}

	bool VillagerOut(EVillager Who, float Hour)
	{
		switch (Who)
		{
		case EVillager::Fisherman: return Hour >= 5.f && Hour < 22.f;
		case EVillager::Gardener:  return Hour >= 6.5f && Hour < 19.f;
		default:                   return Hour >= 8.f && Hour < 19.5f;
		}
	}
}
