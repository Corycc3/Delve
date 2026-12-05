#include "DelveMoves.h"

// Named (not anonymous) so unity builds can't mix these helpers up with another file's.
namespace DelveMovesData
{
	// Pivot poses: the weapon lies along the pivot's +X. Pitch raises it, yaw swings it to the side.
	const FRotator RightHigh(10.f, 110.f, 0.f);
	const FRotator LeftLow(5.f, -95.f, 0.f);
	const FRotator LeftHigh(10.f, -95.f, 0.f);
	const FRotator RightLow(5.f, 110.f, 0.f);
	const FRotator Overhead(130.f, 0.f, 0.f);
	const FRotator Ground(-40.f, 0.f, 0.f);
	const FRotator StabBack(5.f, -8.f, 0.f);
	const FRotator StabOut(0.f, -4.f, 0.f);

	FWeaponMove Move(const TCHAR* Name, EMoveShape Shape, float Duration, float ActiveStart, float ActiveEnd,
		float Damage, float Stagger, float Stamina, float Reach, float HalfArc, const FRotator& From, const FRotator& To)
	{
		FWeaponMove M;
		M.Name = Name;
		M.Shape = Shape;
		M.Duration = Duration;
		M.ActiveStart = ActiveStart;
		M.ActiveEnd = ActiveEnd;
		M.DamageMult = Damage;
		M.StaggerDamage = Stagger;
		M.StaminaCost = Stamina;
		M.Reach = Reach;
		M.HalfArc = HalfArc;
		M.StartPose = From;
		M.EndPose = To;
		return M;
	}

	FWeaponMove Lunging(FWeaponMove M, float Distance, float Start = -1.f) { M.Lunge = Distance; M.LungeStart = Start; return M; }
	FWeaponMove Armoured(FWeaponMove M) { M.bArmoured = true; return M; }
	FWeaponMove Shoving(FWeaponMove M, float Speed) { M.Knockback = Speed; return M; }

	using S = EMoveShape;

	FMoveSet ShortSword()
	{
		// Quick, light and relentless: four fast cuts ending in a lunge, and a dash that runs foes through.
		FMoveSet Set;
		Set.Light = {
			Move(TEXT("Quick Slash"),   S::Arc,  0.42f, 0.11f, 0.24f, 0.8f,  9.f,  7.f, 220.f, 70.f, RightHigh, LeftLow),
			Move(TEXT("Backslash"),     S::Arc,  0.42f, 0.11f, 0.24f, 0.8f,  9.f,  7.f, 220.f, 70.f, LeftHigh, RightLow),
			Move(TEXT("Rising Cut"),    S::Arc,  0.42f, 0.11f, 0.24f, 0.8f,  9.f,  7.f, 220.f, 60.f, FRotator(-30.f, 60.f, 0.f), FRotator(70.f, -60.f, 0.f)),
			Lunging(Move(TEXT("Lunging Stab"), S::Line, 0.60f, 0.20f, 0.32f, 1.5f, 18.f, 11.f, 250.f, 45.f, StabBack, StabOut), 90.f),
		};
		Set.Heavy = Lunging(Move(TEXT("Dash Thrust"), S::Line, 0.80f, 0.32f, 0.46f, 2.0f, 30.f, 20.f, 220.f, 50.f, FRotator(10.f, -10.f, 0.f), StabOut), 300.f, 0.22f);
		return Set;
	}

	FMoveSet Longsword()
	{
		// The baseline: two cuts and an overhead, and a diagonal cleave with a step behind it.
		FMoveSet Set;
		Set.Light = {
			Move(TEXT("Slash"),         S::Arc, 0.55f, 0.16f, 0.32f, 1.0f, 12.f, 10.f, 230.f, 75.f, RightHigh, LeftLow),
			Move(TEXT("Backslash"),     S::Arc, 0.55f, 0.16f, 0.32f, 1.0f, 12.f, 10.f, 230.f, 75.f, LeftHigh, RightLow),
			Move(TEXT("Overhead Cut"),  S::Arc, 0.75f, 0.28f, 0.44f, 1.6f, 25.f, 14.f, 250.f, 45.f, Overhead, Ground),
		};
		Set.Heavy = Lunging(Move(TEXT("Diagonal Cleave"), S::Arc, 1.05f, 0.50f, 0.66f, 2.5f, 45.f, 25.f, 270.f, 95.f, FRotator(160.f, 25.f, 0.f), FRotator(-50.f, -15.f, 0.f)), 60.f);
		return Set;
	}

