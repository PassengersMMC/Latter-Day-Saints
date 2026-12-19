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

	/** Console: LDSPoints <n> adds n points to every player (negative takes them away). Cheat, does nothing in shipping builds. */
	UFUNCTION(Exec)
	void LDSPoints(int32 Amount);

	/** Console: LDSUse presses F for the first local player, for scripted checks. */
	UFUNCTION(Exec)
	void LDSUse();

	/** Console: LDSOpenDoors opens every door for free (testing). */
	UFUNCTION(Exec)
	void LDSOpenDoors();

	/**
	 * Console: LDSWaves start | stop | skip | kill.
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
