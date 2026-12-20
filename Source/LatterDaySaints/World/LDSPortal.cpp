#include "World/LDSPortal.h"
#include "Audio/LDSSound.h"
#include "Components/AudioComponent.h"

#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/LDSTravel.h"
#include "Game/LDSWaveDirector.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "UI/LDSHUDSubsystem.h"

namespace
{
UMaterialInterface* FortMat(const TCHAR* Name)
{
	return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/World/Fort/%s.%s"), Name, Name));
}
UStaticMesh* Shape(const TCHAR* Path)
{
	return LoadObject<UStaticMesh>(nullptr, Path);
}
}

ALDSPortal::ALDSPortal()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.f;
	bReplicates = true;
	SetNetUpdateFrequency(5.f);

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	UStaticMesh* Cyl = Shape(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Sph = Shape(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UStaticMesh* Pln = Shape(TEXT("/Engine/BasicShapes/Plane.Plane"));

	auto Make = [&](const TCHAR* Name, UStaticMesh* Mesh, const FVector& Loc, const FVector& Scale, bool bCollide) {
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(Root);
		C->SetStaticMesh(Mesh);
		C->SetRelativeLocation(Loc);
		C->SetRelativeScale3D(Scale);
		C->SetCollisionProfileName(bCollide ? TEXT("BlockAllDynamic") : TEXT("NoCollision"));
		return C;
	};

	// Two columns, each: a plinth, a shaft, a capital (the browser lathes one profile) and a brass globe on top.
	for (int32 Side : { -1, 1 })
	{
		const float Y = Side * 95.f;
		const FString Tag = Side < 0 ? TEXT("L") : TEXT("R");
		Stone.Add(Make(*(TEXT("Plinth") + Tag), Cyl, FVector(0, Y, 10.f), FVector(0.6f, 0.6f, 0.2f), true));
		Stone.Add(Make(*(TEXT("Shaft") + Tag), Cyl, FVector(0, Y, 150.f), FVector(0.36f, 0.36f, 2.6f), true));
		Stone.Add(Make(*(TEXT("Capital") + Tag), Cyl, FVector(0, Y, 262.f), FVector(0.54f, 0.54f, 0.3f), true));
		Brass.Add(Make(*(TEXT("Globe") + Tag), Sph, FVector(0, Y, 302.f), FVector(0.4f), false));
	}
	// The mosaic floor, 3.4 m square, just clear of the ground.
	Mosaic = Make(TEXT("Mosaic"), Pln, FVector(0, 0, 3.f), FVector(3.4f, 3.4f, 1.f), false);
	// The veil: a vertical plane in the Y-Z plane (Plane is X-Y; stand it up by rolling 90 about X... pitch 90 about Y puts it in Y-Z).
	Veil = Make(TEXT("Veil"), Pln, FVector(0, 0, 140.f), FVector(1.55f, 2.5f, 1.f), false);
	Veil->SetRelativeRotation(FRotator(90.f, 0.f, 0.f));
	Veil->SetCastShadow(false);

	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(Root);
	Glow->SetRelativeLocation(FVector(30.f, 0.f, 140.f));
	Glow->SetMobility(EComponentMobility::Movable);
	Glow->SetIntensityUnits(ELightUnits::Candelas);
	Glow->SetIntensity(60.f);
	Glow->SetLightColor(FLinearColor(0.45f, 0.7f, 1.f));
	Glow->SetAttenuationRadius(600.f);
	Glow->SetCastShadows(false);

	// Between the pillars: a 100 x 150 x 260 box. The browser's test is 0.85 m of the centre.
	Trigger = CreateDefaultSubobject<UBoxComponent>(TEXT("Trigger"));
	Trigger->SetupAttachment(Root);
	Trigger->SetBoxExtent(FVector(55.f, 62.f, 130.f));
	Trigger->SetRelativeLocation(FVector(0, 0, 130.f));
	Trigger->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	Trigger->SetHiddenInGame(true);
}

void ALDSPortal::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (UMaterialInterface* M = FortMat(TEXT("M_FortStone")))
	{
		for (UStaticMeshComponent* C : Stone) { if (C) C->SetMaterial(0, M); }
	}
	if (UMaterialInterface* M = FortMat(TEXT("M_FortBrass")))
	{
		for (UStaticMeshComponent* C : Brass) { if (C) C->SetMaterial(0, M); }
	}
	if (UMaterialInterface* M = FortMat(TEXT("M_FortMosaic")))
	{
		Mosaic->SetMaterial(0, M);
	}
	if (UMaterialInterface* M = FortMat(TEXT("M_FortVeil")))
	{
		VeilMID = UMaterialInstanceDynamic::Create(M, this);
		Veil->SetMaterial(0, VeilMID);
	}
}

