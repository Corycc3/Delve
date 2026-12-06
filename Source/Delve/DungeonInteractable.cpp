#include "DungeonInteractable.h"
#include "DungeonCharacter.h"
#include "DungeonGameMode.h"
#include "DungeonRoom.h"
#include "EnemyCatalog.h"
#include "DelveAudio.h"
#include "DelveRemains.h"
#include "Kismet/GameplayStatics.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"

ADungeonInteractable::ADungeonInteractable()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;
}

void ADungeonInteractable::Configure(ADungeonRoom* InRoom, int32 InTier, bool bInMimic, bool bInVault, const FLinearColor& InTint)
{
	Room = InRoom;
	Tier = InTier;
	bMimic = bInMimic;
	bVault = bInVault;
	Tint = InTint;
}

bool ADungeonInteractable::ShowsLabel() const
{
	switch (Kind)
	{
	case EInteractKind::Inn:
	case EInteractKind::Merchant:
	case EInteractKind::Blacksmith:
	case EInteractKind::Banker:
	case EInteractKind::DungeonGate:
	case EInteractKind::LootPile:
	case EInteractKind::Stairs:
	case EInteractKind::Portal:
	case EInteractKind::Shrine:
	case EInteractKind::Trader:
	case EInteractKind::Enchanter:
	case EInteractKind::FallenDelver:
		return true;
	default:
		return false; // chests, and every secret, stay unlabelled
	}
}

void ADungeonInteractable::Init(EInteractKind InKind, const FString& InName, float InRadius, bool bBuildVisual)
{
	Kind = InKind;
	DisplayName = InName;
	Radius = InRadius;
	if (bBuildVisual)
	{
		BuildVisual();
	}
	else
	{
		LabelHeight = 230.f; // above an NPC's head
	}
}

void ADungeonInteractable::SetStairsRoute(int32 InRouteIndex, const DelveStairs::FRoute& InRoute)
{
	RouteIndex = InRouteIndex;
	Route = InRoute;
}

TArray<FString> ADungeonInteractable::GetSubLabel() const
{
	return Kind == EInteractKind::Stairs && Route.IsSet() ? DelveStairs::BossOmenLines(Route.BossId) : TArray<FString>();
}

FLinearColor ADungeonInteractable::GetSubLabelColor() const
{
	// The omen's colour, washed towards the label's parchment so even the darkest tints read.
	return Route.IsSet() ? FMath::Lerp(DelveStairs::OmenColor(Route.BossId), FLinearColor(1.f, 0.92f, 0.75f), 0.45f) : FLinearColor::White;
}

void ADungeonInteractable::SetLoot(const TArray<FItemData>& Items, int32 Gold, int32 Draughts)
{
	LootItems = Items;
	LootGold = Gold;
	LootDraughts = Draughts;
}

UStaticMeshComponent* ADungeonInteractable::AddPart(const TCHAR* MeshPath, const FVector& Location, const FVector& Size, const FLinearColor& Color, bool bCollide, const FRotator& Rotation)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
	Part->SetMobility(EComponentMobility::Movable);
	Part->SetStaticMesh(Dungeon::LoadMesh(MeshPath));
	Part->SetupAttachment(PartParent ? PartParent.Get() : Root.Get());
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

void ADungeonInteractable::AddLight(const FVector& Location, const FLinearColor& Color, float Candelas, float LightRadius)
{
	UPointLightComponent* Light = NewObject<UPointLightComponent>(this);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetupAttachment(Root);
	Light->SetRelativeLocation(Location);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(Candelas);
	Light->SetAttenuationRadius(LightRadius);
	Light->SetLightColor(Color);
	Light->SetCastShadows(false);
	Light->RegisterComponent();
	Lights.Add(Light);
}

