#include "Game/LDSWaveDirector.h"
#include "HAL/IConsoleManager.h"

#include "Abilities/LDSAttributeSet.h"
#include "Audio/LDSSound.h"
#include "Enemies/LDSEnemy.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fonts/SlateFontInfo.h"
#include "Game/LDSPlayerState.h"
#include "UI/LDSHUDSubsystem.h"
#include "World/LDSBreach.h"
#include "World/LDSShopComponent.h"
#include "Weapons/LDSWeaponComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "Net/UnrealNetwork.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "LDSWaves"

static TAutoConsoleVariable<int32> CVarDayLog(TEXT("lds.Day.Log"), 0, TEXT("1: log every spawn with its wave and day phase."));

namespace
{
	// Health regenerates after this long without a hit, at this rate (hp/s).
	constexpr float RegenDelay = 4.f;
	constexpr float RegenRate = 12.f;
}

ALDSWaveDirector::ALDSWaveDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
}

void ALDSWaveDirector::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALDSWaveDirector, Wave);
	DOREPLIFETIME(ALDSWaveDirector, Remaining);
	DOREPLIFETIME(ALDSWaveDirector, bLull);
	DOREPLIFETIME(ALDSWaveDirector, bRunning);
	DOREPLIFETIME(ALDSWaveDirector, bWiped);
	DOREPLIFETIME(ALDSWaveDirector, LullEndsAt);
	DOREPLIFETIME(ALDSWaveDirector, DayPhase);
}

float ALDSWaveDirector::GetLullLeft() const
{
	const UWorld* World = GetWorld();
	return World ? FMath::Max(0.f, LullEndsAt - World->GetTimeSeconds()) : 0.f;
}

void ALDSWaveDirector::StartMatch()
{
	if (!HasAuthority())
	{
		return;
	}
	StopMatch();
	ResetPlayers();
	bRunning = true;
	bWiped = false;
	Wave = 0;
	bLull = true;
	SetDayPhase(ELDSDayPhase::Day);
	LullEndsAt = GetWorld()->GetTimeSeconds() + GetLullSeconds(0);
}

void ALDSWaveDirector::ResumeMatch(int32 InWave, float LullSeconds)
{
	if (!HasAuthority())
	{
		return;
	}
	StopMatch();
	bRunning = true;
	bWiped = false;
	Wave = InWave;
	bLull = true;
	SetDayPhase(ELDSDayPhase::Day);
	LullEndsAt = GetWorld()->GetTimeSeconds() + FMath::Max(LullSeconds, 1.f);
}

void ALDSWaveDirector::StopMatch()
{
	if (!HasAuthority())
	{
		return;
	}
	// Every enemy in the world, not just the ones this director raised (console spawns, a mode's extras).
	for (TActorIterator<ALDSEnemy> It(GetWorld()); It; ++It)
	{
		It->Destroy();
	}
	Alive.Reset();
	Queue.Reset();
	NightQueue.Reset();
	Remaining = 0;
	bRunning = false;
	DayPhase = ELDSDayPhase::Day;
}

void ALDSWaveDirector::SkipLull()
{
	if (HasAuthority() && bRunning && bLull)
	{
		LullEndsAt = GetWorld()->GetTimeSeconds();
	}
}

bool ALDSWaveDirector::CallNextWave()
{
	if (!HasAuthority() || !bRunning || !bLull || bWiped)
	{
		return false;
	}
	// The browser: if (waveAt > t + 2.5) waveAt = t + 2.5.
	LullEndsAt = FMath::Min(LullEndsAt, GetWorld()->GetTimeSeconds() + BellDelay);
	ULDSSound::PlayUI(this, TEXT("bell_muster"));
	return true;
}

void ALDSWaveDirector::KillAll()
{
	if (!HasAuthority())
	{
		return;
	}
	Queue.Reset();
	NightQueue.Reset();
	for (ALDSEnemy* E : TArray<TObjectPtr<ALDSEnemy>>(Alive))
	{
		if (IsValid(E) && E->GetAbilitySystemComponent())
		{
			E->GetAbilitySystemComponent()->SetNumericAttributeBase(ULDSAttributeSet::GetHealthAttribute(), 0.f);
			OnEnemyDied(E);
			E->Destroy();
		}
	}
}

