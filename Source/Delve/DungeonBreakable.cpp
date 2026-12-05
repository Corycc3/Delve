#include "DungeonBreakable.h"
#include "DungeonGameMode.h"
#include "DungeonCharacter.h"
#include "DungeonRoom.h"
#include "DungeonTypes.h"
#include "DelveAudio.h"
#include "DungeonFX.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"

ADungeonBreakable::ADungeonBreakable()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;
}

UStaticMeshComponent* ADungeonBreakable::AddPart(const FVector& Location, const FVector& PartSize, const FLinearColor& PartColor, bool bCollide, const FRotator& Rotation, bool bSphere)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
	Part->SetMobility(EComponentMobility::Movable);
	Part->SetStaticMesh(Dungeon::LoadMesh(bSphere ? Dungeon::SpherePath : Dungeon::CubePath));
	Part->SetupAttachment(Root);
	Part->SetRelativeLocation(Location);
	Part->SetRelativeRotation(Rotation);
	Part->SetRelativeScale3D(PartSize / 100.f);
	if (bCollide)
	{
		Part->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	}
	else
	{
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	Part->RegisterComponent();
	Dungeon::ApplyColor(Part, PartColor);
	Parts.Add(Part);
	return Part;
}

void ADungeonBreakable::Init(EBreakableKind InKind, ADungeonRoom* InRoom, const FVector& InSize, const FLinearColor& InColor)
{
	Kind = InKind;
	Room = InRoom;
	Size = InSize;
	Color = InColor;

	switch (Kind)
	{
	case EBreakableKind::Pot:
		AddPart(FVector::ZeroVector, Size, Color, true, FRotator::ZeroRotator, true);
		AddPart(FVector(0.f, 0.f, Size.Z * 0.5f), FVector(Size.X * 0.55f, Size.Y * 0.55f, 10.f), Color * 0.8f, false);
		break;
	case EBreakableKind::Crate:
		AddPart(FVector::ZeroVector, Size, Color, true, FRotator(0.f, FMath::FRandRange(-20.f, 20.f), 0.f));
		AddPart(FVector::ZeroVector, Size + FVector(2.f, 2.f, -Size.Z * 0.7f), Color * 0.7f, false);
		break;
	case EBreakableKind::CrackedWall:
	{
		// Same colour as the wall. A couple of hairline cracks, just slightly darker, are the only giveaway.
		AddPart(FVector::ZeroVector, Size, Color, true);
		const bool bAlongY = Size.Y > Size.X;
		const float Face = (bAlongY ? Size.X : Size.Y) * 0.5f + 0.6f;
		const FLinearColor Crack = Dungeon::Opaque(Color * 0.82f);
		for (int32 i = 0; i < 3; ++i)
		{
			const float Along = FMath::FRandRange(-120.f, 120.f);
			const float Height = FMath::FRandRange(-160.f, 80.f);
			const FRotator Tilt(0.f, 0.f, FMath::FRandRange(-60.f, 60.f));
			for (float Side : { 1.f, -1.f })
			{
				const FVector Location = bAlongY ? FVector(Side * Face, Along, Height) : FVector(Along, Side * Face, Height);
				const FVector CrackSize = bAlongY ? FVector(1.f, 3.f, FMath::FRandRange(50.f, 110.f)) : FVector(3.f, 1.f, FMath::FRandRange(50.f, 110.f));
				AddPart(Location, CrackSize, Crack, false, bAlongY ? Tilt : FRotator(Tilt.Roll, 0.f, 0.f));
			}
		}
		break;
	}
	}
}

float ADungeonBreakable::GetHitRadius() const
{
	switch (Kind)
	{
	case EBreakableKind::Pot:   return 40.f;
	case EBreakableKind::Crate: return 55.f;
	default:                    return 200.f;
	}
}

bool ADungeonBreakable::ReceiveHit(bool bHeavy, ADungeonCharacter* Player)
{
	if (bBroken)
	{
		return false;
	}
	if (Kind == EBreakableKind::CrackedWall && !bHeavy)
	{
		const float Now = GetWorld()->GetTimeSeconds();
		Delve::Sfx(this, ESfx::HitBone, GetActorLocation(), 0.8f);
		if (Player && Now - LastHintTime > 4.f)
		{
			LastHintTime = Now;
			Player->AddMessage(TEXT("Something gives slightly... a heavier blow might do it."), FLinearColor(0.85f, 0.8f, 0.7f));
		}
		return true;
	}
	Break();
	switch (Kind)
	{
	case EBreakableKind::Pot:   Delve::Sfx(this, ESfx::PotShatter, GetActorLocation()); break;
	case EBreakableKind::Crate: Delve::Sfx(this, ESfx::CrateBreak, GetActorLocation()); break;
	default:
		Delve::Sfx(this, ESfx::WallCrumble, GetActorLocation(), 1.2f);
		Delve::SecretFound(this);
		break;
	}
	if (Kind == EBreakableKind::CrackedWall && Player)
	{
		Player->AddMessage(TEXT("The wall crumbles away!"), FLinearColor(1.f, 0.85f, 0.5f));
	}
	return true;
}

void ADungeonBreakable::Break()
{
	bBroken = true;
	for (UStaticMeshComponent* Part : Parts)
	{
		if (Part)
		{
			Part->SetVisibility(false);
			Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}

	// A puff of debris, then rubble on the floor.
	ADungeonFX::Burst(GetWorld(), GetActorLocation(), FVector::ZeroVector, Color, EBurstStyle::Chips, Kind == EBreakableKind::CrackedWall ? 22 : 9, Kind == EBreakableKind::CrackedWall ? 1.8f : 0.8f);

	const float FloorZ = -Size.Z * 0.5f;
	const int32 Pieces = Kind == EBreakableKind::CrackedWall ? 9 : 4;
	const float Spread = Kind == EBreakableKind::CrackedWall ? 160.f : 45.f;
	const float PieceSize = Kind == EBreakableKind::CrackedWall ? 45.f : 16.f;
	for (int32 i = 0; i < Pieces; ++i)
	{
		const FVector Offset(FMath::FRandRange(-Spread, Spread) * (Size.X > Size.Y ? 1.f : 0.3f), FMath::FRandRange(-Spread, Spread) * (Size.Y >= Size.X ? 1.f : 0.3f), 0.f);
		const float P = PieceSize * FMath::FRandRange(0.6f, 1.2f);
		AddPart(Offset + FVector(0.f, 0.f, FloorZ + P * 0.4f), FVector(P, P * 0.8f, P * 0.8f), Dungeon::Opaque(Color * FMath::FRandRange(0.7f, 1.f)), false,
			FRotator(FMath::FRandRange(-30.f, 30.f), FMath::FRandRange(0.f, 360.f), 0.f));
	}

	if (Room.IsValid() && Kind != EBreakableKind::CrackedWall)
	{
		Room->BreakableLoot(GetActorLocation() + FVector(0.f, 0.f, FloorZ));
	}
}
