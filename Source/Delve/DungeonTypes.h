#pragma once

#include "CoreMinimal.h"
#include "DelveSurfaces.h"
#include "DungeonTypes.generated.h"

class UStaticMesh;
class UMeshComponent;
class UMaterialInstanceDynamic;

/** Where an item is worn. Rings can go in either ring slot. */
UENUM(BlueprintType)
enum class EGearSlot : uint8
{
	MainHand,
	OffHand,
	Head,
	Body,
	Legs,
	Feet,
	Hands,
	Ring1,
	Ring2,
	Neck,
	Wrist,
	Back
};

/** Every kind of equipment. All of them come in every tier and rating. */
UENUM(BlueprintType)
enum class EItemType : uint8
{
	None,
	// Weapons
	ShortSword,
	Longsword,
	TwoHandedSword,
	BattleAxe,
	Halberd,
	Mace,
	Warhammer,
	TwoHandedWarhammer,
	Trident,
	// Shields
	SmallShield,
	LargeShield,
	// Armour
	Helmet,
	PlateArmour,
	ChainArmour,
	PlateLegs,
	Boots,
	Gloves,
	// Accessories
	Ring,
	Necklace,
	Bracelet,
	Backpack
};

/** Rare magical properties (roughly 1 item in 100). */
UENUM(BlueprintType)
enum class EEnchant : uint8
{
	None,
	Fire,       // burns
	Ice,        // chills (slows, easier to stagger)
	Lightning,  // arcs to nearby foes
	Light,      // smites the undead
	Poison,     // stacking venom
	Vampiric,   // heals you for part of the damage
	Bloody      // opens a bleeding wound that drains health
};

/** Elements carried by enemy attacks. */
UENUM(BlueprintType)
enum class EElement : uint8
{
	None,
	Fire,
	Ice,
	Lightning,
	Poison,
	Blood,
	Shadow
};

UENUM(BlueprintType)
enum class ERoomType : uint8
{
	Start,
	Normal,
	Treasure,
	Shrine,
	Boss,
	Hidden,     // secret chamber behind a cracked or illusory wall
	Trader      // a wandering trader's camp (rare; see DelveTrade)
};

/** The secrets a floor can hide (four per floor, never announced). */
UENUM(BlueprintType)
enum class ESecretKind : uint8
{
	None,
	CrackedWall,     // heavy-attack a cracked wall section to reveal an alcove
	HiddenEntrance,  // this room's wall hides the way into a hidden chamber
	LeverTorch,      // one torch is a lever that opens a floor vault
	RunePlates,      // step on faint floor plates in the order they show you
	Mimic,           // a chest that bites back
	BuriedCache,     // dig up a cache marked by the faintest glint
	TrialPlinth      // optional timed wave for a reward chest
};

UENUM(BlueprintType)
enum class EPickupType : uint8
{
	Gear,
	Gold,
	Draught,
	Key,
	BenchPiece   // one of the Enchanter's Bench's eight tools (Amount: which)
};

/** Things you walk up to and press E on. */
UENUM(BlueprintType)
enum class EInteractKind : uint8
{
	Inn,
	Merchant,
	Blacksmith,
	Banker,
	DungeonGate,
	LootPile,
	Stairs,
	Portal,
	Shrine,
	Chest,
	LeverTorch,
	RunePlates,
	BuriedCache,
	TrialPlinth,
	Trader,
	Enchanter,      // the Enchanter's Bench in town
	FallenDelver    // a fallen adventurer's remains and kit (very rare; see DelveRemains)
};

/** Full-screen menus (town services and the inventory). */
UENUM(BlueprintType)
enum class EDelveMenu : uint8
{
	None,
	Inventory,
	Inn,
	Merchant,
	Blacksmith,
	Gate,
	Bank,
	Pause,
	Settings,
	Controls,
	RunSummary,     // shown when an expedition ends
	Trader,         // the wandering trader on a dungeon floor
	Enchanter       // the Enchanter's Bench in town
};

