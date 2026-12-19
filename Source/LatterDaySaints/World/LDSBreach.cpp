#include "World/LDSBreach.h"
#include "Audio/LDSSound.h"

#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/LDSPlayerState.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"

namespace
{
const TCHAR* CylinderPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
const TCHAR* CubePath = TEXT("/Engine/BasicShapes/Cube.Cube");
const TCHAR* SpherePath = TEXT("/Engine/BasicShapes/Sphere.Sphere");

UMaterialInterface* FortMat(const TCHAR* Name)
{
	return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/World/Fort/%s.%s"), Name, Name));
}
}

ALDSBreach::ALDSBreach()
{
	PrimaryActorTick.bCanEverTick = false;
	bSnapToFloor = false;   // the build script puts it on the true floor; the planks need no re-snap at runtime
	InteractRadius = 260.f;
	InteractOffset = FVector(-120.f, 0.f, 80.f);   // the browser measures from a point 1.2 m inside the opening

	// Frame, in cm. Local X is out of the field, Y along the wire, Z up. (Browser metres: posts at s = +-1.25, lintel at 2.4,
	// sill at 0.12, braces from the ground 1 m outside up to the posts.)
	for (int32 Side : { -1, 1 })
	{
		const FName PostName = Side < 0 ? TEXT("PostL") : TEXT("PostR");
		Timber.Add(Stick(PostName, FVector(0, Side * 125.f, -30.f), FVector(0, Side * 125.f, 245.f), 10.f, true));
		const FName BraceName = Side < 0 ? TEXT("BraceL") : TEXT("BraceR");
		Timber.Add(Stick(BraceName, FVector(100.f, Side * 125.f, 10.f), FVector(8.f, Side * 122.f, 170.f), 6.f, false));
	}
	Timber.Add(Stick(TEXT("Lintel"), FVector(0, -150.f, 240.f), FVector(0, 150.f, 240.f), 10.f, true));
	Timber.Add(Stick(TEXT("Sill"), FVector(0, -125.f, 12.f), FVector(0, 125.f, 12.f), 8.f, false));

	// The emblem plaque (a brass disc facing in, toward the players) and the lamp.
	Plaque = AddMesh(TEXT("Plaque"), CylinderPath, FVector(-11.5f, 0.f, 242.f), FRotator(0.f, 0.f, 90.f), FVector(0.4f, 0.04f, 0.4f));
	Plaque->SetCollisionProfileName(TEXT("NoCollision"));
	LampGlobe = AddMesh(TEXT("LampGlobe"), SpherePath, FVector(-13.f, 0.f, 212.f), FRotator::ZeroRotator, FVector(0.1f));
	LampGlobe->SetCollisionProfileName(TEXT("NoCollision"));
	LampLight = AddLight(TEXT("LampLight"), FVector(-70.f, 0.f, 215.f), FLinearColor(1.f, 0.62f, 0.25f), 40.f, 650.f);

	// Planks: 262 x 17 x 4.5 cm, a hand's width apart, tilted a degree or two, set 13 cm inside the posts' centre line.
	for (int32 k = 0; k < MaxPlanks; ++k)
	{
		const float Tilt = ((k * 37) % 7 - 3) * 0.012f * 57.2958f;
		UStaticMeshComponent* P = AddMesh(*FString::Printf(TEXT("Plank%d"), k), CubePath,
			FVector(-13.f, (k % 2 ? 3.f : -3.f), 42.f + k * 38.f), FRotator(0.f, 0.f, Tilt), FVector(0.045f, 2.62f, 0.17f));
		P->SetCollisionProfileName(TEXT("NoCollision"));   // the blocker below is what stops pawns; shots pass between the boards
		Planks.Add(P);
	}

	// Pawn-only blocker across the opening. Nothing else collides with it, so ECC_Visibility passes.
	Blocker = CreateDefaultSubobject<UBoxComponent>(TEXT("Blocker"));
	Blocker->SetupAttachment(Root);
	Blocker->SetBoxExtent(FVector(14.f, 122.f, 135.f));
	Blocker->SetRelativeLocation(FVector(-6.f, 0.f, 115.f));
	Blocker->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Blocker->SetCollisionObjectType(ECC_WorldStatic);
	Blocker->SetCollisionResponseToAllChannels(ECR_Ignore);
	Blocker->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	Blocker->SetCanEverAffectNavigation(false);
	Blocker->SetHiddenInGame(true);
}

