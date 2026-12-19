#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "World/LDSDrop.h"
#include "World/LDSShopComponent.h"
#include "LDSDropSubsystem.generated.h"

class ALDSEnemy;
class ALDSRelic;

/**
 * Server-side director of drops and relics. Binds ALDSEnemy::OnEnemyKilled for every enemy (OnActorSpawned) and rolls the browser's
 * drop table when a player's kill lands (dropMaybe, main.js ~9949): bee 30% honey; anything else but the Rig 10% honey, 5% double
 * points, 2.5% gavel; at most 6 drops stand. While the wave director runs it places a relic every 24 s (first after 12 s), at most two
 * at a time (relicsFrame ~8092). Console: LDSDrop honey|double|gavel|nuke|relic [kind], LDSFinish <0-10>.
 */
UCLASS()
class LATTERDAYSAINTS_API ULDSDropSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(ULDSDropSubsystem, STATGROUP_Tickables); }

	/** Spawns a pickup at a point (ground level; it floats 50 cm above). */
	ALDSDrop* SpawnDrop(ELDSDropKind Kind, const FVector& GroundLocation);
	ALDSRelic* SpawnRelic(ELDSRelic Relic, const FVector& GroundLocation);

	/** Console `LDSState`: one log line per system, for the playtest bots. */
	void LogState() const;

	/** Console helper: place one in front of the first player. */
	void SpawnInFront(const FString& What, const FString& Arg);

private:
	void Bind(AActor* Actor);
	void OnKilled(ALDSEnemy* Enemy, AActor* Killer);
	void PlaceRelic();
	/** A match started over (a wipe, LDSWaves start): doors nailed shut, planks back, the box's count reset, loose pickups gone. */
	void OnMatchRestart();
	bool FindRelicSpot(const TArray<FVector>& Players, FVector& Out) const;
	static bool GroundAt(UWorld* W, FVector XY, float RefZ, FVector& Out);

	FDelegateHandle SpawnedHandle;
	TArray<TWeakObjectPtr<ALDSDrop>> Drops;
	TArray<TWeakObjectPtr<ALDSRelic>> Relics;
	TSet<TWeakObjectPtr<ALDSEnemy>> Bound;
	float RelicAt = 0.f;
	int32 PrevWave = -1;
	bool bPrevWiped = false;
	bool bPrevRunning = false;
};