/** Shrine blessings, lasting until the end of the floor. */
UENUM(BlueprintType)
enum class EBlessing : uint8
{
	None,
	Might,      // +25% damage
	Vigor,      // regenerate health
	Swiftness,  // faster stamina regen and movement
	Bulwark     // +50% armour and block
};

/** Status effects that can afflict the player. */
UENUM(BlueprintType)
enum class EPlayerStatus : uint8
{
	Burning,
	Chilled,
	Shocked,
	Poisoned,
	Bleeding,
	Withered,
	Wet,       // soaked: fire won't catch, frost freezes, lightning conducts
	Frozen,    // frozen solid: can't act
	Count UMETA(Hidden)
};

/**
 * Magical properties found on jewellery (rings, necklaces, bracelets).
 * To add a new one: add an entry here, then describe it in Dungeon::PropertyInfo (DungeonTypes.cpp)
 * and give it an effect in Dungeon::ComputeStats - or, for something truly unique, check for it
 * wherever it should act (e.g. ADungeonCharacter::ApplyMeleeHits) with HasProperty().
 */
UENUM(BlueprintType)
enum class EItemProperty : uint8
{
	None,
	Damage,          // + flat damage
	AttackSpeed,     // + % swing speed
	MoveSpeed,       // + % movement speed
	HealthRegen,     // regenerate % of max health per second
	StaminaRegen,    // + % stamina regeneration
	MaxHealth,       // + flat max health
	MaxStamina,      // + flat max stamina
	ElementalDamage, // + % of weapon damage dealt as an element, with a chance to inflict it (rare)
	Luck             // chance for drops to come with 1-2 extra items
};

/** One rolled property. Value is derived from the item's level, the property type and the roll. */
USTRUCT(BlueprintType)
struct FItemProperty
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	EItemProperty Type = EItemProperty::None;

	/** For ElementalDamage: which element (Fire, Ice, Lightning, Light, Poison or Bloody). */
	UPROPERTY(SaveGame)
	EEnchant Element = EEnchant::None;

	/** 0-100: how good this roll was (80%-120% of the base value). */
	UPROPERTY(SaveGame)
	int32 Roll = 50;
};

/** One piece of equipment. Level encodes tier and rating: Level = Tier * 9 + (Rating - 1). */
USTRUCT(BlueprintType)
struct FItemData
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	EItemType Type = EItemType::None;

	UPROPERTY(SaveGame)
	int32 Level = 0;

	UPROPERTY(SaveGame)
	EEnchant Enchant = EEnchant::None;

	/** Magical properties (jewellery). */
	UPROPERTY(SaveGame)
	TArray<FItemProperty> Properties;

	/** How often the Enchanter's Bench has rerolled one of its properties (each reroll costs more). */
	UPROPERTY(SaveGame)
	int32 Rerolls = 0;

	/** Found on the current expedition and not yet brought home (lost on death). */
	UPROPERTY(Transient)
	bool bUnbanked = false;

	bool IsEmpty() const { return Type == EItemType::None; }
	bool IsMagical() const { return Enchant != EEnchant::None || Properties.Num() > 0; }
	/** Rare enough to glow on the ground: enchanted, or carrying an elemental property. */
	bool IsRare() const { return Enchant != EEnchant::None || HasProperty(EItemProperty::ElementalDamage); }
	bool HasProperty(EItemProperty Property) const
	{
		for (const FItemProperty& P : Properties)
		{
			if (P.Type == Property) return true;
		}
		return false;
	}
};

/** Bonus elemental damage from jewellery. */
struct FElementalBonus
{
	EEnchant Element = EEnchant::None;
	float Fraction = 0.f;     // of weapon damage
};

/** A line of text shown near the bottom of the screen. */
struct FDungeonMessage
{
	FString Text;
	FLinearColor Color = FLinearColor::White;
	float Time = 0.f;
};

/** Static facts about an item type. */
struct FItemTypeInfo
{
	const TCHAR* Name;
	EGearSlot Slot;
	bool bWeapon;
	bool bTwoHanded;
	bool bHide;         // soft goods: tier 1 is "Leather" (not "Wood") and the dragon tier is "Dragonhide" (not "Dragonbone")
	float DropWeight;
	float ValueMult;
};

