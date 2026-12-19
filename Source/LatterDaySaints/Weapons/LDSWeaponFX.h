#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraShakeBase.h"
#include "Components/ActorComponent.h"
#include "Subsystems/WorldSubsystem.h"
#include "LDSWeaponFX.generated.h"

class AActor;
class UDecalComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMaterialParameterCollection;
class UPointLightComponent;
class UStaticMesh;
class ULDSViewModelComponent;
struct FLDSWeaponRow;

/** What a shot struck, for the right debris and bullet hole. */
UENUM(BlueprintType)
enum class ELDSImpactSurface : uint8
{
	Ground,
	Wood,
	Stone,
	Flesh,
	Armor,
	Energy
};

/** Shape of one sprite (Per-instance custom data 5 of M_FX_Add / M_FX_Alpha). */
namespace LDSFXShape
{
	constexpr float Dot = 0.f;
	constexpr float Line = 1.f;
	constexpr float Star = 2.f;
	constexpr float Ring = 3.f;
	constexpr float Lick = 4.f;   // a lumpy tongue of flame; add a 0..1 fraction for a different seed (see LickShape())
}

/** Flipbook sheets (8x8 frames, tools/fx/gen_flipbooks.py). FLDSEmit::Flip picks one; 0 draws the procedural shape instead. */
namespace LDSFlip
{
	constexpr int32 None = 0;
	constexpr int32 Fireball = 1;   // premultiplied emission + opacity, a billowing fireball that cools to soot
	constexpr int32 Lick = 2;       // a tongue of flame, tip toward the sprite's long axis (the velocity)
	constexpr int32 Smoke = 3;      // lit smoke puff
	constexpr int32 Dust = 4;       // a flat, fast ground burst
	constexpr int32 Count = 4;
}

/** One sprite particle. Units are centimetres and seconds. Gravity is cm/s^2 and positive falls; the browser's m/s^2 x 100. */
struct FLDSEmit
{
	FVector Pos = FVector::ZeroVector;
	FVector Vel = FVector::ZeroVector;
	float Life = 1.f;
	float Size0 = 10.f;      // diameter
	float Size1 = 10.f;
	FLinearColor Color0 = FLinearColor::White;
	FLinearColor Color1 = FLinearColor::White;
	TOptional<FLinearColor> Mid;   // colour at 30% of the life
	float Alpha = 1.f;
	float Gravity = 0.f;
	float Drag = -1.f;       // <0: the browser's 1.2 (additive) or 2.2 (smoke)
	float Hardness = 1.5f;   // falloff exponent of the sprite
	float Shape = LDSFXShape::Dot;
	float Spin = 0.f;        // rad/s
	float Turb = 0.f;        // random swirl acceleration, cm/s^2 (flames and smoke)
	float Length = 0.f;      // >0: a streak this long along the velocity
	FVector Normal = FVector::ZeroVector;   // non-zero: lie flat on this normal instead of facing the camera
	bool bAdd = true;
	int32 Flip = 0;          // LDSFlip::*: draw a flipbook (Color0/1 multiply it: smoke albedo, or fire gain) instead of the procedural shape
	float Delay = 0.f;       // seconds before it appears
	float Frame0 = 0.f;      // the part of the sheet played over the life, 0..1
	float Frame1 = 1.f;
};

/** Flash look for one weapon family. */
struct FLDSFlashStyle
{
	float Size = 26.f;                         // star diameter, cm
	float PlumeLength = 55.f;
	FLinearColor Tint = FLinearColor(1.f, 0.62f, 0.25f);
	FLinearColor Hot = FLinearColor(1.f, 0.95f, 0.8f);
	float Light = 9000.f;                      // candelas
	float Duration = 0.055f;
};

/** Explosion camera shake: a short decaying rumble, scaled by distance. */
UCLASS()
class ULDSExplosionShakePattern : public UCameraShakePattern
{
	GENERATED_BODY()
public:
	virtual void GetShakePatternInfoImpl(FCameraShakeInfo& OutInfo) const override;
	virtual void StartShakePatternImpl(const FCameraShakePatternStartParams& Params) override;
	virtual void UpdateShakePatternImpl(const FCameraShakePatternUpdateParams& Params, FCameraShakePatternUpdateResult& OutResult) override;
	virtual bool IsFinishedImpl() const override { return Elapsed >= Duration; }

