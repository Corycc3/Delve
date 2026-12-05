#include "DungeonTypes.h"
#include "DelveMoves.h"
#include "DelveKeys.h"
#include "DelveSurfaces.h"
#include "Engine/StaticMesh.h"
#include "Components/MeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Texture2D.h"   // UTexture2D -> UTexture for the texture parameters

namespace Dungeon
{
	FVector DungeonOrigin() { return FVector(300000.0, 0.0, 0.0); }
	FVector TownSpawn()     { return FVector(-700.0, 0.0, 130.0); }

	// =================================================================================
	// Tiers

	static const TCHAR* const TierNames[NumTiers] =
	{
		TEXT("Wood"),            // shown as Leather on soft goods (armour, boots, gloves, backpacks...)
		TEXT("Stone"), TEXT("Bone"), TEXT("Iron"), TEXT("Steel"), TEXT("Silver"),
		TEXT("Crystalline"), TEXT("Obsidian"), TEXT("Mithril"), TEXT("Adamant"),
		TEXT("Dragon"),          // shown as Dragonhide or Dragonbone depending on the item
		TEXT("Volcanic"), TEXT("Meteoric"),
		TEXT("Ancient Metal")    // placeholder name for the final tier
	};

	static const FLinearColor TierColors[NumTiers] =
	{
		FLinearColor(0.45f, 0.30f, 0.16f), // Wood
		FLinearColor(0.50f, 0.50f, 0.50f), // Stone
		FLinearColor(0.85f, 0.82f, 0.70f), // Bone
		FLinearColor(0.42f, 0.40f, 0.38f), // Iron
		FLinearColor(0.70f, 0.72f, 0.76f), // Steel
		FLinearColor(0.88f, 0.90f, 0.95f), // Silver
		FLinearColor(0.60f, 0.90f, 0.95f), // Crystalline
		FLinearColor(0.10f, 0.08f, 0.14f), // Obsidian
		FLinearColor(0.55f, 0.75f, 0.95f), // Mithril
		FLinearColor(0.20f, 0.55f, 0.35f), // Adamant
		FLinearColor(0.70f, 0.15f, 0.12f), // Dragon
		FLinearColor(0.85f, 0.30f, 0.08f), // Volcanic
		FLinearColor(0.35f, 0.25f, 0.55f), // Meteoric
		FLinearColor(0.80f, 0.70f, 0.40f)  // Ancient Metal
	};

	int32 TierOf(int32 Level)   { return FMath::Clamp(Level / RatingsPerTier, 0, NumTiers - 1); }
	int32 RatingOf(int32 Level)
	{
		const int32 L = FMath::Max(Level, 0);
		// Every tier runs 1-9, except the last, which just keeps counting: 9, 10, 11, 12...
		return L >= LastTierStart ? L - LastTierStart + 1 : (L % RatingsPerTier) + 1;
	}

	FString TierName(int32 Tier)
	{
		const int32 T = FMath::Clamp(Tier, 0, NumTiers - 1);
		return T == DragonTier ? FString(TEXT("Dragonbone")) : FString(TierNames[T]);
	}

	FString TierNameFor(int32 Tier, EItemType Type)
	{
		const int32 T = FMath::Clamp(Tier, 0, NumTiers - 1);
		if (T == DragonTier)
		{
			return TypeInfo(Type).bHide ? FString(TEXT("Dragonhide")) : FString(TEXT("Dragonbone"));
		}
		if (T == 0 && TypeInfo(Type).bHide)
		{
			return TEXT("Leather");
		}
		return TierNames[T];
	}

	FLinearColor TierColor(int32 Tier) { return TierColors[FMath::Clamp(Tier, 0, NumTiers - 1)]; }

	// =================================================================================
	// Item types

	static const FItemTypeInfo TypeTable[NumItemTypes] =
	{
		//  Name                    Slot                 Weapon 2H     Hide   Drop  Value
		{ TEXT("Nothing"),            EGearSlot::MainHand, false, false, false, 0.0f, 0.0f },
		{ TEXT("Short Sword"),        EGearSlot::MainHand, true,  false, false, 1.0f, 0.9f },
		{ TEXT("Longsword"),          EGearSlot::MainHand, true,  false, false, 1.0f, 1.0f },
		{ TEXT("Two-Handed Sword"),   EGearSlot::MainHand, true,  true,  false, 1.0f, 1.3f },
		{ TEXT("Battle Axe"),         EGearSlot::MainHand, true,  true,  false, 1.0f, 1.25f },
		{ TEXT("Halberd"),            EGearSlot::MainHand, true,  true,  false, 1.0f, 1.25f },
		{ TEXT("Mace"),               EGearSlot::MainHand, true,  false, false, 1.0f, 0.95f },
		{ TEXT("Warhammer"),          EGearSlot::MainHand, true,  false, false, 1.0f, 1.05f },
		{ TEXT("Two-Handed Warhammer"),EGearSlot::MainHand, true, true,  false, 1.0f, 1.35f },
		{ TEXT("Trident"),            EGearSlot::MainHand, true,  false, false, 1.0f, 1.1f },
		{ TEXT("Small Shield"),       EGearSlot::OffHand,  false, false, false, 1.2f, 0.9f },
		{ TEXT("Large Shield"),       EGearSlot::OffHand,  false, false, false, 1.2f, 1.2f },
		{ TEXT("Helmet"),             EGearSlot::Head,     false, false, true,  1.5f, 1.0f },
		{ TEXT("Plate Armour"),       EGearSlot::Body,     false, false, true,  1.2f, 1.5f },
		{ TEXT("Chain Armour"),       EGearSlot::Body,     false, false, true,  1.2f, 1.3f },
		{ TEXT("Plate Legs"),         EGearSlot::Legs,     false, false, true,  1.3f, 1.2f },
		{ TEXT("Boots"),              EGearSlot::Feet,     false, false, true,  1.3f, 0.8f },
		{ TEXT("Gloves"),             EGearSlot::Hands,    false, false, true,  1.3f, 0.8f },
		{ TEXT("Ring"),               EGearSlot::Ring1,    false, false, false, 1.2f, 1.4f },
		{ TEXT("Necklace"),           EGearSlot::Neck,     false, false, false, 0.8f, 1.5f },
		{ TEXT("Bracelet"),           EGearSlot::Wrist,    false, false, false, 0.8f, 1.3f },
		{ TEXT("Backpack"),           EGearSlot::Back,     false, false, true,  0.8f, 1.0f },
	};

	const FItemTypeInfo& TypeInfo(EItemType Type)
	{
		return TypeTable[FMath::Clamp(static_cast<int32>(Type), 0, NumItemTypes - 1)];
	}

