#include "World/LDSRelic.h"

#include "Abilities/LDSAttributeSet.h"
#include "Audio/LDSSound.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Game/LDSPlayerState.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "World/LDSForgeFinish.h"

ALDSRelic::ALDSRelic()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(false);
	USceneComponent* R = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(R);
	Card = CreateDefaultSubobject<USceneComponent>(TEXT("Card"));
	Card->SetupAttachment(R);
	Card->SetRelativeLocation(FVector(0, 0, 115.f));
	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(R);
	Glow->SetRelativeLocation(FVector(0, 0, 120.f));
	Glow->SetLightColor(FLinearColor(1.f, 0.80f, 0.48f));
	Glow->SetIntensity(3.5f);
	Glow->SetAttenuationRadius(500.f);
	Glow->SetCastShadows(false);
}

void ALDSRelic::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALDSRelic, Relic);
}

void ALDSRelic::Describe(ELDSRelic R, FString& Name, FString& What, float& Seconds)
{
	switch (R)
	{
	case ELDSRelic::Amber: Name = TEXT("Heart of amber"); What = TEXT("Full health, and it keeps mending"); Seconds = 35.f; break;
	case ELDSRelic::Chain: Name = TEXT("The unbroken chain"); What = TEXT("Double damage"); Seconds = 35.f; break;
	case ELDSRelic::Redstone: Name = TEXT("The red stone"); What = TEXT("Faster fire and no reloading"); Seconds = 35.f; break;
	case ELDSRelic::Purplestone: Name = TEXT("The purple stone"); What = TEXT("Swift feet"); Seconds = 35.f; break;
	case ELDSRelic::Base: Name = TEXT("The Fifteen"); What = TEXT("A spell in which hits barely hurt"); Seconds = 30.f; break;
	case ELDSRelic::Shard: Name = TEXT("The sharp shard"); What = TEXT("Every hit lands like a headshot"); Seconds = 35.f; break;
	case ELDSRelic::Heart: Name = TEXT("A second life"); What = TEXT("Your next fall is undone"); Seconds = 120.f; break;
	case ELDSRelic::Cairn: Name = TEXT("The cairn"); What = TEXT("A blast against everything near you"); Seconds = 0.f; break;
	default: Name = TEXT("The iron bar"); What = TEXT("Blades and tools hit three times as hard"); Seconds = 45.f; break;
	}
}

void ALDSRelic::BeginPlay()
{
	Super::BeginPlay();
	Phase = FMath::FRand() * 6.28f;
	BuildVisual();
	ULDSSound::PlayNamedAtLocation(this, TEXT("relic_spawn"), GetActorLocation(), ELDSAttenuation::World, 0.8f);
}

