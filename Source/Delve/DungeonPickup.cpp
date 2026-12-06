#include "DungeonPickup.h"
#include "DungeonCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "ProceduralMeshComponent.h"
#include "DelveKeys.h"
#include "DelveEnchanter.h"

ADungeonPickup::ADungeonPickup()
{
	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Root);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Holder = CreateDefaultSubobject<USceneComponent>(TEXT("Holder"));
	Holder->SetupAttachment(Root);
}

void ADungeonPickup::InitPickup(EPickupType InType, const FItemData& InItem, int32 InAmount, int32 InKeyIndex)
{
	PickupType = InType;
	Item = InItem;
	Amount = InAmount;
	KeyIndex = InKeyIndex;
	BobPhase = FMath::FRandRange(0.f, 6.f);

	Mesh->SetVisibility(false);
	FModelPalette Palette;
	int32 ModelId = INDEX_NONE;
	float Scale = 1.f;

	switch (PickupType)
	{
	case EPickupType::Gear:
	{
		// Weapons stand on end; everything else floats level, small things enlarged so they're easy to spot.
		ModelId = DelveModels::ItemModel(Item.Type);
		if (ModelId == INDEX_NONE)
		{
			break;
		}
		const DelveModels::FModelData& Data = DelveModels::GetModel(ModelId);
		const bool bWeapon = Dungeon::TypeInfo(Item.Type).bWeapon;
		Scale = bWeapon ? 0.75f : Data.DisplayScale;
		Palette = DelveModels::ItemPalette(Item);
		Holder->SetRelativeLocation(FVector(0.f, 0.f, bWeapon ? 20.f + Data.Extent[0] * Scale : 50.f + Data.Extent[2] * Scale));
		Holder->SetRelativeRotation(bWeapon ? FRotator(90.f, 0.f, 0.f) : FRotator::ZeroRotator);

		if (Item.IsRare())
		{
			MagicGlow = NewObject<UPointLightComponent>(this);
			MagicGlow->SetMobility(EComponentMobility::Movable);
			MagicGlow->SetupAttachment(Root);
			MagicGlow->SetRelativeLocation(FVector(0.f, 0.f, 120.f));
			MagicGlow->SetIntensityUnits(ELightUnits::Candelas);
			MagicGlow->SetIntensity(200.f);
			MagicGlow->SetAttenuationRadius(500.f);
			MagicGlow->SetLightColor(Dungeon::ItemAccentColor(Item));
			MagicGlow->SetCastShadows(false);
			MagicGlow->RegisterComponent();
		}
		break;
	}

	case EPickupType::Gold:
		ModelId = EDelveModel::GoldPile;
		Scale = FMath::Clamp(0.9f + Amount / 150.f, 0.9f, 2.2f);
		Palette[EModelRole::Metal] = FLinearColor(1.f, 0.78f, 0.15f);
		BaseHeight = 10.f;
		break;

	case EPickupType::Draught:
		ModelId = EDelveModel::Draught;
		Scale = 1.6f;
		Palette[EModelRole::Gem] = FLinearColor(0.9f, 0.08f, 0.12f);
		Palette[EModelRole::Metal] = FLinearColor(0.75f, 0.85f, 0.9f);
		Palette[EModelRole::Trim] = FLinearColor(0.5f, 0.33f, 0.18f);
		BaseHeight = 60.f;
		break;

	case EPickupType::Key:
	{
		// The key's own design: an old iron key standing on end, bow up, turning slowly.
		BaseHeight = 80.f;
		KeyMesh = NewObject<UProceduralMeshComponent>(this);
		KeyMesh->SetupAttachment(Holder);
		KeyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		KeyMesh->RegisterComponent();
		TArray<FVector> Vertices, Normals;
		TArray<int32> Triangles;
		DelveKeys::BuildSolid(KeyIndex, 1.f, 2.4f, Vertices, Triangles, Normals);
		KeyMesh->CreateMeshSection(0, Vertices, Triangles, Normals, TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), false);
		KeyMesh->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));   // shank upright, bow at the top
		Dungeon::ApplySurface(KeyMesh, Dungeon::KeyIron(KeyIndex), DelveSurfaces::ESurface::Metal, 0, false, false);   // it turns: the pattern turns with it
		break;
	}

	case EPickupType::BenchPiece:
	{
		// One of the enchanter's tools, made large enough to spot, turning in a violet glow.
		BaseHeight = 110.f;   // (it can hover over a hoard)
		constexpr float Enlarge = 3.5f;
		for (const DelveProps::FPart& Part : DelveEnchanter::PieceProp(Amount).Parts)
		{
			UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(this);
			Piece->SetMobility(EComponentMobility::Movable);
			Piece->SetStaticMesh(Dungeon::LoadMesh(DelveProps::MeshPath(Part.Shape)));
			Piece->SetupAttachment(Holder);
			Piece->SetRelativeLocation(Part.Location * Enlarge);
			Piece->SetRelativeRotation(Part.Rotation);
			Piece->SetRelativeScale3D(Part.Size * (Enlarge / 100.f));
			Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Piece->RegisterComponent();
			Dungeon::ApplySurface(Piece, Part.Color, Part.Surface, 0, false, false);
		}
		MagicGlow = NewObject<UPointLightComponent>(this);
		MagicGlow->SetMobility(EComponentMobility::Movable);
		MagicGlow->SetupAttachment(Root);
		MagicGlow->SetRelativeLocation(FVector(0.f, 0.f, 120.f));
		MagicGlow->SetIntensityUnits(ELightUnits::Candelas);
		MagicGlow->SetIntensity(260.f);
		MagicGlow->SetAttenuationRadius(600.f);
		MagicGlow->SetLightColor(DelveEnchanter::GlowColor());
		MagicGlow->SetCastShadows(false);
		MagicGlow->RegisterComponent();
		break;
	}
	}

	if (ModelId != INDEX_NONE)
	{
		DelveModels::BuildDisplay(this, Holder, ModelId, Scale, Palette, Model);
	}
	if (PickupType != EPickupType::Gear)
	{
		Holder->SetRelativeLocation(FVector(0.f, 0.f, BaseHeight));
	}

	// Brief delay so things don't vanish the instant they drop.
	ArmTime = GetWorld()->GetTimeSeconds() + 0.35f;
}

