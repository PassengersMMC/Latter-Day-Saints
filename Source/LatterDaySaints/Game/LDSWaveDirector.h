#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Enemies/LDSEnemyTypes.h"
#include "LDSWaveDirector.generated.h"

class ALDSEnemy;

/**
 * The time of day the wave loop asks for (docs/time_of_day.md). Day: the lull. Afternoon: the first part of a normal wave, only the
 * living come out. Night: the sun has set, the rest of the wave rises. RedSun: a boss round (every 5th wave), all of it under a red sun.
 */
UENUM(BlueprintType)
enum class ELDSDayPhase : uint8
{
	Day,
	Afternoon,
	Night,
	RedSun,
};

/**
 * Survival mode, after the browser game's wave loop (main.js ~7905, waveList, mobSpawn):
 * - wave n sends round(3 + 1.75 n) of the dead: from wave 3 brutes (The Craftsman), from wave 2 wisps, shamblers
 *   for the rest; every 5th wave a pack of hounds (min(12, 3 + 2n/5)) and min(3, n/5) ruffians; every 10th the Rig;
 *   plus bees every wave. Wisps and bees aren't built yet: a wisp's place goes to a shambler (so the count holds)
 *   and the bees are left out, until classes LDSWisp and LDSBee turn up (see LDSEnemyTypes.cpp).
 * - they're trickled in one every 0.7 s while fewer than 5 + min(7, n) are up (never more than 22 at once),
 *   the last of the list first, as the browser pops it;
 * - they rise 20-30 m from the players in the woods, and in Chapmanville out of the town's rise zones (TW_RISE: the
 *   churchyard, the fields, the river mud, the pasture), 13-48 m from the nearest player;
 * - a lull of 100 s before wave 1 and 75 s after each wave; CallNextWave() (the muster bell) shortens it to 2.5 s;
 * - points per hit come from the weapon, the bounty per kill from the enemy.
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
	virtual void StartMatch();
	/** Server. Map travel (Game/LDSTravel): carry on at wave InWave in a lull with LullSeconds left, keeping points and guns. */
	virtual void ResumeMatch(int32 InWave, float LullSeconds);
	/** Server. Ends the lull now. */
	void SkipLull();
	/**
	 * Server. The muster bell: during a lull, the next wave comes in 2.5 s (never later than it would have).
	 * Returns false if there's no lull to cut short (not running, a wave under way, or the players have fallen).
	 */
	bool CallNextWave();
	/** Server. Kills every enemy, for testing. */
	virtual void KillAll();
	/** Server. Stops spawning and removes every enemy. */
	virtual void StopMatch();

	UFUNCTION(BlueprintPure, Category = "Waves") int32 GetWave() const { return Wave; }
	UFUNCTION(BlueprintPure, Category = "Waves") int32 GetRemaining() const { return Remaining; }
	UFUNCTION(BlueprintPure, Category = "Waves") bool IsLull() const { return bLull; }
	UFUNCTION(BlueprintPure, Category = "Waves") bool IsRunning() const { return bRunning; }
	UFUNCTION(BlueprintPure, Category = "Waves") float GetLullLeft() const;
	UFUNCTION(BlueprintPure, Category = "Waves") bool IsWiped() const { return bWiped; }
	/** How many of the wave are still to come (not yet risen). */
	int32 GetQueued() const { return Queue.Num() + NightQueue.Num(); }

	/** The time of day (replicated; the atmosphere director follows it). Day outside a match. */
	UFUNCTION(BlueprintPure, Category = "Waves") ELDSDayPhase GetDayPhase() const { return DayPhase; }
	/** False for modes with their own sky (campaign, rig, monsters): the wave loop then neither splits waves nor reports a phase. */
	virtual bool UsesDayCycle() const { return true; }
	/** Server. Forces the sunset now (LDSWaves sunset). Returns false unless an afternoon is under way. */
	bool ForceSunset();
	/** True for a boss round: every 5th wave, a red sun all through, no afternoon split. */
	static bool IsBossWave(int32 WaveNumber) { return WaveNumber > 0 && WaveNumber % 5 == 0; }
	/** The types that come out in the afternoon: the living (Craftsman, ruffian, bee). */
	static bool IsLivingType(ELDSEnemyType T) { return T == ELDSEnemyType::Brute || T == ELDSEnemyType::Ruffian || T == ELDSEnemyType::Bee; }
	/**
	 * Splits a built wave list (spawn order is from the back) into the afternoon part (OutAfternoon) and the night part (OutNight),
	 * giving the afternoon a minimum share by turning shamblers into bees (waves 1-2) or Craftsmen and bees (wave 3 on). Size is kept.
	 */
	static void SplitDayList(int32 WaveNumber, const TArray<ELDSEnemyType>& In, TArray<ELDSEnemyType>& OutAfternoon, TArray<ELDSEnemyType>& OutNight);

	/** The mix for wave n, in the order they're drawn: they are spawned from the back. Types with no class yet are dropped or replaced. */
	virtual TArray<ELDSEnemyType> BuildWaveList(int32 WaveNumber) const;

	// Hooks for modes built on the survival loop (the campaign). Server only.
	/** Wave n has begun; its list is in the queue. */
	virtual void OnWaveBegan(int32 WaveNumber) {}
	/** Wave n is cleared; the lull that follows lasts GetLullSeconds(n). */
	virtual void OnWaveCleared(int32 WaveNumber) {}
	/** The lull after wave n (0: before wave 1). */
	virtual float GetLullSeconds(int32 ClearedWave) const { return ClearedWave == 0 ? FirstLull : Lull; }
	/** Every player is down. Return false to keep the match from restarting by itself. */
	virtual bool OnPlayersWiped() { return true; }

	UPROPERTY(EditAnywhere, Category = "Waves") float FirstLull = 100.f;   // before wave 1
	UPROPERTY(EditAnywhere, Category = "Waves") float Lull = 75.f;         // after each wave
	UPROPERTY(EditAnywhere, Category = "Waves") float BellDelay = 2.5f;
	// Time of day: the sun sets when the afternoon list is all risen and this few or fewer of the living are up, or after the cap.
	UPROPERTY(EditAnywhere, Category = "Waves|Day") int32 SunsetAliveThreshold = 2;
	UPROPERTY(EditAnywhere, Category = "Waves|Day") float AfternoonCapSeconds = 75.f;
	UPROPERTY(EditAnywhere, Category = "Waves|Day") float SunsetBlendSeconds = 10.f;
	UPROPERTY(EditAnywhere, Category = "Waves") float TrickleInterval = 0.7f;
	UPROPERTY(EditAnywhere, Category = "Waves") int32 MaxAlive = 22;
	UPROPERTY(EditAnywhere, Category = "Waves") float RestartDelay = 6.f;
	// Where the dead rise when the players are in the woods (the browser's field: centre (4, 2) m, x +-33, z +-41).
	UPROPERTY(EditAnywhere, Category = "Waves") FVector WoodsCentre = FVector(400.f, 200.f, 0.f);
	UPROPERTY(EditAnywhere, Category = "Waves") FVector2D WoodsHalfExtent = FVector2D(3300.f, 4100.f);
	UPROPERTY(EditAnywhere, Category = "Waves") float WoodsRadius = 6000.f;
	// Chapmanville: the town's origin (cm; x >= TownMinX is "in town", as the browser's townAt(x) > 200 m).
	UPROPERTY(EditAnywhere, Category = "Waves") FVector2D TownOrigin = FVector2D(42000.f, 0.f);
	UPROPERTY(EditAnywhere, Category = "Waves") float TownMinX = 20000.f;

