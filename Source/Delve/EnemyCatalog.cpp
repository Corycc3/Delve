#include "EnemyCatalog.h"

namespace
{
	// ---------------------------------------------------------------------------------
	// Attack builders. Ranges are measured between the enemy's and the player's surfaces.

	FEnemyAttack MeleeA(float Windup, float Dmg, float Reach, float HalfAngle = 60.f)
	{
		FEnemyAttack A;
		A.Kind = EAttackKind::Melee;
		A.Windup = Windup; A.Recover = Windup * 0.8f + 0.35f;
		A.MaxRange = Reach * 0.8f; A.HitRange = Reach; A.HalfAngle = HalfAngle;
		A.DamageMult = Dmg;
		return A;
	}

	FEnemyAttack SweepA(float Windup, float Dmg, float Radius)
	{
		FEnemyAttack A;
		A.Kind = EAttackKind::Sweep;
		A.Windup = Windup; A.Recover = Windup * 0.8f + 0.4f;
		A.MaxRange = Radius * 0.75f; A.HitRange = Radius; A.HalfAngle = 180.f;
		A.DamageMult = Dmg;
		return A;
	}

	FEnemyAttack SlamA(float Windup, float Dmg, float Radius, int32 Ring = 0, float RingSpeed = 650.f)
	{
		FEnemyAttack A;
		A.Kind = EAttackKind::Slam;
		A.Windup = Windup; A.Recover = Windup * 0.8f + 0.5f;
		A.MaxRange = Radius * 0.75f; A.HitRange = Radius; A.HalfAngle = 180.f;
		A.DamageMult = Dmg; A.Count = Ring; A.Speed = RingSpeed;
		return A;
	}

	FEnemyAttack ShotA(float Windup, float Dmg, int32 Count = 1, float Speed = 1300.f, float MinRange = 0.f)
	{
		FEnemyAttack A;
		A.Kind = EAttackKind::Shot;
		A.Windup = Windup; A.Recover = 0.5f;
		A.MinRange = MinRange; A.MaxRange = 2200.f;
		A.DamageMult = Dmg; A.Count = Count; A.Speed = Speed; A.Spread = 6.f;
		return A;
	}

	FEnemyAttack VolleyA(float Windup, float Dmg, int32 Count, float Spread = 12.f, float Speed = 950.f)
	{
		FEnemyAttack A;
		A.Kind = EAttackKind::Volley;
		A.Windup = Windup; A.Recover = 0.7f;
		A.MinRange = 150.f; A.MaxRange = 2400.f;
		A.DamageMult = Dmg; A.Count = Count; A.Spread = Spread; A.Speed = Speed;
		return A;
	}

	FEnemyAttack NovaA(float Windup, float Dmg, int32 Count, float Speed = 650.f, float MaxRange = 2400.f)
	{
		FEnemyAttack A;
		A.Kind = EAttackKind::Nova;
		A.Windup = Windup; A.Recover = 0.8f;
		A.MaxRange = MaxRange;
		A.DamageMult = Dmg; A.Count = Count; A.Speed = Speed;
		return A;
	}

	FEnemyAttack ChargeA(float Windup, float Dmg, float Duration = 1.f, float Speed = 1500.f)
	{
		FEnemyAttack A;
		A.Kind = EAttackKind::Charge;
		A.Windup = Windup; A.Recover = 0.9f;
		A.MinRange = 350.f; A.MaxRange = 1600.f; A.HitRange = 70.f;
		A.DamageMult = Dmg; A.Duration = Duration; A.Speed = Speed;
		return A;
	}

	FEnemyAttack LeapA(float Windup, float Dmg, float Radius, int32 Ring = 0)
	{
		FEnemyAttack A;
		A.Kind = EAttackKind::Leap;
		A.Windup = Windup; A.Recover = 0.9f;
		A.MinRange = 300.f; A.MaxRange = 1400.f; A.HitRange = Radius;
		A.DamageMult = Dmg; A.Count = Ring; A.Duration = 0.9f; A.Speed = 650.f;
		return A;
	}

	FEnemyAttack BlinkA(float Windup)
	{
		FEnemyAttack A;
		A.Kind = EAttackKind::Blink;
		A.Windup = Windup; A.Recover = 0.25f;
		A.MinRange = 450.f; A.MaxRange = 4000.f;
		A.DamageMult = 0.f; A.Weight = 0.5f;
		return A;
	}

	FEnemyAttack SummonA(float Windup, int32 Count)
	{
		FEnemyAttack A;
		A.Kind = EAttackKind::Summon;
		A.Windup = Windup; A.Recover = 0.8f;
		A.MaxRange = 4000.f; A.Count = Count; A.Weight = 0.5f;
		return A;
	}

	FEnemyAttack BarrageA(float Windup, float Dmg, int32 Count, float Duration, float Speed = 1200.f)
	{
		FEnemyAttack A;
		A.Kind = EAttackKind::Barrage;
		A.Windup = Windup; A.Recover = 0.8f;
		A.MinRange = 200.f; A.MaxRange = 2600.f;
		A.DamageMult = Dmg; A.Count = Count; A.Duration = Duration; A.Speed = Speed; A.Spread = 4.f;
		return A;
	}

	FEnemyAttack SpiralA(float Windup, float Dmg, float Duration, int32 Streams = 2, float Speed = 650.f)
	{
		FEnemyAttack A;
		A.Kind = EAttackKind::Spiral;
		A.Windup = Windup; A.Recover = 1.0f;
		A.MaxRange = 3000.f;
		A.DamageMult = Dmg; A.Count = Streams; A.Duration = Duration; A.Speed = Speed;
		return A;
	}

	FEnemyAttack W(FEnemyAttack A, float Weight)              { A.Weight = Weight; return A; }
	FEnemyAttack E(FEnemyAttack A, EElement Element)          { A.Element = Element; return A; }

	FEnemyDef MakeEnemy(const TCHAR* Name, EBodyShape Shape, EEnemyBehavior Behavior, float Radius, float HalfHeight,
		FLinearColor Color, FLinearColor Accent, float Health, float Damage, float Speed, float Stagger)
	{
		FEnemyDef D;
		D.Name = Name; D.Shape = Shape; D.Behavior = Behavior;
		D.Radius = Radius; D.HalfHeight = HalfHeight;
		D.Color = Color; D.Accent = Accent;
		D.Health = Health; D.Damage = Damage; D.Speed = Speed; D.StaggerThreshold = Stagger;
		return D;
	}

	// ---------------------------------------------------------------------------------
	// Regular monsters

