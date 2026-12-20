#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "LDSBodyAnimInstance.generated.h"

class UAnimSequence;

/** One sampled clip for the worker thread. */
struct FLDSBodySample
{
	const UAnimSequence* Sequence = nullptr;
	float Time = 0.f;
	float Weight = 0.f;
};

struct FLDSBodyAnimProxy : public FAnimInstanceProxy
{
	FLDSBodyAnimProxy() = default;
	explicit FLDSBodyAnimProxy(UAnimInstance* InInstance) : FAnimInstanceProxy(InInstance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

	TArray<FLDSBodySample> Samples;
	const UAnimSequence* AimCenter = nullptr;
	const UAnimSequence* AimUp = nullptr;
	const UAnimSequence* AimDown = nullptr;
	float AimAlpha = 0.f;    // -1 looking down .. +1 looking up (of the aim offset's range)
	float CrouchAlpha = 0.f;
};

/**
 * The player's full body (Epic's Manny), seen by other players and in the debug third-person camera.
 * No Animation Blueprint: the proxy blends Epic's rifle or pistol idle, walk and jog clips (eight directions) and
 * applies the aim offset on the spine. Every input comes from replicated state: velocity, the replicated base aim
 * rotation, the crouch flag and the equipped weapon, so it plays the same on a remote client.
 */
UCLASS(Transient, NotBlueprintable)
class LATTERDAYSAINTS_API ULDSBodyAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	/** Rifle or pistol clip set (set by the body component when the weapon changes). */
	void SetPistol(bool bInPistol);
	bool IsPistol() const { return bPistol; }

	float Speed = 0.f;
	float Direction = 0.f;     // degrees, 0 = moving forward, +90 = to the right
	float AimPitch = 0.f;      // degrees, + up
	bool bCrouched = false;
	bool bInAir = false;

	/** Fill the proxy's work list; called from the proxy's PreUpdate on the game thread. */
	void BuildSamples(float DeltaSeconds, TArray<FLDSBodySample>& Out, const UAnimSequence*& C, const UAnimSequence*& U, const UAnimSequence*& D, float& Aim, float& Crouch);

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;

private:
	void LoadClips();

	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequence>> Walk;   // 8 directions: Fwd, Fwd_Right, Right, Bwd_Right, Bwd, Bwd_Left, Left, Fwd_Left
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequence>> Jog;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> Idle;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AoC;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AoU;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> AoD;

	bool bPistol = false;
	bool bLoaded = false;
	bool bLoadedPistol = false;
	float Phase = 0.f;          // 0..1 stride phase shared by every locomotion clip
	float IdleTime = 0.f;
	float SmoothDir = 0.f;
	float SmoothAim = 0.f;
	float SmoothCrouch = 0.f;
	float SmoothMove = 0.f;     // 0 idle .. 1 walk, 2 jog
};
