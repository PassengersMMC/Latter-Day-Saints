#include "Game/LDSGameMode.h"

#include "Campaign/LDSCampaignDirector.h"
#include "Game/LDSPlayerState.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Interaction/LDSInteractComponent.h"
#include "World/LDSDoor.h"
#include "World/LDSShopComponent.h"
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
	// ?mode=campaign: "The gold of Bentley Branch" (an ALDSWaveDirector subclass; see Campaign/LDSCampaignDirector.h).
	const bool bCampaign = UGameplayStatics::ParseOption(OptionsString, TEXT("mode")).Equals(TEXT("campaign"), ESearchCase::IgnoreCase);
	WaveDirector = GetWorld()->SpawnActor<ALDSWaveDirector>(bCampaign ? ALDSCampaignDirector::StaticClass() : ALDSWaveDirector::StaticClass(), FTransform::Identity, Params);
	if (WaveDirector && !FApp::IsUnattended())
	{
		if (ALDSCampaignDirector* Campaign = Cast<ALDSCampaignDirector>(WaveDirector))
		{
			Campaign->StartCampaign();
		}
		else
		{
			WaveDirector->StartMatch();
		}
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

void ALDSGameMode::RestartPlayer(AController* NewPlayer)
{
	Super::RestartPlayer(NewPlayer);
	if (!NewPlayer)
	{
		return;
	}
	if (APlayerState* PS = NewPlayer->PlayerState)
	{
		if (!PS->FindComponentByClass<ULDSShopComponent>())
		{
			ULDSShopComponent* Shop = NewObject<ULDSShopComponent>(PS, TEXT("ShopComponent"));
			Shop->RegisterComponent();
		}
	}
	if (APawn* Pawn = NewPlayer->GetPawn())
	{
		if (!Pawn->FindComponentByClass<ULDSInteractComponent>())
		{
			ULDSInteractComponent* Interact = NewObject<ULDSInteractComponent>(Pawn, TEXT("InteractComponent"));
			Interact->RegisterComponent();
		}
	}
}

void ALDSGameMode::LDSPoints(int32 Amount)
{
#if !UE_BUILD_SHIPPING
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (ALDSPlayerState* PS = (*It)->GetPlayerState<ALDSPlayerState>())
		{
			PS->AddPoints(Amount);
		}
	}
#endif
}

void ALDSGameMode::LDSUse()
{
#if !UE_BUILD_SHIPPING
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (APawn* Pawn = PC->GetPawn())
		{
			if (ULDSInteractComponent* C = Pawn->FindComponentByClass<ULDSInteractComponent>())
			{
				C->Use();
			}
		}
	}
#endif
}

void ALDSGameMode::LDSOpenDoors()
{
#if !UE_BUILD_SHIPPING
	for (TActorIterator<ALDSDoor> It(GetWorld()); It; ++It)
	{
		It->Open();
	}
#endif
}