	TArray<FEnemyDef> BuildRegulars()
	{
		using namespace EnemyCatalog;
		TArray<FEnemyDef> L;
		L.SetNum(NumRegular);

		{
			FEnemyDef D = MakeEnemy(TEXT("Zombie"), EBodyShape::Humanoid, EEnemyBehavior::Melee, 40.f, 88.f,
				FLinearColor(0.35f, 0.45f, 0.30f), FLinearColor(0.30f, 0.22f, 0.18f), 55.f, 12.f, 210.f, 25.f);
			D.bUndead = true;
			D.Attacks = { MeleeA(0.85f, 1.f, 140.f, 55.f) };
			L[Zombie] = D;
		}
		{
			FEnemyDef D = MakeEnemy(TEXT("Skeleton"), EBodyShape::Humanoid, EEnemyBehavior::Melee, 36.f, 90.f,
				FLinearColor(0.85f, 0.82f, 0.72f), FLinearColor(0.35f, 0.3f, 0.25f), 34.f, 11.f, 340.f, 18.f);
			D.bUndead = true; D.bHasWeapon = true; D.WeaponScale = FVector(0.9f, 0.06f, 0.12f);
			D.Attacks = { MeleeA(0.55f, 1.f, 150.f), W(MeleeA(0.9f, 1.6f, 170.f, 40.f), 0.4f) };
			L[Skeleton] = D;
		}
		{
			FEnemyDef D = MakeEnemy(TEXT("Skeleton Archer"), EBodyShape::Humanoid, EEnemyBehavior::Ranged, 36.f, 90.f,
				FLinearColor(0.78f, 0.76f, 0.66f), FLinearColor(0.3f, 0.2f, 0.1f), 28.f, 9.f, 300.f, 16.f);
			D.bUndead = true; D.bHasWeapon = true; D.WeaponScale = FVector(0.06f, 0.06f, 1.2f);
			D.Attacks = { ShotA(0.95f, 1.f, 1, 1500.f) };
			L[SkeletonArcher] = D;
		}
		{
			FEnemyDef D = MakeEnemy(TEXT("Slime"), EBodyShape::Blob, EEnemyBehavior::Hopper, 50.f, 60.f,
				FLinearColor(0.30f, 0.80f, 0.35f), FLinearColor(0.9f, 0.95f, 0.9f), 45.f, 10.f, 260.f, 22.f);
			D.SplitInto = Slimeling; D.SplitCount = 2;
			D.Attacks = { MeleeA(0.6f, 1.f, 110.f, 70.f) };
			L[Slime] = D;
		}
		{
			FEnemyDef D = MakeEnemy(TEXT("Slimeling"), EBodyShape::Blob, EEnemyBehavior::Hopper, 30.f, 55.f,
				FLinearColor(0.45f, 0.90f, 0.45f), FLinearColor(0.9f, 0.95f, 0.9f), 14.f, 6.f, 320.f, 8.f);
			D.GoldMult = 0.3f;
			D.Attacks = { MeleeA(0.5f, 1.f, 90.f, 70.f) };
			L[Slimeling] = D;
		}
		{
			FEnemyDef D = MakeEnemy(TEXT("Giant Rat"), EBodyShape::Beast, EEnemyBehavior::Melee, 35.f, 55.f,
				FLinearColor(0.35f, 0.28f, 0.25f), FLinearColor(0.9f, 0.6f, 0.6f), 18.f, 7.f, 470.f, 12.f);
			D.GoldMult = 0.6f;
			D.Attacks = { MeleeA(0.4f, 1.f, 100.f) };
			L[GiantRat] = D;
		}
		{
			FEnemyDef D = MakeEnemy(TEXT("Cave Bat"), EBodyShape::Flyer, EEnemyBehavior::Erratic, 30.f, 90.f,
				FLinearColor(0.22f, 0.16f, 0.22f), FLinearColor(0.12f, 0.08f, 0.12f), 13.f, 6.f, 500.f, 8.f);
			D.GoldMult = 0.5f;
			D.Attacks = { MeleeA(0.45f, 1.f, 100.f, 70.f) };
			L[CaveBat] = D;
		}
		{
			FEnemyDef D = MakeEnemy(TEXT("Giant Spider"), EBodyShape::Beast, EEnemyBehavior::Melee, 55.f, 60.f,
				FLinearColor(0.15f, 0.12f, 0.12f), FLinearColor(0.9f, 0.1f, 0.1f), 38.f, 11.f, 390.f, 20.f);
			D.Attacks = { E(MeleeA(0.5f, 1.f, 120.f), EElement::Poison), W(E(ShotA(1.f, 0.6f, 1, 1100.f, 350.f), EElement::Ice), 0.5f) };
			L[Spider] = D;
		}
		{
			FEnemyDef D = MakeEnemy(TEXT("Goblin Raider"), EBodyShape::Humanoid, EEnemyBehavior::Melee, 32.f, 70.f,
				FLinearColor(0.35f, 0.55f, 0.20f), FLinearColor(0.4f, 0.25f, 0.15f), 26.f, 9.f, 420.f, 15.f);
			D.bHasWeapon = true; D.WeaponScale = FVector(0.5f, 0.06f, 0.1f); D.GoldMult = 1.5f;
			D.Attacks = { MeleeA(0.45f, 1.f, 120.f), W(ChargeA(0.6f, 1.2f, 0.7f, 1300.f), 0.4f) };
			L[Goblin] = D;
		}
		{
			FEnemyDef D = MakeEnemy(TEXT("Cultist"), EBodyShape::Humanoid, EEnemyBehavior::Ranged, 38.f, 92.f,
				FLinearColor(0.35f, 0.08f, 0.12f), FLinearColor(0.9f, 0.75f, 0.3f), 30.f, 10.f, 300.f, 16.f);
			D.Attacks = { E(VolleyA(0.9f, 1.f, 3, 14.f), EElement::Fire), W(E(NovaA(1.f, 0.8f, 8, 600.f, 400.f), EElement::Fire), 0.6f) };
			L[Cultist] = D;
		}
		{
			FEnemyDef D = MakeEnemy(TEXT("Stone Golem"), EBodyShape::Brute, EEnemyBehavior::Melee, 85.f, 170.f,
				FLinearColor(0.45f, 0.42f, 0.38f), FLinearColor(0.3f, 0.8f, 1.f), 170.f, 28.f, 200.f, 80.f);
			D.bHeavy = true; D.GoldMult = 2.5f;
			D.Attacks = { SlamA(1.2f, 1.f, 320.f), W(MeleeA(0.9f, 0.8f, 260.f, 70.f), 0.6f) };
			L[Golem] = D;
		}
		{
			FEnemyDef D = MakeEnemy(TEXT("Wraith"), EBodyShape::Wisp, EEnemyBehavior::Ranged, 40.f, 92.f,
				FLinearColor(0.55f, 0.60f, 0.75f), FLinearColor(0.2f, 0.25f, 0.4f), 26.f, 10.f, 330.f, 14.f);
			D.bUndead = true;
			D.Attacks = { E(ShotA(0.8f, 1.f, 1, 1000.f), EElement::Shadow), W(BlinkA(0.5f), 0.3f) };
			L[Wraith] = D;
		}
		{
			FEnemyDef D = MakeEnemy(TEXT("Mushroom Brute"), EBodyShape::Brute, EEnemyBehavior::Melee, 60.f, 100.f,
				FLinearColor(0.70f, 0.30f, 0.25f), FLinearColor(0.95f, 0.9f, 0.8f), 85.f, 14.f, 230.f, 40.f);
			D.bHeavy = true; D.GoldMult = 1.5f;
			D.Attacks = { MeleeA(0.8f, 1.f, 170.f), W(E(NovaA(1.1f, 0.6f, 10, 500.f), EElement::Poison), 0.6f) };
			L[Mushroom] = D;
		}
		{
			FEnemyDef D = MakeEnemy(TEXT("Imp"), EBodyShape::Flyer, EEnemyBehavior::Erratic, 30.f, 90.f,
				FLinearColor(0.80f, 0.25f, 0.10f), FLinearColor(0.3f, 0.05f, 0.02f), 20.f, 8.f, 430.f, 12.f);
			D.Attacks = { E(ShotA(0.7f, 1.f, 1, 1200.f, 200.f), EElement::Fire), W(MeleeA(0.45f, 0.8f, 100.f), 0.6f) };
			L[Imp] = D;
		}
		{
			FEnemyDef D = MakeEnemy(TEXT("Bog Corpse"), EBodyShape::Humanoid, EEnemyBehavior::Melee, 42.f, 88.f,
				FLinearColor(0.25f, 0.35f, 0.35f), FLinearColor(0.2f, 0.3f, 0.15f), 60.f, 12.f, 230.f, 25.f);
			D.bUndead = true;
			D.bWet = true;
			D.Attacks = { E(MeleeA(0.8f, 1.f, 140.f), EElement::Poison) };
			L[BogCorpse] = D;
		}
		{
			// Never part of a theme: only appears when a "chest" is opened.
			FEnemyDef D = MakeEnemy(TEXT("Mimic"), EBodyShape::Brute, EEnemyBehavior::Melee, 70.f, 80.f,
				FLinearColor(0.42f, 0.26f, 0.14f), FLinearColor(0.95f, 0.8f, 0.3f), 220.f, 20.f, 330.f, 90.f);
			D.bHeavy = true; D.GoldMult = 3.f; D.BonusLoot = 4;
			D.Attacks = { MeleeA(0.6f, 1.f, 170.f, 70.f), W(LeapA(0.9f, 1.3f, 300.f), 0.7f), W(ChargeA(0.7f, 1.1f, 0.8f, 1500.f), 0.5f) };
			L[Mimic] = D;
		}

		// Native monsters. Each lives on one floor and has a rule nothing else has (DelveNatives).
		{
			// Ember Forge: a forge lizard under a slag shell. Heavy blows, frost or a stagger crack it off.
			FEnemyDef D = MakeEnemy(TEXT("Slagback"), EBodyShape::Beast, EEnemyBehavior::Melee, 50.f, 55.f,
				FLinearColor(0.24f, 0.13f, 0.10f), FLinearColor(1.f, 0.42f, 0.08f), 70.f, 13.f, 260.f, 35.f);
			D.bHeavy = true; D.GoldMult = 1.8f;
			D.Native = ENativeAbility::SlagShell;
			D.Attacks = { MeleeA(0.65f, 1.f, 130.f, 55.f), W(E(ShotA(0.9f, 0.8f, 1, 900.f, 250.f), EElement::Fire), 0.6f) };
			L[Slagback] = D;
		}
		{
			// Frost Hollows: waits buried in the ice and leaps out.
			FEnemyDef D = MakeEnemy(TEXT("Rime Lurker"), EBodyShape::Beast, EEnemyBehavior::Melee, 45.f, 70.f,
				FLinearColor(0.60f, 0.68f, 0.76f), FLinearColor(0.72f, 0.92f, 1.f), 42.f, 12.f, 400.f, 20.f);
			D.GoldMult = 1.3f;
			D.Native = ENativeAbility::Ambush;
			D.Attacks = { E(MeleeA(0.55f, 1.f, 140.f), EElement::Ice), W(E(LeapA(0.8f, 1.3f, 220.f), EElement::Ice), 0.6f) };
			L[RimeLurker] = D;
		}
		{
			// Crystal Grotto: a floating crystal that raises a ward which throws blows back as shards.
			FEnemyDef D = MakeEnemy(TEXT("Prism Warden"), EBodyShape::Wisp, EEnemyBehavior::Ranged, 45.f, 95.f,
				FLinearColor(0.55f, 0.35f, 0.85f), FLinearColor(0.85f, 0.92f, 1.f), 40.f, 11.f, 280.f, 22.f);
			D.GoldMult = 1.5f;
			D.Native = ENativeAbility::PrismWard;
			D.Attacks = { VolleyA(0.85f, 0.9f, 3, 14.f, 1000.f), W(NovaA(1.f, 0.7f, 8, 600.f, 350.f), 0.6f) };
			L[PrismWarden] = D;
		}
		// The deep themes' natives (DelveNatives).
		{
			// Engine Halls: cast-bronze guardian beasts in pairs, joined by a crackling arc that shocks whoever crosses it.
			FEnemyDef D = MakeEnemy(TEXT("Arc Sentry"), EBodyShape::Beast, EEnemyBehavior::Ranged, 45.f, 70.f,
				FLinearColor(0.42f, 0.30f, 0.12f), FLinearColor(0.65f, 0.85f, 1.f), 55.f, 12.f, 230.f, 30.f);
			D.bHeavy = true; D.GoldMult = 1.6f;
			D.Native = ENativeAbility::ArcLink;
			D.Attacks = { E(ShotA(0.8f, 0.9f, 1, 1300.f, 150.f), EElement::Lightning), W(E(MeleeA(0.6f, 1.f, 130.f, 70.f), EElement::Lightning), 0.6f) };
			L[ArcSentry] = D;
		}
		{
			// The Gloam: only a pair of eyes in the dark, where nothing touches it. Solid in the light.
			FEnemyDef D = MakeEnemy(TEXT("Gloam Stalker"), EBodyShape::Beast, EEnemyBehavior::Melee, 40.f, 85.f,
				FLinearColor(0.035f, 0.035f, 0.05f), FLinearColor(0.85f, 0.9f, 1.f), 48.f, 14.f, 420.f, 22.f);
			D.GoldMult = 1.5f;
			D.Native = ENativeAbility::Gloam;
			D.Attacks = { E(MeleeA(0.55f, 1.f, 140.f), EElement::Shadow), W(E(LeapA(0.8f, 1.2f, 200.f), EElement::Shadow), 0.6f) };
			L[GloamStalker] = D;
		}
		{
			// Petrified Court: a statue that only moves while you aren't looking at it.
			FEnemyDef D = MakeEnemy(TEXT("Stonewatch"), EBodyShape::Brute, EEnemyBehavior::Melee, 55.f, 100.f,
				FLinearColor(0.44f, 0.42f, 0.38f), FLinearColor(0.85f, 0.68f, 0.30f), 90.f, 18.f, 520.f, 50.f);
			D.bHeavy = true; D.GoldMult = 1.8f;
			D.Native = ENativeAbility::Stonewatch;
			D.Attacks = { MeleeA(0.6f, 1.f, 170.f, 70.f), W(SlamA(0.8f, 1.2f, 260.f), 0.5f) };
			L[Stonewatch] = D;
		}
		{
			// Heartstone Deep: latches on and drinks until you roll it off.
			FEnemyDef D = MakeEnemy(TEXT("Vein Leech"), EBodyShape::Blob, EEnemyBehavior::Hopper, 38.f, 45.f,
				FLinearColor(0.30f, 0.05f, 0.06f), FLinearColor(0.95f, 0.18f, 0.14f), 40.f, 8.f, 300.f, 18.f);
			D.GoldMult = 1.4f;
			D.Native = ENativeAbility::Latch;
			D.Attacks = { E(MeleeA(0.55f, 1.f, 120.f, 70.f), EElement::Blood), W(E(LeapA(0.75f, 1.f, 160.f), EElement::Blood), 0.7f) };
			L[VeinLeech] = D;
		}
		{
			// Unmade Deep: a faceless shade that, when struck, blinks to where you stood a moment ago.
			FEnemyDef D = MakeEnemy(TEXT("Echo"), EBodyShape::Wisp, EEnemyBehavior::Melee, 40.f, 92.f,
				FLinearColor(0.50f, 0.70f, 0.64f), FLinearColor(0.75f, 1.f, 0.88f), 45.f, 15.f, 330.f, 25.f);
			D.GoldMult = 1.6f;
			D.Native = ENativeAbility::Echo;
			D.Attacks = { E(SweepA(0.65f, 1.f, 170.f), EElement::Shadow), W(VolleyA(0.8f, 0.8f, 3, 14.f, 1000.f), 0.5f) };
			L[Echo] = D;
		}
		return L;
	}