UStaticMeshComponent* ALDSBreach::Stick(const FName Name, const FVector& A, const FVector& B, float RadiusCm, bool bCollide)
{
	const FVector D = B - A;
	const float Len = D.Size();
	const FQuat Q = FQuat::FindBetweenNormals(FVector::UpVector, D / Len);
	UStaticMeshComponent* C = AddMesh(Name, CylinderPath, (A + B) * 0.5f, Q.Rotator(), FVector(RadiusCm * 2.f / 100.f, RadiusCm * 2.f / 100.f, Len / 100.f));
	if (!bCollide)
	{
		C->SetCollisionProfileName(TEXT("NoCollision"));
	}
	return C;
}

void ALDSBreach::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyMaterials();
	ApplyBoards();
}

void ALDSBreach::ApplyMaterials()
{
	if (UMaterialInterface* Wood = FortMat(TEXT("M_FortWood")))
	{
		for (UStaticMeshComponent* C : Timber) { if (C) C->SetMaterial(0, Wood); }
	}
	if (UMaterialInterface* PlankMat = FortMat(TEXT("M_FortPlank")))
	{
		for (UStaticMeshComponent* C : Planks) { if (C) C->SetMaterial(0, PlankMat); }
	}
	if (UMaterialInterface* Brass = FortMat(TEXT("M_FortBrass")))
	{
		Plaque->SetMaterial(0, Brass);
	}
	if (UMaterialInterface* Lamp = FortMat(TEXT("M_FortLamp")))
	{
		LampGlobe->SetMaterial(0, Lamp);
	}
}

void ALDSBreach::BeginPlay()
{
	Super::BeginPlay();   // registers with the interact component
	ApplyBoards();
}

void ALDSBreach::EndPlay(const EEndPlayReason::Type Reason)
{
	Super::EndPlay(Reason);
}

void ALDSBreach::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALDSBreach, Boards);
}

void ALDSBreach::OnRep_Boards()
{
	ApplyBoards();
}

