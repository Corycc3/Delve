#include "DelveEnchanter.h"

namespace DelveEnchanter
{
	using DelveProps::EShape;
	using DelveProps::FPart;
	using DelveProps::FProp;
	using DelveSurfaces::ESurface;

	namespace
	{
		const TCHAR* const PieceNames[NumPieces] =
		{
			TEXT("Etching Stylus"), TEXT("Binding Thread"), TEXT("Ash Ink"), TEXT("Sigil Lens"),
			TEXT("Lodestone"), TEXT("Crucible"), TEXT("Tuning Fork"), TEXT("Spirit Lamp"),
		};

		void Add(FProp& Prop, EShape Shape, const FVector& At, const FVector& Size, const FLinearColor& Color, ESurface Surface,
			const FRotator& Rotation = FRotator::ZeroRotator, bool bSolid = false)
		{
			FPart& P = Prop.Parts.AddDefaulted_GetRef();
			P.Shape = Shape;
			P.Location = At;
			P.Size = Size;
			P.Color = Color;
			P.Surface = Surface;
			P.Rotation = Rotation;
			P.bSolid = bSolid;
		}

		const FLinearColor Silver(0.72f, 0.74f, 0.78f);
		const FLinearColor Brass(0.72f, 0.52f, 0.2f);
		const FLinearColor Iron(0.2f, 0.2f, 0.22f);
		const FLinearColor Wood(0.4f, 0.26f, 0.14f);
		const FLinearColor Stone(0.46f, 0.45f, 0.43f);
		const FLinearColor Violet(0.55f, 0.3f, 0.95f);
		const FLinearColor Slate(0.22f, 0.24f, 0.30f);   // (the town's slate)
	}

	float DropChance(ESource Source)
	{
		switch (Source)
		{
		// Tuned so the whole set takes about 30-50 floors (Tests: "The Enchanter's Bench" measures it on real floors).
		case ESource::Boss:        return 0.08f;
		case ESource::Mimic:       return 0.12f;
		case ESource::HiddenChest: return 0.08f;
		case ESource::OrnateChest: return 0.03f;
		}
		return 0.f;
	}

	FString PieceName(int32 Piece)
	{
		return Piece >= 0 && Piece < NumPieces ? FString(PieceNames[Piece]) : FString();
	}

	int32 Count(int32 Mask)
	{
		int32 N = 0;
		for (int32 i = 0; i < NumPieces; ++i)
		{
			N += Has(Mask, i) ? 1 : 0;
		}
		return N;
	}

	bool IsComplete(int32 Mask)
	{
		return (Mask & AllPieces) == AllPieces;
	}

	bool Has(int32 Mask, int32 Piece)
	{
		return Piece >= 0 && Piece < NumPieces && (Mask & (1 << Piece)) != 0;
	}

	int32 RollPiece(ESource Source, int32 Owned, float Roll, float Pick)
	{
		const int32 Missing = NumPieces - Count(Owned);
		if (Missing <= 0 || Roll >= DropChance(Source))
		{
			return INDEX_NONE;
		}
		// Pick evenly among the pieces still missing.
		int32 Nth = FMath::Clamp(static_cast<int32>(Pick * Missing), 0, Missing - 1);
		for (int32 i = 0; i < NumPieces; ++i)
		{
			if (!Has(Owned, i) && Nth-- == 0)
			{
				return i;
			}
		}
		return INDEX_NONE;
	}