	// ---------------------------------------------------------------------------------
	// Floor themes

	FDungeonTheme MakeTheme(const TCHAR* Name, FLinearColor Floor, FLinearColor Wall, FLinearColor Torch, FLinearColor Fill,
		std::initializer_list<TPair<int32, float>> Pool)
	{
		FDungeonTheme T;
		T.Name = Name; T.Floor = Floor; T.Wall = Wall; T.Torch = Torch; T.Fill = Fill;
		for (const TPair<int32, float>& P : Pool)
		{
			T.Enemies.Add(P.Key);
			T.Weights.Add(P.Value);
		}
		return T;
	}

	TArray<FDungeonTheme> BuildThemes()
	{
		using namespace EnemyCatalog;
		using P = TPair<int32, float>;
		TArray<FDungeonTheme> T;
		T.Add(MakeTheme(TEXT("Forgotten Crypt"), FLinearColor(0.20f, 0.18f, 0.16f), FLinearColor(0.14f, 0.12f, 0.11f), FLinearColor(1.f, 0.58f, 0.28f), FLinearColor(0.55f, 0.65f, 1.f),
			{ P(Zombie, 3.f), P(Skeleton, 3.f), P(SkeletonArcher, 2.f), P(Wraith, 1.5f), P(CaveBat, 1.f) }));
		T.Add(MakeTheme(TEXT("Fungal Caverns"), FLinearColor(0.12f, 0.16f, 0.10f), FLinearColor(0.10f, 0.13f, 0.09f), FLinearColor(0.6f, 1.f, 0.5f), FLinearColor(0.4f, 0.9f, 0.6f),
			{ P(Slime, 3.f), P(Spider, 2.f), P(Mushroom, 2.f), P(CaveBat, 1.5f) }));
		T.Add(MakeTheme(TEXT("Rat Warrens"), FLinearColor(0.22f, 0.17f, 0.12f), FLinearColor(0.17f, 0.13f, 0.10f), FLinearColor(1.f, 0.6f, 0.3f), FLinearColor(0.9f, 0.7f, 0.5f),
			{ P(GiantRat, 4.f), P(Goblin, 3.f), P(CaveBat, 1.5f), P(Slime, 1.f) }));
		T.Add(MakeTheme(TEXT("Ember Forge"), FLinearColor(0.22f, 0.10f, 0.07f), FLinearColor(0.16f, 0.07f, 0.05f), FLinearColor(1.f, 0.4f, 0.1f), FLinearColor(1.f, 0.45f, 0.2f),
			{ P(Imp, 3.f), P(Golem, 1.5f), P(Cultist, 2.f), P(Skeleton, 1.5f), P(Slagback, 2.f) }));
		T.Add(MakeTheme(TEXT("Frost Hollows"), FLinearColor(0.18f, 0.22f, 0.27f), FLinearColor(0.13f, 0.16f, 0.21f), FLinearColor(0.6f, 0.8f, 1.f), FLinearColor(0.5f, 0.75f, 1.f),
			{ P(Skeleton, 2.5f), P(Wraith, 2.f), P(Golem, 1.f), P(Spider, 1.5f), P(SkeletonArcher, 1.5f), P(RimeLurker, 2.f) }));
		T.Add(MakeTheme(TEXT("Flooded Ruins"), FLinearColor(0.12f, 0.18f, 0.18f), FLinearColor(0.09f, 0.14f, 0.14f), FLinearColor(0.9f, 0.8f, 0.5f), FLinearColor(0.3f, 0.7f, 0.8f),
			{ P(BogCorpse, 3.f), P(Slime, 2.5f), P(Zombie, 1.5f), P(Cultist, 1.5f) }));
		T.Add(MakeTheme(TEXT("Bone Ossuary"), FLinearColor(0.26f, 0.24f, 0.20f), FLinearColor(0.20f, 0.18f, 0.15f), FLinearColor(1.f, 0.75f, 0.45f), FLinearColor(0.85f, 0.8f, 0.65f),
			{ P(Skeleton, 3.f), P(SkeletonArcher, 2.5f), P(Zombie, 2.f), P(Cultist, 1.f) }));
		T.Add(MakeTheme(TEXT("Crystal Grotto"), FLinearColor(0.16f, 0.12f, 0.24f), FLinearColor(0.12f, 0.09f, 0.20f), FLinearColor(0.8f, 0.5f, 1.f), FLinearColor(0.7f, 0.4f, 1.f),
			{ P(Golem, 1.5f), P(Wraith, 2.f), P(Spider, 2.f), P(Imp, 2.f), P(Slime, 1.f), P(PrismWarden, 2.f) }));
		T.Add(MakeTheme(TEXT("Cultist Sanctum"), FLinearColor(0.15f, 0.05f, 0.07f), FLinearColor(0.11f, 0.04f, 0.05f), FLinearColor(1.f, 0.25f, 0.2f), FLinearColor(0.9f, 0.3f, 0.35f),
			{ P(Cultist, 3.f), P(Imp, 2.f), P(Skeleton, 1.5f), P(Goblin, 1.f) }));
		T.Add(MakeTheme(TEXT("Overgrown Halls"), FLinearColor(0.15f, 0.20f, 0.10f), FLinearColor(0.12f, 0.15f, 0.08f), FLinearColor(1.f, 0.85f, 0.5f), FLinearColor(0.6f, 0.9f, 0.4f),
			{ P(Spider, 2.f), P(GiantRat, 2.f), P(Mushroom, 1.5f), P(Goblin, 2.f) }));

		// The deep themes: each waits until its depth (MinFloor), always shows on that floor, then comes
		// round more often the deeper you go (ThemeWeight).
		auto Deep = [&T](FDungeonTheme Theme, int32 MinFloor) { Theme.MinFloor = MinFloor; T.Add(Theme); };
		Deep(MakeTheme(TEXT("Engine Halls"), FLinearColor(0.10f, 0.085f, 0.07f), FLinearColor(0.12f, 0.10f, 0.08f), FLinearColor(1.f, 0.62f, 0.32f), FLinearColor(0.95f, 0.6f, 0.35f),
			{ P(ArcSentry, 2.5f), P(Golem, 2.f), P(SkeletonArcher, 1.5f), P(Goblin, 1.5f), P(Imp, 1.f), P(Slime, 1.f) }), 25);
		Deep(MakeTheme(TEXT("The Gloam"), FLinearColor(0.03f, 0.03f, 0.04f), FLinearColor(0.035f, 0.035f, 0.05f), FLinearColor(0.62f, 0.68f, 1.f), FLinearColor(0.35f, 0.4f, 0.7f),
			{ P(GloamStalker, 2.5f), P(Wraith, 2.5f), P(Spider, 2.f), P(Skeleton, 1.5f), P(CaveBat, 1.f) }), 50);
		Deep(MakeTheme(TEXT("Petrified Court"), FLinearColor(0.42f, 0.40f, 0.36f), FLinearColor(0.50f, 0.47f, 0.42f), FLinearColor(1.f, 0.8f, 0.55f), FLinearColor(0.95f, 0.85f, 0.65f),
			{ P(Stonewatch, 2.f), P(Golem, 2.f), P(Skeleton, 2.f), P(SkeletonArcher, 1.5f), P(Cultist, 1.f) }), 75);
		Deep(MakeTheme(TEXT("Heartstone Deep"), FLinearColor(0.07f, 0.025f, 0.025f), FLinearColor(0.09f, 0.03f, 0.03f), FLinearColor(1.f, 0.42f, 0.32f), FLinearColor(0.9f, 0.25f, 0.2f),
			{ P(VeinLeech, 3.f), P(Slime, 2.f), P(Zombie, 1.5f), P(Spider, 1.5f), P(Mushroom, 1.f), P(BogCorpse, 1.f) }), 100);
		Deep(MakeTheme(TEXT("Unmade Deep"), FLinearColor(0.10f, 0.10f, 0.12f), FLinearColor(0.13f, 0.12f, 0.16f), FLinearColor(0.65f, 1.f, 0.82f), FLinearColor(0.5f, 0.9f, 0.75f),
			{ P(Echo, 2.5f), P(Wraith, 2.f), P(Imp, 1.5f), P(Golem, 1.5f), P(Cultist, 1.f), P(Spider, 1.f) }), 150);

		// Walls, floor and ceiling each their own colour and material, so a room isn't all one tone:
		// walls lighter, floors darker and of a different stone, ceilings darkest.
		using DelveSurfaces::ESurface;
		struct FLook { const TCHAR* Name; FLinearColor Wall, Floor, Ceiling; ESurface WallS, FloorS, CeilingS; };
		static const FLook Looks[] = {
			{ TEXT("Forgotten Crypt"), FLinearColor(0.17f, 0.15f, 0.13f), FLinearColor(0.10f, 0.10f, 0.11f), FLinearColor(0.07f, 0.065f, 0.06f), ESurface::Brick, ESurface::Stone, ESurface::Stone },
			{ TEXT("Fungal Caverns"), FLinearColor(0.11f, 0.14f, 0.10f), FLinearColor(0.09f, 0.07f, 0.05f), FLinearColor(0.05f, 0.06f, 0.05f), ESurface::Rock, ESurface::Earth, ESurface::Rock },
			{ TEXT("Rat Warrens"), FLinearColor(0.18f, 0.14f, 0.10f), FLinearColor(0.11f, 0.085f, 0.06f), FLinearColor(0.07f, 0.055f, 0.045f), ESurface::Brick, ESurface::Earth, ESurface::Rock },
			{ TEXT("Ember Forge"), FLinearColor(0.16f, 0.075f, 0.05f), FLinearColor(0.08f, 0.07f, 0.065f), FLinearColor(0.05f, 0.03f, 0.025f), ESurface::Brick, ESurface::Stone, ESurface::Brick },
			{ TEXT("Frost Hollows"), FLinearColor(0.13f, 0.17f, 0.22f), FLinearColor(0.21f, 0.24f, 0.28f), FLinearColor(0.06f, 0.08f, 0.11f), ESurface::Rock, ESurface::Stone, ESurface::Rock },
			{ TEXT("Flooded Ruins"), FLinearColor(0.10f, 0.14f, 0.13f), FLinearColor(0.06f, 0.09f, 0.09f), FLinearColor(0.04f, 0.06f, 0.06f), ESurface::Brick, ESurface::Stone, ESurface::Stone },
			{ TEXT("Bone Ossuary"), FLinearColor(0.23f, 0.21f, 0.17f), FLinearColor(0.12f, 0.11f, 0.10f), FLinearColor(0.09f, 0.085f, 0.07f), ESurface::Brick, ESurface::Stone, ESurface::Stone },
			{ TEXT("Crystal Grotto"), FLinearColor(0.11f, 0.08f, 0.18f), FLinearColor(0.07f, 0.065f, 0.09f), FLinearColor(0.04f, 0.03f, 0.07f), ESurface::Rock, ESurface::Stone, ESurface::Rock },
			{ TEXT("Cultist Sanctum"), FLinearColor(0.13f, 0.05f, 0.055f), FLinearColor(0.055f, 0.05f, 0.055f), FLinearColor(0.04f, 0.022f, 0.025f), ESurface::Brick, ESurface::Stone, ESurface::Stone },
			{ TEXT("Overgrown Halls"), FLinearColor(0.13f, 0.15f, 0.09f), FLinearColor(0.10f, 0.085f, 0.06f), FLinearColor(0.05f, 0.06f, 0.04f), ESurface::Brick, ESurface::Earth, ESurface::Stone },
			{ TEXT("Engine Halls"), FLinearColor(0.13f, 0.11f, 0.09f), FLinearColor(0.07f, 0.06f, 0.05f), FLinearColor(0.05f, 0.042f, 0.035f), ESurface::Brick, ESurface::Stone, ESurface::Brick },
			{ TEXT("The Gloam"), FLinearColor(0.03f, 0.03f, 0.042f), FLinearColor(0.022f, 0.022f, 0.03f), FLinearColor(0.018f, 0.018f, 0.025f), ESurface::Rock, ESurface::Earth, ESurface::Rock },   // ash over the ground
			{ TEXT("Petrified Court"), FLinearColor(0.55f, 0.52f, 0.46f), FLinearColor(0.42f, 0.40f, 0.36f), FLinearColor(0.30f, 0.28f, 0.25f), ESurface::Brick, ESurface::Stone, ESurface::Stone },
			{ TEXT("Heartstone Deep"), FLinearColor(0.065f, 0.022f, 0.022f), FLinearColor(0.048f, 0.018f, 0.018f), FLinearColor(0.04f, 0.014f, 0.014f), ESurface::Rock, ESurface::Earth, ESurface::Rock },   // wet, soft ground
			{ TEXT("Unmade Deep"), FLinearColor(0.13f, 0.12f, 0.16f), FLinearColor(0.10f, 0.10f, 0.12f), FLinearColor(0.06f, 0.06f, 0.075f), ESurface::Brick, ESurface::Stone, ESurface::Stone },
		};
		for (FDungeonTheme& Theme : T)
		{
			Theme.Ceiling = Theme.Wall * 0.6f;
			for (const FLook& L : Looks)
			{
				if (Theme.Name == L.Name)
				{
					Theme.Wall = L.Wall;
					Theme.Floor = L.Floor;
					Theme.Ceiling = L.Ceiling;
					Theme.WallSurface = L.WallS;
					Theme.FloorSurface = L.FloorS;
					Theme.CeilingSurface = L.CeilingS;
				}
			}
		}
		return T;
	}