	FWeaponProfile WeaponProfile(EItemType Type)
	{
		FWeaponProfile P;
		switch (Type)
		{
		case EItemType::ShortSword:
			P.Damage = 0.8f; P.Speed = 1.3f; P.Reach = 0.85f; P.Stamina = 0.7f; P.Stagger = 0.8f; P.Arc = 1.0f;
			P.Handling = TEXT("very fast, short reach");
			break;
		case EItemType::Longsword:
			P.Handling = TEXT("balanced");
			break;
		case EItemType::TwoHandedSword:
			P.Damage = 1.55f; P.Speed = 0.8f; P.Reach = 1.25f; P.Stamina = 1.4f; P.Stagger = 1.4f; P.Arc = 1.25f; P.BlockMult = 0.7f; P.bTwoHanded = true;
			P.Handling = TEXT("two-handed, wide heavy sweeps");
			break;
		case EItemType::BattleAxe:
			P.Damage = 1.45f; P.Speed = 0.85f; P.Reach = 1.1f; P.Stamina = 1.3f; P.Stagger = 1.3f; P.Arc = 1.45f; P.BlockMult = 0.6f; P.bTwoHanded = true;
			P.Handling = TEXT("two-handed, the widest cleaves");
			break;
		case EItemType::Halberd:
			P.Damage = 1.35f; P.Speed = 0.8f; P.Reach = 1.65f; P.Stamina = 1.3f; P.Stagger = 1.1f; P.BlockMult = 0.6f; P.bTwoHanded = true; P.bThrust = true;
			P.Handling = TEXT("two-handed, stabs from very long range");
			break;
		case EItemType::Mace:
			P.Damage = 0.95f; P.Speed = 1.0f; P.Reach = 0.9f; P.Stagger = 1.6f; P.bBlunt = true;
			P.Handling = TEXT("blunt, staggers well");
			break;
		case EItemType::Warhammer:
			P.Damage = 1.05f; P.Speed = 0.9f; P.Reach = 0.9f; P.Stamina = 1.1f; P.Stagger = 1.9f; P.bBlunt = true;
			P.Handling = TEXT("blunt, staggers very well");
			break;
		case EItemType::TwoHandedWarhammer:
			P.Damage = 1.65f; P.Speed = 0.7f; P.Reach = 1.15f; P.Stamina = 1.6f; P.Stagger = 2.6f; P.Arc = 1.1f; P.BlockMult = 0.7f; P.bTwoHanded = true; P.bBlunt = true;
			P.Handling = TEXT("two-handed, slow, crushing stagger");
			break;
		case EItemType::Trident:
			P.Damage = 0.95f; P.Speed = 1.0f; P.Reach = 1.4f; P.Stamina = 0.95f; P.Stagger = 0.9f; P.bThrust = true;
			P.Handling = TEXT("one-handed thrusts with long reach");
			break;
		default:
			// Unarmed.
			P.Damage = 0.f; P.Speed = 1.2f; P.Reach = 0.6f; P.Stamina = 0.6f; P.Stagger = 0.5f; P.BlockMult = 0.f;
			P.Handling = TEXT("fists");
			break;
		}
		return P;
	}

	FString SlotName(EGearSlot Slot)
	{
		switch (Slot)
		{
		case EGearSlot::MainHand: return TEXT("Main hand");
		case EGearSlot::OffHand:  return TEXT("Off hand");
		case EGearSlot::Head:     return TEXT("Head");
		case EGearSlot::Body:     return TEXT("Body");
		case EGearSlot::Legs:     return TEXT("Legs");
		case EGearSlot::Feet:     return TEXT("Feet");
		case EGearSlot::Hands:    return TEXT("Hands");
		case EGearSlot::Ring1:    return TEXT("Ring");
		case EGearSlot::Ring2:    return TEXT("Ring");
		case EGearSlot::Neck:     return TEXT("Neck");
		case EGearSlot::Wrist:    return TEXT("Wrist");
		default:                  return TEXT("Back");
		}
	}

	bool FitsSlot(EItemType Type, EGearSlot Slot)
	{
		if (Type == EItemType::None)
		{
			return false;
		}
		if (Type == EItemType::Ring)
		{
			return Slot == EGearSlot::Ring1 || Slot == EGearSlot::Ring2;
		}
		return TypeInfo(Type).Slot == Slot;
	}

	bool IsShield(EItemType Type)
	{
		return Type == EItemType::SmallShield || Type == EItemType::LargeShield;
	}

	bool IsJewellery(EItemType Type)
	{
		return Type == EItemType::Ring || Type == EItemType::Necklace || Type == EItemType::Bracelet;
	}

	// =================================================================================
	// Item properties (jewellery). Everything about a property lives in this table and
	// in ComputeStats, so adding a new one is a small, local change.

	namespace
	{
		struct FPropertyInfo
		{
			const TCHAR* Suffix;      // name suffix when it's the item's first property
			float Base;               // value at level 0 (fractions for percentages)
			float PerLevel;           // added per item level
			float Cap;                // upper limit before the roll (0 = none)
			bool bScalesWithPower;    // multiply by LevelPower instead of adding PerLevel
			float RingWeight;
			float NecklaceWeight;
			float BraceletWeight;
		};

		const FPropertyInfo& PropertyInfo(EItemProperty Type)
		{
			static const FPropertyInfo Table[] =
			{
				// Suffix              Base    PerLvl   Cap    Power  Ring  Neck  Brace
				{ TEXT(""),             0.f,    0.f,     0.f,   false, 0.f,  0.f,  0.f  }, // None
				{ TEXT("of Might"),     2.f,    0.f,     0.f,   true,  3.f,  1.f,  1.f  }, // Damage
				{ TEXT("of Haste"),     0.04f,  0.0008f, 0.15f, false, 2.f,  0.5f, 2.f  }, // AttackSpeed
				{ TEXT("of the Wind"),  0.03f,  0.0006f, 0.12f, false, 0.5f, 1.f,  2.f  }, // MoveSpeed
				{ TEXT("of Mending"),   0.003f, 0.00005f,0.012f,false, 0.5f, 2.f,  1.f  }, // HealthRegen
				{ TEXT("of Second Wind"),0.08f, 0.0015f, 0.4f,  false, 0.5f, 1.f,  2.f  }, // StaminaRegen
				{ TEXT("of Vitality"),  20.f,   0.f,     0.f,   true,  0.5f, 3.f,  1.f  }, // MaxHealth
				{ TEXT("of Endurance"), 10.f,   0.3f,    55.f,  false, 0.5f, 2.f,  1.5f }, // MaxStamina
				{ TEXT(""),             0.08f,  0.001f,  0.3f,  false, 0.3f, 0.3f, 0.3f }, // ElementalDamage (rare; suffix from element)
				{ TEXT("of Fortune"),   0.03f,  0.0005f, 0.15f, false, 1.f,  1.f,  0.5f }, // Luck
			};
			const int32 Index = FMath::Clamp(static_cast<int32>(Type), 0, static_cast<int32>(sizeof(Table) / sizeof(Table[0])) - 1);
			return Table[Index];
		}

		constexpr int32 NumPropertyTypes = static_cast<int32>(EItemProperty::Luck) + 1;
	}