	FProp PieceProp(int32 Piece)
	{
		FProp P;
		switch (Piece)
		{
		case 0:   // Etching Stylus: a silver pen with a fine point, lying on its side
			Add(P, EShape::Cylinder, FVector(0.f, -1.f, 1.6f), FVector(3.f, 3.f, 15.f), Silver, ESurface::Metal, FRotator(0.f, 0.f, 90.f));
			Add(P, EShape::Cone, FVector(0.f, 9.f, 1.6f), FVector(3.f, 3.f, 4.f), Silver * 1.15f, ESurface::Metal, FRotator(0.f, 0.f, -90.f));
			Add(P, EShape::Cylinder, FVector(0.f, -5.f, 1.6f), FVector(3.6f, 3.6f, 3.f), Violet, ESurface::Plain, FRotator(0.f, 0.f, 90.f));   // a violet grip band
			break;
		case 1:   // Binding Thread: a spool of violet thread between wooden cheeks
			Add(P, EShape::Cylinder, FVector(0.f, 0.f, 6.f), FVector(8.f, 8.f, 9.f), Violet * 0.85f, ESurface::Cloth);
			Add(P, EShape::Cylinder, FVector(0.f, 0.f, 0.8f), FVector(11.f, 11.f, 1.6f), Wood, ESurface::Wood);
			Add(P, EShape::Cylinder, FVector(0.f, 0.f, 11.2f), FVector(11.f, 11.f, 1.6f), Wood, ESurface::Wood);
			break;
		case 2:   // Ash Ink: a squat black bottle, corked
			Add(P, EShape::Cylinder, FVector(0.f, 0.f, 4.5f), FVector(8.f, 8.f, 9.f), FLinearColor(0.05f, 0.05f, 0.07f), ESurface::Plain);
			Add(P, EShape::Cylinder, FVector(0.f, 0.f, 10.5f), FVector(3.5f, 3.5f, 3.f), FLinearColor(0.07f, 0.07f, 0.09f), ESurface::Plain);
			Add(P, EShape::Cylinder, FVector(0.f, 0.f, 13.f), FVector(3.f, 3.f, 2.5f), FLinearColor(0.55f, 0.4f, 0.25f), ESurface::Wood);
			Add(P, EShape::Cylinder, FVector(0.f, 0.f, 5.f), FVector(8.4f, 8.4f, 2.f), FLinearColor(0.75f, 0.7f, 0.55f), ESurface::Cloth);   // label
			break;
		case 3:   // Sigil Lens: a brass ring holding a disc of pale glass, on a little stand
			Add(P, EShape::Cylinder, FVector(0.f, 0.f, 0.8f), FVector(7.f, 7.f, 1.6f), Brass, ESurface::Metal);
			Add(P, EShape::Cylinder, FVector(0.f, 0.f, 4.f), FVector(1.6f, 1.6f, 6.f), Brass, ESurface::Metal);
			Add(P, EShape::Cylinder, FVector(0.f, 0.f, 12.5f), FVector(12.f, 12.f, 1.6f), Brass, ESurface::Metal, FRotator(0.f, 0.f, 90.f));
			Add(P, EShape::Cylinder, FVector(0.f, 0.f, 12.5f), FVector(10.f, 10.f, 1.8f), FLinearColor(0.7f, 0.85f, 0.95f), ESurface::Plain, FRotator(0.f, 0.f, 90.f));
			break;
		case 4:   // Lodestone: a dark, heavy stone furred with iron filings
			Add(P, EShape::Sphere, FVector(0.f, 0.f, 4.f), FVector(11.f, 9.f, 8.f), FLinearColor(0.16f, 0.16f, 0.18f), ESurface::Rock);
			Add(P, EShape::Cube, FVector(3.f, 2.f, 7.6f), FVector(1.2f, 0.5f, 2.f), Iron * 1.6f, ESurface::Metal, FRotator(20.f, 30.f, 0.f));
			Add(P, EShape::Cube, FVector(-2.f, 1.f, 8.f), FVector(1.f, 0.5f, 2.2f), Iron * 1.6f, ESurface::Metal, FRotator(-15.f, 70.f, 0.f));
			Add(P, EShape::Cube, FVector(0.f, -3.f, 7.4f), FVector(1.1f, 0.5f, 1.8f), Iron * 1.6f, ESurface::Metal, FRotator(10.f, -40.f, 15.f));
			break;
		case 5:   // Crucible: a small stone bowl on an iron tripod
			for (int32 k = 0; k < 3; ++k)
			{
				const float A = FMath::DegreesToRadians(k * 120.f);
				Add(P, EShape::Cylinder, FVector(5.f * FMath::Cos(A), 5.f * FMath::Sin(A), 2.5f), FVector(1.f, 1.f, 5.f), Iron, ESurface::Metal);
			}
			Add(P, EShape::Cylinder, FVector(0.f, 0.f, 8.5f), FVector(12.f, 12.f, 7.f), Stone * 0.8f, ESurface::Stone);
			Add(P, EShape::Cylinder, FVector(0.f, 0.f, 11.6f), FVector(9.f, 9.f, 1.f), FLinearColor(0.08f, 0.06f, 0.06f), ESurface::Plain);   // the inside, sooty
			break;
		case 6:   // Tuning Fork: a silver fork standing in a wooden block
			Add(P, EShape::Cube, FVector(0.f, 0.f, 1.5f), FVector(7.f, 5.f, 3.f), Wood, ESurface::Wood);
			Add(P, EShape::Cylinder, FVector(0.f, 0.f, 6.f), FVector(1.5f, 1.5f, 6.f), Silver, ESurface::Metal);
			Add(P, EShape::Cube, FVector(0.f, 0.f, 9.4f), FVector(4.2f, 1.2f, 1.2f), Silver, ESurface::Metal);
			Add(P, EShape::Cube, FVector(-1.5f, 0.f, 15.f), FVector(1.2f, 1.2f, 11.f), Silver, ESurface::Metal);
			Add(P, EShape::Cube, FVector(1.5f, 0.f, 15.f), FVector(1.2f, 1.2f, 11.f), Silver, ESurface::Metal);
			break;
		case 7:   // Spirit Lamp: a brass oil lamp with a violet flame
			Add(P, EShape::Cylinder, FVector(0.f, 0.f, 1.f), FVector(9.f, 9.f, 2.f), Brass, ESurface::Metal);
			Add(P, EShape::Sphere, FVector(0.f, 0.f, 5.f), FVector(8.f, 8.f, 6.f), Brass, ESurface::Metal);
			Add(P, EShape::Cylinder, FVector(0.f, 0.f, 8.6f), FVector(2.f, 2.f, 2.f), Brass * 0.8f, ESurface::Metal);
			Add(P, EShape::Sphere, FVector(0.f, 0.f, 12.f), FVector(3.f, 3.f, 6.f), Violet * 1.5f, ESurface::Flame);
			break;
		default:
			break;
		}
		P.HalfDepth = 8.f;
		P.HalfWidth = 8.f;
		return P;
	}