void ALDSBreach::ApplyBoards()
{
	if (LastBoards >= 0 && Boards != LastBoards && GetNetMode() != NM_DedicatedServer)
	{
		ULDSSound::PlayNamedAtLocation(this, Boards < LastBoards ? TEXT("plank_tear") : TEXT("plank_board"), GetActorLocation() + FVector(0.f, 0.f, 120.f), ELDSAttenuation::World);
	}
	LastBoards = Boards;
	for (int32 k = 0; k < Planks.Num(); ++k)
	{
		if (Planks[k])
		{
			Planks[k]->SetVisibility(k < Boards);
		}
	}
	// Any plank up: pawns can't pass.
	Blocker->SetCollisionEnabled(Boards > 0 ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
}

bool ALDSBreach::TearPlank()
{
	if (!HasAuthority() || Boards <= 0)
	{
		return false;
	}
	--Boards;
	ApplyBoards();
	return true;
}

bool ALDSBreach::BoardPlank(APawn* Boarder)
{
	if (!HasAuthority() || Boards >= MaxPlanks)
	{
		return false;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - LastBoardTime < 0.45f)
	{
		return false;
	}
	LastBoardTime = Now;
	++Boards;
	ApplyBoards();
	if (Boarder)
	{
		if (ALDSPlayerState* PS = Boarder->GetPlayerState<ALDSPlayerState>())
		{
			PS->AddPoints(PointsPerPlank);
		}
	}
	return true;
}

void ALDSBreach::ResetPlanks()
{
	if (HasAuthority())
	{
		Boards = MaxPlanks;
		ApplyBoards();
	}
}

bool ALDSBreach::GetInteractionPrompt(const APawn* User, FText& OutPrompt) const
{
	if (Boards >= MaxPlanks)
	{
		return false;
	}
	OutPrompt = FText::FromString(FString::Printf(TEXT("F  ·  Board the breach  ·  %d of %d  ·  %d points a plank"), Boards, MaxPlanks, PointsPerPlank));
	return true;
}

FText ALDSBreach::Interact(APawn* User)
{
	BoardPlank(User);
	return FText::GetEmpty();
}

void ALDSBreach::GetAllBreaches(const UWorld* World, TArray<ALDSBreach*>& Out)
{
	Out.Reset();
	if (!World) { return; }
	for (TActorIterator<ALDSBreach> It(const_cast<UWorld*>(World)); It; ++It)
	{
		Out.Add(*It);
	}
	Out.Sort([](const ALDSBreach& A, const ALDSBreach& B) { return A.BreachIndex < B.BreachIndex; });
}

ALDSBreach* ALDSBreach::FindNearestBreach(const UWorld* World, const FVector& Location, bool bOnlyBlocked)
{
	ALDSBreach* Best = nullptr;
	ALDSBreach* BestAny = nullptr;
	float BestD = TNumericLimits<float>::Max();
	float BestAnyD = TNumericLimits<float>::Max();
	if (!World) { return nullptr; }
	for (TActorIterator<ALDSBreach> It(const_cast<UWorld*>(World)); It; ++It)
	{
		const float D = FVector::DistSquared2D(It->GetActorLocation(), Location);
		if (D < BestAnyD) { BestAnyD = D; BestAny = *It; }
		if (It->Boards > 0 && D < BestD) { BestD = D; Best = *It; }
	}
	return (bOnlyBlocked && Best) ? Best : BestAny;
}

// ---- console: LDSBreach list | tear [i|all] | board [i|all] | reset | goto i
static void LDSBreachCommand(const TArray<FString>& Args, UWorld* World)
{
	TArray<ALDSBreach*> All;
	ALDSBreach::GetAllBreaches(World, All);
	const FString Verb = Args.Num() ? Args[0].ToLower() : TEXT("list");
	if (Verb == TEXT("list"))
	{
		for (ALDSBreach* B : All)
		{
			UE_LOG(LogTemp, Display, TEXT("[breach] #%d planks %d at %s out %s"), B->BreachIndex, B->NumPlanks(), *B->GetActorLocation().ToString(), *B->GetOutward().ToString());
		}
		UE_LOG(LogTemp, Display, TEXT("[breach] %d breaches"), All.Num());
		return;
	}
	APawn* Pawn = nullptr;
	if (APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr) { Pawn = PC->GetPawn(); }
	ALDSBreach* Pick = nullptr;
	const bool bAll = Args.Num() > 1 && Args[1].ToLower() == TEXT("all");
	if (Args.Num() > 1 && !bAll)
	{
		const int32 I = FCString::Atoi(*Args[1]);
		for (ALDSBreach* B : All) { if (B->BreachIndex == I) { Pick = B; } }
	}
	else if (Pawn)
	{
		Pick = ALDSBreach::FindNearestBreach(World, Pawn->GetActorLocation());
	}
	if (Verb == TEXT("goto") && Pick && Pawn)
	{
		// TeleportTo refuses a spot that overlaps anything (it silently left the player where they were); sweep-free move instead.
		const FVector Dest = Pick->GetInsidePoint(250.f) + FVector(0, 0, 100.f);
		if (!Pawn->TeleportTo(Dest, Pawn->GetActorRotation()))
		{
			Pawn->SetActorLocation(Dest, false, nullptr, ETeleportType::TeleportPhysics);
		}
		if (APlayerController* PC = World->GetFirstPlayerController()) { PC->SetControlRotation(FRotator(0.f, (-Pick->GetOutward()).Rotation().Yaw + 180.f, 0.f)); }
		return;
	}
	for (ALDSBreach* B : bAll ? All : TArray<ALDSBreach*>{ Pick })
	{
		if (!B) { continue; }
		bool bOk = false;
		if (Verb == TEXT("tear")) { bOk = B->TearPlank(); }
		else if (Verb == TEXT("board")) { bOk = B->BoardPlank(Pawn); }
		else if (Verb == TEXT("reset")) { B->ResetPlanks(); bOk = true; }
		UE_LOG(LogTemp, Display, TEXT("[breach] %s #%d -> %s, planks %d, open %d"), *Verb, B->BreachIndex, bOk ? TEXT("ok") : TEXT("no"), B->NumPlanks(), B->IsOpen());
	}
}

static FAutoConsoleCommandWithWorldAndArgs GLDSBreachCmd(
	TEXT("LDSBreach"), TEXT("LDSBreach list | tear [i|all] | board [i|all] | reset [i|all] | goto i  (default: the breach nearest the player)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(LDSBreachCommand));
