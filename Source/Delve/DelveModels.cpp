#include "DelveModels.h"
#include "EnemyCatalog.h"
#include "ProceduralMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/Actor.h"

FModelPalette::FModelPalette()
{
	auto Set = [this](EModelRole Role, const FLinearColor& Color) { Colors[static_cast<int32>(Role)] = Color; };
	using DelveSurfaces::ESurface;
	static const ESurface RoleSurfaces[static_cast<int32>(EModelRole::Num)] = {
		ESurface::Metal,    // Metal
		ESurface::Leather,  // Grip: leather wrap
		ESurface::Metal,    // Trim
		ESurface::Plain,    // Gem
		ESurface::Skin,     // Skin
		ESurface::Cloth,    // Cloth
		ESurface::Cloth,    // Cloth2
		ESurface::Leather,  // Leather
		ESurface::Hair,     // Hair
		ESurface::Skin,     // Body (monsters set theirs by name)
		ESurface::Plain,    // Accent
		ESurface::Plain,    // Eye
		ESurface::Leather,  // Dark
		ESurface::Bone,     // Bone
		ESurface::Skin,     // Flesh
		ESurface::Wood,     // Wood
	};
	for (int32 r = 0; r < static_cast<int32>(EModelRole::Num); ++r)
	{
		Surfaces[r] = RoleSurfaces[r];
	}
	Set(EModelRole::Metal,   FLinearColor(0.6f, 0.62f, 0.66f));
	Set(EModelRole::Grip,    FLinearColor(0.28f, 0.17f, 0.09f));
	Set(EModelRole::Trim,    FLinearColor(0.35f, 0.35f, 0.38f));
	Set(EModelRole::Gem,     FLinearColor(0.35f, 0.65f, 1.f));
	Set(EModelRole::Skin,    FLinearColor(0.95f, 0.8f, 0.68f));
	Set(EModelRole::Cloth,   FLinearColor(0.24f, 0.36f, 0.58f));
	Set(EModelRole::Cloth2,  FLinearColor(0.3f, 0.25f, 0.2f));
	Set(EModelRole::Leather, FLinearColor(0.36f, 0.22f, 0.12f));
	Set(EModelRole::Hair,    FLinearColor(0.32f, 0.19f, 0.09f));
	Set(EModelRole::Body,    FLinearColor(0.5f, 0.5f, 0.5f));
	Set(EModelRole::Accent,  FLinearColor(0.3f, 0.3f, 0.3f));
	Set(EModelRole::Eye,     FLinearColor(1.f, 0.8f, 0.35f));
	Set(EModelRole::Dark,    FLinearColor(0.05f, 0.04f, 0.04f));
	Set(EModelRole::Bone,    FLinearColor(0.88f, 0.85f, 0.74f));
	Set(EModelRole::Flesh,   FLinearColor(0.75f, 0.22f, 0.28f));
	Set(EModelRole::Wood,    FLinearColor(0.42f, 0.27f, 0.14f));
}

// =============================================================================================
// FDelveRig

USceneComponent* FDelveRig::Find(FName Slot) const
{
	const int32 Index = IndexOf(Slot);
	return Pivots.IsValidIndex(Index) ? Pivots[Index].Get() : nullptr;
}

FVector FDelveRig::RestLocation(FName Slot) const
{
	const int32 Index = IndexOf(Slot);
	return RestLocations.IsValidIndex(Index) ? RestLocations[Index] : FVector::ZeroVector;
}

void FDelveRig::TintAll(const FLinearColor& Color, float Alpha)
{
	// Called every frame for every monster; most frames nothing has changed, and setting a material
	// parameter isn't free (it's sent to the render thread).
	if (Alpha == LastTintAlpha && (Alpha <= 0.f || Color.Equals(LastTint)))
	{
		return;
	}
	LastTint = Color;
	LastTintAlpha = Alpha;
	static const FName ColorParam(TEXT("Color"));
	for (int32 i = 0; i < Materials.Num(); ++i)
	{
		if (Materials[i])
		{
			Materials[i]->SetVectorParameterValue(ColorParam, FMath::Lerp(MaterialColors[i], Color, Alpha));
		}
	}
}