	float PropertyValue(const FItemProperty& Property, int32 Level)
	{
		const FPropertyInfo& Info = PropertyInfo(Property.Type);
		float Value = Info.bScalesWithPower ? Info.Base * LevelPower(Level) : Info.Base + Info.PerLevel * Level;
		if (Info.Cap > 0.f)
		{
			Value = FMath::Min(Value, Info.Cap);
		}
		return Value * (0.8f + 0.4f * FMath::Clamp(Property.Roll, 0, 100) / 100.f);
	}

	FString PropertyText(const FItemProperty& Property, int32 Level)
	{
		const float V = PropertyValue(Property, Level);
		switch (Property.Type)
		{
		case EItemProperty::Damage:          return FString::Printf(TEXT("+%.0f damage"), V);
		case EItemProperty::AttackSpeed:     return FString::Printf(TEXT("+%.0f%% attack speed"), V * 100.f);
		case EItemProperty::MoveSpeed:       return FString::Printf(TEXT("+%.0f%% movement speed"), V * 100.f);
		case EItemProperty::HealthRegen:     return FString::Printf(TEXT("Regenerate %.1f%% health per second"), V * 100.f);
		case EItemProperty::StaminaRegen:    return FString::Printf(TEXT("+%.0f%% stamina regeneration"), V * 100.f);
		case EItemProperty::MaxHealth:       return FString::Printf(TEXT("+%.0f max health"), V);
		case EItemProperty::MaxStamina:      return FString::Printf(TEXT("+%.0f max stamina"), V);
		case EItemProperty::ElementalDamage: return FString::Printf(TEXT("+%.0f%% %s damage, may inflict it"), V * 100.f, *EnchantName(Property.Element));
		case EItemProperty::Luck:            return FString::Printf(TEXT("%.0f%% luck: drops may bring 1-2 extra items"), V * 100.f);
		default:                             return FString();
		}
	}

	FString PropertySuffix(const FItemProperty& Property)
	{
		if (Property.Type == EItemProperty::ElementalDamage)
		{
			return EnchantSuffix(Property.Element);
		}
		return PropertyInfo(Property.Type).Suffix;
	}

	namespace
	{
		/** One property for Item, none of the types on its other lines (SkipLine: the line being replaced, or INDEX_NONE). */
		bool RollOneProperty(const FItemData& Item, int32 SkipLine, FItemProperty& Out)
		{
			float Total = 0.f;
			float Weights[NumPropertyTypes] = {};
			for (int32 t = 1; t < NumPropertyTypes; ++t)
			{
				const EItemProperty Type = static_cast<EItemProperty>(t);
				bool bTaken = false;
				for (int32 l = 0; l < Item.Properties.Num(); ++l)
				{
					bTaken |= l != SkipLine && Item.Properties[l].Type == Type;
				}
				if (bTaken)
				{
					continue; // no duplicates on one item
				}
				const FPropertyInfo& Info = PropertyInfo(Type);
				Weights[t] = Item.Type == EItemType::Ring ? Info.RingWeight : Item.Type == EItemType::Necklace ? Info.NecklaceWeight : Info.BraceletWeight;
				Total += Weights[t];
			}
			float Roll = FMath::FRand() * Total;
			for (int32 t = 1; t < NumPropertyTypes; ++t)
			{
				Roll -= Weights[t];
				if (Roll <= 0.f && Weights[t] > 0.f)
				{
					Out = FItemProperty();
					Out.Type = static_cast<EItemProperty>(t);
					Out.Roll = FMath::RandRange(0, 100);
					if (Out.Type == EItemProperty::ElementalDamage)
					{
						static const EEnchant Elements[6] = { EEnchant::Fire, EEnchant::Ice, EEnchant::Lightning, EEnchant::Light, EEnchant::Poison, EEnchant::Bloody };
						Out.Element = Elements[FMath::RandRange(0, 5)];
					}
					return true;
				}
			}
			return false;
		}
	}

	void RollProperties(FItemData& Item)
	{
		Item.Properties.Reset();
		const int32 Tier = TierOf(Item.Level);
		int32 Count = 1;
		if (Tier >= 4 && FMath::FRand() < 0.25f) ++Count;
		if (Tier >= 8 && FMath::FRand() < 0.10f) ++Count;

		for (int32 n = 0; n < Count; ++n)
		{
			FItemProperty Property;
			if (RollOneProperty(Item, INDEX_NONE, Property))
			{
				Item.Properties.Add(Property);
			}
		}
	}

	bool RerollProperty(FItemData& Item, int32 Line)
	{
		if (!IsJewellery(Item.Type) || !Item.Properties.IsValidIndex(Line))
		{
			return false;
		}
		FItemProperty Property;
		if (!RollOneProperty(Item, Line, Property))
		{
			return false;
		}
		Item.Properties[Line] = Property;
		return true;
	}

	FLinearColor ItemAccentColor(const FItemData& Item)
	{
		if (Item.Enchant != EEnchant::None)
		{
			return EnchantColor(Item.Enchant);
		}
		for (const FItemProperty& P : Item.Properties)
		{
			if (P.Type == EItemProperty::ElementalDamage)
			{
				return EnchantColor(P.Element);
			}
		}
		return Item.Properties.Num() > 0 ? FLinearColor(0.75f, 0.6f, 1.f) : FLinearColor::White;
	}

