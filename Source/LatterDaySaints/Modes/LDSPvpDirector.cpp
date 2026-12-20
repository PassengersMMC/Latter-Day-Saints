#include "Modes/LDSPvpDirector.h"

#include "Abilities/LDSAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fonts/SlateFontInfo.h"
#include "Game/LDSPlayerState.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Styling/CoreStyle.h"
#include "Weapons/LDSWeaponComponent.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "World/LDSShopComponent.h"

ALDSPvpDirector::ALDSPvpDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
}

void ALDSPvpDirector::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALDSPvpDirector, Kind);
	DOREPLIFETIME(ALDSPvpDirector, Phase);
	DOREPLIFETIME(ALDSPvpDirector, Goal);
	DOREPLIFETIME(ALDSPvpDirector, Winner);
}

ELDSPvpKind ALDSPvpDirector::ParseOption(const FString& Mode)
{
	if (Mode.Equals(TEXT("duel"), ESearchCase::IgnoreCase)) { return ELDSPvpKind::Duel; }
	if (Mode.Equals(TEXT("gungame"), ESearchCase::IgnoreCase) || Mode.Equals(TEXT("gun"), ESearchCase::IgnoreCase)) { return ELDSPvpKind::GunGame; }
	return ELDSPvpKind::None;
}

FString ALDSPvpDirector::HostOptions(ELDSPvpKind K)
{
	return K == ELDSPvpKind::GunGame ? TEXT("listen?mode=gungame") : TEXT("listen?mode=duel");
}

const TArray<FName>& ALDSPvpDirector::Ladder()
{
	// main.js LADDER (4136)
	static const TArray<FName> L = { TEXT("carbine"), TEXT("smg"), TEXT("pump"), TEXT("battle"), TEXT("revolver"), TEXT("lmg"), TEXT("plasma"),
		TEXT("bolt"), TEXT("rocket"), TEXT("pistol"), TEXT("claw") };
	return L;
}

ALDSPvpDirector* ALDSPvpDirector::Get(const UWorld* World)
{
	if (World)
	{
		for (TActorIterator<ALDSPvpDirector> It(const_cast<UWorld*>(World)); It; ++It)
		{
			if (!It->IsActorBeingDestroyed()) { return *It; }
		}
	}
	return nullptr;
}

bool ALDSPvpDirector::PlayersCanHurt(const UWorld* World)
{
	const ALDSPvpDirector* D = Get(World);
	return D && D->Kind != ELDSPvpKind::None && D->Phase == ELDSPvpPhase::Live;
}

bool ALDSPvpDirector::IsPvp(const UWorld* World)
{
	const ALDSPvpDirector* D = Get(World);
	return D && D->Kind != ELDSPvpKind::None;
}

void ALDSPvpDirector::Configure(ELDSPvpKind K, int32 NewGoal)
{
	if (!HasAuthority()) { return; }
	Kind = K;
	Goal = FMath::Clamp(NewGoal, 1, 50);
	Phase = ELDSPvpPhase::Waiting;
	RespawnAt.Reset();
}

void ALDSPvpDirector::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() != NM_DedicatedServer && !IsRunningCommandlet())
	{
		ShowPlate();
	}
}

void ALDSPvpDirector::EndPlay(const EEndPlayReason::Type Reason)
{
	HidePlate();
	Super::EndPlay(Reason);
}

void ALDSPvpDirector::OnRep_Phase() {}

// ---------------------------------------------------------------------------------------- server

void ALDSPvpDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (HasAuthority() && Kind != ELDSPvpKind::None)
	{
		ServerTick(GetWorld()->GetTimeSeconds());
	}
}

void ALDSPvpDirector::BindPlayers()
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		ALDSPlayerState* PS = It->Get() ? It->Get()->GetPlayerState<ALDSPlayerState>() : nullptr;
		if (PS && PS->GetAttributes() && !Bound.Contains(PS))
		{
			Bound.Add(PS);
			PS->GetAttributes()->OnDeath.AddUObject(this, &ALDSPvpDirector::HandleDeath);
		}
	}
}