void FDelveRig::RestoreColors()
{
	TintAll(FLinearColor::White, 0.f);
}

void FDelveRig::SetVisible(bool bVisible)
{
	for (UProceduralMeshComponent* Mesh : Meshes)
	{
		if (Mesh)
		{
			Mesh->SetVisibility(bVisible);
		}
	}
}

void FDelveRig::Destroy()
{
	for (UProceduralMeshComponent* Mesh : Meshes)
	{
		if (Mesh)
		{
			Mesh->DestroyComponent();
		}
	}
	for (USceneComponent* Pivot : Pivots)
	{
		if (Pivot)
		{
			Pivot->DestroyComponent();
		}
	}
	Pivots.Reset();
	Meshes.Reset();
	Materials.Reset();
	LastTintAlpha = -1.f;
	Slots.Reset();
	RestLocations.Reset();
	MaterialRoles.Reset();
	MaterialColors.Reset();
}

// =============================================================================================
// Building

namespace DelveModels
{
	namespace
	{
		/** One section's ready-to-upload vertex data. */
		struct FBuiltSection
		{
			TArray<FVector> Vertices;
			TArray<FVector> Normals;
			TArray<int32> Triangles;
			TArray<FVector2D> UVs;
			TArray<FColor> Colors;   // baked shading per corner
		};