void ADungeonInteractable::BuildVisual()
{
	const FLinearColor Stone(0.35f, 0.34f, 0.32f);
	switch (Kind)
	{
	case EInteractKind::LootPile:
	{
		// A heap of coins with a few pieces of gear poking out.
		for (int32 i = 0; i < 40; ++i)
		{
			const float Ring = FMath::Sqrt(FMath::FRand()) * 140.f;
			const FVector Offset = FVector::ForwardVector.RotateAngleAxis(FMath::FRandRange(0.f, 360.f), FVector::UpVector) * Ring;
			const float Height = (1.f - Ring / 140.f) * 70.f + FMath::FRandRange(0.f, 8.f);
			AddPart(Dungeon::CylinderPath, Offset + FVector(0.f, 0.f, Height), FVector(20.f, 20.f, 4.f), FLinearColor(1.f, 0.78f, 0.15f), false,
				FRotator(FMath::FRandRange(-25.f, 25.f), 0.f, FMath::FRandRange(-25.f, 25.f)));
		}
		AddPart(Dungeon::CubePath, FVector(40.f, -50.f, 80.f), FVector(10.f, 14.f, 110.f), FLinearColor(0.75f, 0.75f, 0.8f), false, FRotator(20.f, 30.f, 0.f));
		AddPart(Dungeon::CubePath, FVector(-60.f, 40.f, 50.f), FVector(10.f, 70.f, 80.f), FLinearColor(0.5f, 0.35f, 0.2f), false, FRotator(0.f, 60.f, 25.f));
		AddLight(FVector(0.f, 0.f, 160.f), FLinearColor(1.f, 0.8f, 0.4f), 300.f, 700.f);
		LabelHeight = 200.f;
		break;
	}

	case EInteractKind::Trader:
	{
		// A travelling pedlar's camp: a laden handcart, a bedroll, a lantern on a pole, and the trader.
		const FLinearColor Wood(0.42f, 0.28f, 0.16f);
		const FLinearColor DarkWood(0.24f, 0.16f, 0.09f);
		const FLinearColor Canvas(0.62f, 0.52f, 0.34f);
		// Cart bed, wheels and handles (behind the trader).
		AddPart(Dungeon::CubePath, FVector(-120.f, 0.f, 75.f), FVector(150.f, 220.f, 16.f), Wood, true);
		for (float Side : { -1.f, 1.f })
		{
			AddPart(Dungeon::CylinderPath, FVector(-120.f, Side * 118.f, 55.f), FVector(110.f, 110.f, 10.f), DarkWood, false, FRotator(0.f, 0.f, 90.f));
			AddPart(Dungeon::CubePath, FVector(-10.f, Side * 80.f, 90.f), FVector(140.f, 8.f, 8.f), DarkWood, false, FRotator(-12.f, 0.f, 0.f));
		}
		// Goods piled high under a lashed canvas.
		AddPart(Dungeon::CubePath, FVector(-130.f, -50.f, 120.f), FVector(70.f, 70.f, 70.f), Wood * 0.9f, false);
		AddPart(Dungeon::CylinderPath, FVector(-110.f, 55.f, 125.f), FVector(60.f, 60.f, 80.f), DarkWood, false);
		AddPart(Dungeon::SpherePath, FVector(-140.f, 10.f, 170.f), FVector(150.f, 190.f, 80.f), Canvas, false);
		for (int32 i = 0; i < 3; ++i)
		{
			// Draught bottles hung along the side.
			AddPart(Dungeon::SpherePath, FVector(-60.f, -70.f + i * 70.f, 70.f), FVector(16.f, 16.f, 22.f), FLinearColor(0.85f, 0.12f, 0.15f), false);
		}
		// Bedroll and a lantern on a pole.
		AddPart(Dungeon::CylinderPath, FVector(40.f, -170.f, 14.f), FVector(28.f, 28.f, 150.f), FLinearColor(0.35f, 0.18f, 0.15f), false, FRotator(0.f, 0.f, 90.f));
		AddPart(Dungeon::CylinderPath, FVector(60.f, 150.f, 110.f), FVector(8.f, 8.f, 220.f), DarkWood, false);
		AddPart(Dungeon::SpherePath, FVector(60.f, 150.f, 215.f), FVector(22.f), FLinearColor(1.f, 0.75f, 0.35f), false);
		AddLight(FVector(60.f, 150.f, 215.f), FLinearColor(1.f, 0.72f, 0.4f), 320.f, 1000.f);

		// The trader: hooded travelling clothes, standing in front of the cart.
		if (UStaticMeshComponent* Blocker = AddPart(Dungeon::CylinderPath, FVector(40.f, 0.f, 90.f), FVector(70.f, 70.f, 180.f), Canvas, true))
		{
			Blocker->SetVisibility(false);
		}
		USceneComponent* Anchor = NewObject<USceneComponent>(this);
		Anchor->SetMobility(EComponentMobility::Movable);
		Anchor->SetupAttachment(Root);
		Anchor->SetRelativeLocation(FVector(40.f, 0.f, 92.f));
		Anchor->RegisterComponent();
		FModelPalette Palette = DelveModels::AdventurerPalette();
		Palette[EModelRole::Cloth] = FLinearColor(0.32f, 0.26f, 0.18f);
		Palette[EModelRole::Cloth2] = FLinearColor(0.2f, 0.16f, 0.11f);
		Palette[EModelRole::Accent] = FLinearColor(0.45f, 0.16f, 0.12f);
		Palette[EModelRole::Body] = FLinearColor(0.24f, 0.19f, 0.13f);
		Palette[EModelRole::Grip] = FLinearColor(0.4f, 0.28f, 0.17f);
		Palette[EModelRole::Hair] = FLinearColor(0.55f, 0.52f, 0.48f);   // grey: a long life on the road
		DelveModels::Build(this, Anchor, EDelveModel::Adventurer, FVector(1.f), Palette, TraderRig);
		DelveModels::BuildOnto(this, TraderRig, EDelveModel::TownHat, FVector(1.f), Palette, TraderRig);
		for (const TCHAR* Arm : { TEXT("ArmL"), TEXT("ArmR") })
		{
			if (USceneComponent* Pivot = TraderRig.Find(Arm))
			{
				Pivot->SetRelativeRotation(FRotator(18.f, 0.f, 0.f));
			}
		}
		LabelHeight = 240.f;
		break;
	}

	case EInteractKind::Stairs:
	{
		// A stone stairwell leading down, framed by low walls. A boss room's two stairways are each built in
		// the stone of the floor they lead to, lit by its torches, under an arch with its banner and a
		// lantern in the colour of the boss waiting below (DelveStairs).
		const DelveProps::FProp Well = DelveStairs::Stairwell(Route);
		DelveProps::FProp Loose = Well;   // everything you can walk through (the walls block)
		Loose.Parts.Reset();
		for (const DelveProps::FPart& P : Well.Parts)
		{
			if (!P.bSolid)
			{
				Loose.Parts.Add(P);
				continue;
			}
			UStaticMeshComponent* Wall = AddPart(DelveProps::MeshPath(P.Shape), P.Location, P.Size, Dungeon::Opaque(P.Color), true, P.Rotation);
			Dungeon::ApplySurface(Wall, Dungeon::Opaque(P.Color), P.Surface);
		}
		AddPropParts(Loose, FVector::ZeroVector);
		// Unseen, over the hole: you stop at the lip (the floor's collision runs on under it) and press E to go down.
		if (UStaticMeshComponent* Lip = AddPart(Dungeon::CubePath, FVector(0.f, 0.f, 60.f), FVector(DelveStairs::HoleHalf.X * 2.0, DelveStairs::HoleHalf.Y * 2.0, 120.0), FLinearColor::Black, true))
		{
			Lip->SetVisibility(false);
			Lip->SetHiddenInGame(true);
		}
		for (const DelveProps::FPropLight& L : Well.Lights)
		{
			AddLight(L.Location, L.Color, L.Candelas, L.Radius);
		}
		LabelHeight = Route.IsSet() ? 420.f : 220.f;   // (over the arch)
		break;
	}

	case EInteractKind::Portal:
	{
		// Two standing stones holding a shimmering disc.
		AddPart(Dungeon::CubePath, FVector(0.f, 190.f, 180.f), FVector(60.f, 60.f, 360.f), Stone, true);
		AddPart(Dungeon::CubePath, FVector(0.f, -190.f, 180.f), FVector(60.f, 60.f, 360.f), Stone, true);
		AddPart(Dungeon::CubePath, FVector(0.f, 0.f, 380.f), FVector(70.f, 460.f, 50.f), Stone);
		Glow = AddPart(Dungeon::CylinderPath, FVector(0.f, 0.f, 175.f), FVector(320.f, 320.f, 10.f), FLinearColor(0.55f, 0.25f, 1.f), false, FRotator(90.f, 0.f, 0.f));
		AddLight(FVector(60.f, 0.f, 180.f), FLinearColor(0.6f, 0.4f, 1.f), 400.f, 1000.f);
		LabelHeight = 440.f;
		break;
	}

	case EInteractKind::Shrine:
	{
		AddPart(Dungeon::CylinderPath, FVector(0.f, 0.f, 50.f), FVector(160.f, 160.f, 100.f), Stone, true);
		AddPart(Dungeon::CylinderPath, FVector(0.f, 0.f, 110.f), FVector(110.f, 110.f, 20.f), Stone * 1.2f);
		Glow = AddPart(Dungeon::SpherePath, FVector(0.f, 0.f, 190.f), FVector(60.f), FLinearColor(1.f, 0.9f, 0.5f));
		AddLight(FVector(0.f, 0.f, 220.f), FLinearColor(1.f, 0.85f, 0.5f), 350.f, 1100.f);
		LabelHeight = 280.f;
		break;
	}

	case EInteractKind::Chest:
	{
		// Body, a lid on a hinge at the back, bands by tier, and a glowing seal on the front.
		FLinearColor Wood = Tier == 2 ? FLinearColor(0.32f, 0.12f, 0.08f) : FLinearColor(0.42f, 0.26f, 0.13f);
		if (bMimic)
		{
			Wood = FLinearColor(Wood.R * 1.06f, Wood.G * 0.94f, Wood.B * 0.92f); // a touch redder than it should be
		}
		const FLinearColor Band = Tier == 0 ? FLinearColor(0.25f, 0.16f, 0.08f) : Tier == 1 ? FLinearColor(0.3f, 0.3f, 0.33f) : FLinearColor(1.f, 0.75f, 0.2f);
		if (bVault)
		{
			AddPart(Dungeon::CubePath, FVector(0.f, 0.f, 1.f), FVector(170.f, 200.f, 2.f), FLinearColor(0.02f, 0.02f, 0.02f));
		}
		Glow = AddPart(Dungeon::CubePath, FVector(0.f, 0.f, 30.f), FVector(70.f, 110.f, 56.f), Wood, true);
		for (float Y : { -38.f, 38.f })
		{
			AddPart(Dungeon::CubePath, FVector(0.f, Y, 30.f), FVector(73.f, 9.f, 58.f), Band);
		}

		LidPivot = NewObject<USceneComponent>(this);
		LidPivot->SetMobility(EComponentMobility::Movable);
		LidPivot->SetupAttachment(Root);
		LidPivot->SetRelativeLocation(FVector(-35.f, 0.f, 58.f));
		LidPivot->RegisterComponent();
		PartParent = LidPivot;
		AddPart(Dungeon::CubePath, FVector(35.f, 0.f, 9.f), FVector(72.f, 112.f, 18.f), Wood * 1.08f);
		for (float Y : { -38.f, 38.f })
		{
			AddPart(Dungeon::CubePath, FVector(35.f, Y, 9.f), FVector(75.f, 9.f, 20.f), Band);
		}
		if (Tier == 2)
		{
			AddPart(Dungeon::SpherePath, FVector(72.f, 0.f, 6.f), FVector(12.f), FLinearColor(0.2f, 0.6f, 1.f));
		}
		PartParent = nullptr;

		AddPart(Dungeon::CubePath, FVector(36.f, 0.f, 50.f), FVector(4.f, 16.f, 18.f), Band * 0.8f); // clasp
		Seal = AddPart(Dungeon::CylinderPath, FVector(39.f, 0.f, 34.f), FVector(26.f, 26.f, 3.f), FLinearColor(1.f, 0.35f, 0.15f), false, FRotator(90.f, 0.f, 0.f));
		LabelHeight = 130.f;
		break;
	}

	case EInteractKind::LeverTorch:
	{
		// Built from the very same pieces as a wall torch, apart from the flame's hue. This actor stands
		// 25 cm out from the wall; the torch's handle hangs off a pivot at its cup so it can tilt.
		const FVector Wall(-25.f, 0.f, 0.f);
		const ADungeonRoom* Home = Room.Get();
		const int32 ThemeIndex = Home ? Home->GetThemeIndex() : 0;
		const DelveProps::FStyle Style = DelveProps::MakeStyle(EnemyCatalog::Themes()[FMath::Clamp(ThemeIndex, 0, EnemyCatalog::Themes().Num() - 1)]);
		AddPropParts(DelveProps::TorchSconce(Style), Wall);
		LidPivot = NewObject<USceneComponent>(this);
		LidPivot->SetMobility(EComponentMobility::Movable);
		LidPivot->SetupAttachment(Root);
		LidPivot->SetRelativeLocation(Wall + DelveProps::TorchCup());
		LidPivot->RegisterComponent();
		PartParent = LidPivot;
		AddPropParts(DelveProps::TorchHandle(Style, Dungeon::Opaque(Tint)), -DelveProps::TorchCup());
		PartParent = nullptr;
		TorchBase = 380.f;
		AddLight(Wall + DelveProps::TorchLightSpot(), Tint, TorchBase, 1700.f);
		break;
	}

	case EInteractKind::RunePlates:
	{
		// Four plates barely lighter than the floor around them.
		const float Start = FMath::RandBool() ? 30.f : 60.f;
		for (int32 i = 0; i < 4; ++i)
		{
			const FVector Offset = FVector::ForwardVector.RotateAngleAxis(Start + i * 90.f, FVector::UpVector) * 380.f;
			PlateOffsets.Add(Offset);
			Plates.Add(AddPart(Dungeon::CubePath, Offset + FVector(0.f, 0.f, 1.f), FVector(110.f, 110.f, 3.f), Dungeon::Opaque(Tint * 1.07f)));
		}
		break;
	}

	case EInteractKind::BuriedCache:
	{
		// Slightly darker, freshly-turned earth, and a glint that shows itself once in a while.
		AddPart(Dungeon::CylinderPath, FVector(0.f, 0.f, 1.f), FVector(130.f, 110.f, 2.f), Dungeon::Opaque(Tint * 0.9f));
		Glow = AddPart(Dungeon::SpherePath, FVector(15.f, -10.f, 3.f), FVector(5.f), FLinearColor(1.f, 0.9f, 0.6f));
		Glow->SetVisibility(false);
		RuneTimer = FMath::FRandRange(0.f, 6.f);
		break;
	}

	case EInteractKind::FallenDelver:
	{
		// Their bones against the wall, and their kit about them (hidden once it's been taken).
		AddPropParts(DelveRemains::Bones(), FVector::ZeroVector);
		GearFrom = Parts.Num();
		AddPropParts(DelveRemains::Gear(), FVector::ZeroVector);
		LabelHeight = 140.f;
		break;
	}

	case EInteractKind::TrialPlinth:
	{
		AddPart(Dungeon::CubePath, FVector(0.f, 0.f, 55.f), FVector(70.f, 70.f, 110.f), Stone, true);
		AddPart(Dungeon::CubePath, FVector(0.f, 0.f, 115.f), FVector(95.f, 95.f, 12.f), Stone * 1.15f);
		AddPart(Dungeon::CylinderPath, FVector(0.f, 0.f, 2.f), FVector(150.f, 150.f, 2.f), Stone * 0.85f);
		Glow = AddPart(Dungeon::CylinderPath, FVector(0.f, 0.f, 123.f), FVector(50.f, 50.f, 3.f), Stone * 0.7f);
		break;
	}

	default:
		break;
	}
}