void ALDSWaveDirector::OnRep_Wave(int32 OldWave)
{
	if (Wave > OldWave && Wave > 0 && !HasAuthority())
	{
		ULDSSound::PlayUI(this, TEXT("wave"));
		if (Wave % 10 == 0)
		{
			ULDSSound::PlayUI(this, TEXT("bell_deep"));
		}
	}
}

void ALDSWaveDirector::BeginWave()
{
	++Wave;
	bLull = false;
	ULDSSound::PlayUI(this, TEXT("wave"));
	if (Wave % 10 == 0)
	{
		ULDSSound::PlayUI(this, TEXT("bell_deep"));
	}
	Queue = BuildWaveList(Wave);
	NightQueue.Reset();
	const float Now = GetWorld()->GetTimeSeconds();
	if (!UsesDayCycle())
	{
		DayPhase = ELDSDayPhase::Day;
	}
	else if (IsBossWave(Wave))
	{
		SetDayPhase(ELDSDayPhase::RedSun);   // the whole round, every kind, no afternoon
	}
	else
	{
		TArray<ELDSEnemyType> Afternoon;
		SplitDayList(Wave, Queue, Afternoon, NightQueue);
		Queue = MoveTemp(Afternoon);
		AfternoonSince = Now;
		SetDayPhase(ELDSDayPhase::Afternoon);
		UE_LOG(LogTemp, Log, TEXT("[LDSDay] wave %d: afternoon %d (night %d)"), Wave, Queue.Num(), NightQueue.Num());
	}
	Remaining = Queue.Num() + NightQueue.Num();
	NextTrickle = Now + 1.f;
	OnWaveBegan(Wave);
}

void ALDSWaveDirector::SplitDayList(int32 N, const TArray<ELDSEnemyType>& In, TArray<ELDSEnemyType>& OutAfternoon, TArray<ELDSEnemyType>& OutNight)
{
	// The rule (docs/time_of_day.md): the living of the browser's list go out first. If they are fewer than 40% of the wave (at least 3,
	// or the whole wave if it is smaller), shamblers are turned into Craftsmen (from wave 3, every other one) and bees (up to 8 bees)
	// until they are not. The wave keeps its size and the browser's totals for the dead are only shaved by that many.
	TArray<ELDSEnemyType> List = In;
	const int32 Total = List.Num();
	const int32 Want = FMath::Min(Total, FMath::Max(3, FMath::CeilToInt(Total * 0.4f)));
	int32 Living = 0, Bees = 0;
	for (ELDSEnemyType T : List)
	{
		Living += IsLivingType(T) ? 1 : 0;
		Bees += T == ELDSEnemyType::Bee ? 1 : 0;
	}
	const bool bBeeOk = LDSEnemies::ClassForType(ELDSEnemyType::Bee) != nullptr;
	const bool bBruteOk = N >= 3 && LDSEnemies::ClassForType(ELDSEnemyType::Brute) != nullptr;
	int32 Turned = 0;
	while (Living < Want)
	{
		TArray<int32> Shamblers;
		for (int32 i = 0; i < List.Num(); ++i)
		{
			if (List[i] == ELDSEnemyType::Shambler) Shamblers.Add(i);
		}
		if (Shamblers.Num() == 0) break;
		const int32 At = Shamblers[FMath::RandRange(0, Shamblers.Num() - 1)];
		const bool bWantBrute = bBruteOk && (Turned % 2 == 1 || !bBeeOk || Bees >= 8);
		if (bWantBrute) List[At] = ELDSEnemyType::Brute;
		else if (bBeeOk && Bees < 8) { List[At] = ELDSEnemyType::Bee; ++Bees; }
		else break;
		++Turned; ++Living;
	}
	OutAfternoon.Reset();
	OutNight.Reset();
	for (ELDSEnemyType T : List)
	{
		(IsLivingType(T) ? OutAfternoon : OutNight).Add(T);
	}
}

void ALDSWaveDirector::SetDayPhase(ELDSDayPhase NewPhase)
{
	if (DayPhase == NewPhase)
	{
		return;
	}
	const ELDSDayPhase Old = DayPhase;
	DayPhase = NewPhase;
	UE_LOG(LogTemp, Log, TEXT("[LDSDay] wave %d: phase %d -> %d"), Wave, (int32)Old, (int32)NewPhase);
	OnRep_DayPhase(Old);   // the server (and a listen host) announces it too
}

