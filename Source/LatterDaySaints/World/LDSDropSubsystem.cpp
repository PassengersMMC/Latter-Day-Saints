#include "World/LDSDropSubsystem.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Enemies/LDSEnemy.h"
#include "Game/LDSPlayerState.h"
#include "Game/LDSWaveDirector.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Abilities/LDSGameplayTags.h"
#include "Combat/LDSCombatLibrary.h"
#include "World/LDSBreach.h"
#include "World/LDSDoor.h"
#include "World/LDSForgeFinish.h"
#include "World/LDSMysteryBox.h"
#include "World/LDSRelic.h"

namespace
{
	const FVector DropTownOrigin(42000.f, 0.f, 0.f);   // bentley_valley.json town_centre_world_cm
}

bool ULDSDropSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* W = Cast<UWorld>(Outer);
	return W && W->IsGameWorld() && W->GetNetMode() != NM_Client;
}

void ULDSDropSubsystem::OnWorldBeginPlay(UWorld& W)
{
	Super::OnWorldBeginPlay(W);
	SpawnedHandle = W.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateUObject(this, &ULDSDropSubsystem::Bind));
	for (TActorIterator<ALDSEnemy> It(&W); It; ++It)
	{
		Bind(*It);
	}
}

void ULDSDropSubsystem::Deinitialize()
{
	if (UWorld* W = GetWorld())
	{
		W->RemoveOnActorSpawnedHandler(SpawnedHandle);
	}
	Super::Deinitialize();
}

void ULDSDropSubsystem::Bind(AActor* Actor)
{
	if (ALDSEnemy* E = Cast<ALDSEnemy>(Actor))
	{
		if (!Bound.Contains(E))
		{
			Bound.Add(E);
			E->OnEnemyKilled.AddUObject(this, &ULDSDropSubsystem::OnKilled);
		}
	}
}

bool ULDSDropSubsystem::GroundAt(UWorld* W, FVector XY, float RefZ, FVector& Out)
{
	FHitResult Hit;
	FCollisionQueryParams P(SCENE_QUERY_STAT(LDSDropGround), false);
	if (W->LineTraceSingleByChannel(Hit, FVector(XY.X, XY.Y, RefZ + 300.f), FVector(XY.X, XY.Y, RefZ - 2500.f), ECC_WorldStatic, P) && Hit.ImpactNormal.Z > 0.7f)
	{
		Out = Hit.ImpactPoint;
		return true;
	}
	return false;
}

ALDSDrop* ULDSDropSubsystem::SpawnDrop(ELDSDropKind Kind, const FVector& Ground)
{
	ALDSDrop* D = GetWorld()->SpawnActorDeferred<ALDSDrop>(ALDSDrop::StaticClass(), FTransform(Ground + FVector(0, 0, 50.f)));
	if (D)
	{
		D->Kind = Kind;
		D->FinishSpawning(FTransform(Ground + FVector(0, 0, 50.f)));
		Drops.Add(D);
	}
	return D;
}

ALDSRelic* ULDSDropSubsystem::SpawnRelic(ELDSRelic Relic, const FVector& Ground)
{
	ALDSRelic* R = GetWorld()->SpawnActorDeferred<ALDSRelic>(ALDSRelic::StaticClass(), FTransform(Ground));
	if (R)
	{
		R->Relic = Relic;
		R->FinishSpawning(FTransform(Ground));
		Relics.Add(R);
	}
	return R;
}

void ULDSDropSubsystem::OnKilled(ALDSEnemy* Enemy, AActor* Killer)
{
	// the browser drops only for kills by a player, never for the Rig
	const APawn* KP = Cast<APawn>(Killer);
	if (!Enemy || !KP || !KP->GetPlayerState<ALDSPlayerState>() || Enemy->GetEnemyType() == ELDSEnemyType::Rig)
	{
		return;
	}
	Drops.RemoveAll([](const TWeakObjectPtr<ALDSDrop>& D) { return !D.IsValid(); });
	if (Drops.Num() >= 6)
	{
		return;
	}
	const float R = FMath::FRand();
	TOptional<ELDSDropKind> Kind;
	if (Enemy->GetEnemyType() == ELDSEnemyType::Bee)
	{
		if (R < 0.3f) { Kind = ELDSDropKind::Honey; }
	}
	else if (R < 0.1f) { Kind = ELDSDropKind::Honey; }
	else if (R < 0.15f) { Kind = ELDSDropKind::Double; }
	else if (R < 0.175f) { Kind = ELDSDropKind::Gavel; }
	if (!Kind)
	{
		return;
	}
	FVector G = Enemy->GetActorLocation();
	FVector Hit;
	if (GroundAt(GetWorld(), G, G.Z, Hit))
	{
		G = Hit;
	}
	else
	{
		G.Z -= 80.f;
	}
	SpawnDrop(Kind.GetValue(), G);
}

