#pragma once

#include "CoreMinimal.h"
#include "DelveSounds.generated.h"

/** Every sound effect in the game. All of them are synthesised by DelveSounds.cpp. */
UENUM()
enum class ESfx : uint8
{
	// Interface
	UiMove, UiConfirm, UiBack, UiError, UiOpen, UiClose, Coin, Equip, Unequip, ItemDrop, Anvil,
	// Adventurer
	Footstep, Swing, SwingHeavy, HitFlesh, HitBone, HitMetal, Block, Parry, GuardBreak, Roll, Jump, Land,
	PlayerHurt, PlayerDeath, Drink,
	// Monsters
	Groan, Rattle, Squelch, Growl, Screech, Hiss, Rumble, Roar, Chant, EnemyDeath, Windup,
	ProjectileFire, ProjectileHit, Explosion, Summon,
	// World
	GateOpen, GateSlam, GateUnlock, KeyPickup, GoldPickup, GearPickup, DraughtPickup,
	ChestOpen, ChestSealed, MimicReveal, WallCrumble, PotShatter, CrateBreak, Dig, CacheFound,
	LeverClick, StoneGrind, RuneTone, RuneFail, TrialStart, TrialTick, TrialSuccess, TrialFail,
	ShrineBless, Portal, Stairs, RoomClear, BossDefeated, SecretFound,
	// Wind-ups (one per kind of attack) and the glint of a drawn bow
	WindupSwing, WindupSlam, WindupDraw, WindupCast, WindupCharge, WindupLeap, Glint,
	// Footsteps on other ground
	FootstepGravel, FootstepSoft, FootstepWet, FootstepHollow,
	// Element reactions
	ComboSteam, ComboFreeze, ComboShatter, ComboConduct, ComboFlare, ComboDouse,
	// Weapons: a whoosh and an impact for each kind of weapon and move
	SwingBlade, SwingBladeHeavy, SwingAxe, SwingBlunt, SwingBluntHeavy, SwingThrust, SwingSpin, SwingRush, ImpactSlam, HitBlade, HitBlunt, HitPierce,
	// Music stings
	MusicAlarm,
	// Doors: an old wooden door creaking open on its hinges, and slammed shut
	DoorCreak, DoorSlam,
	Num UMETA(Hidden)
};

/** Background loops. */
UENUM()
enum class EMusic : uint8
{
	None, Town, Dungeon, Boss,
	// Layers that play in step over the dungeon (and boss) music and fade with the fight (see UDelveAudio)
	DungeonTension, DungeonCombat, DungeonDanger, BossDanger,
	Num UMETA(Hidden)
};

UENUM()
enum class EAmbience : uint8
{
	None, Shore, Cave,
	// One for each floor theme
	Crypt, Fungal, Warrens, Forge, Frost, Flooded, Ossuary, Crystal, Sanctum, Overgrown,
	// The deep themes
	Engine, Gloam, Court, Heartstone, Unmade,
	// Places in town, heard as you come near them (see UDelveAudio::SetSpots)
	TownForge, TownInn, TownDock,
	Num UMETA(Hidden)
};

namespace DelveSounds
{
	/** How many takes each effect has (played at random so repeats don't sound identical). */
	int32 NumVariants(ESfx Sfx);
	/** Renders one take of an effect as 22,050 Hz mono 16-bit PCM. */
	TArray<int16> Render(ESfx Sfx, int32 Variant);
	/** Renders a seamless loop. */
	TArray<int16> RenderMusic(EMusic Track);
	TArray<int16> RenderAmbience(EAmbience Ambience);
	/** The background sound of a floor theme (in the order of EnemyCatalog::Themes). */
	EAmbience AmbienceForTheme(int32 ThemeIndex);
	/** The usual footstep on a theme's floors (wet in the flooded ruins, soft on moss and roots). */
	ESfx FootstepForTheme(int32 ThemeIndex);
	const TCHAR* Name(ESfx Sfx);
}
