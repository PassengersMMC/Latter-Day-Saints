#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "LDSBurnEffect.generated.h"

/**
 * Burning: damage every TickPeriod for the duration given by SetByCaller "Data.Duration"; each tick
 * deals SetByCaller "Data.Damage". One stack per target: a new flame hit refreshes the duration
 * instead of stacking, so standing in the stream keeps the target alight without multiplying damage.
 * Grants State.Burning while active (for effects, AI panic and the HUD).
 */
UCLASS()
class LATTERDAYSAINTS_API ULDSBurnEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	static constexpr float TickPeriod = 0.25f;

	ULDSBurnEffect();
};