void ADungeonInteractable::TickChest(float Now)
{
	const bool bSealed = !bUsed && Room.IsValid() && !Room->AreChestsUnsealed();
	if (Seal)
	{
		Seal->SetVisibility(bSealed);
	}
	if (bMimic && Glow)
	{
		// The only tell: it breathes. Very slowly, very slightly.
		const float Breath = 1.f + 0.014f * FMath::Sin(Now * 1.3f);
		Glow->SetRelativeScale3D(FVector(0.7f * Breath, 1.1f, 0.56f * Breath));
	}
	if (bUsed && LidPivot && LidAngle < 105.f)
	{
		LidAngle = FMath::Min(105.f, LidAngle + 260.f * GetWorld()->GetDeltaSeconds());
		LidPivot->SetRelativeRotation(FRotator(LidAngle, 0.f, 0.f));
	}
}

void ADungeonInteractable::SetPlateColor(int32 Plate, const FLinearColor& Color)
{
	if (Plates.IsValidIndex(Plate) && Plates[Plate])
	{
		Dungeon::ApplyColor(Plates[Plate], Color);
	}
}

void ADungeonInteractable::TickRunePlates(float Now)
{
	if (RuneState == ERuneState::Done)
	{
		return;
	}
	const FLinearColor Dim = Dungeon::Opaque(Tint * 1.07f);
	const FLinearColor Lit(0.35f, 0.6f, 1.f);
	const FLinearColor Held(0.4f, 0.95f, 0.6f);
	const FLinearColor Wrong(1.f, 0.25f, 0.2f);

	// Which plate (if any) is the player standing on? React only when stepping onto one.
	int32 Underfoot = INDEX_NONE;
	ADungeonCharacter* Player = Cast<ADungeonCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (Player && FMath::Abs(Player->GetActorLocation().Z - GetActorLocation().Z) < 200.f)
	{
		for (int32 i = 0; i < PlateOffsets.Num(); ++i)
		{
			if (FVector::Dist2D(Player->GetActorLocation(), GetActorLocation() + PlateOffsets[i]) < 65.f)
			{
				Underfoot = i;
			}
		}
	}
	const bool bStepped = Underfoot != INDEX_NONE && Underfoot != PlateUnderfoot;
	PlateUnderfoot = Underfoot;
	const bool bBusy = Room.IsValid() && Room->IsInCombat();

	switch (RuneState)
	{
	case ERuneState::Idle:
		if (bStepped && !bBusy)
		{
			RuneOrder = { 0, 1, 2, 3 };
			for (int32 i = RuneOrder.Num() - 1; i > 0; --i)
			{
				RuneOrder.Swap(i, FMath::RandRange(0, i));
			}
			RuneState = ERuneState::Demo;
			RuneTimer = Now;
			RuneProgress = INDEX_NONE;
		}
		break;

	case ERuneState::Demo:
	{
		// Each plate glows in turn, then the plates wait for you.
		const float T = Now - RuneTimer - 0.6f;
		const int32 Step = T < 0.f ? INDEX_NONE : FMath::FloorToInt(T / 0.75f);
		for (int32 i = 0; i < Plates.Num(); ++i)
		{
			const bool bOn = Step >= 0 && Step < RuneOrder.Num() && RuneOrder[Step] == i && FMath::Fmod(T, 0.75f) < 0.5f;
			SetPlateColor(i, bOn ? Lit : Dim);
		}
		if (Step >= 0 && Step < RuneOrder.Num() && Step != RuneProgress)
		{
			RuneProgress = Step;   // reused during the demo to remember which note last sounded
			Delve::Sfx(this, ESfx::RuneTone, GetActorLocation() + PlateOffsets[RuneOrder[Step]], 1.f, RuneOrder[Step]);
		}
		if (Step >= RuneOrder.Num())
		{
			RuneState = ERuneState::Input;
			RuneProgress = 0;
		}
		break;
	}

	case ERuneState::Input:
		if (bStepped && !bBusy)
		{
			if (Underfoot == RuneOrder[RuneProgress])
			{
				SetPlateColor(Underfoot, Held);
				Delve::Sfx(this, ESfx::RuneTone, GetActorLocation() + PlateOffsets[Underfoot], 1.f, Underfoot);
				if (++RuneProgress == RuneOrder.Num())
				{
					RuneState = ERuneState::Done;
					bUsed = true;
					for (int32 i = 0; i < Plates.Num(); ++i)
					{
						SetPlateColor(i, FLinearColor(1.f, 0.8f, 0.3f));
					}
					if (Room.IsValid())
					{
						Room->RevealVault(GetActorLocation() + PlateOffsets[0] * 0.5f, FMath::FRand() < 0.35f ? 2 : 1);
					}
					Player->AddMessage(TEXT("The plates flare gold. Stone grinds open nearby."), FLinearColor(1.f, 0.85f, 0.4f));
				}
			}
			else if (RuneProgress > 0 && Underfoot == RuneOrder[RuneProgress - 1])
			{
				// Still on the last correct plate - ignore.
			}
			else
			{
				for (int32 i = 0; i < Plates.Num(); ++i)
				{
					SetPlateColor(i, Wrong);
				}
				RuneState = ERuneState::Failed;
				RuneTimer = Now;
				Delve::Sfx(this, ESfx::RuneFail, GetActorLocation());
				if (Room.IsValid() && FMath::RandBool())
				{
					Room->RuneAmbush(Player->GetActorLocation());
					Player->AddMessage(TEXT("The runes shriek - something answers!"), FLinearColor(1.f, 0.45f, 0.35f));
				}
			}
		}
		break;

	case ERuneState::Failed:
		if (Now - RuneTimer > 1.5f)
		{
			for (int32 i = 0; i < Plates.Num(); ++i)
			{
				SetPlateColor(i, Dim);
			}
			RuneState = ERuneState::Idle;
		}
		break;

	default:
		break;
	}
}