void ALDSPvpDirector::ServerTick(float Now)
{
	BindPlayers();
	int32 Players = 0;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (It->Get()->GetPawn() && It->Get()->GetPlayerState<ALDSPlayerState>()) { ++Players; }
	}

	if (Phase == ELDSPvpPhase::Waiting)
	{
		if (Players >= 2) { StartMatch(); }
		return;
	}
	if (Phase == ELDSPvpPhase::Over)
	{
		if (Now >= OverAt + NextMatchDelay)
		{
			if (Players >= 2) { StartMatch(); } else { Phase = ELDSPvpPhase::Waiting; }
		}
		return;
	}
	if (Players < 2)
	{
		Phase = ELDSPvpPhase::Waiting;
		NotifyAll(TEXT("Waiting for another player"), TEXT("A duel needs two."), 4.f);
		return;
	}

	// the fallen rise after RespawnDelay
	for (auto It = RespawnAt.CreateIterator(); It; ++It)
	{
		ALDSPlayerState* PS = It.Key().Get();
		if (!PS) { It.RemoveCurrent(); continue; }
		if (Now >= It.Value())
		{
			Respawn(PS);
			It.RemoveCurrent();
		}
	}

	// health returns after a few quiet seconds, as in the survival games
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		ALDSPlayerState* PS = It->Get() ? It->Get()->GetPlayerState<ALDSPlayerState>() : nullptr;
		ULDSAttributeSet* Attr = PS ? PS->GetAttributes() : nullptr;
		if (!Attr || Attr->IsDead()) { continue; }
		const float H = Attr->GetHealth();
		if (H < PS->RegenLastHealth - 0.01f) { PS->RegenLastHurt = static_cast<float>(Now); }
		if (H < Attr->GetMaxHealth() && Now - PS->RegenLastHurt > 4.0)
		{
			PS->GetAbilitySystemComponent()->SetNumericAttributeBase(ULDSAttributeSet::GetHealthAttribute(),
				FMath::Min(Attr->GetMaxHealth(), H + 12.f * GetWorld()->GetDeltaSeconds()));
		}
		PS->RegenLastHealth = Attr->GetHealth();
	}
}

void ALDSPvpDirector::StartMatch()
{
	RespawnAt.Reset();
	Winner.Empty();
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		ALDSPlayerState* PS = PC ? PC->GetPlayerState<ALDSPlayerState>() : nullptr;
		if (!PS || !PS->GetAttributes()) { continue; }
		PS->PvpKills = 0;
		PS->PvpRank = 0;
		PS->PvpDeaths = 0;
		PS->GetAttributes()->Revive();
		PS->RegenLastHealth = PS->GetAttributes()->GetHealth();
		PS->ResetForMatch();
		if (ULDSShopComponent* Shop = ULDSShopComponent::Get(PS)) { Shop->ResetPerks(); }
		PC->ResetIgnoreMoveInput();
		FVector At;
		if (PC->GetPawn() && PickSpawn(PC, At))
		{
			const float Yaw = (FieldCentre - At).Rotation().Yaw;
			PC->GetPawn()->TeleportTo(At, FRotator(0.f, Yaw, 0.f));
			PC->SetControlRotation(FRotator(0.f, Yaw, 0.f));
		}
		GiveKit(PS);
	}
	Phase = ELDSPvpPhase::Live;
	if (Kind == ELDSPvpKind::GunGame)
	{
		NotifyAll(TEXT("Gun game"), TEXT("Each kill earns the next weapon"), 4.f);
	}
	else
	{
		NotifyAll(TEXT("Duel"), FString::Printf(TEXT("First to %d wins"), Goal), 4.f);
	}
	UE_LOG(LogTemp, Display, TEXT("[pvp] match started: %s"), *Describe());
}

void ALDSPvpDirector::GiveKit(ALDSPlayerState* PS)
{
	APlayerController* PC = PS ? PS->GetPlayerController() : nullptr;
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	ULDSWeaponComponent* Weapons = Pawn ? Pawn->FindComponentByClass<ULDSWeaponComponent>() : nullptr;
	if (!Weapons) { return; }
	if (Kind == ELDSPvpKind::GunGame)
	{
		Weapons->SetSoleWeapon(Ladder()[FMath::Clamp(PS->PvpRank, 0, Ladder().Num() - 1)]);
	}
	else
	{
		Weapons->ResetLoadout();
	}
}