		/**
		 * Builds (or fetches) one section's vertex data at a given scale. Smooth normals mean welding
		 * corners and averaging faces, which isn't free, and a room spawns the same monsters over and
		 * over, so each section is built once per scale and reused.
		 */
		const FBuiltSection& GetBuiltSection(int32 SectionIndex, const FSectionData& Section, const FVector& Scale)
		{
			static TMap<FIntVector4, TSharedPtr<FBuiltSection>> Cache;
			const FIntVector4 Key(SectionIndex, FMath::RoundToInt(Scale.X * 1000.f), FMath::RoundToInt(Scale.Y * 1000.f), FMath::RoundToInt(Scale.Z * 1000.f));
			if (const TSharedPtr<FBuiltSection>* Found = Cache.Find(Key))
			{
				return **Found;
			}
			TSharedPtr<FBuiltSection> Built = MakeShared<FBuiltSection>();
			TArray<FVector>& Vertices = Built->Vertices;
			TArray<FVector>& Normals = Built->Normals;
			TArray<int32>& Triangles = Built->Triangles;
			TArray<FVector2D>& UVs = Built->UVs;
			TArray<FColor>& Colors = Built->Colors;
			Vertices.Reserve(Section.NumTris * 3);
			Normals.Reserve(Section.NumTris * 3);
			Triangles.Reserve(Section.NumTris * 6);
			UVs.Reserve(Section.NumTris * 3);
			Colors.Reserve(Section.NumTris * 3);

			// Smooth shading: corners that share a position average their faces' normals, except across
			// sharp creases (more than the section's crease angle, usually 60 degrees), which stay crisp -
			// blades, box edges, helmet rims, split stone.
			const int16* SectionData = Section.Data;
			TMap<FIntVector, FVector> Smooth;
			Smooth.Reserve(Section.NumTris * 2);
			TArray<FVector> FaceNormals;
			FaceNormals.SetNumUninitialized(Section.NumTris);
			auto Corner = [SectionData](int32 Tri, int32 K)
			{
				const int16* P = SectionData + Tri * 9 + K * 3;
				return FIntVector(P[0], P[1], P[2]);
			};
			for (int32 t = 0; t < Section.NumTris; ++t)
			{
				const int16* T = SectionData + t * 9;
				const FVector A(T[0] * Scale.X, T[1] * Scale.Y, T[2] * Scale.Z);
				const FVector B(T[3] * Scale.X, T[4] * Scale.Y, T[5] * Scale.Z);
				const FVector C(T[6] * Scale.X, T[7] * Scale.Y, T[8] * Scale.Z);
				const FVector Weighted = FVector::CrossProduct(B - A, C - A);   // area-weighted
				FaceNormals[t] = Weighted.GetSafeNormal();
				for (int32 K = 0; K < 3; ++K)
				{
					Smooth.FindOrAdd(Corner(t, K), FVector::ZeroVector) += Weighted;
				}
			}
			const float CreaseCos = FMath::Cos(FMath::DegreesToRadians(static_cast<float>(Section.Crease > 0 ? Section.Crease : 60)));

			for (int32 t = 0; t < Section.NumTris; ++t)
			{
				const int16* T = SectionData + t * 9;
				const FVector A(T[0] * 0.1f * Scale.X, T[1] * 0.1f * Scale.Y, T[2] * 0.1f * Scale.Z);
				const FVector B(T[3] * 0.1f * Scale.X, T[4] * 0.1f * Scale.Y, T[5] * 0.1f * Scale.Z);
				const FVector C(T[6] * 0.1f * Scale.X, T[7] * 0.1f * Scale.Y, T[8] * 0.1f * Scale.Z);
				const FVector Normal = FaceNormals[t];
				const int32 Base = Vertices.Num();
				Vertices.Add(A); Vertices.Add(B); Vertices.Add(C);
				for (int32 K = 0; K < 3; ++K)
				{
					const FVector Shared = Smooth.FindChecked(Corner(t, K)).GetSafeNormal();
					Normals.Add(FVector::DotProduct(Shared, Normal) >= CreaseCos ? Shared : Normal);
				}
				UVs.Add(FVector2D(0.f, 0.f)); UVs.Add(FVector2D(1.f, 0.f)); UVs.Add(FVector2D(0.f, 1.f));
				for (int32 K = 0; K < 3; ++K)
				{
					const uint8* S = Section.Shade ? Section.Shade + t * 9 + K * 3 : nullptr;
					Colors.Add(S ? FColor(S[0], S[1], S[2], 255) : FColor(255, 128, 128, 255));
				}
				// Both windings, so faces show whichever way round the renderer expects; the normal stays outward.
				Triangles.Add(Base); Triangles.Add(Base + 1); Triangles.Add(Base + 2);
				Triangles.Add(Base); Triangles.Add(Base + 2); Triangles.Add(Base + 1);
			}
			Cache.Add(Key, Built);
			return *Built;
		}

		/** How strongly a role's raised edges are rubbed bright by the baked shading (purely visual). */
		float BakedWear(EModelRole Role)
		{
			return Role == EModelRole::Metal ? 1.f : Role == EModelRole::Trim ? 0.8f : 0.35f;
		}

