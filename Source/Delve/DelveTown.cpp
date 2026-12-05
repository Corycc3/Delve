#include "DelveTown.h"
#include "DungeonInteractable.h"
#include "DelveTownKit.h"
#include "DelveEnchanter.h"
#include "DungeonCharacter.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	constexpr float IslandRadius = 4500.f;   // where the grass gives way to sand
	constexpr float BeachRadius = 4900.f;    // about where the sand runs under the water
	constexpr float SeaLevel = -60.f;
	/** The shore's profile, from the middle out: the flat of the island, a grassy bank down to the sand,
	 *  the beach running down into the sea, and the sea floor shelving away. */
	const FVector2D ShoreProfile[] = { FVector2D(4000.f, 0.f), FVector2D(4450.f, -22.f), FVector2D(5000.f, -78.f), FVector2D(5800.f, -200.f) };

	const FLinearColor Grass(0.18f, 0.36f, 0.12f);
	const FLinearColor Sand(0.76f, 0.68f, 0.46f);
	const FLinearColor Water(0.04f, 0.18f, 0.32f);
	const FLinearColor BoundsColor(1.f, 0.f, 1.f);   // (never seen: the invisible walls get a mesh of their own)
	const FLinearColor FoamColor(0.86f, 0.9f, 0.9f);
	const FLinearColor SmokeColor(0.5f, 0.5f, 0.52f);
	const FLinearColor Cobble(0.42f, 0.40f, 0.37f);
	const FLinearColor StoneGrey(0.38f, 0.37f, 0.35f);
	const FLinearColor Timber(0.35f, 0.22f, 0.12f);
	const FLinearColor DarkTimber(0.18f, 0.11f, 0.06f);
	const FLinearColor Plaster(0.82f, 0.78f, 0.68f);
	const FLinearColor RoofRed(0.45f, 0.16f, 0.10f);
	const FLinearColor RoofSlate(0.22f, 0.24f, 0.30f);
	const FLinearColor Skin(0.92f, 0.76f, 0.62f);
	const FLinearColor WarmLight(1.f, 0.72f, 0.4f);

	/** Where each path from the plaza leads: the doors of the buildings, the gate and the dock. */
	const FVector2D PathEnds[] = { FVector2D(2200.f, 0.f), FVector2D(0.f, -1900.f), FVector2D(0.f, 1950.f), FVector2D(-1800.f, -1100.f), FVector2D(-1400.f, 1750.f),
		FVector2D(-4300.f, 0.f), FVector2D(-2050.f, 1700.f), FVector2D(1400.f, -2650.f), FVector2D(-2760.f, 580.f), FVector2D(1500.f, 2650.f), FVector2D(-1250.f, 2850.f) };
	constexpr float PlazaEdge = 1080.f;   // where the paths leave the plaza
	// The plaza's furniture stands in the gaps between the paths, never across the way to a door.
	const float StallAngles[3] = { 30.f, 241.f, 327.f };
	constexpr float StallRadius = 790.f;
	const float LampAngles[6] = { 30.f, 75.f, 154.f, 196.f, 241.f, 329.f };
	const FVector BenchSpots[2] = { FVector(-544.f, 254.f, -25.f), FVector(-574.f, -175.f, 17.f) };   // x, y, yaw: at 155 and 197 degrees, facing the well
	const FVector2D WellAt(300.f, 0.f);

	/** The direction at Angle degrees round from +X (towards +Y), as a unit vector. */
	FVector Around(float Angle)
	{
		return FVector(FMath::Cos(FMath::DegreesToRadians(Angle)), FMath::Sin(FMath::DegreesToRadians(Angle)), 0.f);
	}

	DelveProps::FStyle TownStyle()
	{
		DelveProps::FStyle S;
		S.Stone = FLinearColor(0.4f, 0.39f, 0.36f);
		S.DarkStone = FLinearColor(0.26f, 0.25f, 0.24f);
		S.Wood = FLinearColor(0.32f, 0.2f, 0.11f);
		S.DarkWood = FLinearColor(0.16f, 0.1f, 0.055f);
		S.Iron = FLinearColor(0.12f, 0.12f, 0.13f);
		S.Cloth = FLinearColor(0.42f, 0.12f, 0.08f);
		S.Wax = FLinearColor(0.82f, 0.76f, 0.62f);
		S.Flame = FLinearColor(1.f, 0.6f, 0.25f);
		S.Bone = FLinearColor(0.72f, 0.67f, 0.55f);
		S.Plant = FLinearColor(0.2f, 0.36f, 0.1f);
		S.Crystal = FLinearColor(0.55f, 0.5f, 0.9f);
		S.Water = FLinearColor(0.04f, 0.14f, 0.22f);
		S.Gold = FLinearColor(0.95f, 0.68f, 0.2f);
		S.Straw = FLinearColor(0.58f, 0.46f, 0.21f);
		S.Ember = FLinearColor(1.f, 0.32f, 0.06f);
		return S;
	}
}

