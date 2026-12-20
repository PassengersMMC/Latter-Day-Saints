#include "Game/LDSGameMode.h"

#include "Campaign/LDSCampaignDirector.h"
#include "Modes/LDSExploreDirector.h"
#include "Modes/LDSModeDirector.h"
#include "Modes/LDSPvpDirector.h"
#include "Game/LDSPlayerState.h"
#include "Game/LDSTravel.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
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

	// Arriving through the pillars from the other map (Game/LDSTravel): the snapshot is applied in a moment, once the pawn and the portals are up.
	if (ULDSTravelSubsystem* Travel = ULDSTravelSubsystem::Get(this)) { Travel->BeginArrival(GetWorld()); }

	// ?mode=explore | walk (?study=woods|town|river) | rig | monsters: the single-player modes (Modes/*), each with no survival waves.
	{
		const FString ModeOpt = UGameplayStatics::ParseOption(OptionsString, TEXT("mode"));
		FActorSpawnParameters ModeParams;
		ModeParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const bool bExplore = ModeOpt.Equals(TEXT("explore"), ESearchCase::IgnoreCase), bWalk = ModeOpt.Equals(TEXT("walk"), ESearchCase::IgnoreCase);
		if (bExplore || bWalk)
		{
			if (ALDSExploreDirector* E = GetWorld()->SpawnActor<ALDSExploreDirector>(ALDSExploreDirector::StaticClass(), FTransform::Identity, ModeParams))
			{
				const ELDSWalkStudy Study = ALDSExploreDirector::ParseStudy(UGameplayStatics::ParseOption(OptionsString, TEXT("study")));
				if (bWalk) { E->StartWalk(Study == ELDSWalkStudy::None ? ELDSWalkStudy::Woods : Study); }
				else { E->StartExplore(); }
			}
			return;
		}
		// ?mode=duel | gungame (&goal=N): the PvP games, hosted with ?listen (Modes/LDSPvpDirector); no waves, no monsters.
		const ELDSPvpKind Pvp = ALDSPvpDirector::ParseOption(ModeOpt);
		if (Pvp != ELDSPvpKind::None)
		{
			if (ALDSPvpDirector* P = GetWorld()->SpawnActorDeferred<ALDSPvpDirector>(ALDSPvpDirector::StaticClass(), FTransform::Identity))
			{
				P->Configure(Pvp, UGameplayStatics::HasOption(OptionsString, TEXT("goal")) ? FCString::Atoi(*UGameplayStatics::ParseOption(OptionsString, TEXT("goal"))) : 5);
				P->FinishSpawning(FTransform::Identity);
			}
			return;
		}
		const ELDSModeKind Kind = ALDSModeDirector::ParseOption(ModeOpt);
		if (Kind != ELDSModeKind::None)
		{
			ALDSModeDirector* D = GetWorld()->SpawnActor<ALDSModeDirector>(ALDSModeDirector::StaticClass(), FTransform::Identity, ModeParams);
			WaveDirector = D;
			if (D && !FApp::IsUnattended()) { D->StartMode(Kind); }
			return;
		}
	}

	if (!bSurvival || UGameplayStatics::HasOption(OptionsString, TEXT("nowaves")))
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// ?mode=campaign: "The gold of Bentley Branch" (an ALDSWaveDirector subclass; see Campaign/LDSCampaignDirector.h).
	const bool bCampaign = UGameplayStatics::ParseOption(OptionsString, TEXT("mode")).Equals(TEXT("campaign"), ESearchCase::IgnoreCase);
	WaveDirector = GetWorld()->SpawnActor<ALDSWaveDirector>(bCampaign ? ALDSCampaignDirector::StaticClass() : ALDSWaveDirector::StaticClass(), FTransform::Identity, Params);
	// The run carried over from the other map carries on at the same wave, in the lull it was in.
	if (const ULDSTravelSubsystem* Travel = ULDSTravelSubsystem::Get(this); WaveDirector && Travel && Travel->HasPending() && Travel->GetPending().bWaveRunning)
	{
		WaveDirector->ResumeMatch(Travel->GetPending().Wave, Travel->GetPending().LullLeft);
		return;
	}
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
	else if (Action == TEXT("sunset"))
	{
		// Force the night phase now (only in an afternoon: a normal wave with a night list waiting).
		UE_LOG(LogTemp, Log, TEXT("[LDSDay] LDSWaves sunset: %s"), WaveDirector->ForceSunset() ? TEXT("sun going down") : TEXT("no afternoon to end"));
	}
}

void ALDSGameMode::LDSTravel(const FString& Map, int32 ArrivalPortalId)
{
#if !UE_BUILD_SHIPPING
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (ULDSTravelSubsystem* Travel = ULDSTravelSubsystem::Get(this))
		{
			Travel->Go(PC->GetPawn(), Map, ArrivalPortalId, Map, FString());
		}
	}
#endif
}

AActor* ALDSGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	TArray<AActor*> Starts;
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		Starts.Add(*It);
	}
	if (Starts.Num() == 0)
	{
		return Super::ChoosePlayerStart_Implementation(Player);
	}
	static int32 Next = 0;
	return Starts[(Next++) % Starts.Num()];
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
