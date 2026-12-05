#include "DungeonProjectile.h"
#include "DungeonCharacter.h"
#include "DungeonTypes.h"
#include "DelveAudio.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float BaseRadius = 14.f;
}

ADungeonProjectile::ADungeonProjectile()
{
	PrimaryActorTick.bCanEverTick = false;
	InitialLifeSpan = 3.f;

	// Blocks on walls/gates/pillars (WorldStatic), overlaps characters.
	Sphere = CreateDefaultSubobject<USphereComponent>(TEXT("Sphere"));
	Sphere->InitSphereRadius(BaseRadius);
	Sphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Sphere->SetCollisionObjectType(ECC_WorldDynamic);
	Sphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	Sphere->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Sphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Sphere->SetGenerateOverlapEvents(true);
	RootComponent = Sphere;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Sphere);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetRelativeScale3D(FVector(BaseRadius * 2.f / 100.f));
	Mesh->CastShadow = false;
	if (SphereMesh.Succeeded())
	{
		Mesh->SetStaticMesh(SphereMesh.Object);
	}

	Movement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Movement"));
	Movement->UpdatedComponent = Sphere;
	Movement->InitialSpeed = 1200.f;
	Movement->MaxSpeed = 0.f; // no cap
	Movement->ProjectileGravityScale = 0.f;
	Movement->bRotationFollowsVelocity = true;
	Movement->bShouldBounce = false;

	// Bound here (not BeginPlay) so overlaps at the moment of spawning are caught too.
	Sphere->OnComponentBeginOverlap.AddDynamic(this, &ADungeonProjectile::OnOverlap);
	Movement->OnProjectileStop.AddDynamic(this, &ADungeonProjectile::OnStop);
}

void ADungeonProjectile::InitProjectile(float InDamage, float InSpeed, const FLinearColor& InColor, float InScale, bool bInArrow, EElement InElement)
{
	Damage = InDamage;
	Element = InElement;
	Color = InColor;
	Movement->InitialSpeed = InSpeed; // initial velocity is local +X, i.e. the spawn rotation
	Sphere->SetSphereRadius(BaseRadius * InScale);

	if (bInArrow)
	{
		Mesh->SetStaticMesh(Dungeon::LoadMesh(Dungeon::CubePath));
		Mesh->SetRelativeScale3D(FVector(0.8f, 0.05f, 0.05f));
	}
	else
	{
		Mesh->SetRelativeScale3D(FVector(BaseRadius * 2.f * InScale / 100.f));
	}
}

void ADungeonProjectile::BeginPlay()
{
	Super::BeginPlay();
	Dungeon::ApplySurface(Mesh, Color, DelveSurfaces::GuessFromColor(Color), 0, false, false);   // it flies: the pattern goes with it
}

void ADungeonProjectile::OnOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (bSpent || !OtherActor || OtherActor == GetOwner())
	{
		return;
	}
	ADungeonCharacter* Player = Cast<ADungeonCharacter>(OtherActor);
	if (!Player)
	{
		return; // enemy shots pass through other enemies
	}

	// Block direction is judged from where the shot came from.
	const FVector Origin = GetActorLocation() - GetVelocity().GetSafeNormal() * 200.f;
	const bool bHit = Player->ReceiveAttack(Damage, GetOwner(), Origin, Element);
	if (!bHit && Player->IsRolling())
	{
		return; // rolled through it: the shot keeps flying
	}
	bSpent = true;
	Delve::Sfx(this, ESfx::ProjectileHit, GetActorLocation(), 0.8f);
	Destroy();
}

void ADungeonProjectile::OnStop(const FHitResult& ImpactResult)
{
	bSpent = true;
	Delve::Sfx(this, ESfx::ProjectileHit, GetActorLocation(), 0.6f);
	Destroy();
}