/** How a weapon handles. Multipliers are relative to a longsword. */
struct FWeaponProfile
{
	float Damage = 1.f;
	float Speed = 1.f;      // >1 swings faster
	float Reach = 1.f;
	float Stamina = 1.f;
	float Stagger = 1.f;
	float Arc = 1.f;        // swing width
	float BlockMult = 0.4f; // blocking with the weapon itself (no shield)
	bool bTwoHanded = false;
	bool bThrust = false;   // stabs instead of slashing (halberd, trident)
	bool bBlunt = false;    // swings overhead and crushes (hammers, mace)
	const TCHAR* Handling = TEXT("");
};

/** Everything the equipped gear adds up to. */
struct FPlayerStats
{
	float MaxHealth = 70.f;
	float MaxStamina = 80.f;
	float Armor = 0.f;
	float Damage = 5.f;
	float Block = 0.f;
	float Speed = 420.f;
	float StaminaRegenMult = 1.f;
	float StaggerMult = 1.f;
	float ParryWindow = 0.22f;
	float BlockStaminaMult = 1.f;
	float BlockMoveMult = 0.5f;
	float ShieldFacingDot = 0.25f;  // how wide an angle the block covers
	int32 PackCapacity = 10;
	float AttackSpeedMult = 1.f;
	float HealthRegenFraction = 0.f;   // of max health per second
	float Luck = 0.f;                  // chance for 1-2 extra items per drop
	TArray<FElementalBonus> ElementalBonuses;
	bool bHasShield = false;
	EItemType WeaponType = EItemType::None;
	FWeaponProfile Weapon;
};

/** One piece of an item's 3D model, built from engine basic shapes. */
struct FItemPart
{
	const TCHAR* Mesh;
	FVector Location;
	FVector Scale;
	FRotator Rotation;
	bool bAccent;   // handles, grips, gems: not tinted by tier
};

namespace Dungeon
{
	// ---- World layout -------------------------------------------------------------------
	// Rooms take their shapes from the floor plan (DelveFloorPlan). X is north, Y is east.
	constexpr float WallThickness = 60.f;   // a shared wall: each room builds half
	constexpr float WallHeight = 520.f;     // ceiling height
	constexpr float DoorWidth = 420.f;
	constexpr float DoorHeight = 360.f;     // archway height

	/**
	 * Can a blow from one body reach another, by height? Each body is its feet's height and how tall it is;
	 * a blow reaches if the gap between them (one's feet above the other's head) is at most this. So a rat
	 * on the floor can't bite you up on a balcony, but an ogre's club still reaches over the edge.
	 */
	constexpr float ReachHeightGap = 60.f;
	/** Things on the floor within this height of your feet are on your level (to pick up or take). */
	constexpr float SameLevelHeight = 120.f;
	inline bool WithinReachHeight(float FeetA, float TallA, float FeetB, float TallB)
	{
		const float Gap = FMath::Max(FeetB - (FeetA + TallA), FeetA - (FeetB + TallB));
		return Gap <= ReachHeightGap;
	}

	/** The dungeon is built far away from the town island. */
	FVector DungeonOrigin();
	FVector TownSpawn();

	// ---- Items --------------------------------------------------------------------------
	constexpr int32 NumGearSlots = 12;
	constexpr int32 NumItemTypes = 22;  // including None
	constexpr int32 NumTiers = 14;
	constexpr int32 DragonTier = 10;   // Dragonbone / Dragonhide
	constexpr int32 RatingsPerTier = 9;
	/** The final tier never ends: its ratings keep counting up (9, 10, 11, ...). */
	constexpr int32 LastTierStart = (NumTiers - 1) * RatingsPerTier;
	constexpr int32 NumKeyColors = 8;
	constexpr float EnchantChance = 0.01f;
	/** Boss "next level" pieces and treasure-room upgrades can't go more than this far above the floor's expected item level. */
	constexpr int32 UpgradeCapAboveFloor = 2;