int32 ADelveTown::AddScenery(const TCHAR* MeshPath, const FTransform& Transform, const FLinearColor& Color, DelveSurfaces::ESurface Surface, bool bCollide, bool bMoving)
{
	int32 Index = INDEX_NONE;
	for (int32 i = 0; i < SceneryKeys.Num(); ++i)
	{
		const FSceneryKey& K = SceneryKeys[i];
		if (K.bCollide == bCollide && K.bMoving == bMoving && K.Surface == Surface && K.Color.Equals(Color) && (K.Mesh == MeshPath || FCString::Strcmp(K.Mesh, MeshPath) == 0))
		{
			Index = i;
			break;
		}
	}
	if (Index == INDEX_NONE)
	{
		UInstancedStaticMeshComponent* Mesh = NewObject<UInstancedStaticMeshComponent>(this);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetStaticMesh(Dungeon::LoadMesh(MeshPath));
		Mesh->SetupAttachment(Root);
		if (bCollide)
		{
			Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		}
		else
		{
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		Mesh->SetCastShadow(bCollide);   // small decoration casts no shadow
		Mesh->RegisterComponent();
		// Windows and lantern glass get a material of their own, so they can be lit at dusk and dimmed at dawn.
		const bool bLamp = Surface == DelveSurfaces::ESurface::Flame && Color.Equals(Dungeon::Opaque(DelveTownKit::WindowGlow()));
		UMaterialInstanceDynamic* MID = Dungeon::ApplySurface(Mesh, Color, Surface, 0, bLamp);
		if (bLamp && MID)
		{
			LampMaterials.Add(MID);
		}
		Index = Scenery.Add(Mesh);
		SceneryKeys.Add({ MeshPath, Color, Surface, bCollide, bMoving });
	}
	Scenery[Index]->AddInstance(Transform);
	// Anything solid standing on the ground is something the townsfolk walk round (not the ground itself,
	// nor beams and roofs overhead).
	if (bCollide)
	{
		const FVector Size = Transform.GetScale3D() * 100.f;
		const FVector At = Transform.GetLocation();
		const float Bottom = static_cast<float>(At.Z - Size.Z * 0.5f), Top = static_cast<float>(At.Z + Size.Z * 0.5f);
		if (Top > 15.f && Bottom < 190.f && Size.X < 3000.f)
		{
			DelveTownsfolk::FBlock& B = Blocks.AddDefaulted_GetRef();
			B.Centre = FVector2D(At.X, At.Y);
			B.Half = FVector2D(Size.X * 0.5f, Size.Y * 0.5f);
			B.Yaw = static_cast<float>(Transform.Rotator().Yaw);
		}
	}
	return Index;
}

void ADelveTown::AddScenery(const TCHAR* MeshPath, const FVector& Location, const FVector& Size, const FLinearColor& Color, DelveSurfaces::ESurface Surface, bool bCollide, const FRotator& Rotation)
{
	AddScenery(MeshPath, FTransform(Rotation, Location, Size / 100.f), Color, Surface, bCollide);
}

void ADelveTown::AddProp(const DelveProps::FProp& Prop, const FVector& Location, float Yaw, TArray<FIntPoint>* Captured, float MovesBelowZ)
{
	for (const DelveProps::FPart& Part : Prop.Parts)
	{
		const FTransform Where = DelveProps::PlacePart(Part, Location, Yaw);
		const bool bMoving = Part.Location.Z < MovesBelowZ || DelveProps::IsLivingFlame(Part);
		const int32 Mesh = AddScenery(DelveProps::MeshPath(Part.Shape), Where, Dungeon::Opaque(Part.Color), Part.Surface, Part.bSolid && !bMoving, bMoving);
		if (Captured && Scenery.IsValidIndex(Mesh) && Scenery[Mesh])
		{
			Captured->Add(FIntPoint(Mesh, Scenery[Mesh]->GetInstanceCount() - 1));
		}
		if (DelveProps::IsLivingFlame(Part) && Scenery.IsValidIndex(Mesh) && Scenery[Mesh])
		{
			FTownFlame& F = Flames.AddDefaulted_GetRef();
			F.Mesh = Mesh;
			F.Instance = Scenery[Mesh]->GetInstanceCount() - 1;
			F.Rest = Where;
			F.bSpark = DelveProps::IsSpark(Part);
			F.Phase = static_cast<float>(Flames.Num()) * 0.618f;
		}
	}
	for (const DelveProps::FPropLight& L : Prop.Lights)
	{
		AddLight(DelveProps::PlacePoint(L.Location, Location, Yaw), L.Color, L.Candelas, L.Radius);
	}
}

ADelveTown::ADelveTown()
{
	// Ticks only once built, to walk the townsfolk about (and does nothing while you're below).
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;
}

UStaticMeshComponent* ADelveTown::AddPart(const TCHAR* MeshPath, const FVector& Location, const FVector& Size, const FLinearColor& Color, bool bCollide, const FRotator& Rotation)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
	Part->SetMobility(EComponentMobility::Movable);
	Part->SetStaticMesh(Dungeon::LoadMesh(MeshPath));
	Part->SetupAttachment(Root);
	Part->SetRelativeLocation(Location);
	Part->SetRelativeRotation(Rotation);
	Part->SetRelativeScale3D(Size / 100.f);
	if (bCollide)
	{
		Part->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	}
	else
	{
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	Part->RegisterComponent();
	Dungeon::ApplyColor(Part, Color);
	Parts.Add(Part);
	return Part;
}

void ADelveTown::AddLight(const FVector& Location, const FLinearColor& Color, float Candelas, float Radius, bool bNightLight)
{
	UPointLightComponent* Light = NewObject<UPointLightComponent>(this);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetupAttachment(Root);
	Light->SetRelativeLocation(Location);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(Candelas);
	Light->SetAttenuationRadius(Radius);
	Light->SetLightColor(Color);
	Light->SetCastShadows(false);
	Light->RegisterComponent();
	Lights.Add(Light);
	if (bNightLight)
	{
		NightLights.Add(Light);
		NightLightBase.Add(Candelas);
	}
}

TArray<DelveTownsfolk::FSpot> ADelveTown::TownSpots()
{
	using namespace DelveTownsfolk;
	TArray<FSpot> Spots;
	auto Add = [&Spots](const FVector2D& Stand, float Yaw, EActivity Activity, const FVector2D& Approach)
	{
		FSpot& S = Spots.AddDefaulted_GetRef();
		S.Stand = Stand;
		S.Yaw = Yaw;
		S.Activity = Activity;
		S.Approach = Approach;
	};
	// In front of each stall's counter, facing it.
	for (const float A : StallAngles)
	{
		const FVector2D At(Around(A).X * (StallRadius - 160.f), Around(A).Y * (StallRadius - 160.f));
		Add(At, A, EActivity::Browsing, At);
	}
	// Two seats on each bench.
	for (const FVector& B : BenchSpots)
	{
		const FVector2D Fwd(Around(B.Z).X, Around(B.Z).Y), Along(-Fwd.Y, Fwd.X);
		for (const float Side : { -38.f, 38.f })
		{
			const FVector2D Seat = FVector2D(B.X, B.Y) + Fwd * 6.0 + Along * Side;
			Add(Seat, B.Z, EActivity::Sitting, Seat + Fwd * 85.0);
		}
	}
	// At the well, on the side facing the plaza's middle.
	Add(WellAt + FVector2D(-175.0, 0.0), 0.f, EActivity::AtWell, WellAt + FVector2D(-175.0, 0.0));
	// Out at the end of the dock, looking to sea; and by the gate, looking at it.
	Add(FVector2D(-5450.0, -50.0), 180.f, EActivity::LookingAbout, FVector2D(-5450.0, -50.0));
	Add(FVector2D(1850.0, 380.0), 0.f, EActivity::LookingAbout, FVector2D(1850.0, 380.0));
	// A couple of places in the plaza, by the lanterns.
	Add(FVector2D(Around(150.f).X * 930.f, Around(150.f).Y * 930.f), 150.f + 180.f, EActivity::LookingAbout, FVector2D(Around(150.f).X * 930.f, Around(150.f).Y * 930.f));
	Add(FVector2D(Around(75.f).X * 930.f, Around(75.f).Y * 930.f), 75.f + 180.f, EActivity::LookingAbout, FVector2D(Around(75.f).X * 930.f, Around(75.f).Y * 930.f));
	return Spots;
}

TArray<FVector2D> ADelveTown::TownWaypoints()
{
	TArray<FVector2D> Points;
	// Two rings round the plaza: inside the stalls and the benches, and out by its edge.
	for (int32 k = 0; k < 24; ++k) Points.Add(FVector2D(Around(k * 15.f).X * 560.f, Around(k * 15.f).Y * 560.f));
	for (int32 k = 0; k < 30; ++k) Points.Add(FVector2D(Around(k * 12.f + 6.f).X * 1010.f, Around(k * 12.f + 6.f).Y * 1010.f));
	// Steps along every path, and out along the dock.
	for (const FVector2D& End : PathEnds)
	{
		const TArray<FVector2D> Way = PathRoute(End);
		for (int32 k = 1; k < Way.Num(); ++k)
		{
			const double L = FVector2D::Distance(Way[k - 1], Way[k]);
			for (double D = 150.0; D < L + 1.0; D += 350.0) Points.Add(Way[k - 1] + (Way[k] - Way[k - 1]) * (D / L));
			Points.Add(Way[k]);
		}
	}
	// Either side of every door and a step back from it, so a keeper standing behind a counter or a stall
	// can always step round it.
	for (const FVector2D& End : PathEnds)
	{
		const FVector2D Dir = End.GetSafeNormal(), Side(-Dir.Y, Dir.X);
		for (const float S : { -1.f, 1.f })
		{
			Points.Add(End + Side * (260.0 * S));
			Points.Add(End + Side * (260.0 * S) - Dir * 300.0);
		}
	}
	for (float X = -4450.f; X > -5500.f; X -= 250.f) Points.Add(FVector2D(X, -60.0));   // (clear of the barrels stacked on the dock)
	return Points;
}

TArray<FVector2D> ADelveTown::PathTargets()
{
	TArray<FVector2D> Out;
	for (const FVector2D& P : PathEnds) Out.Add(P);
	return Out;
}

TArray<FVector2D> ADelveTown::PathRoute(const FVector2D& End)
{
	// The northern home stands behind the bank: its path goes up the lane between the bank and the trading
	// post, then turns west to its door.
	if (FVector2D::Distance(End, FVector2D(-1250.f, 2850.f)) < 1.0)
	{
		const FVector2D Lane(-675.f, 1780.f);
		return { Lane.GetSafeNormal() * PlazaEdge, Lane, FVector2D(-675.f, 2640.f), End };
	}
	return { End.GetSafeNormal() * PlazaEdge, End };
}

float ADelveTown::ShoreHeight(float Radius)
{
	if (Radius <= ShoreProfile[0].X) return ShoreProfile[0].Y;
	for (int32 k = 1; k < UE_ARRAY_COUNT(ShoreProfile); ++k)
	{
		if (Radius <= ShoreProfile[k].X)
		{
			const float T = (Radius - ShoreProfile[k - 1].X) / (ShoreProfile[k].X - ShoreProfile[k - 1].X);
			return FMath::Lerp(ShoreProfile[k - 1].Y, ShoreProfile[k].Y, T);
		}
	}
	return ShoreProfile[UE_ARRAY_COUNT(ShoreProfile) - 1].Y;
}

float ADelveTown::ShoreLine()
{
	// Where the shore's profile passes below the sea.
	for (float R = ShoreProfile[0].X; R < ShoreProfile[UE_ARRAY_COUNT(ShoreProfile) - 1].X; R += 5.f)
	{
		if (ShoreHeight(R) <= SeaLevel) return R;
	}
	return BeachRadius;
}

USceneComponent* ADelveTown::NewPivot(USceneComponent* Parent, const FVector& At, const FRotator& Rot)
{
	USceneComponent* Pivot = NewObject<USceneComponent>(this);
	Pivot->SetMobility(EComponentMobility::Movable);
	Pivot->SetupAttachment(Parent ? Parent : GetRootComponent());
	Pivot->SetRelativeLocationAndRotation(At, Rot);
	Pivot->RegisterComponent();
	return Pivot;
}

void ADelveTown::AddRigParts(USceneComponent* Pivot, const DelveProps::FProp& Prop)
{
	for (const DelveProps::FPart& P : Prop.Parts)
	{
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
		Part->SetMobility(EComponentMobility::Movable);
		Part->SetStaticMesh(Dungeon::LoadMesh(DelveProps::MeshPath(P.Shape)));
		Part->SetupAttachment(Pivot);
		Part->SetRelativeLocation(P.Location);
		Part->SetRelativeRotation(P.Rotation);
		Part->SetRelativeScale3D(P.Size / 100.f);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		Part->RegisterComponent();
		Dungeon::ApplySurface(Part, Dungeon::Opaque(P.Color), P.Surface);
		Parts.Add(Part);
	}
}

void ADelveTown::BuildLife()
{
	FRandomStream Rng(77);
	// Hens in the two gardens east of the plaza (the gardener has the western one to himself).
	const FLinearColor Feathers[2] = { FLinearColor(0.86f, 0.82f, 0.74f), FLinearColor(0.5f, 0.3f, 0.14f) };
	for (int32 g = 1; g <= 2 && g < GardenCentres.Num(); ++g)
	{
		for (int32 k = 0; k < (g == 1 ? 3 : 2); ++k)
		{
			DelveTownLife::FHen& H = Hens.AddDefaulted_GetRef();
			H.Home = FVector2D(GardenCentres[g].X, GardenCentres[g].Y);
			H.Radius = 150.f;
			H.Pos = H.Home + FVector2D(Rng.FRandRange(-90.f, 90.f), Rng.FRandRange(-90.f, 90.f));
			H.Yaw = Rng.FRandRange(0.f, 360.f);
			H.Timer = Rng.FRandRange(0.5f, 4.f);
			H.Phase = Rng.FRandRange(0.f, 3.f);
			USceneComponent* Rig = NewPivot(nullptr, FVector(H.Pos.X, H.Pos.Y, 0.f), FRotator(0.f, H.Yaw, 0.f));
			AddRigParts(Rig, DelveTownKit::Hen(Feathers[(g + k) % 2]));
			HenRigs.Add(Rig);
		}
	}
	// Birds on the ridges of the inn, the trading post and a home.
	const FLinearColor BirdColor[2] = { FLinearColor(0.1f, 0.1f, 0.12f), FLinearColor(0.32f, 0.24f, 0.16f) };
	struct FPerch { int32 House; float Along; };
	const FPerch Perches[] = { { 0, -200.f }, { 0, 120.f }, { 1, 260.f }, { 3, -150.f }, { 4, 90.f } };
	for (const FPerch& P : Perches)
	{
		if (!Houses.IsValidIndex(P.House)) continue;
		const FHouseRecord& R = Houses[P.House];
		DelveTownLife::FBird& B = Birds.AddDefaulted_GetRef();
		B.Perch = DelveProps::PlacePoint(DelveTownKit::RidgeTop(R.H, P.Along), R.Center, R.Yaw);
		B.PerchYaw = R.Yaw + 90.f;   // perched across the ridge
		B.Yaw = B.PerchYaw;
		B.Pos = B.Perch;
		B.Timer = Rng.FRandRange(1.f, 5.f);
		B.Phase = Rng.FRandRange(0.f, 3.f);
		const FLinearColor C = BirdColor[Birds.Num() % 2];
		USceneComponent* Rig = NewPivot(nullptr, B.Pos, FRotator(0.f, B.Yaw, 0.f));
		AddRigParts(Rig, DelveTownKit::BirdBody(C));
		BirdRigs.Add(Rig);
		for (const float Side : { -1.f, 1.f })
		{
			USceneComponent* Wing = NewPivot(Rig, DelveTownKit::BirdShoulder(Side), FRotator::ZeroRotator);
			AddRigParts(Wing, DelveTownKit::BirdWing(C, Side));
			BirdWings.Add(Wing);
		}
	}
	// A ginger cat on the sill of the trading post's front window, on a stone ledge wide enough for it.
	if (Houses.IsValidIndex(1))
	{
		const FHouseRecord& R = Houses[1];
		const FVector Sill = DelveProps::PlacePoint(DelveTownKit::FrontSill(R.H, -R.H.Length * 0.3f) + FVector(0.f, 16.f, 0.f), R.Center, R.Yaw);
		AddScenery(Dungeon::CubePath, Sill + FVector(0.f, 0.f, -4.f), FVector(120.f, 36.f, 8.f), FLinearColor(0.55f, 0.53f, 0.5f), DelveSurfaces::ESurface::Stone, false, FRotator(0.f, R.Yaw, 0.f));
		Cat.Sill = Sill;
		Cat.Yaw = R.Yaw + 90.f;   // looking out from the house
		const FLinearColor Fur(0.72f, 0.4f, 0.14f);
		CatRig = NewPivot(nullptr, Sill, FRotator(0.f, Cat.Yaw, 0.f));
		AddRigParts(CatRig, DelveTownKit::CatBody(Fur));
		CatHeadPivot = NewPivot(CatRig, DelveTownKit::CatNeck(), FRotator::ZeroRotator);
		AddRigParts(CatHeadPivot, DelveTownKit::CatHead(Fur));
		CatTailPivot = NewPivot(CatRig, DelveTownKit::CatTailRoot(), FRotator::ZeroRotator);
		AddRigParts(CatTailPivot, DelveTownKit::CatTail(Fur));
	}
	// Smoke from every chimney.
	for (int32 h = 0; h < Houses.Num(); ++h)
	{
		const FHouseRecord& R = Houses[h];
		FSmoke& S = Smoke.AddDefaulted_GetRef();
		S.Top = DelveProps::PlacePoint(DelveTownKit::ChimneyTop(R.H), R.Center, R.Yaw);
		S.Phase = h * 0.37f;
		for (int32 k = 0; k < DelveTownLife::PuffsPerChimney; ++k)
		{
			const FTransform Where = DelveTownLife::SmokePuff(S.Top, k, 0.f, S.Phase);
			const int32 Mesh = AddScenery(Dungeon::SpherePath, Where, SmokeColor, DelveSurfaces::ESurface::Plain, false, true);
			S.Puffs.Add(Capture(Mesh, Where));
		}
	}
}

void ADelveTown::AnimateLife(float DeltaSeconds, const FVector* Player)
{
	const FVector2D Flat = Player ? FVector2D(Player->X, Player->Y) : FVector2D(0.0, 0.0);
	DelveTownLife::StepHens(Hens, DeltaSeconds, Player ? &Flat : nullptr, FolkRng);
	for (int32 i = 0; i < Hens.Num() && i < HenRigs.Num(); ++i)
	{
		if (USceneComponent* Rig = HenRigs[i])
		{
			const DelveTownLife::FHen& H = Hens[i];
			const float Bob = H.bWalking ? FMath::Abs(FMath::Sin(H.Phase * 14.f)) * 2.f : 0.f;
			Rig->SetRelativeLocationAndRotation(FVector(H.Pos.X, H.Pos.Y, GroundHeight(H.Pos) + Bob), FRotator(-38.f * H.Peck, H.Yaw, 0.f));
		}
	}
	DelveTownLife::StepBirds(Birds, DeltaSeconds, Player, FolkRng);
	for (int32 i = 0; i < Birds.Num() && i < BirdRigs.Num(); ++i)
	{
		const DelveTownLife::FBird& B = Birds[i];
		if (USceneComponent* Rig = BirdRigs[i])
		{
			Rig->SetVisibility(B.State != DelveTownLife::EBirdState::Away, true);
			Rig->SetRelativeLocationAndRotation(B.Pos, FRotator(0.f, B.Yaw, 0.f));
		}
		for (int32 w = 0; w < 2; ++w)
		{
			if (BirdWings.IsValidIndex(i * 2 + w) && BirdWings[i * 2 + w])
			{
				const float Side = w == 0 ? -1.f : 1.f;
				BirdWings[i * 2 + w]->SetRelativeRotation(FRotator(0.f, 0.f, -Side * B.Wing));   // up and down together
			}
		}
	}
	if (CatRig)
	{
		DelveTownLife::StepCat(Cat, DeltaSeconds, Player, FolkTime);
		if (CatHeadPivot) CatHeadPivot->SetRelativeRotation(FRotator(Cat.HeadPitch, Cat.HeadYaw, 0.f));
		if (CatTailPivot) CatTailPivot->SetRelativeRotation(FRotator(0.f, Cat.Tail, 0.f));
	}
	TArray<int32, TInlineAllocator<8>> Touched;
	for (const FSmoke& S : Smoke)
	{
		for (int32 k = 0; k < S.Puffs.Num(); ++k)
		{
			MoveInstance(S.Puffs[k], DelveTownLife::SmokePuff(S.Top, k, FolkTime, S.Phase), Touched);
		}
	}
	for (const int32 M : Touched) Scenery[M]->MarkRenderStateDirty();
}

void ADelveTown::AddSign(DelveTownKit::ESign Emblem, const FVector& At, float Yaw)
{
	// The board and its emblem swing a little on their rings; the arm stays put.
	const DelveProps::FProp Sign = DelveTownKit::HangingSign(FLinearColor(0.36f, 0.24f, 0.13f), Emblem);
	TArray<FIntPoint> Placed;
	AddProp(Sign, At, Yaw, &Placed, -5.f);   // the board, rings and emblem swing
	FSwinger& S = Swingers.AddDefaulted_GetRef();
	S.Hinge = At;
	S.Yaw = Yaw;
	S.Phase = At.X * 0.003f + At.Y * 0.002f;
	for (int32 k = 0; k < Placed.Num() && k < Sign.Parts.Num(); ++k)
	{
		if (Sign.Parts[k].Location.Z >= -5.f) continue;   // the arm and its brace
		FInstanceRef Ref;
		Ref.Mesh = Placed[k].X;
		Ref.Instance = Placed[k].Y;
		Ref.Rest = DelveProps::PlacePart(Sign.Parts[k], At, Yaw);
		S.Parts.Add(Ref);
	}
}

ADelveTown::FInstanceRef ADelveTown::Capture(int32 Mesh, const FTransform& Where) const
{
	FInstanceRef Ref;
	if (Scenery.IsValidIndex(Mesh) && Scenery[Mesh])
	{
		Ref.Mesh = Mesh;
		Ref.Instance = Scenery[Mesh]->GetInstanceCount() - 1;
		Ref.Rest = Where;
	}
	return Ref;
}

void ADelveTown::MoveInstance(const FInstanceRef& Ref, const FTransform& Where, TArray<int32, TInlineAllocator<8>>& Touched)
{
	if (UInstancedStaticMeshComponent* Mesh = Scenery.IsValidIndex(Ref.Mesh) ? Scenery[Ref.Mesh].Get() : nullptr)
	{
		Mesh->UpdateInstanceTransform(Ref.Instance, Where, false, false, true);
		Touched.AddUnique(Ref.Mesh);
	}
}

void ADelveTown::AnimateWater(float Time)
{
	TArray<int32, TInlineAllocator<8>> Touched;
	// Foam: each wave runs up the sand and slides back, the waves sweeping round the island so neighbours
	// move almost together; it thins out as it reaches its highest.
	const float Line = ShoreLine();
	for (const FFoam& F : Foam)
	{
		const float Wave = FMath::Sin(Time * 0.75f + F.Angle * 0.11f);           // -1 back .. 1 furthest up
		const float R = Line - 60.f - Wave * 70.f;
		const float Z = FMath::Max(ShoreHeight(R), SeaLevel) + 1.2f;
		const FVector At(Around(F.Angle).X * R, Around(F.Angle).Y * R, Z);
		const FVector Scale = F.Ref.Rest.GetScale3D();
		const float Spread = 0.6f + 0.5f * (1.f - FMath::Abs(Wave));             // wide while moving, thin at the turn
		MoveInstance(F.Ref, FTransform(F.Ref.Rest.Rotator(), At, FVector(Scale.X * Spread, Scale.Y, Scale.Z)), Touched);
	}
	// Boats: a slow rise and fall and a little rocking about their middle (smaller boats more).
	for (const FFloater& B : Floaters)
	{
		const float Rise = FMath::Sin(Time * 1.05f + B.Phase) * 4.f * B.Size;
		const float Roll = FMath::Sin(Time * 0.8f + B.Phase * 1.7f) * 3.f * B.Size;
		const float Pitch = FMath::Sin(Time * 0.6f + B.Phase * 0.6f) * 1.5f * B.Size;
		const float C = FMath::Cos(FMath::DegreesToRadians(B.Yaw)), S = FMath::Sin(FMath::DegreesToRadians(B.Yaw));
		for (const FInstanceRef& P : B.Parts)
		{
			// Turn the part's offset into the boat's frame, rock it, and back.
			const FVector Off = P.Rest.GetLocation() - B.Centre;
			const FVector Local(Off.X * C + Off.Y * S, -Off.X * S + Off.Y * C, Off.Z);
			const FVector Rocked = DelveProps::RotateBy(FRotator(Pitch, 0.f, Roll), Local);
			const FVector World(Rocked.X * C - Rocked.Y * S, Rocked.X * S + Rocked.Y * C, Rocked.Z);
			const FRotator R = P.Rest.Rotator();
			MoveInstance(P, FTransform(FRotator(R.Pitch + Pitch, R.Yaw, R.Roll + Roll), B.Centre + World + FVector(0.f, 0.f, Rise), P.Rest.GetScale3D()), Touched);
		}
	}
	// Signs swinging gently on their rings, about the arm (the sign's own Y axis).
	for (const FSwinger& Sw : Swingers)
	{
		const float Swing = FMath::Sin(Time * 1.3f + Sw.Phase) * 4.f + FMath::Sin(Time * 2.9f + Sw.Phase * 2.f) * 1.f;
		const float C = FMath::Cos(FMath::DegreesToRadians(Sw.Yaw)), S = FMath::Sin(FMath::DegreesToRadians(Sw.Yaw));
		for (const FInstanceRef& P : Sw.Parts)
		{
			const FVector Off = P.Rest.GetLocation() - Sw.Hinge;
			const FVector Local(Off.X * C + Off.Y * S, -Off.X * S + Off.Y * C, Off.Z);
			const float SC = FMath::Cos(FMath::DegreesToRadians(Swing)), SS = FMath::Sin(FMath::DegreesToRadians(Swing));
			const FVector Swung(Local.X * SC + Local.Z * SS, Local.Y, -Local.X * SS + Local.Z * SC);   // turned about the arm
			const FVector World(Swung.X * C - Swung.Y * S, Swung.X * S + Swung.Y * C, Swung.Z);
			const FRotator R = P.Rest.Rotator();
			MoveInstance(P, FTransform(FRotator(R.Pitch - Swing, R.Yaw, R.Roll), Sw.Hinge + World, P.Rest.GetScale3D()), Touched);
		}
	}
	for (const int32 M : Touched) Scenery[M]->MarkRenderStateDirty();
}

float ADelveTown::GroundHeight(const FVector2D& At)
{
	if (At.X < -4430.0 && FMath::Abs(At.Y) < 165.0) return -16.f;   // the dock's planks (top at -16)
	return ShoreHeight(static_cast<float>(At.Size()));
}

TArray<FDelveSpot> ADelveTown::SoundSpots()
{
	TArray<FDelveSpot> Spots;
	auto Add = [&Spots](EAmbience Track, const FVector& Location, float Radius, float Volume)
	{
		FDelveSpot& S = Spots.AddDefaulted_GetRef();
		S.Track = Track;
		S.Location = Location;
		S.Radius = Radius;
		S.Volume = Volume;
	};
	Add(EAmbience::TownForge, FVector(-2250.f, -1450.f, 150.f), 2200.f, 1.f);   // the forge under the smithy's roof: the hammer carries
	Add(EAmbience::TownInn, FVector(0.f, -2050.f, 180.f), 1900.f, 0.9f);        // the inn's door, facing the plaza
	Add(EAmbience::TownDock, FVector(-4900.f, 0.f, 0.f), 1700.f, 1.f);         // out along the dock
	return Spots;
}

void ADelveTown::AddHouse(const FVector& Center, const FVector& Size, float Yaw, const FLinearColor& Wall, int32 Roof, bool bStone, bool bWindowBoxes)
{
	// Size: X = length, Y = depth, Z = wall height. The door is on the local +Y face.
	DelveTownKit::FHouse H;
	H.Length = Size.X;
	H.Depth = Size.Y;
	H.WallHeight = Size.Z;
	H.Wall = Wall;
	H.Roof = static_cast<DelveTownKit::ERoof>(Roof);
	H.bStone = bStone;
	H.bWindowBoxes = bWindowBoxes;
	H.Seed = FMath::RoundToInt(Center.X * 3.f + Center.Y * 7.f);
	// The kit's houses face +Y at yaw 0, like these always have.
	AddProp(DelveTownKit::House(H), Center, Yaw);
	FHouseRecord& Record = Houses.AddDefaulted_GetRef();
	Record.Center = Center;
	Record.Yaw = Yaw;
	Record.H = H;
	AddLight(DelveProps::PlacePoint(DelveTownKit::HouseDoorLight(H), Center, Yaw), WarmLight, 180.f, 900.f, true);
}

void ADelveTown::AddTree(const FVector& Base, float Scale)
{
	const int32 Seed = FMath::RoundToInt(Base.X + Base.Y * 3.f);
	AddProp(DelveTownKit::Tree((Seed & 3) == 0, Scale, Seed), Base, static_cast<float>(Seed % 360));
}

int32 ADelveTown::AddNPC(const FVector& Base, float Yaw, const FLinearColor& Clothes, const FLinearColor& Hat, float Scale)
{
	const FRotator Facing(0.f, Yaw, 0.f);
	// An invisible pillar keeps you from walking through them (it goes with them; walkers let you by).
	UStaticMeshComponent* Blocker = AddPart(Dungeon::CylinderPath, Base + FVector(0.f, 0.f, 90.f * Scale), FVector(70.f, 70.f, 180.f) * Scale, Clothes, true, Facing);
	if (Blocker)
	{
		Blocker->SetVisibility(false);
	}
	NPCBlockers.Add(Blocker);

	USceneComponent* Anchor = NewObject<USceneComponent>(this);
	Anchor->SetMobility(EComponentMobility::Movable);
	Anchor->SetupAttachment(Root);
	Anchor->SetRelativeLocation(Base + FVector(0.f, 0.f, 92.f * Scale)); // the body is built around its middle
	Anchor->SetRelativeRotation(Facing);
	Anchor->SetRelativeScale3D(FVector(Scale));
	Anchor->RegisterComponent();
	NPCAnchors.Add(Anchor);
	DelveTownsfolk::FPerson& Person = Folk.AddDefaulted_GetRef();
	Person.Post = FVector2D(Base.X, Base.Y);
	Person.PostYaw = Yaw;
	Person.Location = Person.Post;
	Person.Yaw = Yaw;
	Person.Timer = FolkRng.FRandRange(6.f, 16.f);   // the first outing comes soon, then they settle into a rhythm
	Person.Scale = Scale;
	NPCTools.Add(nullptr);
	VillagerKinds.Add(-1);

	FModelPalette Palette = DelveModels::AdventurerPalette();
	Palette[EModelRole::Cloth] = Clothes;
	Palette[EModelRole::Cloth2] = Dungeon::Opaque(Clothes * 0.55f);
	Palette[EModelRole::Accent] = Hat;
	Palette[EModelRole::Body] = Dungeon::Opaque(Clothes * 0.72f);   // darker skirt and seams
	Palette[EModelRole::Grip] = FLinearColor(0.45f, 0.32f, 0.2f);  // belt, bracers, apron
	Palette[EModelRole::Hair] = FLinearColor(0.15f + 0.1f * NPCRigs.Num(), 0.1f + 0.05f * NPCRigs.Num(), 0.06f);
	FDelveRig& Rig = NPCRigs.AddDefaulted_GetRef();
	DelveModels::Build(this, Anchor, EDelveModel::Adventurer, FVector(1.f), Palette, Rig);
	DelveModels::BuildOnto(this, Rig, EDelveModel::TownHat, FVector(1.f), Palette, Rig);
	if (NPCRigs.Num() % 2 == 1)
	{
		DelveModels::BuildOnto(this, Rig, EDelveModel::Apron, FVector(1.f), Palette, Rig);
	}
	// Arms rest a little forward, as if mid-conversation.
	for (const TCHAR* Arm : { TEXT("ArmL"), TEXT("ArmR") })
	{
		if (USceneComponent* Pivot = Rig.Find(Arm))
		{
			Pivot->SetRelativeRotation(FRotator(18.f, 0.f, 0.f));
		}
	}
	return Folk.Num() - 1;
}

void ADelveTown::AddTool(int32 Person, bool bRod)
{
	if (!NPCAnchors.IsValidIndex(Person) || !NPCAnchors[Person])
	{
		return;
	}
	// Held out in front at chest height: a long rod angled up over the water with its line hanging, or a hoe
	// angled down to the soil.
	USceneComponent* Tool = NewObject<USceneComponent>(this);
	Tool->SetMobility(EComponentMobility::Movable);
	Tool->SetupAttachment(NPCAnchors[Person]);
	Tool->SetRelativeLocation(FVector(30.f, 8.f, 8.f));
	Tool->RegisterComponent();
	auto Stick = [&](const FVector& At, const FRotator& Rot, const FVector& Size, const FLinearColor& Color, DelveSurfaces::ESurface Surface)
	{
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
		Part->SetMobility(EComponentMobility::Movable);
		Part->SetStaticMesh(Dungeon::LoadMesh(Dungeon::CylinderPath));
		Part->SetupAttachment(Tool);
		Part->SetRelativeLocation(At);
		Part->SetRelativeRotation(Rot);
		Part->SetRelativeScale3D(Size / 100.f);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->RegisterComponent();
		Dungeon::ApplySurface(Part, Color, Surface);
		Parts.Add(Part);
	};
	if (bRod)
	{
		// A rod leaning out at 35 degrees over the water, 2.6 m long, and the line falling from its tip.
		const FVector Dir(FMath::Sin(FMath::DegreesToRadians(55.f)), 0.f, FMath::Cos(FMath::DegreesToRadians(55.f)));
		Stick(Dir * 130.f, FRotator(-55.f, 0.f, 0.f), FVector(3.f, 3.f, 260.f), Timber, DelveSurfaces::ESurface::Wood);
		const FVector Tip = Dir * 260.f;
		Stick(Tip + FVector(0.f, 0.f, -140.f), FRotator::ZeroRotator, FVector(0.6f, 0.6f, 280.f), FLinearColor(0.75f, 0.72f, 0.65f), DelveSurfaces::ESurface::Plain);
	}
	else
	{
		// A hoe: a handle angled down in front, its iron blade at the soil.
		const FVector Dir(FMath::Sin(FMath::DegreesToRadians(140.f)), 0.f, FMath::Cos(FMath::DegreesToRadians(140.f)));
		Stick(Dir * 70.f, FRotator(-140.f, 0.f, 0.f), FVector(3.5f, 3.5f, 140.f), Timber, DelveSurfaces::ESurface::Wood);
		Stick(Dir * 140.f + FVector(4.f, 0.f, 0.f), FRotator(0.f, 0.f, 90.f), FVector(16.f, 16.f, 2.f), FLinearColor(0.2f, 0.2f, 0.22f), DelveSurfaces::ESurface::Metal);
	}
	NPCTools[Person] = Tool;
}

void ADelveTown::AddLamp(const FVector& Base)
{
	// The lantern hangs towards the plaza's middle.
	const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(-Base.Y, -Base.X)) - 90.f;
	AddProp(DelveTownKit::LanternPost(), Base, Yaw);
	AddLight(DelveProps::PlacePoint(DelveTownKit::LanternLight(), Base, Yaw), WarmLight, 260.f, 1300.f, true);
}