		/** Creates the mesh for one piece. Geometry is scaled per axis before normals are worked out. */
		UProceduralMeshComponent* MakePieceMesh(AActor* Owner, USceneComponent* Parent, int32 PieceIndex, const FVector& Scale,
			const FVector& Offset, const FModelPalette& Palette, FDelveRig& Rig)
		{
			const FPieceData& Piece = GetPiece(PieceIndex);
			UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(Owner);
			Mesh->SetMobility(EComponentMobility::Movable);
			Mesh->SetupAttachment(Parent);
			Mesh->SetRelativeLocation(Offset);
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->SetCastShadow(true);

			for (int32 s = 0; s < Piece.NumSections; ++s)
			{
				const FSectionData& Section = GetSection(Piece.FirstSection + s);
				const FBuiltSection& Built = GetBuiltSection(Piece.FirstSection + s, Section, Scale);
				const TArray<FVector>& Vertices = Built.Vertices;
				const TArray<FVector>& Normals = Built.Normals;
				const TArray<int32>& Triangles = Built.Triangles;
				const TArray<FVector2D>& UVs = Built.UVs;
				Mesh->CreateMeshSection(s, Vertices, Triangles, Normals, UVs, Built.Colors, TArray<FProcMeshTangent>(), false);

				const EModelRole Role = static_cast<EModelRole>(FMath::Min<int32>(Section.Role, static_cast<int32>(EModelRole::Num) - 1));
				// Its own instance (hit flashes recolour it), projected in the model's space so the pattern moves with it.
				UMaterialInstanceDynamic* MID = Dungeon::ApplySurface(Mesh, Palette[Role], Palette.Surface(Role), s, true, false);
				if (MID)
				{
					// Baked shading in the vertex colours (the material ignores them unless Baked is on); metal
					// edges are rubbed brighter than leather, cloth or hide.
					MID->SetScalarParameterValue(TEXT("Baked"), 1.f);
					MID->SetScalarParameterValue(TEXT("Wear"), BakedWear(Role));
				}
				Rig.Materials.Add(MID);
				Rig.LastTintAlpha = -1.f;   // new materials: the next tint must be applied
				Rig.MaterialRoles.Add(Role);
				Rig.MaterialColors.Add(Palette[Role]);
			}
			Mesh->RegisterComponent();
			Rig.Meshes.Add(Mesh);
			return Mesh;
		}

		FVector PiecePivot(const FPieceData& Piece, const FVector& Scale)
		{
			return FVector(Piece.PivotX * Scale.X, Piece.PivotY * Scale.Y, Piece.PivotZ * Scale.Z);
		}
	}

	void Build(AActor* Owner, USceneComponent* Parent, int32 ModelId, const FVector& Scale, const FModelPalette& Palette, FDelveRig& OutRig, const FVector& Offset)
	{
		if (!Owner || !Parent || ModelId < 0 || ModelId >= NumModels())
		{
			return;
		}
		const FModelData& Model = GetModel(ModelId);
		for (int32 p = 0; p < Model.NumPieces; ++p)
		{
			const int32 PieceIndex = Model.FirstPiece + p;
			const FPieceData& Piece = GetPiece(PieceIndex);
			USceneComponent* Pivot = NewObject<USceneComponent>(Owner);
			Pivot->SetMobility(EComponentMobility::Movable);
			Pivot->SetupAttachment(Parent);
			const FVector Rest = Offset + PiecePivot(Piece, Scale);
			Pivot->SetRelativeLocation(Rest);
			Pivot->RegisterComponent();
			OutRig.Pivots.Add(Pivot);
			OutRig.Slots.Add(FName(Piece.Slot));
			OutRig.RestLocations.Add(Rest);
			MakePieceMesh(Owner, Pivot, PieceIndex, Scale, FVector::ZeroVector, Palette, OutRig);
		}
	}

	void BuildOnto(AActor* Owner, const FDelveRig& Body, int32 ModelId, const FVector& Scale, const FModelPalette& Palette, FDelveRig& OutGear)
	{
		if (!Owner || ModelId < 0 || ModelId >= NumModels())
		{
			return;
		}
		const FModelData& Model = GetModel(ModelId);
		for (int32 p = 0; p < Model.NumPieces; ++p)
		{
			const FPieceData& Piece = GetPiece(Model.FirstPiece + p);
			if (USceneComponent* Slot = Body.Find(FName(Piece.Slot)))
			{
				MakePieceMesh(Owner, Slot, Model.FirstPiece + p, Scale, FVector::ZeroVector, Palette, OutGear);
			}
		}
	}

