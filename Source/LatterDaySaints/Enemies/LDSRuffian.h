#pragma once

#include "CoreMinimal.h"
#include "Enemies/LDSEnemy.h"
#include "LDSRuffian.generated.h"

/**
 * The ruffian (MOBS.ruffian): 520 HP (scaled 1 + wave/15, not 0.04 per wave), 2.7 m/s, a maul of 36
 * every 1.5 s within 2.4 m. Every blow cracks the ground in front of him.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSRuffian : public ALDSEnemy
{
	GENERATED_BODY()

public:
	ALDSRuffian();

protected:
	virtual void OnMeleeLanded(APawn* Target, bool bStillInRange) override;
	virtual float ComputeHealthScale(int32 Wave) const override { return 1.f + Wave / 15.f; }
};
