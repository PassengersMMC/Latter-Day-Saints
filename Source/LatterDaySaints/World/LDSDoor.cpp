#include "World/LDSDoor.h"

#include "Audio/LDSSound.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

namespace
{
	enum class EPartKind { None, Leaf, Brace, Knob };

	EPartKind Classify(const UStaticMesh* Mesh)
	{
		if (!Mesh)
		{
			return EPartKind::None;
		}
		const FString N = Mesh->GetName();
		if (N.Contains(TEXT("Door_braces"))) return EPartKind::Brace;
		if (N.Contains(TEXT("Door_knobs"))) return EPartKind::Knob;
		if (N.Contains(TEXT("Doors_x16"))) return EPartKind::Leaf;
		return EPartKind::None;
	}
}

ALDSDoor::ALDSDoor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	InteractRadius = 230.f;
	Blocker = CreateDefaultSubobject<UBoxComponent>(TEXT("Blocker"));
	Blocker->SetupAttachment(Root);
	Blocker->SetBoxExtent(FVector(15.f, 100.f, 112.f));
	Blocker->SetCollisionProfileName(TEXT("BlockAll"));
	Blocker->SetHiddenInGame(true);
}

void ALDSDoor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALDSDoor, bOpen);
}

void ALDSDoor::BeginPlay()
{
	Super::BeginPlay();
	Blocker->SetBoxExtent(FVector(15.f, Width * 0.5f, Height * 0.5f));
	Blocker->SetRelativeLocation(FVector(0.f, 0.f, Height * 0.5f));
	InteractOffset = FVector(0.f, 0.f, 0.f);
	GatherTownParts();
	if (bOpen)
	{
		OnRep_Open();
	}
}

void ALDSDoor::GatherTownParts()
{
	if (bGathered)
	{
		return;
	}
	const FVector Centre = GetActorLocation() + FVector(0.f, 0.f, Height * 0.5f);
	const FVector Tangent = GetActorRotation().RotateVector(FVector::RightVector);
	const FVector Facing = GetActorRotation().RotateVector(FVector::ForwardVector);

	USceneComponent* Pivot[2];
	for (int32 i = 0; i < 2; ++i)
	{
		const float Side = i == 0 ? -1.f : 1.f;
		Pivot[i] = NewObject<USceneComponent>(this, *FString::Printf(TEXT("Pivot%d"), i));
		Pivot[i]->SetupAttachment(Root);
		Pivot[i]->RegisterComponent();
		Pivot[i]->SetWorldLocation(GetActorLocation() + Tangent * Side * Width * 0.5f);
		Pivots.Add(Pivot[i]);
		// Swing the leaf from the hinge toward the building's inside (-Facing) by about 95 degrees.
		const FVector LeafDir = -Tangent * Side;
		const FVector Plus = LeafDir.RotateAngleAxis(95.f, FVector::UpVector);
		SwingSign[i] = (Plus | -Facing) > 0.f ? 1.f : -1.f;
	}

	int32 Found = 0;
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
	{
		AStaticMeshActor* A = *It;
		UStaticMeshComponent* Orig = A->GetStaticMeshComponent();
		const EPartKind Kind = Orig ? Classify(Orig->GetStaticMesh()) : EPartKind::None;
		if (Kind == EPartKind::None)
		{
			continue;
		}
		const FVector C = Orig->Bounds.Origin;
		const FVector D = C - Centre;
		if (FMath::Abs(D.Z) > Height * 0.75f || FVector(D.X, D.Y, 0.f).Size() > Width * 0.5f + 40.f)
		{
			continue;
		}
		const int32 Side = (D | Tangent) < 0.f ? 0 : 1;
		UStaticMeshComponent* Copy = NewObject<UStaticMeshComponent>(this);
		Copy->SetStaticMesh(Orig->GetStaticMesh());
		for (int32 m = 0; m < Orig->GetNumMaterials(); ++m)
		{
			Copy->SetMaterial(m, Orig->GetMaterial(m));
		}
		Copy->SetMobility(EComponentMobility::Movable);
		Copy->SetCollisionProfileName(Orig->GetCollisionProfileName());
		Copy->SetWorldTransform(Orig->GetComponentTransform());
		Copy->AttachToComponent(Pivot[Side], FAttachmentTransformRules::KeepWorldTransform);
		Copy->RegisterComponent();
		Copies.Add(Copy);
		FPart P;
		P.Comp = Copy;
		P.Side = Side;
		P.bBrace = Kind == EPartKind::Brace;
		P.Profile = Orig->GetCollisionProfileName();
		Parts.Add(P);
		A->SetActorHiddenInGame(true);
		A->SetActorEnableCollision(false);
		++Found;
	}
	UE_LOG(LogTemp, Log, TEXT("[door] %s: took over %d town meshes"), *DoorName, Found);
	bGathered = Found > 0;
	if (!bGathered)
	{
		for (USceneComponent* P : Pivots) { P->DestroyComponent(); }
		Pivots.Reset();
	}
}