bool ALDSPvpDirector::PickSpawn(const APlayerController* Who, FVector& OutAt) const
{
	TArray<AActor*> Starts;
	UGameplayStatics::GetAllActorsOfClass(this, APlayerStart::StaticClass(), Starts);
	const float Z0 = Starts.Num() > 0 ? Starts[0]->GetActorLocation().Z : 0.f;
	bool bFound = false;
	for (int32 Try = 0; Try < 16; ++Try)
	{
		const float A = FMath::FRand() * UE_TWO_PI, R = RingMin + FMath::FRand() * (RingMax - RingMin);
		const FVector P = FieldCentre + FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, 0.f);
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSPvpSpawn), false);
		if (!GetWorld()->LineTraceSingleByChannel(Hit, FVector(P.X, P.Y, Z0 + 6000.f), FVector(P.X, P.Y, Z0 - 8000.f), ECC_WorldStatic, Params) || Hit.ImpactNormal.Z < 0.7f)
		{
			continue;
		}
		const FVector At = Hit.ImpactPoint + FVector(0.f, 0.f, 110.f);
		bool bClear = true;   // the browser keeps a spawn 8 m from the other player
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			const APawn* Other = It->Get() != Who ? It->Get()->GetPawn() : nullptr;
			if (Other && FVector::Dist2D(Other->GetActorLocation(), At) < 800.f) { bClear = false; }
		}
		OutAt = At;
		bFound = true;
		if (bClear) { break; }
	}
	if (!bFound && Starts.Num() > 0)
	{
		OutAt = Starts[FMath::RandRange(0, Starts.Num() - 1)]->GetActorLocation();
		bFound = true;
	}
	return bFound;
}

void ALDSPvpDirector::HandleDeath(AActor* Victim, AActor* Killer, float Damage)
{
	if (!HasAuthority() || Kind == ELDSPvpKind::None) { return; }
	ALDSPlayerState* VictimPS = Cast<ALDSPlayerState>(Victim);
	if (!VictimPS)
	{
		if (const APawn* P = Cast<APawn>(Victim)) { VictimPS = P->GetPlayerState<ALDSPlayerState>(); }
	}
	if (!VictimPS) { return; }
	ALDSPlayerState* KillerPS = Cast<ALDSPlayerState>(Killer);
	if (!KillerPS)
	{
		if (const APawn* P = Cast<APawn>(Killer)) { KillerPS = P->GetPlayerState<ALDSPlayerState>(); }
	}
	if (Phase != ELDSPvpPhase::Live)
	{
		return;
	}
	++VictimPS->PvpDeaths;
	if (APlayerController* PC = VictimPS->GetPlayerController()) { PC->SetIgnoreMoveInput(true); }
	RespawnAt.Add(VictimPS, GetWorld()->GetTimeSeconds() + RespawnDelay);

	if (KillerPS && KillerPS != VictimPS)
	{
		++KillerPS->PvpKills;
		KillerPS->AddPoints(KillPoints);
		Notify(VictimPS, FString::Printf(TEXT("%s got you"), *KillerPS->GetPlayerName()), TEXT("Back in three seconds"), 2.8f);
		Notify(KillerPS, FString::Printf(TEXT("You got %s"), *VictimPS->GetPlayerName()), TEXT(""), 2.2f);
		UE_LOG(LogTemp, Display, TEXT("[pvp] %s got %s (kills %d, rung %d)"), *KillerPS->GetPlayerName(), *VictimPS->GetPlayerName(), KillerPS->PvpKills, KillerPS->PvpRank);
		if (Kind == ELDSPvpKind::GunGame)
		{
			++KillerPS->PvpRank;
			if (KillerPS->PvpRank >= Ladder().Num())
			{
				Win(KillerPS);
				return;
			}
			GiveKit(KillerPS);   // the next gun, at once
		}
		else if (KillerPS->PvpKills >= Goal)
		{
			Win(KillerPS);
		}
	}
	else
	{
		Notify(VictimPS, TEXT("You fell"), TEXT("Back in three seconds"), 2.8f);
	}
}

