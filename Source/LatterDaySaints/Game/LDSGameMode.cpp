#include "Game/LDSGameMode.h"

#include "Game/LDSPlayerState.h"
#include "Game/LDSWaveDirector.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Player/LDSCharacter.h"

ALDSGameMode::ALDSGameMode()
{
	DefaultPawnClass = ALDSCharacter::StaticClass();
	PlayerStateClass = ALDSPlayerState::StaticClass();
}

void ALDSGameMode::StartPlay()
{
	Super::StartPlay();

	if (!bSurvival || UGameplayStatics::HasOption(OptionsString, TEXT("nowaves")))
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	WaveDirector = GetWorld()->SpawnActor<ALDSWaveDirector>(ALDSWaveDirector::StaticClass(), FTransform::Identity, Params);
	if (WaveDirector && !FApp::IsUnattended())
	{
		WaveDirector->StartMatch();
	}
}

void ALDSGameMode::LDSWaves(const FString& Action)
{
	if (!WaveDirector)
	{
		return;
	}
	if (Action == TEXT("start"))
	{
		WaveDirector->StartMatch();
	}
	else if (Action == TEXT("stop"))
	{
		WaveDirector->StopMatch();
	}
	else if (Action == TEXT("skip"))
	{
		WaveDirector->SkipLull();
	}
	else if (Action == TEXT("kill"))
	{
		WaveDirector->KillAll();
	}
}
