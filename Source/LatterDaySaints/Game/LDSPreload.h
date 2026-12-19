#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Containers/Ticker.h"
#include "Engine/StreamableManager.h"
#include "LDSPreload.generated.h"

/**
 * Loads, in the background, the assets the game would otherwise load synchronously the first time they are needed, which is
 * what made an 80 to 100 ms frame at every weapon change and a 50 to 60 ms one at the first enemy of a match:
 *   - the first-person view model of every weapon in DT_Weapons (gun and arms skeletal meshes and every clip),
 *   - every soft-referenced asset on the enemy classes' defaults (the animation clips),
 *   - the sound effects in /Game/Audio/SFX, pulled into ULDSSound's cache a few per frame.
 * Runs only in a game world with a local player (not a dedicated server, not a commandlet). `lds.Preload 0` turns it off before the
 * map loads; `LDSPreload status` prints what it holds.
 */
UCLASS()
class LATTERDAYSAINTS_API ULDSPreloadSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	FString Describe() const;

private:
	bool TickSounds(float DeltaTime);
	void CollectViewModels(TArray<FSoftObjectPath>& Out);
	void CollectEnemies(TArray<FSoftObjectPath>& Out);

	TSharedPtr<FStreamableHandle> Handle;
	TArray<FName> SoundQueue;
	int32 SoundsTotal = 0;
	int32 AssetsRequested = 0;
	double StartedAt = 0.0;
	FTSTicker::FDelegateHandle TickHandle;
};
