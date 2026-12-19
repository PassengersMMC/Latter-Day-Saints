#include "Progression/LDSProgressionSubsystem.h"
#include "Progression/LDSProgressionData.h"
#include "Audio/LDSSound.h"
#include "Enemies/LDSEnemy.h"
#include "Game/LDSPlayerState.h"
#include "Game/LDSWaveDirector.h"
#include "UI/LDSHUDSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/DateTime.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDSProgress, Log, All);

static const TCHAR* GSlot = TEXT("LDSProgress");
using namespace LDSProgressionData;

ULDSProgressionSubsystem* ULDSProgressionSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<ULDSProgressionSubsystem>() : nullptr;
}

void ULDSProgressionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Save = nullptr;
	if (UGameplayStatics::DoesSaveGameExist(GSlot, 0))
	{
		Save = Cast<ULDSProgressSave>(UGameplayStatics::LoadGameFromSlot(GSlot, 0));
	}
	if (Save)
	{
		UE_LOG(LogLDSProgress, Log, TEXT("Loaded progression: %lld xp, degree %d, %d achievements"), Save->Xp, RankOf(Save->Xp), Save->Achievements.Num());
	}
	else
	{
		Save = NewObject<ULDSProgressSave>(this);
		UE_LOG(LogLDSProgress, Log, TEXT("No saved progression; starting fresh"));
	}
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ULDSProgressionSubsystem::Tick), 0.2f);
}

void ULDSProgressionSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	FinishRun();
	UnbindWorld();
	if (bDirty) { SaveNow(); }
	Super::Deinitialize();
}

// ---- queries ---------------------------------------------------------------------------------

int32 ULDSProgressionSubsystem::GetDegreeIndex() const { return RankOf(Save->Xp); }
FText ULDSProgressionSubsystem::GetDegreeName() const { return FText::FromString(Degrees[GetDegreeIndex() - 1].Name); }
FText ULDSProgressionSubsystem::GetDegreeMotto() const { return FText::FromString(Degrees[GetDegreeIndex() - 1].Motto); }
FText ULDSProgressionSubsystem::GetBodyName() const { return FText::FromString(BodyNames[Degrees[GetDegreeIndex() - 1].Body]); }
int64 ULDSProgressionSubsystem::GetXp() const { return Save->Xp; }

int64 ULDSProgressionSubsystem::GetXpToNext() const
{
	const int32 Lv = GetDegreeIndex();
	return Lv >= 33 ? 0 : RankNeed(Lv + 1) - Save->Xp;
}

float ULDSProgressionSubsystem::GetDegreeProgress() const
{
	const int32 Lv = GetDegreeIndex();
	if (Lv >= 33) { return 1.f; }
	const int64 Lo = RankNeed(Lv), Hi = RankNeed(Lv + 1);
	return FMath::Clamp((float)(Save->Xp - Lo) / (float)(Hi - Lo), 0.f, 1.f);
}

TArray<FLDSDegreeInfo> ULDSProgressionSubsystem::GetAllDegrees()
{
	TArray<FLDSDegreeInfo> Out;
	for (int32 i = 0; i < 33; ++i)
	{
		FLDSDegreeInfo& D = Out.AddDefaulted_GetRef();
		D.Index = i + 1;
		D.Name = FText::FromString(Degrees[i].Name);
		D.Motto = FText::FromString(Degrees[i].Motto);
		D.Body = FText::FromString(BodyNames[Degrees[i].Body]);
		D.XpNeeded = (int32)RankNeed(i + 1);
	}
	return Out;
}

TArray<FLDSAchievementInfo> ULDSProgressionSubsystem::GetAchievements() const
{
	TArray<FLDSAchievementInfo> Out;
	for (const FAchievementRow& Row : Achievements)
	{
		FLDSAchievementInfo& A = Out.AddDefaulted_GetRef();
		A.Id = FName(Row.Id);
		A.Name = FText::FromString(Row.Name);
		A.Description = FText::FromString(Row.Description);
		if (const int64* T = Save->Achievements.Find(A.Id)) { A.bUnlocked = true; A.UnlockedUnixTime = *T; }
	}
	return Out;
}

