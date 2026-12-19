#pragma once

#include "CoreMinimal.h"
#include "Enemies/LDSEnemy.h"
#include "LDSWisp.generated.h"

class UMaterialInstanceDynamic;
class UPointLightComponent;
class USceneComponent;
class UStaticMeshComponent;

/**
 * The wisp (MOBS.wisp): a wraith of cold soul-fire, 44 HP, drifting at 1.9 m/s. It hovers over the ground, keeps 7 to 13 m from
 * its prey, strafes in slow arcs and, inside 16 m, throws a soul-fire bolt (ALDSWispBolt, 14 damage at 9.5 m/s) every 2.6 s.
 * 80 points. It has no model: the look is a hooded shroud of primitives with a glowing skull, a flame tail, an aura and a light,
 * all drawn on every machine from the constructor. It dies in a rush of motes, the soul going up.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSWisp : public ALDSEnemy
{
	GENERATED_BODY()

public:
	ALDSWisp();
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void Think(APawn* Target, float Dist, float Now, float DeltaSeconds) override;
	virtual void OnMeleeLanded(APawn* Target, bool bStillInRange) override;
	virtual void UpdateLocomotionAnim(float, float) override {}
	virtual void ApplyTestPose(int32) override {}
	virtual float FacingSpeed() const override { return 3.f; }

	UPROPERTY(EditAnywhere, Category = "Wisp") float BoltSpeed = 950.f;       // 9.5 m/s
	UPROPERTY(EditAnywhere, Category = "Wisp") float KeepMin = 700.f;          // closes in beyond 13 m, backs off inside 7 m
	UPROPERTY(EditAnywhere, Category = "Wisp") float KeepMax = 1300.f;
	UPROPERTY(EditAnywhere, Category = "Wisp") float HoverHeight = 30.f;       // feet above the ground

private:
	void BuildLook();
	void ApplyLook(float Now, float DeltaSeconds);
	float GroundBelow(float Now);

	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Visual;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> ArmPivot[2];
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> Light;
	TArray<TObjectPtr<UStaticMeshComponent>> Shroud, Dark, Bone, Eyes, Flame, Aura, Motes, Tatters;

	TObjectPtr<UMaterialInstanceDynamic> MatShroud, MatDark, MatBone, MatEye, MatFlame, MatAura;

	float Phase = 0.f;
	float CastAt = -9.f;
	float DeathAt = -1.f;
	float GroundZ = 0.f;
	float NextGroundCheck = 0.f;
	bool bHaveGround = false;
	FVector MoteDir[8];
};
