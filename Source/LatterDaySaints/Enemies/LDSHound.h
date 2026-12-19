#pragma once

#include "CoreMinimal.h"
#include "Enemies/LDSEnemy.h"
#include "LDSHound.generated.h"

/**
 * The undead wolf (MOBS.hound): 34 HP, 3.5 m/s, a bite of 6 every 0.9 s from 1.4 m. They come in packs
 * (every 5th wave, min(12, 3 + 2 n/5) of them), which the wave director spawns together. A hound weaves
 * a little as it runs so a pack fans out round the target instead of queueing in a line.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSHound : public ALDSEnemy
{
	GENERATED_BODY()

public:
	ALDSHound();

protected:
	virtual void BeginPlay() override;
	virtual void Think(APawn* Target, float Dist, float Now, float DeltaSeconds) override;

private:
	float WeaveSide = 1.f;
	float WeavePhase = 0.f;
};
