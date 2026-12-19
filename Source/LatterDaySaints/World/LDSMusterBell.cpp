#include "World/LDSMusterBell.h"

#include "Components/StaticMeshComponent.h"
#include "Audio/LDSSound.h"
#include "Game/LDSGameMode.h"
#include "Game/LDSWaveDirector.h"
#include "GameFramework/Pawn.h"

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
	const ALDSGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ALDSGameMode>() : nullptr;
	const ALDSWaveDirector* D = GM ? GM->GetWaveDirector() : nullptr;
	return D && D->IsRunning() && D->IsLull();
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
	if (!D || !D->IsRunning() || !D->IsLull())
	{
		return Deny(TEXT("The dead are already here"));
	}
	SwingTime = GetWorld()->GetTimeSeconds();
	ULDSSound::PlayNamedAtLocation(this, TEXT("bell_muster"), GetActorLocation() + FVector(0.f, 0.f, 200.f), ELDSAttenuation::World);
	D->CallNextWave();
	return FText::FromString(TEXT("The muster bell  ·  they are coming"));
}

void ALDSMusterBell::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float T = GetWorld()->GetTimeSeconds() - SwingTime;
	const float Angle = T < 2.6f ? FMath::Sin(T * 9.f) * 14.f * FMath::Exp(-T * 1.1f) : 0.f;
	Bell->SetRelativeRotation(FRotator(0.f, 0.f, Angle));   // swings on the frame's crossbeam (local X axis roll... adjusted after a look)
}
