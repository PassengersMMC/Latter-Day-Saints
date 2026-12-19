#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Containers/Ticker.h"
#include "Progression/LDSProgressSave.h"
#include "LDSProgressionSubsystem.generated.h"

class ALDSEnemy;
class ALDSPlayerState;
class ALDSWaveDirector;

USTRUCT(BlueprintType)
struct FLDSDegreeInfo
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) int32 Index = 1;       // 1..33
	UPROPERTY(BlueprintReadOnly) FText Name;
	UPROPERTY(BlueprintReadOnly) FText Motto;
	UPROPERTY(BlueprintReadOnly) FText Body;            // "Blue Lodge" ...
	UPROPERTY(BlueprintReadOnly) int32 XpNeeded = 0;
};

USTRUCT(BlueprintType)
struct FLDSAchievementInfo
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FName Id;
	UPROPERTY(BlueprintReadOnly) FText Name;
	UPROPERTY(BlueprintReadOnly) FText Description;
	UPROPERTY(BlueprintReadOnly) bool bUnlocked = false;
	UPROPERTY(BlueprintReadOnly) int64 UnlockedUnixTime = 0;
};

DECLARE_MULTICAST_DELEGATE_TwoParams(FLDSRankUp, int32 /*NewDegree*/, int32 /*OldDegree*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FLDSAchievementUnlocked, FName /*Id*/);

/**
 * Rank (33 degrees), lifetime record, achievements and a local leaderboard, saved to the "LDSProgress" slot.
 * Watches gameplay without touching other classes: a ticker finds the game world, binds ALDSEnemy::OnEnemyKilled to
 * every enemy (actor-spawned handler), ALDSPlayerState::OnPointsChanged for XP, and polls the wave director.
 * Test with the console: LDSProgress show | addxp N | reset | unlock <id>.
 */
UCLASS()
class LATTERDAYSAINTS_API ULDSProgressionSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	static ULDSProgressionSubsystem* Get(const UObject* WorldContext);

	// ---- for a menu screen -------------------------------------------------------------------
	UFUNCTION(BlueprintPure, Category = "Progression") int32 GetDegreeIndex() const;                 // 1..33
	UFUNCTION(BlueprintPure, Category = "Progression") FText GetDegreeName() const;
	UFUNCTION(BlueprintPure, Category = "Progression") FText GetDegreeMotto() const;
	UFUNCTION(BlueprintPure, Category = "Progression") FText GetBodyName() const;
	UFUNCTION(BlueprintPure, Category = "Progression") int64 GetXp() const;
	/** XP still needed for the next degree; 0 at the 33rd. */
	UFUNCTION(BlueprintPure, Category = "Progression") int64 GetXpToNext() const;
	/** 0..1 progress through the current degree (1 at the summit). */
	UFUNCTION(BlueprintPure, Category = "Progression") float GetDegreeProgress() const;
	UFUNCTION(BlueprintPure, Category = "Progression") static TArray<FLDSDegreeInfo> GetAllDegrees();
	UFUNCTION(BlueprintPure, Category = "Progression") TArray<FLDSAchievementInfo> GetAchievements() const;
	UFUNCTION(BlueprintPure, Category = "Progression") int32 GetAchievementsUnlocked() const;
	UFUNCTION(BlueprintPure, Category = "Progression") bool IsAchievementUnlocked(FName Id) const;
	/** Best first (wave, then score). Up to 10 rows. */
	UFUNCTION(BlueprintPure, Category = "Progression") TArray<FLDSRunRecord> GetLeaderboard() const;
	UFUNCTION(BlueprintPure, Category = "Progression") const ULDSProgressSave* GetSave() const { return Save; }

	// ---- feeding it ---------------------------------------------------------------------------
	UFUNCTION(BlueprintCallable, Category = "Progression") void AddXp(int32 Amount);
	/** Lifetime counters the game has no delegate for: "honey", "eggs", "forged", "foes", "rigs", "games", "kills", "bees". */
	UFUNCTION(BlueprintCallable, Category = "Progression") void BumpStat(FName Stat, int32 Amount = 1);
	UFUNCTION(BlueprintCallable, Category = "Progression") bool UnlockAchievement(FName Id);
	UFUNCTION(BlueprintCallable, Category = "Progression") void ResetProgress();
	UFUNCTION(BlueprintCallable, Category = "Progression") void SaveNow();
	/** Among monsters: a run's monsters slain. Raises BestSlain when higher (and saves then). A max, not a sum, so the survival run's own RunKills path cannot double-count. */
	UFUNCTION(BlueprintCallable, Category = "Progression") void ReportSlain(int32 Count);
	/** Ends the current survival run now and files it on the leaderboard (called on wipe automatically). */
	UFUNCTION(BlueprintCallable, Category = "Progression") void FinishRun();

	FLDSRankUp OnRankUp;
	FLDSAchievementUnlocked OnAchievementUnlocked;

	/** Console handler. */
	void Command(const TArray<FString>& Args);

private:
	bool Tick(float Dt);
	void BindWorld(UWorld* World);
	void UnbindWorld();
	void OnActorSpawned(AActor* Actor);
	void HookEnemy(ALDSEnemy* Enemy);
	void HandleKilled(ALDSEnemy* Enemy, AActor* Killer);
	void HandleWave(int32 Wave);
	void CheckAchievements();
	void NotifyRank(int32 NewDegree);
	void NotifyAchievement(int32 Index);
	APlayerController* LocalPC() const;
	void MarkDirty() { bDirty = true; DirtyFor = 0.f; }
	static bool AchievementMet(const ULDSProgressSave& S, FName Id);

	UFUNCTION() void HandlePoints(int32 NewPoints, int32 Delta);

	UPROPERTY() TObjectPtr<ULDSProgressSave> Save;
	FTSTicker::FDelegateHandle TickHandle;
	FDelegateHandle SpawnHandle;
	TWeakObjectPtr<UWorld> BoundWorld;
	TWeakObjectPtr<ALDSPlayerState> BoundState;
	TWeakObjectPtr<ALDSWaveDirector> Director;
	TSet<TWeakObjectPtr<ALDSEnemy>> HookedEnemies;
	TMap<TWeakObjectPtr<ALDSEnemy>, float> RigSpawnTime;

	bool bDirty = false;
	float DirtyFor = 0.f;
	// run
	bool bRunActive = false;
	bool bRunFiled = false;   // this wipe's run is on the board
	int32 RunWave = 0, RunScore = 0, RunKills = 0;
	double RunStart = 0.0;
	// streak (browser: kills within 4.5 s)
	int32 StreakRun = 0;
	double StreakLast = -999.0;
};