int32 ULDSProgressionSubsystem::GetAchievementsUnlocked() const { return Save->Achievements.Num(); }
bool ULDSProgressionSubsystem::IsAchievementUnlocked(FName Id) const { return Save->Achievements.Contains(Id); }
TArray<FLDSRunRecord> ULDSProgressionSubsystem::GetLeaderboard() const { return Save->Leaderboard; }

// ---- rules -----------------------------------------------------------------------------------

bool ULDSProgressionSubsystem::AchievementMet(const ULDSProgressSave& S, FName Id)
{
	const FString K = Id.ToString();
	if (K == TEXT("first")) return S.Kills >= 1;
	if (K == TEXT("hundred")) return S.Kills >= 100;
	if (K == TEXT("thousand")) return S.Kills >= 1000;
	if (K == TEXT("bees")) return S.Bees >= 50;
	if (K == TEXT("streak")) return S.BestStreak >= 6;
	if (K == TEXT("wave5")) return S.BestWave >= 5;
	if (K == TEXT("wave10")) return S.BestWave >= 10;
	if (K == TEXT("rig")) return S.Rigs >= 1;
	if (K == TEXT("rigfast")) return S.BestRigSeconds > 0 && S.BestRigSeconds < 90;
	if (K == TEXT("forge")) return S.Forged >= 1;
	if (K == TEXT("egg")) return S.Eggs >= 10;
	if (K == TEXT("honey")) return S.Honey >= 10;
	if (K == TEXT("duel")) return S.Foes >= 10;
	if (K == TEXT("top")) return RankOf(S.Xp) >= 33;
	return false;
}

void ULDSProgressionSubsystem::CheckAchievements()
{
	for (int32 i = 0; i < 14; ++i)
	{
		const FName Id(Achievements[i].Id);
		if (!Save->Achievements.Contains(Id) && AchievementMet(*Save, Id))
		{
			Save->Achievements.Add(Id, FDateTime::UtcNow().ToUnixTimestamp());
			NotifyAchievement(i);
		}
	}
	MarkDirty();
}

void ULDSProgressionSubsystem::AddXp(int32 Amount)
{
	if (Amount <= 0) { return; }
	const int32 Before = RankOf(Save->Xp);
	Save->Xp += Amount;
	RunScore += Amount;
	const int32 After = RankOf(Save->Xp);
	if (After > Before) { NotifyRank(After); CheckAchievements(); }
	MarkDirty();
}

void ULDSProgressionSubsystem::BumpStat(FName Stat, int32 Amount)
{
	const FString S = Stat.ToString().ToLower();
	if (S == TEXT("honey")) Save->Honey += Amount;
	else if (S == TEXT("eggs")) Save->Eggs += Amount;
	else if (S == TEXT("forged")) Save->Forged += Amount;
	else if (S == TEXT("foes")) Save->Foes += Amount;
	else if (S == TEXT("rigs")) Save->Rigs += Amount;
	else if (S == TEXT("games")) Save->Games += Amount;
	else if (S == TEXT("kills")) Save->Kills += Amount;
	else if (S == TEXT("bees")) Save->Bees += Amount;
	else { UE_LOG(LogLDSProgress, Warning, TEXT("Unknown stat '%s'"), *Stat.ToString()); return; }
	CheckAchievements();
}

bool ULDSProgressionSubsystem::UnlockAchievement(FName Id)
{
	for (int32 i = 0; i < 14; ++i)
	{
		if (FName(Achievements[i].Id) == Id)
		{
			if (Save->Achievements.Contains(Id)) { return false; }
			Save->Achievements.Add(Id, FDateTime::UtcNow().ToUnixTimestamp());
			NotifyAchievement(i);
			MarkDirty();
			return true;
		}
	}
	return false;
}

void ULDSProgressionSubsystem::ResetProgress()
{
	Save = NewObject<ULDSProgressSave>(this);
	bRunActive = false;
	SaveNow();
}

void ULDSProgressionSubsystem::SaveNow()
{
	bDirty = false;
	if (UGameplayStatics::SaveGameToSlot(Save, GSlot, 0))
	{
		UE_LOG(LogLDSProgress, Log, TEXT("Saved progression (%lld xp, degree %d)"), Save->Xp, RankOf(Save->Xp));
	}
}