void ALDSPortal::BeginPlay()
{
	Super::BeginPlay();
	if (!VeilMID)
	{
		OnConstruction(GetActorTransform());
	}
	ApplyOpen();
}

void ALDSPortal::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALDSPortal, bOpen);
}

void ALDSPortal::OnRep_Open() { ApplyOpen(); }

void ALDSPortal::ApplyOpen()
{
	Glow->SetVisibility(bOpen);
	if (bOpen && !Hum) { Hum = ULDSSound::StartLoopAttached(Glow, TEXT("portal_hum"), ELDSAttenuation::World, 0.6f, 1.5f); }
	else if (!bOpen && Hum) { Hum->FadeOut(1.f, 0.f); Hum = nullptr; }
}

bool ALDSPortal::WorldPortalsOpen(const UWorld* World)
{
	if (!World) { return true; }
	for (TActorIterator<ALDSWaveDirector> It(const_cast<UWorld*>(World)); It; ++It)
	{
		if (It->IsRunning())
		{
			return It->IsLull();
		}
	}
	return true;
}

void ALDSPortal::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UWorld* World = GetWorld();
	const float Now = World->GetTimeSeconds();

	if (HasAuthority() && Now >= OpenCheckAt)
	{
		OpenCheckAt = Now + 0.2f;
		const bool bNow = bAlwaysOpen || WorldPortalsOpen(World);
		if (bNow != bOpen) { bOpen = bNow; ApplyOpen(); }
	}

	// The shimmer: browser opacity 0.42 + sin(3.1 t) * 0.12 open, 0.03 shut. Eased so the veil fades in and out.
	OpenLevel = FMath::FInterpTo(OpenLevel, bOpen ? 1.f : 0.f, DeltaSeconds, 3.f);
	if (VeilMID)
	{
		const float Open = FMath::Lerp(0.03f, 0.42f + FMath::Sin(Now * 3.1f) * 0.12f, OpenLevel);
		VeilMID->SetScalarParameterValue(TEXT("Open"), Open);
	}
	Glow->SetIntensity(60.f * OpenLevel);

	if (!HasAuthority() || (!Partner && DestMap.IsNone())) { return; }
	TArray<AActor*> In;
	Trigger->GetOverlappingActors(In, APawn::StaticClass());
	const double T = World->GetTimeSeconds();
	for (AActor* A : In)
	{
		APawn* P = Cast<APawn>(A);
		if (!P || !P->IsPlayerControlled()) { continue; }
		if (const double* Until = Cooldown.Find(P); Until && T < *Until) { continue; }
		if (!bOpen)
		{
			Cooldown.Add(P, T + 2.5);
			if (APlayerController* PC = Cast<APlayerController>(P->GetController()); PC && PC->IsLocalController())
			{
				ULDSHUDSubsystem::ShowCaption(PC, FText::FromString(TEXT("The way is shut")),
					FText::FromString(TEXT("The pillars sleep while the dead walk")), 2.4f);
			}
			continue;
		}
		Teleport(P);
	}
}