	FMoveSet TwoHandedSword()
	{
		// Big horizontal sweeps that hold a crowd off, and a towering overhead that splits one foe.
		FMoveSet Set;
		Set.Light = {
			Move(TEXT("Wide Sweep"),    S::Arc, 0.70f, 0.26f, 0.42f, 1.25f, 16.f, 13.f, 240.f, 95.f, RightHigh, LeftLow),
			Move(TEXT("Return Sweep"),  S::Arc, 0.70f, 0.26f, 0.42f, 1.25f, 16.f, 13.f, 240.f, 95.f, LeftHigh, RightLow),
			Lunging(Move(TEXT("Stepping Sweep"), S::Arc, 0.90f, 0.36f, 0.56f, 1.8f, 26.f, 17.f, 260.f, 140.f, FRotator(10.f, 130.f, 0.f), FRotator(5.f, -130.f, 0.f)), 80.f),
		};
		Set.Heavy = Armoured(Lunging(Move(TEXT("Greatcleave"), S::Arc, 1.25f, 0.62f, 0.76f, 3.2f, 60.f, 30.f, 300.f, 35.f, FRotator(170.f, 0.f, 0.f), FRotator(-55.f, 0.f, 0.f)), 50.f));
		return Set;
	}

	FMoveSet BattleAxe()
	{
		// Cleaves and a chop, and a whirlwind that carries you through the pack.
		FMoveSet Set;
		Set.Light = {
			Move(TEXT("Cleave"),        S::Arc, 0.62f, 0.22f, 0.38f, 1.1f,  14.f, 11.f, 230.f, 85.f, RightHigh, LeftLow),
			Move(TEXT("Back-Cleave"),   S::Arc, 0.62f, 0.22f, 0.38f, 1.1f,  14.f, 11.f, 230.f, 85.f, LeftHigh, RightLow),
			Move(TEXT("Overhead Chop"), S::Arc, 0.85f, 0.36f, 0.50f, 1.75f, 28.f, 15.f, 240.f, 40.f, Overhead, Ground),
		};
		FWeaponMove Whirl = Armoured(Lunging(Move(TEXT("Whirlwind"), S::Spin, 1.30f, 0.35f, 1.00f, 1.3f, 25.f, 30.f, 240.f, 180.f, FRotator(10.f, 80.f, 0.f), FRotator(5.f, 80.f, 0.f)), 120.f));
		Whirl.Hits = 2;
		Whirl.Spin = 2.f;
		Set.Heavy = Whirl;
		return Set;
	}

	FMoveSet Halberd()
	{
		// Two long stabs, then the axe blade comes round; the heavy charges in spear-first.
		FMoveSet Set;
		Set.Light = {
			Move(TEXT("Stab"),          S::Line, 0.50f, 0.16f, 0.30f, 1.0f, 12.f, 10.f, 230.f, 45.f, StabBack, StabOut),
			Move(TEXT("Stab"),          S::Line, 0.50f, 0.16f, 0.30f, 1.0f, 12.f, 10.f, 230.f, 45.f, StabBack, StabOut),
			Shoving(Move(TEXT("Blade Sweep"), S::Arc, 0.80f, 0.30f, 0.48f, 1.4f, 22.f, 14.f, 230.f, 110.f, FRotator(10.f, 120.f, 0.f), FRotator(5.f, -110.f, 0.f)), 350.f),
		};
		Set.Heavy = Shoving(Armoured(Lunging(Move(TEXT("Charging Thrust"), S::Line, 1.25f, 0.62f, 0.76f, 2.6f, 55.f, 28.f, 250.f, 50.f, FRotator(15.f, -8.f, 0.f), StabOut), 380.f, 0.20f)), 500.f);
		return Set;
	}

	FMoveSet Mace()
	{
		// Short, punishing swings built to stagger, and a skull-cracking overhead.
		FMoveSet Set;
		Set.Light = {
			Move(TEXT("Swing"),          S::Arc, 0.55f, 0.16f, 0.32f, 1.0f,  14.f, 10.f, 220.f, 70.f, RightHigh, LeftLow),
			Move(TEXT("Overhead"),       S::Arc, 0.60f, 0.20f, 0.34f, 1.05f, 18.f, 10.f, 220.f, 45.f, Overhead, Ground),
			Move(TEXT("Backhand Crack"), S::Arc, 0.75f, 0.28f, 0.44f, 1.55f, 30.f, 14.f, 230.f, 65.f, LeftHigh, RightLow),
		};
		Set.Heavy = Move(TEXT("Skullcrack"), S::Arc, 1.00f, 0.50f, 0.62f, 2.3f, 80.f, 24.f, 240.f, 35.f, FRotator(170.f, 0.f, 0.f), FRotator(-60.f, 0.f, 0.f));
		return Set;
	}