void ADungeonInteractable::AddPropParts(const DelveProps::FProp& Prop, const FVector& Offset)
{
	for (const DelveProps::FPart& P : Prop.Parts)
	{
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
		Part->SetMobility(EComponentMobility::Movable);
		Part->SetStaticMesh(Dungeon::LoadMesh(DelveProps::MeshPath(P.Shape)));
		Part->SetupAttachment(PartParent ? PartParent.Get() : Root.Get());
		Part->SetRelativeLocation(P.Location + Offset);
		Part->SetRelativeRotation(P.Rotation);
		Part->SetRelativeScale3D(P.Size / 100.f);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		Part->RegisterComponent();
		Dungeon::ApplySurface(Part, Dungeon::Opaque(P.Color), P.Surface);
		Parts.Add(Part);
		if (DelveProps::IsLivingFlame(P))
		{
			FFlamePart& F = FlameParts.AddDefaulted_GetRef();
			F.Part = Part;
			F.Rest = FTransform(P.Rotation, P.Location + Offset, P.Size / 100.f);
			F.bSpark = DelveProps::IsSpark(P);
			F.Phase = FMath::FRand();
		}
	}
}

void ADungeonInteractable::TickTorch(float Now)
{
	// Shown with its room: hidden (light and all) whenever the room is, as the room's own torches are.
	const ADungeonRoom* Home = Room.Get();
	const bool bShown = !Home || !Home->IsHidden();
	if (IsHidden() == bShown)
	{
		SetActorHiddenInGame(!bShown);
	}
	if (!bShown)
	{
		return;
	}
	for (const FFlamePart& F : FlameParts)
	{
		if (UStaticMeshComponent* Part = F.Part.Get())
		{
			const FTransform T = DelveProps::AnimateFlame(F.Rest, F.bSpark, F.Phase, Now);
			Part->SetRelativeLocationAndRotation(T.GetLocation(), T.Rotator());
			Part->SetRelativeScale3D(T.GetScale3D());
		}
	}
	// The light flickers as the room's torches do.
	if (Lights.Num() && Lights[0])
	{
		const float Seed = 0.37f;
		const float Flicker = 0.88f + 0.07f * FMath::Sin(Now * 7.3f + Seed) + 0.04f * FMath::Sin(Now * 17.9f + Seed * 2.3f) + FMath::FRandRange(-0.02f, 0.02f);
		Lights[0]->SetIntensity(TorchBase * Flicker);
	}
}