bool ALDSPortal::Teleport(APawn* Pawn)
{
	if (Pawn && !DestMap.IsNone() && !Partner && bOpen)
	{
		// A pair in the other map: carry the run over (points, guns, perks, the wave) and open it.
		if (!ULDSTravelSubsystem::CanTravel(GetWorld()))
		{
			Cooldown.Add(Pawn, GetWorld()->GetTimeSeconds() + 2.5);
			if (APlayerController* PC = Cast<APlayerController>(Pawn->GetController()); PC && PC->IsLocalController())
			{
				ULDSHUDSubsystem::ShowCaption(PC, FText::FromString(TEXT("The way is shut")), FText(), 2.4f);
			}
			return false;
		}
		ULDSSound::PlayNamedAtLocation(this, TEXT("portal_whoosh"), GetActorLocation(), ELDSAttenuation::World, 0.9f);
		const bool bToTown = DestMap == FName(TEXT("L_Town"));
		Cooldown.Add(Pawn, GetWorld()->GetTimeSeconds() + 10.0);
		ULDSTravelSubsystem* Travel = ULDSTravelSubsystem::Get(this);
		return Travel && Travel->Go(Pawn, DestMap.ToString(), DestPortalId, bToTown ? TEXT("Chapmanville") : TEXT("Bentley Branch"),
			bToTown ? TEXT("The town on the Guyandotte, 1863") : TEXT("The wood, and the wire round it"));
	}
	if (!Pawn || !Partner || !bOpen) { return false; }
	ALDSPortal* Dest = Partner;
	const double T = GetWorld()->GetTimeSeconds();

	ULDSSound::PlayNamedAtLocation(this, TEXT("portal_whoosh"), GetActorLocation(), ELDSAttenuation::World, 0.9f);
	ULDSSound::PlayNamedAtLocation(Dest, TEXT("portal_whoosh"), Dest->GetActorLocation(), ELDSAttenuation::World, 0.9f, 1.1f);
	// Come out 1.7 m in front of the partner, on the true floor.
	FVector Out = Dest->GetActorLocation() + Dest->GetActorForwardVector().GetSafeNormal2D() * 170.f;
	float HalfHeight = 90.f;
	if (const ACharacter* Ch = Cast<ACharacter>(Pawn)) { HalfHeight = Ch->GetSimpleCollisionHalfHeight(); }
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LDSPortalFloor), false, Pawn);
	Q.AddIgnoredActor(Dest);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Out + FVector(0, 0, 250.f), Out - FVector(0, 0, 400.f), ECC_Visibility, Q))
	{
		Out.Z = Hit.ImpactPoint.Z;
	}
	Out.Z += HalfHeight + 4.f;

	// Keep the facing: whatever angle you met this portal at, you meet the partner at. Walking straight in (facing against
	// our front) comes out facing away from the partner's front, as the browser does.
	const float SrcYaw = GetActorRotation().Yaw;
	const float DstYaw = Dest->GetActorRotation().Yaw;
	APlayerController* PC = Cast<APlayerController>(Pawn->GetController());
	const FRotator View = PC ? PC->GetControlRotation() : Pawn->GetActorRotation();
	FRotator NewView = View;
	NewView.Yaw = FRotator::NormalizeAxis(DstYaw + FRotator::NormalizeAxis(View.Yaw - SrcYaw - 180.f));

	Pawn->TeleportTo(Out, FRotator(0.f, NewView.Yaw, 0.f), false, true);
	if (PC)
	{
		PC->SetControlRotation(NewView);
		PC->ClientSetRotation(NewView);
	}
	if (ACharacter* Ch = Cast<ACharacter>(Pawn))
	{
		if (UCharacterMovementComponent* Move = Ch->GetCharacterMovement()) { Move->Velocity = FVector::ZeroVector; }
	}
	Cooldown.Add(Pawn, T + 2.5);
	Dest->Cooldown.Add(Pawn, T + 2.5);

	if (PC && PC->IsLocalController() && !Dest->ArrivalTitle.IsEmpty())
	{
		ULDSHUDSubsystem::ShowCaption(PC, FText::FromString(Dest->ArrivalTitle), FText::FromString(Dest->ArrivalSub), 3.f);
	}
	UE_LOG(LogTemp, Display, TEXT("[portal] %s -> %s at %s yaw %.1f"), *GetName(), *Dest->GetName(), *Out.ToString(), NewView.Yaw);
	return true;
}

void ALDSPortal::PlaceArrival(APawn* Pawn)
{
	if (!Pawn) { return; }
	FVector Out = GetActorLocation() + GetActorForwardVector().GetSafeNormal2D() * 170.f;
	float HalfHeight = 90.f;
	if (const ACharacter* Ch = Cast<ACharacter>(Pawn)) { HalfHeight = Ch->GetSimpleCollisionHalfHeight(); }
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LDSPortalArrive), false, Pawn);
	Q.AddIgnoredActor(this);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Out + FVector(0, 0, 250.f), Out - FVector(0, 0, 400.f), ECC_Visibility, Q)) { Out.Z = Hit.ImpactPoint.Z; }
	Out.Z += HalfHeight + 4.f;
	const FRotator View(0.f, GetActorRotation().Yaw, 0.f);
	if (!Pawn->TeleportTo(Out, View, false, true) || FVector::DistSquared(Pawn->GetActorLocation(), Out) > 2500.f)
	{
		Pawn->SetActorLocation(Out, false, nullptr, ETeleportType::TeleportPhysics);   // TeleportTo refuses some spots; move without the check
	}
	UE_LOG(LogTemp, Display, TEXT("[portal] arrival: %s placed at %s (wanted %s)"), *Pawn->GetName(), *Pawn->GetActorLocation().ToString(), *Out.ToString());
	if (APlayerController* PC = Cast<APlayerController>(Pawn->GetController()))
	{
		PC->SetControlRotation(View);
		PC->ClientSetRotation(View);
	}
	if (ACharacter* Ch = Cast<ACharacter>(Pawn))
	{
		if (UCharacterMovementComponent* Move = Ch->GetCharacterMovement()) { Move->Velocity = FVector::ZeroVector; }
	}
	Cooldown.Add(Pawn, GetWorld()->GetTimeSeconds() + 2.5);
}