	// ---------------------------------------------------------------------------------
	// Bosses: 25 archetypes (body + attack kit) x 10 variants (element + temperament).

	struct FBossArchetype
	{
		const TCHAR* Name;
		EBodyShape Shape;
		float Radius;
		float HalfHeight;
		FLinearColor Color;
		FLinearColor Accent;
		float HealthMult;
		float DamageMult;
		float Speed;
		bool bUndead;
		bool bWeapon;
		FVector WeaponScale;
		EElement DefaultElement;
		TArray<FEnemyAttack> Kit;
		TArray<int32> Summons;
	};

	struct FBossVariant
	{
		const TCHAR* Epithet;
		EElement Element;
		float Health;
		float Damage;
		float Speed;
		float Windup;
		float Stagger;
		float Gold;
		FLinearColor Tint;
	};

	TArray<FBossArchetype> BuildArchetypes()
	{
		using namespace EnemyCatalog;
		const FVector NoWeapon(0.f);
		TArray<FBossArchetype> A;
		A.Add({ TEXT("Bone Colossus"), EBodyShape::Brute, 110.f, 220.f, FLinearColor(0.85f, 0.82f, 0.70f), FLinearColor(0.2f, 0.9f, 0.6f), 1.1f, 1.f, 240.f, true, true, FVector(2.4f, 0.3f, 0.3f), EElement::None,
			{ SweepA(0.9f, 1.f, 330.f), SlamA(1.3f, 1.3f, 380.f, 12), SummonA(1.f, 3) }, { Skeleton, SkeletonArcher } });
		A.Add({ TEXT("Rotting Abomination"), EBodyShape::Brute, 130.f, 200.f, FLinearColor(0.38f, 0.45f, 0.30f), FLinearColor(0.6f, 0.2f, 0.2f), 1.05f, 0.8f, 200.f, true, false, NoWeapon, EElement::Poison,
			{ MeleeA(1.f, 1.2f, 300.f, 70.f), SlamA(1.4f, 1.4f, 400.f), NovaA(1.1f, 0.7f, 14), SummonA(1.f, 3) }, { Zombie, BogCorpse } });
		A.Add({ TEXT("Slime Monarch"), EBodyShape::Blob, 140.f, 150.f, FLinearColor(0.30f, 0.80f, 0.40f), FLinearColor(1.f, 0.85f, 0.2f), 1.2f, 1.f, 260.f, false, false, NoWeapon, EElement::None,
			{ LeapA(1.f, 1.3f, 380.f, 10), NovaA(1.f, 0.7f, 16), SummonA(0.9f, 4), MeleeA(0.8f, 1.f, 300.f, 80.f) }, { Slimeling, Slime } });
		A.Add({ TEXT("Broodmother"), EBodyShape::Beast, 130.f, 120.f, FLinearColor(0.15f, 0.12f, 0.12f), FLinearColor(0.9f, 0.1f, 0.1f), 0.9f, 0.9f, 330.f, false, false, NoWeapon, EElement::Poison,
			{ ChargeA(0.8f, 1.2f, 1.1f, 1700.f), VolleyA(0.9f, 0.8f, 5, 14.f), SummonA(1.f, 3), MeleeA(0.6f, 1.f, 260.f) }, { Spider } });
		A.Add({ TEXT("Rat King"), EBodyShape::Beast, 100.f, 110.f, FLinearColor(0.40f, 0.30f, 0.22f), FLinearColor(1.f, 0.85f, 0.2f), 0.9f, 0.9f, 380.f, false, false, NoWeapon, EElement::None,
			{ ChargeA(0.7f, 1.f, 1.f, 1800.f), SummonA(0.9f, 5), BarrageA(0.7f, 0.6f, 8, 1.6f), MeleeA(0.5f, 1.f, 220.f) }, { GiantRat } });
		A.Add({ TEXT("Goblin Warchief"), EBodyShape::Humanoid, 80.f, 160.f, FLinearColor(0.35f, 0.55f, 0.20f), FLinearColor(0.6f, 0.15f, 0.1f), 0.95f, 1.05f, 320.f, false, true, FVector(1.8f, 0.15f, 0.4f), EElement::None,
			{ MeleeA(0.6f, 1.1f, 260.f, 70.f), ChargeA(0.8f, 1.3f, 0.9f, 1600.f), SummonA(1.f, 4), W(SweepA(0.9f, 1.f, 300.f), 0.6f) }, { Goblin } });
		A.Add({ TEXT("High Cultist"), EBodyShape::Humanoid, 60.f, 150.f, FLinearColor(0.40f, 0.06f, 0.10f), FLinearColor(0.95f, 0.8f, 0.3f), 0.85f, 1.f, 280.f, false, false, NoWeapon, EElement::Fire,
			{ VolleyA(0.8f, 0.9f, 7, 10.f), SpiralA(1.f, 0.6f, 3.f), BlinkA(0.5f), NovaA(1.f, 0.8f, 16), SummonA(1.f, 2) }, { Cultist } });
		A.Add({ TEXT("Stone Titan"), EBodyShape::Brute, 130.f, 230.f, FLinearColor(0.45f, 0.43f, 0.40f), FLinearColor(0.3f, 0.8f, 1.f), 1.4f, 1.1f, 200.f, false, false, NoWeapon, EElement::None,
			{ SlamA(1.4f, 1.5f, 420.f, 14), LeapA(1.1f, 1.3f, 400.f), MeleeA(1.f, 1.2f, 320.f, 70.f), NovaA(1.2f, 0.8f, 12) }, {} });
		A.Add({ TEXT("Wailing Spectre"), EBodyShape::Wisp, 80.f, 180.f, FLinearColor(0.70f, 0.75f, 0.85f), FLinearColor(0.2f, 0.25f, 0.45f), 0.85f, 1.f, 320.f, true, false, NoWeapon, EElement::Shadow,
			{ BlinkA(0.4f), SpiralA(0.9f, 0.7f, 3.f), BarrageA(0.7f, 0.7f, 10, 2.f), MeleeA(0.6f, 1.f, 240.f) }, { Wraith } });
		A.Add({ TEXT("Ember Fiend"), EBodyShape::Flyer, 90.f, 170.f, FLinearColor(0.85f, 0.30f, 0.08f), FLinearColor(0.2f, 0.05f, 0.02f), 0.95f, 1.f, 340.f, false, false, NoWeapon, EElement::Fire,
			{ BarrageA(0.7f, 0.7f, 10, 1.8f), NovaA(1.f, 0.8f, 18), LeapA(1.f, 1.2f, 350.f, 8), SummonA(1.f, 3) }, { Imp } });
		A.Add({ TEXT("Fungal Behemoth"), EBodyShape::Brute, 130.f, 200.f, FLinearColor(0.75f, 0.25f, 0.20f), FLinearColor(0.95f, 0.9f, 0.8f), 1.f, 0.8f, 210.f, false, false, NoWeapon, EElement::Poison,
			{ NovaA(1.f, 0.8f, 16, 550.f), SlamA(1.3f, 1.3f, 380.f), SummonA(1.f, 3), MeleeA(0.9f, 1.1f, 300.f) }, { Mushroom, Slime } });
		A.Add({ TEXT("Grave Knight"), EBodyShape::Humanoid, 75.f, 170.f, FLinearColor(0.25f, 0.27f, 0.30f), FLinearColor(0.3f, 0.9f, 0.7f), 1.1f, 1.1f, 330.f, true, true, FVector(2.6f, 0.1f, 0.3f), EElement::None,
			{ MeleeA(0.6f, 1.1f, 280.f, 60.f), W(MeleeA(1.f, 1.7f, 300.f, 50.f), 0.6f), ChargeA(0.8f, 1.3f, 1.f, 1700.f), SweepA(0.9f, 1.1f, 320.f) }, { Skeleton } });
		A.Add({ TEXT("Mire Serpent"), EBodyShape::Beast, 110.f, 120.f, FLinearColor(0.15f, 0.40f, 0.38f), FLinearColor(0.9f, 0.85f, 0.3f), 1.f, 1.f, 360.f, false, false, NoWeapon, EElement::Poison,
			{ ChargeA(0.7f, 1.2f, 1.2f, 1900.f), SpiralA(1.f, 0.6f, 2.5f), VolleyA(0.8f, 0.8f, 5, 16.f), MeleeA(0.6f, 1.f, 260.f) }, {} });
		A.Add({ TEXT("Crystal Sentinel"), EBodyShape::Brute, 110.f, 210.f, FLinearColor(0.55f, 0.35f, 0.85f), FLinearColor(0.9f, 0.95f, 1.f), 1.15f, 1.f, 220.f, false, false, NoWeapon, EElement::Lightning,
			{ BarrageA(0.8f, 0.7f, 12, 2.f), NovaA(1.f, 0.8f, 20), SlamA(1.3f, 1.3f, 380.f, 10) }, {} });
		A.Add({ TEXT("Pestilent Herald"), EBodyShape::Humanoid, 70.f, 160.f, FLinearColor(0.50f, 0.55f, 0.25f), FLinearColor(0.2f, 0.2f, 0.15f), 0.95f, 1.f, 300.f, false, false, NoWeapon, EElement::Poison,
			{ VolleyA(0.8f, 0.8f, 5, 14.f), SummonA(1.f, 5), BlinkA(0.5f), NovaA(1.f, 0.7f, 12) }, { CaveBat } });
		A.Add({ TEXT("Iron Juggernaut"), EBodyShape::Brute, 120.f, 210.f, FLinearColor(0.38f, 0.38f, 0.42f), FLinearColor(1.f, 0.5f, 0.1f), 1.25f, 1.05f, 230.f, false, false, NoWeapon, EElement::None,
			{ ChargeA(0.8f, 1.4f, 1.3f, 1800.f), SlamA(1.3f, 1.4f, 400.f), SweepA(1.f, 1.2f, 340.f) }, {} });
		A.Add({ TEXT("Bat Matriarch"), EBodyShape::Flyer, 90.f, 170.f, FLinearColor(0.25f, 0.15f, 0.30f), FLinearColor(0.9f, 0.1f, 0.2f), 0.9f, 0.95f, 380.f, false, false, NoWeapon, EElement::Blood,
			{ BarrageA(0.6f, 0.6f, 10, 1.6f), SummonA(0.8f, 5), BlinkA(0.4f), MeleeA(0.5f, 1.f, 230.f) }, { CaveBat } });
		A.Add({ TEXT("Hollow Monk"), EBodyShape::Humanoid, 60.f, 150.f, FLinearColor(0.85f, 0.55f, 0.15f), FLinearColor(0.3f, 0.15f, 0.05f), 0.9f, 1.f, 380.f, false, false, NoWeapon, EElement::None,
			{ MeleeA(0.45f, 0.9f, 230.f, 60.f), BlinkA(0.4f), NovaA(0.9f, 0.8f, 14), ChargeA(0.6f, 1.f, 0.8f, 1900.f) }, {} });
		A.Add({ TEXT("Gorehound"), EBodyShape::Beast, 100.f, 110.f, FLinearColor(0.55f, 0.12f, 0.10f), FLinearColor(0.95f, 0.9f, 0.8f), 0.95f, 1.1f, 420.f, false, false, NoWeapon, EElement::Blood,
			{ ChargeA(0.6f, 1.2f, 1.f, 2000.f), MeleeA(0.45f, 1.f, 230.f), LeapA(0.8f, 1.2f, 330.f) }, {} });
		A.Add({ TEXT("Lich Scholar"), EBodyShape::Humanoid, 65.f, 160.f, FLinearColor(0.75f, 0.78f, 0.70f), FLinearColor(0.2f, 0.8f, 0.8f), 0.9f, 1.f, 280.f, true, false, NoWeapon, EElement::Ice,
			{ SpiralA(1.f, 0.6f, 3.5f), SummonA(1.f, 4), VolleyA(0.8f, 0.8f, 6, 12.f), BlinkA(0.6f) }, { Skeleton, Wraith } });
		A.Add({ TEXT("Furnace Golem"), EBodyShape::Brute, 120.f, 210.f, FLinearColor(0.30f, 0.28f, 0.27f), FLinearColor(1.f, 0.45f, 0.05f), 1.3f, 1.1f, 210.f, false, false, NoWeapon, EElement::Fire,
			{ SlamA(1.3f, 1.4f, 400.f, 16), NovaA(1.f, 0.8f, 14), BarrageA(0.9f, 0.6f, 8, 1.6f) }, {} });
		A.Add({ TEXT("Twin-Headed Ogre"), EBodyShape::Brute, 120.f, 200.f, FLinearColor(0.65f, 0.55f, 0.40f), FLinearColor(0.35f, 0.2f, 0.1f), 1.25f, 1.15f, 250.f, false, true, FVector(2.2f, 0.35f, 0.35f), EElement::None,
			{ SweepA(0.9f, 1.2f, 340.f), SlamA(1.4f, 1.6f, 400.f), ChargeA(0.9f, 1.2f, 1.f, 1500.f), MeleeA(0.7f, 1.1f, 300.f) }, { Goblin } });
		A.Add({ TEXT("Dusk Moth Queen"), EBodyShape::Flyer, 100.f, 170.f, FLinearColor(0.45f, 0.40f, 0.55f), FLinearColor(0.95f, 0.85f, 0.5f), 0.9f, 1.f, 340.f, false, false, NoWeapon, EElement::Shadow,
			{ SpiralA(0.9f, 0.6f, 3.f), VolleyA(0.8f, 0.7f, 9, 10.f), BlinkA(0.4f), SummonA(1.f, 4) }, { CaveBat } });
		A.Add({ TEXT("Ooze Tyrant"), EBodyShape::Blob, 150.f, 150.f, FLinearColor(0.50f, 0.20f, 0.60f), FLinearColor(0.95f, 0.9f, 0.3f), 1.25f, 0.95f, 240.f, false, false, NoWeapon, EElement::None,
			{ LeapA(1.1f, 1.4f, 420.f, 14), SummonA(0.9f, 4), NovaA(1.f, 0.8f, 18), MeleeA(0.8f, 1.1f, 300.f, 80.f) }, { Slime, Slimeling } });
		A.Add({ TEXT("Headsman"), EBodyShape::Humanoid, 80.f, 170.f, FLinearColor(0.12f, 0.10f, 0.10f), FLinearColor(0.7f, 0.1f, 0.1f), 0.9f, 1.f, 300.f, false, true, FVector(2.4f, 0.2f, 0.5f), EElement::Blood,
			{ MeleeA(0.9f, 1.6f, 300.f, 50.f), SweepA(1.1f, 1.3f, 340.f), LeapA(1.f, 1.4f, 360.f), ChargeA(0.8f, 1.1f, 0.9f, 1600.f) }, {} });
		return A;
	}

