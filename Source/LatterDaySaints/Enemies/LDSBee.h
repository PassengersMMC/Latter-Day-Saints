#pragma once

#include "CoreMinimal.h"
#include "Enemies/LDSEnemy.h"
#include "LDSBee.generated.h"

class UAudioComponent;
class UMaterialInstanceDynamic;
class USceneComponent;
class UStaticMeshComponent;

/**
 * The bee (MOBS.bee): a giant bee, 16 HP, 4.4 m/s, a sting of 5 every 1.2 s from 1.3 m. A few at a time drift in through every wave
 * (min(6, 1 + n/2)). It flies a metre and a half off the ground, weaving from side to side as it comes, drops to the player's height
 * when it closes, lunges as it stings, and buzzes (bee_buzz loop). 30 points. No model: a striped abdomen, a fuzzy thorax, a head with
 * eyes, antennae, legs and four flickering wings, all from primitives. It dies by tumbling out of the air in a puff of gold.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSBee : public ALDSEnemy
{
	GENERATED_BODY()

public:
	ALDSBee();
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void Think(APawn* Target, float Dist, float Now, float DeltaSeconds) override;
	virtual void UpdateLocomotionAnim(float, float) override {}
	virtual void ApplyTestPose(int32) override {}
	virtual float FacingSpeed() const override { return 8.f; }

	UPROPERTY(EditAnywhere, Category = "Bee") float CruiseHeight = 130.f;     // above the ground, as the browser lifts it

private:
	void BuildLook();
	void ApplyLook(float Now, float DeltaSeconds);
	float GroundBelow(float Now);

	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Visual;
	UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<USceneComponent>> WingPivots;
	TArray<TObjectPtr<UStaticMeshComponent>> Black, Amber, Eyes, Wings, Puffs;
	TObjectPtr<UMaterialInstanceDynamic> MatBlack, MatAmber, MatEye, MatWing, MatPuff;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> Buzz;

	float Phase = 0.f;
	float StungAt = -9.f;
	float DeathAt = -1.f;
	float FallZ = 0.f;
	float GroundZ = 0.f;
	float NextGroundCheck = 0.f;
	bool bHaveGround = false;
	FVector PuffDir[8];
};
