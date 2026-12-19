#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LDSWaveDirector.generated.h"

class ALDSEnemy;
class SLDSWaveOverlay;

/**
 * Survival mode, after the browser game's wave loop (main.js ~7905 and waveList):
 * - wave n sends round(3 + 1.75 n) of the dead, trickled in one every 0.7 s while fewer than
 *   5 + min(7, n) are up (and never more than 22 at once);
 * - they rise 20-30 m from the players, out of sight distance of nobody closer than 11 m;
 * - a lull between waves; points per hit come from the weapon, the bounty per kill from the enemy.
 * Only the shambler is ported so far, so every wave is shamblers.
 * If every player falls, the match resets after a few seconds.
 * Server authoritative; Wave/Remaining/lull replicate for the on-screen overlay.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSWaveDirector : public AActor
{
	GENERATED_BODY()

public:
	ALDSWaveDirector();

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server. Starts a fresh match: wave 0, a lull, then wave 1. */
	void StartMatch();
	/** Server. Ends the lull now. */
	void SkipLull();
	/** Server. Kills every enemy, for testing. */
	void KillAll();
	/** Server. Stops spawning and removes every enemy. */
	void StopMatch();

	int32 GetWave() const { return Wave; }
	int32 GetRemaining() const { return Remaining; }
	bool IsLull() const { return bLull; }
	bool IsRunning() const { return bRunning; }
	float GetLullLeft() const;
	bool IsWiped() const { return bWiped; }

	UPROPERTY(EditAnywhere, Category = "Waves") TSubclassOf<ALDSEnemy> EnemyClass;
	UPROPERTY(EditAnywhere, Category = "Waves") float FirstLull = 12.f;
	UPROPERTY(EditAnywhere, Category = "Waves") float Lull = 25.f;
	UPROPERTY(EditAnywhere, Category = "Waves") float TrickleInterval = 0.7f;
	UPROPERTY(EditAnywhere, Category = "Waves") int32 MaxAlive = 22;
	UPROPERTY(EditAnywhere, Category = "Waves") float RestartDelay = 6.f;
	// Where the dead rise when the players are in the woods (the browser's field: centre (4, 2) m, x +-33, z +-41).
	UPROPERTY(EditAnywhere, Category = "Waves") FVector WoodsCentre = FVector(400.f, 200.f, 0.f);
	UPROPERTY(EditAnywhere, Category = "Waves") FVector2D WoodsHalfExtent = FVector2D(3300.f, 4100.f);
	UPROPERTY(EditAnywhere, Category = "Waves") float WoodsRadius = 6000.f;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	bool TrySpawn();
	bool FindSpawnPoint(FVector& Out) const;
	void OnEnemyDied(ALDSEnemy* Enemy);
	void BeginWave();
	void CheckPlayers();
	void ResetPlayers();
	void AddOverlay();
	void RemoveOverlay();

	UPROPERTY(Replicated) int32 Wave = 0;
	UPROPERTY(Replicated) int32 Remaining = 0;   // still to come plus alive
	UPROPERTY(Replicated) bool bLull = true;
	UPROPERTY(Replicated) bool bRunning = false;
	UPROPERTY(Replicated) bool bWiped = false;
	UPROPERTY(Replicated) float LullEndsAt = 0.f;

	UPROPERTY(Transient) TArray<TObjectPtr<ALDSEnemy>> Alive;
	int32 Queued = 0;
	float NextTrickle = 0.f;
	float RestartAt = 0.f;

	TSharedPtr<SLDSWaveOverlay> Overlay;
};
