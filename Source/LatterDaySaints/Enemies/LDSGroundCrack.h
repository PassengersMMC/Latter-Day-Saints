#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LDSGroundCrack.generated.h"

class UPointLightComponent;
class UStaticMeshComponent;

/**
 * The shock of a maul or a fist on the ground (the browser's mobSlamFx): a flash, a ring of dust
 * racing out along the floor, and a scorch that lingers a moment. Not replicated: built from the
 * engine's basic shapes, so a stand-in until the effects package gives it Niagara.
 */
UCLASS(NotPlaceable)
class LATTERDAYSAINTS_API ALDSGroundCrack : public AActor
{
	GENERATED_BODY()

public:
	ALDSGroundCrack();
	virtual void Tick(float DeltaSeconds) override;

	/** A crack on the ground at Where (a point on the floor), reaching Radius cm. */
	static ALDSGroundCrack* Spawn(UWorld* World, const FVector& Where, float Radius, const FLinearColor& Tint);

private:
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Ring;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Scorch;
	UPROPERTY() TObjectPtr<UPointLightComponent> Flash;
	float Radius = 200.f;
	float Age = 0.f;
};
