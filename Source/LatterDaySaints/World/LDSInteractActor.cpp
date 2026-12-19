#include "World/LDSInteractActor.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/LDSPlayerState.h"
#include "GameFramework/Pawn.h"
#include "Interaction/LDSInteractComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

ALDSInteractActor::ALDSInteractActor()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
}

void ALDSInteractActor::BeginPlay()
{
	Super::BeginPlay();
	if (bSnapToFloor)
	{
		SnapToFloor();
	}
	ULDSInteractComponent::RegisterInteractable(this);
}

void ALDSInteractActor::EndPlay(const EEndPlayReason::Type Reason)
{
	ULDSInteractComponent::UnregisterInteractable(this);
	Super::EndPlay(Reason);
}

ALDSPlayerState* ALDSInteractActor::GetPlayerState(const APawn* Pawn)
{
	return Pawn ? Pawn->GetPlayerState<ALDSPlayerState>() : nullptr;
}

bool ALDSInteractActor::CanAfford(const APawn* Pawn, int32 Cost)
{
	const ALDSPlayerState* PS = GetPlayerState(Pawn);
	return PS && PS->GetPoints() >= Cost;
}

bool ALDSInteractActor::Spend(const APawn* Pawn, int32 Cost)
{
	ALDSPlayerState* PS = GetPlayerState(Pawn);
	return PS && PS->AddPoints(-Cost);
}

FString ALDSInteractActor::Points(int32 N)
{
	return FText::AsNumber(N).ToString();
}

void ALDSInteractActor::SnapToFloor(float StartAbove)
{
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSSnap), true, this);
	const FVector Start = GetActorLocation() + FVector(0.f, 0.f, StartAbove);
	if (GetWorld()->LineTraceSingleByObjectType(Hit, Start, Start - FVector(0.f, 0.f, 600.f),
			FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		SetActorLocation(FVector(Start.X, Start.Y, Hit.ImpactPoint.Z));
	}
}

UStaticMeshComponent* ALDSInteractActor::AddMesh(const FName Name, const TCHAR* AssetPath, const FVector& Loc, const FRotator& Rot,
	const FVector& Scale, USceneComponent* Parent)
{
	UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
	C->SetupAttachment(Parent ? Parent : Root.Get());
	C->SetRelativeLocationAndRotation(Loc, Rot);
	C->SetRelativeScale3D(Scale);
	C->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, AssetPath))
	{
		C->SetStaticMesh(Mesh);
	}
	return C;
}

UMaterialInstanceDynamic* ALDSInteractActor::Tint(UStaticMeshComponent* Mesh, const FLinearColor& Colour, float Emissive, float Roughness)
{
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/World/M_WorldTint.M_WorldTint"));
	if (!Base)
	{
		return nullptr;
	}
	UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Base, this);
	MID->SetVectorParameterValue(TEXT("Tint"), Colour);
	MID->SetScalarParameterValue(TEXT("Emissive"), Emissive);
	MID->SetScalarParameterValue(TEXT("Roughness"), Roughness);
	for (int32 i = 0; i < FMath::Max(1, Mesh->GetNumMaterials()); ++i)
	{
		Mesh->SetMaterial(i, MID);
	}
	return MID;
}

UTextRenderComponent* ALDSInteractActor::AddText(const FName Name, const FString& Text, const FVector& Loc, const FRotator& Rot, float Size, const FColor& Colour)
{
	UTextRenderComponent* T = CreateDefaultSubobject<UTextRenderComponent>(Name);
	T->SetupAttachment(Root);
	T->SetRelativeLocationAndRotation(Loc, Rot);
	T->SetText(FText::FromString(Text));
	T->SetWorldSize(Size);
	T->SetTextRenderColor(Colour);
	T->SetHorizontalAlignment(EHTA_Center);
	T->SetVerticalAlignment(EVRTA_TextCenter);
	return T;
}

UPointLightComponent* ALDSInteractActor::AddLight(const FName Name, const FVector& Loc, const FLinearColor& Colour, float Candelas, float Radius)
{
	UPointLightComponent* L = CreateDefaultSubobject<UPointLightComponent>(Name);
	L->SetupAttachment(Root);
	L->SetRelativeLocation(Loc);
	L->SetMobility(EComponentMobility::Movable);
	L->SetIntensityUnits(ELightUnits::Candelas);
	L->SetIntensity(Candelas);
	L->SetLightColor(Colour);
	L->SetAttenuationRadius(Radius);
	L->SetCastShadows(false);
	return L;
}