bool ALDSWaveDirector::ForceSunset()
{
	if (!HasAuthority() || !bRunning || bLull || bWiped || DayPhase != ELDSDayPhase::Afternoon)
	{
		return false;
	}
	AfternoonSince = -1.e6f;   // past the cap: the next tick sets the sun
	return true;
}

void ALDSWaveDirector::OnRep_DayPhase(ELDSDayPhase OldPhase)
{
	if (OldPhase != DayPhase && (DayPhase == ELDSDayPhase::Night || DayPhase == ELDSDayPhase::RedSun))
	{
		AnnouncePhase();
	}
}

void ALDSWaveDirector::AnnouncePhase() const
{
	const bool bRed = DayPhase == ELDSDayPhase::RedSun;
	ULDSSound::PlayUI(this, bRed ? TEXT("bell_deep") : TEXT("wolf_howl"));
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (APlayerController* PC = It->Get(); PC && PC->IsLocalController())
		{
			ULDSHUDSubsystem::ShowCaption(PC,
				bRed ? LOCTEXT("RedSunTitle", "The red sun") : LOCTEXT("NightTitle", "Nightfall"),
				bRed ? LOCTEXT("RedSunSub", "It will not set tonight.") : LOCTEXT("NightSub", "The sun is down. The rest are coming."),
				4.5f, false);
		}
	}
}

void ALDSWaveDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!HasAuthority() || !bRunning)
	{
		return;
	}

	const float Now = GetWorld()->GetTimeSeconds();
	CheckPlayers();

	if (bWiped)
	{
		if (RestartAt >= 0.f && Now > RestartAt)
		{
			StartMatch();
		}
		return;
	}

	if (bLull)
	{
		if (Now >= LullEndsAt)
		{
			BeginWave();
		}
		return;
	}

	Alive.RemoveAll([](const TObjectPtr<ALDSEnemy>& E) { return !IsValid(E) || E->IsDead(); });
	const int32 Cap = FMath::Min(MaxAlive, 5 + FMath::Min(7, Wave));
	if (Now > NextCull)
	{
		NextCull = Now + 1.f;
		CullStuck(Now);
	}
	if (Queue.Num() > 0 && Alive.Num() < Cap && Now > NextTrickle)
	{
		NextTrickle = Now + TrickleInterval;
		TrySpawn();
	}
	if (DayPhase == ELDSDayPhase::Afternoon && NightQueue.Num() > 0
		&& ((Queue.Num() == 0 && Alive.Num() <= SunsetAliveThreshold) || Now - AfternoonSince > AfternoonCapSeconds))
	{
		// The sun sets: the rest of the wave comes at night.
		Queue = MoveTemp(NightQueue);
		NightQueue.Reset();
		NextTrickle = Now + SunsetBlendSeconds * 0.5f;   // let the sky go dark before the first of them rises
		UE_LOG(LogTemp, Log, TEXT("[LDSDay] wave %d: sunset with %d of the living up; night list %d"), Wave, Alive.Num(), Queue.Num());
		SetDayPhase(ELDSDayPhase::Night);
	}
	Remaining = Queue.Num() + NightQueue.Num() + Alive.Num();

	if (Remaining == 0)
	{
		SetDayPhase(ELDSDayPhase::Day);
		bLull = true;
		LullEndsAt = Now + GetLullSeconds(Wave);
		ResetPlayers();   // anyone down comes back between waves, as in the browser
		OnWaveCleared(Wave);
	}
}