	FProp Pavilion()
	{
		// A round open pavilion: a stone floor, four pale stone columns, a conical slate roof, and a heavy work bench
		// at the back, its front towards +X. Its colours are the town's own (the gate's flagstones, the bank's columns
		// and plinths, the smithy's timber, the bank's brass), so it shares the town's instanced meshes.
		const FLinearColor TownStone(0.38f, 0.37f, 0.35f);
		const FLinearColor ColumnStone(0.75f, 0.74f, 0.7f);
		const FLinearColor PlinthStone(0.6f, 0.6f, 0.58f);
		const FLinearColor Timber(0.18f, 0.11f, 0.06f);
		const FLinearColor TownBrass(1.f, 0.8f, 0.2f);
		FProp P;
		Add(P, EShape::Cylinder, FVector(0.f, 0.f, 5.f), FVector(680.f, 680.f, 10.f), TownStone, ESurface::Stone);
		for (int32 k = 0; k < 4; ++k)
		{
			const float A = FMath::DegreesToRadians(45.f + k * 90.f);
			const FVector Foot(250.f * FMath::Cos(A), 250.f * FMath::Sin(A), 0.f);
			Add(P, EShape::Cube, Foot + FVector(0.f, 0.f, 20.f), FVector(54.f, 54.f, 30.f), PlinthStone, ESurface::Stone, FRotator(0.f, 45.f + k * 90.f, 0.f), true);
			Add(P, EShape::Cylinder, Foot + FVector(0.f, 0.f, 190.f), FVector(34.f, 34.f, 320.f), ColumnStone, ESurface::Stone, FRotator::ZeroRotator, true);
			Add(P, EShape::Cube, Foot + FVector(0.f, 0.f, 356.f), FVector(48.f, 48.f, 16.f), PlinthStone, ESurface::Stone, FRotator(0.f, 45.f + k * 90.f, 0.f), true);
		}
		Add(P, EShape::Cylinder, FVector(0.f, 0.f, 372.f), FVector(600.f, 600.f, 18.f), Timber, ESurface::Wood);   // ring beam
		Add(P, EShape::Cone, FVector(0.f, 0.f, 500.f), FVector(800.f, 800.f, 240.f), Slate, ESurface::Stone);     // the roof
		Add(P, EShape::Sphere, FVector(0.f, 0.f, 626.f), FVector(26.f, 26.f, 26.f), TownBrass, ESurface::Metal);  // finial
		// The bench: a thick dark top on two stone trestles, and a low back board.
		Add(P, EShape::Cube, FVector(-60.f, 0.f, 90.f), FVector(110.f, 240.f, 12.f), Timber, ESurface::Wood, FRotator::ZeroRotator, true);
		for (const float Side : { -1.f, 1.f })
		{
			Add(P, EShape::Cube, FVector(-60.f, Side * 92.f, 42.f), FVector(80.f, 28.f, 84.f), PlinthStone, ESurface::Stone, FRotator::ZeroRotator, true);
		}
		Add(P, EShape::Cube, FVector(-112.f, 0.f, 130.f), FVector(8.f, 230.f, 70.f), Timber, ESurface::Wood, FRotator::ZeroRotator, true);
		// The lamp's chain down from the roof, and its brass cage (the glass lights up once the bench is whole).
		Add(P, EShape::Cylinder, FVector(-60.f, 0.f, 330.f), FVector(2.f, 2.f, 80.f), TownBrass, ESurface::Metal);
		Add(P, EShape::Cylinder, FVector(-60.f, 0.f, 288.f), FVector(22.f, 22.f, 4.f), TownBrass, ESurface::Metal);
		Add(P, EShape::Cylinder, FVector(-60.f, 0.f, 252.f), FVector(22.f, 22.f, 4.f), TownBrass, ESurface::Metal);
		Add(P, EShape::Cylinder, FVector(-60.f, 0.f, 270.f), FVector(24.f, 24.f, 30.f), FLinearColor(0.16f, 0.12f, 0.22f), ESurface::Plain);   // dark glass
		P.HalfDepth = 350.f;
		P.HalfWidth = 350.f;
		P.bBlocks = true;
		return P;
	}