	FMoveSet Warhammer()
	{
		// Overhead, side, overhead; the heavy pounds the floor and knocks everything round it flat.
		FMoveSet Set;
		Set.Light = {
			Move(TEXT("Overhead"),      S::Arc, 0.62f, 0.22f, 0.36f, 1.1f, 18.f, 11.f, 220.f, 45.f, Overhead, Ground),
			Move(TEXT("Side Swing"),    S::Arc, 0.58f, 0.18f, 0.34f, 1.0f, 15.f, 10.f, 220.f, 70.f, RightHigh, LeftLow),
			Move(TEXT("Hammerfall"),    S::Arc, 0.85f, 0.34f, 0.48f, 1.7f, 32.f, 15.f, 230.f, 40.f, FRotator(150.f, 0.f, 0.f), FRotator(-55.f, 0.f, 0.f)),
		};
		Set.Heavy = Shoving(Move(TEXT("Ground Pound"), S::Slam, 1.10f, 0.55f, 0.66f, 2.4f, 50.f, 26.f, 150.f, 200.f, FRotator(160.f, 0.f, 0.f), FRotator(-70.f, 0.f, 0.f)), 450.f);
		return Set;
	}

	FMoveSet TwoHandedWarhammer()
	{
		// Only two blows to the combo, both enormous; the heavy leaps in and shakes the room.
		FMoveSet Set;
		Set.Light = {
			Move(TEXT("Heavy Swing"),   S::Arc, 0.90f, 0.36f, 0.54f, 1.75f, 30.f, 16.f, 240.f, 90.f, RightHigh, LeftLow),
			Move(TEXT("Overhead Smash"),S::Arc, 1.05f, 0.46f, 0.60f, 2.1f,  40.f, 19.f, 250.f, 40.f, FRotator(150.f, 0.f, 0.f), FRotator(-60.f, 0.f, 0.f)),
		};
		FWeaponMove Quake = Shoving(Armoured(Lunging(Move(TEXT("Earthshaker"), S::Slam, 1.50f, 0.78f, 0.88f, 3.4f, 90.f, 34.f, 120.f, 320.f, FRotator(170.f, 0.f, 0.f), FRotator(-75.f, 0.f, 0.f)), 180.f, 0.25f)), 600.f);
		Quake.Hop = 70.f;
		Set.Heavy = Quake;
		return Set;
	}

	FMoveSet Trident()
	{
		// Quick jabs and a three-prong flurry; the heavy skewers and hauls foes in.
		FMoveSet Set;
		FWeaponMove Flurry = Move(TEXT("Triple Jab"), S::Line, 0.95f, 0.22f, 0.70f, 0.65f, 9.f, 15.f, 240.f, 40.f, StabBack, StabOut);
		Flurry.Hits = 3;
		Set.Light = {
			Move(TEXT("Jab"),           S::Line, 0.48f, 0.15f, 0.28f, 0.95f, 11.f, 9.f, 230.f, 40.f, StabBack, StabOut),
			Move(TEXT("Jab"),           S::Line, 0.48f, 0.15f, 0.28f, 0.95f, 11.f, 9.f, 230.f, 40.f, StabBack, StabOut),
			Flurry,
		};
		FWeaponMove Skewer = Move(TEXT("Skewer"), S::Line, 1.00f, 0.48f, 0.62f, 2.4f, 35.f, 24.f, 280.f, 45.f, FRotator(15.f, -8.f, 0.f), StabOut);
		Skewer.Pull = 650.f;
		Set.Heavy = Skewer;
		return Set;
	}

	FMoveSet Fists()
	{
		FMoveSet Set;
		Set.Light = {
			Move(TEXT("Jab"),           S::Arc, 0.40f, 0.10f, 0.20f, 0.8f,  8.f, 6.f, 150.f, 40.f, FRotator(5.f, -10.f, 0.f), FRotator(0.f, -4.f, 0.f)),
			Move(TEXT("Cross"),         S::Arc, 0.40f, 0.10f, 0.20f, 0.9f,  8.f, 6.f, 150.f, 40.f, FRotator(5.f, -10.f, 0.f), FRotator(0.f, -4.f, 0.f)),
			Move(TEXT("Hook"),          S::Arc, 0.55f, 0.20f, 0.32f, 1.3f, 16.f, 9.f, 150.f, 70.f, FRotator(10.f, 80.f, 0.f), FRotator(5.f, -60.f, 0.f)),
		};
		Set.Heavy = Lunging(Move(TEXT("Haymaker"), S::Arc, 0.90f, 0.42f, 0.54f, 2.2f, 35.f, 18.f, 160.f, 50.f, FRotator(20.f, 100.f, 0.f), FRotator(0.f, -70.f, 0.f)), 40.f);
		return Set;
	}
}

