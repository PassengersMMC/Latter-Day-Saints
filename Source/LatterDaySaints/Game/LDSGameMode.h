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
