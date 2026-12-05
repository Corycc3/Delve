#include "DelveNatives.h"

namespace DelveNatives
{
	const TCHAR* Describe(ENativeAbility Ability)
	{
		switch (Ability)
		{
		case ENativeAbility::SlagShell: return TEXT("Slag shell: half damage until a heavy blow, frost or a stagger cracks it off; it grows back.");
		case ENativeAbility::Ambush:    return TEXT("Ambush: waits buried in the ice and leaps out when you come close. Hit it first for extra damage.");
		case ENativeAbility::PrismWard: return TEXT("Prism ward: blows on the ward barely hurt it and throw shards back at you. Wait it out.");
		default:                        return TEXT("");
		}
	}

	bool CracksShell(bool bHeavy, EEnchant Enchant, EEnchant ProcStatus, bool bStaggered)
	{
		return bHeavy || bStaggered || Enchant == EEnchant::Ice || ProcStatus == EEnchant::Ice;
	}

	bool ShouldWake(float SurfaceDistance, bool bWasHit, int32 OthersAwake, float SecondsBuried)
	{
		return bWasHit || SurfaceDistance <= AmbushWakeRadius || OthersAwake <= 0 || SecondsBuried >= AmbushMaxSeconds;
	}

	EWardPhase WardPhaseAt(float Seconds)
	{
		if (Seconds < 0.f)
		{
			return EWardPhase::Down;
		}
		const float InCycle = FMath::Fmod(Seconds, WardEvery);
		if (InCycle < WardTell)
		{
			return EWardPhase::Tell;
		}
		return InCycle < WardTell + WardSeconds ? EWardPhase::Up : EWardPhase::Down;
	}

	float DamageTakenMult(ENativeAbility Ability, bool bShellOn, bool bBuried, bool bWardUp)
	{
		switch (Ability)
		{
		case ENativeAbility::SlagShell: return bShellOn ? ShellDamageMult : 1.f;
		case ENativeAbility::Ambush:    return bBuried ? AmbushBonus : 1.f;
		case ENativeAbility::PrismWard: return bWardUp ? WardDamageMult : 1.f;
		default:                        return 1.f;
		}
	}
}
