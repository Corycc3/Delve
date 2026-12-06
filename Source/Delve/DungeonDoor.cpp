#include "DungeonDoor.h"
#include "DungeonRoom.h"
#include "DungeonTypes.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"
#include "ProceduralMeshComponent.h"
#include "DelveKeys.h"
#include "DelveAudio.h"
#include "EnemyCatalog.h"
#include "Components/InstancedStaticMeshComponent.h"

ADungeonDoor::ADungeonDoor()
{
	PrimaryActorTick.bCanEverTick = true;    // only while the doors are swinging
	PrimaryActorTick.bStartWithTickEnabled = false;

	Blocker = CreateDefaultSubobject<UBoxComponent>(TEXT("Blocker"));
	Blocker->SetMobility(EComponentMobility::Movable);
	Blocker->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	RootComponent = Blocker;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));

	HingeL = CreateDefaultSubobject<USceneComponent>(TEXT("HingeL"));
	HingeL->SetupAttachment(Blocker);
	HingeR = CreateDefaultSubobject<USceneComponent>(TEXT("HingeR"));
	HingeR->SetupAttachment(Blocker);

	// A glowing block in the key's colour, set into the gate like a seal.
	LockMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LockMesh"));
	LockMesh->SetupAttachment(Blocker);
	LockMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (CubeMesh.Succeeded())
	{
		LockMesh->SetStaticMesh(CubeMesh.Object);
	}
}

void ADungeonDoor::Setup(ADungeonRoom* InRoomA, ADungeonRoom* InRoomB, int32 InKeyIndex)
{
	using namespace Dungeon;

	RoomA = InRoomA;
	RoomB = InRoomB;
	KeyIndex = InKeyIndex;
	bLocked = InKeyIndex != INDEX_NONE;

	// The gate fills the archway in both rooms' walls (the actor is turned to face through it).
	const FVector Extent(WallThickness, DoorWidth * 0.5f, DoorHeight * 0.5f);

	Blocker->SetBoxExtent(Extent);
	const ADungeonRoom* Into = RoomB.IsValid() ? RoomB.Get() : RoomA.Get();
	const int32 Theme = Into ? Into->GetThemeIndex() : 0;
	BuildLeaves(EnemyCatalog::Themes().IsValidIndex(Theme) ? EnemyCatalog::Themes()[Theme].Name : FString());

	// The seal: a dark iron plate through the gate, standing proud of both faces, with the key's design
	// raised on it in its own colour - so the gate says which key it wants by shape as well as colour.
	const FVector SealSize(Extent.X * 2.f + 16.f, 80.f, 150.f);
	LockMesh->SetRelativeScale3D(SealSize / 100.f);
	LockMesh->SetRelativeLocation(FVector(0.f, 0.f, 20.f));

	if (bLocked)
	{
		ApplySurface(LockMesh, FLinearColor(0.07f, 0.065f, 0.06f), DelveSurfaces::ESurface::Metal);

		Emblem = NewObject<UProceduralMeshComponent>(this);
		Emblem->SetupAttachment(Blocker);
		Emblem->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Emblem->RegisterComponent();
		TArray<FVector> Vertices, Normals;
		TArray<int32> Triangles;
		// The key is 40 cm long; the emblem 130 cm, upright, bow at the top.
		DelveKeys::BuildSolid(KeyIndex, 3.25f, 3.f, Vertices, Triangles, Normals);
		const int32 One = Vertices.Num();
		// Two copies, one proud of each face. (Built in the key's own plane, then turned to face out.)
		TArray<FVector> Both, BothNormals;
		TArray<int32> BothTriangles = Triangles;
		const float FaceOut = SealSize.X * 0.5f + 1.5f;
		for (int32 Face = 0; Face < 2; ++Face)
		{
			const float Sign = Face == 0 ? 1.f : -1.f;
			for (int32 v = 0; v < One; ++v)
			{
				// Key X (shank) runs down the gate, key Y across it, key Z (thickness) out of the face.
				const FVector& K = Vertices[v];
				Both.Add(FVector(Sign * (FaceOut + K.Z), K.Y * Sign, 20.f - K.X));
				const FVector& KN = Normals[v];
				BothNormals.Add(FVector(Sign * KN.Z, KN.Y * Sign, -KN.X));
			}
			if (Face == 1)
			{
				for (int32 t : Triangles) BothTriangles.Add(t + One);
			}
		}
		Emblem->CreateMeshSection(0, Both, BothTriangles, BothNormals, TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), false);
		ApplySurface(Emblem, Opaque(KeyIron(KeyIndex) * 1.6f), DelveSurfaces::ESurface::Metal);
	}

	Openness = TargetOpenness = bLocked ? 0.f : 1.f;   // doors start open, locked ones shut
	PoseLeaves();
	Refresh();
	bReady = true;
}

