#include "World/LDSDrop.h"

#include "Abilities/LDSAttributeSet.h"
#include "Abilities/LDSGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Audio/LDSSound.h"
#include "Combat/LDSCombatLibrary.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Enemies/LDSEnemy.h"
#include "Game/LDSPlayerState.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "Progression/LDSProgressionSubsystem.h"
#include "World/LDSForgeFinish.h"
#include "World/LDSShopComponent.h"

ALDSDrop::ALDSDrop()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(false);
	USceneComponent* R = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(R);
	Visual = CreateDefaultSubobject<USceneComponent>(TEXT("Visual"));
	Visual->SetupAttachment(R);
	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(R);
	Glow->SetIntensity(2.2f);
	Glow->SetAttenuationRadius(300.f);
	Glow->SetCastShadows(false);
}

void ALDSDrop::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALDSDrop, Kind);
}

void ALDSDrop::BeginPlay()
{
	Super::BeginPlay();
	Phase = FMath::FRand() * 6.28f;
	BuildVisual();
	ULDSSound::PlayNamedAtLocation(this, TEXT("relic_spawn"), GetActorLocation(), ELDSAttenuation::World, 0.8f, 1.3f);   // a drop chimes as it lands
}

void ALDSDrop::BuildVisual()
{
	if (bBuilt)
	{
		return;
	}
	bBuilt = true;
	UObject* O = this;
	const FLinearColor GoldC(0.80f, 0.55f, 0.12f);
	UMaterialInterface* Gold = ULDSForgeLibrary::MakeMetal(O, GoldC, 0.28f, GoldC, 0.15f);
	FLinearColor Halo;
	if (Kind == ELDSDropKind::Honey)
	{
		// a crock of honey with a waxed-cloth lid and string (browser: a lathed jar)
		ULDSForgeLibrary::AddPart(this, Visual, TEXT("Cylinder"), FVector(0, 0, 0), FRotator::ZeroRotator, FVector(0.2f, 0.2f, 0.19f), ULDSForgeLibrary::MakeMetal(O, FLinearColor(0.50f, 0.17f, 0.005f), 0.14f, FLinearColor(0.6f, 0.2f, 0.f), 0.22f, 0.f));
		ULDSForgeLibrary::AddPart(this, Visual, TEXT("Cylinder"), FVector(0, 0, 11), FRotator::ZeroRotator, FVector(0.2f, 0.2f, 0.035f), ULDSForgeLibrary::MakeMetal(O, FLinearColor(0.62f, 0.55f, 0.38f), 0.95f, FLinearColor::Black, 0.f, 0.f));
		Halo = FLinearColor(1.f, 0.69f, 0.25f);
		Glow->SetLightColor(FLinearColor(1.f, 0.69f, 0.25f));
	}
	else if (Kind == ELDSDropKind::Double)
	{
		// a struck gold piece, standing on edge
		ULDSForgeLibrary::AddPart(this, Visual, TEXT("Cylinder"), FVector::ZeroVector, FRotator(90.f, 0.f, 0.f), FVector(0.32f, 0.32f, 0.03f), Gold);
		ULDSForgeLibrary::AddPart(this, Visual, TEXT("Cylinder"), FVector(0, 1.8f, 0), FRotator(90.f, 0.f, 0.f), FVector(0.15f, 0.15f, 0.012f), ULDSForgeLibrary::MakeMetal(O, FLinearColor(1.f, 0.78f, 0.3f), 0.2f, GoldC, 0.4f));
		ULDSForgeLibrary::AddPart(this, Visual, TEXT("Cylinder"), FVector(0, -1.8f, 0), FRotator(90.f, 0.f, 0.f), FVector(0.15f, 0.15f, 0.012f), ULDSForgeLibrary::MakeMetal(O, FLinearColor(1.f, 0.78f, 0.3f), 0.2f, GoldC, 0.4f));
		Halo = FLinearColor(1.f, 0.85f, 0.54f);
		Glow->SetLightColor(FLinearColor(1.f, 0.85f, 0.54f));
	}
	else
	{
		// a turned gavel: a barrel head with brass bands and a handle
		UMaterialInterface* Wood = ULDSForgeLibrary::MakeMetal(O, FLinearColor(0.10f, 0.035f, 0.015f), 0.45f, FLinearColor::Black, 0.f, 0.f);
		ULDSForgeLibrary::AddPart(this, Visual, TEXT("Cylinder"), FVector(0, 0, 10), FRotator(0.f, 0.f, 90.f), FVector(0.15f, 0.15f, 0.24f), Wood);
		ULDSForgeLibrary::AddPart(this, Visual, TEXT("Cylinder"), FVector(10, 0, 10), FRotator(0.f, 0.f, 90.f), FVector(0.156f, 0.156f, 0.025f), Gold);
		ULDSForgeLibrary::AddPart(this, Visual, TEXT("Cylinder"), FVector(-10, 0, 10), FRotator(0.f, 0.f, 90.f), FVector(0.156f, 0.156f, 0.025f), Gold);
		ULDSForgeLibrary::AddPart(this, Visual, TEXT("Cylinder"), FVector(0, 0, -10), FRotator::ZeroRotator, FVector(0.045f, 0.045f, 0.34f), ULDSForgeLibrary::MakeMetal(O, FLinearColor(0.14f, 0.05f, 0.02f), 0.5f, FLinearColor::Black, 0.f, 0.f));
		Halo = FLinearColor(1.f, 0.85f, 0.54f);
		Glow->SetLightColor(FLinearColor(1.f, 0.85f, 0.54f));
	}
	// a soft glow round each, so they are found
	ULDSForgeLibrary::AddPart(this, GetRootComponent(), TEXT("Sphere"), FVector::ZeroVector, FRotator::ZeroRotator, FVector(0.8f), ULDSForgeLibrary::MakeGlow(O, Halo, 1.4f, 0.11f));
}

