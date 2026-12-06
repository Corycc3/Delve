#include "DelveRoomProps.h"
#include "EnemyCatalog.h"

namespace DelveProps
{
	using DelveSurfaces::ESurface;

	const TCHAR* MeshPath(EShape Shape)
	{
		switch (Shape)
		{
		case EShape::Cylinder: return Dungeon::CylinderPath;
		case EShape::Sphere: return Dungeon::SpherePath;
		case EShape::Cone: return TEXT("/Engine/BasicShapes/Cone.Cone");
		default: return Dungeon::CubePath;
		}
	}

	const TCHAR* Name(EKind Kind)
	{
		static const TCHAR* Names[static_cast<int32>(EKind::Num)] = {
			TEXT("Bookshelf"), TEXT("Weapon rack"), TEXT("Shelf"), TEXT("Barrels"), TEXT("Sarcophagus"), TEXT("Altar"), TEXT("Bench"),
			TEXT("Workbench"), TEXT("Skull niche"), TEXT("Brazier"), TEXT("Candles"), TEXT("Fallen column"), TEXT("Broken column"),
			TEXT("Urn"), TEXT("Anvil"), TEXT("Table"), TEXT("Ritual circle"), TEXT("Well"), TEXT("Rubble"), TEXT("Bones"),
			TEXT("Mushrooms"), TEXT("Crystals"), TEXT("Hay"), TEXT("Sacks"), TEXT("Stalagmites"), TEXT("Gold"), TEXT("Chains"),
			TEXT("Icicles"), TEXT("Roots"), TEXT("Pilaster"), TEXT("Puddle"),
			TEXT("Lectern"), TEXT("Armour stand"), TEXT("Long table"), TEXT("Pew"),
			TEXT("Cog wheels"), TEXT("Trip hammer"), TEXT("Flume"), TEXT("Storm stone"), TEXT("Broken cogs"), TEXT("Basalt"), TEXT("Mirror"), TEXT("Ash"), TEXT("Statue"),
			TEXT("Fountain"), TEXT("Throne"), TEXT("Veins"), TEXT("Heart mass"), TEXT("Floating stones"), TEXT("Broken arch"),
			TEXT("Cobweb"), TEXT("Rug"), TEXT("Banner"),
		};
		return Names[FMath::Clamp(static_cast<int32>(Kind), 0, static_cast<int32>(EKind::Num) - 1)];
	}

	EPlace PlaceOf(EKind Kind)
	{
		switch (Kind)
		{
		case EKind::Bookshelf: case EKind::WeaponRack: case EKind::Shelf: case EKind::Barrels: case EKind::Sarcophagus:
		case EKind::Altar: case EKind::Bench: case EKind::Workbench:
		case EKind::Gearwork: case EKind::Piston: case EKind::Mirror: case EKind::Throne: case EKind::BrokenArch:
			return EPlace::Wall;
		case EKind::Brazier: case EKind::Candles: case EKind::FallenColumn: case EKind::BrokenColumn: case EKind::Urn:
		case EKind::Anvil: case EKind::Table: case EKind::RitualCircle: case EKind::Well:
		case EKind::Lectern: case EKind::ArmourStand: case EKind::LongTable: case EKind::Pew:
		case EKind::Coil: case EKind::Statue: case EKind::Fountain: case EKind::FloatingStones:
			return EPlace::Floor;
		case EKind::Rubble: case EKind::Bones: case EKind::Mushrooms: case EKind::Crystals: case EKind::Hay: case EKind::Sacks:
		case EKind::Stalagmites: case EKind::GoldPile:
		case EKind::Scrap: case EKind::Basalt: case EKind::HeartMass:
			return EPlace::Corner;
		case EKind::Puddle: case EKind::Rug: case EKind::Ash:
			return EPlace::Flat;
		default:
			return EPlace::Hung;   // chains, icicles, roots, pilasters, skull niches, cobwebs, banners
		}
	}

	FStyle MakeStyle(const FDungeonTheme& Theme)
	{
		FStyle S;
		S.Stone = Dungeon::Opaque(Theme.Wall * 1.3f);
		S.DarkStone = Dungeon::Opaque(Theme.Wall * 0.8f);
		S.Wood = FLinearColor(0.30f, 0.19f, 0.11f);
		S.DarkWood = FLinearColor(0.15f, 0.095f, 0.055f);
		S.Iron = FLinearColor(0.13f, 0.13f, 0.14f);
		S.Cloth = FLinearColor(0.30f, 0.05f, 0.05f);
		S.Wax = FLinearColor(0.82f, 0.76f, 0.62f);
		S.Flame = Dungeon::Opaque(Theme.Torch);
		S.Bone = FLinearColor(0.72f, 0.67f, 0.55f);
		S.Plant = FLinearColor(0.16f, 0.28f, 0.09f);
		S.Crystal = FLinearColor(0.55f, 0.5f, 0.9f);
		S.Water = FLinearColor(0.03f, 0.055f, 0.06f);
		S.Gold = FLinearColor(0.95f, 0.68f, 0.2f);
		S.Straw = FLinearColor(0.58f, 0.46f, 0.21f);
		S.Ember = FLinearColor(1.f, 0.32f, 0.06f);
		S.Vein = FLinearColor(0.9f, 0.12f, 0.08f);
		const FString& N = Theme.Name;
		if (N.Contains(TEXT("Fungal"))) { S.Plant = FLinearColor(0.3f, 0.85f, 0.45f); S.Cloth = FLinearColor(0.12f, 0.2f, 0.1f); }
		else if (N.Contains(TEXT("Frost"))) { S.Crystal = FLinearColor(0.62f, 0.84f, 1.f); S.Cloth = FLinearColor(0.08f, 0.14f, 0.3f); }
		else if (N.Contains(TEXT("Crystal"))) { S.Crystal = FLinearColor(0.72f, 0.36f, 1.f); S.Cloth = FLinearColor(0.2f, 0.08f, 0.3f); }
		else if (N.Contains(TEXT("Cultist"))) { S.Cloth = FLinearColor(0.4f, 0.03f, 0.04f); }
		else if (N.Contains(TEXT("Overgrown"))) { S.Plant = FLinearColor(0.2f, 0.36f, 0.1f); S.Cloth = FLinearColor(0.16f, 0.22f, 0.08f); }
		else if (N.Contains(TEXT("Flooded"))) { S.Plant = FLinearColor(0.12f, 0.24f, 0.14f); S.Cloth = FLinearColor(0.05f, 0.12f, 0.16f); }
		else if (N.Contains(TEXT("Ember"))) { S.Cloth = FLinearColor(0.22f, 0.1f, 0.04f); }
		else if (N.Contains(TEXT("Rat"))) { S.Cloth = FLinearColor(0.25f, 0.18f, 0.1f); }
		else if (N.Contains(TEXT("Engine"))) { S.Cloth = FLinearColor(0.30f, 0.12f, 0.06f); S.Crystal = FLinearColor(0.65f, 0.85f, 1.f); S.Iron = FLinearColor(0.11f, 0.105f, 0.10f); S.Wood = FLinearColor(0.30f, 0.20f, 0.11f); }
		else if (N.Contains(TEXT("Gloam"))) { S.Cloth = FLinearColor(0.07f, 0.07f, 0.09f); S.Wax = FLinearColor(0.62f, 0.63f, 0.66f); S.Wood = FLinearColor(0.07f, 0.06f, 0.06f); S.DarkWood = FLinearColor(0.04f, 0.035f, 0.035f); }
		else if (N.Contains(TEXT("Petrified"))) { S.Cloth = FLinearColor(0.36f, 0.06f, 0.08f); S.Stone = FLinearColor(0.58f, 0.55f, 0.49f); S.DarkStone = FLinearColor(0.40f, 0.38f, 0.34f); }
		else if (N.Contains(TEXT("Heartstone"))) { S.Cloth = FLinearColor(0.25f, 0.04f, 0.04f); S.Water = FLinearColor(0.16f, 0.015f, 0.015f); S.Plant = FLinearColor(0.32f, 0.07f, 0.06f); S.Bone = FLinearColor(0.62f, 0.52f, 0.46f); }
		else if (N.Contains(TEXT("Unmade"))) { S.Cloth = FLinearColor(0.12f, 0.16f, 0.14f); S.Crystal = FLinearColor(0.7f, 1.f, 0.85f); }
		return S;
	}

	const TCHAR* SetPieceName(ESetPiece Piece)
	{
		static const TCHAR* Names[static_cast<int32>(ESetPiece::Num)] = {
			TEXT(""), TEXT("A forgotten library"), TEXT("An old armoury"), TEXT("An abandoned mess hall"), TEXT("A storeroom"), TEXT("A silent chapel"),
			TEXT("A drowned chapel"), TEXT("A collapsed hall"), TEXT("A bone vault"), TEXT("A mushroom grove"), TEXT("An ice cave"), TEXT("A crystal cavern"),
			TEXT("A ritual chamber"), TEXT("A forge hall"),
			TEXT("A great engine room"), TEXT("A hall of shrouded mirrors"), TEXT("A petrified throne room"), TEXT("The heart chamber"), TEXT("A stair to nowhere"),
		};
		return Names[FMath::Clamp(static_cast<int32>(Piece), 0, static_cast<int32>(ESetPiece::Num) - 1)];
	}

	TArray<ESetPiece> SetPiecesFor(const FString& N)
	{
		if (N.Contains(TEXT("Crypt"))) return { ESetPiece::Library, ESetPiece::CollapsedHall, ESetPiece::Chapel };
		if (N.Contains(TEXT("Fungal"))) return { ESetPiece::MushroomGrove };
		if (N.Contains(TEXT("Rat"))) return { ESetPiece::MessHall, ESetPiece::Storeroom };
		if (N.Contains(TEXT("Ember"))) return { ESetPiece::Armoury, ESetPiece::ForgeHall };
		if (N.Contains(TEXT("Frost"))) return { ESetPiece::IceCave };
		if (N.Contains(TEXT("Flooded"))) return { ESetPiece::FloodedChapel, ESetPiece::CollapsedHall };
		if (N.Contains(TEXT("Ossuary"))) return { ESetPiece::BoneVault, ESetPiece::Chapel };
		if (N.Contains(TEXT("Crystal"))) return { ESetPiece::CrystalCavern };
		if (N.Contains(TEXT("Cultist"))) return { ESetPiece::RitualChamber, ESetPiece::Library };
		if (N.Contains(TEXT("Overgrown"))) return { ESetPiece::CollapsedHall, ESetPiece::MessHall };
		if (N.Contains(TEXT("Engine"))) return { ESetPiece::EngineRoom, ESetPiece::Armoury };
		if (N.Contains(TEXT("Gloam"))) return { ESetPiece::MirrorHall };
		if (N.Contains(TEXT("Petrified"))) return { ESetPiece::ThroneRoom, ESetPiece::Library };
		if (N.Contains(TEXT("Heartstone"))) return { ESetPiece::HeartChamber };
		if (N.Contains(TEXT("Unmade"))) return { ESetPiece::BrokenStair, ESetPiece::CollapsedHall };
		return { ESetPiece::Storeroom };
	}

	bool HasMasonry(const FString& ThemeName)
	{
		return !(ThemeName.Contains(TEXT("Fungal")) || ThemeName.Contains(TEXT("Frost")) || ThemeName.Contains(TEXT("Crystal")) || ThemeName.Contains(TEXT("Rat"))
			|| ThemeName.Contains(TEXT("Gloam")) || ThemeName.Contains(TEXT("Heartstone")));
	}

	float LightScale(const FString& ThemeName)
	{
		return ThemeName.Contains(TEXT("Gloam")) ? 0.55f : 1.f;
	}

	TArray<TPair<EKind, float>> Kit(const FString& ThemeName, ERoomType RoomType)
	{
		TArray<TPair<EKind, float>> K;
		auto Add = [&K](EKind Kind, float W) { K.Add(TPair<EKind, float>(Kind, W)); };
		switch (RoomType)
		{
		case ERoomType::Treasure:
			Add(EKind::GoldPile, 3.f); Add(EKind::Candles, 1.5f); Add(EKind::Urn, 1.f); Add(EKind::Barrels, 0.5f);
			return K;
		case ERoomType::Shrine:
			Add(EKind::Candles, 3.f); Add(EKind::Urn, 1.f); Add(EKind::Bench, 1.f); Add(EKind::Shelf, 0.5f);
			return K;
		case ERoomType::Trader:
			Add(EKind::Barrels, 2.f); Add(EKind::Sacks, 2.f); Add(EKind::Table, 1.5f); Add(EKind::Shelf, 1.f); Add(EKind::Workbench, 0.6f); Add(EKind::Candles, 0.8f);
			return K;
		case ERoomType::Hidden:
			Add(EKind::Bookshelf, 2.f); Add(EKind::Candles, 2.f); Add(EKind::GoldPile, 0.6f); Add(EKind::Urn, 0.6f);
			return K;
		case ERoomType::Boss:
			Add(EKind::Brazier, 3.f); Add(EKind::Chains, 1.5f); Add(EKind::Rubble, 1.f); Add(EKind::Bones, 1.f);
			break;   // plus the theme's own below
		default:
			break;
		}
		const FString& N = ThemeName;
		if (N.Contains(TEXT("Crypt")))
		{
			Add(EKind::Sarcophagus, 1.5f); Add(EKind::SkullNiche, 1.f); Add(EKind::Candles, 1.5f); Add(EKind::Urn, 1.f); Add(EKind::Bones, 0.8f);
			Add(EKind::Chains, 0.6f); Add(EKind::BrokenColumn, 0.8f); Add(EKind::Rubble, 1.f); Add(EKind::Bench, 0.4f); Add(EKind::Shelf, 0.4f);
		}
		else if (N.Contains(TEXT("Fungal")))
		{
			Add(EKind::Mushrooms, 3.f); Add(EKind::Roots, 1.5f); Add(EKind::Stalagmites, 1.2f); Add(EKind::Rubble, 1.f); Add(EKind::Puddle, 0.8f);
			Add(EKind::Bones, 0.3f); Add(EKind::Barrels, 0.3f);
		}
		else if (N.Contains(TEXT("Rat")))
		{
			Add(EKind::Hay, 2.f); Add(EKind::Sacks, 2.f); Add(EKind::Barrels, 1.5f); Add(EKind::Bones, 0.8f); Add(EKind::Rubble, 1.2f);
			Add(EKind::Table, 0.5f); Add(EKind::Shelf, 0.6f); Add(EKind::Bench, 0.4f); Add(EKind::Candles, 0.5f);
		}
		else if (N.Contains(TEXT("Ember")))
		{
			Add(EKind::Anvil, 2.f); Add(EKind::Brazier, 2.f); Add(EKind::Workbench, 1.5f); Add(EKind::Barrels, 0.8f); Add(EKind::WeaponRack, 1.2f);
			Add(EKind::Chains, 1.f); Add(EKind::Rubble, 0.8f);
		}
		else if (N.Contains(TEXT("Frost")))
		{
			Add(EKind::Icicles, 2.5f); Add(EKind::Crystals, 1.5f); Add(EKind::Stalagmites, 1.2f); Add(EKind::Rubble, 1.f); Add(EKind::Barrels, 0.4f);
			Add(EKind::Bones, 0.4f);
		}
		else if (N.Contains(TEXT("Flooded")))
		{
			Add(EKind::Puddle, 3.f); Add(EKind::Rubble, 1.5f); Add(EKind::FallenColumn, 1.2f); Add(EKind::BrokenColumn, 1.2f); Add(EKind::Roots, 0.8f);
			Add(EKind::Barrels, 0.5f); Add(EKind::Urn, 0.5f);
		}
		else if (N.Contains(TEXT("Ossuary")))
		{
			Add(EKind::Bones, 3.f); Add(EKind::SkullNiche, 2.f); Add(EKind::Sarcophagus, 1.f); Add(EKind::Candles, 1.5f); Add(EKind::Urn, 0.6f);
			Add(EKind::Chains, 0.5f);
		}
		else if (N.Contains(TEXT("Crystal")))
		{
			Add(EKind::Crystals, 3.5f); Add(EKind::Stalagmites, 1.5f); Add(EKind::Puddle, 0.6f); Add(EKind::Rubble, 0.8f);
		}
		else if (N.Contains(TEXT("Cultist")))
		{
			Add(EKind::Altar, 1.5f); Add(EKind::Candles, 2.5f); Add(EKind::RitualCircle, 1.2f); Add(EKind::Chains, 1.2f); Add(EKind::Bookshelf, 1.f);
			Add(EKind::Brazier, 1.f); Add(EKind::SkullNiche, 0.6f); Add(EKind::Bench, 0.4f);
		}
		else if (N.Contains(TEXT("Overgrown")))
		{
			Add(EKind::Roots, 3.f); Add(EKind::Mushrooms, 1.f); Add(EKind::BrokenColumn, 1.2f); Add(EKind::FallenColumn, 1.f); Add(EKind::Urn, 0.5f);
			Add(EKind::Rubble, 1.f);
		}
		else if (N.Contains(TEXT("Engine")))
		{
			Add(EKind::Gearwork, 2.f); Add(EKind::Pipes, 2.f); Add(EKind::Piston, 1.2f); Add(EKind::Coil, 1.2f); Add(EKind::Scrap, 1.f);
			Add(EKind::Barrels, 0.6f); Add(EKind::Workbench, 0.6f); Add(EKind::Chains, 0.6f); Add(EKind::Anvil, 0.4f);
		}
		else if (N.Contains(TEXT("Gloam")))
		{
			Add(EKind::Basalt, 3.f); Add(EKind::Mirror, 1.2f); Add(EKind::Candles, 1.5f); Add(EKind::Ash, 1.5f); Add(EKind::Rubble, 0.6f);
			Add(EKind::Bones, 0.4f);
		}
		else if (N.Contains(TEXT("Petrified")))
		{
			Add(EKind::Statue, 2.5f); Add(EKind::Fountain, 0.8f); Add(EKind::BrokenColumn, 1.f); Add(EKind::Urn, 1.f); Add(EKind::Bench, 0.8f);
			Add(EKind::Candles, 0.8f); Add(EKind::Rubble, 0.5f);
		}
		else if (N.Contains(TEXT("Heartstone")))
		{
			Add(EKind::Veins, 3.f); Add(EKind::HeartMass, 1.2f); Add(EKind::Stalagmites, 1.5f); Add(EKind::Puddle, 1.f); Add(EKind::Bones, 0.8f);
		}
		else if (N.Contains(TEXT("Unmade")))
		{
			Add(EKind::FloatingStones, 2.5f); Add(EKind::BrokenArch, 1.2f); Add(EKind::Rubble, 1.5f); Add(EKind::FallenColumn, 0.8f); Add(EKind::BrokenColumn, 1.f);
			Add(EKind::Candles, 0.4f);
		}
		else
		{
			Add(EKind::Barrels, 1.f); Add(EKind::Shelf, 0.7f); Add(EKind::Bookshelf, 0.5f); Add(EKind::WeaponRack, 0.5f); Add(EKind::Candles, 1.f);
			Add(EKind::BrokenColumn, 0.6f); Add(EKind::Rubble, 1.f); Add(EKind::Chains, 0.5f);
		}
		if (RoomType == ERoomType::Start)
		{
			K.RemoveAll([](const TPair<EKind, float>& E) { return E.Key == EKind::RitualCircle || E.Key == EKind::Sarcophagus; });
		}
		return K;
	}

