#include "Enemies/LDSGroundCrack.h"

#include "Audio/LDSSound.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

ALDSGroundCrack::ALDSGroundCrack()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;
	SetLifeSpan(2.f);

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	auto MakeDisc = [&](const TCHAR* Name) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(Root);
		C->SetCollisionProfileName(TEXT("NoCollision"));
		C->SetCastShadow(false);
		if (Cylinder.Succeeded())
		{
			C->SetStaticMesh(Cylinder.Object);
		}
		return C;
	};
	Ring = MakeDisc(TEXT("Ring"));
	Scorch = MakeDisc(TEXT("Scorch"));

	Flash = CreateDefaultSubobject<UPointLightComponent>(TEXT("Flash"));
	Flash->SetupAttachment(Root);
	Flash->SetRelativeLocation(FVector(0.f, 0.f, 60.f));
	Flash->SetIntensityUnits(ELightUnits::Candelas);
	Flash->SetAttenuationRadius(700.f);
	Flash->SetCastShadows(false);
	Flash->SetIntensity(0.f);
}

ALDSGroundCrack* ALDSGroundCrack::Spawn(UWorld* World, const FVector& Where, float InRadius, const FLinearColor& Tint)
{
	if (!World)
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ALDSGroundCrack* Crack = World->SpawnActor<ALDSGroundCrack>(ALDSGroundCrack::StaticClass(), FTransform(Where), Params);
	if (!Crack)
	{
		return nullptr;
	}
	Crack->Radius = InRadius;
	ULDSSound::PlayNamedAtLocation(World, TEXT("ruffian_slam"), Where, ELDSAttenuation::Enemy);
	Crack->Flash->SetLightColor(Tint);
	if (UMaterialInstanceDynamic* M = Crack->Ring->CreateAndSetMaterialInstanceDynamic(0))
	{
		M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.34f, 0.28f, 0.2f));
	}
	if (UMaterialInstanceDynamic* M = Crack->Scorch->CreateAndSetMaterialInstanceDynamic(0))
	{
		M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.02f, 0.015f, 0.01f));
	}
	return Crack;
}

void ALDSGroundCrack::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	// The cylinder is 100 cm across and 100 tall.
	const float Out = FMath::Clamp(Age / 0.3f, 0.f, 1.f);
	const float Ease = 1.f - FMath::Square(1.f - Out);
	const float Fade = FMath::Clamp(1.f - (Age - 0.25f) / 0.5f, 0.f, 1.f);
	const float D = Radius * 2.f / 100.f;
	// A thin ring: the disc scaled out, its thickness shrinking as it goes.
	Ring->SetRelativeScale3D(FVector(D * Ease, D * Ease, 0.04f * Fade + 0.002f));
	Ring->SetVisibility(Fade > 0.01f);
	// A scorch under it that lingers.
	const float Burn = FMath::Clamp(1.f - (Age - 0.6f) / 1.0f, 0.f, 1.f);
	Scorch->SetRelativeScale3D(FVector(D * 0.55f, D * 0.55f, 0.004f));
	Scorch->SetRelativeLocation(FVector(0.f, 0.f, 0.5f));
	Scorch->SetVisibility(Burn > 0.01f);
	Flash->SetIntensity(FMath::Max(0.f, 1.f - Age / 0.2f) * 8000.f);
}