// ---- on-screen -------------------------------------------------------------------------------

APlayerController* ULDSProgressionSubsystem::LocalPC() const
{
	UWorld* W = BoundWorld.Get();
	return W ? W->GetFirstPlayerController() : nullptr;
}

void ULDSProgressionSubsystem::NotifyRank(int32 NewDegree)
{
	OnRankUp.Broadcast(NewDegree, NewDegree - 1);
	UE_LOG(LogLDSProgress, Log, TEXT("Raised to the %d degree, %s"), NewDegree, Degrees[NewDegree - 1].Name);
	if (APlayerController* PC = LocalPC())
	{
		ULDSHUDSubsystem::ShowCaption(PC, FText::FromString(FString::Printf(TEXT("Raised to the %d°"), NewDegree)), FText::FromString(Degrees[NewDegree - 1].Name), 5.5f);
		ULDSHUDSubsystem::AddFeedLine(PC, FText::FromString(FString::Printf(TEXT("Raised to the %d°: %s."), NewDegree, Degrees[NewDegree - 1].Name)));
		ULDSSound::PlayUI(PC, TEXT("win"));
	}
}

void ULDSProgressionSubsystem::NotifyAchievement(int32 Index)
{
	const FAchievementRow& A = Achievements[Index];
	OnAchievementUnlocked.Broadcast(FName(A.Id));
	UE_LOG(LogLDSProgress, Log, TEXT("Achievement: %s"), A.Name);
	if (APlayerController* PC = LocalPC())
	{
		ULDSHUDSubsystem::ShowCaption(PC, FText::FromString(TEXT("Achievement")), FText::FromString(FString(A.Name) + TEXT(": ") + FString(A.Description).ToLower()), 4.5f);
		ULDSHUDSubsystem::AddFeedLine(PC, FText::FromString(FString::Printf(TEXT("Achievement: %s."), A.Name)));
		ULDSSound::PlayUI(PC, TEXT("chime"));
	}
}

// ---- watching the game -------------------------------------------------------------------------

bool ULDSProgressionSubsystem::Tick(float Dt)
{
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (World != BoundWorld.Get())
	{
		FinishRun();
		UnbindWorld();
		if (World && World->IsGameWorld()) { BindWorld(World); }
	}
	if (BoundWorld.IsValid())
	{
		if (!BoundState.IsValid())
		{
			if (APlayerController* PC = BoundWorld->GetFirstPlayerController())
			{
				if (ALDSPlayerState* PS = PC->GetPlayerState<ALDSPlayerState>())
				{
					BoundState = PS;
					PS->OnPointsChanged.AddDynamic(this, &ULDSProgressionSubsystem::HandlePoints);
				}
			}
		}
		if (!Director.IsValid())
		{
			for (TActorIterator<ALDSWaveDirector> It(BoundWorld.Get()); It; ++It) { Director = *It; break; }
		}
		if (ALDSWaveDirector* D = Director.Get())
		{
			if (!D->IsRunning() || D->GetWave() == 0 || !D->IsWiped()) { bRunFiled = false; }   // a new match: the next wipe files a run again
			if (D->IsRunning() && D->GetWave() > 0 && !bRunFiled)
			{
				if (!bRunActive) { bRunActive = true; RunWave = 0; RunScore = 0; RunKills = 0; RunStart = BoundWorld->GetTimeSeconds(); }
				if (D->GetWave() != RunWave) { HandleWave(D->GetWave()); }
				if (D->IsWiped()) { FinishRun(); bRunFiled = true; }   // once: without the flag the wiped frames re-opened and re-filed the run every tick
			}
			else if (bRunActive && (!D->IsRunning() || D->GetWave() == 0)) { FinishRun(); }
		}
	}
	if (bDirty)
	{
		DirtyFor += Dt;
		if (DirtyFor >= 1.2f) { SaveNow(); }
	}
	return true;
}

void ULDSProgressionSubsystem::BindWorld(UWorld* World)
{
	BoundWorld = World;
	SpawnHandle = World->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateUObject(this, &ULDSProgressionSubsystem::OnActorSpawned));
	for (TActorIterator<ALDSEnemy> It(World); It; ++It) { HookEnemy(*It); }
}