	void GetItemParts(EItemType Type, TArray<FItemPart>& Out)
	{
		// Weapons are modelled along +X from the grip; armour is centred on the origin.
		// Sizes are in basic-shape scale units (1 = 100 cm).
		Out.Reset();
		const FRotator Z = FRotator::ZeroRotator;
		auto P = [&Out](const TCHAR* Mesh, const FVector& Loc, const FVector& Scale, const FRotator& Rot, bool bAccent)
		{
			FItemPart Part;
			Part.Mesh = Mesh; Part.Location = Loc; Part.Scale = Scale; Part.Rotation = Rot; Part.bAccent = bAccent;
			Out.Add(Part);
		};

		switch (Type)
		{
		case EItemType::ShortSword:
			P(CubePath, FVector(50.f, 0.f, 0.f), FVector(0.85f, 0.06f, 0.12f), Z, false);
			P(CubePath, FVector(5.f, 0.f, 0.f), FVector(0.06f, 0.28f, 0.06f), Z, true);
			break;
		case EItemType::Longsword:
			P(CubePath, FVector(72.f, 0.f, 0.f), FVector(1.3f, 0.07f, 0.14f), Z, false);
			P(CubePath, FVector(6.f, 0.f, 0.f), FVector(0.07f, 0.34f, 0.07f), Z, true);
			break;
		case EItemType::TwoHandedSword:
			P(CubePath, FVector(105.f, 0.f, 0.f), FVector(1.8f, 0.08f, 0.18f), Z, false);
			P(CubePath, FVector(10.f, 0.f, 0.f), FVector(0.08f, 0.45f, 0.08f), Z, true);
			P(CubePath, FVector(-15.f, 0.f, 0.f), FVector(0.4f, 0.06f, 0.06f), Z, true);
			break;
		case EItemType::BattleAxe:
			P(CubePath, FVector(60.f, 0.f, 0.f), FVector(1.4f, 0.06f, 0.06f), Z, true);
			P(CubePath, FVector(118.f, 0.f, 16.f), FVector(0.28f, 0.06f, 0.5f), Z, false);
			P(CubePath, FVector(118.f, 0.f, -10.f), FVector(0.14f, 0.05f, 0.2f), Z, false);
			break;
		case EItemType::Halberd:
			P(CubePath, FVector(95.f, 0.f, 0.f), FVector(2.3f, 0.05f, 0.05f), Z, true);
			P(CubePath, FVector(195.f, 0.f, 14.f), FVector(0.3f, 0.05f, 0.38f), Z, false);
			P(CubePath, FVector(225.f, 0.f, 0.f), FVector(0.3f, 0.04f, 0.05f), Z, false);
			break;
		case EItemType::Mace:
			P(CubePath, FVector(40.f, 0.f, 0.f), FVector(0.8f, 0.06f, 0.06f), Z, true);
			P(SpherePath, FVector(82.f, 0.f, 0.f), FVector(0.3f), Z, false);
			break;
		case EItemType::Warhammer:
			P(CubePath, FVector(45.f, 0.f, 0.f), FVector(0.9f, 0.06f, 0.06f), Z, true);
			P(CubePath, FVector(92.f, 0.f, 0.f), FVector(0.22f, 0.22f, 0.38f), Z, false);
			break;
		case EItemType::TwoHandedWarhammer:
			P(CubePath, FVector(70.f, 0.f, 0.f), FVector(1.5f, 0.07f, 0.07f), Z, true);
			P(CubePath, FVector(142.f, 0.f, 0.f), FVector(0.36f, 0.36f, 0.6f), Z, false);
			break;
		case EItemType::Trident:
			P(CubePath, FVector(80.f, 0.f, 0.f), FVector(1.7f, 0.05f, 0.05f), Z, true);
			P(CubePath, FVector(162.f, 0.f, 0.f), FVector(0.05f, 0.34f, 0.05f), Z, false);
			P(CubePath, FVector(185.f, 0.f, 0.f), FVector(0.45f, 0.04f, 0.04f), Z, false);
			P(CubePath, FVector(178.f, 15.f, 0.f), FVector(0.3f, 0.04f, 0.04f), Z, false);
			P(CubePath, FVector(178.f, -15.f, 0.f), FVector(0.3f, 0.04f, 0.04f), Z, false);
			break;
		case EItemType::SmallShield:
			P(CylinderPath, FVector(0.f, 0.f, 0.f), FVector(0.55f, 0.55f, 0.06f), FRotator(90.f, 0.f, 0.f), false); // round buckler facing forward
			P(SpherePath, FVector(4.f, 0.f, 0.f), FVector(0.14f), Z, true);
			break;
		case EItemType::LargeShield:
			P(CubePath, FVector(0.f, 0.f, 0.f), FVector(0.1f, 0.85f, 1.3f), Z, false);
			P(CubePath, FVector(6.f, 0.f, 0.f), FVector(0.04f, 0.12f, 1.2f), Z, true);
			break;
		case EItemType::Helmet:
			P(SpherePath, FVector(0.f, 0.f, 0.f), FVector(0.55f, 0.55f, 0.45f), Z, false);
			P(CubePath, FVector(24.f, 0.f, -4.f), FVector(0.06f, 0.3f, 0.08f), Z, true);
			break;
		case EItemType::PlateArmour:
			P(CubePath, FVector(0.f, 0.f, 0.f), FVector(0.45f, 0.6f, 0.7f), Z, false);
			P(SpherePath, FVector(0.f, 34.f, 30.f), FVector(0.25f), Z, false);
			P(SpherePath, FVector(0.f, -34.f, 30.f), FVector(0.25f), Z, false);
			break;
		case EItemType::ChainArmour:
			P(CylinderPath, FVector(0.f, 0.f, 0.f), FVector(0.55f, 0.55f, 0.75f), Z, false);
			break;
		case EItemType::PlateLegs:
			P(CylinderPath, FVector(0.f, 13.f, 0.f), FVector(0.22f, 0.22f, 0.75f), Z, false);
			P(CylinderPath, FVector(0.f, -13.f, 0.f), FVector(0.22f, 0.22f, 0.75f), Z, false);
			P(CubePath, FVector(0.f, 0.f, 35.f), FVector(0.3f, 0.5f, 0.12f), Z, false);
			break;
		case EItemType::Boots:
			P(CubePath, FVector(5.f, 13.f, 0.f), FVector(0.4f, 0.18f, 0.3f), Z, false);
			P(CubePath, FVector(5.f, -13.f, 0.f), FVector(0.4f, 0.18f, 0.3f), Z, false);
			break;
		case EItemType::Gloves:
			P(CubePath, FVector(0.f, 12.f, 0.f), FVector(0.22f, 0.16f, 0.28f), Z, false);
			P(CubePath, FVector(0.f, -12.f, 0.f), FVector(0.22f, 0.16f, 0.28f), Z, false);
			break;
		case EItemType::Ring:
			P(CylinderPath, FVector(0.f, 0.f, 0.f), FVector(0.28f, 0.28f, 0.06f), FRotator(0.f, 0.f, 90.f), false);
			P(SpherePath, FVector(0.f, 0.f, 15.f), FVector(0.12f), Z, true);
			break;
		case EItemType::Necklace:
			P(CylinderPath, FVector(0.f, 0.f, 0.f), FVector(0.4f, 0.4f, 0.03f), FRotator(0.f, 0.f, 90.f), false);
			P(SpherePath, FVector(0.f, 0.f, -20.f), FVector(0.14f), Z, true);
			break;
		case EItemType::Bracelet:
			P(CylinderPath, FVector(0.f, 0.f, 0.f), FVector(0.3f, 0.3f, 0.1f), FRotator(0.f, 0.f, 90.f), false);
			break;
		case EItemType::Backpack:
			P(CubePath, FVector(0.f, 0.f, 0.f), FVector(0.35f, 0.5f, 0.6f), Z, false);
			P(CubePath, FVector(4.f, 0.f, 24.f), FVector(0.3f, 0.52f, 0.15f), Z, true);
			break;
		default:
			break;
		}
	}

	// =================================================================================
	// Enchantments

	FString EnchantName(EEnchant Enchant)
	{
		switch (Enchant)
		{
		case EEnchant::Fire:      return TEXT("Fire");
		case EEnchant::Ice:       return TEXT("Ice");
		case EEnchant::Lightning: return TEXT("Lightning");
		case EEnchant::Light:     return TEXT("Light");
		case EEnchant::Poison:    return TEXT("Poison");
		case EEnchant::Vampiric:  return TEXT("Vampiric");
		case EEnchant::Bloody:    return TEXT("Bloody");
		default:                  return TEXT("");
		}
	}

	FString EnchantSuffix(EEnchant Enchant)
	{
		switch (Enchant)
		{
		case EEnchant::Fire:      return TEXT("of Embers");
		case EEnchant::Ice:       return TEXT("of Rime");
		case EEnchant::Lightning: return TEXT("of Storms");
		case EEnchant::Light:     return TEXT("of Dawn");
		case EEnchant::Poison:    return TEXT("of Venom");
		case EEnchant::Vampiric:  return TEXT("of the Leech");
		case EEnchant::Bloody:    return TEXT("of Open Wounds");
		default:                  return TEXT("");
		}
	}