void ALDSWaveDirector::CheckPlayers()
{
	const float Now = GetWorld()->GetTimeSeconds();
	int32 Players = 0, Down = 0;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		ALDSPlayerState* PS = PC ? PC->GetPlayerState<ALDSPlayerState>() : nullptr;
		ULDSAttributeSet* Attr = PS ? PS->GetAttributes() : nullptr;
		if (!Attr)
		{
			continue;
		}
		++Players;
		if (Attr->IsDead())
		{
			++Down;
			if (!PC->IsMoveInputIgnored())
			{
				PC->SetIgnoreMoveInput(true);
			}
			continue;
		}
		// Regeneration after a few quiet seconds.
		float& LastHealth = PS->RegenLastHealth;
		float& LastHurt = PS->RegenLastHurt;
		const float H = Attr->GetHealth();
		if (H < LastHealth - 0.01f)
		{
			LastHurt = Now;
		}
		if (H < Attr->GetMaxHealth() && Now - LastHurt > RegenDelay)
		{
			PS->GetAbilitySystemComponent()->SetNumericAttributeBase(ULDSAttributeSet::GetHealthAttribute(),
				FMath::Min(Attr->GetMaxHealth(), H + RegenRate * GetWorld()->GetDeltaSeconds()));
		}
		LastHealth = Attr->GetHealth();
	}
	if (!bWiped && Players > 0 && Down == Players)
	{
		bWiped = true;
		RestartAt = Now + RestartDelay;
		if (!OnPlayersWiped())
		{
			RestartAt = -1.f;   // the mode restarts (or ends) the match itself
		}
		for (ALDSEnemy* E : Alive)
		{
			if (IsValid(E))
			{
				E->SetActorTickEnabled(false);   // the dead stand over you
			}
		}
	}
}

void ALDSWaveDirector::ResetPlayers()
{
	const bool bFullReset = !bRunning || bWiped;
	TArray<AActor*> Starts;
	UGameplayStatics::GetAllActorsOfClass(this, APlayerStart::StaticClass(), Starts);
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		ALDSPlayerState* PS = PC ? PC->GetPlayerState<ALDSPlayerState>() : nullptr;
		if (!PS || !PS->GetAttributes())
		{
			continue;
		}
		const bool bWasDown = PS->GetAttributes()->IsDead();
		if (bWasDown || bFullReset)
		{
			PS->GetAttributes()->Revive();
			PS->RegenLastHealth = PS->GetAttributes()->GetHealth();
			PC->ResetIgnoreMoveInput();
		}
		if (bFullReset)
		{
			PS->ResetForMatch();
			if (ULDSShopComponent* Shop = ULDSShopComponent::Get(PS))
			{
				Shop->ResetPerks();
			}
			if (APawn* Owned = PC->GetPawn())
			{
				if (ULDSWeaponComponent* Weapons = Owned->FindComponentByClass<ULDSWeaponComponent>())
				{
					Weapons->ResetLoadout();   // the guns bought or drawn last match go back
				}
			}
			if (APawn* Pawn = PC->GetPawn(); Pawn && Starts.Num() > 0)
			{
				Pawn->TeleportTo(Starts[0]->GetActorLocation(), Starts[0]->GetActorRotation());
				PC->SetControlRotation(Starts[0]->GetActorRotation());
			}
		}
	}
}

namespace
{
	FVector NearestPlayerTo(const TArray<FVector>& Players, const FVector& P)
	{
		FVector Best = Players[0];
		for (const FVector& Pl : Players)
		{
			if (FVector::Dist2D(Pl, P) < FVector::Dist2D(Best, P))
			{
				Best = Pl;
			}
		}
		return Best;
	}
}

bool ALDSWaveDirector::IsReachable(const FVector& From, const FVector& To) const
{
	// The navmesh, when it covers both ends, has the last word.
	if (UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		if (const UNavigationPath* Path = Nav->FindPathToLocationSynchronously(GetWorld(), From, To))
		{
			if (Path->IsValid() && !Path->IsPartial())
			{
				return true;
			}
		}
	}

	// Otherwise walk the straight line to the player in 1.5 m steps, finding the ground at each. Reject a spawn with
	// no ground, a drop of more than 1.3 m, a gully (more than 2.5 m below both ends) or a rise that goes on for more
	// than 4.5 m (a bank). A short rise is a trunk or stone in the way of the trace, which the enemy walks round.
	const float Dist = FVector::Dist2D(From, To);
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dist / 150.f), 1, 60);
	const float LowLimit = FMath::Min(From.Z, To.Z) - 250.f;
	float PrevZ = From.Z;
	int32 Blocked = 0;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSWaveReach), false);
	for (int32 i = 1; i <= Steps; ++i)
	{
		const FVector P = FMath::Lerp(From, To, float(i) / Steps);
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByChannel(Hit, FVector(P.X, P.Y, PrevZ + 300.f), FVector(P.X, P.Y, PrevZ - 1000.f), ECC_WorldStatic, Params))
		{
			return false;
		}
		const float Step = Hit.ImpactPoint.Z - PrevZ;
		if (Step < -130.f || Hit.ImpactPoint.Z < LowLimit)
		{
			return false;
		}
		if (Step > 130.f)
		{
			if (++Blocked > 3)
			{
				return false;
			}
			continue;
		}
		Blocked = 0;
		PrevZ = Hit.ImpactPoint.Z;
	}
	return true;
}