FString ADungeonPickup::GetDisplayName() const
{
	switch (PickupType)
	{
	case EPickupType::Gear:    return Dungeon::ItemName(Item);
	case EPickupType::Gold:    return FString::Printf(TEXT("%d gold"), Amount);
	case EPickupType::Draught: return TEXT("Healing draught");
	case EPickupType::Key:     return FString::Printf(TEXT("%s key"), *Dungeon::KeyName(KeyIndex));
	case EPickupType::BenchPiece: return FString::Printf(TEXT("The %s"), *DelveEnchanter::PieceName(Amount));
	}
	return FString();
}

void ADungeonPickup::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const float Now = GetWorld()->GetTimeSeconds();
	if (PickupType == EPickupType::Gear)
	{
		// Spin around the world's vertical axis whatever the holder's tilt.
		Holder->AddWorldRotation(FRotator(0.f, 90.f * DeltaSeconds, 0.f));
	}
	else
	{
		Holder->SetRelativeLocation(FVector(0.f, 0.f, BaseHeight + FMath::Sin(Now * 3.f + BobPhase) * (PickupType == EPickupType::Gold ? 3.f : 10.f)));
		Holder->AddLocalRotation(FRotator(0.f, 120.f * DeltaSeconds, 0.f));
	}

	// Gear is never grabbed automatically: you decide what goes in your pack.
	if (Now < ArmTime || PickupType == EPickupType::Gear)
	{
		return;
	}

	ADungeonCharacter* Player = Cast<ADungeonCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Player || Player->IsDead())
	{
		return;
	}

	// Close enough, and on the same level: not up on a balcony over your head or down in a pit at your feet.
	const float Radius = PickupType == EPickupType::Gold ? 160.f : 120.f;
	const float Feet = static_cast<float>(Player->GetActorLocation().Z) - Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	if (FVector::Dist2D(Player->GetActorLocation(), GetActorLocation()) <= Radius && FMath::Abs(static_cast<float>(GetActorLocation().Z) - Feet) < Dungeon::SameLevelHeight)
	{
		if (Player->TryCollect(this))
		{
			Destroy();
		}
	}
}