	FVector RotateBy(const FRotator& R, const FVector& V)
	{
		// Unreal's rotation matrix (yaw, then pitch, then roll), written out so it works the same everywhere.
		const double SP = FMath::Sin(FMath::DegreesToRadians(R.Pitch)), CP = FMath::Cos(FMath::DegreesToRadians(R.Pitch));
		const double SY = FMath::Sin(FMath::DegreesToRadians(R.Yaw)), CY = FMath::Cos(FMath::DegreesToRadians(R.Yaw));
		const double SR = FMath::Sin(FMath::DegreesToRadians(R.Roll)), CR = FMath::Cos(FMath::DegreesToRadians(R.Roll));
		const FVector AX(CP * CY, CP * SY, SP);
		const FVector AY(SR * SP * CY - CR * SY, SR * SP * SY + CR * CY, -SR * CP);
		const FVector AZ(-(CR * SP * CY + SR * SY), CY * SR - CR * SP * SY, CR * CP);
		return AX * V.X + AY * V.Y + AZ * V.Z;
	}

	FVector PlacePoint(const FVector& Local, const FVector& Location, float Yaw)
	{
		const float C = FMath::Cos(FMath::DegreesToRadians(Yaw)), S = FMath::Sin(FMath::DegreesToRadians(Yaw));
		return Location + FVector(Local.X * C - Local.Y * S, Local.X * S + Local.Y * C, Local.Z);
	}

	FTransform PlacePart(const FPart& Part, const FVector& Location, float Yaw)
	{
		// Turning the whole piece about Z adds to the part's yaw (yaw is applied last), and swings its position.
		const FRotator R(Part.Rotation.Pitch, Part.Rotation.Yaw + Yaw, Part.Rotation.Roll);
		return FTransform(R, PlacePoint(Part.Location, Location, Yaw), Part.Size / 100.0);
	}

	// ---- Building blocks ----------------------------------------------------------------------------

	namespace Build
	{
		struct FMaker
		{
			FProp& P;
			FPart& Add(EShape Shape, const FVector& At, const FVector& Size, const FLinearColor& Color, ESurface Surface, bool bSolid = false, const FRotator& Rot = FRotator::ZeroRotator)
			{
				FPart& Part = P.Parts.AddDefaulted_GetRef();
				Part.Shape = Shape;
				Part.Location = At;
				Part.Size = Size;
				Part.Color = Color;
				Part.Surface = Surface;
				Part.bSolid = bSolid;
				Part.Rotation = Rot;
				return Part;
			}
			void Box(const FVector& At, const FVector& Size, const FLinearColor& C, ESurface S, bool bSolid = false, const FRotator& R = FRotator::ZeroRotator) { Add(EShape::Cube, At, Size, C, S, bSolid, R); }
			void Cyl(const FVector& At, float Dia, float H, const FLinearColor& C, ESurface S, bool bSolid = false, const FRotator& R = FRotator::ZeroRotator) { Add(EShape::Cylinder, At, FVector(Dia, Dia, H), C, S, bSolid, R); }
			void Ball(const FVector& At, const FVector& Size, const FLinearColor& C, ESurface S, bool bSolid = false) { Add(EShape::Sphere, At, Size, C, S, bSolid); }
			/** A straight member from A to B: a box Thick wide and Deep tall, turned to follow the line. */
			void Line(const FVector& A, const FVector& B, float Thick, float Deep, const FLinearColor& C, ESurface S, float Overlap = 0.f)
			{
				const FVector D = B - A;
				const double Flat = FMath::Sqrt(D.X * D.X + D.Y * D.Y);
				const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
				const float Pitch = FMath::RadiansToDegrees(FMath::Atan2(D.Z, Flat));
				Box((A + B) * 0.5f, FVector(D.Size() + Overlap, Thick, Deep), C, S, false, FRotator(Pitch, Yaw, 0.f));
			}
			void Spike(const FVector& At, float Dia, float H, const FLinearColor& C, ESurface S, const FRotator& R = FRotator::ZeroRotator) { Add(EShape::Cone, At, FVector(Dia, Dia, H), C, S, false, R); }
			void Candle(const FVector& Base, float Dia, float H, const FStyle& St)
			{
				Cyl(Base + FVector(0, 0, H * 0.5f), Dia, H, St.Wax, ESurface::Plain);
				Add(EShape::Cone, Base + FVector(0, 0, H + 3.5f), FVector(Dia * 0.55f, Dia * 0.55f, 7.f), St.Flame, ESurface::Flame);
			}
			void Skull(const FVector& At, float Scale, const FStyle& St, float Yaw = 0.f)
			{
				Ball(At, FVector(17.f, 15.f, 16.f) * Scale, St.Bone, ESurface::Bone);
				const float C = FMath::Cos(FMath::DegreesToRadians(Yaw)), S = FMath::Sin(FMath::DegreesToRadians(Yaw));
				const FVector Fwd(C, S, 0.f);
				Box(At + Fwd * 4.f * Scale + FVector(0, 0, -7.f * Scale), FVector(9.f, 10.f, 5.f) * Scale, St.Bone, ESurface::Bone, false, FRotator(0, Yaw, 0));
			}
		};

		float R(float A, float B) { return FMath::FRandRange(A, B); }

		void Bookshelf(FMaker& M, const FStyle& S)
		{
			const float W = 160.f, D = 40.f, H = 210.f;
			M.P.HalfDepth = D * 0.5f; M.P.HalfWidth = W * 0.5f; M.P.bBlocks = true;
			for (float Y : { -W * 0.5f + 2.5f, W * 0.5f - 2.5f }) M.Box(FVector(0, Y, H * 0.5f), FVector(D, 5, H), S.Wood, ESurface::Wood, true);
			M.Box(FVector(-D * 0.5f + 1.5f, 0, H * 0.5f), FVector(3, W, H), S.DarkWood, ESurface::Wood, true);
			M.Box(FVector(1, 0, H + 3), FVector(D + 4, W + 6, 6), S.Wood, ESurface::Wood);
			const FLinearColor Covers[3] = { S.Cloth, S.DarkWood, S.Bone * 0.8f };
			for (int32 Shelf = 0; Shelf < 4; ++Shelf)
			{
				const float Z = 6.f + Shelf * 50.f;
				M.Box(FVector(0, 0, Z), FVector(D - 2, W - 8, 4), S.Wood, ESurface::Wood);
				float Y = -W * 0.5f + 7.f;
				while (Y < W * 0.5f - 9.f)
				{
					if (FMath::FRand() < 0.12f) { Y += R(8.f, 20.f); continue; }      // a gap
					const float T = R(3.5f, 7.f), BH = R(26.f, 40.f), BD = R(24.f, 30.f);
					const bool bLean = FMath::FRand() < 0.08f;
					M.Box(FVector(-D * 0.5f + 3.f + BD * 0.5f, Y + T * 0.5f, Z + 2.f + BH * 0.5f), FVector(BD, T, BH), Covers[FMath::RandRange(0, 2)], ESurface::Leather, false, FRotator(0, 0, bLean ? R(10.f, 18.f) : 0.f));
					Y += T + (bLean ? 6.f : 0.4f);
				}
				if (Shelf == 3 && FMath::FRand() < 0.4f) M.Skull(FVector(0, R(-50.f, 50.f), Z + 10.f), 1.f, S);
			}
		}

		void WeaponRack(FMaker& M, const FStyle& S)
		{
			const float W = 150.f;
			M.P.HalfDepth = 18.f; M.P.HalfWidth = W * 0.5f; M.P.bBlocks = true;
			for (float Y : { -W * 0.5f + 4.f, W * 0.5f - 4.f }) M.Box(FVector(-6, Y, 85), FVector(7, 7, 170), S.Wood, ESurface::Wood, true);
			for (float Z : { 28.f, 140.f }) M.Box(FVector(-6, 0, Z), FVector(6, W, 6), S.DarkWood, ESurface::Wood);
			const int32 Spears = FMath::RandRange(3, 6);
			for (int32 k = 0; k < Spears; ++k)
			{
				const float Y = -W * 0.5f + 18.f + k * (W - 36.f) / FMath::Max(1, Spears - 1);
				const float Lean = R(5.f, 9.f);
				const float Len = R(185.f, 215.f);
				const float Tilt = FMath::Sin(FMath::DegreesToRadians(Lean));
				M.Cyl(FVector(2.f - Tilt * Len * 0.5f, Y, Len * 0.5f), 3.5f, Len, S.Wood, ESurface::Wood, false, FRotator(Lean, 0, 0));
				M.Spike(FVector(2.f - Tilt * (Len + 8.f), Y, Len + 8.f), 6.f, 18.f, S.Iron, ESurface::Metal, FRotator(Lean, 0, 0));
			}
			if (FMath::FRand() < 0.6f)
			{
				M.Cyl(FVector(4, R(-30.f, 30.f), 92), 62.f, 5.f, S.Cloth, ESurface::Wood, false, FRotator(90, 0, 0));
				M.Ball(FVector(7, 0, 92), FVector(6, 14, 14), S.Iron, ESurface::Metal);
			}
		}

		void Shelf(FMaker& M, const FStyle& S)
		{
			const float W = R(110.f, 150.f);
			M.P.HalfDepth = 15.f; M.P.HalfWidth = W * 0.5f;
			const FLinearColor Clay(0.42f, 0.24f, 0.14f);
			for (float Z : { 110.f, 155.f })
			{
				M.Box(FVector(0, 0, Z), FVector(28, W, 4), S.Wood, ESurface::Wood);
				for (float Y : { -W * 0.35f, W * 0.35f }) M.Box(FVector(-6, Y, Z - 11), FVector(16, 4, 18), S.DarkWood, ESurface::Wood);
				float Y = -W * 0.5f + 12.f;
				while (Y < W * 0.5f - 12.f)
				{
					const float Dia = R(10.f, 18.f), H = R(14.f, 26.f);
					if (FMath::FRand() < 0.75f)
					{
						M.Cyl(FVector(0, Y, Z + 2.f + H * 0.5f), Dia, H, Clay, ESurface::Plain);
						M.Cyl(FVector(0, Y, Z + 2.f + H + 2.f), Dia * 0.6f, 4.f, Clay, ESurface::Plain);
					}
					Y += Dia + R(4.f, 14.f);
				}
			}
		}

