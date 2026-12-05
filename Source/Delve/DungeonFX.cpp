#include "DungeonFX.h"
#include "DungeonTypes.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"

float ADungeonFX::DetailScale = 1.f;
int32 ADungeonFX::LiveCount = 0;

ADungeonFX::ADungeonFX()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;
}

namespace
{
	/** Finished effects waiting to be reused. Weak, so a level change just leaves stale entries behind. */
	TArray<TWeakObjectPtr<ADungeonFX>>& FXPool()
	{
		static TArray<TWeakObjectPtr<ADungeonFX>> Pool;
		return Pool;
	}
	constexpr int32 MaxPooled = 160;
}

ADungeonFX* ADungeonFX::Acquire(UWorld* World, const FVector& Location)
{
	TArray<TWeakObjectPtr<ADungeonFX>>& Pool = FXPool();
	while (Pool.Num() > 0)
	{
		ADungeonFX* FX = Pool.Pop(EAllowShrinking::No).Get();
		if (FX && FX->GetWorld() == World && !FX->bActive)
		{
			FX->SetActorLocationAndRotation(Location, FRotator::ZeroRotator);
			FX->SetActorHiddenInGame(false);
			FX->SetActorTickEnabled(true);
			FX->bActive = true;
			++LiveCount;
			return FX;
		}
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADungeonFX* FX = World->SpawnActor<ADungeonFX>(ADungeonFX::StaticClass(), Location, FRotator::ZeroRotator, Params);
	if (FX)
	{
		FX->bActive = true;
		++LiveCount;
	}
	return FX;
}

void ADungeonFX::Release()
{
	if (!bActive)
	{
		return;
	}
	bActive = false;
	LiveCount = FMath::Max(0, LiveCount - 1);
	for (FBit& Bit : Bits)
	{
		if (Bit.Mesh)
		{
			Bit.Mesh->SetVisibility(false);
			FreeMeshes.Add(Bit.Mesh);
		}
	}
	Bits.Reset();
	Age = 0.f;
	bIsRing = bIsStreak = false;
	if (FXPool().Num() >= MaxPooled)
	{
		Destroy();
		return;
	}
	SetActorTickEnabled(false);
	SetActorHiddenInGame(true);
	FXPool().Add(this);
}

void ADungeonFX::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (bActive)
	{
		bActive = false;
		LiveCount = FMath::Max(0, LiveCount - 1);
	}
	Super::EndPlay(EndPlayReason);
}

UStaticMeshComponent* ADungeonFX::TakeBitMesh(UStaticMesh* Mesh, const FLinearColor& Color)
{
	UStaticMeshComponent* Bit = nullptr;
	if (FreeMeshes.Num() > 0)
	{
		Bit = FreeMeshes.Pop(EAllowShrinking::No);
		Bit->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
		Bit->SetVisibility(true);
	}
	else
	{
		Bit = NewObject<UStaticMeshComponent>(this);
		Bit->SetMobility(EComponentMobility::Movable);
		Bit->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Bit->SetCastShadow(false);
		Bit->SetupAttachment(Root);
		Bit->RegisterComponent();
		Meshes.Add(Bit);
	}
	if (Bit->GetStaticMesh() != Mesh)
	{
		Bit->SetStaticMesh(Mesh);
	}
	// Reuse the bit's own material instance; only its first use makes one.
	if (UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Bit->GetMaterial(0)))
	{
		MID->SetVectorParameterValue(TEXT("Color"), Color);
	}
	else
	{
		Dungeon::ApplySurface(Bit, Color, DelveSurfaces::GuessFromColor(Color), 0, true, false);   // its own: recoloured each time the bit is reused
	}
	return Bit;
}

void ADungeonFX::Burst(UWorld* World, const FVector& Location, const FVector& Direction, const FLinearColor& Color, EBurstStyle Style, int32 Count, float Size)
{
	Count = FMath::RoundToInt(Count * DetailScale);
	if (!World || Count <= 0 || !HasRoom())
	{
		return;
	}
	if (ADungeonFX* FX = Acquire(World, Location))
	{
		FX->Init(Direction, Color, Style, Count, Size);
	}
}