void ADungeonDoor::Refresh()
{
	const bool bCombat = (RoomA.IsValid() && RoomA->IsInCombat()) || (RoomB.IsValid() && RoomB->IsInCombat());
	const bool bClosed = bLocked || bCombat;

	Blocker->SetCollisionEnabled(bClosed ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	LockMesh->SetVisibility(bLocked);
	const float Target = bClosed ? 0.f : 1.f;
	if (Target != TargetOpenness || Openness != Target)
	{
		if (bReady && Target != TargetOpenness)
		{
			// Each pair of doors is heard where it is: a slam when a fight seals the room, a long creak
			// as they swing open again.
			const FVector Where = GetActorLocation() + GetActorForwardVector() * 60.f;
			Delve::Sfx(this, Target > 0.5f ? ESfx::DoorCreak : ESfx::DoorSlam, Where, Target > 0.5f ? 0.8f : 1.f);
		}
		TargetOpenness = Target;
		SetActorTickEnabled(true);   // swing until they get there
	}
	if (Emblem)
	{
		Emblem->SetVisibility(bLocked);
	}
}

void ADungeonDoor::Unlock()
{
	bLocked = false;
	Refresh();
}

ADungeonDoor::FDoorLook ADungeonDoor::LookFor(const FString& Name)
{
	FDoorLook L;
	L.Wood = FLinearColor(0.26f, 0.16f, 0.085f);
	L.DarkWood = FLinearColor(0.17f, 0.105f, 0.06f);
	L.Iron = FLinearColor(0.11f, 0.11f, 0.12f);
	if (Name.Contains(TEXT("Crypt"))) { L.Wood = FLinearColor(0.2f, 0.16f, 0.12f); L.DarkWood = FLinearColor(0.12f, 0.1f, 0.08f); L.Iron = FLinearColor(0.15f, 0.09f, 0.06f); }   // grey with age, rusted
	else if (Name.Contains(TEXT("Fungal"))) { L.Wood = FLinearColor(0.14f, 0.12f, 0.07f); L.DarkWood = FLinearColor(0.08f, 0.07f, 0.04f); L.bMoss = true; }                       // rotting, mossy
	else if (Name.Contains(TEXT("Rat"))) { L.Wood = FLinearColor(0.25f, 0.17f, 0.09f); L.bBroken = true; }                                                                      // patched and gnawed
	else if (Name.Contains(TEXT("Ember"))) { L.Wood = FLinearColor(0.07f, 0.045f, 0.032f); L.DarkWood = FLinearColor(0.04f, 0.026f, 0.02f); L.Iron = FLinearColor(0.07f, 0.065f, 0.065f); L.bHeavyIron = true; }   // scorched, iron-clad
	else if (Name.Contains(TEXT("Frost"))) { L.Wood = FLinearColor(0.3f, 0.3f, 0.32f); L.DarkWood = FLinearColor(0.18f, 0.19f, 0.22f); L.Iron = FLinearColor(0.35f, 0.4f, 0.46f); L.bIcicles = true; }   // rimed with frost
	else if (Name.Contains(TEXT("Flooded"))) { L.Wood = FLinearColor(0.12f, 0.11f, 0.085f); L.DarkWood = FLinearColor(0.07f, 0.065f, 0.05f); L.Iron = FLinearColor(0.12f, 0.16f, 0.13f); L.bAlgae = true; }   // waterlogged
	else if (Name.Contains(TEXT("Ossuary"))) { L.Wood = FLinearColor(0.22f, 0.17f, 0.12f); L.bBoneStuds = true; }                                                              // studded with bone
	else if (Name.Contains(TEXT("Crystal"))) { L.Wood = FLinearColor(0.13f, 0.09f, 0.15f); L.DarkWood = FLinearColor(0.07f, 0.05f, 0.09f); L.Iron = FLinearColor(0.3f, 0.22f, 0.12f); }   // dark wood, bronze fittings
	else if (Name.Contains(TEXT("Cultist"))) { L.Wood = FLinearColor(0.08f, 0.04f, 0.04f); L.DarkWood = FLinearColor(0.05f, 0.025f, 0.025f); L.Iron = FLinearColor(0.1f, 0.06f, 0.06f); L.bSigil = true; }   // blackened, a painted sigil
	else if (Name.Contains(TEXT("Overgrown"))) { L.Wood = FLinearColor(0.22f, 0.17f, 0.11f); L.bVines = true; }                                                                // ivy across it
	else if (Name.Contains(TEXT("Engine"))) { L.Wood = FLinearColor(0.2f, 0.13f, 0.07f); L.DarkWood = FLinearColor(0.12f, 0.08f, 0.045f); L.Iron = FLinearColor(0.13f, 0.12f, 0.11f); L.bHeavyIron = true; L.bGears = true; }   // oak, iron-plated, an iron cog wheel
	else if (Name.Contains(TEXT("Gloam"))) { L.Wood = FLinearColor(0.05f, 0.045f, 0.045f); L.DarkWood = FLinearColor(0.03f, 0.028f, 0.028f); L.Iron = FLinearColor(0.32f, 0.33f, 0.36f); }   // black, pale silver iron
	else if (Name.Contains(TEXT("Petrified"))) { L.Wood = FLinearColor(0.46f, 0.44f, 0.4f); L.DarkWood = FLinearColor(0.32f, 0.3f, 0.27f); L.Iron = FLinearColor(0.7f, 0.52f, 0.18f); L.bStone = true; }   // turned to stone, gilt
	else if (Name.Contains(TEXT("Heartstone"))) { L.Wood = FLinearColor(0.16f, 0.05f, 0.045f); L.DarkWood = FLinearColor(0.09f, 0.025f, 0.025f); L.Iron = FLinearColor(0.12f, 0.07f, 0.06f); L.bVeins = true; }   // dark red, veined
	else if (Name.Contains(TEXT("Unmade"))) { L.Wood = FLinearColor(0.2f, 0.19f, 0.23f); L.DarkWood = FLinearColor(0.12f, 0.11f, 0.14f); L.Iron = FLinearColor(0.2f, 0.26f, 0.24f); L.bBroken = true; }   // faded, coming apart
	return L;
}

void ADungeonDoor::BuildLeaves(const FString& ThemeName)
{
	using namespace Dungeon;
	// Made once, in the leaves' own space: the hinge at the origin, the leaf running along +Y (the left
	// leaf; the right is mirrored), its foot on the floor, the side facing back into the first room at -X.
	if (LeafParts.Num())
	{
		return;
	}
	const float Half = DoorWidth * 0.5f;
	const float Leaf = Half - 3.f;                        // a hair's gap where the two meet
	const float Height = DoorHeight - 6.f;
	constexpr float Thick = 9.f;
	const FDoorLook Look = LookFor(ThemeName);
	const FLinearColor Oak = Look.Wood, DarkOak = Look.DarkWood, Iron = Look.Iron;
	// The hinges stand just inside the next room, in front of its wall (the doorway's far face).
	const float HingeX = WallThickness * 0.5f + 14.f;      // clear of the skirting along the wall
	HingeL->SetRelativeLocation(FVector(HingeX, -Half, -DoorHeight * 0.5f));
	HingeR->SetRelativeLocation(FVector(HingeX, Half, -DoorHeight * 0.5f));

	for (int32 Side = 0; Side < 2; ++Side)
	{
		USceneComponent* Hinge = Side == 0 ? HingeL.Get() : HingeR.Get();
		const float S = Side == 0 ? 1.f : -1.f;           // the right leaf runs along -Y
		auto Make = [&](const TCHAR* Mesh)
		{
			UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
			C->SetMobility(EComponentMobility::Movable);
			C->SetStaticMesh(LoadMesh(Mesh));
			C->SetupAttachment(Hinge);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);   // the blocker does the blocking
			C->RegisterComponent();
			LeafParts.Add(C);
			PartSide.Add(Side);
			PartMesh.Add(Mesh == CubePath ? 0 : Mesh == CylinderPath ? 1 : Mesh == SpherePath ? 2 : 3);
			PartColor.Add(FLinearColor::White);
			PartSurface.Add(0);
			return C;
		};
		UInstancedStaticMeshComponent* Planks = Make(CubePath);
		UInstancedStaticMeshComponent* Battens = Make(CubePath);
		UInstancedStaticMeshComponent* Irons = Make(CubePath);
		UInstancedStaticMeshComponent* Rounds = Make(CylinderPath);
		auto Paint = [&](UInstancedStaticMeshComponent* C, const FLinearColor& Color, DelveSurfaces::ESurface Surface)
		{
			ApplySurface(C, Color, Surface, 0, false, false);
			const int32 Index = LeafParts.IndexOfByKey(C);
			if (Index != INDEX_NONE)
			{
				PartColor[Index] = Color;
				PartSurface[Index] = static_cast<int32>(Surface);
			}
		};
		auto Box = [](UInstancedStaticMeshComponent* C, const FVector& At, const FVector& Size, const FRotator& R = FRotator::ZeroRotator)
		{
			C->AddInstance(FTransform(R, At, Size / 100.f));
		};

		// Five upright oak planks, each a slightly different width, with thin dark joints between.
		const int32 Count = 5;
		float Y = 0.f;
		const int32 Gnawed = Look.bBroken ? FMath::RandRange(0, Count - 1) : INDEX_NONE;
		for (int32 k = 0; k < Count; ++k)
		{
			const float W = (k == Count - 1) ? Leaf - Y : Leaf / Count * FMath::FRandRange(0.9f, 1.1f);
			if (k == Gnawed)
			{
				// A plank broken off short at the foot (gnawed through), the dark backing showing below.
				const float Gone = FMath::FRandRange(30.f, 70.f);
				Box(Planks, FVector(0.f, S * (Y + W * 0.5f), Gone + (Height - Gone) * 0.5f), FVector(Thick, W - 1.2f, Height - Gone));
			}
			else
			{
				Box(Planks, FVector(0.f, S * (Y + W * 0.5f), Height * 0.5f), FVector(Thick, W - 1.2f, Height - FMath::FRandRange(0.f, 3.f)));
			}
			Y += W;
		}
		Box(Battens, FVector(0.f, S * Leaf * 0.5f, Height * 0.5f), FVector(Thick * 0.6f, Leaf - 2.f, Height - 2.f));   // the dark backing that shows in the joints
		// On the next room's face: two cross battens and a diagonal brace (the classic ledged-and-braced door).
		for (float Z : { Height * 0.16f, Height * 0.84f })
		{
			Box(Battens, FVector(Thick * 0.5f + 2.5f, S * Leaf * 0.5f, Z), FVector(5.f, Leaf - 12.f, 22.f));
		}
		const float Rise = Height * 0.68f, Run = Leaf - 16.f;
		const float BraceAngle = FMath::RadiansToDegrees(FMath::Atan2(Rise, Run));
		Box(Battens, FVector(Thick * 0.5f + 2.5f, S * Leaf * 0.5f, Height * 0.5f), FVector(5.f, FMath::Sqrt(Rise * Rise + Run * Run), 18.f), FRotator(0.f, 0.f, S * BraceAngle));

		// On the first room's face: iron straps running from the hinge, ending in a fleur, studded (five on
		// the forge's iron-clad doors).
		TArray<float> Straps = { Height * 0.14f, Height * 0.5f, Height * 0.86f };
		if (Look.bHeavyIron) Straps = { Height * 0.1f, Height * 0.3f, Height * 0.5f, Height * 0.7f, Height * 0.9f };
		// Extras (moss, ice, paint, bone, ivy) get their own instanced meshes, made only when used.
		TMap<FString, UInstancedStaticMeshComponent*> Extras;
		auto Extra = [&](const TCHAR* MeshPath, const FLinearColor& Color, DelveSurfaces::ESurface Surface)
		{
			const FString Key = FString::Printf(TEXT("%s|%.3f|%.3f|%.3f"), MeshPath, Color.R, Color.G, Color.B);
			if (UInstancedStaticMeshComponent** Found = Extras.Find(Key))
			{
				return *Found;
			}
			UInstancedStaticMeshComponent* C = Make(MeshPath);
			Paint(C, Color, Surface);
			Extras.Add(Key, C);
			return C;
		};
		UInstancedStaticMeshComponent* Studs = Look.bBoneStuds ? Extra(SpherePath, FLinearColor(0.72f, 0.67f, 0.55f), DelveSurfaces::ESurface::Bone) : Irons;
		for (float Z : Straps)
		{
			const float L = Leaf * 0.86f;
			Box(Irons, FVector(-Thick * 0.5f - 1.2f, S * L * 0.5f, Z), FVector(2.4f, L, 11.f));
			Box(Irons, FVector(-Thick * 0.5f - 1.2f, S * (L + 4.f), Z), FVector(2.4f, 11.f, 11.f), FRotator(0.f, 0.f, 45.f));   // the pointed end
			for (float T = 14.f; T < L - 6.f; T += 26.f)
			{
				if (Look.bBoneStuds) Box(Studs, FVector(-Thick * 0.5f - 3.f, S * T, Z), FVector(5.f, 6.f, 6.f));     // knuckle-bone studs
				else Box(Irons, FVector(-Thick * 0.5f - 3.f, S * T, Z), FVector(3.f, 4.f, 4.f), FRotator(0.f, 0.f, 45.f));      // studs
			}
			Rounds->AddInstance(FTransform(FRotator::ZeroRotator, FVector(0.f, 0.f, Z), FVector(7.f, 7.f, 20.f) / 100.f));   // hinge knuckle
		}
		if (Look.bBoneStuds)
		{
			for (float Z : { Height * 0.16f, Height * 0.84f })
				for (float T = 20.f; T < Leaf - 14.f; T += 30.f)
					Box(Studs, FVector(Thick * 0.5f + 6.f, S * T, Z), FVector(5.f, 6.f, 6.f));
		}
		// Studs in rows down the meeting edge, and a ring pull on an iron plate on both faces.
		for (float Z = 30.f; Z < Height - 20.f; Z += 30.f)
		{
			Box(Irons, FVector(-Thick * 0.5f - 1.5f, S * (Leaf - 10.f), Z), FVector(3.f, 4.f, 4.f), FRotator(0.f, 0.f, 45.f));
		}
		for (float Face : { -1.f, 1.f })
		{
			const FVector Plate(Face * (Thick * 0.5f + 1.5f), S * (Leaf - 26.f), Height * 0.42f);
			Box(Irons, Plate, FVector(3.f, 18.f, 22.f));
			for (int32 k = 0; k < 10; ++k)   // the ring: ten short links round a circle hanging from the plate
			{
				const float A = k * 36.f;
				const FVector At = Plate + FVector(Face * 2.5f, FMath::Cos(FMath::DegreesToRadians(A)) * 8.f, -9.f + FMath::Sin(FMath::DegreesToRadians(A)) * 8.f);
				Rounds->AddInstance(FTransform(FRotator(0.f, 0.f, A), At, FVector(2.6f, 2.6f, 5.6f) / 100.f));
			}
		}
		// The floor's own touches.
		if (Look.bMoss || Look.bAlgae)
		{
			const FLinearColor Green = Look.bAlgae ? FLinearColor(0.08f, 0.14f, 0.07f) : FLinearColor(0.16f, 0.3f, 0.1f);
			UInstancedStaticMeshComponent* Moss = Extra(SpherePath, Green, DelveSurfaces::ESurface::Plain);
			const int32 Clumps = Look.bAlgae ? 14 : 9;
			for (int32 k = 0; k < Clumps; ++k)
			{
				const float Z = Look.bAlgae ? FMath::FRandRange(2.f, 40.f) : FMath::FRandRange(0.f, 1.f) * FMath::FRandRange(0.f, 1.f) * Height * 0.6f;
				for (float Face : { -1.f, 1.f })
					Moss->AddInstance(FTransform(FRotator::ZeroRotator, FVector(Face < 0.f ? -Thick * 0.5f - 0.5f : Thick * 0.5f + 0.5f, S * FMath::FRandRange(5.f, Leaf - 5.f), Z),
						FVector(4.f, FMath::FRandRange(14.f, 34.f), FMath::FRandRange(8.f, 20.f)) / 100.f));
			}
		}
		if (Look.bIcicles)
		{
			UInstancedStaticMeshComponent* Ice = Extra(TEXT("/Engine/BasicShapes/Cone.Cone"), FLinearColor(0.62f, 0.8f, 0.95f), DelveSurfaces::ESurface::Plain);
			for (float Face : { -1.f, 1.f })
			{
				const float FX = Face < 0.f ? -Thick * 0.5f - 1.f : Thick * 0.5f + 6.f;
				const float Under = Face < 0.f ? Height * 0.86f - 7.f : Height * 0.84f - 12.f;   // hanging under a strap or a batten
				for (float T = 12.f; T < Leaf - 6.f; T += FMath::FRandRange(12.f, 26.f))
				{
					const float L = FMath::FRandRange(8.f, 26.f);
					Ice->AddInstance(FTransform(FRotator(180.f, 0.f, 0.f), FVector(FX, S * T, Under - L * 0.5f), FVector(L * 0.25f, L * 0.25f, L) / 100.f));
				}
			}
			UInstancedStaticMeshComponent* Rime = Extra(CubePath, FLinearColor(0.7f, 0.82f, 0.92f), DelveSurfaces::ESurface::Plain);
			Box(Rime, FVector(0.f, S * Leaf * 0.5f, Height + 1.f), FVector(Thick + 2.f, Leaf, 3.f));
		}
		if (Look.bSigil && Side == 0)
		{
			// A ring painted across both leaves (half on each), a slash through it.
			UInstancedStaticMeshComponent* Sigil = Extra(CubePath, FLinearColor(0.45f, 0.03f, 0.03f), DelveSurfaces::ESurface::Plain);
			for (int32 k = 0; k < 24; ++k)
			{
				const float A = k * 15.f;
				const float Yc = Leaf + 3.f + FMath::Cos(FMath::DegreesToRadians(A)) * 70.f;
				if (Yc > Leaf) continue;   // the other half is on the right leaf
				for (float FX : { -Thick * 0.5f - 0.6f, Thick * 0.5f + 5.6f })
					Box(Sigil, FVector(FX, Yc, Height * 0.62f + FMath::Sin(FMath::DegreesToRadians(A)) * 70.f), FVector(1.f, 6.f, 19.f), FRotator(0.f, 0.f, -A));
			}
		}
		if (Look.bSigil && Side == 1)
		{
			UInstancedStaticMeshComponent* Sigil = Extra(CubePath, FLinearColor(0.45f, 0.03f, 0.03f), DelveSurfaces::ESurface::Plain);
			for (int32 k = 0; k < 24; ++k)
			{
				const float A = k * 15.f;
				const float Yc = -(Leaf + 3.f) + FMath::Cos(FMath::DegreesToRadians(A)) * 70.f;
				if (Yc < -Leaf) continue;
				for (float FX : { -Thick * 0.5f - 0.6f, Thick * 0.5f + 5.6f })
					Box(Sigil, FVector(FX, Yc, Height * 0.62f + FMath::Sin(FMath::DegreesToRadians(A)) * 70.f), FVector(1.f, 6.f, 19.f), FRotator(0.f, 0.f, -A));
			}
			for (float FX : { -Thick * 0.5f - 0.6f, Thick * 0.5f + 5.6f })
				Box(Sigil, FVector(FX, -Leaf * 0.3f, Height * 0.62f), FVector(1.f, 8.f, 150.f), FRotator(0.f, 0.f, 35.f));
		}
		if (Look.bVines)
		{
			UInstancedStaticMeshComponent* Stem = Extra(CylinderPath, FLinearColor(0.12f, 0.09f, 0.05f), DelveSurfaces::ESurface::Wood);
			UInstancedStaticMeshComponent* Leaves = Extra(SpherePath, FLinearColor(0.15f, 0.27f, 0.08f), DelveSurfaces::ESurface::Plain);
			float Z = Height * FMath::FRandRange(0.5f, 0.9f), Y0 = 0.f;
			while (Y0 < Leaf - 10.f)
			{
				const float L = FMath::FRandRange(30.f, 55.f), Drop = FMath::FRandRange(-20.f, 8.f);
				const float Ang = FMath::RadiansToDegrees(FMath::Atan2(Drop, L));
				for (float FX : { -Thick * 0.5f - 2.f, Thick * 0.5f + 6.5f })
				{
					Stem->AddInstance(FTransform(FRotator(0.f, 0.f, 90.f + S * -Ang), FVector(FX, S * (Y0 + L * 0.5f), Z + Drop * 0.5f), FVector(2.5f, 2.5f, L + 4.f) / 100.f));
					for (int32 k = 0; k < 3; ++k)
						Leaves->AddInstance(FTransform(FRotator::ZeroRotator, FVector(FX + (FX < 0.f ? -1.f : 1.f), S * (Y0 + FMath::FRandRange(0.f, L)), Z + FMath::FRandRange(-8.f, 8.f)), FVector(3.f, FMath::FRandRange(8.f, 13.f), FMath::FRandRange(6.f, 10.f)) / 100.f));
				}
				Y0 += L;
				Z += Drop;
			}
		}
		if (Look.bGears)
		{
			// A brass gear wheel bolted across the middle of each face.
			UInstancedStaticMeshComponent* Brass = Extra(CylinderPath, Iron, DelveSurfaces::ESurface::Metal);
			for (float Face : { -1.f, 1.f })
			{
				const float FX = Face < 0.f ? -Thick * 0.5f - 2.f : Thick * 0.5f + 7.f;
				const FVector C(FX, S * Leaf * 0.5f, Height * 0.55f);
				Brass->AddInstance(FTransform(FRotator(90.f, 0.f, 0.f), C, FVector(70.f, 70.f, 3.f) / 100.f));
				for (int32 k = 0; k < 14; ++k)
				{
					const float A = k * 360.f / 14.f;
					Brass->AddInstance(FTransform(FRotator(90.f, 0.f, 0.f), C + FVector(0.f, FMath::Cos(FMath::DegreesToRadians(A)) * 37.f, FMath::Sin(FMath::DegreesToRadians(A)) * 37.f), FVector(8.f, 8.f, 3.f) / 100.f));
				}
			}
		}
		if (Look.bVeins)
		{
			// Veins glowing across the planks, as if the door had grown into the rock.
			UInstancedStaticMeshComponent* Vein = Extra(CubePath, FLinearColor(0.9f, 0.12f, 0.08f), DelveSurfaces::ESurface::Flame);
			for (float Face : { -1.f, 1.f })
			{
				const float FX = Face < 0.f ? -Thick * 0.5f - 0.6f : Thick * 0.5f + 5.6f;
				float Yv = FMath::FRandRange(10.f, Leaf - 10.f), Zv = 5.f;
				while (Zv < Height - 30.f)
				{
					const float Step = FMath::FRandRange(25.f, 50.f), Drift = FMath::FRandRange(-20.f, 20.f);
					const float NY = FMath::Clamp(Yv + Drift, 6.f, Leaf - 6.f);
					const float Ang = FMath::RadiansToDegrees(FMath::Atan2(NY - Yv, Step));
					Box(Vein, FVector(FX, S * (Yv + NY) * 0.5f, Zv + Step * 0.5f), FVector(1.f, 4.f, FMath::Sqrt(Step * Step + (NY - Yv) * (NY - Yv)) + 2.f), FRotator(0.f, 0.f, -S * Ang));
					Yv = NY;
					Zv += Step;
				}
			}
		}
		Paint(Planks, Oak, Look.bStone ? DelveSurfaces::ESurface::Stone : DelveSurfaces::ESurface::Wood);
		Paint(Battens, DarkOak, Look.bStone ? DelveSurfaces::ESurface::Stone : DelveSurfaces::ESurface::Wood);
		Paint(Irons, Iron, DelveSurfaces::ESurface::Metal);
		Paint(Rounds, Iron, DelveSurfaces::ESurface::Metal);
	}
}

void ADungeonDoor::PoseLeaves()
{
	// Open, the leaves swing through into the next room and stand back against its wall.
	const float Ease = Openness * Openness * (3.f - 2.f * Openness);
	if (HingeL)
	{
		HingeL->SetRelativeRotation(FRotator(0.f, -OpenAngle * Ease, 0.f));
	}
	if (HingeR)
	{
		HingeR->SetRelativeRotation(FRotator(0.f, OpenAngle * Ease, 0.f));
	}
}

void ADungeonDoor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Heavy doors: they take their time opening, and slam shut.
	const float Speed = TargetOpenness > Openness ? 1.f / 1.1f : 1.f / 0.35f;
	Openness = FMath::FInterpConstantTo(Openness, TargetOpenness, DeltaSeconds, Speed);
	PoseLeaves();
	if (FMath::IsNearlyEqual(Openness, TargetOpenness))
	{
		Openness = TargetOpenness;
		PoseLeaves();
		SetActorTickEnabled(false);
	}
}