	void BuildDisplay(AActor* Owner, USceneComponent* Parent, int32 ModelId, float Scale, const FModelPalette& Palette, FDelveRig& OutRig)
	{
		if (!Owner || !Parent || ModelId < 0 || ModelId >= NumModels())
		{
			return;
		}
		const FModelData& Model = GetModel(ModelId);
		const FVector Centre(Model.Center[0], Model.Center[1], Model.Center[2]);
		const FVector S(Scale);
		for (int32 p = 0; p < Model.NumPieces; ++p)
		{
			const FPieceData& Piece = GetPiece(Model.FirstPiece + p);
			MakePieceMesh(Owner, Parent, Model.FirstPiece + p, S, (FVector(Piece.PivotX, Piece.PivotY, Piece.PivotZ) - Centre) * Scale, Palette, OutRig);
		}
	}

	// =========================================================================================
	// Choosing models

	int32 ItemModel(EItemType Type)
	{
		switch (Type)
		{
		case EItemType::ShortSword:         return EDelveModel::ShortSword;
		case EItemType::Longsword:          return EDelveModel::Longsword;
		case EItemType::TwoHandedSword:     return EDelveModel::TwoHandedSword;
		case EItemType::BattleAxe:          return EDelveModel::BattleAxe;
		case EItemType::Halberd:            return EDelveModel::Halberd;
		case EItemType::Mace:               return EDelveModel::Mace;
		case EItemType::Warhammer:          return EDelveModel::Warhammer;
		case EItemType::TwoHandedWarhammer: return EDelveModel::TwoHandedWarhammer;
		case EItemType::Trident:            return EDelveModel::Trident;
		case EItemType::SmallShield:        return EDelveModel::SmallShield;
		case EItemType::LargeShield:        return EDelveModel::LargeShield;
		case EItemType::Helmet:             return EDelveModel::Helmet;
		case EItemType::PlateArmour:        return EDelveModel::PlateArmour;
		case EItemType::ChainArmour:        return EDelveModel::ChainArmour;
		case EItemType::PlateLegs:          return EDelveModel::PlateLegs;
		case EItemType::Boots:              return EDelveModel::Boots;
		case EItemType::Gloves:             return EDelveModel::Gloves;
		case EItemType::Ring:               return EDelveModel::Ring;
		case EItemType::Necklace:           return EDelveModel::Necklace;
		case EItemType::Bracelet:           return EDelveModel::Bracelet;
		case EItemType::Backpack:           return EDelveModel::Backpack;
		default:                            return INDEX_NONE;
		}
	}

	bool IsWornOnBody(EItemType Type)
	{
		switch (Type)
		{
		case EItemType::Helmet:
		case EItemType::PlateArmour:
		case EItemType::ChainArmour:
		case EItemType::PlateLegs:
		case EItemType::Boots:
		case EItemType::Gloves:
		case EItemType::Necklace:
		case EItemType::Bracelet:
		case EItemType::Backpack:
			return true;
		default:
			return false;
		}
	}