	FLinearColor EnchantColor(EEnchant Enchant)
	{
		switch (Enchant)
		{
		case EEnchant::Fire:      return FLinearColor(1.f, 0.4f, 0.05f);
		case EEnchant::Ice:       return FLinearColor(0.5f, 0.85f, 1.f);
		case EEnchant::Lightning: return FLinearColor(0.75f, 0.7f, 1.f);
		case EEnchant::Light:     return FLinearColor(1.f, 0.95f, 0.6f);
		case EEnchant::Poison:    return FLinearColor(0.4f, 0.9f, 0.2f);
		case EEnchant::Vampiric:  return FLinearColor(0.7f, 0.1f, 0.3f);
		case EEnchant::Bloody:    return FLinearColor(0.9f, 0.05f, 0.05f);
		default:                  return FLinearColor::White;
		}
	}

	FString EnchantDescription(EEnchant Enchant, bool bOnWeapon)
	{
		if (bOnWeapon)
		{
			switch (Enchant)
			{
			case EEnchant::Fire:      return TEXT("Hits set foes ablaze");
			case EEnchant::Ice:       return TEXT("Hits chill: slower foes, easier to stagger");
			case EEnchant::Lightning: return TEXT("Hits arc to two nearby foes");
			case EEnchant::Light:     return TEXT("+75% damage and stagger vs undead");
			case EEnchant::Poison:    return TEXT("Hits stack venom (up to 5)");
			case EEnchant::Vampiric:  return TEXT("Heals you for 8% of damage dealt");
			case EEnchant::Bloody:    return TEXT("Opens wounds that bleed foes (stacks)");
			default:                  return TEXT("");
			}
		}
		switch (Enchant)
		{
		case EEnchant::Fire:      return TEXT("Ward: resist fire, immune to burning");
		case EEnchant::Ice:       return TEXT("Ward: resist ice, immune to chill");
		case EEnchant::Lightning: return TEXT("Ward: resist lightning, immune to shock");
		case EEnchant::Light:     return TEXT("Ward: resist shadow, immune to withering");
		case EEnchant::Poison:    return TEXT("Ward: resist poison, immune to venom");
		case EEnchant::Vampiric:  return TEXT("Heal 3% of max health on each kill");
		case EEnchant::Bloody:    return TEXT("Ward: resist blood, immune to bleeding");
		default:                  return TEXT("");
		}
	}

	EElement WardElement(EEnchant Enchant)
	{
		switch (Enchant)
		{
		case EEnchant::Fire:      return EElement::Fire;
		case EEnchant::Ice:       return EElement::Ice;
		case EEnchant::Lightning: return EElement::Lightning;
		case EEnchant::Light:     return EElement::Shadow;
		case EEnchant::Poison:    return EElement::Poison;
		case EEnchant::Bloody:    return EElement::Blood;
		default:                  return EElement::None;
		}
	}

	// =================================================================================
	// Item stats

	namespace
	{
		constexpr float ArmorUnit = 1.5f;

		int32 BackpackSlots(int32 Level)
		{
			// Higher tiers add a lot of space, ratings a little. Capped so the grid stays sane.
			return FMath::Min(4 + 3 * TierOf(Level) + RatingOf(Level) / 2, 60);
		}

		float ShieldBlock(EItemType Type, int32 Level)
		{
			return 15.f * LevelPower(Level) * (Type == EItemType::LargeShield ? 1.5f : 0.7f);
		}

		float ArmorValue(EItemType Type, int32 Level)
		{
			float Mult = 0.f;
			switch (Type)
			{
			case EItemType::Helmet:      Mult = 1.0f; break;
			case EItemType::PlateArmour: Mult = 2.5f; break;
			case EItemType::ChainArmour: Mult = 1.6f; break;
			case EItemType::PlateLegs:   Mult = 1.6f; break;
			case EItemType::Boots:       Mult = 0.6f; break;
			case EItemType::Gloves:      Mult = 0.5f; break;
			default: break;
			}
			return ArmorUnit * Mult * LevelPower(Level);
		}

		float HealthValue(EItemType Type, int32 Level)
		{
			float Base = 0.f;
			switch (Type)
			{
			case EItemType::Helmet:      Base = 15.f; break;
			case EItemType::PlateArmour: Base = 40.f; break;
			case EItemType::ChainArmour: Base = 30.f; break;
			case EItemType::PlateLegs:   Base = 25.f; break;
			default: break;
			}
			return Base * LevelPower(Level);
		}

		float WeaponDamageValue(EItemType Type, int32 Level)
		{
			return 12.f * LevelPower(Level) * WeaponProfile(Type).Damage;
		}
	}

	FString ItemStatText(const FItemData& Item)
	{
		const int32 L = Item.Level;
		const float P = LevelPower(L);
		const EItemType T = Item.Type;
		if (TypeInfo(T).bWeapon)
		{
			return FString::Printf(TEXT("%.0f damage, %s; heavy: %s"), WeaponDamageValue(T, L), WeaponProfile(T).Handling, DelveMoves::ForWeapon(T).Heavy.Name);
		}
		switch (T)
		{
		case EItemType::SmallShield: return FString::Printf(TEXT("%.0f block, generous parry window"), ShieldBlock(T, L));
		case EItemType::LargeShield: return FString::Printf(TEXT("%.0f block, covers wide, tight parry window"), ShieldBlock(T, L));
		case EItemType::Helmet:      return FString::Printf(TEXT("%.0f armour, +%.0f HP"), ArmorValue(T, L), HealthValue(T, L));
		case EItemType::PlateArmour: return FString::Printf(TEXT("%.0f armour, +%.0f HP, heavy (slower)"), ArmorValue(T, L), HealthValue(T, L));
		case EItemType::ChainArmour: return FString::Printf(TEXT("%.0f armour, +%.0f HP, +10 stamina"), ArmorValue(T, L), HealthValue(T, L));
		case EItemType::PlateLegs:   return FString::Printf(TEXT("%.0f armour, +%.0f HP"), ArmorValue(T, L), HealthValue(T, L));
		case EItemType::Boots:       return FString::Printf(TEXT("%.0f armour, +%.0f stamina, +%.0f speed"), ArmorValue(T, L), 20.f + 0.4f * FMath::Min(L, 150), 0.6f * FMath::Min(L, 150));
		case EItemType::Gloves:      return FString::Printf(TEXT("%.0f armour, +%.0f damage"), ArmorValue(T, L), 1.f * P);
		case EItemType::Ring:
		case EItemType::Necklace:
		case EItemType::Bracelet:
		{
			FString Text;
			for (const FItemProperty& Property : Item.Properties)
			{
				Text += (Text.IsEmpty() ? FString() : FString(TEXT("; "))) + PropertyText(Property, L);
			}
			return Text.IsEmpty() ? FString(TEXT("no properties")) : Text;
		}
		case EItemType::Backpack:    return FString::Printf(TEXT("+%d pack slots, +%.0f stamina"), BackpackSlots(L), 10.f + 0.2f * FMath::Min(L, 150));
		default:                     return FString();
		}
	}