	float Duration = 0.7f;
private:
	float Elapsed = 0.f;
	float Seed = 0.f;
};

UCLASS()
class ULDSExplosionShake : public UCameraShakeBase
{
	GENERATED_BODY()
public:
	ULDSExplosionShake(const FObjectInitializer& Init);
};

/**
 * The first-person muzzle flash. Lives on the locally controlled pawn: a star, a hot core and a plume, drawn as
 * first-person primitives at the gun's `muzzle` socket so they sit on the view model, plus a short point light.
 */
UCLASS()
class ULDSMuzzleFlash : public UActorComponent
{
	GENERATED_BODY()
public:
	ULDSMuzzleFlash();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	void Fire(const FLDSFlashStyle& Style, float Scale);
	/** World position of the muzzle (or a guess before the gun exists). */
	FVector GetMuzzleWorld() const;
	FVector GetMuzzleForward() const;

private:
	void EnsureParts();

	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Quads;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> Light;
	UPROPERTY(Transient) TWeakObjectPtr<USceneComponent> AttachedTo;
	FLDSFlashStyle Style;
	float Scale = 1.f;
	float Age = 0.f;
	float LightDuration = 0.055f;
	float Roll = 0.f;
	float PlumeRoll = 0.f;
	bool bActive = false;
};

/**
 * Weapon effects for one world: a pooled sprite particle system (instanced quads: additive for fire, sparks and flashes,
 * translucent for smoke and dust), instanced shell casings, deferred decals for bullet holes and scorch marks, and a few
 * pooled point lights. Everything has a hard cap so a minigun or a flamethrower cannot run away.
 * All entry points are safe no-ops on a dedicated server or when /Game/FX has not been built (tools/unreal/build_fx_assets.py).
 */
UCLASS()
class LATTERDAYSAINTS_API ULDSWeaponFX : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static ULDSWeaponFX* Get(const UObject* WorldContext);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// ---- raw sprites
	void Emit(const FLDSEmit& P);
	/** One streak (a tracer or a beam): from A to B in Life seconds. */
	void Streak(const FVector& A, const FVector& B, float Life, float Width, float Length, const FLinearColor& Tint, float Intensity, bool bTravel);

	// ---- weapons
	/** Family style for a weapon row. */
	static FLDSFlashStyle StyleFor(const FLDSWeaponRow& Row, FName Key);
	/** Smoke and sparks at the muzzle (the flash itself is ULDSMuzzleFlash on the shooter, or WorldFlash for others). */
	void MuzzleSmoke(const FLDSWeaponRow& Row, FName Key, const FVector& Muzzle, const FVector& Dir, bool bLocalView);
	/** A flash in the world, for shots the local player did not fire from the view model. */
	void WorldFlash(const FLDSWeaponRow& Row, FName Key, const FVector& Muzzle, const FVector& Dir);
	/** Tracer from the muzzle to where the shot ended (bBody: the end is inside a body). */
	void ShotTracer(const FLDSWeaponRow& Row, FName Key, const FVector& Muzzle, const FVector& End, bool bLocalView);
	/** Surface effects where a hit landed. Normal points away from the surface. */
	void Impact(ELDSImpactSurface Surface, const FVector& Location, const FVector& Normal, const FVector& ShotDir, const FLinearColor& Tint, bool bDecal = true);
	/** Work out the surface from a hit result. */
	static ELDSImpactSurface ClassifyHit(const FHitResult& Hit, bool bEnemyArmoured = false);
	/** The flamethrower's stream for one shot. */
	void FlameStream(const FVector& Muzzle, const FVector& Dir, float Dist, bool bHitBody, bool bHitGround, const FVector& End, const FVector& EndNormal);
	/** A rail rifle beam. */
	void RailBeam(const FVector& A, const FVector& B, const FLinearColor& Tint);
	/** The ray pistol's hoops of light along the shot. */
	void RayRings(const FVector& A, const FVector& B, const FLinearColor& Tint);
	/** An explosion: flash, fireball, smoke, sparks and debris, a scorch mark, light, shake and sound. Radius in cm. */
	void Explosion(const FVector& Location, const FVector& Normal, float RadiusCm, float ShakeScale = 1.f);
	/** A brass or shell casing leaving the gun: ejection point and the direction the shooter faces. */
	void EjectCasing(const FVector& From, const FVector& Right, const FVector& Forward, const FVector& ShooterVelocity, bool bShell, float Scale);
	/** A short light. */
	void FlashLight(const FVector& Location, const FLinearColor& Color, float Candelas, float RadiusCm, float Duration);
	/** A decal on a surface. Kind: 0 bullet hole, 1 scorch, 2 blood, 3 bolt scar. */
	void PlaceDecal(const FVector& Location, const FVector& Normal, int32 Kind, float SizeCm, float Lifetime);
	/** A patch of ground that keeps burning for a moment. */
	void GroundFire(const FVector& Location, float Seconds);
	/** Caps the effect budget: 0.5 halves the counts of the optional extras. */
	void SetQuality(float InQuality) { Quality = InQuality; }
	float GetQuality() const { return Quality; }

	/** Spawns every effect in front of the first player: names are muzzle, impacts, explosion, flame, rail, ray, casings. */
	void DebugShow(const FString& What);