	int32 EnemyModel(const FEnemyDef& Def)
	{
		// Bosses go by their archetype, regular monsters by name.
		const FString& Key = Def.Title.IsEmpty() ? Def.Name : Def.Title;
		struct FEntry { const TCHAR* Name; int32 Model; };
		static const FEntry Table[] =
		{
			{ TEXT("Zombie"), EDelveModel::Zombie },             { TEXT("Bog Corpse"), EDelveModel::Zombie },
			{ TEXT("Skeleton"), EDelveModel::Skeleton },         { TEXT("Skeleton Archer"), EDelveModel::Skeleton },
			{ TEXT("Slime"), EDelveModel::Slime },               { TEXT("Slimeling"), EDelveModel::Slime },
			{ TEXT("Giant Rat"), EDelveModel::Rat },             { TEXT("Cave Bat"), EDelveModel::Bat },
			{ TEXT("Giant Spider"), EDelveModel::Spider },       { TEXT("Goblin Raider"), EDelveModel::Goblin },
			{ TEXT("Cultist"), EDelveModel::Cultist },           { TEXT("Stone Golem"), EDelveModel::Golem },
			{ TEXT("Wraith"), EDelveModel::Wraith },             { TEXT("Mushroom Brute"), EDelveModel::Mushroom },
			{ TEXT("Imp"), EDelveModel::Imp },                   { TEXT("Mimic"), EDelveModel::Mimic },
			{ TEXT("Slagback"), EDelveModel::Slagback },         { TEXT("Rime Lurker"), EDelveModel::RimeLurker },
			{ TEXT("Prism Warden"), EDelveModel::PrismWarden },     { TEXT("Arc Sentry"), EDelveModel::ArcSentry },
			{ TEXT("Gloam Stalker"), EDelveModel::GloamStalker }, { TEXT("Stonewatch"), EDelveModel::Stonewatch },
			{ TEXT("Vein Leech"), EDelveModel::VeinLeech },       { TEXT("Echo"), EDelveModel::Echo },
			// Boss archetypes
			{ TEXT("Bone Colossus"), EDelveModel::Skeleton },    { TEXT("Rotting Abomination"), EDelveModel::Ogre },
			{ TEXT("Slime Monarch"), EDelveModel::Slime },       { TEXT("Broodmother"), EDelveModel::Spider },
			{ TEXT("Rat King"), EDelveModel::Rat },              { TEXT("Goblin Warchief"), EDelveModel::Goblin },
			{ TEXT("High Cultist"), EDelveModel::Cultist },      { TEXT("Stone Titan"), EDelveModel::Golem },
			{ TEXT("Wailing Spectre"), EDelveModel::Wraith },    { TEXT("Ember Fiend"), EDelveModel::Imp },
			{ TEXT("Fungal Behemoth"), EDelveModel::Mushroom },  { TEXT("Grave Knight"), EDelveModel::Knight },
			{ TEXT("Mire Serpent"), EDelveModel::Serpent },      { TEXT("Crystal Sentinel"), EDelveModel::Golem },
			{ TEXT("Pestilent Herald"), EDelveModel::Cultist },  { TEXT("Iron Juggernaut"), EDelveModel::Knight },
			{ TEXT("Bat Matriarch"), EDelveModel::Bat },         { TEXT("Hollow Monk"), EDelveModel::Cultist },
			{ TEXT("Gorehound"), EDelveModel::Hound },           { TEXT("Lich Scholar"), EDelveModel::Cultist },
			{ TEXT("Furnace Golem"), EDelveModel::Golem },       { TEXT("Twin-Headed Ogre"), EDelveModel::OgreTwinHead },
			{ TEXT("Dusk Moth Queen"), EDelveModel::Moth },      { TEXT("Ooze Tyrant"), EDelveModel::Slime },
			{ TEXT("Headsman"), EDelveModel::Knight },
		};
		for (const FEntry& Entry : Table)
		{
			if (Key.Equals(Entry.Name, ESearchCase::IgnoreCase))
			{
				return Entry.Model;
			}
		}
		switch (Def.Shape)
		{
		case EBodyShape::Blob:   return EDelveModel::Slime;
		case EBodyShape::Beast:  return EDelveModel::Hound;
		case EBodyShape::Flyer:  return EDelveModel::Bat;
		case EBodyShape::Brute:  return EDelveModel::Ogre;
		case EBodyShape::Wisp:   return EDelveModel::Wraith;
		default:                 return EDelveModel::Zombie;
		}
	}

	float ModelLength(int32 ModelId)
	{
		const FModelData& Model = GetModel(ModelId);
		return FMath::Max(1.f, Model.Center[0] + Model.Extent[0]);
	}

	// =========================================================================================
	// Colours

