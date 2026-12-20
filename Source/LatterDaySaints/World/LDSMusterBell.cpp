#include "World/LDSMusterBell.h"

#include "Components/StaticMeshComponent.h"
#include "Audio/LDSSound.h"
#include "Game/LDSGameMode.h"
#include "Game/LDSWaveDirector.h"
#include "GameFramework/Pawn.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

ALDSMusterBell::ALDSMusterBell()
{
	bSnapToFloor = true;
	InteractRadius = 220.f;
	InteractOffset = FVector(0.f, 0.f, 120.f);
	Frame = AddMesh(TEXT("Frame"), TEXT("/Game/Imported/BrowserGame/Props/musterbell/musterbell/StaticMeshes/frame.frame"));
	Bell = AddMesh(TEXT("Bell"), TEXT("/Game/Imported/BrowserGame/Props/musterbell/musterbell/StaticMeshes/bell.bell"));
	Bell->SetCollisionProfileName(TEXT("NoCollision"));
}

void ALDSMusterBell::BeginPlay()
{
	Super::BeginPlay();
}

bool ALDSMusterBell::IsLull() const
{
	// The director replicates, so a client finds it too (not through the game mode, which only the server has).
	const ALDSWaveDirector* D = nullptr;
	for (TActorIterator<ALDSWaveDirector> It(GetWorld()); It; ++It) { D = *It; break; }
	// Not while the players lie fallen, and not once the bell has been rung (the wave is 2.5 s off).
	return D && D->IsRunning() && D->IsLull() && !D->IsWiped() && D->GetLullLeft() > D->BellDelay + 0.2f;
}

bool ALDSMusterBell::GetInteractionPrompt(const APawn* User, FText& OutPrompt) const
{
	// Only the host knows the director, so a client sees no prompt (until the wave state is exposed to clients).
	if (!IsLull())
	{
		return false;
	}
	OutPrompt = FText::FromString(TEXT("F  ·  Ring the muster bell  ·  call the next wave"));
	return true;
}

FText ALDSMusterBell::Interact(APawn* User)
{
	const ALDSGameMode* GM = GetWorld()->GetAuthGameMode<ALDSGameMode>();
	ALDSWaveDirector* D = GM ? GM->GetWaveDirector() : nullptr;
	if (!D || !D->IsRunning() || !D->IsLull() || D->IsWiped())
	{
		return Deny(TEXT("The dead are already here"));
	}
	if (D->GetLullLeft() <= D->BellDelay + 0.2f)
	{
		return FText::GetEmpty();   // already rung
	}
	SwingTime = GetWorld()->GetTimeSeconds();
	++Rings;
	D->CallNextWave();   // plays the bell itself (once: a second ring here doubled it)
	return FText::FromString(TEXT("The muster bell  ·  they are coming"));
}

void ALDSMusterBell::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALDSMusterBell, Rings);
}

void ALDSMusterBell::OnRep_Rings()
{
	SwingTime = GetWorld()->GetTimeSeconds();
	ULDSSound::PlayUI(this, TEXT("bell_muster"));
}

void ALDSMusterBell::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float T = GetWorld()->GetTimeSeconds() - SwingTime;
	const float Angle = T < 2.6f ? FMath::Sin(T * 9.f) * 14.f * FMath::Exp(-T * 1.1f) : 0.f;
	Bell->SetRelativeRotation(FRotator(0.f, 0.f, Angle));   // swings on the frame's crossbeam (local X axis roll... adjusted after a look)
}
