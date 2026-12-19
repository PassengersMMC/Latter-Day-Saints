#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "LDSViewModelAnimInstance.generated.h"

class UAnimSequence;

/** One clip being played, with its blend weight fading toward a target. */
USTRUCT()
struct FLDSViewModelLayer
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<UAnimSequence> Sequence;
	float Time = 0.f;
	float Rate = 1.f;
	bool bLoop = true;
	float Weight = 0.f;
	float TargetWeight = 0.f;
	float FadeRate = 0.f;   // weight change per second; 0 snaps
};

/** What the worker thread needs to sample one layer. */
struct FLDSViewModelSample
{
	const UAnimSequence* Sequence = nullptr;
	float Time = 0.f;
	bool bLoop = true;
	float Weight = 0.f;
};

struct FLDSViewModelAnimProxy : public FAnimInstanceProxy
{
	FLDSViewModelAnimProxy() = default;
	explicit FLDSViewModelAnimProxy(UAnimInstance* InInstance) : FAnimInstanceProxy(InInstance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;
	void ApplyArmBulk(FPoseContext& Output) const;
	void ApplyThumb(FPoseContext& Output) const;

	TArray<FLDSViewModelSample> Samples;
	float ArmBulk = 1.f;
	float HandBulk = 1.f;
	float ThumbScale = 1.f;
	FVector ThumbRot = FVector::ZeroVector;
};

/**
 * Plays a view model's clips the way the browser game's three.js mixer did (src/main.js vmaBase / vmaOnce):
 * one looping base pose (idle, walk, sprint, ads) crossfaded on change, and one-shot moves (fire, reload, draw,
 * inspect, slashes) played over it, time-scaled to the game's timing, then handed back to the base.
 * Everything is driven from code; no Animation Blueprint is needed.
 */
UCLASS(Transient, NotBlueprintable)
class LATTERDAYSAINTS_API ULDSViewModelAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	/** Loop Sequence as the base pose at Rate. Walk and sprint keep their stride phase when switching between them. */
	void PlayBase(UAnimSequence* Sequence, float Rate = 1.f, float FadeTime = 0.18f);

	/** Play Sequence once over the base. Duration > 0 time-scales it to last that long. */
	void PlayOnce(UAnimSequence* Sequence, float Duration = 0.f, float FadeTime = 0.1f);

	/** Drop every layer (new weapon). */
	void ResetLayers();

	bool IsPlayingOnce() const { return OneShot >= 0; }
	const UAnimSequence* GetBaseSequence() const;

	/** Advance clip times and weights. Called by the proxy on the game thread before it copies the layers. */
	void Advance(float DeltaSeconds);

	const TArray<FLDSViewModelLayer>& GetLayers() const { return Layers; }

	/**
	 * Thickness of the upper arms and forearms (1 = as authored), applied around each bone's length axis so the
	 * hands stay where the clips put them. HandBulk sizes the hands themselves.
	 */
	float ArmBulk = 1.f;
	float HandBulk = 1.f;

	/**
	 * Thumb correction: the authored thumbs are long and stand straight up beside the handguard. ThumbScale shrinks
	 * the whole thumb chain; ThumbRot (Euler degrees, x roll, y pitch, z yaw) is a local curl added to each thumb bone.
	 */
	float ThumbScale = 1.f;
	FVector ThumbRot = FVector::ZeroVector;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;

private:
	void FadeTo(int32 Index, float FadeTime);

	UPROPERTY(Transient)
	TArray<FLDSViewModelLayer> Layers;

	int32 Base = INDEX_NONE;
	int32 OneShot = INDEX_NONE;
	float OneShotLeft = 0.f;
};