void ADungeonInteractable::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Now = GetWorld()->GetTimeSeconds();
	if (Kind == EInteractKind::LeverTorch)
	{
		TickTorch(Now);
		return;
	}
	if (Kind == EInteractKind::Chest)
	{
		TickChest(Now);
		return;
	}
	if (Kind == EInteractKind::RunePlates)
	{
		TickRunePlates(Now);
		return;
	}
	if (!Glow)
	{
		return;
	}
	if (Kind == EInteractKind::BuriedCache)
	{
		// A tiny glint for a fraction of a second every few seconds.
		Glow->SetVisibility(FMath::Fmod(Now + RuneTimer, 6.5f) < 0.18f);
		return;
	}
	if (Kind == EInteractKind::TrialPlinth)
	{
		const bool bRunning = bUsed && Room.IsValid() && Room->IsTrialActive();
		Glow->SetRelativeScale3D(FVector(bRunning ? 0.5f + 0.06f * FMath::Sin(Now * 8.f) : 0.5f, bRunning ? 0.5f + 0.06f * FMath::Sin(Now * 8.f) : 0.5f, 0.03f));
		return;
	}
	if (Kind == EInteractKind::Portal)
	{
		const float Pulse = 1.f + 0.05f * FMath::Sin(Now * 3.f);
		Glow->SetRelativeScale3D(FVector(3.2f * Pulse, 3.2f * Pulse, 0.1f));
		Glow->AddLocalRotation(FRotator(0.f, 40.f * DeltaSeconds, 0.f));
	}
	else if (Kind == EInteractKind::Shrine && !bUsed)
	{
		Glow->SetRelativeLocation(FVector(0.f, 0.f, 190.f + 12.f * FMath::Sin(Now * 2.f)));
	}
}

