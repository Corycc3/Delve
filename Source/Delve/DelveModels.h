#pragma once

#include "CoreMinimal.h"
#include "DungeonTypes.h"
#include "DelveModelIds.h"
#include "DelveModels.generated.h"

class AActor;
class USceneComponent;
class UProceduralMeshComponent;
class UMaterialInstanceDynamic;
struct FEnemyDef;

/**
 * Material roles used by the model library. Every section of a model is one role, and the game picks
 * the colour per role: tier colour for Metal, the enemy's colours for Body/Accent, and so on.
 * Must match the role list in Tools/ModelBuilder/meshkit.py.
 */
UENUM()
enum class EModelRole : uint8
{
	Metal, Grip, Trim, Gem, Skin, Cloth, Cloth2, Leather, Hair, Body, Accent, Eye, Dark, Bone, Flesh, Wood,
	Num UMETA(Hidden)
};

/** A colour for each material role. */
struct FModelPalette
{
	FLinearColor Colors[static_cast<int32>(EModelRole::Num)];
	/** What each role is made of (metal shines, cloth shows its weave...). */
	DelveSurfaces::ESurface Surfaces[static_cast<int32>(EModelRole::Num)];

	FModelPalette();
	FLinearColor& operator[](EModelRole Role) { return Colors[static_cast<int32>(Role)]; }
	const FLinearColor& operator[](EModelRole Role) const { return Colors[static_cast<int32>(Role)]; }
	DelveSurfaces::ESurface& Surface(EModelRole Role) { return Surfaces[static_cast<int32>(Role)]; }
	DelveSurfaces::ESurface Surface(EModelRole Role) const { return Surfaces[static_cast<int32>(Role)]; }
};

/** A model built in the world: one pivot per animated piece, its meshes, and its materials by role. */
USTRUCT()
struct FDelveRig
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> Pivots;

	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> Meshes;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Materials;

	TArray<FName> Slots;              // one per pivot
	TArray<FVector> RestLocations;    // one per pivot (relative to its parent)
	TArray<EModelRole> MaterialRoles; // one per material
	TArray<FLinearColor> MaterialColors;
	/** The tint last applied, so an unchanged tint (most frames) costs nothing. Alpha < 0: none yet. */
	FLinearColor LastTint = FLinearColor::White;
	float LastTintAlpha = -1.f;

	bool IsBuilt() const { return Meshes.Num() > 0; }
	int32 IndexOf(FName Slot) const { return Slots.IndexOfByKey(Slot); }
	USceneComponent* Find(FName Slot) const;
	FVector RestLocation(FName Slot) const;

	/** Temporarily tints every material (hit flash). RestoreColors puts the base colours back. */
	void TintAll(const FLinearColor& Color, float Alpha);
	void RestoreColors();
	void SetVisible(bool bVisible);
	/** Destroys every component this rig created. */
	void Destroy();
};

namespace DelveModels
{
	// ---- Raw data (DelveModelLibrary.cpp and DelveModelData*.cpp, generated) --------------
	/** One material role of one piece. Crease: faces meeting at more than this many degrees keep a
	 *  hard edge (60 for most things; split stone uses ~32). Data: NumTris * 9 values, 0.1 cm units.
	 *  Shade: the same layout, baked per corner by Tools/ModelBuilder/bake.py (sky visibility, edge, colour
	 *  variation; 0-255), handed to the material as vertex colour. */
	struct FSectionData { uint8 Role; uint8 Crease; int32 NumTris; const int16* Data; const uint8* Shade; };
	struct FPieceData { const TCHAR* Slot; float PivotX, PivotY, PivotZ; int32 FirstSection; int32 NumSections; };
	struct FModelData
	{
		const TCHAR* Name;
		int32 FirstPiece;
		int32 NumPieces;
		float RefRadius;        // enemies: the capsule the model was authored for
		float RefHalfHeight;
		float DisplayScale;     // pickups: how much to enlarge small things like rings
		float Center[3];
		float Extent[3];
	};
	int32 NumModels();
	const FModelData& GetModel(int32 Id);
	const FPieceData& GetPiece(int32 Index);
	const FSectionData& GetSection(int32 Index);
	int32 NumSections();

	// ---- Building -----------------------------------------------------------------------
	/** Builds a whole model under Parent: a pivot per piece at its (scaled) rest position, holding its mesh. */
	void Build(AActor* Owner, USceneComponent* Parent, int32 ModelId, const FVector& Scale, const FModelPalette& Palette,
		FDelveRig& OutRig, const FVector& Offset = FVector::ZeroVector);

	/** Builds a wearable's pieces onto the matching slots of an existing rig (armour on a body). */
	void BuildOnto(AActor* Owner, const FDelveRig& Body, int32 ModelId, const FVector& Scale, const FModelPalette& Palette, FDelveRig& OutGear);
	/** Works out a model's mesh data at a scale ahead of time (during floor loading), so spawning it later is instant. */
	void Prewarm(int32 ModelId, const FVector& Scale);

	/** Builds every piece at its rest position under Parent, centred on the origin (pickups, displays). */
	void BuildDisplay(AActor* Owner, USceneComponent* Parent, int32 ModelId, float Scale, const FModelPalette& Palette, FDelveRig& OutRig);

	// ---- Choosing models and colours ----------------------------------------------------
	/** The model for an item type, or INDEX_NONE. */
	int32 ItemModel(EItemType Type);
	/** Whether an item type is worn on the body (as opposed to held). */
	bool IsWornOnBody(EItemType Type);
	int32 EnemyModel(const FEnemyDef& Def);
	/** Length of a weapon model along +X from the grip (for scaling enemy weapons). */
	float ModelLength(int32 ModelId);

	/** The humanoid frame (Tools/ModelBuilder/body.py): shoulder to the middle of the hand, and the hand in arm space. */
	constexpr float ArmReach = 57.f;
	inline const FVector HandOffset(1.5f, 0.f, -57.f);

	FModelPalette ItemPalette(const FItemData& Item);
	FModelPalette EnemyPalette(const FEnemyDef& Def);
	FModelPalette AdventurerPalette();
}