	TArray<FBossVariant> BuildVariants()
	{
		return {
			{ TEXT("the Smouldering"),  EElement::Fire,      1.0f,  0.9f, 1.0f,  1.0f,  1.0f, 1.0f, FLinearColor(1.f, 0.4f, 0.1f) },
			{ TEXT("the Frostbound"),   EElement::Ice,       1.1f,  1.0f, 0.9f,  1.0f,  1.0f, 1.0f, FLinearColor(0.6f, 0.85f, 1.f) },
			{ TEXT("the Stormcalled"),  EElement::Lightning, 0.95f, 1.0f, 1.2f,  0.9f,  1.0f, 1.0f, FLinearColor(0.8f, 0.75f, 1.f) },
			{ TEXT("the Venomous"),     EElement::Poison,    0.9f,  1.0f, 1.0f,  1.0f,  1.0f, 1.0f, FLinearColor(0.4f, 0.9f, 0.2f) },
			{ TEXT("the Bloodsoaked"),  EElement::Blood,     1.0f,  0.95f, 1.05f, 1.0f,  1.0f, 1.0f, FLinearColor(0.7f, 0.05f, 0.05f) },
			{ TEXT("the Gloomwreathed"),EElement::Shadow,    1.05f, 1.0f, 1.0f,  1.0f,  1.0f, 1.0f, FLinearColor(0.25f, 0.1f, 0.4f) },
			{ TEXT("the Ancient"),      EElement::None,      1.3f,  1.0f, 0.85f, 1.1f,  1.2f, 1.3f, FLinearColor(0.6f, 0.55f, 0.45f) },
			{ TEXT("the Frenzied"),     EElement::None,      0.85f, 1.0f, 1.25f, 0.75f, 0.9f, 1.0f, FLinearColor(1.f, 0.2f, 0.2f) },
			{ TEXT("the Gilded"),       EElement::None,      1.0f,  1.0f, 1.0f,  1.0f,  1.0f, 2.5f, FLinearColor(1.f, 0.8f, 0.2f) },
			{ TEXT("the Unyielding"),   EElement::None,      1.2f,  1.0f, 0.95f, 1.0f,  2.0f, 1.2f, FLinearColor(0.5f, 0.5f, 0.6f) },
		};
	}

