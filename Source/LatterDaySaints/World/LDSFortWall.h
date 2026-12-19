#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LDSFortWall.generated.h"

class UBoxComponent;

/**
 * An invisible length of the fort's wire: blocks Pawns only (players stay in, the dead stay out, except by a breach)
 * and ignores everything else, so shots and projectiles go through the wire as they do in the browser. The build script
 * lays them between the breaches. Set the box extents (half sizes, cm); the actor's transform places it.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSFortWall : public AActor
{
	GENERATED_BODY()

public:
	ALDSFortWall();

	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Box;
};
