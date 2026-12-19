#include "Campaign/LDSCampaignDigSpot.h"

#include "Campaign/LDSCampaignDirector.h"
#include "Audio/LDSSound.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
	const TCHAR* CampSphere = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	const TCHAR* CampCylinder = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const TCHAR* CampCube = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* CampGoldBox = TEXT("/Game/Imported/BrowserGame/Props/goldbox/goldbox/StaticMeshes/goldbox.goldbox");
}

ALDSCampaignDigSpot::ALDSCampaignDigSpot()
{
	PrimaryActorTick.bCanEverTick = false;
	InteractRadius = 170.f;
	// The undug mound: a flattened half-sphere (the browser's SphereGeometry(0.5) scaled to 0.22 high).
	Mound = AddMesh(TEXT("Mound"), CampSphere, FVector(0.f, 0.f, 0.f), FRotator::ZeroRotator, FVector(1.f, 1.f, 0.22f));
	Mound->SetCollisionProfileName(TEXT("NoCollision"));
	Mound->SetCastShadow(false);
}

void ALDSCampaignDigSpot::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALDSCampaignDigSpot, SpotKey);
	DOREPLIFETIME(ALDSCampaignDigSpot, bActive);
	DOREPLIFETIME(ALDSCampaignDigSpot, bAvailable);
	DOREPLIFETIME(ALDSCampaignDigSpot, bDug);
	DOREPLIFETIME(ALDSCampaignDigSpot, DigPct);
}

UStaticMeshComponent* ALDSCampaignDigSpot::AddPiece(const TCHAR* MeshPath, const FVector& Loc, const FRotator& Rot, const FVector& Scale, const FLinearColor& Colour, float Roughness)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetupAttachment(GetRootComponent());
	if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, MeshPath))
	{
		C->SetStaticMesh(M);
	}
	C->SetCollisionProfileName(TEXT("NoCollision"));
	C->SetRelativeLocationAndRotation(Loc, Rot);
	C->SetRelativeScale3D(Scale);
	C->RegisterComponent();
	Tint(C, Colour, 0.f, Roughness);
	DugPieces.Add(C);
	return C;
}

void ALDSCampaignDigSpot::SnapToGround()
{
	// The authored Z is only a guess (from the nearest trees): find the floor within a few metres of it. A short trace, because a rock or branch above would stop a long one.
	TArray<FHitResult> Hits;
	const FVector P = GetActorLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSDigSnap), false, this);
	GetWorld()->LineTraceMultiByChannel(Hits, P + FVector(0.f, 0.f, 300.f), P - FVector(0.f, 0.f, 600.f), ECC_WorldStatic, Params);
	const FHitResult* Best = nullptr;
	for (const FHitResult& H : Hits)
	{
		if (H.ImpactNormal.Z > 0.7f && (!Best || FMath::Abs(H.ImpactPoint.Z - P.Z) < FMath::Abs(Best->ImpactPoint.Z - P.Z)))
		{
			Best = &H;
		}
	}
	if (Best)
	{
		SetActorLocation(FVector(P.X, P.Y, Best->ImpactPoint.Z));
	}
}

void ALDSCampaignDigSpot::BeginPlay()
{
	Super::BeginPlay();
	SnapToGround();
	ApplyVisibility();
	if (bDug)
	{
		BuildDugVisuals();
	}
}

void ALDSCampaignDigSpot::ApplyVisibility()
{
	SetActorHiddenInGame(!bActive);
	// The node and the gold have no mound of their own: the node is a stake, the gold is the hole under the cross.
	const bool bMoundHere = bActive && !bDug && SpotKey != "node" && SpotKey != "gold";
	Mound->SetVisibility(bMoundHere);
}

void ALDSCampaignDigSpot::SetCampaignActive(bool bOn)
{
	bActive = bOn;
	ApplyVisibility();
}

void ALDSCampaignDigSpot::OnRep_Active()
{
	ApplyVisibility();
}

