#include "Enemies/LDSFireball.h"

#include "Abilities/LDSGameplayTags.h"
#include "Combat/LDSCombatLibrary.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

ALDSFireball::ALDSFireball()
{
	bReplicates = true;
	SetReplicateMovement(true);
	InitialLifeSpan = 6.f;

	Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
	Collision->InitSphereRadius(55.f);   // browser fireballHitRadius 0.55 m
	Collision->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	Collision->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Collision->SetGenerateOverlapEvents(true);
	RootComponent = Collision;

	// A hot ball you can see coming (it had no visual before).
	Glow = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Glow"));
	Glow->SetupAttachment(Collision);
	Glow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Glow->SetCastShadow(false);
	Glow->SetRelativeScale3D(FVector(0.6f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Ball(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Hot(TEXT("/Game/Enemies/Rig/M_RigGlow.M_RigGlow"));
	if (Ball.Succeeded()) { Glow->SetStaticMesh(Ball.Object); }
	if (Hot.Succeeded()) { Glow->SetMaterial(0, Hot.Object); }

	Movement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Movement"));
	Movement->ProjectileGravityScale = 0.f;
	Movement->bRotationFollowsVelocity = true;
	Movement->bAutoActivate = false;
}

void ALDSFireball::Launch(const FVector& Velocity, float InDamage, float InBurnDps, float InBurnDuration)
{
	Damage = InDamage;
	BurnDps = InBurnDps;
	BurnDuration = InBurnDuration;
	Movement->Velocity = Velocity;
	Movement->Activate();

	if (HasAuthority())
	{
		Collision->OnComponentBeginOverlap.AddDynamic(this, &ALDSFireball::OnOverlap);
		Collision->OnComponentHit.AddDynamic(this, &ALDSFireball::OnHit);
	}
}

void ALDSFireball::OnOverlap(UPrimitiveComponent*, AActor* Other, UPrimitiveComponent*, int32, bool, const FHitResult&)
{
	// Monster fire only hurts players; it passes through the horde.
	const APawn* Victim = Cast<APawn>(Other);
	if (!Victim || Other == GetOwner() || Other == GetInstigator() || !Victim->IsPlayerControlled())
	{
		return;
	}
	if (ULDSCombatLibrary::ApplyDamage(GetInstigator(), this, Other, Damage, LDSTags::Damage_Fire, LDSTags::HitZone_Chest))
	{
		ULDSCombatLibrary::ApplyBurn(GetInstigator(), this, Other, BurnDps, BurnDuration);
		Destroy();
	}
}

void ALDSFireball::OnHit(UPrimitiveComponent*, AActor*, UPrimitiveComponent*, FVector, const FHitResult&)
{
	Destroy();   // ground, walls, trees
}