void ULDSProgressionSubsystem::UnbindWorld()
{
	if (UWorld* W = BoundWorld.Get()) { W->RemoveOnActorSpawnedHandler(SpawnHandle); }
	if (ALDSPlayerState* PS = BoundState.Get()) { PS->OnPointsChanged.RemoveAll(this); }
	SpawnHandle.Reset();
	BoundWorld.Reset();
	BoundState.Reset();
	Director.Reset();
	HookedEnemies.Reset();
	RigSpawnTime.Reset();
	StreakRun = 0;
	StreakLast = -999.0;
}

void ULDSProgressionSubsystem::OnActorSpawned(AActor* Actor)
{
	if (ALDSEnemy* E = Cast<ALDSEnemy>(Actor)) { HookEnemy(E); }
}

void ULDSProgressionSubsystem::HookEnemy(ALDSEnemy* Enemy)
{
	if (!Enemy || HookedEnemies.Contains(Enemy)) { return; }
	HookedEnemies.Add(Enemy);
	Enemy->OnEnemyKilled.AddUObject(this, &ULDSProgressionSubsystem::HandleKilled);
	if (Enemy->GetEnemyType() == ELDSEnemyType::Rig && BoundWorld.IsValid())
	{
		RigSpawnTime.Add(Enemy, BoundWorld->GetTimeSeconds());
	}
}

void ULDSProgressionSubsystem::HandleKilled(ALDSEnemy* Enemy, AActor* Killer)
{
	if (!Enemy || Cast<ALDSEnemy>(Killer)) { return; }   // monsters felling monsters earn nothing
	UWorld* World = BoundWorld.Get();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	++Save->Kills;
	++RunKills;
	const ELDSEnemyType Type = Enemy->GetEnemyType();
	if (Type == ELDSEnemyType::Bee) { ++Save->Bees; }

	// streak: kills within 4.5 s of each other; each one past the first pays 25 * run, to 200 (the browser's streakHit)
	StreakRun = (Now - StreakLast < 4.5) ? StreakRun + 1 : 1;
	StreakLast = Now;
	if (StreakRun > Save->BestStreak) { Save->BestStreak = StreakRun; }
	if (StreakRun >= 2)
	{
		const int32 Bonus = FMath::Min(200, 25 * StreakRun);
		AddXp(Bonus);
		if (APlayerController* PC = LocalPC())
		{
			static const TCHAR* Names[] = { TEXT(""), TEXT(""), TEXT("Double"), TEXT("Triple"), TEXT("Fourfold"), TEXT("Fivefold") };
			ULDSHUDSubsystem::AddFeedLine(PC, FText::FromString(FString::Printf(TEXT("%s streak +%d"), StreakRun < 6 ? Names[StreakRun] : TEXT("Unstoppable"), Bonus)));
		}
	}

	if (Type == ELDSEnemyType::Rig)
	{
		++Save->Rigs;
		if (!bRunActive) { ++Save->Games; }   // inside a survival run FinishRun counts the game; counting the Rig too made it two
		if (const float* T = RigSpawnTime.Find(Enemy))
		{
			const int32 Secs = FMath::Max(1, FMath::RoundToInt((float)(Now - *T)));
			if (Save->BestRigSeconds == 0 || Secs < Save->BestRigSeconds) { Save->BestRigSeconds = Secs; }
		}
	}
	CheckAchievements();
}

void ULDSProgressionSubsystem::HandlePoints(int32 NewPoints, int32 Delta)
{
	// Only earnings count (hits, kills, bonuses); spending and the match reset (0 -> 500, or back to 500) don't.
	if (Delta <= 0 || Delta == NewPoints) { return; }
	if (!Director.IsValid() || Director->GetWave() <= 0) { return; }
	AddXp(Delta);
}

void ULDSProgressionSubsystem::HandleWave(int32 Wave)
{
	RunWave = Wave;
	if (Wave > Save->BestWave) { Save->BestWave = Wave; }
	CheckAchievements();
}