void ALDSRelic::BuildVisual()
{
	if (bBuilt)
	{
		return;
	}
	bBuilt = true;
	UObject* O = this;
	auto RelicGlass = [&](FLinearColor C) { return ULDSForgeLibrary::MakeMetal(O, C, 0.14f, C, 0.45f, 0.f); };
	auto RelicStone = [&](FLinearColor C) { return ULDSForgeLibrary::MakeMetal(O, C, 0.72f, C, 0.12f, 0.f); };
	auto RelicMetal = [&](FLinearColor C) { return ULDSForgeLibrary::MakeMetal(O, C, 0.45f, FLinearColor::Black, 0.f, 0.6f); };
	switch (Relic)
	{
	case ELDSRelic::Amber: ULDSForgeLibrary::AddPart(this, Card, TEXT("Sphere"), FVector::ZeroVector, FRotator::ZeroRotator, FVector(0.38f, 0.38f, 0.5f), RelicGlass(FLinearColor(0.9f, 0.38f, 0.02f))); break;
	case ELDSRelic::Base: ULDSForgeLibrary::AddPart(this, Card, TEXT("Cone"), FVector::ZeroVector, FRotator::ZeroRotator, FVector(0.4f, 0.4f, 0.55f), RelicGlass(FLinearColor(0.2f, 0.55f, 0.95f))); break;
	case ELDSRelic::Heart: ULDSForgeLibrary::AddPart(this, Card, TEXT("Sphere"), FVector::ZeroVector, FRotator::ZeroRotator, FVector(0.42f, 0.30f, 0.42f), RelicGlass(FLinearColor(0.85f, 0.05f, 0.08f))); break;
	case ELDSRelic::Shard: ULDSForgeLibrary::AddPart(this, Card, TEXT("Cube"), FVector::ZeroVector, FRotator(0.f, 0.f, 20.f), FVector(0.1f, 0.3f, 0.55f), RelicMetal(FLinearColor(0.03f, 0.03f, 0.04f))); break;
	case ELDSRelic::Purplestone: ULDSForgeLibrary::AddPart(this, Card, TEXT("Sphere"), FVector::ZeroVector, FRotator(20.f, 30.f, 0.f), FVector(0.4f, 0.32f, 0.36f), RelicStone(FLinearColor(0.32f, 0.07f, 0.55f))); break;
	case ELDSRelic::Redstone: ULDSForgeLibrary::AddPart(this, Card, TEXT("Sphere"), FVector::ZeroVector, FRotator(20.f, 30.f, 0.f), FVector(0.4f, 0.32f, 0.36f), RelicStone(FLinearColor(0.7f, 0.04f, 0.03f))); break;
	case ELDSRelic::Cairn:
		ULDSForgeLibrary::AddPart(this, Card, TEXT("Sphere"), FVector(0, 0, -16), FRotator::ZeroRotator, FVector(0.42f, 0.38f, 0.22f), RelicStone(FLinearColor(0.2f, 0.19f, 0.18f)));
		ULDSForgeLibrary::AddPart(this, Card, TEXT("Sphere"), FVector(2, 2, 2), FRotator(0.f, 40.f, 0.f), FVector(0.3f, 0.28f, 0.18f), RelicStone(FLinearColor(0.25f, 0.24f, 0.22f)));
		ULDSForgeLibrary::AddPart(this, Card, TEXT("Sphere"), FVector(-1, 1, 16), FRotator::ZeroRotator, FVector(0.18f, 0.18f, 0.14f), RelicStone(FLinearColor(0.3f, 0.29f, 0.27f)));
		break;
	case ELDSRelic::Chain:
		for (int32 i = 0; i < 5; ++i)
		{
			ULDSForgeLibrary::AddPart(this, Card, TEXT("Cylinder"), FVector(0, 0, -24 + i * 12), FRotator(i % 2 ? 90.f : 0.f, 0.f, 0.f), FVector(0.1f, 0.1f, 0.14f), RelicMetal(FLinearColor(0.3f, 0.3f, 0.32f)));
		}
		break;
	default: ULDSForgeLibrary::AddPart(this, Card, TEXT("Cylinder"), FVector::ZeroVector, FRotator(0.f, 0.f, 12.f), FVector(0.07f, 0.07f, 0.6f), RelicMetal(FLinearColor(0.12f, 0.12f, 0.13f))); break;
	}
	// its halo, its light on the ground, and the shaft of light that finds it
	// (M_DropGlow fades to nothing at a silhouette, so a sphere is a soft ball, a flattened sphere a pool of light and a cylinder a soft shaft)
	ULDSForgeLibrary::AddPart(this, Card, TEXT("Sphere"), FVector::ZeroVector, FRotator::ZeroRotator, FVector(1.3f), ULDSForgeLibrary::MakeGlow(O, FLinearColor(1.f, 0.78f, 0.45f), 1.2f, 0.09f));
	ULDSForgeLibrary::AddPart(this, GetRootComponent(), TEXT("Sphere"), FVector(0, 0, 3), FRotator::ZeroRotator, FVector(2.4f, 2.4f, 0.05f), ULDSForgeLibrary::MakeGlow(O, FLinearColor(1.f, 0.70f, 0.36f), 1.4f, 0.13f));
	ULDSForgeLibrary::AddPart(this, GetRootComponent(), TEXT("Cylinder"), FVector(0, 0, 1500), FRotator::ZeroRotator, FVector(0.30f, 0.30f, 30.f), ULDSForgeLibrary::MakeGlow(O, FLinearColor(1.f, 0.82f, 0.50f), 2.0f, 0.075f));
}

void ALDSRelic::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float T = GetWorld()->GetTimeSeconds();
	// browser: turns at 0.7 rad/s, rocks a little, bobs +-0.08 m at 1.8 rad/s
	Card->SetRelativeRotation(FRotator(0.f, FMath::RadiansToDegrees(T * 0.7f + Phase), FMath::RadiansToDegrees(FMath::Sin(T * 0.9f + Phase) * 0.12f)));
	Card->SetRelativeLocation(FVector(0, 0, 115.f + FMath::Sin(T * 1.8f + Phase) * 8.f));
	if (HasAuthority())
	{
		TryTake();
	}
}

void ALDSRelic::TryTake()
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APawn* Pawn = It->IsValid() ? (*It)->GetPawn() : nullptr;
		ALDSPlayerState* PS = Pawn ? Pawn->GetPlayerState<ALDSPlayerState>() : nullptr;
		ULDSShopComponent* Shop = PS ? ULDSShopComponent::Get(PS) : nullptr;
		ULDSAttributeSet* A = PS ? PS->GetAttributes() : nullptr;
		if (!Shop || !A || A->IsDead() || A->GetHealth() <= 0.f || FVector::Dist2D(Pawn->GetActorLocation(), GetActorLocation()) > 130.f)
		{
			continue;
		}
		FString Name, What;
		float Secs;
		Describe(Relic, Name, What, Secs);
		Shop->GrantRelic(Relic);
		ULDSSound::PlayNamedAtLocation(this, TEXT("relic_take"), GetActorLocation(), ELDSAttenuation::World);
		Shop->ClientNotify(Name, What, TEXT("chime"), 3.5f, FString::Printf(TEXT("You took %s."), *Name.ToLower()));
		Destroy();
		return;
	}
}
