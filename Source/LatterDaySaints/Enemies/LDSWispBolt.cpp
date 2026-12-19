#include "Enemies/LDSWispBolt.h"

#include "Abilities/LDSGameplayTags.h"
#include "Combat/LDSCombatLibrary.h"
#include "Components/PointLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const TCHAR* GlowPath = TEXT("/Game/Enemies/Flyers/M_FlyerGlow.M_FlyerGlow");
	constexpr float TailSpacing = 22.f;
}

ALDSWispBolt::ALDSWispBolt()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);
	InitialLifeSpan = 6.f;

	Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
	Collision->InitSphereRadius(40.f);
	Collision->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	Collision->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Collision->SetGenerateOverlapEvents(true);
	RootComponent = Collision;

	Movement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Movement"));
	Movement->ProjectileGravityScale = 0.f;
	Movement->bRotationFollowsVelocity = true;
	Movement->bAutoActivate = false;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	auto Part = [&](const TCHAR* Name, const FVector& Loc, float Scale) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(RootComponent);
		C->SetStaticMesh(Sphere.Object);
		C->SetRelativeLocation(Loc);
		C->SetRelativeScale3D(FVector(Scale));
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		return C;
	};
	Core = Part(TEXT("Core"), FVector::ZeroVector, 0.24f);
	Halo = Part(TEXT("Halo"), FVector::ZeroVector, 0.6f);
	for (int32 i = 0; i < 3; ++i)
	{
		Tail.Add(Part(*FString::Printf(TEXT("Tail%d"), i), FVector(-TailSpacing * (i + 1), 0.f, 0.f), 0.24f - 0.06f * i));
	}

	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(RootComponent);
	Light->SetLightColor(FLinearColor(0.3f, 1.f, 0.78f));
	Light->SetIntensity(6000.f);
	Light->SetAttenuationRadius(650.f);
	Light->SetCastShadows(false);
}

void ALDSWispBolt::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (UMaterialInterface* Glow = LoadObject<UMaterialInterface>(nullptr, GlowPath))
	{
		CoreMat = UMaterialInstanceDynamic::Create(Glow, this);
		CoreMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.75f, 1.f, 0.92f));
		CoreMat->SetScalarParameterValue(TEXT("Intensity"), 14.f);
		CoreMat->SetScalarParameterValue(TEXT("FresnelAmount"), 0.f);
		HaloMat = UMaterialInstanceDynamic::Create(Glow, this);
		HaloMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.1f, 1.f, 0.65f));
		HaloMat->SetScalarParameterValue(TEXT("Intensity"), 3.f);
		HaloMat->SetScalarParameterValue(TEXT("FresnelAmount"), 0.7f);
		Core->SetMaterial(0, CoreMat);
		Halo->SetMaterial(0, HaloMat);
		for (UStaticMeshComponent* T : Tail)
		{
			T->SetMaterial(0, HaloMat);
		}
	}
}

void ALDSWispBolt::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALDSWispBolt, bBurst);
}

void ALDSWispBolt::Launch(const FVector& Velocity, float InDamage)
{
	Damage = InDamage;
	Movement->Velocity = Velocity;
	Movement->Activate();
	if (HasAuthority())
	{
		Collision->OnComponentBeginOverlap.AddDynamic(this, &ALDSWispBolt::OnOverlap);
		Collision->OnComponentHit.AddDynamic(this, &ALDSWispBolt::OnHit);
	}
}

void ALDSWispBolt::OnOverlap(UPrimitiveComponent*, AActor* Other, UPrimitiveComponent*, int32, bool, const FHitResult&)
{
	// Like every monster's fire it hurts players and passes through the horde.
	const APawn* Victim = Cast<APawn>(Other);
	if (bBurst || !Victim || Other == GetOwner() || Other == GetInstigator() || !Victim->IsPlayerControlled())
	{
		return;
	}
	if (ULDSCombatLibrary::ApplyDamage(GetInstigator(), this, Other, Damage, LDSTags::Damage_Fire, LDSTags::HitZone_Chest))
	{
		Burst();
	}
}

void ALDSWispBolt::OnHit(UPrimitiveComponent*, AActor*, UPrimitiveComponent*, FVector, const FHitResult&)
{
	Burst();   // ground, walls, trees
}

void ALDSWispBolt::Burst()
{
	if (bBurst)
	{
		return;
	}
	bBurst = true;
	Movement->StopMovementImmediately();
	Movement->Deactivate();
	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetLifeSpan(0.4f);
	OnRep_Burst();
}

void ALDSWispBolt::OnRep_Burst()
{
	for (UStaticMeshComponent* T : Tail)
	{
		T->SetVisibility(false);
	}
}

void ALDSWispBolt::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	if (bBurst)
	{
		// A flash that swells and fades.
		BurstAge += DeltaSeconds;
		const float U = FMath::Clamp(BurstAge / 0.35f, 0.f, 1.f);
		Core->SetRelativeScale3D(FVector(0.24f * (1.f - U)));
		Halo->SetRelativeScale3D(FVector(0.6f + 2.2f * U));
		if (HaloMat)
		{
			HaloMat->SetScalarParameterValue(TEXT("Intensity"), 3.f * (1.f - U));
		}
		Light->SetIntensity(6000.f * (1.f - U) + 2000.f * (1.f - U));
		return;
	}
	// A flickering heart: the halo breathes, the tail embers wobble.
	const float Pulse = 1.f + 0.12f * FMath::Sin(Now * 31.f);
	Halo->SetRelativeScale3D(FVector(0.6f * Pulse));
	for (int32 i = 0; i < Tail.Num(); ++i)
	{
		Tail[i]->SetRelativeLocation(FVector(-TailSpacing * (i + 1), 8.f * FMath::Sin(Now * 23.f + i * 2.1f), 8.f * FMath::Cos(Now * 19.f + i * 1.3f)));
	}
	Light->SetIntensity(5500.f * Pulse);
}