void ALDSCampaignDigSpot::SetAvailable(bool bOn)
{
	bAvailable = bOn;
}

bool ALDSCampaignDigSpot::GetInteractionPrompt(const APawn*, FText& OutPrompt) const
{
	if (!bActive || bDug)
	{
		return false;
	}
	if (DigPct >= 0.f)
	{
		OutPrompt = FText::FromString(FString::Printf(TEXT("Digging  ·  %d%%"), FMath::RoundToInt(DigPct * 100.f)));
		return true;
	}
	if (!bAvailable)
	{
		return false;
	}
	OutPrompt = FText::FromString(FString::Printf(TEXT("F  ·  %s  ·  %s"), *Verb, *SpotName));
	return true;
}

FText ALDSCampaignDigSpot::Interact(APawn* User)
{
	if (!bActive || bDug || !bAvailable || DigPct >= 0.f)
	{
		return FText::GetEmpty();
	}
	for (TActorIterator<ALDSCampaignDirector> It(GetWorld()); It; ++It)
	{
		It->BeginDig(this, User);
		break;
	}
	return FText::GetEmpty();
}

void ALDSCampaignDigSpot::OnRep_DigPct() { DigSound(-1.f); }

void ALDSCampaignDigSpot::DigSound(float OldPct)
{
	if (DigPct < 0.f) { return; }
	if (OldPct < 0.f || FMath::FloorToInt(DigPct * 8.f) != FMath::FloorToInt(OldPct * 8.f))
	{
		ULDSSound::PlayNamedAtLocation(this, TEXT("dig"), GetActorLocation(), ELDSAttenuation::World, 0.9f, FMath::FRandRange(0.9f, 1.1f));
	}
}

void ALDSCampaignDigSpot::MarkDug()
{
	bDug = true;
	DigPct = -1.f;
	OnRep_Dug();
}

void ALDSCampaignDigSpot::ResetSpot()
{
	bDug = false;
	bAvailable = false;
	DigPct = -1.f;
	OnRep_Dug();
}

void ALDSCampaignDigSpot::OnRep_Dug()
{
	ClearDugVisuals();
	if (bDug)
	{
		BuildDugVisuals();
	}
	ApplyVisibility();
}

void ALDSCampaignDigSpot::ClearDugVisuals()
{
	for (USceneComponent* C : DugPieces)
	{
		if (C)
		{
			C->DestroyComponent();
		}
	}
	DugPieces.Reset();
}

