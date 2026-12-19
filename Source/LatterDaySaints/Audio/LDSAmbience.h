#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "LDSAmbience.generated.h"

class UAudioComponent;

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

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	bool GetListener(FVector& OutLocation) const;
	float SmoothedBlend = -1.f;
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