	float ItemPrimaryStat(const FItemData& Item)
	{
		const int32 L = Item.Level;
		const EItemType T = Item.Type;
		if (TypeInfo(T).bWeapon)
		{
			return WeaponDamageValue(T, L);
		}
		switch (T)
		{
		case EItemType::SmallShield:
		case EItemType::LargeShield: return ShieldBlock(T, L);
		case EItemType::Ring:
		case EItemType::Necklace:
		case EItemType::Bracelet:    return LevelPower(L) * Item.Properties.Num();
		case EItemType::Backpack:    return static_cast<float>(BackpackSlots(L));
		case EItemType::None:        return 0.f;
		default:                     return ArmorValue(T, L);
		}
	}

	FString ItemPrimaryStatName(EItemType Type)
	{
		if (TypeInfo(Type).bWeapon)
		{
			return TEXT("damage");
		}
		if (IsJewellery(Type))
		{
			return TEXT("power");
		}
		switch (Type)
		{
		case EItemType::SmallShield:
		case EItemType::LargeShield: return TEXT("block");
		case EItemType::Backpack: return TEXT("pack slots");
		default:                  return TEXT("armour");
		}
	}

	FString ItemShortName(EItemType Type)
	{
		switch (Type)
		{
		case EItemType::ShortSword:         return TEXT("Short");
		case EItemType::Longsword:          return TEXT("Long");
		case EItemType::TwoHandedSword:     return TEXT("2H Swd");
		case EItemType::BattleAxe:          return TEXT("Axe");
		case EItemType::Halberd:            return TEXT("Halb");
		case EItemType::Mace:               return TEXT("Mace");
		case EItemType::Warhammer:          return TEXT("Hammer");
		case EItemType::TwoHandedWarhammer: return TEXT("2H Ham");
		case EItemType::Trident:            return TEXT("Trident");
		case EItemType::SmallShield:        return TEXT("Buckler");
		case EItemType::LargeShield:        return TEXT("Tower");
		case EItemType::Helmet:             return TEXT("Helm");
		case EItemType::PlateArmour:        return TEXT("Plate");
		case EItemType::ChainArmour:        return TEXT("Chain");
		case EItemType::PlateLegs:          return TEXT("Legs");
		case EItemType::Boots:              return TEXT("Boots");
		case EItemType::Gloves:             return TEXT("Gloves");
		case EItemType::Ring:               return TEXT("Ring");
		case EItemType::Necklace:           return TEXT("Neck");
		case EItemType::Bracelet:           return TEXT("Brace");
		case EItemType::Backpack:           return TEXT("Pack");
		default:                            return TEXT("");
		}
	}

	int32 EquipGridSlot(int32 Cell)
	{
		//      col 0                 col 1                 col 2
		static const int32 Layout[EquipGridCols * EquipGridRows] =
		{
			INDEX_NONE,                               (int32)EGearSlot::Head,  INDEX_NONE,
			(int32)EGearSlot::Back,                   (int32)EGearSlot::Neck,  (int32)EGearSlot::Wrist,
			(int32)EGearSlot::MainHand,               (int32)EGearSlot::Body,  (int32)EGearSlot::OffHand,
			(int32)EGearSlot::Ring1,                  (int32)EGearSlot::Legs,  (int32)EGearSlot::Ring2,
			(int32)EGearSlot::Hands,                  (int32)EGearSlot::Feet,  INDEX_NONE
		};
		return (Cell >= 0 && Cell < EquipGridCols * EquipGridRows) ? Layout[Cell] : INDEX_NONE;
	}

	FString ItemName(const FItemData& Item)
	{
		if (Item.IsEmpty())
		{
			return TEXT("-");
		}
		FString Name = FString::Printf(TEXT("%s %s %d"), *TierNameFor(TierOf(Item.Level), Item.Type), TypeInfo(Item.Type).Name, RatingOf(Item.Level));
		if (Item.Enchant != EEnchant::None)
		{
			Name += TEXT(" ") + EnchantSuffix(Item.Enchant);
		}
		else if (Item.Properties.Num() > 0)
		{
			Name += TEXT(" ") + PropertySuffix(Item.Properties[0]);
		}
		return Name;
	}

	int32 ItemValue(const FItemData& Item)
	{
		if (Item.IsEmpty())
		{
			return 0;
		}
		// Grows steadily with level (a per-tier rating here would make each new tier sell for less than the last).
		float Base = (6.f * LevelPower(Item.Level) + 0.5f * Item.Level) * TypeInfo(Item.Type).ValueMult;
		Base *= 1.f + 0.5f * Item.Properties.Num();
		if (Item.IsRare())
		{
			Base *= Item.Enchant != EEnchant::None ? 10.f : 4.f;
		}
		return FMath::Max(1, FMath::RoundToInt(Base));
	}

	int32 TemperCost(const FItemData& Item)
	{
		return FMath::Max(10, FMath::RoundToInt(60.f * LevelPower(Item.Level + 1) * TypeInfo(Item.Type).ValueMult));
	}

	int32 TemperCap(int32 DeepestFloor)
	{
		return FloorItemLevel(FMath::Max(DeepestFloor, 1)) + 3;
	}

	FItemData MakeItem(EItemType Type, int32 Level, float InEnchantChance)
	{
		FItemData Item;
		Item.Type = Type;
		Item.Level = FMath::Max(0, Level);
		if (IsJewellery(Type))
		{
			RollProperties(Item); // jewellery is all about its properties, never enchanted
		}
		else if (FMath::FRand() < InEnchantChance)
		{
			Item.Enchant = static_cast<EEnchant>(FMath::RandRange(1, 7));
		}
		return Item;
	}

	FItemData RollItem(int32 Level, float InEnchantChance)
	{
		float Total = 0.f;
		for (int32 i = 1; i < NumItemTypes; ++i)
		{
			Total += TypeTable[i].DropWeight;
		}
		float Roll = FMath::FRand() * Total;
		EItemType Chosen = EItemType::Longsword;
		for (int32 i = 1; i < NumItemTypes; ++i)
		{
			Roll -= TypeTable[i].DropWeight;
			if (Roll <= 0.f)
			{
				Chosen = static_cast<EItemType>(i);
				break;
			}
		}
		return MakeItem(Chosen, Level, InEnchantChance);
	}

	FItemData RollItemForSlot(EGearSlot Slot, int32 Level, float InEnchantChance)
	{
		TArray<EItemType> Options;
		for (int32 i = 1; i < NumItemTypes; ++i)
		{
			if (FitsSlot(static_cast<EItemType>(i), Slot))
			{
				Options.Add(static_cast<EItemType>(i));
			}
		}
		if (Options.Num() == 0)
		{
			return RollItem(Level, InEnchantChance);
		}
		return MakeItem(Options[FMath::RandRange(0, Options.Num() - 1)], Level, InEnchantChance);
	}