void ALDSPvpDirector::Respawn(ALDSPlayerState* PS)
{
	APlayerController* PC = PS ? PS->GetPlayerController() : nullptr;
	if (!PC || !PS->GetAttributes()) { return; }
	PS->GetAttributes()->Revive();
	PS->RegenLastHealth = PS->GetAttributes()->GetHealth();
	PC->ResetIgnoreMoveInput();
	FVector At;
	if (APawn* Pawn = PC->GetPawn(); Pawn && PickSpawn(PC, At))
	{
		const float Yaw = (FieldCentre - At).Rotation().Yaw;
		Pawn->TeleportTo(At, FRotator(0.f, Yaw, 0.f));
		PC->SetControlRotation(FRotator(0.f, Yaw, 0.f));
	}
	GiveKit(PS);
}

void ALDSPvpDirector::Win(ALDSPlayerState* WinnerPS)
{
	Phase = ELDSPvpPhase::Over;
	OverAt = GetWorld()->GetTimeSeconds();
	Winner = WinnerPS ? WinnerPS->GetPlayerName() : FString();
	RespawnAt.Reset();
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		ALDSPlayerState* PS = It->Get() ? It->Get()->GetPlayerState<ALDSPlayerState>() : nullptr;
		if (!PS) { continue; }
		if (ULDSShopComponent* Shop = ULDSShopComponent::Get(PS))
		{
			Shop->ClientNotify(PS == WinnerPS ? FString(TEXT("You win the match")) : FString::Printf(TEXT("%s wins the match"), *Winner),
				TEXT("A new match begins."), PS == WinnerPS ? FName(TEXT("chime")) : NAME_None, 5.f, FString::Printf(TEXT("%s won the %s."), *Winner, Kind == ELDSPvpKind::GunGame ? TEXT("gun game") : TEXT("duel")));
		}
	}
	UE_LOG(LogTemp, Display, TEXT("[pvp] %s wins the match"), *Winner);
}

void ALDSPvpDirector::ForceWin(const FString& PlayerName)
{
	if (!HasAuthority()) { return; }
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		ALDSPlayerState* PS = It->Get() ? It->Get()->GetPlayerState<ALDSPlayerState>() : nullptr;
		if (PS && (PlayerName.IsEmpty() || PS->GetPlayerName().StartsWith(PlayerName)))
		{
			Win(PS);
			return;
		}
	}
}

void ALDSPvpDirector::Notify(ALDSPlayerState* PS, const FString& Title, const FString& Sub, float Secs)
{
	if (ULDSShopComponent* Shop = ULDSShopComponent::Get(PS))
	{
		Shop->ClientNotify(Title, Sub, NAME_None, Secs, TEXT(""));
	}
}

void ALDSPvpDirector::NotifyAll(const FString& Title, const FString& Sub, float Secs)
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (ALDSPlayerState* PS = It->Get() ? It->Get()->GetPlayerState<ALDSPlayerState>() : nullptr) { Notify(PS, Title, Sub, Secs); }
	}
}

FString ALDSPvpDirector::Describe() const
{
	const TCHAR* P = Phase == ELDSPvpPhase::Waiting ? TEXT("waiting") : Phase == ELDSPvpPhase::Live ? TEXT("live") : TEXT("over");
	FString S = FString::Printf(TEXT("%s goal %d phase %s winner '%s'"), Kind == ELDSPvpKind::GunGame ? TEXT("gungame") : Kind == ELDSPvpKind::Duel ? TEXT("duel") : TEXT("none"), Goal, P, *Winner);
	if (const AGameStateBase* GS = GetWorld() ? GetWorld()->GetGameState() : nullptr)
	{
		for (const APlayerState* Base : GS->PlayerArray)
		{
			if (const ALDSPlayerState* PS = Cast<ALDSPlayerState>(Base))
			{
				S += FString::Printf(TEXT(" | %s kills %d rung %d deaths %d"), *PS->GetPlayerName(), PS->PvpKills, PS->PvpRank, PS->PvpDeaths);
			}
		}
	}
	return S;
}

// ---------------------------------------------------------------------------------------- the score plate (every machine)

FString ALDSPvpDirector::KitLine(const ALDSPlayerState* PS) const
{
	if (Kind == ELDSPvpKind::GunGame)
	{
		return FString::Printf(TEXT("%d / %d"), FMath::Min(PS->PvpRank + 1, Ladder().Num()), Ladder().Num());
	}
	return FString::Printf(TEXT("%d"), PS->PvpKills);
}