ADungeonInteractable* ADelveTown::AddStation(EInteractKind Kind, const FString& Name, const FVector& Location, float Radius)
{
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADungeonInteractable* Station = GetWorld()->SpawnActor<ADungeonInteractable>(ADungeonInteractable::StaticClass(), GetActorLocation() + Location, FRotator::ZeroRotator, Params);
	if (Station)
	{
		Station->Init(Kind, Name, Radius, false);
		Stations.Add(Station);
	}
	return Station;
}

FVector ADelveTown::BenchAt()
{
	return FVector(1850.f, 1350.f, 0.f);   // in the open ground between the gate, the trading post and the north-east home
}

float ADelveTown::BenchYaw()
{
	const FVector At = BenchAt();
	return FMath::RadiansToDegrees(FMath::Atan2(-At.Y, -At.X));   // its front (+X) towards the plaza's middle
}

void ADelveTown::AddBenchParts(const DelveProps::FProp& Prop, const FVector& Location, float Yaw, int32 Tag)
{
	for (const DelveProps::FPart& Part : Prop.Parts)
	{
		const FTransform Where = DelveProps::PlacePart(Part, Location, Yaw);
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetStaticMesh(Dungeon::LoadMesh(DelveProps::MeshPath(Part.Shape)));
		Mesh->SetupAttachment(Root);
		Mesh->SetRelativeLocation(Where.GetLocation());
		Mesh->SetRelativeRotation(Where.Rotator());
		Mesh->SetRelativeScale3D(Where.GetScale3D());
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
		Mesh->SetHiddenInGame(true);   // until it's been brought home
		Mesh->RegisterComponent();
		Dungeon::ApplySurface(Mesh, Dungeon::Opaque(Part.Color), Part.Surface);
		BenchParts.Add(Mesh);
		BenchPartTags.Add(static_cast<int8>(Tag));
		BenchPartWhere.Add(Where);
	}
}

