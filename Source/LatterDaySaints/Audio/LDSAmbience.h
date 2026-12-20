#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "LDSAmbience.generated.h"

class UAudioComponent;
class UReverbEffect;
class ALDSWaveDirector;

/**
 * Two stereo 2D loops that cross-fade by where the listener is: the woods bed (wind in pines, leaves, a creek, birds, an owl)
 * and the town bed (breeze, hammering, a dog, crickets, the creek). The blend is a distance from the town centre.
 */
UCLASS(Blueprintable)
class LATTERDAYSAINTS_API ALDSAmbienceActor : public AActor
{
	GENERATED_BODY()

public:
	ALDSAmbienceActor();

	/** Chapmanville centre in world cm (SourceArt/Terrain/bentley_valley.json town_centre_world_cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ambience")
	FVector2D TownCentre = FVector2D(42000.0, 0.0);

	/** Fully town inside this radius (cm), fully woods outside TownFadeOuter. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ambience")
	float TownFadeInner = 11000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ambience")
	float TownFadeOuter = 24000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ambience")
	float WoodsVolume = 0.9f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ambience")
	float TownVolume = 0.9f;

	/** Current 0 (woods) .. 1 (town) blend, for debugging. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ambience")
	float TownBlend = 0.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ambience")
	TObjectPtr<UAudioComponent> WoodsLoop;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ambience")
	TObjectPtr<UAudioComponent> TownLoop;

	/** Weather beds driven by the atmosphere director (night insects, storm wind, light and heavy rain). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ambience|Weather")
	TObjectPtr<UAudioComponent> NightLoop;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ambience|Weather")
	TObjectPtr<UAudioComponent> StormLoop;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ambience|Weather")
	TObjectPtr<UAudioComponent> RainLightLoop;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ambience|Weather")
	TObjectPtr<UAudioComponent> RainHeavyLoop;

	/** The browser's always-on chord pad (music_drone, on the Music bus), quieter indoors. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ambience|Music")
	TObjectPtr<UAudioComponent> MusicLoop;

	/** Smoothed 0..1 levels the weather beds follow (read from the atmosphere director's Describe() text: rain=, stars=, preset). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ambience|Weather")
	float RainLevel = 0.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ambience|Weather")
	float NightLevel = 0.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ambience|Weather")
	float StormLevel = 0.f;

	/** True while the listener is under a roof and between walls. Switches the interior reverb. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ambience|Interior")
	bool bInterior = false;
	/** Room size estimate in cm (mean wall distance) while indoors. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ambience|Interior")
	float RoomSize = 0.f;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	bool GetListener(FVector& OutLocation) const;
	void UpdateWeather(float Dt);
	void UpdateInterior(const FVector& Listener);
	void UpdateStings();
	void SetInterior(bool bOn, float Size);
	UAudioComponent* MakeBed(const TCHAR* Name);

	float SmoothedBlend = -1.f;
	float NextWeatherPoll = 0.f, NextInteriorPoll = 0.f, NextStingPoll = 0.f;
	float WeatherRain = 0.f, WeatherNight = 0.f, WeatherStorm = 0.f;   // targets
	float InteriorMul = 1.f;                                             // eased 1 outside .. 0.4 inside
	float MusicLevel = 0.f;                                              // eased 0..1 fade-in of the chord pad
	int32 InteriorVotes = 0;
	bool bStingInit = false, bWasRunning = false, bWasLull = false;
	int32 LastWave = -1;
	TWeakObjectPtr<ALDSWaveDirector> Waves;
	UPROPERTY(Transient) TObjectPtr<UReverbEffect> InteriorReverb;
};

/** Spawns one ALDSAmbienceActor in every game/PIE world and pushes the default sound mix. Disable with lds.Audio.Ambience 0. */
UCLASS()
class LATTERDAYSAINTS_API ULDSAudioSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	UPROPERTY(Transient)
	TObjectPtr<ALDSAmbienceActor> Ambience;
};