	FString BossProperName(int32 Archetype, int32 Variant)
	{
		static const TCHAR* const First[25] =
		{
			TEXT("Vor"), TEXT("Gral"), TEXT("Mor"), TEXT("Skel"), TEXT("Ul"), TEXT("Thra"), TEXT("Bel"), TEXT("Kas"), TEXT("Dru"), TEXT("Oth"),
			TEXT("Zan"), TEXT("Ner"), TEXT("Hag"), TEXT("Ib"), TEXT("Quel"), TEXT("Rath"), TEXT("Sul"), TEXT("Tor"), TEXT("Yev"), TEXT("Fen"),
			TEXT("Grim"), TEXT("Ash"), TEXT("Cor"), TEXT("Del"), TEXT("Esk")
		};
		static const TCHAR* const Second[10] =
		{
			TEXT("rak"), TEXT("oth"), TEXT("gul"), TEXT("ma"), TEXT("ven"), TEXT("dris"), TEXT("ok"), TEXT("eth"), TEXT("um"), TEXT("ira")
		};
		// (archetype + 3*variant) mod 25 is a bijection for each variant, so all 250 names are unique.
		return FString(First[(Archetype + 3 * Variant) % 25]) + Second[Variant];
	}

	TArray<FEnemyDef> BuildBosses()
	{
		const TArray<FBossArchetype> Archetypes = BuildArchetypes();
		const TArray<FBossVariant> Variants = BuildVariants();
		TArray<FEnemyDef> Bosses;
		Bosses.Reserve(Archetypes.Num() * Variants.Num());

		for (int32 a = 0; a < Archetypes.Num(); ++a)
		{
			const FBossArchetype& Arch = Archetypes[a];
			for (int32 v = 0; v < Variants.Num(); ++v)
			{
				const FBossVariant& Var = Variants[v];
				FEnemyDef D;
				D.BossId = a * Variants.Num() + v;
				D.Name = BossProperName(a, v) + TEXT(" ") + Var.Epithet;
				D.Title = Arch.Name;
				D.Shape = Arch.Shape;
				D.Behavior = EEnemyBehavior::Boss;
				D.Radius = Arch.Radius;
				D.HalfHeight = Arch.HalfHeight;
				D.Color = Dungeon::Opaque(FMath::Lerp(Arch.Color, Var.Tint, 0.3f));
				D.Accent = Arch.Accent;
				D.Health = 900.f * Arch.HealthMult * Var.Health;
				D.Damage = 20.f * Arch.DamageMult * Var.Damage;
				D.Speed = Arch.Speed * Var.Speed;
				D.StaggerThreshold = 160.f * Var.Stagger;
				D.bUndead = Arch.bUndead;
				D.bHasWeapon = Arch.bWeapon;
				D.WeaponScale = Arch.WeaponScale;
				D.GoldMult = Var.Gold;
				D.SummonPool = Arch.Summons;

				const EElement Element = Var.Element != EElement::None ? Var.Element : Arch.DefaultElement;
				for (FEnemyAttack Attack : Arch.Kit)
				{
					if (Attack.Kind == EAttackKind::Summon && Arch.Summons.Num() == 0)
					{
						continue;
					}
					if (Attack.Element == EElement::None)
					{
						Attack.Element = Element;
					}
					Attack.Windup *= Var.Windup;
					Attack.Recover *= Var.Windup;
					D.Attacks.Add(Attack);
				}
				Bosses.Add(D);
			}
		}
		return Bosses;
	}
}

