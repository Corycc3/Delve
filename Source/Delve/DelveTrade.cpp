#include "DelveTrade.h"

namespace DelveTrade
{
	int32 FloorsUntilNext(int32 Floor, float Rand01)
	{
		const float Base = FMath::Lerp(static_cast<float>(MinGap), static_cast<float>(MaxGap) + 0.999f, FMath::Clamp(Rand01, 0.f, 1.f));
		const float Depth = 1.f + static_cast<float>(FMath::Max(Floor, 1) - 1) / GapGrowthFloors;
		return FMath::Max(MinGap, FMath::FloorToInt(FMath::FloorToFloat(Base) * Depth));
	}

	int32 RollStock(float Rand01)
	{
		return FMath::Clamp(2 + FMath::FloorToInt(FMath::Clamp(Rand01, 0.f, 0.999f) * 3.f), 2, 4);
	}

	int32 DraughtPrice(int32 TownPrice)
	{
		return FMath::CeilToInt(static_cast<float>(TownPrice) * DraughtMarkup);
	}

	int32 SellPrice(int32 Value)
	{
		return Value > 0 ? FMath::Max(1, FMath::RoundToInt(static_cast<float>(Value) * SellShare)) : 0;
	}
}