	FVector PieceSpot(int32 Piece)
	{
		// Along the bench top, in a loose row, alternating a little back and forth.
		const int32 K = FMath::Clamp(Piece, 0, NumPieces - 1);
		return FVector(-60.f + ((K & 1) ? -18.f : 14.f), -98.f + K * 28.f, 96.f);
	}

	FProp Awakened()
	{
		FProp P;
		Add(P, EShape::Cylinder, FVector(0.f, 0.f, 10.6f), FVector(520.f, 520.f, 1.f), GlowColor(), ESurface::Flame);
		Add(P, EShape::Cylinder, FVector(0.f, 0.f, 10.8f), FVector(490.f, 490.f, 1.f), FLinearColor(0.38f, 0.37f, 0.35f), ESurface::Stone);   // the floor again, leaving a glowing band
		for (int32 k = 0; k < 8; ++k)
		{
			// Runes round the band.
			const float A = FMath::DegreesToRadians(k * 45.f + 22.5f);
			Add(P, EShape::Cube, FVector(252.f * FMath::Cos(A), 252.f * FMath::Sin(A), 11.f), FVector(10.f, 26.f, 1.f), GlowColor(), ESurface::Flame, FRotator(0.f, k * 45.f + 22.5f, 0.f));
		}
		Add(P, EShape::Cylinder, FVector(-60.f, 0.f, 270.f), FVector(25.f, 25.f, 28.f), GlowColor(), ESurface::Flame);   // the lamp's glass, lit
		// A crystal hanging in the air over the bench: two cones, base to base.
		Add(P, EShape::Cone, FVector(-60.f, 0.f, 176.f), FVector(16.f, 16.f, 20.f), GlowColor() * 1.3f, ESurface::Flame);
		Add(P, EShape::Cone, FVector(-60.f, 0.f, 156.f), FVector(16.f, 16.f, 20.f), GlowColor() * 1.3f, ESurface::Flame, FRotator(0.f, 0.f, 180.f));
		return P;
	}

	FVector LampPoint()
	{
		return FVector(-60.f, 0.f, 240.f);
	}

	FLinearColor GlowColor()
	{
		return FLinearColor(0.62f, 0.38f, 1.f);
	}

	FVector UsePoint()
	{
		return FVector(70.f, 0.f, 0.f);
	}

	bool CanReroll(const FItemData& Item, int32 Line)
	{
		return !Item.IsEmpty() && Dungeon::IsJewellery(Item.Type) && Item.Properties.IsValidIndex(Line);
	}

	int32 RerollCost(const FItemData& Item)
	{
		const float Growth = FMath::Pow(RerollGrowth, static_cast<float>(FMath::Clamp(Item.Rerolls, 0, RerollGrowthCap)));
		return FMath::Max(25, FMath::RoundToInt(45.f * Dungeon::LevelPower(Item.Level) * Growth));
	}

	EMoveCheck CheckMove(const FItemData& From, const FItemData& To, bool bSameItem)
	{
		if (From.IsEmpty() || From.Enchant == EEnchant::None) return EMoveCheck::NoEnchant;
		if (bSameItem) return EMoveCheck::SameItem;
		if (To.IsEmpty()) return EMoveCheck::NoTarget;
		if (Dungeon::IsJewellery(To.Type)) return EMoveCheck::TargetJewellery;
		if (To.Enchant != EEnchant::None) return EMoveCheck::TargetEnchanted;
		return EMoveCheck::Ok;
	}

	FString MoveCheckText(EMoveCheck Check)
	{
		switch (Check)
		{
		case EMoveCheck::Ok:              return FString();
		case EMoveCheck::NoEnchant:       return TEXT("It carries no enchantment.");
		case EMoveCheck::SameItem:        return TEXT("That's the item the enchantment comes from.");
		case EMoveCheck::NoTarget:        return TEXT("Pick the item to bind it to.");
		case EMoveCheck::TargetEnchanted: return TEXT("That already carries an enchantment.");
		case EMoveCheck::TargetJewellery: return TEXT("Rings, necklaces and bracelets carry properties, not enchantments.");
		}
		return FString();
	}

	int32 MoveCost(const FItemData& From, const FItemData& To)
	{
		return FMath::Max(100, FMath::RoundToInt(150.f * Dungeon::LevelPower(FMath::Max(From.Level, To.Level))));
	}
}