void ADelveTown::BuildBench()
{
	const FVector At = BenchAt();
	const float Yaw = BenchYaw();
	for (int32 Piece = 0; Piece < DelveEnchanter::NumPieces; ++Piece)
	{
		// Each tool turned a little differently, as if put down by hand, and drawn larger than life so it reads from a few steps away.
		DelveProps::FProp Tool = DelveEnchanter::PieceProp(Piece);
		for (DelveProps::FPart& Part : Tool.Parts)
		{
			Part.Location *= DelveEnchanter::BenchToolScale;
			Part.Size *= DelveEnchanter::BenchToolScale;
		}
		AddBenchParts(Tool, DelveProps::PlacePoint(DelveEnchanter::PieceSpot(Piece), At, Yaw), Yaw + 25.f * ((Piece * 37) % 7 - 3), Piece);
	}
	AddBenchParts(DelveEnchanter::Awakened(), At, Yaw, -1);
	BenchLight = NewObject<UPointLightComponent>(this);
	BenchLight->SetMobility(EComponentMobility::Movable);
	BenchLight->SetupAttachment(Root);
	BenchLight->SetRelativeLocation(DelveProps::PlacePoint(DelveEnchanter::LampPoint(), At, Yaw));
	BenchLight->SetIntensityUnits(ELightUnits::Candelas);
	BenchLight->SetIntensity(0.f);
	BenchLight->SetAttenuationRadius(900.f);
	BenchLight->SetLightColor(DelveEnchanter::GlowColor());
	BenchLight->SetCastShadows(false);
	BenchLight->RegisterComponent();
	AddStation(EInteractKind::Enchanter, TEXT("The Enchanter's Bench"), DelveProps::PlacePoint(DelveEnchanter::UsePoint(), At, Yaw), 380.f);
	ShowBenchPieces(0);
}