private:
	struct FParticle
	{
		FLDSEmit E;
		float Age = 0.f;
		bool bAlive = false;
		float Roll = 0.f;
		float Phase = 0.f;
		float SunVis = 1.f;      // 0 when something stands between a smoke puff and the sun
		float Mirror = 1.f;
	};
	struct FLayer
	{
		UInstancedStaticMeshComponent* Ism = nullptr;
		TArray<FParticle> Pool;
		TArray<FTransform> Xf;
		TArray<float> Data;
		int32 Cursor = 0;
		int32 Live = 0;
		bool bNeedsClear = false;
	};
	struct FCasing
	{
		FVector Pos, Vel, Spin;
		FQuat Rot = FQuat::Identity;
		float Age = 0.f;
		float Scale = 1.f;
		bool bAlive = false, bRest = false, bShell = false;
	};
	struct FLight
	{
		UPointLightComponent* Comp = nullptr;
		float Age = 0.f, Life = 0.f, Peak = 0.f;
	};
	struct FDecal
	{
		UDecalComponent* Comp = nullptr;
		UMaterialInstanceDynamic* Mat = nullptr;
		double Born = -1.0;
		float Life = 0.f;
		float BaseOpacity = 1.f;
		FVector Pos = FVector::ZeroVector;
		int32 Kind = 0;
	};
	struct FFire
	{
		FVector Pos = FVector::ZeroVector;
		float Until = 0.f, Next = 0.f;
	};

	enum ELayer { LayerAdd, LayerAlpha, LayerFireball, LayerLick, LayerSmoke, LayerDust, LayerCount };
	void EnsureReady();
	bool IsReady() const { return Holder != nullptr && Layers[LayerAdd].Ism != nullptr; }
	void UpdateSun();
	void MakeLayer(FLayer& L, UMaterialInterface* Mat, int32 Count, int32 SortPriority);
	void TickLayer(FLayer& L, float Dt, FVector Cam);
	void FlushLayer(FLayer& L);
	void TickCasings(float Dt);
	void TickLights(float Dt);
	void TickDecals();
	void TickFires(float Dt);
	FVector CameraLocation() const;

	UPROPERTY(Transient) TObjectPtr<AActor> Holder;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> AddMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> AlphaMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> LitMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> DecalMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialParameterCollection> FxMpc;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> CasingIsm;
	UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> LightComps;
	UPROPERTY(Transient) TArray<TObjectPtr<UDecalComponent>> DecalComps;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> DecalMids;

	FLayer Layers[LayerCount];
	FVector SunDir = FVector(0.3, 0.2, 0.9).GetSafeNormal();   // toward the sun
	double NextSunCheck = 0.0;
	bool bSunUp = true;
	TArray<FCasing> Casings;
	TArray<FLight> Lights;
	TArray<FDecal> Decals;
	TArray<FFire> Fires;
	int32 DecalCursor = 0;
	int32 LightCursor = 0;
	int32 CasingCursor = 0;
	double LastFlameTime = -1.0;
	// debug: a flame stream held from a fixed spot (LDSFX flamehold), so the camera can be moved around it
	FVector HoldMuzzle = FVector::ZeroVector, HoldDir = FVector::ForwardVector;
	double HoldUntil = 0.0, HoldNext = 0.0;
	float Quality = 1.f;
	bool bTried = false;
	FVector LastCam = FVector::ZeroVector;
	double LastShake = 0.0;
};