void ULDSProgressionSubsystem::FinishRun()
{
	if (!bRunActive) { return; }
	bRunActive = false;
	if (RunWave <= 0) { return; }
	FLDSRunRecord R;
	R.Mode = TEXT("survival");
	R.Wave = RunWave;
	R.Score = RunScore;
	R.Kills = RunKills;
	R.Seconds = BoundWorld.IsValid() ? FMath::Max(1, (int32)(BoundWorld->GetTimeSeconds() - RunStart)) : 1;
	R.UnixTime = FDateTime::UtcNow().ToUnixTimestamp();
	Save->Leaderboard.Add(R);
	Save->Leaderboard.Sort([](const FLDSRunRecord& A, const FLDSRunRecord& B) { return A.Wave != B.Wave ? A.Wave > B.Wave : A.Score > B.Score; });
	if (Save->Leaderboard.Num() > 10) { Save->Leaderboard.SetNum(10); }
	++Save->Games;
	if (RunKills > Save->BestSlain) { Save->BestSlain = RunKills; }
	UE_LOG(LogLDSProgress, Log, TEXT("Run filed: wave %d, score %d, %d kills"), R.Wave, R.Score, R.Kills);
	CheckAchievements();
	SaveNow();
}

void ULDSProgressionSubsystem::ReportSlain(int32 Count)
{
	if (!Save || Count <= Save->BestSlain) { return; }
	Save->BestSlain = Count;
	UE_LOG(LogLDSProgress, Log, TEXT("New best slain: %d"), Count);
	SaveNow();
}

// ---- console ---------------------------------------------------------------------------------

void ULDSProgressionSubsystem::Command(const TArray<FString>& Args)
{
	const FString Cmd = Args.Num() ? Args[0].ToLower() : TEXT("show");
	if (Cmd == TEXT("addxp") && Args.Num() > 1) { AddXp(FCString::Atoi(*Args[1])); }
	else if (Cmd == TEXT("reset")) { ResetProgress(); }
	else if (Cmd == TEXT("unlock") && Args.Num() > 1) { UE_LOG(LogLDSProgress, Display, TEXT("unlock %s: %s"), *Args[1], UnlockAchievement(FName(*Args[1])) ? TEXT("ok") : TEXT("unknown id or already unlocked")); }
	else if (Cmd == TEXT("save")) { SaveNow(); }
	else if (Cmd != TEXT("show")) { UE_LOG(LogLDSProgress, Display, TEXT("LDSProgress show | addxp N | reset | unlock <id> | save")); }
	const int32 Lv = GetDegreeIndex();
	UE_LOG(LogLDSProgress, Display, TEXT("Degree %d: %s (%s). XP %lld, %lld to next. Kills %d, bees %d, best wave %d, best streak %d, rigs %d, games %d. Achievements %d/14. Leaderboard rows %d"),
		Lv, *GetDegreeName().ToString(), *GetBodyName().ToString(), Save->Xp, GetXpToNext(), Save->Kills, Save->Bees, Save->BestWave, Save->BestStreak, Save->Rigs, Save->Games, Save->Achievements.Num(), Save->Leaderboard.Num());
	if (GEngine && Cmd == TEXT("show"))
	{
		GEngine->AddOnScreenDebugMessage(-1, 6.f, FColor::Yellow, FString::Printf(TEXT("%d° %s  XP %lld  ach %d/14"), Lv, *GetDegreeName().ToString(), Save->Xp, Save->Achievements.Num()));
	}
}

static FAutoConsoleCommand GLDSProgressCommand(
	TEXT("LDSProgress"), TEXT("LDSProgress show | addxp N | reset | unlock <id> | save"),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		if (!GEngine) { return; }
		for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
		{
			if (Ctx.WorldType == EWorldType::Game || Ctx.WorldType == EWorldType::PIE)
			{
				if (UGameInstance* GI = Ctx.OwningGameInstance)
				{
					if (ULDSProgressionSubsystem* P = GI->GetSubsystem<ULDSProgressionSubsystem>()) { P->Command(Args); return; }
				}
			}
		}
		UE_LOG(LogLDSProgress, Warning, TEXT("LDSProgress: no running game"));
	}));
