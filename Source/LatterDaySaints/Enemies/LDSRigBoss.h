#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "Enemies/LDSEnemy.h"
#include "Enemies/LDSRigAttackComponent.h"
#include "LDSRigBoss.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;
class SWidget;

/**
 * A hit sphere whose physics body is named "eye". The weapon traces read FHitResult::BoneName and map it through
 * ULDSCombatLibrary::HitZoneFromBone, which turns anything containing "eye" into HitZone.WeakPoint. A static mesh
 * hit has no bone, so the sphere's body setup carries the name instead.
 */
UCLASS()
class LATTERDAYSAINTS_API ULDSRigEyeComponent : public USphereComponent
{
	GENERATED_BODY()

public:
	virtual UBodySetup* GetBodySetup() override;
};

/**
 * The Rig, the boss of every tenth wave. Ported from the browser's MOBS.rig (main.js ~5700, ~7970):
 * a scanned machine ten centimetres across, stood nearly four metres wide, hovering and drifting at 1.2 m/s towards
 * the nearest player. Armoured everywhere except its two eyes (the sensor rings). The attacks live in
 * ULDSRigAttackComponent; this actor adds the body, the eye weak points, the telegraphs, the health bar and the death.
 *
 * Derives from ALDSEnemy so the wave director can treat it as any other enemy (SetWave, OnEnemyDied, IsDead,
 * KillBounty); the zouave mesh is switched off and Tick is replaced.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSRigBoss : public ALDSEnemy
{
	GENERATED_BODY()

public:
	ALDSRigBoss();

	virtual void Tick(float DeltaSeconds) override;

	float GetHealthFraction() const;
	bool IsFrenzied() const;

	/** Test helper: sets health to a fraction of its maximum (server). */
	void SetHealthFraction(float Fraction);

	ULDSRigAttackComponent* GetAttacks() const { return Attacks; }

	// --- tuning ---
	UPROPERTY(EditAnywhere, Category = "Rig") float HoverHeight = 45.f;           // cm (browser 0.45 m)
	UPROPERTY(EditAnywhere, Category = "Rig") float BodyWidth = 400.f;            // cm, the scan stood "about 4 m wide"
	UPROPERTY(EditAnywhere, Category = "Rig") float PlayerHealthBonus = 0.6f;     // x(1 + 0.6 per extra player)
	UPROPERTY(EditAnywhere, Category = "Rig") float StopDistance = 900.f;         // cm; keeps this far off a player
	UPROPERTY(EditAnywhere, Category = "Rig") float TurnRate = 40.f;              // deg/s
	UPROPERTY(EditAnywhere, Category = "Rig") FVector ArmourExtent = FVector(118.f, 195.f, 148.f);   // half-size, cm: the shootable body, shallower than the mesh so the eyes poke out
	UPROPERTY(EditAnywhere, Category = "Rig") FVector ArmourCentre = FVector(0.f, 0.f, 150.f);
	UPROPERTY(EditAnywhere, Category = "Rig") float EyeRadius = 46.f;             // cm (browser eyeR 0.46)
	/** Yaw of the scan mesh relative to the actor, so its face lines up with the actor's forward. */
	UPROPERTY(EditAnywhere, Category = "Rig") float MeshYaw = 90.f;   // the scan faces -Y in its own space
	/** Eye centres in actor space (cm, before hover), filled from the scan's sensor rings. */
	UPROPERTY(EditAnywhere, Category = "Rig") FVector EyeLeft = FVector(120.f, -97.f, 125.f);
	UPROPERTY(EditAnywhere, Category = "Rig") FVector EyeRight = FVector(120.f, 8.f, 125.f);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	UPROPERTY(VisibleAnywhere, Category = "Rig") TObjectPtr<USceneComponent> Hull;
	UPROPERTY(VisibleAnywhere, Category = "Rig") TObjectPtr<UStaticMeshComponent> RigMesh;
	UPROPERTY(VisibleAnywhere, Category = "Rig") TObjectPtr<UBoxComponent> Armour;
	UPROPERTY(VisibleAnywhere, Category = "Rig") TObjectPtr<ULDSRigEyeComponent> EyeL;
	UPROPERTY(VisibleAnywhere, Category = "Rig") TObjectPtr<ULDSRigEyeComponent> EyeR;
	UPROPERTY(VisibleAnywhere, Category = "Rig") TObjectPtr<UStaticMeshComponent> EyeCoreL;
	UPROPERTY(VisibleAnywhere, Category = "Rig") TObjectPtr<UStaticMeshComponent> EyeCoreR;
	UPROPERTY(VisibleAnywhere, Category = "Rig") TObjectPtr<UStaticMeshComponent> EyeRingL;
	UPROPERTY(VisibleAnywhere, Category = "Rig") TObjectPtr<UStaticMeshComponent> EyeRingR;
	UPROPERTY(VisibleAnywhere, Category = "Rig") TObjectPtr<UPointLightComponent> EyeLight;
	UPROPERTY(VisibleAnywhere, Category = "Rig") TObjectPtr<ULDSRigAttackComponent> Attacks;