	FModelPalette ItemPalette(const FItemData& Item)
	{
		FModelPalette P;
		FLinearColor Tint = Dungeon::TierColor(Dungeon::TierOf(Item.Level));
		if (Item.IsMagical())
		{
			Tint = Dungeon::Opaque(FMath::Lerp(Tint, Dungeon::ItemAccentColor(Item), 0.35f));
		}
		if (Item.Type == EItemType::ChainArmour)
		{
			Tint = Dungeon::Opaque(Tint * 0.8f);
		}
		P.Surface(EModelRole::Metal) = Item.Type == EItemType::ChainArmour ? DelveSurfaces::ESurface::Mail : DelveSurfaces::ESurface::Metal;
		P.Surface(EModelRole::Trim) = DelveSurfaces::ESurface::Iron;   // guards, bands and fittings: blackened, hammered
		P.Surface(EModelRole::Gem) = DelveSurfaces::ESurface::Gem;     // pommel stones, the shield boss, jewellery
		P[EModelRole::Metal] = Tint;
		P[EModelRole::Trim] = Dungeon::Opaque(Tint * 0.55f);
		const bool bJewellery = Item.Type == EItemType::Ring || Item.Type == EItemType::Necklace || Item.Type == EItemType::Bracelet;
		P[EModelRole::Gem] = (Item.IsMagical() || bJewellery) ? Dungeon::ItemAccentColor(Item) : Dungeon::Opaque(Tint * 1.25f);
		return P;
	}

	FModelPalette EnemyPalette(const FEnemyDef& Def)
	{
		FModelPalette P;
		P[EModelRole::Body] = Def.Color;
		P[EModelRole::Skin] = Def.Color;
		P.Surface(EModelRole::Body) = DelveSurfaces::ForMonster(Def.Name);
		P.Surface(EModelRole::Skin) = P.Surface(EModelRole::Body);
		P[EModelRole::Accent] = Def.Accent;
		const float Lum = Def.Accent.R * 0.3f + Def.Accent.G * 0.59f + Def.Accent.B * 0.11f;
		P[EModelRole::Eye] = Lum > 0.4f ? Dungeon::Opaque(Def.Accent * 1.2f) : FLinearColor(1.f, 0.78f, 0.3f);
		P[EModelRole::Metal] = FLinearColor(0.45f, 0.42f, 0.4f);   // monsters' weapons: old, dull iron
		P[EModelRole::Trim] = FLinearColor(0.28f, 0.26f, 0.24f);
		P[EModelRole::Gem] = P[EModelRole::Eye];
		return P;
	}

	FModelPalette AdventurerPalette()
	{
		// Style C4: a red quilted gambeson, olive trousers, dark leather. No cloak.
		auto Hex = [](uint32 RGB) { return FLinearColor(FColor((RGB >> 16) & 255, (RGB >> 8) & 255, RGB & 255)); };
		FModelPalette P;
		P[EModelRole::Skin] = Hex(0xd9a888);
		P[EModelRole::Hair] = Hex(0x3b2a1d);
		P[EModelRole::Cloth] = Hex(0x8f2f2f);
		P[EModelRole::Body] = Hex(0x6e2323);
		P.Surface(EModelRole::Body) = DelveSurfaces::ESurface::Cloth;      // the gambeson
		P.Surface(EModelRole::Accent) = DelveSurfaces::ESurface::Cloth;
		P[EModelRole::Cloth2] = Hex(0x4b4a3c);
		P[EModelRole::Leather] = Hex(0x4a3220);
		P[EModelRole::Grip] = Hex(0x6b4a2e);
		P[EModelRole::Trim] = Hex(0x5b5f66);
		P[EModelRole::Accent] = Hex(0x2e4a36);
		P[EModelRole::Dark] = Hex(0x1d1820);
		return P;
	}
}

void DelveModels::Prewarm(int32 ModelId, const FVector& Scale)
{
	if (ModelId < 0 || ModelId >= NumModels())
	{
		return;
	}
	const FModelData& Model = GetModel(ModelId);
	for (int32 p = 0; p < Model.NumPieces; ++p)
	{
		const FPieceData& Piece = GetPiece(Model.FirstPiece + p);
		for (int32 s = 0; s < Piece.NumSections; ++s)
		{
			GetBuiltSection(Piece.FirstSection + s, GetSection(Piece.FirstSection + s), Scale);
		}
	}
}