void ADelveTown::ShowBenchPieces(int32 Mask)
{
	Mask &= DelveEnchanter::AllPieces;
	if (Mask == ShownBenchPieces)
	{
		return;
	}
	ShownBenchPieces = Mask;
	const bool bWhole = DelveEnchanter::IsComplete(Mask);
	for (int32 i = 0; i < BenchParts.Num() && i < BenchPartTags.Num(); ++i)
	{
		if (BenchParts[i])
		{
			const int32 Tag = BenchPartTags[i];
			BenchParts[i]->SetHiddenInGame(Tag < 0 ? !bWhole : !DelveEnchanter::Has(Mask, Tag));
		}
	}
	if (BenchLight)
	{
		BenchLight->SetIntensity(bWhole ? 220.f : 0.f);
	}
}

void ADelveTown::Build()
{
	if (bBuilt)
	{
		return;
	}
	BuildScenery();
	BuildLife();

	// ---- Townsfolk and the places you use ------------------------------------------------
	const FVector Gate(2700.f, 0.f, 0.f);
	const FVector Smithy(-2100.f, -1300.f, 0.f);
	const FVector BankPos(-1400.f, 2200.f, 0.f);
	AddStation(EInteractKind::DungeonGate, TEXT("The Shifting Dungeon"), Gate + FVector(0.f, 0.f, 50.f), 520.f);
	AddNPC(FVector(0.f, -1850.f, 0.f), 90.f, FLinearColor(0.45f, 0.25f, 0.35f), FLinearColor(0.85f, 0.85f, 0.8f));
	AddStation(EInteractKind::Inn, TEXT("Innkeeper Maren - The Salted Lantern"), FVector(0.f, -1850.f, 0.f), 360.f);
	AddNPC(FVector(0.f, 1950.f, 0.f), -90.f, FLinearColor(0.2f, 0.35f, 0.45f), FLinearColor(0.3f, 0.2f, 0.1f));
	AddStation(EInteractKind::Merchant, TEXT("Trader Osk - Brine & Barter"), FVector(0.f, 1680.f, 0.f), 380.f);
	AddNPC(Smithy + FVector(260.f, 220.f, 0.f), 45.f, FLinearColor(0.3f, 0.2f, 0.15f), FLinearColor(0.15f, 0.15f, 0.15f));
	AddStation(EInteractKind::Blacksmith, TEXT("Smith Hadda - Hadda's Anvil"), Smithy + FVector(320.f, 300.f, 0.f), 400.f);
	AddNPC(BankPos + FVector(0.f, -560.f, 0.f), -90.f, FLinearColor(0.25f, 0.2f, 0.4f), FLinearColor(0.8f, 0.7f, 0.2f));
	AddStation(EInteractKind::Banker, TEXT("Banker Ilse - Lanternrest Strongroom"), BankPos + FVector(0.f, -640.f, 0.f), 360.f);
	BuildBench();

	// Villagers who keep no station. A fisherman on the dock, two children chasing each other round the
	// well, and a gardener in the vegetable patch behind the home west of the plaza.
	{
		const int32 Fisher = AddNPC(FVector(-5300.f, 115.f, 0.f), 90.f, FLinearColor(0.22f, 0.3f, 0.32f), FLinearColor(0.45f, 0.38f, 0.2f));
		DelveTownsfolk::FPerson& F = Folk[Fisher];
		F.bVillager = true;
		F.PostActivity = F.Doing = DelveTownsfolk::EActivity::Fishing;
		VillagerKinds[Fisher] = static_cast<int8>(DelveDayNight::EVillager::Fisherman);
		AddTool(Fisher, true);
		const int32 Gardener = AddNPC(FVector(-3030.f, 1700.f, 0.f), 0.f, FLinearColor(0.35f, 0.3f, 0.18f), FLinearColor(0.6f, 0.52f, 0.3f));
		DelveTownsfolk::FPerson& G = Folk[Gardener];
		G.bVillager = true;
		G.bHomebody = true;
		G.PostActivity = G.Doing = DelveTownsfolk::EActivity::Gardening;
		VillagerKinds[Gardener] = static_cast<int8>(DelveDayNight::EVillager::Gardener);
		AddTool(Gardener, false);
		const FLinearColor KidClothes[2] = { FLinearColor(0.5f, 0.15f, 0.12f), FLinearColor(0.15f, 0.3f, 0.5f) };
		for (int32 k = 0; k < 2; ++k)
		{
			const int32 Kid = AddNPC(FVector(WellAt.X + 300.f, WellAt.Y, 0.f), 90.f, KidClothes[k], KidClothes[k] * 0.6f, 0.62f);
			DelveTownsfolk::FPerson& C = Folk[Kid];
			C.bVillager = true;
			C.bHomebody = true;
			C.Doing = C.PostActivity = DelveTownsfolk::EActivity::Playing;
			VillagerKinds[Kid] = static_cast<int8>(DelveDayNight::EVillager::Child);
			C.OrbitCentre = WellAt;
			C.OrbitRadius = 300.f;
			C.Angle = k * 0.9f;            // one a little behind the other
			C.Location = C.OrbitCentre + FVector2D(FMath::Cos(C.Angle), FMath::Sin(C.Angle)) * C.OrbitRadius;
			C.Speed = DelveTownsfolk::FPlanner::RunSpeed;
			C.Timer = 6.f + k;
		}
	}

	// Their days: the network of ways round the town, then off they go.
	TArray<FVector2D> Posts;
	for (const DelveTownsfolk::FPerson& P : Folk)
	{
		if (P.Doing != DelveTownsfolk::EActivity::Playing && !P.bHomebody) Posts.Add(P.Post);
	}
	Planner.Init(Blocks, TownSpots(), Posts, TownWaypoints());
	ApplyHour(Hour);
	SetActorTickEnabled(true);
}

void ADelveTown::ApplyHour(float InHour)
{
	Hour = InHour;
	const DelveDayNight::FSky Sky = DelveDayNight::SkyAt(Hour);
	// Lanterns, doorways and windows: only touched when the light actually changes.
	if (FMath::Abs(Sky.Lamps - AppliedLamps) > 0.01f)
	{
		AppliedLamps = Sky.Lamps;
		for (int32 i = 0; i < NightLights.Num(); ++i)
		{
			if (NightLights[i])
			{
				NightLights[i]->SetIntensity(NightLightBase[i] * Sky.Lamps);
				NightLights[i]->SetVisibility(Sky.Lamps > 0.01f);
			}
		}
		// By day the panes are dark glass; after dusk they glow warm.
		const FLinearColor Glass(0.07f, 0.085f, 0.1f);
		for (UMaterialInstanceDynamic* MID : LampMaterials)
		{
			if (MID)
			{
				MID->SetVectorParameterValue(TEXT("Color"), FMath::Lerp(Glass, Dungeon::Opaque(DelveTownKit::WindowGlow()), Sky.Lamps));
				MID->SetScalarParameterValue(TEXT("Glow"), DelveSurfaces::Info(DelveSurfaces::ESurface::Flame).Glow * Sky.Lamps);
			}
		}
	}
	// Villagers go in at night (and come back out to their work in the morning).
	for (int32 i = 0; i < Folk.Num() && i < VillagerKinds.Num(); ++i)
	{
		if (VillagerKinds[i] < 0)
		{
			continue;
		}
		DelveTownsfolk::FPerson& P = Folk[i];
		const bool bIn = !DelveDayNight::VillagerOut(static_cast<DelveDayNight::EVillager>(VillagerKinds[i]), Hour);
		if (bIn && !P.bIndoors)
		{
			P.bIndoors = true;
			P.Route.Reset();
			P.Spot = INDEX_NONE;
			P.Doing = P.PostActivity;
			P.Location = P.Doing == DelveTownsfolk::EActivity::Playing ? P.OrbitCentre + FVector2D(FMath::Cos(P.Angle), FMath::Sin(P.Angle)) * P.OrbitRadius : P.Post;
			P.Speed = 0.f;
		}
		else if (!bIn && P.bIndoors)
		{
			P.bIndoors = false;
		}
	}
}