void ALDSWaveDirector::CullStuck(float Now)
{
	// An enemy that has not moved for 8 s and is far from every player goes back in the queue and rises somewhere else.
	for (int32 i = Alive.Num() - 1; i >= 0; --i)
	{
		ALDSEnemy* E = Alive[i];
		if (!IsValid(E))
		{
			continue;
		}
		const ELDSEnemyType T = E->GetEnemyType();
		// Flyers never stick, and a boss is never sent back to the queue (its boss bar and captions are tied to the one on the field).
		if (T == ELDSEnemyType::Rig || T == ELDSEnemyType::Wisp || T == ELDSEnemyType::Bee || T == ELDSEnemyType::Captain || T == ELDSEnemyType::Colonel)
		{
			continue;
		}
		FTrack& Track = Tracks.FindOrAdd(E);
		if (Track.Since == 0.f || FVector::Dist(Track.Pos, E->GetActorLocation()) > 150.f)
		{
			Track.Pos = E->GetActorLocation();
			Track.Since = Now;
			continue;
		}
		float Nearest = TNumericLimits<float>::Max();
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			if (const APawn* P = It->Get() ? It->Get()->GetPawn() : nullptr)
			{
				Nearest = FMath::Min(Nearest, FVector::Dist2D(P->GetActorLocation(), E->GetActorLocation()));
			}
		}
		if (Now - Track.Since > 8.f && Nearest > 1800.f)
		{
			UE_LOG(LogTemp, Log, TEXT("[LDSWaves] %s stuck at (%.0f,%.0f,%.0f), %.0f m from the nearest player: re-queued"),
				*E->GetName(), E->GetActorLocation().X, E->GetActorLocation().Y, E->GetActorLocation().Z, Nearest / 100.f);
			Tracks.Remove(E);
			Alive.RemoveAt(i);
			E->Destroy();
			Queue.Add(T);
		}
	}
	for (auto It = Tracks.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
}

TArray<ELDSEnemyType> ALDSWaveDirector::BuildWaveList(int32 N) const
{
	// The browser's waveList, line for line.
	TArray<ELDSEnemyType> List;
	const int32 Base = FMath::RoundToInt(3.f + N * 1.75f);
	for (int32 i = 0; i < Base; ++i)
	{
		const float R = FMath::FRand();
		if (N >= 3 && R < FMath::Min(0.4f, 0.15f + N * 0.013f))
		{
			List.Add(ELDSEnemyType::Brute);
		}
		else if (N >= 2 && R < 0.36f)
		{
			List.Add(ELDSEnemyType::Wisp);
		}
		else
		{
			List.Add(ELDSEnemyType::Shambler);
		}
	}
	auto InsertRandom = [&List](ELDSEnemyType T) { List.Insert(T, FMath::RandRange(0, List.Num())); };
	if (N % 5 == 0)
	{
		// The hounds run only every fifth wave, as a pack: one knot of them at a random place in the order.
		const int32 At = FMath::RandRange(0, List.Num());
		for (int32 i = 0; i < FMath::Min(12, 3 + (N / 5) * 2); ++i)
		{
			List.Insert(ELDSEnemyType::Hound, At);
		}
	}
	// Bees, min(6, 1 + n/2) of them, drift in through every wave.
	for (int32 i = 0; i < FMath::Min(6, 1 + N / 2); ++i)
	{
		InsertRandom(ELDSEnemyType::Bee);
	}
	if (N % 5 == 0)
	{
		for (int32 i = 0; i < FMath::Min(3, N / 5); ++i)
		{
			List.Add(ELDSEnemyType::Ruffian);
		}
	}
	if (N % 10 == 0)
	{
		List.Add(ELDSEnemyType::Rig);   // spawned first (from the back); skipped if LDSRigBoss isn't there
	}

	// What can't be spawned yet: a wisp's place goes to a shambler so the wave keeps its size; the rest are left out.
	for (int32 i = List.Num() - 1; i >= 0; --i)
	{
		if (LDSEnemies::ClassForType(List[i]))
		{
			continue;
		}
		if (List[i] == ELDSEnemyType::Wisp)
		{
			List[i] = ELDSEnemyType::Shambler;
		}
		else
		{
			List.RemoveAt(i);
		}
	}
	return List;
}