	int32 CappedUpgradeLevel(int32 CurrentLevel, int32 Bonus, int32 Floor)
	{
		// Upgrades build on what you wear, but never past the floor's level + UpgradeCapAboveFloor, so
		// farming easy floors tops out and going deeper is the only way to keep climbing. Gear already
		// past the cap gets a piece at the cap (mostly for selling) rather than anything better.
		const int32 Ceiling = FloorItemLevel(Floor) + UpgradeCapAboveFloor;
		return CurrentLevel >= Ceiling ? Ceiling : FMath::Min(CurrentLevel + Bonus, Ceiling);
	}

	float EchoChance(EEchoSource Source, int32 Deepest)
	{
		const float Floors = static_cast<float>(FMath::Max(1, Deepest - EchoMinFloorGap));
		const float PerFloor = FMath::Min(EchoTargetPerDescent / Floors, EchoMaxPerFloor);
		switch (Source)
		{
		case EEchoSource::Kill:  return PerFloor * EchoShareKills / EchoKillsPerFloor;
		case EEchoSource::Chest: return FMath::Min(1.f, PerFloor * EchoShareChests / EchoChestsPerFloor);
		case EEchoSource::Boss:  return FMath::Min(1.f, PerFloor * EchoShareBoss);
		}
		return 0.f;
	}

	FPlayerStats ComputeStats(const TArray<FItemData>& Equipped)
	{
		FPlayerStats S;
		auto Get = [&Equipped](EGearSlot Slot) -> const FItemData*
		{
			const int32 Index = static_cast<int32>(Slot);
			return Equipped.IsValidIndex(Index) && !Equipped[Index].IsEmpty() ? &Equipped[Index] : nullptr;
		};

		// Weapon.
		if (const FItemData* Main = Get(EGearSlot::MainHand))
		{
			S.WeaponType = Main->Type;
			S.Weapon = WeaponProfile(Main->Type);
			S.Damage = WeaponDamageValue(Main->Type, Main->Level);
			S.Block = 15.f * LevelPower(Main->Level) * S.Weapon.BlockMult; // parrying with the weapon
		}
		else
		{
			S.Weapon = WeaponProfile(EItemType::None);
		}

		// Shield (one-handed weapons only).
		if (const FItemData* Off = Get(EGearSlot::OffHand))
		{
			if (IsShield(Off->Type) && !S.Weapon.bTwoHanded)
			{
				S.bHasShield = true;
				S.Block = ShieldBlock(Off->Type, Off->Level);
				if (Off->Type == EItemType::SmallShield)
				{
					S.ParryWindow = 0.33f;
					S.BlockStaminaMult = 0.8f;
					S.BlockMoveMult = 0.6f;
				}
				else
				{
					S.ParryWindow = 0.14f;
					S.BlockMoveMult = 0.35f;
					S.ShieldFacingDot = -0.1f;
				}
			}
		}

		// Armour pieces.
		for (EGearSlot Slot : { EGearSlot::Head, EGearSlot::Body, EGearSlot::Legs, EGearSlot::Feet, EGearSlot::Hands })
		{
			if (const FItemData* Piece = Get(Slot))
			{
				S.Armor += ArmorValue(Piece->Type, Piece->Level);
				S.MaxHealth += HealthValue(Piece->Type, Piece->Level);
			}
		}
		if (const FItemData* Body = Get(EGearSlot::Body))
		{
			if (Body->Type == EItemType::PlateArmour)
			{
				S.StaminaRegenMult *= 0.85f;
			}
			else
			{
				S.MaxStamina += 10.f;
			}
		}
		if (const FItemData* Feet = Get(EGearSlot::Feet))
		{
			S.MaxStamina += 20.f + 0.4f * FMath::Min(Feet->Level, 150);
			S.Speed += 0.6f * FMath::Min(Feet->Level, 150);
		}
		if (const FItemData* Hands = Get(EGearSlot::Hands))
		{
			S.Damage += 1.f * LevelPower(Hands->Level);
		}

		// Magical properties, from any worn item (today: jewellery).
		float MoveSpeedBonus = 0.f;
		for (const FItemData& Item : Equipped)
		{
			for (const FItemProperty& Property : Item.Properties)
			{
				const float V = PropertyValue(Property, Item.Level);
				switch (Property.Type)
				{
				case EItemProperty::Damage:       S.Damage += V; break;
				case EItemProperty::AttackSpeed:  S.AttackSpeedMult += V; break;
				case EItemProperty::MoveSpeed:    MoveSpeedBonus += V; break;
				case EItemProperty::HealthRegen:  S.HealthRegenFraction += V; break;
				case EItemProperty::StaminaRegen: S.StaminaRegenMult += V; break;
				case EItemProperty::MaxHealth:    S.MaxHealth += V; break;
				case EItemProperty::MaxStamina:   S.MaxStamina += V; break;
				case EItemProperty::Luck:         S.Luck += V; break;
				case EItemProperty::ElementalDamage:
				{
					FElementalBonus Bonus;
					Bonus.Element = Property.Element;
					Bonus.Fraction = V;
					S.ElementalBonuses.Add(Bonus);
					break;
				}
				default: break; // unique properties are handled where they act
				}
			}
		}
		S.Luck = FMath::Min(S.Luck, 0.6f);
		if (const FItemData* Back = Get(EGearSlot::Back))
		{
			S.PackCapacity += BackpackSlots(Back->Level);
			S.MaxStamina += 10.f + 0.2f * FMath::Min(Back->Level, 150);
		}

		// Plate armour slows you a little, applied last so it scales boots too.
		if (const FItemData* Body = Get(EGearSlot::Body))
		{
			if (Body->Type == EItemType::PlateArmour)
			{
				S.Speed *= 0.95f;
			}
		}
		S.Speed *= 1.f + MoveSpeedBonus;
		return S;
	}

	// =================================================================================
	// Curves and difficulty

	float LevelPower(int32 Level) { return FMath::Pow(1.045f, static_cast<float>(FMath::Max(Level, 0))); }

	float ApplyArmor(float Damage, float Armor)
	{
		if (Armor <= 0.f)
		{
			return Damage;
		}
		return Armor < Damage * 0.5f ? Damage - Armor : (Damage * Damage) / (4.f * Armor);
	}

	int32 FloorItemLevel(int32 Floor)
	{
		return FMath::FloorToInt((FMath::Max(Floor, 1) - 1) * 1.5f);
	}

	int32 SpareGearBase(int32 Floor)
	{
		// Not TierOf(...) * RatingsPerTier: TierOf stops at the last tier, so from about floor 80 the spare gear
		// stayed at levels 117-125 however deep you went.
		const int32 Level = FloorItemLevel(Floor);
		return Level - Level % RatingsPerTier;
	}

	float EnemyPower(int32 Floor, int32 Depth)
	{
		const int32 F = FMath::Max(Floor, 1);
		return LevelPower(FloorItemLevel(F)) * (1.f + 0.02f * (F - 1)) * (1.f + 0.01f * Depth);
	}

	// =================================================================================
	// Keys and colours