void ADungeonFX::Ring(UWorld* World, const FVector& Location, const FLinearColor& Color, float Radius)
{
	if (!HasRoom())
	{
		return;
	}
	if (!World)
	{
		return;
	}
	if (ADungeonFX* FX = Acquire(World, Location))
	{
		FX->InitRing(Color, Radius);
	}
}

void ADungeonFX::Streak(UWorld* World, const FVector& A, const FVector& B, const FLinearColor& Color, float Width, float Life)
{
	// Low effects detail skips every other trail segment (the rest are drawn a bit longer to cover).
	static int32 StreakTick = 0;
	if (!HasRoom() || (DetailScale < 0.5f && (++StreakTick & 1)))
	{
		return;
	}
	if (!World || FVector::DistSquared(A, B) < 1.f)
	{
		return;
	}
	if (ADungeonFX* FX = Acquire(World, (A + B) * 0.5f))
	{
		FX->InitStreak(A, B, Color, Width, Life);
	}
}

void ADungeonFX::InitStreak(const FVector& A, const FVector& B, const FLinearColor& Color, float Width, float Life)
{
	bIsStreak = true;
	Duration = FMath::Max(Life, 0.03f);
	FBit Bit;
	Bit.Mesh = TakeBitMesh(Dungeon::LoadMesh(Dungeon::CubePath), Color);
	// The cube is 100 units: stretch it along the segment, a little longer so segments overlap.
	const FVector Delta = B - A;
	Bit.Mesh->SetWorldRotation(Delta.Rotation());
	StreakScale = FVector(static_cast<float>(Delta.Size()) * 1.15f / 100.f, Width / 100.f, Width * 0.35f / 100.f);
	Bit.Mesh->SetRelativeScale3D(StreakScale);
	Bits.Add(Bit);
}

void ADungeonFX::Init(const FVector& Direction, const FLinearColor& Color, EBurstStyle InStyle, int32 Count, float Size)
{
	Style = InStyle;
	// Find the floor roughly: bursts happen at body height, debris lands about a metre lower.
	FloorZ = GetActorLocation().Z - 90.f * FMath::Max(0.6f, Size);
	const FVector Dir = Direction.GetSafeNormal();
	UStaticMesh* Cube = Dungeon::LoadMesh(Dungeon::CubePath);
	UStaticMesh* Sphere = Dungeon::LoadMesh(Dungeon::SpherePath);

	for (int32 i = 0; i < Count; ++i)
	{
		// Each bit gets a slightly different shade so the burst doesn't look flat.
		FBit Bit;
		const bool bRound = Style == EBurstStyle::Blood || Style == EBurstStyle::Goo || Style == EBurstStyle::Wisps;
		const float Shade = FMath::FRandRange(0.75f, 1.15f);
		Bit.Mesh = TakeBitMesh(bRound ? Sphere : Cube, Dungeon::Opaque(Color * Shade));

		FVector Out = FMath::VRand();
		if (!Dir.IsNearlyZero())
		{
			Out = (Out * 0.6f + Dir).GetSafeNormal();
		}
		float Speed = FMath::FRandRange(180.f, 420.f);
		float BitSize = FMath::FRandRange(5.f, 10.f);
		switch (Style)
		{
		case EBurstStyle::Blood: Out.Z = FMath::Abs(Out.Z) * 0.8f + 0.3f; break;
		case EBurstStyle::Chips: Out.Z = FMath::Abs(Out.Z) + 0.4f; Speed *= 1.1f; BitSize *= 1.2f; break;
		case EBurstStyle::Goo:   Out.Z = FMath::Abs(Out.Z) + 0.5f; Speed *= 0.8f; BitSize *= 1.6f; break;
		case EBurstStyle::Wisps: Speed *= 0.35f; BitSize *= 1.4f; break;
		case EBurstStyle::Sparks: Speed *= 1.8f; BitSize *= 0.45f; break;
		}
		Bit.Velocity = Out.GetSafeNormal() * Speed * FMath::Sqrt(Size);
		Bit.Spin = FVector(FMath::FRandRange(-720.f, 720.f), FMath::FRandRange(-720.f, 720.f), FMath::FRandRange(-720.f, 720.f));
		Bit.Size = BitSize * Size;
		Bit.Life = FMath::FRandRange(0.7f, 1.f);
		Bit.Mesh->SetRelativeScale3D(FVector(Bit.Size / 100.f));
		Bits.Add(Bit);
	}
	Duration = Style == EBurstStyle::Sparks ? 0.35f : Style == EBurstStyle::Wisps ? 1.2f : 1.1f;
}

