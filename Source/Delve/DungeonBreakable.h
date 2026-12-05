#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DungeonBreakable.generated.h"

class ADungeonRoom;
class ADungeonCharacter;
class UStaticMeshComponent;

UENUM()
enum class EBreakableKind : uint8
{
	Pot,
	Crate,
	/** A section of wall that a heavy attack knocks through. Looks almost exactly like the wall around it. */
	CrackedWall
};

/** Things you smash with your weapon: pots and crates (scenery with the odd coin inside) and cracked walls. */
UCLASS()
class DELVE_API ADungeonBreakable : public AActor
{
	GENERATED_BODY()

public:
	ADungeonBreakable();

	void Init(EBreakableKind InKind, ADungeonRoom* InRoom, const FVector& InSize, const FLinearColor& InColor);

	/** Returns true if the hit connected with something solid (even if it didn't break). */
	bool ReceiveHit(bool bHeavy, ADungeonCharacter* Player);
	bool IsBroken() const { return bBroken; }
	float GetHitRadius() const;
	EBreakableKind GetKind() const { return Kind; }

private:
	void Break();
	UStaticMeshComponent* AddPart(const FVector& Location, const FVector& Size, const FLinearColor& Color, bool bCollide, const FRotator& Rotation = FRotator::ZeroRotator, bool bSphere = false);

	UPROPERTY(VisibleAnywhere, Category = "Dungeon")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Parts;

	TWeakObjectPtr<ADungeonRoom> Room;
	EBreakableKind Kind = EBreakableKind::Pot;
	FVector Size = FVector(60.f);
	FLinearColor Color = FLinearColor::Gray;
	bool bBroken = false;
	float LastHintTime = -100.f;
};