FString ADungeonInteractable::GetPrompt(const ADungeonCharacter* Player) const
{
	switch (Kind)
	{
	case EInteractKind::Inn:         return TEXT("[E]  Talk to Innkeeper Maren");
	case EInteractKind::Merchant:    return TEXT("[E]  Trade with Osk");
	case EInteractKind::Trader:      return TEXT("[E]  Trade with the wanderer");
	case EInteractKind::Blacksmith:  return TEXT("[E]  Talk to Smith Hadda");
	case EInteractKind::Banker:      return TEXT("[E]  Open your strongbox with Banker Ilse");
	case EInteractKind::Enchanter:
		return Player && DelveEnchanter::IsComplete(Player->GetBenchPieces()) ? FString(TEXT("[E]  Work at the Enchanter's Bench"))
			: FString::Printf(TEXT("[E]  Look over the old bench  (%d of %d tools)"), Player ? DelveEnchanter::Count(Player->GetBenchPieces()) : 0, DelveEnchanter::NumPieces);
	case EInteractKind::DungeonGate: return TEXT("[E]  Approach the Shifting Dungeon");
	case EInteractKind::LootPile:
		if (bUsed) return FString();
		return LootItems.Num() == 0 && LootDraughts > 0
			? FString::Printf(TEXT("[E]  Gather the hoard  (%d draught%s)"), LootDraughts, LootDraughts > 1 ? TEXT("s") : TEXT(""))
			: FString::Printf(TEXT("[E]  Gather the hoard  (%d items)"), LootItems.Num());
	case EInteractKind::Portal:      return TEXT("[E]  Return to town  (this dungeon will be lost)");
	case EInteractKind::Shrine:      return bUsed ? TEXT("The shrine has gone quiet") : TEXT("[E]  Pray at the shrine");
	case EInteractKind::Chest:
		if (bUsed) return FString();
		return Room.IsValid() && !Room->AreChestsUnsealed() ? TEXT("Sealed  -  clear the chamber first") : TEXT("[E]  Open the chest");
	case EInteractKind::FallenDelver:
		if (bUsed) return FString();
		return Room.IsValid() && !Room->AreChestsUnsealed() ? TEXT("Clear the chamber first") : TEXT("[E]  Search the fallen delver");
	case EInteractKind::LeverTorch:  return bUsed ? FString() : TEXT("[E]  Examine the torch");
	case EInteractKind::BuriedCache: return bUsed ? FString() : TEXT("[E]  Dig here");
	case EInteractKind::TrialPlinth:
		return (!bUsed && Room.IsValid() && Room->AreChestsUnsealed()) ? TEXT("[E]  Touch the plinth") : FString();
	case EInteractKind::RunePlates:  return FString();
	case EInteractKind::Stairs:
	{
		const ADungeonGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ADungeonGameMode>() : nullptr;
		const int32 NextFloor = GM ? GM->GetFloor() + 1 : 2;
		if (Route.IsSet() && EnemyCatalog::Themes().IsValidIndex(Route.Theme))
		{
			return FString::Printf(TEXT("[E]  Descend to floor %d: %s"), NextFloor, *EnemyCatalog::Themes()[Route.Theme].Name);
		}
		return FString::Printf(TEXT("[E]  Descend to floor %d"), NextFloor);
	}
	}
	return FString();
}