protected:

	bool TrySpawn();
	/** A point on the floor where the next enemy may rise, or false. Town zones if the first player is in Chapmanville. */
	/** bOutsideWire: ground enemies rise outside the fort's wire by a breach (they tear their way in); flyers and the Rig use the ring inside. */
	bool FindSpawnPoint(FVector& Out, bool bOutsideWire = true) const;
	bool IsReachable(const FVector& From, const FVector& To) const;
	void CullStuck(float Now);
	bool FindTownSpot(const TArray<FVector>& Players, FVector& Out) const;
	void OnEnemyDied(ALDSEnemy* Enemy);
	void BeginWave();
	void SetDayPhase(ELDSDayPhase NewPhase);
	void AnnouncePhase() const;   // caption and sting for the local players
	void CheckPlayers();
	void ResetPlayers();

	UFUNCTION() void OnRep_Wave(int32 OldWave);   // clients: the wave sting (the server plays it in BeginWave)
	UPROPERTY(ReplicatedUsing = OnRep_Wave) int32 Wave = 0;
	UPROPERTY(Replicated) int32 Remaining = 0;   // still to come plus alive
	UPROPERTY(Replicated) bool bLull = true;
	UPROPERTY(Replicated) bool bRunning = false;
	UPROPERTY(Replicated) bool bWiped = false;
	UPROPERTY(Replicated) float LullEndsAt = 0.f;
	UFUNCTION() void OnRep_DayPhase(ELDSDayPhase OldPhase);
	UPROPERTY(ReplicatedUsing = OnRep_DayPhase) ELDSDayPhase DayPhase = ELDSDayPhase::Day;
	TArray<ELDSEnemyType> NightQueue;   // what waits for the sunset; the back spawns first
	float AfternoonSince = 0.f;

	UPROPERTY(Transient) TArray<TObjectPtr<ALDSEnemy>> Alive;
	struct FTrack { FVector Pos = FVector::ZeroVector; float Since = 0.f; };
	TMap<TWeakObjectPtr<ALDSEnemy>, FTrack> Tracks;
	float NextCull = 0.f;
	TArray<ELDSEnemyType> Queue;   // the wave still to come; the back spawns first
	FVector PackSpot = FVector::ZeroVector;
	float PackUntil = 0.f;
	float NextTrickle = 0.f;
	float RestartAt = 0.f;

};