bool ALDSDoor::GetInteractionPrompt(const APawn* User, FText& OutPrompt) const
{
	if (bOpen)
	{
		return false;
	}
	OutPrompt = FText::FromString(FString::Printf(TEXT("F  ·  Open the door  ·  %s  ·  %s points"), *DoorName, *Points(Cost)));
	return true;
}

FText ALDSDoor::Interact(APawn* User)
{
	if (bOpen)
	{
		return FText::GetEmpty();
	}
	if (!Spend(User, Cost))
	{
		return Deny(FString::Printf(TEXT("Not enough points  ·  %s to open it"), *Points(Cost)));
	}
	ResultSound = TEXT("purchase");
	Open();
	return FText::FromString(FString::Printf(TEXT("%s is open"), *DoorName));
}

void ALDSDoor::Open()
{
	if (bOpen)
	{
		return;
	}
	bOpen = true;
	OnRep_Open();
}

void ALDSDoor::ResetDoor()
{
	if (!bOpen && !bSwinging && Alpha == 0.f)
	{
		return;
	}
	ULDSSound::PlayNamedAtLocation(this, TEXT("door_close"), GetActorLocation() + FVector(0.f, 0.f, 100.f));
	bOpen = false;
	bSwinging = false;
	Alpha = 0.f;
	for (USceneComponent* P : Pivots)
	{
		if (P) { P->SetRelativeRotation(FRotator::ZeroRotator); }
	}
	for (const FPart& P : Parts)
	{
		if (P.bBrace && P.Comp)
		{
			P.Comp->SetVisibility(true);
			P.Comp->SetCollisionProfileName(P.Profile);
		}
	}
	Blocker->SetCollisionProfileName(TEXT("BlockAll"));
}

void ALDSDoor::OnRep_Open()
{
	if (bOpen)
	{
		StartOpening();
	}
	else
	{
		ResetDoor();
	}
}

void ALDSDoor::StartOpening()
{
	ULDSSound::PlayNamedAtLocation(this, TEXT("door_open"), GetActorLocation() + FVector(0.f, 0.f, 100.f));
	Blocker->SetCollisionProfileName(TEXT("NoCollision"));
	for (const FPart& P : Parts)
	{
		if (P.bBrace)
		{
			P.Comp->SetVisibility(false);
			P.Comp->SetCollisionProfileName(TEXT("NoCollision"));
		}
	}
	bSwinging = true;
	SetActorTickEnabled(true);
}

void ALDSDoor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bGathered && !bOpen && GatherTries < 20 && GetWorld()->GetTimeSeconds() > RetryAt)
	{
		RetryAt = GetWorld()->GetTimeSeconds() + 1.f;
		++GatherTries;
		GatherTownParts();
	}
	if (!bSwinging)
	{
		return;
	}
	Alpha = FMath::Min(1.f, Alpha + DeltaSeconds / 0.9f);
	const float Ease = FMath::InterpEaseOut(0.f, 1.f, Alpha, 2.5f);
	for (int32 i = 0; i < Pivots.Num() && i < 2; ++i)
	{
		Pivots[i]->SetRelativeRotation(FRotator(0.f, SwingSign[i] * 95.f * Ease, 0.f));   // relative: the door actor itself is yawed
	}
	if (Alpha >= 1.f)
	{
		bSwinging = false;
	}
}
