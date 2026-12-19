#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LDSWispBolt.generated.h"

class UMaterialInstanceDynamic;
class UPointLightComponent;
class UProjectileMovementComponent;
class USphereComponent;
class UStaticMeshComponent;

/**
 * The wisp's soul-fire bolt (the browser's 'fb' projectile as the wisp throws it): 9.5 m/s, one hit of the wisp's damage on a
 * player, gone on any wall, tree or the ground. A glowing core, a halo, a short tail of embers and a light, all additive and
 * unlit-looking so it reads against both the sky and the woods. The server owns damage; the look is built in the constructor.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSWispBolt : public AActor
{
	GENERATED_BODY()

public:
	ALDSWispBolt();

	/** Server: set the flight going. */
	void Launch(const FVector& Velocity, float InDamage);

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere) TObjectPtr<USphereComponent> Collision;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProjectileMovementComponent> Movement;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Core;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Halo;
	UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UStaticMeshComponent>> Tail;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> Light;

	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CoreMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> HaloMat;

	UFUNCTION() void OnOverlap(UPrimitiveComponent* OverlappedComp, AActor* Other, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& Sweep);
	UFUNCTION() void OnHit(UPrimitiveComponent* HitComp, AActor* Other, UPrimitiveComponent* OtherComp,
		FVector NormalImpulse, const FHitResult& Hit);
	UFUNCTION() void OnRep_Burst();

	void Burst();

	UPROPERTY(ReplicatedUsing = OnRep_Burst) bool bBurst = false;
	float Damage = 0.f;
	float BurstAge = 0.f;
};