bool ALDSWaveDirector::FindTownSpot(const TArray<FVector>& Players, FVector& Out) const
{
	// The browser's TW_RISE, in town-local metres (x, z): [x0, z0, x1, z1]. UE X = origin + x * 100, UE Y = z * 100
	// (the town builder puts the browser's z on +Y; its origin is bentley_valley.json "town_centre_world_cm").
	static const float Rise[][4] = {
		{ 34, 20, 47, 40 }, { 34, 20, 47, 40 }, { -64, -34, -48, 34 }, { 48, -34, 64, 34 }, { -60, -60, -12, -57 },
		{ 12, -60, 60, -57 }, { -48, 34, 12, 44 }, { -44, -40, -14, -22 }, { 22, -30, 44, -14 },
	};
	constexpr float Far = 4800.f, Near = 1300.f;   // townSpot(TW_RISE, 48, 13)
	for (int32 Try = 0; Try < 40; ++Try)
	{
		const float* Q = Rise[FMath::RandRange(0, UE_ARRAY_COUNT(Rise) - 1)];
		const float X = TownOrigin.X + FMath::Lerp(Q[0], Q[2], FMath::FRand()) * 100.f;
		const float Y = TownOrigin.Y + FMath::Lerp(Q[1], Q[3], FMath::FRand()) * 100.f;
		float Nearest = TNumericLimits<float>::Max();
		for (const FVector& P : Players)
		{
			Nearest = FMath::Min(Nearest, FVector::Dist2D(P, FVector(X, Y, 0.f)));
		}
		if ((Nearest > Far && Try < 30) || Nearest < Near)
		{
			continue;
		}
		// The town's floor: from a little above the player (so roofs don't catch it) down.
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSWaveTown), false);
		if (!GetWorld()->LineTraceSingleByChannel(Hit, FVector(X, Y, Players[0].Z + 300.f), FVector(X, Y, Players[0].Z - 2500.f), ECC_WorldStatic, Params)
			|| Hit.ImpactNormal.Z < 0.7f || !IsReachable(Hit.ImpactPoint, NearestPlayerTo(Players, Hit.ImpactPoint)))
		{
			continue;
		}
		Out = Hit.ImpactPoint;
		return true;
	}
	return false;
}