		void Barrel(FMaker& M, const FStyle& S, const FVector& At, bool bOnSide, float Yaw)
		{
			const float Dia = 60.f, H = 86.f;
			const FRotator Rot = bOnSide ? FRotator(90, Yaw, 0) : FRotator::ZeroRotator;
			const FVector Axis = bOnSide ? FVector(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw)), 0) : FVector(0, 0, 1);
			const FVector C = At + FVector(0, 0, bOnSide ? Dia * 0.5f : H * 0.5f);
			M.Cyl(C, Dia, H, S.Wood, ESurface::Wood, true, Rot);
			M.Cyl(C, Dia * 0.94f, H * 0.82f, S.Wood, ESurface::Wood, false, Rot);   // the bulge between the hoops
			for (float T : { -0.36f, 0.36f }) M.Cyl(C + Axis * (H * T), Dia + 3.f, 5.f, S.Iron, ESurface::Metal, false, Rot);
			M.Cyl(C + Axis * (H * 0.5f), Dia * 0.86f, 1.5f, S.DarkWood, ESurface::Wood, false, Rot);
		}

		void Barrels(FMaker& M, const FStyle& S)
		{
			M.P.HalfDepth = 40.f; M.P.HalfWidth = 75.f; M.P.bBlocks = true;
			const int32 Count = FMath::RandRange(2, 4);
			const FVector Spots[4] = { FVector(-8, -38, 0), FVector(-6, 30, 0), FVector(26, -4, 0), FVector(-8, 0, 87) };
			for (int32 k = 0; k < Count; ++k)
			{
				const bool bTop = k == 3;
				Barrel(M, S, Spots[k] + FVector(R(-4.f, 4.f), R(-4.f, 4.f), 0), !bTop && k == 2 && FMath::FRand() < 0.4f, R(-30.f, 30.f) + 90.f);
				if (bTop) break;
			}
		}

		void Sarcophagus(FMaker& M, const FStyle& S)
		{
			const float W = 215.f, D = 92.f;
			M.P.HalfDepth = D * 0.5f + 6.f; M.P.HalfWidth = W * 0.5f + 6.f; M.P.bBlocks = true;
			M.Box(FVector(0, 0, 6), FVector(D + 12, W + 12, 12), S.DarkStone, ESurface::Stone, true);
			M.Box(FVector(0, 0, 44), FVector(D, W, 64), S.Stone, ESurface::Stone, true);
			const bool bAjar = FMath::FRand() < 0.3f;
			M.Box(FVector(bAjar ? 14.f : 0.f, bAjar ? 18.f : 0.f, 82), FVector(D + 8, W + 8, 12), S.Stone, ESurface::Stone, true, FRotator(0, bAjar ? 8.f : 0.f, 0));
			if (!bAjar)
			{
				// A worn effigy on the lid.
				M.Ball(FVector(0, -W * 0.36f, 95), FVector(24, 22, 14), S.Stone, ESurface::Stone);
				M.Box(FVector(0, 4, 93), FVector(36, W * 0.62f, 10), S.Stone, ESurface::Stone);
				M.Box(FVector(0, -20, 98), FVector(10, 18, 6), S.Stone, ESurface::Stone);        // hands folded
			}
			for (float Y : { -W * 0.3f, 0.f, W * 0.3f }) M.Box(FVector(D * 0.5f + 0.5f, Y, 44), FVector(2, 30, 40), S.DarkStone, ESurface::Stone);   // carved panels
		}

		void Altar(FMaker& M, const FStyle& S)
		{
			const float W = 165.f, D = 72.f, H = 96.f;
			M.P.HalfDepth = D * 0.5f + 8.f; M.P.HalfWidth = W * 0.5f + 8.f; M.P.bBlocks = true;
			M.Box(FVector(0, 0, 8), FVector(D + 16, W + 16, 16), S.DarkStone, ESurface::Stone, true);
			M.Box(FVector(0, 0, H * 0.5f), FVector(D, W, H - 10), S.Stone, ESurface::Stone, true);
			M.Box(FVector(0, 0, H), FVector(D + 14, W + 14, 10), S.Stone, ESurface::Stone, true);
			M.Box(FVector(D * 0.5f + 8.f, 0, H - 30), FVector(1.5f, 44, 62), S.Cloth, ESurface::Cloth);       // runner down the front
			M.Box(FVector(0, 0, H + 5.5f), FVector(D + 15, 44, 1.5f), S.Cloth, ESurface::Cloth);
			M.Cyl(FVector(0, 0, H + 12), 30.f, 10.f, S.Iron, ESurface::Metal);                                  // a bowl
			for (int32 k = 0; k < FMath::RandRange(3, 6); ++k) M.Candle(FVector(R(-25.f, 25.f), (FMath::RandBool() ? 1 : -1) * R(30.f, 72.f), H + 5.f), R(4.f, 7.f), R(10.f, 26.f), S);
			FPropLight& L = M.P.Lights.AddDefaulted_GetRef();
			L.Location = FVector(30, 0, H + 60); L.Color = S.Flame; L.Candelas = 90.f; L.Radius = 650.f;
		}

		void Bench(FMaker& M, const FStyle& S)
		{
			const float W = R(140.f, 180.f);
			M.P.HalfDepth = 20.f; M.P.HalfWidth = W * 0.5f; M.P.bBlocks = true;
			M.Box(FVector(0, 0, 44), FVector(36, W, 6), S.Wood, ESurface::Wood, true);
			for (float Y : { -W * 0.38f, W * 0.38f }) M.Box(FVector(0, Y, 21), FVector(30, 6, 42), S.DarkWood, ESurface::Wood, true);
			M.Box(FVector(0, 0, 14), FVector(6, W * 0.76f, 6), S.DarkWood, ESurface::Wood);
		}

		void Workbench(FMaker& M, const FStyle& S)
		{
			const float W = 175.f, D = 72.f;
			M.P.HalfDepth = D * 0.5f; M.P.HalfWidth = W * 0.5f; M.P.bBlocks = true;
			M.Box(FVector(0, 0, 86), FVector(D, W, 8), S.Wood, ESurface::Wood, true);
			for (float X : { -D * 0.38f, D * 0.38f }) for (float Y : { -W * 0.42f, W * 0.42f }) M.Box(FVector(X, Y, 41), FVector(8, 8, 82), S.DarkWood, ESurface::Wood, true);
			M.Box(FVector(0, 0, 24), FVector(D - 12, W - 20, 4), S.DarkWood, ESurface::Wood);
			// Tools: a hammer, tongs, a few ingots.
			M.Box(FVector(6, -30, 91.5f), FVector(4, 34, 3), S.Wood, ESurface::Wood, false, FRotator(0, 12, 0));
			M.Box(FVector(8, -48, 93), FVector(10, 7, 6), S.Iron, ESurface::Metal, false, FRotator(0, 12, 0));
			M.Box(FVector(-4, 20, 91), FVector(3, 44, 2), S.Iron, ESurface::Metal, false, FRotator(0, -8, 0));
			for (int32 k = 0; k < 3; ++k) M.Box(FVector(-14 + k * 2, 52 + k * 3, 92 + k * 3), FVector(10, 22, 5), S.Iron, ESurface::Metal, false, FRotator(0, 80 + k * 6, 0));
		}

		void SkullNiche(FMaker& M, const FStyle& S)
		{
			M.P.HalfDepth = 10.f; M.P.HalfWidth = 45.f;
			const float Z = R(100.f, 150.f);
			M.Box(FVector(-8, 0, Z), FVector(4, 70, 52), S.DarkStone * 0.5f, ESurface::Stone);
			M.Box(FVector(0, 0, Z + 30), FVector(20, 86, 10), S.Stone, ESurface::Stone);
			M.Box(FVector(0, 0, Z - 30), FVector(24, 86, 10), S.Stone, ESurface::Stone);
			for (float Y : { -38.f, 38.f }) M.Box(FVector(0, Y, Z), FVector(20, 10, 50), S.Stone, ESurface::Stone);
			const int32 Skulls = FMath::RandRange(1, 3);
			for (int32 k = 0; k < Skulls; ++k) M.Skull(FVector(-1, -18.f + k * 18.f + R(-3.f, 3.f), Z - 17.f), 1.f, S, R(-25.f, 25.f));
		}

		void Brazier(FMaker& M, const FStyle& S)
		{
			M.P.HalfDepth = 40.f; M.P.HalfWidth = 40.f; M.P.bBlocks = true;
			for (int32 k = 0; k < 3; ++k)
			{
				const float A = k * 120.f;
				const FVector Out(FMath::Cos(FMath::DegreesToRadians(A)), FMath::Sin(FMath::DegreesToRadians(A)), 0);
				M.Box(Out * 18.f + FVector(0, 0, 36), FVector(5, 5, 76), S.Iron, ESurface::Metal, true, FRotator(-12, A, 0));
			}
			M.Cyl(FVector(0, 0, 76), 72.f, 18.f, S.Iron, ESurface::Metal, true);
			M.Cyl(FVector(0, 0, 87), 76.f, 4.f, S.Iron, ESurface::Metal);
			M.Cyl(FVector(0, 0, 86), 62.f, 4.f, S.Ember, ESurface::Flame);
			for (int32 k = 0; k < 4; ++k) M.Ball(FVector(R(-18.f, 18.f), R(-18.f, 18.f), 89), FVector(R(10.f, 18.f)), S.Ember * 0.7f, ESurface::Stone);   // charcoal
			M.Spike(FVector(0, 0, 106), 30.f, 34.f, S.Flame, ESurface::Flame);
			M.Spike(FVector(8, -10, 104), 24.f, 30.f, S.Flame, ESurface::Flame);
			M.Spike(FVector(-9, 9, 103), 22.f, 26.f, S.Flame, ESurface::Flame);
			M.Spike(FVector(0, 0, 100), 14.f, 20.f, FMath::Lerp(S.Flame, FLinearColor(1.f, 0.95f, 0.75f), 0.5f), ESurface::Flame);   // the hot core
			for (int32 k = 0; k < 4; ++k) M.Ball(FVector(R(-12.f, 12.f), R(-12.f, 12.f), 118), FVector(2.2f), S.Flame, ESurface::Flame);   // sparks
			FPropLight& L = M.P.Lights.AddDefaulted_GetRef();
			L.Location = FVector(0, 0, 140); L.Color = S.Flame; L.Candelas = 220.f; L.Radius = 900.f;
		}

		void Candles(FMaker& M, const FStyle& S)
		{
			M.P.HalfDepth = 30.f; M.P.HalfWidth = 30.f;
			const int32 Count = FMath::RandRange(5, 11);
			for (int32 k = 0; k < Count; ++k)
			{
				const float A = R(0.f, 360.f), D = R(0.f, 26.f);
				const FVector At(FMath::Cos(FMath::DegreesToRadians(A)) * D, FMath::Sin(FMath::DegreesToRadians(A)) * D, 0);
				const float Dia = R(4.f, 8.f);
				M.Cyl(At + FVector(0, 0, 0.5f), Dia * 2.4f, 1.f, S.Wax, ESurface::Plain);   // a puddle of wax
				M.Candle(At, Dia, R(8.f, 38.f), S);
			}
			FPropLight& L = M.P.Lights.AddDefaulted_GetRef();
			L.Location = FVector(0, 0, 60); L.Color = S.Flame; L.Candelas = 50.f; L.Radius = 420.f;
		}

		void Column(FMaker& M, const FStyle& S, float ShaftH, bool bBroken)
		{
			M.Box(FVector(0, 0, 15), FVector(100, 100, 30), S.DarkStone, ESurface::Stone, true);
			M.Cyl(FVector(0, 0, 37), 88.f, 14.f, S.Stone, ESurface::Stone, true);
			M.Cyl(FVector(0, 0, 44 + ShaftH * 0.5f), 70.f, ShaftH, S.Stone, ESurface::Stone, true);
			if (bBroken)
			{
				// A jagged top: chunks sticking up at angles.
				for (int32 k = 0; k < 3; ++k)
				{
					const float A = k * 120.f + R(-20.f, 20.f);
					const FVector Out(FMath::Cos(FMath::DegreesToRadians(A)), FMath::Sin(FMath::DegreesToRadians(A)), 0);
					M.Box(Out * 16.f + FVector(0, 0, 44 + ShaftH + R(4.f, 14.f)), FVector(R(26.f, 36.f), R(22.f, 30.f), R(18.f, 34.f)), S.Stone, ESurface::Stone, false, FRotator(R(-25.f, 25.f), A, R(-25.f, 25.f)));
				}
			}
		}

		void RubbleAround(FMaker& M, const FStyle& S, float Reach, int32 Count, float MaxSize)
		{
			for (int32 k = 0; k < Count; ++k)
			{
				const float A = R(0.f, 360.f), D = R(0.f, Reach);
				const float Sz = R(MaxSize * 0.3f, MaxSize);
				M.Box(FVector(FMath::Cos(FMath::DegreesToRadians(A)) * D, FMath::Sin(FMath::DegreesToRadians(A)) * D, Sz * 0.3f),
					FVector(Sz, Sz * R(0.6f, 1.f), Sz * R(0.5f, 0.9f)), FMath::RandBool() ? S.Stone : S.DarkStone, ESurface::Stone, false,
					FRotator(R(-30.f, 30.f), R(0.f, 90.f), R(-30.f, 30.f)));
			}
		}

		void BrokenColumn(FMaker& M, const FStyle& S)
		{
			M.P.HalfDepth = 55.f; M.P.HalfWidth = 55.f; M.P.bBlocks = true;
			Column(M, S, R(110.f, 230.f), true);
			RubbleAround(M, S, 90.f, FMath::RandRange(3, 6), 32.f);
		}

		void FallenColumn(FMaker& M, const FStyle& S)
		{
			M.P.HalfDepth = 50.f; M.P.HalfWidth = 150.f; M.P.bBlocks = true;
			float Y = -120.f;
			for (int32 k = 0; k < FMath::RandRange(2, 3); ++k)
			{
				const float L = R(70.f, 120.f);
				M.Cyl(FVector(R(-6.f, 6.f), Y + L * 0.5f, 34), 68.f, L, S.Stone, ESurface::Stone, true, FRotator(0, R(-6.f, 6.f), 90));
				Y += L + R(4.f, 14.f);
			}
			M.Box(FVector(R(-10.f, 10.f), Y + 30.f, 40), FVector(86, 86, 38), S.Stone, ESurface::Stone, true, FRotator(R(-20.f, 20.f), R(0.f, 45.f), 80));
			RubbleAround(M, S, 110.f, FMath::RandRange(3, 7), 26.f);
		}

		void Urn(FMaker& M, const FStyle& S)
		{
			M.P.HalfDepth = 30.f; M.P.HalfWidth = 30.f; M.P.bBlocks = true;
			const FLinearColor Clay(0.42f, 0.24f, 0.14f);
			const bool bPlinth = FMath::FRand() < 0.6f;
			const float Base = bPlinth ? 60.f : 0.f;
			if (bPlinth) M.Box(FVector(0, 0, 30), FVector(54, 54, 60), S.Stone, ESurface::Stone, true);
			M.Ball(FVector(0, 0, Base + 30), FVector(50, 50, 58), Clay, ESurface::Plain, true);
			M.Cyl(FVector(0, 0, Base + 62), 24.f, 16.f, Clay, ESurface::Plain);
			M.Cyl(FVector(0, 0, Base + 71), 32.f, 5.f, Clay, ESurface::Plain);
			M.Cyl(FVector(0, 0, Base + 3), 30.f, 6.f, Clay, ESurface::Plain);
		}

		void Anvil(FMaker& M, const FStyle& S)
		{
			M.P.HalfDepth = 35.f; M.P.HalfWidth = 45.f; M.P.bBlocks = true;
			M.Cyl(FVector(0, 0, 26), 56.f, 52.f, S.DarkWood, ESurface::Wood, true);
			M.Box(FVector(0, 0, 58), FVector(22, 34, 12), S.Iron, ESurface::Metal, true);                  // waist
			M.Box(FVector(0, -6, 70), FVector(32, 62, 14), S.Iron, ESurface::Metal, true);                 // face
			M.Spike(FVector(0, 38, 70), 22.f, 30.f, S.Iron, ESurface::Metal, FRotator(0, 0, -90));          // horn
			M.Box(FVector(4, -18, 79), FVector(4, 32, 3), S.Wood, ESurface::Wood, false, FRotator(0, 20, 0));   // hammer
			M.Box(FVector(8, -32, 80), FVector(9, 7, 7), S.Iron, ESurface::Metal, false, FRotator(0, 20, 0));
		}

		void Table(FMaker& M, const FStyle& S)
		{
			const float W = 170.f, D = 90.f;
			M.P.HalfDepth = D * 0.5f + 35.f; M.P.HalfWidth = W * 0.5f + 10.f; M.P.bBlocks = true;
			M.Box(FVector(0, 0, 76), FVector(D, W, 7), S.Wood, ESurface::Wood, true);
			for (float X : { -D * 0.4f, D * 0.4f }) for (float Y : { -W * 0.42f, W * 0.42f }) M.Box(FVector(X, Y, 36), FVector(8, 8, 72), S.DarkWood, ESurface::Wood, true);
			const FLinearColor Clay(0.42f, 0.24f, 0.14f);
			for (int32 k = 0; k < FMath::RandRange(2, 4); ++k) M.Cyl(FVector(R(-30.f, 30.f), R(-70.f, 70.f), 86), 9.f, 12.f, FMath::RandBool() ? Clay : S.Iron, FMath::RandBool() ? ESurface::Plain : ESurface::Metal);
			M.Cyl(FVector(R(-20.f, 20.f), R(-40.f, 40.f), 80.5f), 24.f, 1.5f, S.Iron, ESurface::Metal);
			if (FMath::FRand() < 0.5f) M.Candle(FVector(0, R(-20.f, 20.f), 79.5f), 6.f, 14.f, S);
			for (float X : { -D * 0.5f - 25.f, D * 0.5f + 25.f })
			{
				if (FMath::FRand() < 0.3f) continue;
				M.Box(FVector(X, 0, 44), FVector(32, W - 20, 5), S.Wood, ESurface::Wood, true);
				for (float Y : { -W * 0.35f, W * 0.35f }) M.Box(FVector(X, Y, 21), FVector(26, 6, 42), S.DarkWood, ESurface::Wood, true);
			}
		}

		void RitualCircle(FMaker& M, const FStyle& S)
		{
			M.P.HalfDepth = 135.f; M.P.HalfWidth = 135.f;
			const float Rad = 115.f;
			const FLinearColor Paint = S.Cloth * 0.8f;
			for (int32 k = 0; k < 28; ++k)
			{
				const float A = k * 360.f / 28.f;
				const FVector At(FMath::Cos(FMath::DegreesToRadians(A)) * Rad, FMath::Sin(FMath::DegreesToRadians(A)) * Rad, 1.6f);   // (over any flagstone)
				M.Box(At, FVector(4, 27, 1), Paint, ESurface::Plain, false, FRotator(0, A, 0));
			}
			for (int32 k = 0; k < 5; ++k)   // a star
			{
				const float A0 = k * 72.f, A1 = A0 + 144.f;
				const FVector P0(FMath::Cos(FMath::DegreesToRadians(A0)) * Rad * 0.92f, FMath::Sin(FMath::DegreesToRadians(A0)) * Rad * 0.92f, 1.7f);
				const FVector P1(FMath::Cos(FMath::DegreesToRadians(A1)) * Rad * 0.92f, FMath::Sin(FMath::DegreesToRadians(A1)) * Rad * 0.92f, 1.7f);
				const FVector Mid = (P0 + P1) * 0.5f;
				const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(P1.Y - P0.Y, P1.X - P0.X));
				M.Box(Mid, FVector(FVector::Dist(P0, P1), 4, 1), Paint, ESurface::Plain, false, FRotator(0, Yaw, 0));
			}
			for (int32 k = 0; k < 5; ++k)
			{
				const float A = k * 72.f;
				M.Candle(FVector(FMath::Cos(FMath::DegreesToRadians(A)) * (Rad + 14.f), FMath::Sin(FMath::DegreesToRadians(A)) * (Rad + 14.f), 0), 7.f, R(16.f, 30.f), S);
			}
			M.Skull(FVector(0, 0, 8), 1.1f, S, R(0.f, 360.f));
		}

		void Well(FMaker& M, const FStyle& S)
		{
			M.P.HalfDepth = 95.f; M.P.HalfWidth = 95.f; M.P.bBlocks = true;
			for (int32 k = 0; k < 14; ++k)
			{
				const float A = k * 360.f / 14.f;
				const FVector At(FMath::Cos(FMath::DegreesToRadians(A)) * 72.f, FMath::Sin(FMath::DegreesToRadians(A)) * 72.f, 36.f);
				M.Box(At, FVector(28, 36, 72), FMath::RandBool() ? S.Stone : S.DarkStone, ESurface::Stone, true, FRotator(0, A, 0));
			}
			M.Cyl(FVector(0, 0, 50), 124.f, 2.f, S.Water, ESurface::Water);
			for (float Y : { -88.f, 88.f }) M.Box(FVector(0, Y, 110), FVector(10, 10, 150), S.Wood, ESurface::Wood, true);
			M.Cyl(FVector(0, 0, 175), 9.f, 186.f, S.Wood, ESurface::Wood, false, FRotator(0, 0, 90));
			M.Box(FVector(0, 0, 140), FVector(1.5f, 1.5f, 70), S.Straw, ESurface::Cloth);
			M.Cyl(FVector(0, 0, 100), 26.f, 24.f, S.Wood, ESurface::Wood);
		}

		void Rubble(FMaker& M, const FStyle& S)
		{
			M.P.HalfDepth = 60.f; M.P.HalfWidth = 60.f;
			RubbleAround(M, S, 70.f, FMath::RandRange(6, 11), 48.f);
		}

		void Bones(FMaker& M, const FStyle& S)
		{
			M.P.HalfDepth = 60.f; M.P.HalfWidth = 60.f;
			const int32 Count = FMath::RandRange(10, 20);
			for (int32 k = 0; k < Count; ++k)
			{
				const float A = R(0.f, 360.f), D = R(0.f, 55.f);
				const float L = R(22.f, 46.f);
				const FVector At(FMath::Cos(FMath::DegreesToRadians(A)) * D, FMath::Sin(FMath::DegreesToRadians(A)) * D, R(3.f, 12.f) * (1.f - D / 70.f) + 3.f);
				M.Cyl(At, R(4.f, 6.5f), L, S.Bone, ESurface::Bone, false, FRotator(R(70.f, 110.f), R(0.f, 360.f), 0));
			}
			for (int32 k = 0; k < FMath::RandRange(2, 4); ++k)
			{
				const float A = R(0.f, 360.f), D = R(0.f, 40.f);
				M.Skull(FVector(FMath::Cos(FMath::DegreesToRadians(A)) * D, FMath::Sin(FMath::DegreesToRadians(A)) * D, 14.f), 1.f, S, R(0.f, 360.f));
			}
		}

		void Mushrooms(FMaker& M, const FStyle& S)
		{
			M.P.HalfDepth = 70.f; M.P.HalfWidth = 70.f;
			const int32 Count = FMath::RandRange(4, 9);
			for (int32 k = 0; k < Count; ++k)
			{
				const bool bBig = k == 0 || FMath::FRand() < 0.25f;
				const float H = bBig ? R(70.f, 140.f) : R(14.f, 45.f);
				const float A = R(0.f, 360.f), D = k == 0 ? 0.f : R(20.f, 65.f);
				const FVector At(FMath::Cos(FMath::DegreesToRadians(A)) * D, FMath::Sin(FMath::DegreesToRadians(A)) * D, 0);
				const float Lean = R(-10.f, 10.f);
				M.Cyl(At + FVector(0, 0, H * 0.5f), H * R(0.12f, 0.18f), H, S.Bone * 0.9f, ESurface::Skin, false, FRotator(Lean, A, 0));
				const float Cap = H * R(0.6f, 0.9f);
				M.Ball(At + FVector(-FMath::Sin(FMath::DegreesToRadians(Lean)) * H, 0, H), FVector(Cap, Cap, Cap * 0.38f), S.Plant, ESurface::Plain);
			}
		}

		void Crystals(FMaker& M, const FStyle& S)
		{
			M.P.HalfDepth = 70.f; M.P.HalfWidth = 70.f;
			RubbleAround(M, S, 50.f, 4, 40.f);
			const int32 Count = FMath::RandRange(5, 10);
			for (int32 k = 0; k < Count; ++k)
			{
				const float H = k == 0 ? R(110.f, 170.f) : R(30.f, 110.f);
				const float W = H * R(0.14f, 0.22f);
				const float A = R(0.f, 360.f), D = k == 0 ? 0.f : R(10.f, 55.f);
				const FVector At(FMath::Cos(FMath::DegreesToRadians(A)) * D, FMath::Sin(FMath::DegreesToRadians(A)) * D, H * 0.38f);
				const FRotator Rot(R(-28.f, 28.f) * (k ? 1.f : 0.3f), R(0.f, 360.f), R(-28.f, 28.f) * (k ? 1.f : 0.3f));
				M.Box(At, FVector(W, W, H * 0.8f), S.Crystal, ESurface::Plain, false, Rot);
				M.Spike(At + RotateBy(Rot, FVector(0, 0, H * 0.4f + W * 0.35f)), W * 1.35f, W * 0.7f, S.Crystal, ESurface::Plain, Rot);
			}
			FPropLight& L = M.P.Lights.AddDefaulted_GetRef();
			L.Location = FVector(0, 0, 90); L.Color = S.Crystal; L.Candelas = 60.f; L.Radius = 500.f;
		}

		void Hay(FMaker& M, const FStyle& S)
		{
			M.P.HalfDepth = 70.f; M.P.HalfWidth = 70.f;
			// Loose heaps of straw, one leaning on another, with stalks strewn about.
			M.Ball(FVector(-10, 0, 14), FVector(R(110.f, 140.f), R(90.f, 120.f), R(70.f, 90.f)), S.Straw, ESurface::Hair);
			for (int32 k = 0; k < FMath::RandRange(2, 3); ++k)
			{
				const float A = R(0.f, 360.f), D = R(35.f, 55.f), Sz = R(55.f, 85.f);
				M.Ball(FVector(FMath::Cos(FMath::DegreesToRadians(A)) * D, FMath::Sin(FMath::DegreesToRadians(A)) * D, 6), FVector(Sz, Sz * R(0.7f, 1.f), Sz * 0.55f), S.Straw * 0.9f, ESurface::Hair);
			}
			for (int32 k = 0; k < 22; ++k)
				M.Box(FVector(R(-90.f, 90.f), R(-90.f, 90.f), 1), FVector(R(14.f, 30.f), 1.5f, 1.f), S.Straw, ESurface::Hair, false, FRotator(0, R(0.f, 180.f), 0));
			if (FMath::FRand() < 0.5f) M.Box(FVector(R(30.f, 50.f), R(-40.f, 40.f), 2), FVector(4, 90, 3), S.Wood, ESurface::Wood, false, FRotator(R(-6.f, 6.f), R(0.f, 180.f), 0));   // a pitchfork handle
		}

		void Sacks(FMaker& M, const FStyle& S)
		{
			M.P.HalfDepth = 55.f; M.P.HalfWidth = 65.f;
			const FLinearColor Burlap(0.36f, 0.28f, 0.17f);
			const int32 Count = FMath::RandRange(3, 5);
			for (int32 k = 0; k < Count; ++k)
			{
				const bool bTop = k >= 3;
				const FVector At(R(-25.f, 25.f), -45.f + (k % 3) * 45.f + R(-6.f, 6.f), bTop ? 52.f : 26.f);
				const float Lean = R(-14.f, 14.f);
				M.Add(EShape::Sphere, At, FVector(46, 40, 64), Burlap, ESurface::Cloth, false, FRotator(bTop ? 80.f : Lean, R(0.f, 180.f), 0));
				if (!bTop) M.Ball(At + FVector(0, 0, 33), FVector(14, 14, 10), Burlap, ESurface::Cloth);
			}
		}

		void Stalagmites(FMaker& M, const FStyle& S)
		{
			M.P.HalfDepth = 70.f; M.P.HalfWidth = 70.f;
			for (int32 k = 0; k < FMath::RandRange(3, 7); ++k)
			{
				const float H = k == 0 ? R(120.f, 200.f) : R(35.f, 120.f);
				const float A = R(0.f, 360.f), D = k == 0 ? 0.f : R(20.f, 65.f);
				M.Spike(FVector(FMath::Cos(FMath::DegreesToRadians(A)) * D, FMath::Sin(FMath::DegreesToRadians(A)) * D, H * 0.5f), H * R(0.3f, 0.42f), H,
					FMath::RandBool() ? S.Stone : S.DarkStone, ESurface::Stone, FRotator(R(-6.f, 6.f), 0, R(-6.f, 6.f)));
			}
		}

		void GoldPile(FMaker& M, const FStyle& S)
		{
			M.P.HalfDepth = 60.f; M.P.HalfWidth = 60.f;
			// A heap of coin: a few overlapping mounds, the biggest in the middle.
			M.Ball(FVector(0, 0, 6), FVector(R(80.f, 100.f), R(70.f, 90.f), R(46.f, 56.f)), S.Gold, ESurface::Metal);
			for (int32 k = 0; k < 4; ++k)
			{
				const float A = k * 90.f + R(-30.f, 30.f), D = R(22.f, 38.f);
				M.Ball(FVector(FMath::Cos(FMath::DegreesToRadians(A)) * D, FMath::Sin(FMath::DegreesToRadians(A)) * D, 3), FVector(R(40.f, 60.f), R(36.f, 54.f), R(18.f, 28.f)), S.Gold, ESurface::Metal);
			}
			// Spilled coins, some standing in little stacks.
			for (int32 k = 0; k < 18; ++k)
				M.Cyl(FVector(R(-80.f, 80.f), R(-80.f, 80.f), 0.8f), 6.f, 1.2f, S.Gold, ESurface::Metal, false, FRotator(R(-10.f, 10.f), 0, R(-10.f, 10.f)));
			for (int32 k = 0; k < 3; ++k)
			{
				const FVector At(R(-70.f, 70.f), R(-70.f, 70.f), 0);
				const int32 H = FMath::RandRange(3, 8);
				for (int32 c = 0; c < H; ++c) M.Cyl(At + FVector(R(-0.6f, 0.6f), R(-0.6f, 0.6f), 1.f + c * 1.3f), 6.f, 1.2f, S.Gold, ESurface::Metal);
			}
			// A goblet and a little casket.
			M.Cyl(FVector(36, -30, 26), 10.f, 14.f, S.Gold, ESurface::Metal);
			M.Cyl(FVector(36, -30, 15), 3.5f, 10.f, S.Gold, ESurface::Metal);
			M.Cyl(FVector(36, -30, 10), 9.f, 2.f, S.Gold, ESurface::Metal);
			M.Box(FVector(-38, 30, 12), FVector(34, 22, 22), S.DarkWood, ESurface::Wood, false, FRotator(0, 25, 0));
			M.Box(FVector(-38, 30, 24), FVector(36, 24, 4), S.Gold, ESurface::Metal, false, FRotator(0, 25, 0));
		}

		void Chains(FMaker& M, const FStyle& S, float WallHeight)
		{
			M.P.HalfDepth = 8.f; M.P.HalfWidth = 50.f;
			const int32 Count = FMath::RandRange(1, 3);
			for (int32 c = 0; c < Count; ++c)
			{
				const float Y = -36.f + c * 36.f + R(-6.f, 6.f);
				const float Top = WallHeight - R(50.f, 90.f);
				M.Box(FVector(-6, Y, Top + 6), FVector(4, 14, 14), S.Iron, ESurface::Metal);
				const int32 Links = FMath::RandRange(8, 16);
				for (int32 k = 0; k < Links; ++k)
				{
					M.Cyl(FVector(0, Y, Top - k * 8.f), 7.f, 10.f, S.Iron, ESurface::Metal, false, FRotator(0, (k & 1) ? 90.f : 0.f, 90));
				}
				if (FMath::FRand() < 0.6f) M.Cyl(FVector(0, Y, Top - Links * 8.f - 6.f), 14.f, 5.f, S.Iron, ESurface::Metal, false, FRotator(0, 0, 90));   // shackle
			}
		}

		void Icicles(FMaker& M, const FStyle& S, float WallHeight)
		{
			M.P.HalfDepth = 10.f; M.P.HalfWidth = 90.f;
			M.Box(FVector(-2, 0, WallHeight - 34), FVector(14, 180, 10), S.Crystal, ESurface::Plain);
			for (int32 k = 0; k < FMath::RandRange(6, 14); ++k)
			{
				const float L = R(18.f, 85.f);
				M.Spike(FVector(R(-3.f, 4.f), R(-85.f, 85.f), WallHeight - 38.f - L * 0.5f), L * R(0.18f, 0.28f), L, S.Crystal, ESurface::Plain, FRotator(180, 0, 0));
			}
		}

		void Roots(FMaker& M, const FStyle& S, float WallHeight)
		{
			M.P.HalfDepth = 14.f; M.P.HalfWidth = 80.f;
			for (int32 k = 0; k < FMath::RandRange(3, 6); ++k)
			{
				float Z = WallHeight - 30.f, Y = R(-70.f, 70.f);
				const float Thick = R(6.f, 13.f);
				for (int32 Seg = 0; Seg < FMath::RandRange(3, 6) && Z > 20.f; ++Seg)
				{
					const float L = R(50.f, 90.f), Swing = R(-30.f, 30.f);
					const float NY = Y + FMath::Sin(FMath::DegreesToRadians(Swing)) * L;
					const float NZ = Z - FMath::Cos(FMath::DegreesToRadians(Swing)) * L;
					M.Cyl(FVector(-2, (Y + NY) * 0.5f, (Z + NZ) * 0.5f), Thick * (1.f - Seg * 0.12f), L + 6.f, S.DarkWood, ESurface::Wood, false, FRotator(0, 0, Swing));
					Y = NY; Z = NZ;
				}
			}
			for (int32 k = 0; k < 10; ++k) M.Ball(FVector(R(0.f, 6.f), R(-80.f, 80.f), R(60.f, WallHeight - 40.f)), FVector(R(8.f, 16.f), R(14.f, 26.f), R(10.f, 18.f)), S.Plant, ESurface::Plain);
		}

		void Pilaster(FMaker& M, const FStyle& S, float WallHeight)
		{
			M.P.HalfDepth = 17.f; M.P.HalfWidth = 38.f;
			M.Box(FVector(-2, 0, 18), FVector(34, 76, 36), S.DarkStone, ESurface::Stone, true);
			M.Box(FVector(-5, 0, WallHeight * 0.5f), FVector(24, 54, WallHeight - 70), S.Stone, ESurface::Stone, true);
			M.Box(FVector(-1, 0, WallHeight - 52), FVector(32, 72, 14), S.Stone, ESurface::Stone);
			M.Box(FVector(1, 0, WallHeight - 40), FVector(36, 80, 12), S.DarkStone, ESurface::Stone);
		}

		void Puddle(FMaker& M, const FStyle& S)
		{
			M.P.HalfDepth = 110.f; M.P.HalfWidth = 110.f;
			for (int32 k = 0; k < FMath::RandRange(2, 4); ++k)
			{
				const float D = R(70.f, 200.f);
				M.Add(EShape::Cylinder, FVector(R(-50.f, 50.f), R(-50.f, 50.f), 1.6f + k * 0.15f), FVector(D, D * R(0.6f, 1.f), 0.6f), S.Water, ESurface::Water, false, FRotator(0, R(0.f, 180.f), 0));   // (over any flagstone, whose top is at 1.2)
			}
		}
	}

	namespace Build
	{
		void Lectern(FMaker& M, const FStyle& S)
		{
			M.P.HalfDepth = 28.f; M.P.HalfWidth = 30.f; M.P.bBlocks = true;
			M.Box(FVector(0, 0, 4), FVector(46, 46, 8), S.DarkWood, ESurface::Wood, true);
			M.Box(FVector(0, 0, 55), FVector(12, 12, 96), S.Wood, ESurface::Wood, true);
			M.Box(FVector(0, 0, 108), FVector(44, 56, 4), S.Wood, ESurface::Wood, false, FRotator(-20, 0, 0));            // the sloping desk
			M.Box(FVector(1, 0, 112), FVector(30, 44, 4), S.Bone * 0.95f, ESurface::Cloth, false, FRotator(-20, 0, 0));   // an open book
			M.Box(FVector(1, 0, 113.5f), FVector(31, 1.5f, 3), S.Cloth, ESurface::Leather, false, FRotator(-20, 0, 0));    // its spine
			if (FMath::FRand() < 0.6f) M.Candle(FVector(-14, 22, 106), 5.f, 12.f, S);
		}

		void ArmourStand(FMaker& M, const FStyle& S)
		{
			M.P.HalfDepth = 25.f; M.P.HalfWidth = 30.f; M.P.bBlocks = true;
			M.Box(FVector(0, 0, 4), FVector(40, 40, 8), S.DarkWood, ESurface::Wood, true);
			M.Cyl(FVector(0, 0, 80), 7.f, 150.f, S.Wood, ESurface::Wood, true);
			M.Box(FVector(0, 0, 140), FVector(6, 56, 6), S.Wood, ESurface::Wood);                                           // shoulders
			const FLinearColor Steel(0.45f, 0.46f, 0.5f);
			M.Ball(FVector(2, 0, 118), FVector(30, 46, 54), Steel, ESurface::Metal, true);                                 // breastplate
			for (float Y : { -24.f, 24.f }) M.Ball(FVector(0, Y, 140), FVector(20, 18, 14), Steel, ESurface::Metal);       // pauldrons
			M.Box(FVector(2, 0, 90), FVector(28, 40, 12), S.Iron, ESurface::Metal);                                          // fauld
			if (FMath::FRand() < 0.7f)
			{
				M.Ball(FVector(0, 0, 166), FVector(24, 22, 26), Steel, ESurface::Metal);                                     // helm
				M.Box(FVector(11, 0, 166), FVector(2, 14, 2.5f), S.Iron, ESurface::Metal);                                    // its eye slit
			}
		}

		void LongTable(FMaker& M, const FStyle& S)
		{
			const float W = 330.f, D = 95.f;
			M.P.HalfDepth = D * 0.5f + 40.f; M.P.HalfWidth = W * 0.5f + 10.f; M.P.bBlocks = true;
			M.Box(FVector(0, 0, 76), FVector(D, W, 7), S.Wood, ESurface::Wood, true);
			for (float Y : { -W * 0.44f, 0.f, W * 0.44f }) for (float X : { -D * 0.38f, D * 0.38f }) M.Box(FVector(X, Y, 36), FVector(8, 8, 72), S.DarkWood, ESurface::Wood, true);
			M.Box(FVector(0, 0, 18), FVector(6, W * 0.9f, 6), S.DarkWood, ESurface::Wood);
			for (float X : { -D * 0.5f - 28.f, D * 0.5f + 28.f })
			{
				M.Box(FVector(X, 0, 44), FVector(32, W - 20, 5), S.Wood, ESurface::Wood, true);
				for (float Y : { -W * 0.4f, 0.f, W * 0.4f }) M.Box(FVector(X, Y, 21), FVector(26, 6, 42), S.DarkWood, ESurface::Wood, true);
			}
			const FLinearColor Clay(0.42f, 0.24f, 0.14f);
			for (int32 k = 0; k < FMath::RandRange(5, 10); ++k)
			{
				const float Y = R(-W * 0.45f, W * 0.45f), X = R(-30.f, 30.f);
				switch (FMath::RandRange(0, 3))
				{
				case 0: M.Cyl(FVector(X, Y, 86), 9.f, 12.f, Clay, ESurface::Plain); break;                                      // mug
				case 1: M.Cyl(FVector(X, Y, 80.5f), 24.f, 1.5f, S.Iron, ESurface::Metal); break;                                // plate
				case 2: M.Cyl(FVector(X, Y, 83), 22.f, 8.f, S.DarkWood, ESurface::Wood); break;                                 // bowl
				default: M.Cyl(FVector(X, Y, 90), 7.f, 20.f, S.Iron, ESurface::Metal); break;                                   // jug
				}
			}
			for (int32 k = 0; k < 2; ++k) M.Candle(FVector(R(-10.f, 10.f), (k ? 1.f : -1.f) * R(40.f, 110.f), 79.5f), 6.f, R(10.f, 20.f), S);
		}

		void Pew(FMaker& M, const FStyle& S)
		{
			const float W = 230.f;
			M.P.HalfDepth = 30.f; M.P.HalfWidth = W * 0.5f; M.P.bBlocks = true;
			M.Box(FVector(0, 0, 44), FVector(40, W, 6), S.Wood, ESurface::Wood, true);                     // seat
			M.Box(FVector(-20, 0, 74), FVector(5, W, 56), S.Wood, ESurface::Wood, true);                   // back
			for (float Y : { -W * 0.5f + 4.f, W * 0.5f - 4.f }) M.Box(FVector(-4, Y, 45), FVector(46, 8, 90), S.DarkWood, ESurface::Wood, true);   // ends
			M.Box(FVector(-24, 0, 92), FVector(10, W, 4), S.DarkWood, ESurface::Wood);                     // a book rest for the pew behind
		}

		// ---- The deep themes ------------------------------------------------------------------------

		/** A wooden cog wheel facing out from the wall (X), centred at Y, Z: a plank disc bound with an iron
		 *  rim, pegged wooden teeth round it, an iron hub and four spokes. */
		void Gear(FMaker& M, float X, float Y, float Z, float Radius, const FLinearColor& C, const FLinearColor& Hub, float Turn)
		{
			M.Cyl(FVector(X, Y, Z), Radius * 2.f, 8.f, C, ESurface::Wood, false, FRotator(90, 0, 0));
			M.Cyl(FVector(X - 0.5f, Y, Z), Radius * 2.f + 4.f, 5.f, Hub, ESurface::Metal, false, FRotator(90, 0, 0));   // the iron tyre
			const int32 Teeth = FMath::Clamp(FMath::RoundToInt(Radius / 7.f), 8, 22);
			for (int32 k = 0; k < Teeth; ++k)
			{
				const float A = Turn + 360.f * k / Teeth;
				const float Ca = FMath::Cos(FMath::DegreesToRadians(A)), Sa = FMath::Sin(FMath::DegreesToRadians(A));
				M.Box(FVector(X, Y + Ca * (Radius + 5.f), Z + Sa * (Radius + 5.f)), FVector(10.f, 9.f, 11.f), C * 0.85f, ESurface::Wood, false, FRotator(0, 0, -A));
			}
			M.Cyl(FVector(X + 4.f, Y, Z), Radius * 0.3f, 14.f, Hub, ESurface::Metal, false, FRotator(90, 0, 0));
			for (int32 k = 0; k < 4; ++k)   // spokes
			{
				const float A = Turn + 45.f + 90.f * k;
				const float Ca = FMath::Cos(FMath::DegreesToRadians(A)), Sa = FMath::Sin(FMath::DegreesToRadians(A));
				M.Box(FVector(X + 4.5f, Y + Ca * Radius * 0.55f, Z + Sa * Radius * 0.55f), FVector(6.f, Radius * 0.8f, 9.f), C * 0.75f, ESurface::Wood, false, FRotator(0, 0, -A));
			}
		}

		void Gearwork(FMaker& M, const FStyle& S)
		{
			// Great wooden cog wheels meshing in a timber frame against the wall, the side of a mill's works.
			M.P.HalfDepth = 16.f; M.P.HalfWidth = 95.f; M.P.bBlocks = true;
			for (float Y : { -88.f, 88.f }) M.Box(FVector(-8.f, Y, 200.f), FVector(16.f, 16.f, 400.f), S.DarkWood, ESurface::Wood, true);   // posts
			for (float Z : { 30.f, 380.f }) M.Box(FVector(-8.f, 0, Z), FVector(16.f, 190.f, 16.f), S.DarkWood, ESurface::Wood);              // rails
			M.Line(FVector(-10.f, -80.f, 40.f), FVector(-10.f, 80.f, 370.f), 10.f, 10.f, S.DarkWood * 0.9f, ESurface::Wood);              // a brace behind
			const float R1 = R(50.f, 62.f), R2 = R(30.f, 40.f), R3 = R(36.f, 48.f);
			Gear(M, 0.f, -30.f, 250.f, R1, S.Wood, S.Iron, R(0.f, 30.f));
			Gear(M, 6.f, -30.f + R1 + R2 + 8.f, 250.f - 18.f, R2, S.Wood * 0.9f, S.Iron, R(0.f, 30.f));
			Gear(M, 6.f, -30.f + R1 * 0.4f, 250.f - R1 - R3 - 6.f, R3, S.Wood * 0.95f, S.Iron, R(0.f, 30.f));
			M.Cyl(FVector(-2.f, -30.f, 250.f), 12.f, 30.f, S.Iron, ESurface::Metal, false, FRotator(90, 0, 0));   // the axle into the wall
		}

		void Piston(FMaker& M, const FStyle& S)
		{
			// A trip hammer: a timber frame on a stone footing, a long beam on a pivot with an iron-shod head
			// over an anvil block, lifted by a cam on a wooden shaft.
			M.P.HalfDepth = 40.f; M.P.HalfWidth = 60.f; M.P.bBlocks = true;
			const float Lift = R(0.f, 18.f);
			M.Box(FVector(0, 0, 14.f), FVector(80.f, 120.f, 28.f), S.Stone, ESurface::Stone, true);
			for (float Y : { -50.f, 50.f }) M.Box(FVector(-20.f, Y, 120.f), FVector(16.f, 16.f, 190.f), S.DarkWood, ESurface::Wood, true);   // uprights
			M.Box(FVector(-20.f, 0, 210.f), FVector(18.f, 116.f, 16.f), S.DarkWood, ESurface::Wood);                                           // cap
			M.Cyl(FVector(-20.f, 0, 170.f), 8.f, 104.f, S.Iron, ESurface::Metal, false, FRotator(0, 0, 90));                                   // pivot pin
			const FVector Pivot(-20.f, 0, 170.f), Head(32.f, 0, 112.f + Lift), Tail(-62.f, 0, 186.f - Lift * 0.5f);
			M.Line(Tail, Head, 12.f, 14.f, S.Wood, ESurface::Wood);                                                                           // the helve
			M.Box(Head + FVector(4.f, 0, -8.f), FVector(26.f, 22.f, 26.f), S.Iron, ESurface::Metal);                                         // the hammer head
			M.Box(FVector(36.f, 0, 50.f), FVector(40.f, 34.f, 44.f), S.Iron * 0.8f, ESurface::Metal, true);                                 // anvil block
			M.Cyl(FVector(-62.f, 0, 150.f), 34.f, 70.f, S.Wood * 0.85f, ESurface::Wood, false, FRotator(0, 0, 90));                          // cam shaft
			for (int32 k = 0; k < 3; ++k) M.Box(FVector(-62.f, 0, 150.f) + FVector(FMath::Cos(k * 2.1f) * 20.f, 0, FMath::Sin(k * 2.1f) * 20.f), FVector(10.f, 18.f, 10.f), S.Iron, ESurface::Metal);   // cams
		}

		void Pipes(FMaker& M, const FStyle& S, float WallHeight)
		{
			// A wooden flume along the wall on timber brackets, water running in it, and a chute down to a tub.
			M.P.HalfDepth = 20.f; M.P.HalfWidth = 100.f;
			const float Z = R(220.f, 300.f);
			M.Box(FVector(6.f, 0, Z - 10.f), FVector(30.f, 200.f, 4.f), S.Wood, ESurface::Wood);                       // floor of the trough
			for (float X : { -8.f, 20.f }) M.Box(FVector(X, 0, Z), FVector(4.f, 200.f, 22.f), S.Wood * 0.9f, ESurface::Wood);   // its sides
			M.Box(FVector(6.f, 0, Z - 2.f), FVector(24.f, 198.f, 2.f), S.Water, ESurface::Water);                    // the water
			for (float Y : { -80.f, 0.f, 80.f })
			{
				M.Box(FVector(4.f, Y, Z - 18.f), FVector(34.f, 8.f, 12.f), S.DarkWood, ESurface::Wood);                // bracket
				M.Line(FVector(-6.f, Y, Z - 80.f), FVector(16.f, Y, Z - 20.f), 6.f, 6.f, S.DarkWood, ESurface::Wood);  // strut
				M.Box(FVector(6.f, Y, Z), FVector(34.f, 3.f, 26.f), S.Iron, ESurface::Metal);                          // iron band
			}
			const float Y = R(-60.f, 60.f);
			M.Line(FVector(10.f, Y, Z - 10.f), FVector(30.f, Y, 70.f), 18.f, 6.f, S.Wood * 0.85f, ESurface::Wood);   // the chute
			M.Cyl(FVector(30.f, Y, 30.f), 56.f, 60.f, S.Wood * 0.8f, ESurface::Wood, true);                           // a tub
			for (float Hz : { 10.f, 50.f }) M.Cyl(FVector(30.f, Y, Hz), 58.f, 4.f, S.Iron, ESurface::Metal);
			M.Cyl(FVector(30.f, Y, 58.f), 50.f, 2.f, S.Water, ESurface::Water);
		}

		void Coil(FMaker& M, const FStyle& S)
		{
			// A storm stone: a twisted iron rod on a carved stone plinth, a glowing stone caged at its tip
			// that crackles (the same as the arc sentries carry).
			M.P.HalfDepth = 36.f; M.P.HalfWidth = 36.f; M.P.bBlocks = true;
			M.Box(FVector(0, 0, 20.f), FVector(70.f, 70.f, 40.f), S.Stone, ESurface::Stone, true);
			M.Box(FVector(0, 0, 46.f), FVector(54.f, 54.f, 12.f), S.DarkStone, ESurface::Stone);
			for (int32 k = 0; k < 3; ++k)   // three iron bars twisted round each other
			{
				for (int32 j = 0; j < 6; ++j)
				{
					const float A0 = k * 120.f + j * 50.f, A1 = A0 + 50.f;
					auto At = [](float A, float Zh) { return FVector(FMath::Cos(FMath::DegreesToRadians(A)) * 7.f, FMath::Sin(FMath::DegreesToRadians(A)) * 7.f, Zh); };
					M.Line(At(A0, 52.f + j * 22.f), At(A1, 52.f + (j + 1) * 22.f), 5.f, 5.f, S.Iron, ESurface::Metal, 2.f);
				}
			}
			M.Cyl(FVector(0, 0, 186.f), 40.f, 6.f, S.Iron, ESurface::Metal);
			for (int32 k = 0; k < 4; ++k)   // the cage
			{
				const float A = FMath::DegreesToRadians(45.f + 90.f * k);
				M.Line(FVector(FMath::Cos(A) * 18.f, FMath::Sin(A) * 18.f, 188.f), FVector(FMath::Cos(A) * 3.f, FMath::Sin(A) * 3.f, 250.f), 3.f, 3.f, S.Iron, ESurface::Metal);
			}
			M.Ball(FVector(0, 0, 214.f), FVector(28.f, 28.f, 40.f), S.Crystal, ESurface::Flame);
			FPropLight& L = M.P.Lights.AddDefaulted_GetRef();
			L.Location = FVector(0, 0, 230); L.Color = S.Crystal; L.Candelas = 120.f; L.Radius = 700.f;
		}

		void Scrap(FMaker& M, const FStyle& S)
		{
			// A heap of broken cogs, split planks and iron bands swept into a corner.
			M.P.HalfDepth = 55.f; M.P.HalfWidth = 55.f;
			for (int32 k = 0; k < FMath::RandRange(4, 6); ++k)
			{
				const float Dia = R(24.f, 60.f);
				M.Cyl(FVector(R(-35.f, 35.f), R(-35.f, 35.f), 4.f + k * 4.f), Dia, 7.f, S.Wood * R(0.75f, 1.f), ESurface::Wood, false, FRotator(R(-12.f, 12.f), 0, R(-12.f, 12.f)));
			}
			for (int32 k = 0; k < 4; ++k) M.Box(FVector(R(-35.f, 35.f), R(-35.f, 35.f), 8.f), FVector(R(50.f, 90.f), R(10.f, 18.f), 4.f), S.Wood * 0.8f, ESurface::Wood, false, FRotator(R(-15.f, 15.f), R(0.f, 180.f), R(-15.f, 15.f)));
			for (int32 k = 0; k < 3; ++k) M.Cyl(FVector(R(-40.f, 40.f), R(-40.f, 40.f), 3.f), R(30.f, 50.f), 3.f, S.Iron, ESurface::Metal, false, FRotator(R(-20.f, 20.f), 0, R(-20.f, 20.f)));   // iron tyres
			for (int32 k = 0; k < 6; ++k) M.Box(FVector(R(-45.f, 45.f), R(-45.f, 45.f), 3.f), FVector(9.f, 8.f, 10.f), S.Wood * 0.85f, ESurface::Wood, false, FRotator(R(0.f, 90.f), R(0.f, 180.f), 0));   // loose teeth
		}

		void Basalt(FMaker& M, const FStyle& S)
		{
			// Black basalt columns crowding a corner, each its own height, flat-topped.
			M.P.HalfDepth = 60.f; M.P.HalfWidth = 60.f; M.P.bBlocks = true;
			const int32 Count = FMath::RandRange(5, 9);
			for (int32 k = 0; k < Count; ++k)
			{
				const float Dia = R(28.f, 40.f);
				const float H = k == 0 ? R(300.f, 420.f) : R(70.f, 340.f);
				const float A = R(0.f, 360.f), D = k == 0 ? 0.f : R(25.f, 45.f);
				const FVector At(FMath::Cos(FMath::DegreesToRadians(A)) * D, FMath::Sin(FMath::DegreesToRadians(A)) * D, H * 0.5f);
				M.Cyl(At, Dia, H, k % 2 ? S.DarkStone : S.Stone, ESurface::Rock, true);
				M.Cyl(At + FVector(0, 0, H * 0.5f), Dia * 0.94f, 3.f, S.DarkStone * 0.8f, ESurface::Rock);   // a worn cap
			}
		}

		void Mirror(FMaker& M, const FStyle& S)
		{
			// A tall mirror in a black frame, shrouded in cloth; a sliver of dark glass shows at one edge.
			M.P.HalfDepth = 16.f; M.P.HalfWidth = 55.f; M.P.bBlocks = true;
			const float H = R(230.f, 270.f);
			for (float Y : { -50.f, 50.f }) M.Box(FVector(0, Y, H * 0.5f), FVector(14.f, 10.f, H), S.DarkWood, ESurface::Wood, true);
			M.Box(FVector(0, 0, H + 4.f), FVector(16.f, 112.f, 12.f), S.DarkWood, ESurface::Wood);
			M.Box(FVector(0, 0, 6.f), FVector(16.f, 112.f, 12.f), S.DarkWood, ESurface::Wood);
			M.Box(FVector(-2.f, 0, H * 0.5f + 6.f), FVector(3.f, 92.f, H - 12.f), FLinearColor(0.02f, 0.025f, 0.03f), ESurface::Water);   // the glass
			// The shroud: hung from the top, falling in folds, short of one side.
			const float Short = R(10.f, 26.f);
			for (int32 k = 0; k < 6; ++k)
			{
				const float Y = -46.f + k * (92.f - Short) / 5.f;
				M.Box(FVector(6.f + (k % 2) * 3.f, Y, H * 0.5f + 20.f), FVector(4.f, 20.f, H - R(20.f, 70.f)), S.Cloth, ESurface::Cloth);
			}
			M.Box(FVector(7.f, -Short * 0.5f, H - 6.f), FVector(8.f, 100.f - Short, 14.f), S.Cloth * 0.85f, ESurface::Cloth);
		}

		void Ash(FMaker& M, const FStyle& S)
		{
			// Drifts of grey ash, flat on the floor.
			M.P.HalfDepth = 80.f; M.P.HalfWidth = 80.f;
			const FLinearColor Grey = FLinearColor(0.12f, 0.12f, 0.13f);
			for (int32 k = 0; k < FMath::RandRange(3, 5); ++k)
			{
				M.Ball(FVector(R(-45.f, 45.f), R(-45.f, 45.f), 1.f), FVector(R(50.f, 110.f), R(40.f, 80.f), R(4.f, 9.f)), k % 2 ? Grey : Grey * 1.25f, ESurface::Earth);
			}
		}

		void Statue(FMaker& M, const FStyle& S)
		{
			// A figure turned to stone on a gilt-edged plinth: robed, hooded, an arm raised or a blade held out.
			M.P.HalfDepth = 45.f; M.P.HalfWidth = 45.f; M.P.bBlocks = true;
			const FLinearColor Body = S.DarkStone * 0.8f;
			M.Box(FVector(0, 0, 30.f), FVector(84.f, 84.f, 60.f), S.Stone, ESurface::Stone, true);
			M.Box(FVector(0, 0, 63.f), FVector(90.f, 90.f, 6.f), S.Gold, ESurface::Metal);
			M.Spike(FVector(0, 0, 66.f + 70.f), 62.f, 140.f, Body, ESurface::Stone);               // the robe, to the shoulders
			M.Cyl(FVector(0, 0, 66.f + 120.f), 40.f, 50.f, Body, ESurface::Stone);
			M.Ball(FVector(0, 0, 66.f + 162.f), FVector(28.f, 26.f, 32.f), Body, ESurface::Stone);
			M.Spike(FVector(-2.f, 0, 66.f + 172.f), 34.f, 34.f, Body * 0.9f, ESurface::Stone);       // the hood's peak
			if (FMath::RandBool())
			{
				M.Line(FVector(6.f, 14.f, 66.f + 135.f), FVector(16.f, 10.f, 66.f + 175.f), 10.f, 10.f, Body, ESurface::Stone);    // an arm raised to shield the face
			}
			else
			{
				M.Line(FVector(6.f, 14.f, 66.f + 130.f), FVector(30.f, 16.f, 66.f + 115.f), 10.f, 10.f, Body, ESurface::Stone);
				M.Line(FVector(30.f, 16.f, 66.f + 115.f), FVector(32.f, 18.f, 66.f + 200.f), 5.f, 3.f, Body * 1.1f, ESurface::Stone);   // the blade, held upright
			}
		}

		void Fountain(FMaker& M, const FStyle& S)
		{
			// A dry fountain: a stone basin with a dark, cracked bed, a column and a bowl.
			M.P.HalfDepth = 120.f; M.P.HalfWidth = 120.f; M.P.bBlocks = true;
			for (int32 k = 0; k < 16; ++k)
			{
				const float A = 360.f * k / 16;
				const float Ca = FMath::Cos(FMath::DegreesToRadians(A)), Sa = FMath::Sin(FMath::DegreesToRadians(A));
				M.Box(FVector(Ca * 108.f, Sa * 108.f, 24.f), FVector(22.f, 46.f, 48.f), S.Stone, ESurface::Stone, true, FRotator(0, A, 0));
			}
			M.Cyl(FVector(0, 0, 4.f), 200.f, 8.f, FLinearColor(0.12f, 0.11f, 0.1f), ESurface::Earth);
			M.Cyl(FVector(0, 0, 60.f), 30.f, 110.f, S.Stone, ESurface::Stone, true);
			M.Cyl(FVector(0, 0, 118.f), 90.f, 14.f, S.Stone, ESurface::Stone);
			M.Ball(FVector(0, 0, 134.f), FVector(30.f, 30.f, 26.f), S.Stone, ESurface::Stone);
			M.Cyl(FVector(0, 0, 127.f), 78.f, 4.f, S.Gold * 0.8f, ESurface::Metal);
		}

		void Throne(FMaker& M, const FStyle& S)
		{
			// A stone throne on a step, its high back gilt-edged, its cushion turned to stone.
			M.P.HalfDepth = 55.f; M.P.HalfWidth = 65.f; M.P.bBlocks = true;
			M.Box(FVector(5.f, 0, 10.f), FVector(110.f, 130.f, 20.f), S.DarkStone, ESurface::Stone, true);
			M.Box(FVector(5.f, 0, 55.f), FVector(80.f, 90.f, 70.f), S.Stone, ESurface::Stone, true);
			M.Box(FVector(-30.f, 0, 170.f), FVector(20.f, 90.f, 230.f), S.Stone, ESurface::Stone, true);
			M.Box(FVector(-28.f, 0, 290.f), FVector(24.f, 70.f, 20.f), S.Gold, ESurface::Metal);
			for (float Y : { -48.f, 48.f })
			{
				M.Box(FVector(10.f, Y, 112.f), FVector(80.f, 14.f, 14.f), S.Stone, ESurface::Stone);
				M.Box(FVector(-30.f, Y, 170.f), FVector(22.f, 6.f, 232.f), S.Gold, ESurface::Metal);
			}
			M.Box(FVector(8.f, 0, 94.f), FVector(70.f, 80.f, 10.f), S.DarkStone * 0.85f, ESurface::Stone);
		}

		void Veins(FMaker& M, const FStyle& S, float WallHeight)
		{
			// Veins glowing in the living rock, branching up the wall, swelling here and there.
			M.P.HalfDepth = 8.f; M.P.HalfWidth = 90.f;
			for (int32 v = 0; v < FMath::RandRange(2, 4); ++v)
			{
				float Y = R(-70.f, 70.f), Z = R(5.f, 30.f);
				const float Thick = R(4.f, 8.f);
				while (Z < WallHeight - 80.f)
				{
					const float Rise = R(30.f, 60.f), Side = R(-35.f, 35.f);
					const float NY = FMath::Clamp(Y + Side, -85.f, 85.f);
					M.Line(FVector(1.f, Y, Z), FVector(1.f, NY, Z + Rise), Thick, Thick, S.Vein, ESurface::Flame, 2.f);
					if (FMath::FRand() < 0.2f) M.Ball(FVector(2.f, NY, Z + Rise), FVector(8.f, Thick * 3.f, Thick * 3.f), S.Plant, ESurface::Skin);
					Y = NY;
					Z += Rise;
				}
			}
		}

		void HeartMass(FMaker& M, const FStyle& S)
		{
			// A swollen knot of flesh grown out of the rock, something glowing red inside it.
			M.P.HalfDepth = 70.f; M.P.HalfWidth = 70.f; M.P.bBlocks = true;
			for (int32 k = 0; k < FMath::RandRange(6, 9); ++k)
			{
				const float Sz = R(50.f, 95.f);
				M.Ball(FVector(R(-30.f, 30.f), R(-30.f, 30.f), R(30.f, 110.f)), FVector(Sz, Sz * R(0.8f, 1.1f), Sz * R(0.8f, 1.1f)), S.Plant, ESurface::Skin, k < 3);
			}
			M.Ball(FVector(14.f, 0, 80.f), FVector(55.f), S.Vein, ESurface::Flame);
			for (int32 k = 0; k < 5; ++k) M.Line(FVector(0, 0, 60.f), FVector(R(-60.f, 60.f), R(-60.f, 60.f), R(0.f, 10.f)), 6.f, 6.f, S.Plant * 0.8f, ESurface::Skin);
			FPropLight& L = M.P.Lights.AddDefaulted_GetRef();
			L.Location = FVector(30, 0, 100); L.Color = S.Vein; L.Candelas = 70.f; L.Radius = 600.f;
		}

		void FloatingStones(FMaker& M, const FStyle& S)
		{
			// Masonry come loose and hanging in the air, turning slowly as if nothing held it.
			M.P.HalfDepth = 60.f; M.P.HalfWidth = 60.f;
			for (int32 k = 0; k < FMath::RandRange(4, 7); ++k)
			{
				const float Sz = R(22.f, 50.f);
				M.Box(FVector(R(-40.f, 40.f), R(-40.f, 40.f), R(90.f, 340.f)), FVector(Sz, Sz * R(0.6f, 1.2f), Sz * R(0.5f, 0.9f)), FMath::RandBool() ? S.Stone : S.DarkStone,
					ESurface::Brick, false, FRotator(R(-40.f, 40.f), R(0.f, 360.f), R(-40.f, 40.f)));
			}
			M.Box(FVector(R(-20.f, 20.f), R(-20.f, 20.f), 4.f), FVector(30.f, 24.f, 8.f), S.DarkStone, ESurface::Stone, false, FRotator(0, R(0.f, 90.f), 0));   // what fell
		}

		void BrokenArch(FMaker& M, const FStyle& S)
		{
			// Two piers of an arch against the wall, the keystone and voussoirs hanging apart in the air above.
			M.P.HalfDepth = 30.f; M.P.HalfWidth = 110.f; M.P.bBlocks = true;
			const float HL = R(220.f, 280.f), HR = R(150.f, 230.f);
			M.Box(FVector(0, -88.f, HL * 0.5f), FVector(44.f, 40.f, HL), S.Stone, ESurface::Stone, true);
			M.Box(FVector(0, 88.f, HR * 0.5f), FVector(44.f, 40.f, HR), S.Stone, ESurface::Stone, true);
			for (int32 k = 0; k < 5; ++k)
			{
				const float A = 180.f - k * 45.f;
				const float Y = FMath::Cos(FMath::DegreesToRadians(A)) * 88.f, Z = 300.f + FMath::Sin(FMath::DegreesToRadians(A)) * 70.f + R(10.f, 50.f);
				M.Box(FVector(R(-8.f, 8.f), Y, Z), FVector(40.f, 34.f, 30.f), S.Stone, ESurface::Stone, false, FRotator(R(-15.f, 15.f), 0, -A + 90.f + R(-20.f, 20.f)));
			}
		}

	}

	FProp Make(EKind Kind, const FStyle& Style)
	{
		FProp P;
		P.Kind = Kind;
		Build::FMaker M{ P };
		const float H = Dungeon::WallHeight;
		switch (Kind)
		{
		case EKind::Bookshelf: Build::Bookshelf(M, Style); break;
		case EKind::WeaponRack: Build::WeaponRack(M, Style); break;
		case EKind::Shelf: Build::Shelf(M, Style); break;
		case EKind::Barrels: Build::Barrels(M, Style); break;
		case EKind::Sarcophagus: Build::Sarcophagus(M, Style); break;
		case EKind::Altar: Build::Altar(M, Style); break;
		case EKind::Bench: Build::Bench(M, Style); break;
		case EKind::Workbench: Build::Workbench(M, Style); break;
		case EKind::SkullNiche: Build::SkullNiche(M, Style); break;
		case EKind::Brazier: Build::Brazier(M, Style); break;
		case EKind::Candles: Build::Candles(M, Style); break;
		case EKind::FallenColumn: Build::FallenColumn(M, Style); break;
		case EKind::BrokenColumn: Build::BrokenColumn(M, Style); break;
		case EKind::Urn: Build::Urn(M, Style); break;
		case EKind::Anvil: Build::Anvil(M, Style); break;
		case EKind::Table: Build::Table(M, Style); break;
		case EKind::RitualCircle: Build::RitualCircle(M, Style); break;
		case EKind::Well: Build::Well(M, Style); break;
		case EKind::Rubble: Build::Rubble(M, Style); break;
		case EKind::Bones: Build::Bones(M, Style); break;
		case EKind::Mushrooms: Build::Mushrooms(M, Style); break;
		case EKind::Crystals: Build::Crystals(M, Style); break;
		case EKind::Hay: Build::Hay(M, Style); break;
		case EKind::Sacks: Build::Sacks(M, Style); break;
		case EKind::Stalagmites: Build::Stalagmites(M, Style); break;
		case EKind::GoldPile: Build::GoldPile(M, Style); break;
		case EKind::Chains: Build::Chains(M, Style, H); break;
		case EKind::Icicles: Build::Icicles(M, Style, H); break;
		case EKind::Roots: Build::Roots(M, Style, H); break;
		case EKind::Pilaster: Build::Pilaster(M, Style, H); break;
		case EKind::Puddle: Build::Puddle(M, Style); break;
		case EKind::Lectern: Build::Lectern(M, Style); break;
		case EKind::ArmourStand: Build::ArmourStand(M, Style); break;
		case EKind::LongTable: Build::LongTable(M, Style); break;
		case EKind::Pew: Build::Pew(M, Style); break;
		case EKind::Gearwork: Build::Gearwork(M, Style); break;
		case EKind::Piston: Build::Piston(M, Style); break;
		case EKind::Pipes: Build::Pipes(M, Style, H); break;
		case EKind::Coil: Build::Coil(M, Style); break;
		case EKind::Scrap: Build::Scrap(M, Style); break;
		case EKind::Basalt: Build::Basalt(M, Style); break;
		case EKind::Mirror: Build::Mirror(M, Style); break;
		case EKind::Ash: Build::Ash(M, Style); break;
		case EKind::Statue: Build::Statue(M, Style); break;
		case EKind::Fountain: Build::Fountain(M, Style); break;
		case EKind::Throne: Build::Throne(M, Style); break;
		case EKind::Veins: Build::Veins(M, Style, H); break;
		case EKind::HeartMass: Build::HeartMass(M, Style); break;
		case EKind::FloatingStones: Build::FloatingStones(M, Style); break;
		case EKind::BrokenArch: Build::BrokenArch(M, Style); break;
		case EKind::Cobweb: return Cobweb(Style, 90.f, 70.f, H);
		case EKind::Rug: return Rug(Style, 300.f, 180.f, false, false);
		case EKind::Banner: return Banner(Style, Style.Cloth, false, H);
		default: break;
		}
		return P;
	}

	// ---- Torches and flames ----------------------------------------------------------------------------

	FVector TorchCup() { return FVector(24.f, 0.f, -6.f); }

	namespace TorchParts
	{
		/** Up the handle (it leans 15 degrees out from the wall). */
		FVector Axis() { return FVector(FMath::Sin(FMath::DegreesToRadians(15.f)), 0.f, FMath::Cos(FMath::DegreesToRadians(15.f))); }
		FVector FlameBase() { return TorchCup() + Axis() * 34.f; }
	}

	FVector TorchLightSpot() { return TorchParts::FlameBase() + FVector(30.f, 0.f, 18.f); }

	FProp TorchSconce(const FStyle& Style)
	{
		FProp P;
		P.Kind = EKind::Num;
		P.HalfDepth = 16.f;
		P.HalfWidth = 10.f;
		Build::FMaker M{ P };
		const FVector Cup = TorchCup();
		M.Box(FVector(1.5f, 0.f, -8.f), FVector(3.f, 13.f, 28.f), Style.Iron, ESurface::Metal);                    // the plate on the wall
		for (const float Z : { -18.f, 2.f }) M.Ball(FVector(3.f, 0.f, Z), FVector(3.5f, 3.5f, 3.5f), Style.Iron * 1.2f, ESurface::Metal);   // its rivets
		M.Line(FVector(2.f, 0.f, -20.f), Cup + FVector(0.f, 0.f, -4.f), 3.f, 3.f, Style.Iron, ESurface::Metal);   // the bracket
		M.Line(FVector(2.f, 0.f, 0.f), Cup + FVector(-2.f, 0.f, 2.f), 2.5f, 2.5f, Style.Iron, ESurface::Metal);
		M.Ball(FVector(9.f, 0.f, -21.f), FVector(6.f, 4.f, 6.f), Style.Iron, ESurface::Metal);                     // a curl under it
		M.Cyl(Cup, 12.f, 5.f, Style.Iron, ESurface::Metal);                                                        // the cup
		// Soot climbing the wall above, darkest just over the flame.
		const FLinearColor Soot(0.03f, 0.026f, 0.022f);
		M.Box(FVector(1.6f, 0.f, 60.f), FVector(0.8f, 20.f, 46.f), Soot, ESurface::Plain);
		M.Box(FVector(1.8f, 1.5f, 92.f), FVector(0.8f, 14.f, 30.f), Soot * 1.4f, ESurface::Plain, false, FRotator(0.f, 0.f, 6.f));
		M.Box(FVector(2.f, -1.f, 40.f), FVector(0.8f, 26.f, 14.f), Soot * 1.2f, ESurface::Plain);
		return P;
	}

	FProp TorchHandle(const FStyle& Style, const FLinearColor& Flame)
	{
		FProp P;
		P.Kind = EKind::Num;
		P.HalfDepth = 16.f;
		P.HalfWidth = 10.f;
		Build::FMaker M{ P };
		const FVector Cup = TorchCup(), Axis = TorchParts::Axis();
		const FRotator Lean(-15.f, 0.f, 0.f);
		M.Cyl(Cup + Axis * 6.f, 5.5f, 46.f, Style.Wood * 0.8f, ESurface::Wood, false, Lean);                           // the handle
		M.Cyl(Cup + Axis * 27.f, 9.f, 13.f, FLinearColor(0.07f, 0.055f, 0.04f), ESurface::Cloth, false, Lean);         // pitch-soaked rags
		for (const float Up : { 21.5f, 32.f }) M.Cyl(Cup + Axis * Up, 9.8f, 1.6f, Style.Iron, ESurface::Metal, false, Lean);   // bound with iron
		const FVector Base = TorchParts::FlameBase();
		M.Cyl(Base, 8.f, 1.6f, FLinearColor(Flame.R, Flame.G * 0.45f, Flame.B * 0.2f), ESurface::Flame);           // embers on the head
		// The flame: a tall main tongue, two smaller ones, and a hot core.
		M.Spike(Base + FVector(0.f, 0.f, 13.f), 11.f, 26.f, Flame, ESurface::Flame);
		M.Spike(Base + FVector(2.5f, 2.5f, 9.f), 7.f, 18.f, Flame, ESurface::Flame);
		M.Spike(Base + FVector(-2.f, -3.f, 8.f), 6.5f, 16.f, Flame, ESurface::Flame);
		M.Spike(Base + FVector(0.f, 0.f, 7.f), 5.f, 14.f, FMath::Lerp(Flame, FLinearColor(1.f, 0.96f, 0.8f), 0.55f), ESurface::Flame);
		for (int32 k = 0; k < 3; ++k) M.Ball(Base + FVector(0.f, 0.f, 26.f), FVector(1.8f, 1.8f, 1.8f), Flame, ESurface::Flame);   // sparks
		return P;
	}

	bool IsSpark(const FPart& Part)
	{
		return Part.Surface == ESurface::Flame && Part.Shape == EShape::Sphere && Part.Size.X < 4.f;
	}

	bool IsLivingFlame(const FPart& Part)
	{
		return Part.Surface == ESurface::Flame && (Part.Shape == EShape::Cone || IsSpark(Part));
	}

	FTransform AnimateFlame(const FTransform& Rest, bool bSpark, float Phase, float Time)
	{
		const FVector At = Rest.GetLocation(), Scale = Rest.GetScale3D();
		if (bSpark)
		{
			// Up and away, shrinking to nothing, then again from the flame.
			const float U = FMath::Frac(Time * 0.75f + Phase);
			const FVector Drift(FMath::Sin(Phase * 7.f + U * 3.f) * 5.f, FMath::Cos(Phase * 5.f + U * 2.5f) * 5.f, U * 48.f);
			return FTransform(Rest.Rotator(), At + Drift, Scale * FMath::Max(0.01f, (1.f - U) * 1.2f));
		}
		// Licking up and down about its base, narrowing as it stretches, swaying a little.
		const float Height = static_cast<float>(Scale.Z) * 100.f;
		const float Stretch = 1.f + 0.16f * FMath::Sin(Time * 9.1f + Phase * 6.3f) + 0.08f * FMath::Sin(Time * 23.7f + Phase * 11.f);
		const float Narrow = 1.f - 0.08f * FMath::Sin(Time * 11.3f + Phase * 4.1f);
		const FVector Base = At - FVector(0.f, 0.f, Height * 0.5f);
		const FVector Sway(FMath::Sin(Time * 5.2f + Phase * 3.f) * 0.06f * Height, FMath::Cos(Time * 4.3f + Phase * 2.f) * 0.05f * Height, 0.f);
		return FTransform(Rest.Rotator(), Base + FVector(0.f, 0.f, Height * Stretch * 0.5f) + Sway, FVector(Scale.X * Narrow, Scale.Y * Narrow, Scale.Z * Stretch));
	}

	// ---- Age and wear ---------------------------------------------------------------------------------

	FWear WearFor(const FString& ThemeName, ERoomType RoomType)
	{
		FWear W;
		W.Damp = 0.3f; W.Moss = 0.f; W.Seep = 0.1f; W.Missing = 0.25f; W.Blood = 0.6f; W.Debris = 2.f; W.FloorCracks = 1.f;
		const FString& N = ThemeName;
		if (N.Contains(TEXT("Crypt"))) { W.Damp = 0.4f; W.Moss = 0.3f; W.Seep = 0.2f; W.Missing = 0.35f; W.Debris = 3.f; }
		else if (N.Contains(TEXT("Fungal"))) { W.Damp = 0.6f; W.Moss = 0.8f; W.Seep = 0.3f; W.Missing = 0.f; W.Blood = 0.3f; W.FloorCracks = 0.f; }
		else if (N.Contains(TEXT("Rat"))) { W.Damp = 0.45f; W.Moss = 0.15f; W.Missing = 0.4f; W.Blood = 1.2f; W.Debris = 4.f; }
		else if (N.Contains(TEXT("Ember"))) { W.Damp = 0.f; W.Seep = 0.f; W.Missing = 0.3f; W.Blood = 0.5f; W.Debris = 2.f; W.FloorCracks = 1.5f; }
		else if (N.Contains(TEXT("Frost"))) { W.Damp = 0.f; W.Seep = 0.45f; W.bRime = true; W.Missing = 0.f; W.Blood = 0.5f; W.FloorCracks = 0.5f; }
		else if (N.Contains(TEXT("Flooded"))) { W.Damp = 0.85f; W.Moss = 0.6f; W.Seep = 0.5f; W.Missing = 0.4f; W.Blood = 0.3f; }
		else if (N.Contains(TEXT("Ossuary"))) { W.Damp = 0.3f; W.Missing = 0.3f; W.Blood = 0.8f; W.Debris = 5.f; }
		else if (N.Contains(TEXT("Crystal"))) { W.Damp = 0.f; W.Seep = 0.15f; W.Missing = 0.f; W.Blood = 0.3f; W.Debris = 1.f; W.FloorCracks = 0.f; }
		else if (N.Contains(TEXT("Cultist"))) { W.Damp = 0.15f; W.Missing = 0.2f; W.Blood = 2.f; W.Debris = 2.f; }
		else if (N.Contains(TEXT("Overgrown"))) { W.Damp = 0.6f; W.Moss = 0.9f; W.Seep = 0.25f; W.Missing = 0.45f; W.Blood = 0.4f; W.Debris = 3.f; }
		else if (N.Contains(TEXT("Engine"))) { W.Damp = 0.1f; W.Seep = 0.f; W.Missing = 0.15f; W.Blood = 0.4f; W.Debris = 2.f; W.FloorCracks = 0.5f; }
		else if (N.Contains(TEXT("Gloam"))) { W.Damp = 0.f; W.Seep = 0.f; W.Missing = 0.2f; W.Blood = 0.6f; W.Debris = 1.5f; W.FloorCracks = 0.5f; }
		else if (N.Contains(TEXT("Petrified"))) { W.Damp = 0.15f; W.Moss = 0.f; W.Seep = 0.1f; W.Missing = 0.2f; W.Blood = 0.4f; W.Debris = 2.f; W.FloorCracks = 1.f; }
		else if (N.Contains(TEXT("Heartstone"))) { W.Damp = 0.6f; W.Moss = 0.f; W.Seep = 0.5f; W.Missing = 0.f; W.Blood = 2.5f; W.Debris = 1.f; W.FloorCracks = 0.f; }
		else if (N.Contains(TEXT("Unmade"))) { W.Damp = 0.f; W.Seep = 0.f; W.Missing = 0.6f; W.Blood = 0.3f; W.Debris = 3.f; W.FloorCracks = 2.f; }
		if (RoomType == ERoomType::Boss) { W.Blood += 1.5f; W.Debris += 2.f; }
		if (RoomType == ERoomType::Start || RoomType == ERoomType::Shrine || RoomType == ERoomType::Trader) { W.Blood = 0.f; W.Debris *= 0.5f; }
		return W;
	}

	FLinearColor Grime(const FStyle& Style)
	{
		return Dungeon::Opaque(Style.DarkStone * 0.42f);
	}

	FProp DampPatch(const FStyle& Style, float Width, bool bMoss)
	{
		FProp P;
		P.Kind = EKind::Num;
		P.HalfDepth = 8.f;
		P.HalfWidth = Width * 0.5f;
		Build::FMaker M{ P };
		const FLinearColor Stain = Grime(Style);
		// A tide-mark of damp climbing the wall from the plinth, ragged along its top, and darkening the plinth's face.
		const int32 Blots = FMath::RandRange(4, 7);
		for (int32 k = 0; k < Blots; ++k)
		{
			const float W = Width * Build::R(0.25f, 0.5f), H = Build::R(25.f, 75.f);
			M.Box(FVector(0.9f + k * 0.05f, Build::R(-Width * 0.5f + W * 0.5f, Width * 0.5f - W * 0.5f), PlinthTop + H * 0.5f), FVector(0.6f, W, H), Stain, ESurface::Plain);
		}
		M.Box(FVector(PlinthDepth + 0.9f, 0.f, PlinthTop * 0.5f), FVector(0.6f, Width * 0.85f, PlinthTop - 2.f), Stain, ESurface::Plain);
		if (bMoss)
		{
			// Cushions of moss along the plinth's ledge and along the floor at its foot.
			const FLinearColor Green = Dungeon::Opaque(Style.Plant * 0.6f);
			for (int32 k = 0; k < FMath::RandRange(7, 14); ++k)
			{
				const float D = Build::R(10.f, 26.f);
				const bool bLedge = FMath::RandBool();
				const FVector At = bLedge ? FVector(Build::R(3.f, PlinthDepth - 3.f), Build::R(-Width * 0.45f, Width * 0.45f), PlinthTop + Build::R(0.f, 3.f))
					: FVector(PlinthDepth + Build::R(1.f, 5.f), Build::R(-Width * 0.45f, Width * 0.45f), Build::R(1.f, 6.f));
				M.Ball(At, FVector(D * 0.4f, D, D * 0.6f), Green, ESurface::Cloth);
			}
		}
		return P;
	}

	FProp Seep(const FStyle& Style, float WallHeight, bool bRime)
	{
		FProp P;
		P.Kind = EKind::Num;
		P.HalfDepth = 4.f;
		P.HalfWidth = 40.f;
		Build::FMaker M{ P };
		const FLinearColor Streak = bRime ? Dungeon::Opaque(FMath::Lerp(Style.Stone, FLinearColor(0.85f, 0.92f, 1.f), 0.35f)) : Grime(Style);
		for (int32 k = 0; k < FMath::RandRange(3, 5); ++k)
		{
			const float Top = WallHeight - Build::R(40.f, 80.f), Bottom = PlinthTop + Build::R(2.f, 110.f);   // (stopping above the plinth)
			const float Y = Build::R(-36.f, 36.f), W = Build::R(5.f, 13.f);
			M.Box(FVector(1.f + k * 0.05f, Y, (Top + Bottom) * 0.5f), FVector(0.6f, W, Top - Bottom), Streak, ESurface::Plain);
			M.Box(FVector(1.1f + k * 0.05f, Y, Bottom + 6.f), FVector(0.6f, W * 1.6f, 14.f), Streak, ESurface::Plain);   // where it pools at its foot
		}
		return P;
	}

	FProp MissingStones(const FStyle& Style, float WallHeight)
	{
		FProp P;
		P.Kind = EKind::Num;
		P.HalfDepth = 40.f;
		P.HalfWidth = 50.f;
		Build::FMaker M{ P };
		const FLinearColor Gap = Grime(Style);
		const int32 Holes = FMath::RandRange(1, 3);
		const float Z0 = Build::R(40.f, WallHeight - 180.f);
		for (int32 k = 0; k < Holes; ++k)
		{
			// The dark of a hole where a stone was, and the stone beside it pushed half out.
			const float Y = Build::R(-40.f, 40.f), Z = Z0 + k * 22.f;
			M.Box(FVector(0.9f, Y, Z), FVector(0.6f, Build::R(28.f, 40.f), Build::R(16.f, 22.f)), Gap, ESurface::Plain);
			if (FMath::RandBool()) M.Box(FVector(3.f, Y + Build::R(-30.f, 30.f), Z + Build::R(-20.f, 20.f)), FVector(6.f, 32.f, 18.f), Style.Stone, ESurface::Stone, false, FRotator(Build::R(-4.f, 4.f), Build::R(-6.f, 6.f), Build::R(-3.f, 3.f)));
		}
		// And the stones that fell, lying at the foot of the wall.
		for (int32 k = 0; k < Holes + 1; ++k)
		{
			M.Box(FVector(PlinthDepth + Build::R(18.f, 50.f), Build::R(-45.f, 45.f), 7.f), FVector(Build::R(22.f, 34.f), Build::R(14.f, 20.f), Build::R(10.f, 16.f)), Style.Stone, ESurface::Stone, false,
				FRotator(Build::R(-12.f, 12.f), Build::R(0.f, 180.f), Build::R(-10.f, 10.f)));
		}
		return P;
	}

	FProp Scorch(float Radius)
	{
		FProp P;
		P.Kind = EKind::Num;
		P.HalfDepth = P.HalfWidth = Radius;
		Build::FMaker M{ P };
		// Blackened stone round a fire, darkest in the middle, soot feathering out unevenly.
		const FLinearColor Soot(0.03f, 0.026f, 0.022f);
		M.Cyl(FVector(0.f, 0.f, 1.5f), Radius * 1.1f, 0.4f, Soot * 1.6f, ESurface::Plain);
		for (int32 k = 0; k < FMath::RandRange(5, 8); ++k)
		{
			const float A = Build::R(0.f, 2.f * PI), D = Build::R(0.f, Radius * 0.6f), Size = Radius * Build::R(0.5f, 0.9f);
			M.Add(EShape::Cylinder, FVector(FMath::Cos(A) * D, FMath::Sin(A) * D, 1.6f + k * 0.02f), FVector(Size, Size * Build::R(0.6f, 1.f), 0.4f), Soot, ESurface::Plain, false, FRotator(0.f, Build::R(0.f, 180.f), 0.f));
		}
		return P;
	}

	FProp Bloodstain(float Size)
	{
		FProp P;
		P.Kind = EKind::Num;
		P.HalfDepth = P.HalfWidth = Size;
		Build::FMaker M{ P };
		// Long dried to a dark brown: a pool, the droplets thrown round it, and sometimes a drag mark.
		const FLinearColor Blood(0.085f, 0.022f, 0.016f);
		M.Add(EShape::Cylinder, FVector(0.f, 0.f, 1.7f), FVector(Size, Size * Build::R(0.6f, 0.9f), 0.4f), Blood, ESurface::Plain, false, FRotator(0.f, Build::R(0.f, 180.f), 0.f));
		for (int32 k = 0; k < FMath::RandRange(4, 9); ++k)
		{
			const float A = Build::R(0.f, 2.f * PI), D = Size * Build::R(0.55f, 1.3f), Drop = Build::R(3.f, 10.f);
			M.Cyl(FVector(FMath::Cos(A) * D, FMath::Sin(A) * D, 1.72f), Drop, 0.4f, Blood, ESurface::Plain);
		}
		if (FMath::FRand() < 0.4f)
		{
			const float Yaw = Build::R(0.f, 360.f), Len = Size * Build::R(1.5f, 3.f);
			const FVector Dir(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw)), 0.f);
			M.Box(Dir * (Len * 0.5f) + FVector(0.f, 0.f, 1.74f), FVector(Len, Size * 0.35f, 0.4f), Blood, ESurface::Plain, false, FRotator(0.f, Yaw, 0.f));
		}
		return P;
	}

	FProp Debris(const FStyle& Style, bool bBones)
	{
		FProp P;
		P.Kind = EKind::Num;
		P.HalfDepth = P.HalfWidth = 60.f;
		Build::FMaker M{ P };
		for (int32 k = 0; k < FMath::RandRange(4, 9); ++k)
		{
			const FVector At(Build::R(-55.f, 55.f), Build::R(-55.f, 55.f), 0.f);
			const float S = Build::R(6.f, 16.f);
			M.Box(At + FVector(0.f, 0.f, S * 0.35f), FVector(S, S * 0.8f, S * 0.6f), FMath::RandBool() ? Style.Stone : Style.DarkStone, ESurface::Stone, false,
				FRotator(Build::R(-20.f, 20.f), Build::R(0.f, 180.f), Build::R(-20.f, 20.f)));
		}
		if (bBones)
		{
			for (int32 k = 0; k < FMath::RandRange(2, 5); ++k)
			{
				const FVector At(Build::R(-50.f, 50.f), Build::R(-50.f, 50.f), 2.5f);
				const float Yaw = Build::R(0.f, 180.f), L = Build::R(18.f, 42.f);
				const FVector Dir(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw)), 0.f);
				M.Cyl(At, 3.5f, L, Style.Bone, ESurface::Bone, false, FRotator(90.f, Yaw, 0.f));
				for (const float End : { -0.5f, 0.5f }) M.Ball(At + Dir * (L * End), FVector(6.f, 6.f, 5.f), Style.Bone, ESurface::Bone);
			}
			if (FMath::FRand() < 0.35f) M.Skull(FVector(Build::R(-40.f, 40.f), Build::R(-40.f, 40.f), 8.f), 1.f, Style, Build::R(0.f, 360.f));
		}
		return P;
	}

	FProp FloorCrack(const FStyle& Style, float Length)
	{
		FProp P;
		P.Kind = EKind::Num;
		P.HalfDepth = P.HalfWidth = Length * 0.5f;
		Build::FMaker M{ P };
		const FLinearColor Dark = Grime(Style);
		// A jagged line across the flags, with a branch or two.
		auto Jag = [&](FVector From, float Yaw, float Len, float Width)
		{
			const int32 Steps = FMath::Max(2, FMath::RoundToInt(Len / 30.f));
			for (int32 k = 0; k < Steps; ++k)
			{
				Yaw += Build::R(-35.f, 35.f);
				const FVector To = From + FVector(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw)), 0.f) * (Len / Steps);
				M.Line(From, To, Width, 0.4f, Dark, ESurface::Plain, 1.f);
				From = To;
			}
			return From;
		};
		const float Start = Build::R(0.f, 360.f);
		const FVector Begin = FVector(FMath::Cos(FMath::DegreesToRadians(Start)), FMath::Sin(FMath::DegreesToRadians(Start)), 0.f) * (-Length * 0.5f) + FVector(0.f, 0.f, 1.8f);
		Jag(Begin, Start, Length, 2.2f);
		for (int32 b = 0; b < FMath::RandRange(1, 2); ++b) Jag(Begin + FVector(FMath::Cos(FMath::DegreesToRadians(Start)), FMath::Sin(FMath::DegreesToRadians(Start)), 0.f) * (Length * Build::R(0.3f, 0.7f)), Start + Build::R(-70.f, 70.f), Length * 0.3f, 1.4f);
		return P;
	}

	// ---- Finishing touches ---------------------------------------------------------------------------

	bool IsDecayed(const FString& ThemeName)
	{
		return ThemeName.Contains(TEXT("Crypt")) || ThemeName.Contains(TEXT("Rat")) || ThemeName.Contains(TEXT("Flooded")) || ThemeName.Contains(TEXT("Overgrown"))
			|| ThemeName.Contains(TEXT("Ossuary")) || ThemeName.Contains(TEXT("Unmade")) || ThemeName.Contains(TEXT("Petrified"));
	}

	float CobwebChance(const FString& ThemeName)
	{
		if (ThemeName.Contains(TEXT("Crypt")) || ThemeName.Contains(TEXT("Ossuary"))) return 0.85f;
		if (ThemeName.Contains(TEXT("Rat"))) return 0.7f;
		if (ThemeName.Contains(TEXT("Overgrown")) || ThemeName.Contains(TEXT("Fungal"))) return 0.55f;
		if (ThemeName.Contains(TEXT("Cultist"))) return 0.4f;
		if (ThemeName.Contains(TEXT("Flooded"))) return 0.2f;
		if (ThemeName.Contains(TEXT("Gloam"))) return 0.6f;
		if (ThemeName.Contains(TEXT("Petrified"))) return 0.5f;
		if (ThemeName.Contains(TEXT("Engine"))) return 0.15f;
		return 0.f;   // the forge's heat, the frost and the crystal halls keep spiders away
	}

	FProp Banner(const FStyle& Style, const FLinearColor& Cloth, bool bTorn, float WallHeight)
	{
		FProp P;
		P.Kind = EKind::Banner;
		P.HalfDepth = 8.f;
		P.HalfWidth = 80.f;
		Build::FMaker M{ P };
		const float RodZ = WallHeight - 46.f, Top = RodZ - 6.f;
		const float Wall = -P.HalfDepth;
		// Rod on two iron brackets, with knobs on its ends.
		M.Cyl(FVector(Wall + 9.f, 0.f, RodZ), 6.f, 150.f, Style.DarkWood, ESurface::Wood, false, FRotator(0.f, 0.f, 90.f));
		for (const float Y : { -78.f, 78.f }) M.Ball(FVector(Wall + 9.f, Y, RodZ), FVector(11.f, 11.f, 11.f), Style.Iron, ESurface::Metal);
		for (const float Y : { -58.f, 58.f }) M.Box(FVector(Wall + 4.5f, Y, RodZ + 4.f), FVector(9.f, 4.f, 14.f), Style.Iron, ESurface::Metal);
		// The cloth: six strips side by side, so a torn banner can hang in tatters.
		constexpr int32 Strips = 6;
		constexpr float Width = 110.f, Long = 250.f;
		const float StripW = Width / Strips;
		const FLinearColor Field = bTorn ? FMath::Lerp(Cloth, FLinearColor(0.2f, 0.19f, 0.17f), 0.35f) : Cloth;
		const FLinearColor Trim = Field * 0.5f;
		for (int32 k = 0; k < Strips; ++k)
		{
			const float Y = -Width * 0.5f + StripW * (k + 0.5f);
			const float FromMid = FMath::Abs(Y) / (Width * 0.5f);
			float Len = Long - 45.f * FromMid;   // whole: drawn to a point
			if (bTorn) Len = FMath::FRandRange(0.45f, 0.95f) * Long;
			const float Lean = bTorn ? FMath::FRandRange(-3.f, 3.f) : 0.f;
			if (bTorn && FMath::FRand() < 0.3f)
			{
				// A hole torn through this strip: two pieces with a gap between.
				const float Gap = FMath::FRandRange(18.f, 40.f), Cut = FMath::FRandRange(50.f, Len - Gap - 20.f);
				M.Box(FVector(Wall + 9.f, Y, Top - Cut * 0.5f), FVector(2.5f, StripW + 0.4f, Cut), Field, ESurface::Cloth, false, FRotator(0.f, 0.f, Lean));
				const float Rest = Len - Cut - Gap;
				M.Box(FVector(Wall + 9.f, Y, Top - Cut - Gap - Rest * 0.5f), FVector(2.5f, StripW * FMath::FRandRange(0.6f, 1.f), Rest), Field, ESurface::Cloth, false, FRotator(0.f, 0.f, Lean));
			}
			else
			{
				M.Box(FVector(Wall + 9.f, Y, Top - Len * 0.5f), FVector(2.5f, StripW + 0.4f, Len), Field, ESurface::Cloth, false, FRotator(0.f, 0.f, Lean));
			}
			if (bTorn)
			{
				// Ragged threads off the bottom.
				for (int32 t = 0; t < 2; ++t)
				{
					const float TL = FMath::FRandRange(6.f, 22.f);
					M.Box(FVector(Wall + 9.f, Y + FMath::FRandRange(-StripW * 0.4f, StripW * 0.4f), Top - Len - TL * 0.5f), FVector(1.5f, FMath::FRandRange(2.f, 5.f), TL), Field * 0.85f, ESurface::Cloth);
				}
			}
		}
		// A dark band across the top and, on a whole banner, an emblem: a diamond within a ring.
		M.Box(FVector(Wall + 10.6f, 0.f, Top - 9.f), FVector(1.f, Width + 1.f, 12.f), Trim, ESurface::Cloth);
		const FLinearColor Device = bTorn ? FMath::Lerp(Style.Gold * 0.55f, Field, 0.45f) : Style.Gold * 0.6f;
		if (!bTorn || FMath::RandBool())
		{
			M.Add(EShape::Cylinder, FVector(Wall + 10.6f, 0.f, Top - 95.f), FVector(58.f, 58.f, 1.f), Device, ESurface::Cloth, false, FRotator(90.f, 0.f, 0.f));
			M.Add(EShape::Cylinder, FVector(Wall + 11.2f, 0.f, Top - 95.f), FVector(48.f, 48.f, 1.f), Field, ESurface::Cloth, false, FRotator(90.f, 0.f, 0.f));
			M.Box(FVector(Wall + 11.8f, 0.f, Top - 95.f), FVector(1.f, 26.f, 26.f), Device, ESurface::Cloth, false, FRotator(0.f, 0.f, 45.f));
		}
		return P;
	}

	FProp Cobweb(const FStyle& Style, float CornerAngle, float Size, float WallHeight)
	{
		FProp P;
		P.Kind = EKind::Cobweb;
		P.HalfDepth = Size * 0.5f;
		P.HalfWidth = Size;
		Build::FMaker M{ P };
		const FLinearColor Silk(0.6f, 0.6f, 0.58f);
		const float H = FMath::DegreesToRadians(FMath::Clamp(CornerAngle, 40.f, 160.f) * 0.5f);
		const float Z0 = WallHeight - 42.f;
		// Anchored on each wall near the top and down the corner's edge; the web hangs across between them.
		const FVector A1(FMath::Cos(H) * Size, FMath::Sin(H) * Size, Z0);
		const FVector A2(FMath::Cos(H) * Size, -FMath::Sin(H) * Size, Z0);
		const FVector A3(4.f, 0.f, Z0 - Size * 0.9f);
		const FVector Hub = (A1 + A2 + A3) / 3.f + FVector(0.f, 0.f, Size * 0.1f);
		TArray<FVector> Rim;
		constexpr int32 PerSide = 4;
		for (const TPair<FVector, FVector>& Side : { TPair<FVector, FVector>(A1, A2), TPair<FVector, FVector>(A2, A3), TPair<FVector, FVector>(A3, A1) })
			for (int32 k = 0; k < PerSide; ++k) Rim.Add(FMath::Lerp(Side.Key, Side.Value, static_cast<float>(k) / PerSide));
		constexpr float Thread = 0.9f;
		for (const FVector& R : Rim) M.Line(Hub, R, Thread, Thread, Silk, ESurface::Plain);
		// The spiral, as rings of threads between the spokes, sagging a little.
		for (const float Ring : { 0.2f, 0.38f, 0.55f, 0.72f, 0.88f })
		{
			for (int32 k = 0; k < Rim.Num(); ++k)
			{
				const FVector From = FMath::Lerp(Hub, Rim[k], Ring), To = FMath::Lerp(Hub, Rim[(k + 1) % Rim.Num()], Ring);
				const FVector Sag(0.f, 0.f, -Size * 0.02f * Ring);
				M.Line(From, (From + To) * 0.5f + Sag, Thread, Thread, Silk, ESurface::Plain);
				M.Line((From + To) * 0.5f + Sag, To, Thread, Thread, Silk, ESurface::Plain);
			}
		}
		// The frame threads along the walls.
		M.Line(A1, A2, Thread, Thread, Silk, ESurface::Plain);
		M.Line(A2, A3, Thread, Thread, Silk, ESurface::Plain);
		M.Line(A3, A1, Thread, Thread, Silk, ESurface::Plain);
		return P;
	}

	FProp Rug(const FStyle& Style, float Length, float Width, bool bWorn, bool bRound)
	{
		FProp P;
		P.Kind = EKind::Rug;
		P.HalfDepth = Length * 0.5f;
		P.HalfWidth = Width * 0.5f;
		Build::FMaker M{ P };
		const FLinearColor Grey(0.2f, 0.19f, 0.17f);
		auto Fade = [&](const FLinearColor& C) { return bWorn ? FMath::Lerp(C, Grey, 0.35f) : C; };
		const FLinearColor Field = Fade(Style.Cloth), Border = Fade(Style.Cloth * 0.45f), Accent = Fade(Style.Gold * 0.55f), Fringe = Fade(Style.Straw * 0.9f);
		// Stacked a fifth of a centimetre apart, so each layer shows cleanly over the one below.
		auto Layer = [](int32 L) { return 0.9f + L * 0.2f; };
		if (bRound)
		{
			M.Cyl(FVector(0.f, 0.f, Layer(0)), Width, 1.6f, Border, ESurface::Cloth);
			M.Cyl(FVector(0.f, 0.f, Layer(1)), Width - 22.f, 1.6f, Field, ESurface::Cloth);
			M.Cyl(FVector(0.f, 0.f, Layer(2)), Width * 0.42f, 1.6f, Accent, ESurface::Cloth);
			M.Cyl(FVector(0.f, 0.f, Layer(3)), Width * 0.26f, 1.6f, Border, ESurface::Cloth);
			for (int32 k = 0; k < 8; ++k)
			{
				const float A = k * PI / 4.f;
				M.Ball(FVector(FMath::Cos(A) * Width * 0.36f, FMath::Sin(A) * Width * 0.36f, Layer(2)), FVector(16.f, 16.f, 1.6f), Accent, ESurface::Cloth);
			}
			return P;
		}
		M.Box(FVector(0.f, 0.f, Layer(0)), FVector(Length, Width, 1.6f), Border, ESurface::Cloth);
		M.Box(FVector(0.f, 0.f, Layer(1)), FVector(Length - 24.f, Width - 24.f, 1.6f), Field, ESurface::Cloth);
		// A thin line inside the border, the length of the rug.
		const float LX = Length * 0.5f - 30.f, LY = Width * 0.5f - 30.f;
		for (const float S : { -1.f, 1.f })
		{
			M.Box(FVector(0.f, S * LY, Layer(2)), FVector(LX * 2.f, 5.f, 1.6f), Accent, ESurface::Cloth);
			M.Box(FVector(S * LX, 0.f, Layer(2)), FVector(5.f, LY * 2.f, 1.6f), Accent, ESurface::Cloth);
		}
		// Medallions down its length: one on a short rug, more on a runner.
		const int32 Medallions = FMath::Clamp(FMath::RoundToInt(Length / FMath::Max(Width * 1.6f, 120.f)), 1, 6);
		for (int32 k = 0; k < Medallions; ++k)
		{
			const float X = Medallions == 1 ? 0.f : -LX + 40.f + (2.f * LX - 80.f) * k / (Medallions - 1);
			const float D = FMath::Min(Width * 0.42f, 110.f);
			M.Box(FVector(X, 0.f, Layer(2)), FVector(D, D, 1.6f), Accent, ESurface::Cloth, false, FRotator(0.f, 45.f, 0.f));
			M.Box(FVector(X, 0.f, Layer(3)), FVector(D * 0.5f, D * 0.5f, 1.6f), Border, ESurface::Cloth, false, FRotator(0.f, 45.f, 0.f));
		}
		// Fringe off both ends; on a worn rug, patches of it gone.
		for (const float S : { -1.f, 1.f })
		{
			for (float Y = -Width * 0.5f + 6.f; Y <= Width * 0.5f - 6.f; Y += 11.f)
			{
				if (bWorn && FMath::FRand() < 0.35f) continue;
				M.Box(FVector(S * (Length * 0.5f + 5.f), Y, 0.5f), FVector(10.f, 3.f, 1.f), Fringe, ESurface::Cloth);
			}
		}
		if (bWorn)
		{
			// A corner kicked up and folded back.
			const float SX = FMath::RandBool() ? 1.f : -1.f, SY = FMath::RandBool() ? 1.f : -1.f;
			M.Box(FVector(SX * (Length * 0.5f - 22.f), SY * (Width * 0.5f - 22.f), 3.f), FVector(40.f, 40.f, 1.6f), Border, ESurface::Cloth, false, FRotator(SX * 6.f, 45.f * SX * SY, SY * 6.f));
		}
		return P;
	}
	// ---- Ceilings ----------------------------------------------------------------------------------

	ECeiling CeilingFor(const FString& ThemeName)
	{
		if (ThemeName.Contains(TEXT("Frost"))) return ECeiling::Icicles;
		if (ThemeName.Contains(TEXT("Crystal"))) return ECeiling::CrystalSpires;
		if (ThemeName.Contains(TEXT("Fungal"))) return ECeiling::Stalactites;
		if (ThemeName.Contains(TEXT("Rat")) || ThemeName.Contains(TEXT("Ember")) || ThemeName.Contains(TEXT("Overgrown"))) return ECeiling::Beams;
		if (ThemeName.Contains(TEXT("Engine"))) return ECeiling::Millframe;
		if (ThemeName.Contains(TEXT("Gloam"))) return ECeiling::BasaltColumns;
		if (ThemeName.Contains(TEXT("Heartstone"))) return ECeiling::Sinews;
		if (ThemeName.Contains(TEXT("Unmade"))) return ECeiling::Drift;
		return ECeiling::Ribs;
	}

	TArray<TPair<double, double>> InsideAlong(const TArray<FVector2D>& Outline, const FVector2D& Origin, const FVector2D& Dir)
	{
		// Every crossing of the line with an edge, sorted; between alternate crossings the line is inside.
		TArray<double> Hits;
		const int32 N = Outline.Num();
		for (int32 e = 0; e < N; ++e)
		{
			const FVector2D A = Outline[e], B = Outline[(e + 1) % N], AB = B - A;
			const double Den = Dir.X * AB.Y - Dir.Y * AB.X;
			if (FMath::Abs(Den) < 1e-9) continue;
			const FVector2D AO = A - Origin;
			const double T = (AO.X * AB.Y - AO.Y * AB.X) / Den;   // along the line
			const double U = (AO.X * Dir.Y - AO.Y * Dir.X) / Den;  // along the edge
			if (U >= 0.0 && U < 1.0) Hits.Add(T);
		}
		Hits.Sort();
		TArray<TPair<double, double>> Spans;
		for (int32 i = 0; i + 1 < Hits.Num(); i += 2) Spans.Add(TPair<double, double>(Hits[i], Hits[i + 1]));
		return Spans;
	}

	namespace Ceilings
	{
		bool NearDoorway(const TArray<TPair<FVector2D, FVector2D>>& Doorways, const FVector2D& P, float Reach)
		{
			for (const TPair<FVector2D, FVector2D>& D : Doorways)
			{
				const FVector2D AB = D.Value - D.Key;
				const double L2 = AB.X * AB.X + AB.Y * AB.Y;
				const double T = L2 > 0.0 ? FMath::Clamp(((P.X - D.Key.X) * AB.X + (P.Y - D.Key.Y) * AB.Y) / L2, 0.0, 1.0) : 0.0;
				if (FVector2D::Distance(P, D.Key + AB * T) < Reach) return true;
			}
			return false;
		}

		bool Inside(const TArray<FVector2D>& Outline, const FVector2D& P)
		{
			bool bIn = false;
			for (int32 i = 0, j = Outline.Num() - 1; i < Outline.Num(); j = i++)
			{
				const FVector2D& A = Outline[i];
				const FVector2D& B = Outline[j];
				if ((A.Y > P.Y) != (B.Y > P.Y) && P.X < (B.X - A.X) * (P.Y - A.Y) / (B.Y - A.Y) + A.X) bIn = !bIn;
			}
			return bIn;
		}

		float DistToWall(const TArray<FVector2D>& Outline, const FVector2D& P)
		{
			float Best = 1e9f;
			for (int32 e = 0; e < Outline.Num(); ++e)
			{
				const FVector2D A = Outline[e], AB = Outline[(e + 1) % Outline.Num()] - A;
				const double L2 = AB.X * AB.X + AB.Y * AB.Y;
				const double T = L2 > 0.0 ? FMath::Clamp(((P.X - A.X) * AB.X + (P.Y - A.Y) * AB.Y) / L2, 0.0, 1.0) : 0.0;
				Best = FMath::Min(Best, static_cast<float>(FVector2D::Distance(P, A + AB * T)));
			}
			return Best;
		}

		/** Offsets along Dir, Spacing apart, centred on the outline's extent that way. */
		TArray<double> Bays(const TArray<FVector2D>& Outline, const FVector2D& Dir, double Spacing)
		{
			double Lo = 1e18, Hi = -1e18;
			for (const FVector2D& P : Outline)
			{
				const double D = P.X * Dir.X + P.Y * Dir.Y;
				Lo = FMath::Min(Lo, D);
				Hi = FMath::Max(Hi, D);
			}
			TArray<double> Out;
			const int32 Count = FMath::Max(0, FMath::FloorToInt(static_cast<float>((Hi - Lo - 120.0) / Spacing)) + 1);
			const double Start = (Lo + Hi) * 0.5 - (Count - 1) * Spacing * 0.5;
			for (int32 k = 0; k < Count; ++k) Out.Add(Start + k * Spacing + 0.37);   // a hair off, so lines never graze a corner exactly
			return Out;
		}

		/** Each span of the line through Origin along Dir that's inside the room and at least MinLength long, trimmed back to the wall faces. */
		TArray<TPair<FVector2D, FVector2D>> Runs(const TArray<FVector2D>& Outline, const FVector2D& Origin, const FVector2D& Dir, float HalfWall, double MinLength)
		{
			TArray<TPair<FVector2D, FVector2D>> Out;
			for (const TPair<double, double>& Span : InsideAlong(Outline, Origin, Dir))
			{
				const double A = Span.Key + HalfWall, B = Span.Value - HalfWall;
				if (B - A >= MinLength) Out.Add(TPair<FVector2D, FVector2D>(Origin + Dir * A, Origin + Dir * B));
			}
			return Out;
		}

		void Member(Build::FMaker& M, const FVector& A, const FVector& B, float Thick, float Deep, const FLinearColor& C, ESurface S, float Overlap = 2.f)
		{
			M.Line(A, B, Thick, Deep, C, S, Overlap);
		}

		/** Members along the tops of the walls (a wall plate or cornice), skipping the short edges of curves. */
		void WallTops(Build::FMaker& M, const TArray<FVector2D>& Outline, float HalfWall, float Z, float Out, float Deep, const FLinearColor& C, ESurface S)
		{
			const int32 N = Outline.Num();
			for (int32 e = 0; e < N; ++e)
			{
				const FVector2D A = Outline[e], B = Outline[(e + 1) % N];
				const double L = FVector2D::Distance(A, B);
				if (L < 90.0) continue;
				const FVector2D U = (B - A) / L, In(-U.Y, U.X);
				const FVector2D Mid = (A + B) * 0.5 + In * (HalfWall + Out * 0.5);
				M.Box(FVector(Mid.X, Mid.Y, Z), FVector(L, Out, Deep), C, S, false, FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(U.Y, U.X)), 0.f));
			}
		}

		bool NearAny(const TArray<FVector2D>& Spots, const FVector2D& P, float Reach)
		{
			for (const FVector2D& S : Spots) if (FVector2D::Distance(S, P) < Reach) return true;
			return false;
		}

		/** What hangs lower than a torch's flame keeps this far (along the wall) from one. */
		constexpr float TorchReach = 110.f;

		void Beams(Build::FMaker& M, const TArray<FVector2D>& Outline, const FVector2D& Axis, const TArray<TPair<FVector2D, FVector2D>>& Doorways, float HalfWall, float H, const FStyle& St,
			const TArray<FVector2D>& Torches, TArray<FVector2D>& Feet, bool bStrapped = false)
		{
			// A great summer beam down the room's length, joists across it, and plates along the wall tops.
			// The engine halls build it heavier, in dark timber strapped with iron.
			const FVector2D Across(-Axis.Y, Axis.X);
			const FLinearColor Old = bStrapped ? St.DarkWood * 0.75f : St.DarkWood, Joist = bStrapped ? St.DarkWood * 0.95f : St.DarkWood * 1.25f;
			const ESurface Mat = ESurface::Wood;
			WallTops(M, Outline, HalfWall, H - 16.f, 22.f, 30.f, Old, Mat);
			if (bStrapped)
			{
				WallTops(M, Outline, HalfWall, H - 30.f, 24.f, 3.f, St.Iron, ESurface::Metal);   // an iron strap under the wall plate
			}
			for (const double V : Bays(Outline, Across, 900.0))   // one summer beam per 9 m of width
			{
				for (const TPair<FVector2D, FVector2D>& Run : Runs(Outline, Across * V, Axis, HalfWall, 300.0))
				{
					Member(M, FVector(Run.Key.X, Run.Key.Y, H - 56.f), FVector(Run.Value.X, Run.Value.Y, H - 56.f), 40.f, 44.f, Old, Mat, 0.f);
					// Posts' worth of bracing: angled struts from the wall up under each end.
					for (const FVector2D& End : { Run.Key, Run.Value })
					{
						Feet.Add(End);
						if (NearDoorway(Doorways, End, 200.f) || NearAny(Torches, End, TorchReach)) continue;
						const FVector2D Inward = (Run.Key + Run.Value) * 0.5 - End;
						const FVector2D Dir = Inward.GetSafeNormal();
						Member(M, FVector(End.X, End.Y, H - 190.f), FVector(End.X + Dir.X * 110.0, End.Y + Dir.Y * 110.0, H - 78.f), 22.f, 22.f, Old, Mat);
					}
				}
			}
			for (const double U : Bays(Outline, Axis, 170.0))
			{
				for (const TPair<FVector2D, FVector2D>& Run : Runs(Outline, Axis * U, Across, HalfWall, 120.0))
				{
					Member(M, FVector(Run.Key.X, Run.Key.Y, H - 17.f), FVector(Run.Value.X, Run.Value.Y, H - 17.f), 20.f, 30.f, Joist, Mat, 0.f);
				}
			}
		}

		void Ribs(Build::FMaker& M, const TArray<FVector2D>& Outline, const FVector2D& Axis, const TArray<TPair<FVector2D, FVector2D>>& Doorways,
			float HalfWall, float H, const FStyle& St, bool bGrand, const TArray<FVector2D>& Torches, TArray<FVector2D>& Feet)
		{
			// Arched stone ribs across the room springing from corbels, a ridge rib down its length with a
			// carved boss at each crossing, and a cornice round the wall tops.
			const FVector2D Across(-Axis.Y, Axis.X);
			const FLinearColor Rib = St.Stone, Corbel = St.Stone * 0.85f;
			WallTops(M, Outline, HalfWall, H - 20.f, 18.f, 26.f, Corbel, ESurface::Stone);
			constexpr float Thick = 30.f, Deep = 30.f;
			const float Top = H - Deep * 0.5f;
			for (const double U : Bays(Outline, Axis, bGrand ? 520.0 : 440.0))
			{
				for (const TPair<FVector2D, FVector2D>& Run : Runs(Outline, Axis * U, Across, HalfWall, 250.0))
				{
					const double L = FVector2D::Distance(Run.Key, Run.Value);
					const bool bNearDoor = NearDoorway(Doorways, Run.Key, 220.f) || NearDoorway(Doorways, Run.Value, 220.f);
					// Shallow over a doorway, so the rib's foot stays above the archway.
					const float Rise = bNearDoor ? 55.f : FMath::Clamp(static_cast<float>(L) * (bGrand ? 0.12f : 0.11f), 45.f, bGrand ? 125.f : 110.f);
					// An elliptical arch: it springs steeply from the corbels and flattens over the room, so it
					// stays high wherever anyone stands.
					constexpr int32 Steps = 10;
					FVector Prev;
					for (int32 k = 0; k <= Steps; ++k)
					{
						const float T = static_cast<float>(k) / Steps, X = 2.f * T - 1.f;
						const FVector2D P = Run.Key + (Run.Value - Run.Key) * T;
						const FVector Here(P.X, P.Y, Top - Rise * (1.f - FMath::Sqrt(FMath::Max(0.f, 1.f - X * X))));
						if (k > 0) Member(M, Prev, Here, Thick, Deep, Rib, ESurface::Stone, 6.f);
						Prev = Here;
					}
					for (const FVector2D& End : { Run.Key, Run.Value })
					{
						Feet.Add(End);   // (the rib itself comes down to the wall top here)
						if (NearDoorway(Doorways, End, 200.f) || NearAny(Torches, End, TorchReach)) continue;
						const FVector2D In = ((Run.Key + Run.Value) * 0.5 - End).GetSafeNormal();
						const FVector2D C = End + In * 12.0;
						const float Z = Top - Rise - Deep * 0.5f;
						M.Box(FVector(C.X, C.Y, Z - 22.f), FVector(28.f, 40.f, 44.f), Corbel, ESurface::Stone, false, FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(In.Y, In.X)), 0.f));
						const FVector2D C2 = End + In * 6.0;
						M.Box(FVector(C2.X, C2.Y, Z - 54.f), FVector(16.f, 30.f, 22.f), Corbel, ESurface::Stone, false, FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(In.Y, In.X)), 0.f));
					}
					// The boss where this rib meets the ridge (the ridge runs through the room's middle).
					const double Mid0 = (Run.Key - Axis * U).X * Across.X + (Run.Key - Axis * U).Y * Across.Y;
					const double Mid1 = (Run.Value - Axis * U).X * Across.X + (Run.Value - Axis * U).Y * Across.Y;
					if (Mid0 < -60.0 && Mid1 > 60.0)
					{
						const FVector2D B = Axis * U;
						M.Ball(FVector(B.X, B.Y, Top - 8.f), FVector(44.f, 44.f, 34.f), Rib * 1.1f, ESurface::Stone);
					}
				}
			}
			for (const TPair<FVector2D, FVector2D>& Run : Runs(Outline, FVector2D(0.0, 0.0) + Across * 0.37, Axis, HalfWall, 300.0))
			{
				Member(M, FVector(Run.Key.X, Run.Key.Y, Top + 2.f), FVector(Run.Value.X, Run.Value.Y, Top + 2.f), 24.f, 24.f, Rib, ESurface::Stone, 0.f);
			}
		}

		enum class EHang : uint8 { Rock, Columns, Sinews, Drift };

		void Stalactites(Build::FMaker& M, const TArray<FVector2D>& Outline, float H, const FStyle& St, bool bIcy, bool bCrystal, bool bGrand, EHang Hang = EHang::Rock)
		{
			// Clusters hanging from the rock, more in bigger caves; the longest in each cluster in the middle.
			double Area = 0.0;
			FVector2D Lo(1e9, 1e9), Hi(-1e9, -1e9);
			for (int32 i = 0; i < Outline.Num(); ++i)
			{
				const FVector2D& A = Outline[i];
				const FVector2D& B = Outline[(i + 1) % Outline.Num()];
				Area += A.X * B.Y - B.X * A.Y;
				Lo = FVector2D(FMath::Min(Lo.X, A.X), FMath::Min(Lo.Y, A.Y));
				Hi = FVector2D(FMath::Max(Hi.X, A.X), FMath::Max(Hi.Y, A.Y));
			}
			const int32 Clusters = FMath::Clamp(FMath::RoundToInt(static_cast<float>(FMath::Abs(Area) * 0.5 / 1e4) / 9.f), 6, 26);
			const float MaxLen = bGrand ? 95.f : 150.f;
			int32 Placed = 0;
			for (int32 Try = 0; Try < Clusters * 8 && Placed < Clusters; ++Try)
			{
				const FVector2D C(FMath::FRandRange(Lo.X, Hi.X), FMath::FRandRange(Lo.Y, Hi.Y));
				if (!Inside(Outline, C) || DistToWall(Outline, C) < 140.f) continue;
				++Placed;
				const int32 Count = FMath::RandRange(2, 6);
				for (int32 k = 0; k < Count; ++k)
				{
					const float Len = k == 0 ? FMath::FRandRange(MaxLen * 0.55f, MaxLen) : FMath::FRandRange(25.f, MaxLen * 0.6f);
					const float A = FMath::FRandRange(0.f, 2.f * PI), D = k == 0 ? 0.f : FMath::FRandRange(18.f, 70.f);
					const FVector At(C.X + FMath::Cos(A) * D, C.Y + FMath::Sin(A) * D, H - Len * 0.5f + 4.f);
					FLinearColor Col = FMath::RandBool() ? St.Stone : St.DarkStone;
					ESurface Surf = ESurface::Rock;
					if (bIcy || (bCrystal && FMath::FRand() < 0.35f)) { Col = St.Crystal; Surf = ESurface::Plain; }
					switch (Hang)
					{
					case EHang::Columns:   // basalt columns hanging flat-ended from the roof
						M.Cyl(At, FMath::FRandRange(26.f, 38.f), Len, Col, ESurface::Rock);
						break;
					case EHang::Sinews:    // strands of sinew, some ending in a swollen drop
						M.Cyl(At, FMath::FRandRange(4.f, 9.f), Len, St.Plant, ESurface::Skin);
						if (FMath::FRand() < 0.4f) M.Ball(At - FVector(0.f, 0.f, Len * 0.5f - 6.f), FVector(12.f, 12.f, 14.f), St.Plant * 1.2f, ESurface::Skin);
						break;
					case EHang::Drift:     // loose masonry drifting under the roof (its lowest corner no lower than a stalactite's tip)
					{
						const float Sz = FMath::Min(Len * 0.45f, 50.f);
						M.Box(FVector(At.X, At.Y, H - Len + Sz * 0.9f), FVector(Sz, Sz * FMath::FRandRange(0.6f, 1.f), Sz * FMath::FRandRange(0.5f, 0.8f)), Col, ESurface::Brick, false,
							FRotator(FMath::FRandRange(-35.f, 35.f), FMath::FRandRange(0.f, 360.f), FMath::FRandRange(-35.f, 35.f)));
						break;
					}
					default:
						M.Spike(At, Len * FMath::FRandRange(0.26f, 0.38f), Len, Col, Surf, FRotator(180.f + FMath::FRandRange(-5.f, 5.f), 0.f, FMath::FRandRange(-5.f, 5.f)));
						break;
					}
				}
				// Stubby knuckles of rock where the cluster meets the ceiling, so it grows out of the rock.
				for (int32 k = 0; k < (Hang == EHang::Drift ? 0 : 3); ++k)
				{
					const float A = FMath::FRandRange(0.f, 2.f * PI), D = FMath::FRandRange(20.f, 55.f), Len = FMath::FRandRange(14.f, 26.f);
					M.Spike(FVector(C.X + FMath::Cos(A) * D, C.Y + FMath::Sin(A) * D, H - Len * 0.5f + 2.f), Len * 1.6f, Len, St.DarkStone, ESurface::Rock, FRotator(180.f, 0.f, 0.f));
				}
			}
		}
	}

	FProp Ceiling(ECeiling Kind, const TArray<FVector2D>& Outline, const FVector2D& Axis, const TArray<TPair<FVector2D, FVector2D>>& Doorways,
		float HalfWall, float WallHeight, const FStyle& Style, bool bGrand, const TArray<FVector2D>& Torches, TArray<FVector2D>* OutFeet)
	{
		FProp P;
		P.Kind = EKind::Num;
		if (Outline.Num() < 3) return P;
		Build::FMaker M{ P };
		const FVector2D Long = Axis.GetSafeNormal();
		TArray<FVector2D> Feet;
		switch (Kind)
		{
		case ECeiling::Beams: Ceilings::Beams(M, Outline, Long, Doorways, HalfWall, WallHeight, Style, Torches, Feet); break;
		case ECeiling::Ribs: Ceilings::Ribs(M, Outline, Long, Doorways, HalfWall, WallHeight, Style, bGrand, Torches, Feet); break;
		case ECeiling::Stalactites: Ceilings::Stalactites(M, Outline, WallHeight, Style, false, false, bGrand); break;
		case ECeiling::Icicles: Ceilings::Stalactites(M, Outline, WallHeight, Style, true, false, bGrand); break;
		case ECeiling::CrystalSpires: Ceilings::Stalactites(M, Outline, WallHeight, Style, false, true, bGrand); break;
		case ECeiling::Millframe: Ceilings::Beams(M, Outline, Long, Doorways, HalfWall, WallHeight, Style, Torches, Feet, true); break;
		case ECeiling::BasaltColumns: Ceilings::Stalactites(M, Outline, WallHeight, Style, false, false, bGrand, Ceilings::EHang::Columns); break;
		case ECeiling::Sinews: Ceilings::Stalactites(M, Outline, WallHeight, Style, false, false, bGrand, Ceilings::EHang::Sinews); break;
		case ECeiling::Drift: Ceilings::Stalactites(M, Outline, WallHeight, Style, false, false, bGrand, Ceilings::EHang::Drift); break;
		default: break;
		}
		if (OutFeet) OutFeet->Append(Feet);
		return P;
	}
}