private:
	struct FRingFx
	{
		TWeakObjectPtr<UStaticMeshComponent> Disc;
		TWeakObjectPtr<UStaticMeshComponent> Beam;
		TWeakObjectPtr<UMaterialInstanceDynamic> Mid;
		TWeakObjectPtr<UMaterialInstanceDynamic> BeamMid;
		FVector Centre = FVector::ZeroVector;
		float Start = 0.f;
		float Warning = 0.f;   // > 0: a strike mark; 0: a travelling sound ring
		float Burst = 0.f;     // seconds into the landing flash
	};

	struct FBlast
	{
		TWeakObjectPtr<UStaticMeshComponent> Ball;
		TWeakObjectPtr<UMaterialInstanceDynamic> Mid;
		FVector Centre = FVector::ZeroVector;
		float Start = 0.f;
		float Life = 1.f;
		float Size = 400.f;
		FLinearColor Colour = FLinearColor(1.f, 0.4f, 0.1f);
	};

	UFUNCTION() void OnAttackStarted(ELDSRigAttack Attack);
	UFUNCTION() void OnStrikeMarked(FVector Location, float WarningSeconds);
	UFUNCTION(NetMulticast, Unreliable) void MulticastSoundRing(FVector Centre);
	UFUNCTION(NetMulticast, Unreliable) void MulticastStrikeMark(FVector Location, float WarningSeconds);
	UFUNCTION(NetMulticast, Reliable) void MulticastDeathFx();

	void HandleRigDied(ALDSEnemy* Enemy);
	void ServerMove(float DeltaSeconds);
	void TickFx(float Now, float DeltaSeconds);
	void SpawnRing(const FVector& Centre, float Warning);
	void SpawnBlast(const FVector& Centre, float Delay, float Size, float Life, const FLinearColor& Colour);
	UStaticMeshComponent* MakeFxMesh(UStaticMesh* Mesh, UMaterialInterface* Mat, UMaterialInstanceDynamic*& OutMid);
	float GroundZ(const FVector& At, float Fallback) const;
	APawn* NearestPlayer() const;
	void AddBossBar();
	void RemoveBossBar();

	UPROPERTY(Transient) TObjectPtr<UStaticMesh> PlaneMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> SphereMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CylinderMesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> GlowMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> RingMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> EyeCoreMid;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> EyeRingMid;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> TintMid;

	TArray<FRingFx> Rings;
	TArray<FBlast> Blasts;
	TSharedPtr<SWidget> BossBar;
	double BarCheckAt = 0.0;        // next self-heal check of the boss bar (B-026)

	float GroundOffset = 0.f;       // actor centre above the ground
	float MeshBaseZ = 0.f;
	float DeathAt = -1.f;
	bool bDeathFx = false;
};