void ADungeonInteractable::Interact(ADungeonCharacter* Player)
{
	if (!Player)
	{
		return;
	}
	ADungeonGameMode* GM = GetWorld()->GetAuthGameMode<ADungeonGameMode>();

	switch (Kind)
	{
	case EInteractKind::Inn:         Player->OpenMenu(EDelveMenu::Inn); break;
	case EInteractKind::Merchant:    Player->OpenMenu(EDelveMenu::Merchant); break;
	case EInteractKind::Trader:      Player->OpenMenu(EDelveMenu::Trader); break;
	case EInteractKind::Blacksmith:  Player->OpenMenu(EDelveMenu::Blacksmith); break;
	case EInteractKind::Banker:      Player->OpenMenu(EDelveMenu::Bank); break;
	case EInteractKind::DungeonGate: Player->OpenMenu(EDelveMenu::Gate); break;

	case EInteractKind::Enchanter:
		if (DelveEnchanter::IsComplete(Player->GetBenchPieces()))
		{
			Player->OpenMenu(EDelveMenu::Enchanter);
		}
		else
		{
			const int32 Missing = DelveEnchanter::NumPieces - DelveEnchanter::Count(Player->GetBenchPieces());
			Player->AddMessage(FString::Printf(TEXT("An enchanter's bench, long cold. Its tools were lost below: %d of %d are still missing."), Missing, DelveEnchanter::NumPieces),
				FLinearColor(0.75f, 0.6f, 1.f));
		}
		break;

	case EInteractKind::LootPile:
		if (!bUsed)
		{
			// Take what fits; anything left stays in the hoard for later.
			TArray<FItemData> Leftovers;
			LootDraughts = Player->GatherLoot(LootItems, LootGold, LootDraughts, Leftovers);
			LootItems = Leftovers;
			LootGold = 0;
			if (LootItems.Num() == 0 && LootDraughts == 0)
			{
				bUsed = true;
				Destroy();
			}
		}
		break;

	case EInteractKind::Stairs:
		if (GM)
		{
			GM->ChooseStairs(RouteIndex);   // (a plain stairwell, RouteIndex none, just goes down)
		}
		break;

	case EInteractKind::Portal:
		if (GM)
		{
			GM->RequestReturnToTown();
		}
		break;

	case EInteractKind::Chest:
		if (bUsed || !Room.IsValid())
		{
			break;
		}
		if (!Room->AreChestsUnsealed())
		{
			Player->AddMessage(TEXT("The seal holds fast. Clear the chamber first."), FLinearColor(1.f, 0.6f, 0.4f));
			Delve::Sfx(this, ESfx::ChestSealed, GetActorLocation());
			break;
		}
		bUsed = true;
		if (bMimic)
		{
			Player->AddMessage(TEXT("The chest lunges at you - it's a Mimic!"), FLinearColor(1.f, 0.4f, 0.3f));
			Delve::Sfx(this, ESfx::MimicReveal, GetActorLocation(), 1.2f);
			Room->SpawnSecretFight(EnemyCatalog::Regular(EnemyCatalog::Mimic), GetActorLocation());
			Destroy();
			break;
		}
		Room->OpenChest(this, Tier);
		break;

	case EInteractKind::FallenDelver:
		if (bUsed || !Room.IsValid())
		{
			break;
		}
		if (!Room->AreChestsUnsealed())
		{
			Player->AddMessage(TEXT("Not with monsters about. Clear the chamber first."), FLinearColor(1.f, 0.6f, 0.4f));
			break;
		}
		bUsed = true;
		for (int32 i = GearFrom; i < Parts.Num(); ++i)
		{
			if (Parts[i])
			{
				Parts[i]->SetHiddenInGame(true);
			}
		}
		Room->SearchRemains(this);
		break;

	case EInteractKind::LeverTorch:
		if (!bUsed && Room.IsValid())
		{
			bUsed = true;
			if (LidPivot)
			{
				LidPivot->SetRelativeRotation(FRotator(-35.f, 0.f, 0.f));
			}
			Player->AddMessage(TEXT("The torch tilts with a click. Stone grinds somewhere nearby..."), FLinearColor(1.f, 0.85f, 0.5f));
			Delve::Sfx(this, ESfx::LeverClick, GetActorLocation());
			FVector Front = GetActorLocation() + GetActorForwardVector() * 450.f;
			Front.Z = Room->GetActorLocation().Z;
			Room->RevealVault(Front, FMath::FRand() < 0.3f ? 2 : 1);
		}
		break;

	case EInteractKind::BuriedCache:
		if (!bUsed)
		{
			Player->StartDig(this);
		}
		break;

	case EInteractKind::RunePlates:
		break; // stepped on, never "used"

	case EInteractKind::TrialPlinth:
		if (!bUsed && Room.IsValid() && Room->AreChestsUnsealed())
		{
			bUsed = true;
			if (Glow)
			{
				Dungeon::ApplyColor(Glow, FLinearColor(1.f, 0.8f, 0.3f));
			}
			AddLight(FVector(0.f, 0.f, 170.f), FLinearColor(1.f, 0.8f, 0.4f), 250.f, 800.f);
			Room->StartTrial(this);
		}
		break;

	case EInteractKind::Shrine:
		if (!bUsed)
		{
			bUsed = true;
			Player->ReceiveBlessing();
			if (Glow)
			{
				Dungeon::ApplyColor(Glow, FLinearColor(0.3f, 0.3f, 0.3f));
			}
			for (UPointLightComponent* Light : Lights)
			{
				if (Light)
				{
					Light->SetIntensity(40.f);
				}
			}
		}
		break;
	}
}

void ADungeonInteractable::CompleteDig(ADungeonCharacter* Player)
{
	if (bUsed || Kind != EInteractKind::BuriedCache)
	{
		return;
	}
	bUsed = true;
	if (Player)
	{
		Player->AddMessage(TEXT("Your fingers close on a buried cache!"), FLinearColor(1.f, 0.85f, 0.4f));
	}
	if (Room.IsValid())
	{
		Room->DigUpCache(GetActorLocation());
	}
	Destroy();
}