bool ULDSDropSubsystem::FindRelicSpot(const TArray<FVector>& Players, FVector& Out) const
{
	UWorld* W = GetWorld();
	const bool bTown = FVector::Dist2D(Players[0], DropTownOrigin) < 9000.f;
	// townSpot(TW_STREET): the street rectangles in town-local metres (x0, z0, x1, z1)
	static const float Street[][4] = { { -40, 9, 40, 15 }, { 11.5f, -40, 16.5f, 8 }, { -10, 8, 10, 15 } };
	for (int32 Try = 0; Try < 30; ++Try)
	{
		FVector P;
		if (bTown)
		{
			const float* Q = Street[FMath::RandRange(0, 2)];
			P = FVector(DropTownOrigin.X + FMath::Lerp(Q[0], Q[2], FMath::FRand()) * 100.f, DropTownOrigin.Y + FMath::Lerp(Q[1], Q[3], FMath::FRand()) * 100.f, 0.f);
		}
		else
		{
			const float A = FMath::FRand() * UE_TWO_PI, Rr = 500.f + FMath::FRand() * 1600.f;
			P = Players[0] + FVector(FMath::Cos(A) * Rr, FMath::Sin(A) * Rr, 0.f);
		}
		bool bNear = false;
		for (const FVector& Pl : Players)
		{
			bNear |= FVector::Dist2D(Pl, P) < 600.f;
		}
		FVector G;
		if (!bNear && GroundAt(W, P, Players[0].Z, G))
		{
			Out = G;
			return true;
		}
	}
	return false;
}

void ULDSDropSubsystem::PlaceRelic()
{
	TArray<FVector> Players;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (const APawn* P = It->IsValid() ? (*It)->GetPawn() : nullptr)
		{
			Players.Add(P->GetActorLocation());
		}
	}
	FVector Spot;
	if (Players.Num() == 0 || !FindRelicSpot(Players, Spot))
	{
		return;
	}
	const ELDSRelic Kind = static_cast<ELDSRelic>(FMath::RandRange(1, static_cast<int32>(ELDSRelic::Count) - 1));
	SpawnRelic(Kind, Spot);
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (ULDSShopComponent* S = ULDSShopComponent::Get((*It)->PlayerState.Get()))
		{
			S->ClientNotify(TEXT("A relic has appeared"), TEXT("Look for the shaft of light"), NAME_None, 3.f, TEXT(""));
		}
	}
}

void ULDSDropSubsystem::Tick(float DeltaTime)
{
	UWorld* W = GetWorld();
	const ALDSWaveDirector* Dir = nullptr;
	for (TActorIterator<ALDSWaveDirector> It(W); It; ++It)
	{
		Dir = *It;
		break;
	}
	const float Now = W->GetTimeSeconds();
	if (Dir)
	{
		// A restart shows as the wipe clearing, the wave counter going back, or the match switching on.
		const bool bRestart = (bPrevWiped && !Dir->IsWiped()) || (PrevWave > 0 && Dir->GetWave() < PrevWave)
			|| (Dir->IsRunning() && !bPrevRunning && PrevWave > 0);
		if (bRestart && W->GetNetMode() != NM_Client)
		{
			OnMatchRestart();
		}
		bPrevWiped = Dir->IsWiped();
		PrevWave = Dir->IsRunning() ? Dir->GetWave() : -1;
		bPrevRunning = Dir->IsRunning();
	}
	if (!Dir || !Dir->IsRunning())
	{
		RelicAt = 0.f;
		return;
	}
	if (RelicAt <= 0.f)
	{
		RelicAt = Now + 12.f;   // relicsClear(); GAME.relicAt = uTime + 12
	}
	Relics.RemoveAll([](const TWeakObjectPtr<ALDSRelic>& R) { return !R.IsValid(); });
	if (Now < RelicAt || Relics.Num() >= 2)
	{
		return;
	}
	RelicAt = Now + 24.f;
	PlaceRelic();
}

void ULDSDropSubsystem::OnMatchRestart()
{
	UWorld* W = GetWorld();
	int32 NDoors = 0, NBreach = 0, NDrops = 0;
	for (TActorIterator<ALDSDoor> It(W); It; ++It)
	{
		if (It->IsOpen()) { ++NDoors; }
		It->ResetDoor();
	}
	for (TActorIterator<ALDSBreach> It(W); It; ++It)
	{
		if (It->NumPlanks() < ALDSBreach::MaxPlanks) { ++NBreach; }
		It->ResetPlanks();
	}
	for (TActorIterator<ALDSMysteryBox> It(W); It; ++It)
	{
		It->ResetBox();
	}
	for (TActorIterator<ALDSDrop> It(W); It; ++It) { ++NDrops; It->Destroy(); }
	for (TActorIterator<ALDSRelic> It(W); It; ++It) { ++NDrops; It->Destroy(); }
	Drops.Reset();
	Relics.Reset();
	RelicAt = 0.f;
	UE_LOG(LogTemp, Log, TEXT("[match] restart: %d doors re-nailed, %d breaches re-boarded, %d pickups cleared"), NDoors, NBreach, NDrops);
}