namespace EnemyCatalog
{
	const TArray<FEnemyDef>& Regulars()
	{
		static const TArray<FEnemyDef> List = BuildRegulars();
		return List;
	}

	const FEnemyDef& Regular(int32 Id)
	{
		const TArray<FEnemyDef>& List = Regulars();
		return List[FMath::Clamp(Id, 0, List.Num() - 1)];
	}

	float ThemeWeight(int32 Theme, int32 Floor)
	{
		const TArray<FDungeonTheme>& All = Themes();
		if (!All.IsValidIndex(Theme) || Floor < All[Theme].MinFloor)
		{
			return 0.f;
		}
		if (All[Theme].MinFloor <= 1)
		{
			return 1.f;
		}
		return FMath::Min(DeepMaxWeight, 1.f + static_cast<float>(Floor - All[Theme].MinFloor) / DeepRamp);
	}

	int32 DebutTheme(int32 Floor)
	{
		const TArray<FDungeonTheme>& All = Themes();
		for (int32 t = 0; t < All.Num(); ++t)
		{
			if (All[t].MinFloor > 1 && All[t].MinFloor == Floor)
			{
				return t;
			}
		}
		return INDEX_NONE;
	}

	int32 PickTheme(int32 Floor, int32 Avoid, float U)
	{
		const int32 Debut = DebutTheme(Floor);
		if (Debut != INDEX_NONE && Debut != Avoid)
		{
			return Debut;
		}
		const int32 Num = Themes().Num();
		float Total = 0.f;
		for (int32 t = 0; t < Num; ++t)
		{
			Total += t == Avoid ? 0.f : ThemeWeight(t, Floor);
		}
		if (Total <= 0.f)
		{
			return FMath::Clamp(Avoid, 0, Num - 1);   // only last floor's theme is open (never happens with ten)
		}
		float Roll = FMath::Clamp(U, 0.f, 0.99999f) * Total;
		int32 Last = 0;
		for (int32 t = 0; t < Num; ++t)
		{
			const float W = t == Avoid ? 0.f : ThemeWeight(t, Floor);
			if (W <= 0.f)
			{
				continue;
			}
			Last = t;
			if (Roll < W)
			{
				return t;
			}
			Roll -= W;
		}
		return Last;
	}

	const TArray<FDungeonTheme>& Themes()
	{
		static const TArray<FDungeonTheme> List = BuildThemes();
		return List;
	}

	static const TArray<FEnemyDef>& BossList()
	{
		static const TArray<FEnemyDef> List = BuildBosses();
		return List;
	}

	int32 NumBosses()
	{
		return BossList().Num();
	}

	const FEnemyDef& Boss(int32 Id)
	{
		const TArray<FEnemyDef>& List = BossList();
		return List[FMath::Clamp(Id, 0, List.Num() - 1)];
	}

	int32 BossVariant(int32 Id)
	{
		static const int32 NumVariants = BuildVariants().Num();
		return FMath::Clamp(Id, 0, NumBosses() - 1) % NumVariants;
	}

	FLinearColor BossTint(int32 Id)
	{
		static const TArray<FBossVariant> Variants = BuildVariants();
		return Variants[BossVariant(Id)].Tint;
	}
}
