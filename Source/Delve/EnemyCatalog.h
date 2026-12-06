#pragma once

#include "CoreMinimal.h"
#include "DungeonTypes.h"
#include "DelveNatives.h"

/** How an enemy positions itself between attacks. */
enum class EEnemyBehavior : uint8
{
	Melee,     // walks straight at you
	Ranged,    // keeps its distance and circles
	Erratic,   // fast and weaving (bats, imps)
	Hopper,    // bounces towards you (slimes)
	Boss       // closes in, mixes melee and ranged
};

/** The building blocks every enemy and boss attack is made from. */
enum class EAttackKind : uint8
{
	Melee,     // frontal cone strike
	Sweep,     // hits all around
	Slam,      // all-around hit, optional ring of projectiles
	Shot,      // aimed projectile(s)
	Volley,    // fan of projectiles
	Nova,      // ring of projectiles
	Charge,    // rush in a straight line
	Leap,      // jump onto the player, slam on landing
	Blink,     // teleport behind the player
	Summon,    // call minions
	Barrage,   // rapid stream of aimed shots
	Spiral     // rotating stream of shots
};

/** What the enemy is built out of visually. */
enum class EBodyShape : uint8
{
	Humanoid,
	Blob,
	Beast,
	Flyer,
	Brute,
	Wisp
};

struct FEnemyAttack
{
	EAttackKind Kind = EAttackKind::Melee;
	float Windup = 0.6f;
	float Recover = 0.7f;
	float MinRange = 0.f;      // surface distance to the player needed to choose this attack
	float MaxRange = 120.f;
	float HitRange = 140.f;    // melee reach or area radius
	float HalfAngle = 60.f;
	float DamageMult = 1.f;
	int32 Count = 1;           // projectiles / summons / ring size
	float Speed = 1100.f;      // projectile or charge speed
	float Spread = 12.f;
	float Duration = 0.f;      // for channelled attacks
	float Weight = 1.f;
	EElement Element = EElement::None;
};

struct FEnemyDef
{
	FString Name;
	FString Title;              // bosses: archetype, e.g. "Bone Colossus"
	EBodyShape Shape = EBodyShape::Humanoid;
	EEnemyBehavior Behavior = EEnemyBehavior::Melee;
	float Radius = 40.f;
	float HalfHeight = 88.f;
	FLinearColor Color = FLinearColor(0.5f, 0.5f, 0.5f);
	FLinearColor Accent = FLinearColor(0.2f, 0.2f, 0.2f);
	float Health = 40.f;        // at enemy power 1
	float Damage = 10.f;        // per hit at enemy power 1, scaled by attack DamageMult
	float Speed = 350.f;
	float StaggerThreshold = 20.f;
	bool bUndead = false;
	bool bHasWeapon = false;
	FVector WeaponScale = FVector(0.6f, 0.08f, 0.12f);
	int32 SplitInto = INDEX_NONE;   // regular enemy id spawned on death (slimes)
	int32 SplitCount = 0;
	float GoldMult = 1.f;
	int32 BonusLoot = 0;            // items dropped in a hoard on death (mimics)
	bool bHeavy = false;            // kept off the earliest floors
	bool bWet = false;              // always soaked (bog corpses; slimes are wet by nature too)
	ENativeAbility Native = ENativeAbility::None;   // a floor's own monster: its special rule (see DelveNatives)
	TArray<FEnemyAttack> Attacks;
	TArray<int32> SummonPool;       // regular enemy ids
	int32 BossId = INDEX_NONE;
};

/** A dungeon floor's look and inhabitants. Picked at random each floor. */
struct FDungeonTheme
{
	FString Name;
	FLinearColor Floor;
	FLinearColor Wall;
	FLinearColor Ceiling;
	/** What the walls, floor and ceiling are made of (dressed masonry, flagstones, rough rock, earth). */
	DelveSurfaces::ESurface WallSurface = DelveSurfaces::ESurface::Brick;
	DelveSurfaces::ESurface FloorSurface = DelveSurfaces::ESurface::Stone;
	DelveSurfaces::ESurface CeilingSurface = DelveSurfaces::ESurface::Stone;
	FLinearColor Torch;
	FLinearColor Fill;
	/** The shallowest floor this theme can turn up on (the deep themes wait until their depth). */
	int32 MinFloor = 1;
	TArray<int32> Enemies;
	TArray<float> Weights;
};

namespace EnemyCatalog
{
	// Regular enemy ids.
	enum ERegular : int32
	{
		Zombie, Skeleton, SkeletonArcher, Slime, Slimeling, GiantRat, CaveBat, Spider,
		Goblin, Cultist, Golem, Wraith, Mushroom, Imp, BogCorpse, Mimic,
		// Native monsters: one floor each (Ember Forge, Frost Hollows, Crystal Grotto).
		Slagback, RimeLurker, PrismWarden,
		// The deep themes' natives (Engine Halls, the Gloam, Petrified Court, Heartstone Deep, Unmade Deep).
		ArcSentry, GloamStalker, Stonewatch, VeinLeech, Echo, NumRegular
	};

	const TArray<FEnemyDef>& Regulars();
	const FEnemyDef& Regular(int32 Id);

	const TArray<FDungeonTheme>& Themes();

	/**
	 * Deep themes: how likely a theme is on a floor, relative to the others. Zero above its MinFloor; the
	 * ten first themes are always 1; a deep theme starts at 1 on its first floor and grows by 1 every
	 * DeepRamp floors, up to DeepMaxWeight, so the deep themes come round more often the deeper you go.
	 */
	constexpr int32 DeepRamp = 50;
	constexpr float DeepMaxWeight = 3.f;
	float ThemeWeight(int32 Theme, int32 Floor);
	/** The theme whose first floor this is (it always shows there), or INDEX_NONE. */
	int32 DebutTheme(int32 Floor);
	/**
	 * The theme for a floor: its debut theme if it has one, otherwise a weighted pick (U in 0..1) among the
	 * themes open at that depth, never Avoid (last floor's theme) unless it's the only one.
	 */
	int32 PickTheme(int32 Floor, int32 Avoid, float U);

	/** 25 archetypes x 10 variants = 250 bosses. */
	int32 NumBosses();
	const FEnemyDef& Boss(int32 Id);
	/** Which of the 10 variants a boss is (0 the Smouldering ... 9 the Unyielding), and that variant's tint. */
	int32 BossVariant(int32 Id);
	FLinearColor BossTint(int32 Id);
}
