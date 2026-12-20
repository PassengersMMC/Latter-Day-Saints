#pragma once

#include "CoreMinimal.h"
#include "Game/LDSWaveDirector.h"
#include "LDSModeDirector.generated.h"

class ALDSRigBoss;
class SLDSModeResults;

UENUM(BlueprintType)
enum class ELDSModeKind : uint8
{
	None,
	Rig,        // "Face the Rig": the boss rush
	Monsters,   // "Among monsters": the dead hunt you, a steady trickle
};

/**
 * The browser's two monster games that are not waves (main.js mobsSim ~7906, bossWon ~8909, survivalCheck ~8900, resultsSoon ~9926):
 *  - Face the Rig (GAME.mode 'boss'): the Rig rises at once and only its eyes can be hurt; every 7 s, while fewer than four are up,
 *    a shambler (18%: a brute) comes to help; up to three bees drift in. Silence the Rig (both eyes) to win, in seconds; if every player
 *    falls, "The Rig still stands". A results card follows either way.
 *  - Among monsters (GAME.mode 'monsters', solo): every 4 s, while fewer than seven are up, one of shambler x4, wisp, brute x2, hound
 *    rises; up to three bees. You are never beaten: fall and you are back in three seconds. Count what you put down.
 *
 * It is an ALDSWaveDirector so its spawn-point logic (the woods, the town's rise zones, the fort's breaches) is reused, but it does not
 * run the wave loop: bRunning stays false, so the wave read-out, the muster-bell prompt, the closed pillars, the atmosphere hook and the
 * survival run record all stand aside. Server only. Started by ALDSGameMode::StartPlay for ?mode=rig / ?mode=monsters, or by the
 * console: LDSMode rig | monsters | stop | kill | status | win | lose.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSModeDirector : public ALDSWaveDirector
{
	GENERATED_BODY()

public:
	ALDSModeDirector();

	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	// The base's virtuals, so `LDSWaves start | stop | kill` and a wipe's restart mean something here.
	virtual void StartMatch() override { StartMode(Kind == ELDSModeKind::None ? ELDSModeKind::Rig : Kind); }
	virtual void StopMatch() override;
	virtual void KillAll() override;
	virtual bool OnPlayersWiped() override;
	virtual bool UsesDayCycle() const override { return false; }   // these modes keep their own sky

	/** The URL option for the main menu: OpenLevel("L_Valley", true, MapOptions(Kind)). */
	static FString MapOptions(ELDSModeKind K) { return K == ELDSModeKind::Monsters ? TEXT("mode=monsters") : TEXT("mode=rig"); }
	static ELDSModeKind ParseOption(const FString& Mode);

	/** Server. A fresh game: everything reset, the players put back at the start, the mode card, then the Rig / the first monster. */
	void StartMode(ELDSModeKind K);
	/** Server, testing: the Rig falls now (a win), or the players do (a loss). */
	void ForceWin();
	void ForceLose();
	FString Describe() const;

	UFUNCTION(BlueprintPure, Category = "Modes") ELDSModeKind GetKind() const { return Kind; }
	UFUNCTION(BlueprintPure, Category = "Modes") bool IsModeOn() const { return bActive; }
	UFUNCTION(BlueprintPure, Category = "Modes") bool IsOver() const { return bOver; }
	UFUNCTION(BlueprintPure, Category = "Modes") bool WasWon() const { return bWon; }
	UFUNCTION(BlueprintPure, Category = "Modes") int32 GetSlain() const { return Slain; }
	/** Seconds the Rig took to silence (0 until it falls). */
	UFUNCTION(BlueprintPure, Category = "Modes") int32 GetRigSeconds() const { return RigSeconds; }

	/** Seconds between a start and the Rig rising (the mode card plays first). */
	UPROPERTY(EditAnywhere, Category = "Modes") float RigDelay = 3.5f;
	UPROPERTY(EditAnywhere, Category = "Modes") float RespawnDelay = 3.f;   // Among monsters
	UPROPERTY(EditAnywhere, Category = "Modes") float ResultsDelay = 2.6f;

	/** From the results card's buttons. */
	void PlayAgain();
	void LeaveToMenu();

private:
	void Caption(const FString& Title, const FString& Sub, float Secs, bool bStamp = false) const;
	void Feed(const FString& Line) const;
	ALDSEnemy* SpawnOne(ELDSEnemyType Type);
	int32 CountLive(bool bIncludeBees = true) const;
	int32 CountBees() const;
	void TickRig(double Now);
	void TickMonsters(double Now);
	void TickBees(double Now, int32 Most);
	void Win();
	void Lose();
	void ReviveAll(bool bMove);
	void ShowResults(bool bWonGame);
	void RemoveResults();
	void KillRemaining();
	void HandleDied(ALDSEnemy* E);
	void At(float DelaySecs, TFunction<void()> Fn);

	struct FScheduled
	{
		double At = 0.0;
		TFunction<void()> Fn;
	};

	ELDSModeKind Kind = ELDSModeKind::None;
	bool bActive = false, bOver = false, bWon = false;
	TArray<FScheduled> Schedule;
	double StartedAt = 0.0, RigAt = 0.0, RigBornAt = 0.0, NextBee = 0.0, NextMob = 0.0, RespawnAt = -1.0;
	bool bRigSpawned = false;
	int32 Slain = 0, RigSeconds = 0;
	TWeakObjectPtr<ALDSEnemy> Rig;

	TSharedPtr<SLDSModeResults> Results;
	friend class SLDSModeResults;
};

/** The Rig / Monsters half of the LDSMode console command (the command itself lives in LDSExploreDirector.cpp). False if the words aren't its own. */
bool LDSModeDirectorCommand(const TArray<FString>& Args, UWorld* World, FString& OutLine);