void ADelveTown::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	FVector2D Player(0.0, 0.0);
	bool bInTown = false;
	if (Pawn)
	{
		const FVector Local = Pawn->GetActorLocation() - GetActorLocation();
		Player = FVector2D(Local.X, Local.Y);
		bInTown = Player.Size() < BeachRadius + 3000.f && FMath::Abs(Local.Z) < 3000.f;
	}
	if (!bInTown)
	{
		return;   // you're below: the town can wait
	}
	PlayerAt = Pawn->GetActorLocation() - GetActorLocation();
	if (const ADungeonCharacter* Hero = Cast<ADungeonCharacter>(Pawn))
	{
		ShowBenchPieces(Hero->GetBenchPieces());   // (a no-op unless a tool has come home since)
	}
	StepFolk(FMath::Min(DeltaSeconds, 0.1f), &Player);
	AnimateLife(FMath::Min(DeltaSeconds, 0.1f), &PlayerAt);
}

void ADelveTown::StepFolk(float DeltaSeconds, const FVector2D* Player)
{
	FolkTime += DeltaSeconds;
	AnimateWater(FolkTime);
	// The forge fire.
	TArray<int32, TInlineAllocator<4>> Touched;
	for (const FTownFlame& F : Flames)
	{
		if (UInstancedStaticMeshComponent* Mesh = Scenery.IsValidIndex(F.Mesh) ? Scenery[F.Mesh].Get() : nullptr)
		{
			Mesh->UpdateInstanceTransform(F.Instance, DelveProps::AnimateFlame(F.Rest, F.bSpark, F.Phase, FolkTime), false, false, true);
			Touched.AddUnique(F.Mesh);
		}
	}
	for (const int32 M : Touched) Scenery[M]->MarkRenderStateDirty();
	Planner.Step(Folk, DeltaSeconds, Player, FolkRng, DelveDayNight::KeepersWander(Hour));
	for (int32 i = 0; i < Folk.Num() && i < NPCAnchors.Num(); ++i)
	{
		const DelveTownsfolk::FPose Pose = DelveTownsfolk::PoseOf(Folk[i], FolkTime);
		const FVector2D At(Pose.Location.X, Pose.Location.Y);
		const float Ground = GroundHeight(At);
		if (USceneComponent* Anchor = NPCAnchors[i])
		{
			Anchor->SetRelativeLocation(FVector(At.X, At.Y, Ground + (Pose.Location.Z + 92.f) * Folk[i].Scale));
			Anchor->SetVisibility(!Folk[i].bIndoors, true);
			Anchor->SetRelativeRotation(FRotator(Pose.BodyPitch, Pose.Yaw, 0.f));
		}
		if (i < NPCRigs.Num())
		{
			FDelveRig& Rig = NPCRigs[i];
			auto Swing = [&Rig](const TCHAR* Slot, float Pitch)
			{
				if (USceneComponent* Pivot = Rig.Find(Slot)) Pivot->SetRelativeRotation(FRotator(Pitch, 0.f, 0.f));
			};
			Swing(TEXT("LegL"), Pose.LegL);
			Swing(TEXT("LegR"), Pose.LegR);
			Swing(TEXT("ArmL"), Pose.ArmL);
			Swing(TEXT("ArmR"), Pose.ArmR);
			if (USceneComponent* Head = Rig.Find(TEXT("Head"))) Head->SetRelativeRotation(FRotator(Pose.HeadPitch, Pose.HeadYaw, 0.f));
		}
		if (i < NPCBlockers.Num() && NPCBlockers[i])
		{
			NPCBlockers[i]->SetRelativeLocation(FVector(At.X, At.Y, Ground + 90.f * Folk[i].Scale));
			NPCBlockers[i]->SetCollisionEnabled(Pose.bSolid && !Folk[i].bIndoors ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		}
		if (i < NPCTools.Num() && NPCTools[i])
		{
			const bool bWorking = Folk[i].IsAtPost() && !Folk[i].bIndoors;
			NPCTools[i]->SetVisibility(bWorking, true);
		}
	}
}

void ADelveTown::BuildShore()
{
	using DelveSurfaces::ESurface;
	// The sea, the flat of the island, and the sloping shore between: rings of gently tilted slabs (grass on
	// the bank, sand on the beach and the sea floor), each a little wider than its share of the circle so
	// they close up.
	SeaPlane = AddPart(Dungeon::PlanePath, FVector(0.f, 0.f, SeaLevel), FVector(200000.f, 200000.f, 100.f), Water, false);
	if (SeaPlane)
	{
		Dungeon::ApplySurface(SeaPlane, Water, ESurface::Water, 0, false, true);   // rippling, glossy
	}
	AddScenery(Dungeon::CylinderPath, FVector(0.f, 0.f, -100.f), FVector(ShoreProfile[0].X * 2.f + 40.f, ShoreProfile[0].X * 2.f + 40.f, 200.f), Grass, ESurface::Plain, true);
	AddScenery(Dungeon::CylinderPath, FVector(0.f, 0.f, -260.f), FVector(16000.f, 16000.f, 100.f), Sand * 0.8f, ESurface::Earth, false);   // the sea floor beyond
	constexpr int32 Segments = 120;
	constexpr float Thick = 60.f;
	for (int32 k = 1; k < UE_ARRAY_COUNT(ShoreProfile); ++k)
	{
		const FVector2D In = ShoreProfile[k - 1], Out = ShoreProfile[k];
		const FLinearColor Color = k == 1 ? Grass : Sand;
		const ESurface Surface = k == 1 ? ESurface::Plain : ESurface::Earth;
		const float Run = Out.X - In.X, Drop = In.Y - Out.Y;
		const float Slope = FMath::Sqrt(Run * Run + Drop * Drop);
		const float Pitch = -FMath::RadiansToDegrees(FMath::Atan2(Drop, Run));   // tipped down, outwards
		const float Width = 2.f * PI * Out.X / Segments * 1.08f;
		const FVector Normal(-FMath::Sin(FMath::DegreesToRadians(Pitch)), 0.f, FMath::Cos(FMath::DegreesToRadians(Pitch)));   // the slab's up (Unreal's Z axis after the pitch)
		for (int32 s = 0; s < Segments; ++s)
		{
			const float Angle = (s + 0.5f) * 360.f / Segments;
			// In the slab's own frame (X outwards): its top face runs from In to Out, so its middle sits half
			// its thickness below that line.
			const FVector Mid((In.X + Out.X) * 0.5f, 0.f, (In.Y + Out.Y) * 0.5f);
			const FVector Centre = Mid - Normal * (Thick * 0.5f);
			const FVector At = FVector(Around(Angle).X * Centre.X, Around(Angle).Y * Centre.X, Centre.Z);
			AddScenery(Dungeon::CubePath, At, FVector(Slope + 30.f, Width, Thick), Color, Surface, true, FRotator(Pitch, Angle, 0.f));
		}
	}
	// Wet, darker sand where the waves reach, and the foam they push up it (moved by AnimateWater).
	const float Line = ShoreLine();
	constexpr int32 FoamBits = 96;
	for (int32 s = 0; s < FoamBits; ++s)
	{
		const float Angle = (s + 0.5f) * 360.f / FoamBits;
		if (FMath::Abs(FMath::FindDeltaAngleDegrees(Angle, 180.f)) < 2.5f) continue;   // under the dock
		const float Pitch = -FMath::RadiansToDegrees(FMath::Atan2(ShoreHeight(Line - 100.f) - ShoreHeight(Line + 100.f), 200.f));
		const float WetR = Line - 70.f;
		const FVector WetAt(Around(Angle).X * WetR, Around(Angle).Y * WetR, ShoreHeight(WetR) + 0.4f);
		AddScenery(Dungeon::CubePath, WetAt, FVector(190.f, 2.f * PI * WetR / FoamBits * 1.08f, 1.f), Sand * 0.62f, ESurface::Earth, false, FRotator(Pitch, Angle, 0.f));
		const FVector FoamAt(Around(Angle).X * Line, Around(Angle).Y * Line, SeaLevel + 1.f);
		const FTransform Where(FRotator(Pitch, Angle + FMath::FRandRange(-6.f, 6.f), 0.f), FoamAt, FVector(0.55f, 2.f * PI * Line / FoamBits * 0.85f / 100.f, 0.012f));
		const int32 Mesh = AddScenery(Dungeon::CubePath, Where, FoamColor, ESurface::Cloth, false, true);
		FFoam& F = Foam.AddDefaulted_GetRef();
		F.Ref = Capture(Mesh, Where);
		F.Angle = Angle;
	}

	// Invisible bounds: you can wade out into the shallows, but no further; and the dock has rails you can't see.
	TArray<FTransform> Bounds;
	constexpr int32 Walls = 72;
	constexpr float WallRadius = 5250.f;
	for (int32 s = 0; s < Walls; ++s)
	{
		const float Angle = (s + 0.5f) * 360.f / Walls;
		if (FMath::Abs(FMath::FindDeltaAngleDegrees(Angle, 180.f)) < 360.f / Walls) continue;   // the dock runs out through here
		Bounds.Add(FTransform(FRotator(0.f, Angle, 0.f), FVector(Around(Angle).X * WallRadius, Around(Angle).Y * WallRadius, 50.f), FVector(0.4f, 2.f * PI * WallRadius / Walls * 1.05f / 100.f, 6.f)));
	}
	// Close the ring either side of the dock, where its gap is wider than the dock itself.
	for (const float Side : { -1.f, 1.f })
	{
		Bounds.Add(FTransform(FRotator::ZeroRotator, FVector(-WallRadius, Side * 430.f, 50.f), FVector(0.4f, 5.1f, 6.f)));   // from beside the dock's rail out past the gap
	}
	const float DockEnd = -5960.f, DockStart = -4900.f;
	for (const float Side : { -1.f, 1.f })
	{
		Bounds.Add(FTransform(FRotator::ZeroRotator, FVector((DockStart + DockEnd) * 0.5f, Side * 172.f, 60.f), FVector((DockStart - DockEnd) / 100.f, 0.06f, 1.6f)));
	}
	Bounds.Add(FTransform(FRotator::ZeroRotator, FVector(DockEnd - 3.f, 0.f, 60.f), FVector(0.06f, 3.5f, 1.6f)));
	for (const FTransform& B : Bounds)
	{
		const int32 Index = AddScenery(Dungeon::CubePath, B, BoundsColor, ESurface::Plain, true);
		if (Scenery.IsValidIndex(Index) && Scenery[Index]) Scenery[Index]->SetHiddenInGame(true);   // still blocks
	}
}

void ADelveTown::BuildScenery()
{
	if (bBuilt)
	{
		return;
	}
	bBuilt = true;
	FRandomStream Rng(1337); // the town looks the same every visit
	using DelveSurfaces::ESurface;
	using namespace DelveProps;
	const FStyle Style = TownStyle();
	const FLinearColor Earth(0.3f, 0.24f, 0.16f);

	// ---- Island, beach and sea ----------------------------------------------------------
	BuildShore();

	// Boulders along the shore.
	for (int32 i = 0; i < 48; ++i)
	{
		const float Angle = i * 7.5f + Rng.FRandRange(-2.f, 2.f);
		if (FMath::Abs(FMath::FindDeltaAngleDegrees(Angle, 180.f)) < 8.f)
		{
			continue; // leave a gap for the dock
		}
		const FVector Pos = Around(Angle) * Rng.FRandRange(4600.f, 4800.f);
		const float S = Rng.FRandRange(120.f, 260.f);
		AddScenery(Dungeon::SpherePath, Pos + FVector(0.f, 0.f, ShoreHeight(static_cast<float>(Pos.Size())) - 20.f), FVector(S, S * 1.2f, S * 0.8f), (i % 3) ? StoneGrey : StoneGrey * 0.82f, ESurface::Rock, true,
			FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f));
	}

	// ---- Plaza, well, lanterns, market --------------------------------------------------
	AddScenery(Dungeon::CylinderPath, FVector(0.f, 0.f, 1.f), FVector(2200.f, 2200.f, 4.f), Cobble, ESurface::Stone, false);
	AddScenery(Dungeon::CylinderPath, FVector(0.f, 0.f, 3.5f), FVector(2260.f, 2260.f, 2.f), StoneGrey * 0.7f, ESurface::Stone, false);   // kerb
	AddProp(Make(EKind::Well, Style), FVector(WellAt.X, WellAt.Y, 0.f), 90.f);
	for (int32 i = 0; i < 6; ++i)
	{
		AddLamp(Around(LampAngles[i]) * 1150.f);
	}
	// Stalls round the plaza's edge, facing in.
	const FLinearColor Stripes[3] = { FLinearColor(0.55f, 0.1f, 0.08f), FLinearColor(0.12f, 0.25f, 0.45f), FLinearColor(0.2f, 0.38f, 0.14f) };
	for (int32 k = 0; k < 3; ++k)
	{
		const FVector At = Around(StallAngles[k]) * StallRadius;
		AddProp(DelveTownKit::MarketStall(Stripes[k], 40 + k), At, StallAngles[k] + 90.f);   // the counter faces the middle
	}
	AddProp(Make(EKind::Barrels, Style), Around(196.f) * 950.f, 196.f + 180.f);
	AddProp(Make(EKind::Sacks, Style), Around(284.f) * 950.f, 284.f + 180.f);
	for (const FVector& B : BenchSpots)
	{
		AddProp(Make(EKind::Bench, Style), FVector(B.X, B.Y, 0.f), B.Z);
	}

	// ---- Paths of beaten earth from the plaza to everywhere ------------------------------
	for (const FVector2D& D : PathEnds)
	{
		const TArray<FVector2D> Way = PathRoute(D);
		for (int32 k = 1; k < Way.Num(); ++k)
		{
			// Each leg runs a little past its corner, so the turns are filled.
			const FVector2D Dir = (Way[k] - Way[k - 1]).GetSafeNormal();
			const FVector2D To = k + 1 < Way.Num() ? Way[k] + Dir * 115.0 : Way[k];
			AddProp(DelveTownKit::Path(Way[k - 1], To, 230.f), FVector::ZeroVector, 0.f);
		}
	}

	// ---- The dungeon gate (north) -------------------------------------------------------
	const FVector Gate(2700.f, 0.f, 0.f);
	AddScenery(Dungeon::CylinderPath, Gate + FVector(0.f, 0.f, 15.f), FVector(1100.f, 1100.f, 30.f), StoneGrey, ESurface::Stone, false);
	AddScenery(Dungeon::CylinderPath, Gate + FVector(0.f, 0.f, 32.f), FVector(560.f, 560.f, 6.f), FLinearColor(0.01f, 0.01f, 0.015f), ESurface::Plain, false);
	for (int32 i = 0; i < 3; ++i)
	{
		AddScenery(Dungeon::CubePath, Gate + FVector(-120.f + i * 90.f, 0.f, 25.f - i * 6.f), FVector(80.f, 300.f, 20.f), StoneGrey * (0.7f - i * 0.2f), ESurface::Stone, false);
	}
	for (float Side : { -1.f, 1.f })
	{
		AddScenery(Dungeon::CubePath, Gate + FVector(0.f, Side * 330.f, 300.f), FVector(110.f, 110.f, 600.f), StoneGrey, ESurface::Brick, true);
		AddScenery(Dungeon::CubePath, Gate + FVector(0.f, Side * 330.f, 30.f), FVector(150.f, 150.f, 60.f), StoneGrey * 0.8f, ESurface::Stone, true);
		AddScenery(Dungeon::SpherePath, Gate + FVector(0.f, Side * 330.f, 640.f), FVector(70.f), FLinearColor(0.4f, 0.8f, 1.f), ESurface::Plain, false);
		AddScenery(Dungeon::CubePath, Gate + FVector(-60.f, Side * 330.f, 380.f), FVector(4.f, 80.f, 260.f), FLinearColor(0.12f, 0.2f, 0.4f), ESurface::Cloth, false);   // banners
		AddProp(Make(EKind::Brazier, Style), Gate + FVector(-420.f, Side * 380.f, 0.f), 0.f);
	}
	AddScenery(Dungeon::CubePath, Gate + FVector(0.f, 0.f, 640.f), FVector(140.f, 820.f, 90.f), StoneGrey * 0.85f, ESurface::Brick, false);
	AddLight(Gate + FVector(0.f, 0.f, 200.f), FLinearColor(0.4f, 0.75f, 1.f), 500.f, 1600.f);

	// ---- The Salted Lantern inn (west): two storeys, tiled, window boxes, a sign, tables outside --
	AddHouse(FVector(0.f, -2400.f, 0.f), FVector(1300.f, 850.f, 560.f), 0.f, Plaster, 2, false, true);
	AddSign(DelveTownKit::ESign::Tankard, FVector(450.f, -1975.f, 330.f), 0.f);   // out from the inn's front, over the step
	AddLight(FVector(510.f, -1930.f, 280.f), WarmLight, 120.f, 700.f);
	AddProp(Make(EKind::Table, Style), FVector(-420.f, -1700.f, 0.f), 0.f);
	AddProp(Make(EKind::Table, Style), FVector(420.f, -1680.f, 0.f), 10.f);
	AddProp(Make(EKind::Barrels, Style), FVector(700.f, -1980.f, 0.f), 90.f);

	// ---- Brine & Barter trading post (east): a stall out front, crates and barrels ----------
	AddHouse(FVector(0.f, 2450.f, 0.f), FVector(1100.f, 750.f, 460.f), 180.f, FLinearColor(0.55f, 0.42f, 0.30f), 1, false, false);
	AddSign(DelveTownKit::ESign::CoinPurse, FVector(-480.f, 2075.f, 330.f), 180.f);   // (clear of the upstairs shutters)
	AddProp(DelveTownKit::MarketStall(FLinearColor(0.6f, 0.45f, 0.1f), 7), FVector(0.f, 1770.f, 0.f), 180.f);
	AddProp(Make(EKind::Barrels, Style), FVector(-480.f, 1720.f, 0.f), 200.f);
	AddProp(Make(EKind::Barrels, Style), FVector(470.f, 1700.f, 0.f), 160.f);
	AddProp(Make(EKind::Sacks, Style), FVector(-330.f, 1640.f, 0.f), 190.f);

	// ---- Hadda's Anvil blacksmith (south-west): an open forge under a slate roof -------------
	const FVector Smithy(-2100.f, -1300.f, 0.f);
	for (float SX : { -1.f, 1.f })
	{
		for (float SY : { -1.f, 1.f })
		{
			AddScenery(Dungeon::CubePath, Smithy + FVector(SX * 350.f, SY * 300.f, 200.f), FVector(40.f, 40.f, 400.f), DarkTimber, ESurface::Wood, true);
		}
		AddScenery(Dungeon::CubePath, Smithy + FVector(SX * 350.f, 0.f, 395.f), FVector(30.f, 640.f, 26.f), DarkTimber, ESurface::Wood, false);   // beams
	}
	AddScenery(Dungeon::CubePath, Smithy + FVector(0.f, 0.f, 420.f), FVector(860.f, 760.f, 16.f), RoofSlate, ESurface::Stone, false, FRotator(6.f, 0.f, 0.f));
	AddProp(DelveTownKit::Forge(), Smithy + FVector(-150.f, -150.f, 0.f), 0.f);
	AddLight(Smithy + FVector(-150.f, -150.f, 230.f), FLinearColor(1.f, 0.45f, 0.1f), 600.f, 1200.f);
	AddProp(Make(EKind::Anvil, Style), Smithy + FVector(150.f, 100.f, 0.f), 30.f);
	AddProp(Make(EKind::WeaponRack, Style), Smithy + FVector(330.f, -150.f, 0.f), 180.f);
	AddProp(Make(EKind::Workbench, Style), Smithy + FVector(-60.f, 250.f, 0.f), -90.f);
	AddSign(DelveTownKit::ESign::Anvil, Smithy + FVector(352.f, 300.f, 330.f), -57.f);   // off the shed's front post, towards the plaza

	// ---- The Enchanter's Bench (north-east): a round stone pavilion with a work bench ----------
	AddProp(DelveEnchanter::Pavilion(), BenchAt(), BenchYaw());

	// ---- Lanternrest Strongroom: the bank, in dressed stone -------------------------------
	const FVector BankPos(-1400.f, 2200.f, 0.f);
	AddHouse(BankPos, FVector(1000.f, 750.f, 480.f), 180.f, FLinearColor(0.55f, 0.55f, 0.58f), 1, true, false);
	AddSign(DelveTownKit::ESign::Coins, BankPos + FVector(460.f, -375.f, 340.f), 180.f);
	for (float SX : { -1.f, 1.f })
	{
		// Stone columns flanking the door, and iron-banded strongboxes out front.
		AddScenery(Dungeon::CylinderPath, BankPos + FVector(SX * 260.f, -440.f, 210.f), FVector(70.f, 70.f, 420.f), FLinearColor(0.75f, 0.74f, 0.7f), ESurface::Stone, true);
		AddScenery(Dungeon::CubePath, BankPos + FVector(SX * 260.f, -440.f, 20.f), FVector(100.f, 100.f, 40.f), FLinearColor(0.6f, 0.6f, 0.58f), ESurface::Stone, true);
		AddScenery(Dungeon::CubePath, BankPos + FVector(SX * 260.f, -440.f, 430.f), FVector(100.f, 100.f, 24.f), FLinearColor(0.6f, 0.6f, 0.58f), ESurface::Stone, false);
		AddScenery(Dungeon::CubePath, BankPos + FVector(SX * 430.f, -520.f, 45.f), FVector(110.f, 80.f, 90.f), Timber, ESurface::Wood, true);
		AddScenery(Dungeon::CubePath, BankPos + FVector(SX * 430.f, -520.f, 45.f), FVector(114.f, 84.f, 14.f), FLinearColor(0.2f, 0.2f, 0.22f), ESurface::Metal, false);
	}
	AddScenery(Dungeon::CylinderPath, BankPos + FVector(0.f, -395.f, 470.f), FVector(110.f, 110.f, 12.f), FLinearColor(1.f, 0.8f, 0.2f), ESurface::Metal, false, FRotator(0.f, 0.f, 90.f));

	// ---- Homes, with gardens --------------------------------------------------------------
	struct FHome { FVector At; FVector Size; float Yaw; FLinearColor Wall; int32 Roof; };
	const FHome Homes[] = {
		{ FVector(-2400.f, 1700.f, 0.f), FVector(800.f, 600.f, 400.f), -90.f, Plaster, 0 },      // (doors face the plaza, gardens behind)
		{ FVector(1600.f, -3000.f, 0.f), FVector(700.f, 560.f, 380.f), 30.f, FLinearColor(0.7f, 0.68f, 0.6f), 2 },
		{ FVector(-3100.f, 580.f, 0.f), FVector(760.f, 560.f, 400.f), -90.f, FLinearColor(0.75f, 0.7f, 0.55f), 0 },   // north of the dock path
		{ FVector(1700.f, 3000.f, 0.f), FVector(700.f, 600.f, 380.f), 200.f, Plaster, 1 },
		{ FVector(-1300.f, 3200.f, 0.f), FVector(720.f, 560.f, 380.f), 170.f, FLinearColor(0.6f, 0.55f, 0.45f), 0 },
	};
	for (int32 h = 0; h < 5; ++h)
	{
		const FHome& Home = Homes[h];
		AddHouse(Home.At, Home.Size, Home.Yaw, Home.Wall, Home.Roof, false, (h & 1) == 0);
		// A garden behind: a fenced vegetable patch.
		const float GardenDepth = 420.f, GardenWidth = Home.Size.X * 0.8f;
		const FVector Back = DelveProps::PlacePoint(FVector(0.f, -(Home.Size.Y * 0.5f + 60.f + GardenDepth * 0.5f), 0.f), Home.At, Home.Yaw);
		GardenCentres.Add(Back);
		const FVector2D Corners[4] = {
			FVector2D(DelveProps::PlacePoint(FVector(-GardenWidth * 0.5f, GardenDepth * 0.5f, 0.f), Back, Home.Yaw)), FVector2D(DelveProps::PlacePoint(FVector(-GardenWidth * 0.5f, -GardenDepth * 0.5f, 0.f), Back, Home.Yaw)),
			FVector2D(DelveProps::PlacePoint(FVector(GardenWidth * 0.5f, -GardenDepth * 0.5f, 0.f), Back, Home.Yaw)), FVector2D(DelveProps::PlacePoint(FVector(GardenWidth * 0.5f, GardenDepth * 0.5f, 0.f), Back, Home.Yaw)) };
		for (int32 e = 0; e < 3; ++e)
		{
			AddProp(DelveTownKit::Fence(Corners[e], Corners[e + 1], Timber), FVector::ZeroVector, 0.f);
		}
		for (int32 Row = 0; Row < 3; ++Row)
		{
			const FVector RowAt = DelveProps::PlacePoint(FVector(0.f, -GardenDepth * 0.3f + Row * GardenDepth * 0.3f, 0.f), Back, Home.Yaw);
			AddScenery(Dungeon::CubePath, RowAt + FVector(0.f, 0.f, 6.f), FVector(GardenWidth * 0.8f, 60.f, 12.f), Earth, ESurface::Earth, false, FRotator(0.f, Home.Yaw, 0.f));
			for (int32 k = 0; k < 7; ++k)
			{
				const FVector Plant = DelveProps::PlacePoint(FVector(-GardenWidth * 0.36f + k * GardenWidth * 0.12f, 0.f, 22.f), RowAt, Home.Yaw);
				AddScenery(Dungeon::SpherePath, Plant, FVector(Rng.FRandRange(28.f, 40.f), Rng.FRandRange(28.f, 40.f), Rng.FRandRange(22.f, 32.f)),
					(Row == 1) ? FLinearColor(0.25f, 0.42f, 0.1f) : FLinearColor(0.18f, 0.34f, 0.09f), ESurface::Plain, false);
			}
		}
		if (h % 2 == 1) AddProp(Make(EKind::Hay, Style), DelveProps::PlacePoint(FVector(Home.Size.X * 0.5f + 160.f, 0.f, 0.f), Home.At, Home.Yaw), Home.Yaw);
	}

	// ---- Trees, kept clear of buildings, gardens and paths ----------------------------------
	TArray<FVector> Keepout =
	{
		FVector(0.f, 0.f, 0.f), Gate, FVector(0.f, -2400.f, 0.f), FVector(0.f, 2450.f, 0.f), Smithy,
		FVector(-4200.f, 0.f, 0.f), BankPos, BenchAt()
	};
	for (const FHome& Home : Homes) { Keepout.Add(Home.At); Keepout.Add(DelveProps::PlacePoint(FVector(0.f, -(Home.Size.Y * 0.5f + 270.f), 0.f), Home.At, Home.Yaw)); }
	int32 Placed = 0;
	for (int32 Attempt = 0; Attempt < 500 && Placed < 34; ++Attempt)
	{
		const FVector Pos = FVector::ForwardVector.RotateAngleAxis(Rng.FRandRange(0.f, 360.f), FVector::UpVector) * Rng.FRandRange(2000.f, 4100.f);
		bool bClear = true;
		for (const FVector& K : Keepout)
		{
			if (FVector::Dist2D(Pos, K) < (K.IsNearlyZero() ? 1500.f : 900.f))
			{
				bClear = false;
				break;
			}
		}
		for (const FVector2D& D : PathEnds)   // off the paths
		{
			const TArray<FVector2D> Way = PathRoute(D);
			for (int32 k = 1; k < Way.Num(); ++k)
			{
				const FVector2D P2(Pos.X, Pos.Y), A = Way[k - 1], AB = Way[k] - A;
				const float T = FMath::Clamp(static_cast<float>(FVector2D::DotProduct(P2 - A, AB) / FMath::Max(1.0, AB.X * AB.X + AB.Y * AB.Y)), 0.f, 1.f);
				bClear &= FVector2D::Distance(P2, A + AB * T) > 350.0;
			}
		}
		if (bClear)
		{
			AddTree(Pos + FVector(0.f, 0.f, GroundHeight(FVector2D(Pos.X, Pos.Y))), Rng.FRandRange(0.8f, 1.3f));
			++Placed;
		}
	}

	// ---- Dock (south): planks on posts, a rowing boat, the fishing boat, crates and rope -----
	for (int32 k = 0; k < 30; ++k)
	{
		AddScenery(Dungeon::CubePath, FVector(-4430.f - k * 50.f, 0.f, -20.f), FVector(46.f, 320.f, 8.f), Timber * (0.9f + 0.1f * (k % 3 == 0)), ESurface::Wood, true, FRotator(0.f, Rng.FRandRange(-1.f, 1.f), 0.f));
	}
	for (int32 i = 0; i < 6; ++i)
	{
		for (float Side : { -1.f, 1.f })
		{
			AddScenery(Dungeon::CylinderPath, FVector(-4500.f - i * 250.f, Side * 170.f, -40.f), FVector(30.f, 30.f, 200.f), DarkTimber, ESurface::Wood, false);
		}
	}
	{
		// The fishing boat moored alongside, and the rowing boat: both ride the swell.
		FFloater& Fishing = Floaters.AddDefaulted_GetRef();
		Fishing.Centre = FVector(-5400.f, 420.f, -50.f);
		Fishing.Phase = 0.7f;
		Fishing.Size = 0.7f;
		auto Piece = [&](const TCHAR* MeshPath, const FVector& At, const FVector& Size, const FLinearColor& Color, ESurface Surface)
		{
			const FTransform Where(FRotator::ZeroRotator, At, Size / 100.f);
			const int32 Mesh = AddScenery(MeshPath, Where, Color, Surface, false, true);
			Floaters.Last().Parts.Add(Capture(Mesh, Where));
		};
		Piece(Dungeon::CubePath, FVector(-5400.f, 420.f, -50.f), FVector(560.f, 200.f, 80.f), Timber * 0.8f, ESurface::Wood);
		Piece(Dungeon::CylinderPath, FVector(-5400.f, 420.f, 180.f), FVector(16.f, 16.f, 420.f), DarkTimber, ESurface::Wood);
		Piece(Dungeon::CubePath, FVector(-5400.f, 470.f, 220.f), FVector(220.f, 6.f, 260.f), FLinearColor(0.85f, 0.82f, 0.72f), ESurface::Cloth);
		TArray<FIntPoint> BoatParts;
		const FVector RowAt(-5100.f, -330.f, -62.f);
		const DelveProps::FProp Boat = DelveTownKit::Boat();
		AddProp(Boat, RowAt, 92.f, &BoatParts, 1e9f);   // all of it rocks
		FFloater& Row = Floaters.AddDefaulted_GetRef();
		Row.Centre = RowAt;
		Row.Yaw = 92.f;
		Row.Phase = 2.3f;
		Row.Size = 1.f;
		for (int32 k = 0; k < BoatParts.Num() && k < Boat.Parts.Num(); ++k)
		{
			FInstanceRef Ref;
			Ref.Mesh = BoatParts[k].X;
			Ref.Instance = BoatParts[k].Y;
			Ref.Rest = DelveProps::PlacePart(Boat.Parts[k], RowAt, 92.f);
			Row.Parts.Add(Ref);
		}
	}
	AddProp(Make(EKind::Barrels, Style), FVector(-4600.f, 90.f, -16.f), 0.f);
	AddProp(Make(EKind::Sacks, Style), FVector(-4800.f, -90.f, -16.f), 180.f);
	AddScenery(Dungeon::CylinderPath, FVector(-4950.f, 100.f, -10.f), FVector(70.f, 70.f, 12.f), FLinearColor(0.45f, 0.38f, 0.24f), ESurface::Cloth, false);   // a coil of rope
}