namespace DelveMoves
{
	using namespace DelveMovesData;

	const FMoveSet& ForWeapon(EItemType Type)
	{
		static const FMoveSet Sets[] = { Fists(), ShortSword(), Longsword(), TwoHandedSword(), BattleAxe(), Halberd(), Mace(), Warhammer(), TwoHandedWarhammer(), Trident() };
		switch (Type)
		{
		case EItemType::ShortSword:         return Sets[1];
		case EItemType::Longsword:          return Sets[2];
		case EItemType::TwoHandedSword:     return Sets[3];
		case EItemType::BattleAxe:          return Sets[4];
		case EItemType::Halberd:            return Sets[5];
		case EItemType::Mace:               return Sets[6];
		case EItemType::Warhammer:          return Sets[7];
		case EItemType::TwoHandedWarhammer: return Sets[8];
		case EItemType::Trident:            return Sets[9];
		default:                            return Sets[0];
		}
	}

	FWeaponMove Scaled(const FWeaponMove& Move, const FWeaponProfile& Weapon, float AttackSpeedMult, float StaggerMult)
	{
		FWeaponMove M = Move;
		const float Speed = FMath::Max(Weapon.Speed * AttackSpeedMult, 0.3f);
		M.Duration /= Speed;
		M.ActiveStart /= Speed;
		M.ActiveEnd /= Speed;
		if (M.LungeStart >= 0.f)
		{
			M.LungeStart /= Speed;
		}
		M.Reach *= Weapon.Reach;
		switch (M.Shape)
		{
		case EMoveShape::Arc:  M.HalfArc = FMath::Min(M.HalfArc * Weapon.Arc, 170.f); break;
		case EMoveShape::Slam: M.HalfArc *= Weapon.Reach; break;   // a longer haft lands a wider blow
		default: break;                                           // stabs keep their width; spins go all round
		}
		M.StaminaCost *= Weapon.Stamina;
		M.StaggerDamage *= Weapon.Stagger * StaggerMult;
		return M;
	}

	bool InShape(const FWeaponMove& Move, const FVector2D& Origin, const FVector2D& Forward, const FVector2D& Target, float TargetRadius, float Slack)
	{
		const FVector2D To = Target - Origin;
		const float Distance = static_cast<float>(To.Size());
		switch (Move.Shape)
		{
		case EMoveShape::Arc:
		{
			if (Distance - TargetRadius > Move.Reach)
			{
				return false;
			}
			if (Distance - TargetRadius <= 30.f)
			{
				return true;   // right on top of you: always caught
			}
			const float Cos = static_cast<float>(FVector2D::DotProduct(Forward, To / FMath::Max(Distance, 0.01f)));
			return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Cos, -1.f, 1.f))) <= Move.HalfArc + Slack;
		}
		case EMoveShape::Line:
		{
			const float Along = static_cast<float>(FVector2D::DotProduct(To, Forward));
			if (Along < -TargetRadius || Along - TargetRadius > Move.Reach)
			{
				return false;
			}
			const float Across = FMath::Abs(static_cast<float>(FVector2D::CrossProduct(Forward, To)));
			return Across <= Move.HalfArc + TargetRadius + Slack;
		}
		case EMoveShape::Spin:
			return Distance - TargetRadius <= Move.Reach;
		case EMoveShape::Slam:
		{
			const FVector2D Impact = Origin + Forward * Move.Reach;
			return static_cast<float>((Target - Impact).Size()) - TargetRadius <= Move.HalfArc + Slack;
		}
		default:
			return false;
		}
	}

	int32 HitWindow(const FWeaponMove& Move, float T)
	{
		if (T < Move.ActiveStart || T > Move.ActiveEnd)
		{
			return INDEX_NONE;
		}
		const float Span = FMath::Max(Move.ActiveEnd - Move.ActiveStart, 0.001f);
		return FMath::Clamp(FMath::FloorToInt((T - Move.ActiveStart) / Span * Move.Hits), 0, FMath::Max(Move.Hits, 1) - 1);
	}

	float ComboDamagePerSecond(const FMoveSet& Set)
	{
		float Damage = 0.f, Time = 0.f;
		for (const FWeaponMove& M : Set.Light)
		{
			Damage += M.DamageMult * M.Hits;
			Time += M.Duration;
		}
		return Time > 0.f ? Damage / Time : 0.f;
	}

	float ComboStaminaPerSecond(const FMoveSet& Set)
	{
		float Stamina = 0.f, Time = 0.f;
		for (const FWeaponMove& M : Set.Light)
		{
			Stamina += M.StaminaCost;
			Time += M.Duration;
		}
		return Time > 0.f ? Stamina / Time : 0.f;
	}
}
