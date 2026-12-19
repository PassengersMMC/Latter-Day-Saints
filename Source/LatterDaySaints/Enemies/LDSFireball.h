#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LDSFireball.generated.h"

class UProjectileMovementComponent;
class USphereComponent;
class UStaticMeshComponent;

/** Soul-fire bolt thrown by wisps and the Rig. Server applies damage (and a short burn) on contact. */
UCLASS()
class LATTERDAYSAINTS_API ALDSFireball : public AActor
{
	GENERATED_BODY()

public:
	ALDSFireball();

	void Launch(const FVector& Velocity, float InDamage, float InBurnDps, float InBurnDuration);

protected:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USphereComponent> Collision;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Glow;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UProjectileMovementComponent> Movement;

	UFUNCTION()
	void OnOverlap(UPrimitiveComponent* OverlappedComp, AActor* Other, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& Sweep);

	UFUNCTION()
	void OnHit(UPrimitiveComponent* HitComp, AActor* Other, UPrimitiveComponent* OtherComp,
		FVector NormalImpulse, const FHitResult& Hit);

private:
	float Damage = 0.f;
	float BurnDps = 0.f;
	float BurnDuration = 0.f;
};