	/**
	 * Echo drops: on floors shallower than your deepest, the odd drop comes at your deepest floor's
	 * level instead, for a slot where you're behind. They're tuned so that by the time you get back
	 * down to your deepest floor, most of your gear has caught up to it. They look like any other item.
	 * Only floors at least EchoMinFloorGap above your deepest give them.
	 */
	constexpr float EchoTargetPerDescent = 10.f;   // echoes expected between floor 1 and your deepest
	constexpr float EchoMaxPerFloor = 4.f;         // so shallow players don't get them all at once
	constexpr int32 EchoMinFloorGap = 2;
	constexpr float EchoShareKills = 0.5f;         // where they come from
	constexpr float EchoShareChests = 0.2f;
	constexpr float EchoShareBoss = 0.3f;
	constexpr float EchoKillsPerFloor = 70.f;      // rough counts, to turn shares into per-drop chances
	constexpr float EchoChestsPerFloor = 2.5f;
	constexpr int32 BankCapacity = 120;

	const FItemTypeInfo& TypeInfo(EItemType Type);
	FWeaponProfile WeaponProfile(EItemType Type);
	FString SlotName(EGearSlot Slot);
	/** Can an item of this type be worn in this slot? */
	bool FitsSlot(EItemType Type, EGearSlot Slot);
	bool IsShield(EItemType Type);
	bool IsJewellery(EItemType Type);

	// ---- Item properties ----------------------------------------------------------------
	/** Human-readable line for one property on an item, e.g. "+6% attack speed". */
	FString PropertyText(const FItemProperty& Property, int32 Level);
	/** The numeric value of a property at an item level (percentages are fractions, e.g. 0.06). */
	float PropertyValue(const FItemProperty& Property, int32 Level);
	/** Item-name suffix for a property, e.g. "of Haste". */
	FString PropertySuffix(const FItemProperty& Property);
	/** Rolls 1-3 properties for a piece of jewellery (more likely at higher tiers). */
	void RollProperties(FItemData& Item);
	/** Rolls one line of a piece of jewellery afresh: any property the item's other lines don't have, with a new
	 *  value. The other lines are untouched. False (and nothing changes) if there is no such line. */
	bool RerollProperty(FItemData& Item, int32 Line);
	void GetItemParts(EItemType Type, TArray<FItemPart>& OutParts);

	int32 TierOf(int32 Level);
	int32 RatingOf(int32 Level);
	FString TierName(int32 Tier);
	/** Tier name as it applies to a specific item (Dragonhide boots, Dragonbone sword). */
	FString TierNameFor(int32 Tier, EItemType Type);
	FLinearColor TierColor(int32 Tier);

	/** Highlight colour for an item: its enchantment, its element, or violet for other jewellery. */
	FLinearColor ItemAccentColor(const FItemData& Item);
	FString EnchantName(EEnchant Enchant);
	FString EnchantSuffix(EEnchant Enchant);
	FLinearColor EnchantColor(EEnchant Enchant);
	FString EnchantDescription(EEnchant Enchant, bool bOnWeapon);
	/** Which enemy element an enchanted (non-weapon) item protects against. */
	EElement WardElement(EEnchant Enchant);

	FString ItemName(const FItemData& Item);
	FString ItemStatText(const FItemData& Item);
	/** The single number that matters most for comparing two items of a type. */
	float ItemPrimaryStat(const FItemData& Item);
	FString ItemPrimaryStatName(EItemType Type);
	/** A few letters for inventory grid cells, e.g. "Halb", "Helm". */
	FString ItemShortName(EItemType Type);

	// The equipment screen is laid out like a paper doll on a 3 x 5 grid.
	constexpr int32 EquipGridCols = 3;
	constexpr int32 EquipGridRows = 5;
	/** The gear slot shown in a cell of the equipment grid, or INDEX_NONE for a blank cell. */
	int32 EquipGridSlot(int32 Cell);
	/** Pack grid width. */
	constexpr int32 PackGridCols = 8;
	int32 ItemValue(const FItemData& Item);
	int32 TemperCost(const FItemData& Item);
	/** The blacksmith can only work metal you have seen: tempering is capped by your deepest floor. */
	int32 TemperCap(int32 DeepestFloor);
	FItemData MakeItem(EItemType Type, int32 Level, float InEnchantChance);
	/** A random item type (weighted) at the given level. */
	FItemData RollItem(int32 Level, float InEnchantChance);
	/** A random item that can be worn in the given slot. */
	FItemData RollItemForSlot(EGearSlot Slot, int32 Level, float InEnchantChance);

