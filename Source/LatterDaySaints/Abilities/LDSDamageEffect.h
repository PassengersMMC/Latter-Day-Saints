#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "LDSDamageEffect.generated.h"

/** Instant effect: adds the SetByCaller "Data.Damage" magnitude to the IncomingDamage meta attribute. */
UCLASS()
class LATTERDAYSAINTS_API ULDSDamageEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	ULDSDamageEffect();
};
