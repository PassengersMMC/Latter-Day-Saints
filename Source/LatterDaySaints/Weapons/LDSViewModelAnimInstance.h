#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Weapons/LDSGripPose.h"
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
	void BlendSamples(FPoseContext& Output);
	void ApplyArmBulk(FPoseContext& Output) const;
	void ApplyThumb(FPoseContext& Output) const;
	void ApplyGrip(FPoseContext& Output);
	void BuildGripAxes(const FBoneContainer& Bones);
	void ApplySupportIK(FPoseContext& Output);

	// Support-hand IK (left hand to the fore-end, in the gun's frame). Weight 0 leaves the clip alone.
	float SupportWeight = 0.f;
	FVector SupportPos = FVector::ZeroVector;   // X added to the clip hand's place along the barrel; Y right and Z up from the bore line
	FVector SupportRot = FVector::ZeroVector;   // pitch, yaw, roll
	float SupportPalmSign = 1.f;
	FVector SupportLog = FVector::ZeroVector;
	FQuat SupportHandFrame = FQuat::Identity;   // the hand bone's own frame: X along the fingers, Z out of the palm (or its back, by PalmSign)
	FVector SupportFingers = FVector::ZeroVector;
	FVector SupportNormal = FVector::ZeroVector;
	bool bSupportBuilt = false;

	TArray<FLDSViewModelSample> Samples;
	float ArmBulk = 1.f;
	float HandBulk = 1.f;
	float ThumbScale = 1.f;
	FVector ThumbRot = FVector::ZeroVector;

	// Procedural grip layer (see LDSGripPose.h).
	TSharedPtr<const FLDSGripTable> GripTable;
	FName GripFamily;
	float GripWeight = 0.f;     // 0 = the clip's fingers, 1 = the grip pose
	float GripSign = 1.f;       // flips the curl direction
	float GripCurlAdd = 0.f;
	float GripSpreadAdd = 0.f;
	FVector4 GripThumbAdd = FVector4(0, 0, 0, 0);   // oppose, abduct, twist, curl
	float GripBias = 0.f;       // per-weapon extra curl on the wrapped fingers
	float GripThumbBias = 0.f;  // per-weapon extra thumb curl

	// Per hand and finger (index, middle, ring, pinky, thumb) and joint: the pose bone, its reference local rotation
	// and the axes (in the bone's own frame) it curls about and spreads about, measured from the reference pose.
	struct FGripBone
	{
		int32 MeshIndex = INDEX_NONE;
		FQuat RefLocal = FQuat::Identity;
		FVector CurlAxis = FVector::ZeroVector;
		FVector SpreadAxis = FVector::ZeroVector;
		FVector LengthAxis = FVector::ZeroVector;   // along the bone, in its own frame
		float SpreadSign = 1.f;
	};
	FGripBone GripBones[2][5][3];
	bool bGripAxesBuilt = false;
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

	/** Grip layer inputs, set by the view model component every frame. */
	TSharedPtr<const FLDSGripTable> GripTable;
	FName GripFamily;
	float GripWeight = 0.f;
	float GripSign = 1.f;
	float GripCurlAdd = 0.f;
	float GripSpreadAdd = 0.f;
	FVector4 GripThumbAdd = FVector4(0, 0, 0, 0);
	float GripBias = 0.f;
	float GripThumbBias = 0.f;

	/** Support-hand IK inputs, set by the view model component every frame (see FLDSViewModelAnimProxy). */
	float SupportWeight = 0.f;
	FVector SupportPos = FVector::ZeroVector;
	FVector SupportRot = FVector::ZeroVector;
	float SupportPalmSign = 1.f;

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