	static const TCHAR* const KeyNames[NumKeyColors] =
	{
		TEXT("Crimson"), TEXT("Azure"), TEXT("Emerald"), TEXT("Gold"),
		TEXT("Violet"), TEXT("Orange"), TEXT("Cyan"), TEXT("Ivory")
	};

	static const FLinearColor KeyColors[NumKeyColors] =
	{
		FLinearColor(0.90f, 0.08f, 0.08f), FLinearColor(0.10f, 0.30f, 1.00f),
		FLinearColor(0.10f, 0.80f, 0.20f), FLinearColor(1.00f, 0.80f, 0.10f),
		FLinearColor(0.60f, 0.20f, 0.90f), FLinearColor(1.00f, 0.50f, 0.05f),
		FLinearColor(0.10f, 0.90f, 0.90f), FLinearColor(0.92f, 0.90f, 0.80f)
	};

	// "Crimson Trefoil": the colour and the key's design, so it can be named without seeing the colour.
	FString KeyName(int32 KeyIndex)       { return FString::Printf(TEXT("%s %s"), KeyNames[FMath::Abs(KeyIndex) % NumKeyColors], DelveKeys::DesignName(KeyIndex)); }
	FLinearColor KeyIron(int32 KeyIndex)  { return Opaque(FMath::Lerp(FLinearColor(0.16f, 0.15f, 0.14f), KeyColors[FMath::Abs(KeyIndex) % NumKeyColors], 0.6f)); }
	FLinearColor KeyColor(int32 KeyIndex) { return KeyColors[FMath::Abs(KeyIndex) % NumKeyColors]; }

	FLinearColor ElementColor(EElement Element)
	{
		switch (Element)
		{
		case EElement::Fire:      return FLinearColor(1.f, 0.35f, 0.05f);
		case EElement::Ice:       return FLinearColor(0.5f, 0.85f, 1.f);
		case EElement::Lightning: return FLinearColor(0.8f, 0.75f, 1.f);
		case EElement::Poison:    return FLinearColor(0.35f, 0.9f, 0.15f);
		case EElement::Blood:     return FLinearColor(0.75f, 0.02f, 0.05f);
		case EElement::Shadow:    return FLinearColor(0.3f, 0.1f, 0.45f);
		default:                  return FLinearColor(1.f, 0.3f, 0.1f);
		}
	}

	// =================================================================================
	// Assets

	UStaticMesh* LoadMesh(const TCHAR* Path)
	{
		// Every block, debris bit and prop asks for one of a handful of engine meshes: look each up once.
		static TMap<FString, TWeakObjectPtr<UStaticMesh>> Cache;
		const FString Key(Path);
		if (const TWeakObjectPtr<UStaticMesh>* Found = Cache.Find(Key))
		{
			if (Found->IsValid())
			{
				return Found->Get();
			}
		}
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Path);
		Cache.Add(Key, Mesh);
		return Mesh;
	}

	UMaterialInstanceDynamic* ApplyColor(UMeshComponent* Component, const FLinearColor& Color, int32 MaterialSlot, bool bUnique)
	{
		return ApplySurface(Component, Color, DelveSurfaces::GuessFromColor(Color), MaterialSlot, bUnique, true);
	}

	namespace Surfacing
	{
		UMaterialInterface* FallbackMaterial()
		{
			static TWeakObjectPtr<UMaterialInterface> Cached;
			if (!Cached.IsValid())
			{
				Cached = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
			}
			return Cached.Get();
		}

		/** Fills a new instance's parameters. Only Color changes afterwards (hit flashes, tints). */
		void Configure(UMaterialInstanceDynamic* MID, const FLinearColor& Color, DelveSurfaces::ESurface Surface, bool bWorldAligned, bool bTextured)
		{
			MID->SetVectorParameterValue(TEXT("Color"), Color);
			if (!bTextured)
			{
				return;
			}
			const DelveSurfaces::FSurfaceInfo& Info = DelveSurfaces::Info(Surface);
			MID->SetScalarParameterValue(TEXT("Roughness"), Info.Roughness);
			MID->SetScalarParameterValue(TEXT("Metallic"), Info.Metallic);
			// Characters are small: their patterns are finer than the walls'.
			MID->SetScalarParameterValue(TEXT("Scale"), bWorldAligned ? Info.TileCm : Info.TileCm * 0.5f);
			MID->SetScalarParameterValue(TEXT("UseWorld"), bWorldAligned ? 1.f : 0.f);
			MID->SetScalarParameterValue(TEXT("NormalStrength"), Info.NormalStrength);
			MID->SetScalarParameterValue(TEXT("Glow"), Info.Glow);
			MID->SetTextureParameterValue(TEXT("DetailTex"), DelveSurfaces::Texture(Surface, false));
			MID->SetTextureParameterValue(TEXT("NormalTex"), DelveSurfaces::Texture(Surface, true));
		}
	}

	UMaterialInstanceDynamic* ApplySurface(UMeshComponent* Component, const FLinearColor& Color, DelveSurfaces::ESurface Surface,
		int32 MaterialSlot, bool bUnique, bool bWorldAligned)
	{
		if (!Component)
		{
			return nullptr;
		}
		const bool bSkin = DelveSurfaces::Info(Surface).bSkin;
		UMaterialInterface* Base = DelveSurfaces::MasterFor(Surface);
		if (!Base && bSkin)
		{
			Base = DelveSurfaces::MasterMaterial(false);
		}
		const bool bTextured = Base != nullptr;
		if (!Base)
		{
			Base = Surfacing::FallbackMaterial();   // the editor script hasn't made the materials: flat colour
		}
		if (!Base)
		{
			return nullptr;
		}
		if (bUnique)
		{
			UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Base, Component);
			if (MID)
			{
				Surfacing::Configure(MID, Color, Surface, bWorldAligned, bTextured);
				Component->SetMaterial(MaterialSlot, MID);
			}
			return MID;
		}
		// One shared instance per colour (to 8 bits a channel), surface and projection. Weak, so one nobody
		// uses any more is collected; the components using it keep it alive.
		static TMap<uint64, TWeakObjectPtr<UMaterialInstanceDynamic>> Shared;
		const uint64 Key = static_cast<uint64>(Color.QuantizeRound().DWColor())
			| (static_cast<uint64>(Surface) << 32) | (static_cast<uint64>(bWorldAligned ? 1 : 0) << 40);
		UMaterialInstanceDynamic* MID = nullptr;
		if (const TWeakObjectPtr<UMaterialInstanceDynamic>* Found = Shared.Find(Key))
		{
			MID = Found->Get();
		}
		if (!MID)
		{
			MID = UMaterialInstanceDynamic::Create(Base, GetTransientPackage());
			if (!MID)
			{
				return nullptr;
			}
			Surfacing::Configure(MID, Color, Surface, bWorldAligned, bTextured);
			Shared.Add(Key, MID);
		}
		Component->SetMaterial(MaterialSlot, MID);
		return MID;
	}

	FLinearColor Opaque(FLinearColor Color)
	{
		Color.A = 1.f;
		return Color;
	}
}
