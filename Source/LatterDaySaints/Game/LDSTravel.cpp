#include "Game/LDSTravel.h"

#include "Abilities/LDSAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Campaign/LDSCampaignDirector.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/LDSGameMode.h"
#include "Game/LDSPlayerState.h"
#include "Game/LDSWaveDirector.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Modes/LDSExploreDirector.h"
#include "Modes/LDSModeDirector.h"
#include "Modes/LDSPvpDirector.h"
#include "TimerManager.h"
#include "UI/LDSHUDSubsystem.h"
#include "Weapons/LDSWeaponComponent.h"
#include "World/LDSPortal.h"
#include "World/LDSShopComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDSTravel, Log, All);

ULDSTravelSubsystem* ULDSTravelSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<ULDSTravelSubsystem>() : nullptr;
}

bool ULDSTravelSubsystem::CanTravel(const UWorld* World)
{
	if (!World) { return false; }
	// A mode's director (the Rig, monsters) and PvP stay where they began: the browser shuts the town's pillars outside survival.
	for (TActorIterator<ALDSModeDirector> It(const_cast<UWorld*>(World)); It; ++It) { return false; }
	for (TActorIterator<ALDSExploreDirector> It(const_cast<UWorld*>(World)); It; ++It) { return false; }
	for (TActorIterator<ALDSPvpDirector> It(const_cast<UWorld*>(World)); It; ++It) { return false; }
	return true;
}

bool ULDSTravelSubsystem::Go(APawn* Pawn, const FString& Map, int32 ArrivalPortalId, const FString& ArrivalTitle, const FString& ArrivalSub)
{
	UWorld* World = Pawn ? Pawn->GetWorld() : nullptr;
	if (!World || !World->GetAuthGameMode()) { return false; }
	APlayerController* PC = Cast<APlayerController>(Pawn->GetController());
	ALDSPlayerState* PS = PC ? PC->GetPlayerState<ALDSPlayerState>() : nullptr;

	FLDSTravelState S;
	S.bValid = true;
	S.ArrivalPortalId = ArrivalPortalId;
	S.ArrivalTitle = ArrivalTitle;
	S.ArrivalSub = ArrivalSub;
	if (PS)
	{
		S.Points = PS->GetPoints();
		if (ULDSAttributeSet* A = PS->GetAttributes()) { S.HealthFraction = A->GetMaxHealth() > 0.f ? FMath::Clamp(A->GetHealth() / A->GetMaxHealth(), 0.05f, 1.f) : 1.f; }
		if (ULDSShopComponent* Shop = ULDSShopComponent::Get(PS)) { Shop->ExportState(S.PerkBits, S.Forged, S.Carried, S.SlotOf); }
	}
	if (const ULDSWeaponComponent* W = Pawn->FindComponentByClass<ULDSWeaponComponent>())
	{
		S.Kit = W->GetKit();
		S.CurrentIndex = W->GetCurrentIndex();
	}
	for (TActorIterator<ALDSWaveDirector> It(World); It; ++It)
	{
		S.bWaveRunning = It->IsRunning();
		S.Wave = It->GetWave();
		S.LullLeft = It->IsLull() ? It->GetLullLeft() : 0.f;
		S.bCampaign = Cast<ALDSCampaignDirector>(*It) != nullptr;
		break;
	}
	Pending = S;

	const FString Level = FString::Printf(TEXT("/Game/Maps/%s"), *Map);
	const FString Options = S.bCampaign ? ALDSCampaignDirector::MapOptions() : FString();
	const FString URL = Options.IsEmpty() ? Level : Level + TEXT("?") + Options;
	UE_LOG(LogLDSTravel, Display, TEXT("[travel] %s: wave %d (lull %.0f s), %d points, %d guns -> %s portal %d"), *World->GetMapName(), S.Wave, S.LullLeft, S.Points, S.Kit.Num(), *URL, ArrivalPortalId);
	if (World->GetNetMode() == NM_ListenServer)
	{
		World->ServerTravel(URL + TEXT("?listen"), true);
	}
	else
	{
		UGameplayStatics::OpenLevel(World, FName(*Level), true, Options);
	}
	return true;
}

void ULDSTravelSubsystem::BeginArrival(UWorld* World)
{
	if (!Pending.bValid || !World) { return; }
	Tries = 0;
	TWeakObjectPtr<UWorld> W(World);
	World->GetTimerManager().SetTimer(ArriveTimer, FTimerDelegate::CreateUObject(this, &ULDSTravelSubsystem::Arrive, W), 0.25f, false);
}

void ULDSTravelSubsystem::Arrive(TWeakObjectPtr<UWorld> WeakWorld)
{
	UWorld* World = WeakWorld.Get();
	if (!World || !Pending.bValid) { return; }
	APlayerController* PC = World->GetFirstPlayerController();
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	ALDSPortal* Door = nullptr;
	for (TActorIterator<ALDSPortal> It(World); It; ++It)
	{
		if (It->PortalId == Pending.ArrivalPortalId) { Door = *It; break; }
	}
	if (!Pawn || !Door)
	{
		// The player or the portals may still be streaming in.
		if (++Tries < 20)
		{
			World->GetTimerManager().SetTimer(ArriveTimer, FTimerDelegate::CreateUObject(this, &ULDSTravelSubsystem::Arrive, WeakWorld), 0.25f, false);
			return;
		}
		UE_LOG(LogLDSTravel, Warning, TEXT("[travel] no pawn or no portal %d after %d tries: staying at the player start"), Pending.ArrivalPortalId, Tries);
	}
	else
	{
		Door->PlaceArrival(Pawn);
	}
	if (Pawn) { Restore(Pawn); }
	if (PC && !Pending.ArrivalTitle.IsEmpty())
	{
		ULDSHUDSubsystem::ShowCaption(PC, FText::FromString(Pending.ArrivalTitle), FText::FromString(Pending.ArrivalSub), 3.f);
	}
	UE_LOG(LogLDSTravel, Display, TEXT("[travel] arrived at portal %d: wave %d, %d points"), Pending.ArrivalPortalId, Pending.Wave, Pending.Points);
	Pending = FLDSTravelState();
}

void ULDSTravelSubsystem::Restore(APawn* Pawn)
{
	APlayerController* PC = Cast<APlayerController>(Pawn->GetController());
	ALDSPlayerState* PS = PC ? PC->GetPlayerState<ALDSPlayerState>() : nullptr;
	if (PS)
	{
		if (ULDSShopComponent* Shop = ULDSShopComponent::Get(PS)) { Shop->ImportState(Pending.PerkBits, Pending.Forged, Pending.Carried, Pending.SlotOf); }
		const int32 Delta = Pending.Points - PS->GetPoints();
		if (Delta != 0) { PS->AddPoints(Delta); }
		if (ULDSAttributeSet* A = PS->GetAttributes())
		{
			if (UAbilitySystemComponent* ASC = PS->GetAbilitySystemComponent())
			{
				ASC->SetNumericAttributeBase(ULDSAttributeSet::GetHealthAttribute(), FMath::Max(1.f, A->GetMaxHealth() * Pending.HealthFraction));
			}
			PS->RegenLastHealth = A->GetHealth();
		}
	}
	if (ULDSWeaponComponent* W = Pawn->FindComponentByClass<ULDSWeaponComponent>())
	{
		if (Pending.Kit.Num() > 0) { W->RestoreKit(Pending.Kit, Pending.CurrentIndex); }
	}
}
