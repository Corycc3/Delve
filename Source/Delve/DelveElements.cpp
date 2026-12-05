#include "DelveElements.h"

namespace DelveElements
{
	EEnchant FromElement(EElement Element)
	{
		switch (Element)
		{
		case EElement::Fire:      return EEnchant::Fire;
		case EElement::Ice:       return EEnchant::Ice;
		case EElement::Lightning: return EEnchant::Lightning;
		case EElement::Poison:    return EEnchant::Poison;
		case EElement::Blood:     return EEnchant::Bloody;
		default:                  return EEnchant::None;
		}
	}

	EElementCombo Find(EEnchant Incoming, const FTargetState& Target)
	{
		switch (Incoming)
		{
		case EEnchant::Fire:
			if (Target.bChilled || Target.bFrozen)            return EElementCombo::Steam;
			if (Target.bWet)                                  return EElementCombo::Douse;
			if (Target.PoisonStacks >= FlareMinStacks)        return EElementCombo::Flare;
			if (Target.bBleeding)                             return EElementCombo::Cauterise;
			return EElementCombo::None;
		case EEnchant::Ice:
			if (Target.bBurning)                              return EElementCombo::Steam;
			if (Target.bWet && !Target.bFrozen && Target.bCanFreeze) return EElementCombo::Freeze;
			return EElementCombo::None;
		case EEnchant::Lightning:
			if (Target.bWet)                                  return EElementCombo::Conduct;
			return EElementCombo::None;
		default:
			return EElementCombo::None;
		}
	}

	bool Shatters(bool bHeavy, const FTargetState& Target)
	{
		return bHeavy && Target.bFrozen;
	}

	bool KeepsStatus(EElementCombo Combo)
	{
		switch (Combo)
		{
		case EElementCombo::Steam:
		case EElementCombo::Freeze:
		case EElementCombo::Douse:
			return false;
		default:
			return true;
		}
	}

	const TCHAR* Callout(EElementCombo Combo)
	{
		switch (Combo)
		{
		case EElementCombo::Steam:     return TEXT("STEAM!");
		case EElementCombo::Freeze:    return TEXT("FROZEN!");
		case EElementCombo::Shatter:   return TEXT("SHATTER!");
		case EElementCombo::Conduct:   return TEXT("CONDUCT!");
		case EElementCombo::Flare:     return TEXT("FLARE!");
		case EElementCombo::Cauterise: return TEXT("Cauterised");
		case EElementCombo::Douse:     return TEXT("Doused");
		default:                       return TEXT("");
		}
	}

	FLinearColor Color(EElementCombo Combo)
	{
		switch (Combo)
		{
		case EElementCombo::Steam:     return FLinearColor(0.9f, 0.92f, 0.95f);
		case EElementCombo::Freeze:    return FLinearColor(0.55f, 0.85f, 1.f);
		case EElementCombo::Shatter:   return FLinearColor(0.8f, 0.95f, 1.f);
		case EElementCombo::Conduct:   return FLinearColor(0.75f, 0.7f, 1.f);
		case EElementCombo::Flare:     return FLinearColor(0.7f, 1.f, 0.2f);
		case EElementCombo::Cauterise: return FLinearColor(1.f, 0.55f, 0.3f);
		case EElementCombo::Douse:     return FLinearColor(0.45f, 0.7f, 0.8f);
		default:                       return FLinearColor::White;
		}
	}

	const TCHAR* Describe(EElementCombo Combo)
	{
		switch (Combo)
		{
		case EElementCombo::Steam:     return TEXT("Fire meets frost: a scalding burst that hurts everyone close and soaks them.");
		case EElementCombo::Freeze:    return TEXT("Frost on a wet target freezes it solid for a moment.");
		case EElementCombo::Shatter:   return TEXT("A heavy blow on a frozen target breaks the ice for big extra damage.");
		case EElementCombo::Conduct:   return TEXT("Lightning on a wet target hits harder and arcs through every wet body nearby.");
		case EElementCombo::Flare:     return TEXT("Fire ignites built-up venom: all the poison goes off at once, splashing neighbours.");
		case EElementCombo::Cauterise: return TEXT("Fire seals an open wound: the bleeding stops.");
		case EElementCombo::Douse:     return TEXT("Fire fizzles on a wet target and won't catch, but dries it off.");
		default:                       return TEXT("");
		}
	}

	bool IsFloodedTheme(int32 ThemeIndex)
	{
		return ThemeIndex == 5;   // Flooded Ruins (EnemyCatalog::Themes order)
	}
}