void ALDSDrop::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	const float T = GetWorld()->GetTimeSeconds();
	// browser: rotation.y = t * 2, bobs +-0.08 m at 3 rad/s
	Visual->SetRelativeRotation(FRotator(0.f, FMath::RadiansToDegrees(T * 2.f), 0.f));
	Visual->SetRelativeLocation(FVector(0.f, 0.f, FMath::Sin(T * 3.f + Phase) * 8.f));
	if (HasAuthority())
	{
		if (Age > LifeSeconds)
		{
			Destroy();
			return;
		}
		TryPickup();
	}
}

void ALDSDrop::TryPickup()
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APawn* Pawn = It->IsValid() ? (*It)->GetPawn() : nullptr;
		ALDSPlayerState* PS = Pawn ? Pawn->GetPlayerState<ALDSPlayerState>() : nullptr;
		ULDSShopComponent* Shop = PS ? ULDSShopComponent::Get(PS) : nullptr;
		ULDSAttributeSet* A = PS ? PS->GetAttributes() : nullptr;
		if (!Shop || !A || A->IsDead() || A->GetHealth() <= 0.f || FVector::Dist2D(Pawn->GetActorLocation(), GetActorLocation()) > 120.f)
		{
			continue;
		}
		if (Kind == ELDSDropKind::Honey)
		{
			if (A->GetHealth() >= A->GetMaxHealth())
			{
				continue;   // honey is only taken when hurt
			}
			const float H = FMath::Min(A->GetMaxHealth(), A->GetHealth() + HoneyHealth);
			PS->GetAbilitySystemComponent()->SetNumericAttributeBase(ULDSAttributeSet::GetHealthAttribute(), H);
			PS->RegenLastHealth = H;
			Shop->ClientNotify(TEXT(""), TEXT(""), TEXT("chime"), 0.f, TEXT("Honey  +30 health"));
			if (ULDSProgressionSubsystem* P = ULDSProgressionSubsystem::Get(this))
			{
				P->BumpStat(TEXT("honey"));
			}
		}
		else if (Kind == ELDSDropKind::Double)
		{
			PS->DoublePointsUntil = GetWorld()->GetTimeSeconds() + DoubleSeconds;
			Shop->ClientNotify(TEXT("Double points"), TEXT("Everything you earn counts twice  ·  30 seconds"), TEXT("win"), 3.f, TEXT("Double points  ·  30 seconds"));
		}
		else
		{
			Shop->ClientNotify(TEXT("The gavel falls"), TEXT("Every enemy in the valley is struck down"), TEXT("hurt"), 3.f, TEXT("The gavel falls"));
			Gavel(Pawn);
		}
		Destroy();
		return;
	}
}

void ALDSDrop::Gavel(APawn* By)
{
	ULDSSound::PlayNamedAtLocation(this, TEXT("bell_deep"), GetActorLocation(), ELDSAttenuation::GunFar, 1.f);
	ULDSSound::PlayNamedAtLocation(this, TEXT("explosion"), GetActorLocation(), ELDSAttenuation::GunFar, 0.7f);
	// browser: hurtMob(mb, 600) on every live mob but the Rig: the bounty goes to the one who struck it.
	TArray<ALDSEnemy*> Foes;
	for (TActorIterator<ALDSEnemy> It(GetWorld()); It; ++It)
	{
		if (!It->IsDead() && It->GetEnemyType() != ELDSEnemyType::Rig)
		{
			Foes.Add(*It);
		}
	}
	for (ALDSEnemy* E : Foes)
	{
		ULDSCombatLibrary::ApplyDamage(By, By, E, 600.f, LDSTags::Damage_Bullet, LDSTags::HitZone_Chest);
	}
}