void ADungeonFX::InitRing(const FLinearColor& Color, float Radius)
{
	bIsRing = true;
	RingRadius = Radius;
	Duration = 0.45f;
	FBit Bit;
	Bit.Mesh = TakeBitMesh(Dungeon::LoadMesh(Dungeon::CylinderPath), Color);
	Bits.Add(Bit);
}

void ADungeonFX::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	const float T = Age / Duration;
	if (T >= 1.f)
	{
		Release();
		return;
	}

	if (bIsStreak)
	{
		const float Thin = (1.f - T) * (1.f - T);
		Bits[0].Mesh->SetRelativeScale3D(FVector(StreakScale.X, StreakScale.Y * Thin, StreakScale.Z * Thin));
		return;
	}

	if (bIsRing)
	{
		// Grows quickly and flattens out as it fades.
		const float R = RingRadius * (0.2f + 0.8f * (1.f - (1.f - T) * (1.f - T)));
		Bits[0].Mesh->SetRelativeScale3D(FVector(R * 2.f / 100.f, R * 2.f / 100.f, 0.04f * (1.f - T)));
		return;
	}

	const float Gravity = Style == EBurstStyle::Wisps ? -60.f : Style == EBurstStyle::Goo ? 700.f : 980.f;
	for (FBit& Bit : Bits)
	{
		if (!Bit.Mesh)
		{
			continue;
		}
		FVector Location = Bit.Mesh->GetRelativeLocation();
		if (!Bit.bResting)
		{
			Bit.Velocity.Z -= Gravity * DeltaSeconds;
			if (Style == EBurstStyle::Wisps)
			{
				Bit.Velocity *= 1.f - 1.5f * DeltaSeconds; // drag
			}
			Location += Bit.Velocity * DeltaSeconds;
			const float Floor = FloorZ - GetActorLocation().Z + Bit.Size * 0.4f;
			if (Location.Z < Floor && Style != EBurstStyle::Wisps)
			{
				Location.Z = Floor;
				if (Style == EBurstStyle::Chips && Bit.Velocity.Z < -120.f)
				{
					Bit.Velocity = FVector(Bit.Velocity.X * 0.5f, Bit.Velocity.Y * 0.5f, -Bit.Velocity.Z * 0.35f);
				}
				else
				{
					Bit.bResting = true; // splat
				}
			}
			Bit.Mesh->AddLocalRotation(FRotator(Bit.Spin.X, Bit.Spin.Y, Bit.Spin.Z) * DeltaSeconds);
			Bit.Mesh->SetRelativeLocation(Location);
		}
		// Shrink away over the last part of its life; blood flattens into a splat when it lands.
		const float Fade = FMath::Clamp((Bit.Life - T) / 0.35f, 0.f, 1.f);
		const float S = Bit.Size / 100.f * Fade;
		Bit.Mesh->SetRelativeScale3D(Bit.bResting && Style != EBurstStyle::Chips ? FVector(S * 1.8f, S * 1.8f, S * 0.25f) : FVector(S));
	}
}
