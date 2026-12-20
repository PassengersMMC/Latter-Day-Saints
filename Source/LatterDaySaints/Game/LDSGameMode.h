#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "LDSGameMode.generated.h"

class ALDSWaveDirector;

UCLASS()
class LATTERDAYSAINTS_API ALDSGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ALDSGameMode();

	virtual void StartPlay() override;
	// Gives each pawn its ULDSInteractComponent and each player state its ULDSShopComponent.
	virtual void RestartPlayer(AController* NewPlayer) override;
	/** The town's own collision meshes reject every start as 'encroached'; take the placed starts in turn regardless. */
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;

	/** Console: LDSPoints <n> adds n points to every player (negative takes them away). Cheat, does nothing in shipping builds. */
	UFUNCTION(Exec)
	void LDSPoints(int32 Amount);

	/** Console: LDSUse presses F for the first local player, for scripted checks. */
	UFUNCTION(Exec)
	void LDSUse();

	/** Console: LDSTravel <L_Town|L_Woods> [portal id] goes through the pillars by hand, carrying the run (testing). */
	UFUNCTION(Exec)
	void LDSTravel(const FString& Map, int32 ArrivalPortalId = 0);

	/** Console: LDSOpenDoors opens every door for free (testing). */
	UFUNCTION(Exec)
	void LDSOpenDoors();

	/**
	 * Console: LDSWaves start | stop | skip | kill | sunset.
	 * Survival starts by itself when the game starts, except in unattended runs (scripted screenshots).
	 * Add ?nowaves to the map URL to keep it off.
	 */
	UFUNCTION(Exec)
	void LDSWaves(const FString& Action);

	ALDSWaveDirector* GetWaveDirector() const { return WaveDirector; }

protected:
	UPROPERTY(EditDefaultsOnly, Category = "Waves")
	bool bSurvival = true;

	UPROPERTY(Transient)
	TObjectPtr<ALDSWaveDirector> WaveDirector;
};