bool ALDSWaveDirector::FindSpawnPoint(FVector& Out, bool bOutsideWire) const
{
	TArray<FVector> Players;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (const APawn* P = It->Get() ? It->Get()->GetPawn() : nullptr)
		{
			Players.Add(P->GetActorLocation());
		}
	}
	if (Players.Num() == 0)
	{
		return false;
	}

	// In Chapmanville the dead come up out of the town's own ground (churchyard, fields, mud, pasture).
	if (Players[0].X > TownMinX)
	{
		return FindTownSpot(Players, Out);
	}

	// In the woods the dead rise round the field; anywhere else, round the first player.
	const bool bInWoods = FVector::Dist2D(Players[0], WoodsCentre) < WoodsRadius;
	const FVector Centre = bInWoods ? WoodsCentre : Players[0];

	// With the fort up, the dead come up OUTSIDE the wire, 4-10 m out and up to 4.5 m along, near one of the four breaches
	// nearest the player (main.js mobSpawn ~7484). ALDSEnemy then walks them through the gate.
	TArray<ALDSBreach*> Breaches;
	if (bInWoods && bOutsideWire)
	{
		ALDSBreach::GetAllBreaches(GetWorld(), Breaches);
		Breaches.Sort([&](const ALDSBreach& A, const ALDSBreach& B)
		{
			return FVector::DistSquared2D(A.GetActorLocation(), Players[0]) < FVector::DistSquared2D(B.GetActorLocation(), Players[0]);
		});
		if (Breaches.Num() > 4)
		{
			Breaches.SetNum(4);
		}
	}
	for (int32 Try = 0; Try < 12; ++Try)
	{
		const float A = FMath::FRand() * UE_TWO_PI;
		const float R = 2000.f + FMath::FRand() * 1000.f;
		FVector P = Centre + FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, 0.f);
		const bool bAtBreach = Breaches.Num() > 0;
		if (bAtBreach)
		{
			const ALDSBreach* B = Breaches[FMath::RandRange(0, Breaches.Num() - 1)];
			const FVector Out = B->GetOutward();
			P = B->GetActorLocation() + Out * FMath::FRandRange(400.f, 1000.f) + FVector(-Out.Y, Out.X, 0.f) * FMath::FRandRange(-450.f, 450.f);
		}
		else if (bInWoods)
		{
			P.X = FMath::Clamp(P.X, WoodsCentre.X - WoodsHalfExtent.X, WoodsCentre.X + WoodsHalfExtent.X);
			P.Y = FMath::Clamp(P.Y, WoodsCentre.Y - WoodsHalfExtent.Y, WoodsCentre.Y + WoodsHalfExtent.Y);
		}
		bool bTooClose = false;
		for (const FVector& Pl : Players)
		{
			bTooClose |= FVector::Dist2D(Pl, P) < 1100.f;
		}
		if (bTooClose)
		{
			continue;
		}

		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSWaveSpawn), false);
		const FVector From(P.X, P.Y, Players[0].Z + 6000.f), To(P.X, P.Y, Players[0].Z - 8000.f);
		if (!GetWorld()->LineTraceSingleByChannel(Hit, From, To, ECC_WorldStatic, Params) || Hit.ImpactNormal.Z < 0.7f
			|| (!bAtBreach && !IsReachable(Hit.ImpactPoint, NearestPlayerTo(Players, Hit.ImpactPoint))))
		{
			continue;
		}
		Out = Hit.ImpactPoint;
		return true;
	}
	return false;
}

bool ALDSWaveDirector::TrySpawn()
{
	if (Queue.Num() == 0)
	{
		return false;
	}
	const ELDSEnemyType Type = Queue.Last();
	const float Now = GetWorld()->GetTimeSeconds();

	FVector Where;
	if (Type == ELDSEnemyType::Hound && Now < PackUntil)
	{
		// The pack rises together.
		const float A = FMath::FRand() * UE_TWO_PI;
		Where = PackSpot + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * FMath::FRandRange(80.f, 260.f);
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSWavePack), false);
		if (GetWorld()->LineTraceSingleByChannel(Hit, Where + FVector(0.f, 0.f, 400.f), Where - FVector(0.f, 0.f, 800.f), ECC_WorldStatic, Params))
		{
			Where = Hit.ImpactPoint;
		}
	}
	else if (!FindSpawnPoint(Where, Type != ELDSEnemyType::Wisp && Type != ELDSEnemyType::Bee && Type != ELDSEnemyType::Rig))
	{
		return false;
	}

	ALDSEnemy* Enemy = LDSEnemies::Spawn(GetWorld(), Type, Where, FMath::FRand() * 360.f, Wave);
	if (!Enemy)
	{
		return false;
	}
	if (Type == ELDSEnemyType::Hound && Now >= PackUntil)
	{
		PackSpot = Where;
		PackUntil = Now + 12.f;
	}
	if (CVarDayLog.GetValueOnGameThread())
	{
		UE_LOG(LogTemp, Log, TEXT("[LDSDay] spawn wave %d phase %d type %s"), Wave, (int32)DayPhase, LDSEnemies::TypeName(Type));
	}
	Queue.Pop(EAllowShrinking::No);
	Enemy->OnEnemyDied.AddUObject(this, &ALDSWaveDirector::OnEnemyDied);
	Alive.Add(Enemy);
	return true;
}

void ALDSWaveDirector::OnEnemyDied(ALDSEnemy* Enemy)
{
	Alive.Remove(Enemy);
	Remaining = Queue.Num() + NightQueue.Num() + Alive.Num();
}

#undef LOCTEXT_NAMESPACE
