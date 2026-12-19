#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "LDSProgressSave.generated.h"

/** One finished run on the local leaderboard. */
USTRUCT(BlueprintType)
struct FLDSRunRecord
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, SaveGame) FName Mode = TEXT("survival");
	UPROPERTY(BlueprintReadOnly, SaveGame) int32 Wave = 0;
	UPROPERTY(BlueprintReadOnly, SaveGame) int32 Score = 0;     // points earned in the run
	UPROPERTY(BlueprintReadOnly, SaveGame) int32 Kills = 0;
	UPROPERTY(BlueprintReadOnly, SaveGame) int32 Seconds = 0;
	UPROPERTY(BlueprintReadOnly, SaveGame) int64 UnixTime = 0;
};

/** The browser's PROF (lifetime record), BEST (personal bests) and achievements, kept on this machine. */
UCLASS()
class LATTERDAYSAINTS_API ULDSProgressSave : public USaveGame
{
	GENERATED_BODY()
public:
	UPROPERTY(SaveGame) int64 Xp = 0;
	UPROPERTY(SaveGame) int32 Kills = 0;
	UPROPERTY(SaveGame) int32 Bees = 0;
	UPROPERTY(SaveGame) int32 Foes = 0;      // players bested (duels)
	UPROPERTY(SaveGame) int32 Games = 0;
	UPROPERTY(SaveGame) int32 Rigs = 0;
	UPROPERTY(SaveGame) int32 Honey = 0;
	UPROPERTY(SaveGame) int32 Forged = 0;
	UPROPERTY(SaveGame) int32 Eggs = 0;
	UPROPERTY(SaveGame) TMap<FName, int64> Achievements;   // id -> unix time unlocked

	// BEST: wave, streak, slain are highs; rig is the fastest time in seconds (0 = none).
	UPROPERTY(SaveGame) int32 BestWave = 0;
	UPROPERTY(SaveGame) int32 BestStreak = 0;
	UPROPERTY(SaveGame) int32 BestSlain = 0;
	UPROPERTY(SaveGame) int32 BestRigSeconds = 0;

	UPROPERTY(SaveGame) TArray<FLDSRunRecord> Leaderboard;   // best first, at most 10
};