void ALDSCampaignDigSpot::BuildDugVisuals()
{
	if (SpotKey == "node")
	{
		return;
	}
	const FLinearColor CampDarkCol(0.012f, 0.008f, 0.005f), CampEarthCol(0.07f, 0.045f, 0.027f), CampStoneCol(0.2f, 0.18f, 0.15f), CampIronCol(0.04f, 0.035f, 0.03f);
	// The hole and its spoil heap beside it (the wall is a bank, not a pit).
	if (SpotKey != "wall")
	{
		const float R = SpotKey == "gold" ? 75.f : 55.f;
		AddPiece(CampCylinder, FVector(0.f, 0.f, 2.f), FRotator::ZeroRotator, FVector(R / 50.f, R / 50.f, 0.01f), CampDarkCol, 1.f);
		AddPiece(CampSphere, FVector(90.f, 30.f, 0.f), FRotator::ZeroRotator, FVector(0.9f, 0.9f, 0.36f), CampEarthCol, 1.f);
	}
	if (SpotKey == "chain")
	{
		for (int32 i = 0; i < 9; ++i)
		{
			AddPiece(CampCylinder, FVector(-60.f + i * 12.f, 70.f, 3.f), FRotator(90.f, 0.f, i % 2 ? 90.f : 0.f), FVector(0.1f, 0.1f, 0.03f), CampIronCol, 0.6f);
		}
		AddPiece(CampCylinder, FVector(-40.f, 95.f, 3.f), FRotator(0.f, 0.f, 90.f), FVector(0.03f, 0.03f, 0.55f), CampIronCol, 0.6f);
	}
	else if (SpotKey == "ouro")
	{
		// The serpent stone: a tilted round stone, red-stained at the mouth and tail.
		AddPiece(CampCylinder, FVector(-75.f, 50.f, 20.f), FRotator(60.f, 25.f, 0.f), FVector(0.7f, 0.7f, 0.1f), FLinearColor(0.2f, 0.18f, 0.15f));
		AddPiece(CampSphere, FVector(-90.f, 40.f, 38.f), FRotator::ZeroRotator, FVector(0.1f, 0.1f, 0.1f), FLinearColor(0.3f, 0.02f, 0.01f));
	}
	else if (SpotKey == "cap")
	{
		for (int32 i = 0; i < 3; ++i)
		{
			AddPiece(CampCylinder, FVector(-70.f + i * 45.f, 65.f, 4.f), FRotator(0.f, i * 40.f, 0.f), FVector(0.5f, 0.5f, 0.07f), CampStoneCol);
		}
	}
	else if (SpotKey == "cross")
	{
		AddPiece(CampCube, FVector(-80.f, -30.f, 20.f), FRotator(-70.f, 17.f, 0.f), FVector(0.5f, 0.12f, 0.08f), CampStoneCol);
		AddPiece(CampCube, FVector(-80.f, -30.f, 20.f), FRotator(-70.f, 17.f, 0.f), FVector(0.12f, 0.5f, 0.08f), CampStoneCol);
		AddPiece(CampCylinder, FVector(-60.f, 60.f, 4.f), FRotator(0.f, 30.f, 0.f), FVector(0.32f, 0.32f, 0.02f), FLinearColor(0.35f, 0.22f, 0.07f), 0.4f);
	}
	else if (SpotKey == "gold")
	{
		AddPiece(CampGoldBox, FVector(0.f, 0.f, -20.f), FRotator::ZeroRotator, FVector::OneVector, FLinearColor::White);
		for (USceneComponent* C : DugPieces)
		{
			if (UStaticMeshComponent* M = Cast<UStaticMeshComponent>(C); M && M->GetStaticMesh() && M->GetStaticMesh()->GetPathName().Contains(TEXT("goldbox")))
			{
				M->EmptyOverrideMaterials();   // the box has its own materials
			}
		}
		UPointLightComponent* Li = NewObject<UPointLightComponent>(this);
		Li->SetupAttachment(GetRootComponent());
		Li->SetRelativeLocation(FVector(0.f, 0.f, 80.f));
		Li->SetIntensityUnits(ELightUnits::Candelas);
		Li->SetIntensity(400.f);
		Li->SetLightColor(FLinearColor(1.f, 0.78f, 0.42f));
		Li->SetAttenuationRadius(400.f);
		Li->RegisterComponent();
		DugPieces.Add(Li);
	}
	else if (SpotKey == "wall")
	{
		// The false wall's stones that sat above the dig tumble off: the level builder tagged them "LDSCampaignWall".
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			if (It->ActorHasTag(TEXT("LDSCampaignWall")) && It->GetActorLocation().Z - GetActorLocation().Z > 30.f)
			{
				It->SetActorLocation(FVector(It->GetActorLocation().X + 50.f * FMath::FRandRange(0.5f, 1.2f), It->GetActorLocation().Y + 50.f * FMath::FRandRange(0.5f, 1.2f), GetActorLocation().Z + 12.f));
				It->AddActorLocalRotation(FRotator(0.f, 0.f, 35.f));
			}
		}
		AddPiece(CampCylinder, FVector(30.f, 40.f, 6.f), FRotator(0.f, 30.f, 90.f), FVector(0.03f, 0.03f, 0.25f), CampIronCol, 0.5f);   // the ten-inch chisel
	}
}