	/** Chance that one kill, chest or boss hoard gives an echo drop, for a player whose deepest floor is Deepest. */
	enum class EEchoSource : uint8 { Kill, Chest, Boss };
	float EchoChance(EEchoSource Source, int32 Deepest);

	/** An upgrade of an item at CurrentLevel by Bonus on Floor: never past the floor's level + UpgradeCapAboveFloor. */
	int32 CappedUpgradeLevel(int32 CurrentLevel, int32 Bonus, int32 Floor);

	/** Adds up everything worn into the numbers the character uses. */
	FPlayerStats ComputeStats(const TArray<FItemData>& Equipped);

	// ---- Stat curves --------------------------------------------------------------------
	/** Smooth exponential growth: every level is ~4.5% stronger, so ratings matter a little and tiers a lot. */
	float LevelPower(int32 Level);

	/** Valheim-like armour formula: flat reduction vs small hits, diminishing vs big ones. */
	float ApplyArmor(float Damage, float Armor);

	// ---- Difficulty ---------------------------------------------------------------------
	/** The item level the dungeon "expects" on a floor. */
	int32 FloorItemLevel(int32 Floor);
	/** The lowest level of the boss hoard's spare gear on a floor: the start of the nine levels holding the floor's
	 *  item level (a tier, or in the endless last tier the run of nine it has reached). */
	int32 SpareGearBase(int32 Floor);
	/** Enemy strength multiplier: matches gear growth, plus a slow extra ramp per floor. */
	float EnemyPower(int32 Floor, int32 Depth);

	// ---- Keys ---------------------------------------------------------------------------
	FString KeyName(int32 KeyIndex);
	FLinearColor KeyColor(int32 KeyIndex);
	/** The key's old iron, tinted its colour (for the key itself and its gate's emblem). */
	FLinearColor KeyIron(int32 KeyIndex);
	FLinearColor ElementColor(EElement Element);

	// ---- Assets -------------------------------------------------------------------------
	UStaticMesh* LoadMesh(const TCHAR* Path);
	/**
	 * Colours a mesh slot. Fixed colours share one material instance per colour (fewer objects, and
	 * meshes with the same material can be drawn together); pass bUnique for a material that will be
	 * recoloured later (hit flashes, pooled debris).
	 */
	UMaterialInstanceDynamic* ApplyColor(UMeshComponent* Component, const FLinearColor& Color, int32 MaterialSlot = 0, bool bUnique = false);
	/**
	 * As ApplyColor, with a named surface (stone, wood, metal...): the colour picks up that surface's grain,
	 * bumps and shine. World-aligned suits things that never move (walls, floors, furniture); moving models
	 * pass false, so the pattern stays on them. Falls back to the flat colour if the project has no
	 * Delve materials yet (Content/Python/init_unreal.py makes them when the editor opens).
	 */
	UMaterialInstanceDynamic* ApplySurface(UMeshComponent* Component, const FLinearColor& Color, DelveSurfaces::ESurface Surface,
		int32 MaterialSlot = 0, bool bUnique = false, bool bWorldAligned = true);
	FLinearColor Opaque(FLinearColor Color);

	inline constexpr const TCHAR* CubePath = TEXT("/Engine/BasicShapes/Cube.Cube");
	inline constexpr const TCHAR* SpherePath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	inline constexpr const TCHAR* CylinderPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	inline constexpr const TCHAR* ConePath = TEXT("/Engine/BasicShapes/Cone.Cone");
	inline constexpr const TCHAR* PlanePath = TEXT("/Engine/BasicShapes/Plane.Plane");
}