FText ALDSPvpDirector::PlateText() const
{
	FString Out = Kind == ELDSPvpKind::GunGame ? TEXT("GUN GAME  ·  the knife wins") : FString::Printf(TEXT("DUEL  ·  first to %d"), Goal);
	if (Phase == ELDSPvpPhase::Waiting)
	{
		Out += TEXT("\nWaiting for another player…");
	}
	else if (const AGameStateBase* GS = GetWorld() ? GetWorld()->GetGameState() : nullptr)
	{
		TArray<const ALDSPlayerState*> Rows;
		for (const APlayerState* Base : GS->PlayerArray)
		{
			if (const ALDSPlayerState* PS = Cast<ALDSPlayerState>(Base)) { Rows.Add(PS); }
		}
		Rows.Sort([this](const ALDSPlayerState& A, const ALDSPlayerState& B)
		{
			return Kind == ELDSPvpKind::GunGame ? A.PvpRank > B.PvpRank : A.PvpKills > B.PvpKills;
		});
		const APlayerController* Local = GetWorld()->GetFirstPlayerController();
		for (const ALDSPlayerState* PS : Rows)
		{
			Out += FString::Printf(TEXT("\n%s%s   %s"), *PS->GetPlayerName(), Local && PS == Local->PlayerState ? TEXT(" (you)") : TEXT(""), *KitLine(PS));
		}
		if (Phase == ELDSPvpPhase::Over)
		{
			Out += FString::Printf(TEXT("\n%s wins the match"), *Winner);
		}
	}
	return FText::FromString(Out);
}

void ALDSPvpDirector::ShowPlate()
{
	UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (!Viewport || Plate.IsValid()) { return; }
	TWeakObjectPtr<ALDSPvpDirector> Weak(this);
	Plate = SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0.f, 20.f, 0.f, 0.f))
		[
			SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 18))
				.ColorAndOpacity(FLinearColor(0.95f, 0.89f, 0.76f))
				.ShadowOffset(FVector2D(1.5f, 1.5f))
				.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.9f))
				.Justification(ETextJustify::Center)
				.Text_Lambda([Weak]() { const ALDSPvpDirector* D = Weak.Get(); return D ? D->PlateText() : FText::GetEmpty(); })
		];
	Plate->SetVisibility(EVisibility::HitTestInvisible);
	Viewport->AddViewportWidgetContent(Plate.ToSharedRef(), 4);
}

void ALDSPvpDirector::HidePlate()
{
	if (Plate.IsValid() && GetWorld())
	{
		if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport()) { Viewport->RemoveViewportWidgetContent(Plate.ToSharedRef()); }
	}
	Plate.Reset();
}

// ---------------------------------------------------------------------------------------- console

namespace
{
	FAutoConsoleCommandWithWorldAndArgs GLDSPvpCmd(
		TEXT("LDSPvp"), TEXT("LDSPvp duel|gungame [goal] | stop | win [player] | status: the PvP games (server; needs two players to go live)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (!World || World->GetNetMode() == NM_Client) { return; }
			const FString Cmd = Args.IsValidIndex(0) ? Args[0].ToLower() : FString(TEXT("status"));
			ALDSPvpDirector* D = ALDSPvpDirector::Get(World);
			const ELDSPvpKind K = ALDSPvpDirector::ParseOption(Cmd);
			if (K != ELDSPvpKind::None)
			{
				if (!D)
				{
					FActorSpawnParameters P;
					P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					D = World->SpawnActor<ALDSPvpDirector>(ALDSPvpDirector::StaticClass(), FTransform::Identity, P);
				}
				if (D) { D->Configure(K, Args.IsValidIndex(1) ? FCString::Atoi(*Args[1]) : 5); }
			}
			else if (Cmd == TEXT("stop") && D) { D->Destroy(); }
			else if (Cmd == TEXT("win") && D) { D->ForceWin(Args.IsValidIndex(1) ? Args[1] : FString()); }
			UE_LOG(LogTemp, Display, TEXT("[pvp] %s"), D ? *D->Describe() : TEXT("no PvP game"));
		}));
}