void ULDSDropSubsystem::LogState() const
{
	UWorld* W = GetWorld();
	const ALDSWaveDirector* Dir = nullptr;
	for (TActorIterator<ALDSWaveDirector> It(W); It; ++It) { Dir = *It; break; }
	int32 Open = 0, Doors = 0, Planks = 0, Breaches = 0, Box = -1;
	for (TActorIterator<ALDSDoor> It(W); It; ++It) { ++Doors; Open += It->IsOpen(); }
	for (TActorIterator<ALDSBreach> It(W); It; ++It) { ++Breaches; Planks += It->NumPlanks(); }
	for (TActorIterator<ALDSMysteryBox> It(W); It; ++It) { Box = It->GetUses(); }
	int32 ND = 0, NR = 0;
	for (TActorIterator<ALDSDrop> It(W); It; ++It) { ++ND; }
	for (TActorIterator<ALDSRelic> It(W); It; ++It) { ++NR; }
	FString Player = TEXT("no player");
	if (APlayerController* PC = W->GetFirstPlayerController())
	{
		if (const ALDSPlayerState* PS = PC->GetPlayerState<ALDSPlayerState>())
		{
			const ULDSShopComponent* Shop = ULDSShopComponent::Get(PS);
			Player = FString::Printf(TEXT("points %d doublePts %d perkBits %d carried %d"), PS->GetPoints(),
				PS->DoublePointsUntil > W->GetTimeSeconds() ? 1 : 0, Shop ? Shop->GetPerkBits() : -1, Shop ? Shop->NumCarried() : -1);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("[state] wave %d running %d lull %d wiped %d remaining %d | doors %d/%d open | planks %d/%d breaches | box uses %d | drops %d relics %d | %s"),
		Dir ? Dir->GetWave() : -1, Dir ? Dir->IsRunning() : 0, Dir ? Dir->IsLull() : 0, Dir ? Dir->IsWiped() : 0, Dir ? Dir->GetRemaining() : -1,
		Open, Doors, Planks, Breaches * ALDSBreach::MaxPlanks, Box, ND, NR, *Player);
}

void ULDSDropSubsystem::SpawnInFront(const FString& What, const FString& Arg)
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		return;
	}
	const FVector Fwd = Pawn->GetActorForwardVector() * FVector(1, 1, 0);
	FVector G;
	const FVector XY = Pawn->GetActorLocation() + Fwd.GetSafeNormal() * 250.f;
	if (!GroundAt(GetWorld(), XY, Pawn->GetActorLocation().Z, G))
	{
		G = XY - FVector(0, 0, 90.f);
	}
	if (What == TEXT("honey")) { SpawnDrop(ELDSDropKind::Honey, G); }
	else if (What == TEXT("double")) { SpawnDrop(ELDSDropKind::Double, G); }
	else if (What == TEXT("gavel") || What == TEXT("nuke")) { SpawnDrop(ELDSDropKind::Gavel, G); }
	else if (What == TEXT("relic"))
	{
		int32 K = Arg.IsEmpty() ? FMath::RandRange(1, 9) : FCString::Atoi(*Arg);
		SpawnRelic(static_cast<ELDSRelic>(FMath::Clamp(K, 1, 9)), G);
	}
}

namespace
{
	FAutoConsoleCommandWithWorldAndArgs GLDSDropCmdP3c(
		TEXT("LDSDrop"), TEXT("LDSDrop honey|double|nuke|relic [1-9]: place a pickup 2.5 m in front of the first player (server)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (World && Args.Num() > 0)
			{
				if (ULDSDropSubsystem* S = World->GetSubsystem<ULDSDropSubsystem>())
				{
					S->SpawnInFront(Args[0].ToLower(), Args.IsValidIndex(1) ? Args[1] : FString());
				}
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GLDSStateCmdI2(
		TEXT("LDSState"), TEXT("LDSState: log the match state (wave, doors, planks, box, pickups, points, perks)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (World)
			{
				if (ULDSDropSubsystem* S = World->GetSubsystem<ULDSDropSubsystem>()) { S->LogState(); }
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GLDSHurtSelfCmdI2(
		TEXT("LDSHurtSelf"), TEXT("LDSHurtSelf <damage>: damage the first player as an enemy hit would (a test aid; 99999 is a wipe)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
#if !UE_BUILD_SHIPPING
			APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
			if (PC && PC->PlayerState && PC->GetPawn())
			{
				ULDSCombatLibrary::ApplyDamage(PC->GetPawn(), PC->GetPawn(), PC->PlayerState, Args.IsValidIndex(0) ? FCString::Atof(*Args[0]) : 10.f,
					LDSTags::Damage_Bullet, LDSTags::HitZone_Chest);
			}
#endif
		}));

	FAutoConsoleCommandWithWorldAndArgs GLDSFinishCmdP3c(
		TEXT("LDSFinish"), TEXT("LDSFinish <0-10>: force a forge finish on the view model (-1 follows the held weapon's real forge level)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (World && Args.Num() > 0)
			{
				if (ULDSForgeFinishSubsystem* S = World->GetSubsystem<ULDSForgeFinishSubsystem>())
				{
					S->DebugLevel = FCString::Atoi(*Args[0]);
				}
			}
		}));
}
