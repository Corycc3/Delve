#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DungeonFX.generated.h"

class UStaticMesh;
class UStaticMeshComponent;

/** What a burst of debris looks like. */
UENUM()
enum class EBurstStyle : uint8
{
	Blood,     // droplets that fall and splat
	Chips,     // bone, stone or wood chips that bounce
	Goo,       // slime: blobs that wobble down
	Wisps,     // ectoplasm and spores: drift upward and fade
	Sparks     // metal sparks: fast and short-lived
};

/**
 * A short-lived burst of little bits flung from a point: the visual side of a hit or a death.
 * Built from basic shapes and simulated by hand. Effects are pooled: when one finishes it hides
 * and waits to be reused, bits and materials included, so a long fight creates almost nothing
 * new and never feeds the garbage collector.
 */
UCLASS()
class DELVE_API ADungeonFX : public AActor
{
	GENERATED_BODY()

public:
	ADungeonFX();
	virtual void Tick(float DeltaSeconds) override;

	/** Throws Count bits from Location, biased along Direction (zero for all around). */
	static void Burst(UWorld* World, const FVector& Location, const FVector& Direction, const FLinearColor& Color, EBurstStyle Style, int32 Count, float Size = 1.f);

	/** A flat expanding ring on the ground (deaths, slams). */
	static void Ring(UWorld* World, const FVector& Location, const FLinearColor& Color, float Radius);

	/** One segment of a weapon trail from A to B: a thin glowing ribbon that thins away quickly. */
	static void Streak(UWorld* World, const FVector& A, const FVector& B, const FLinearColor& Color, float Width, float Life = 0.14f);

	/** Effects detail from the settings: scales debris counts (and below ~0.5, trails are thinned out). */
	static void SetDetailScale(float Scale) { DetailScale = FMath::Clamp(Scale, 0.1f, 1.f); }
	static float GetDetailScale() { return DetailScale; }
	/** How many effects are alive right now (the debug overlay shows it). */
	static int32 GetLiveCount() { return LiveCount; }
	/** Past this many live effects, new ones are skipped so a huge fight can't snowball. */
	static constexpr int32 MaxLive = 90;

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FBit
	{
		TObjectPtr<UStaticMeshComponent> Mesh;
		FVector Velocity;
		FVector Spin;
		float Size = 1.f;
		float Life = 1.f;
		bool bResting = false;
	};

	/** A ready effect at Location: reused from the pool if one is free, else spawned. */
	static ADungeonFX* Acquire(UWorld* World, const FVector& Location);
	/** Finished: hide, park the bits, and go back in the pool. */
	void Release();
	/** A bit mesh showing Mesh in Color: reused from this effect's parked bits if it has any. */
	UStaticMeshComponent* TakeBitMesh(UStaticMesh* Mesh, const FLinearColor& Color);

	void Init(const FVector& Direction, const FLinearColor& Color, EBurstStyle InStyle, int32 Count, float Size);
	void InitRing(const FLinearColor& Color, float Radius);
	void InitStreak(const FVector& A, const FVector& B, const FLinearColor& Color, float Width, float Life);

	UPROPERTY()
	TObjectPtr<USceneComponent> Root;

	/** Every bit mesh this effect owns, in use or parked (kept here so they're never collected). */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Meshes;

	/** Bit meshes not in use right now, hidden and ready. */
	TArray<TObjectPtr<UStaticMeshComponent>> FreeMeshes;
	bool bActive = false;

	TArray<FBit> Bits;
	EBurstStyle Style = EBurstStyle::Blood;
	float Age = 0.f;
	float Duration = 1.f;
	float FloorZ = 0.f;
	float RingRadius = 0.f;
	bool bIsRing = false;
	bool bIsStreak = false;
	static float DetailScale;
	static int32 LiveCount;
	static bool HasRoom() { return LiveCount < MaxLive; }
	FVector StreakScale = FVector::OneVector;
};
