#pragma once

#include "CoreMinimal.h"
#include "Weapons/LDSViewModelAnimInstance.h"
#include "LDSViewModelManny.generated.h"

/** Where one of Manny's hands has to be (component space of the Manny mesh): the hand bone's own transform. */
struct FLDSMannyHand
{
	FVector Location = FVector::ZeroVector;
	FQuat Rotation = FQuat::Identity;
	float Weight = 0.f;
	/** Extra finger curl in degrees on top of Epic's pose (wrapped fingers; negative opens them). */
	float Curl = 0.f;
	/**
	 * Anchored mode: Location is where the PALM centre goes (not the hand bone), the arm reaches for it and the hand keeps the
	 * clip's own orientation, so Epic's authored grip survives. PalmLocal is the palm centre in the hand bone's frame.
	 */
	bool bKeepRotation = false;
	FQuat ExtraRotation = FQuat::Identity;   // with bKeepRotation: turned on top of the clip's hand (component space), e.g. rolled about the barrel
	FVector PalmLocal = FVector::ZeroVector;
};

struct FLDSMannyAnimProxy : public FLDSViewModelAnimProxy
{
	FLDSMannyAnimProxy() = default;
	explicit FLDSMannyAnimProxy(UAnimInstance* InInstance) : FLDSViewModelAnimProxy(InInstance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

	void SolveHand(FPoseContext& Output, bool bRight) const;
	void BuildMannyAxes(const FBoneContainer& Bones);
	void ApplyMannyCurl(FPoseContext& Output) const;
	void ApplyMannyBulk(FPoseContext& Output) const;

	FLDSMannyHand Hands[2];   // 0 left, 1 right
	float MannyArmBulk = 1.f;
	float MannyHandBulk = 1.f;
	float ThumbCurlAdd = 0.f;
	FRotator ThumbBaseL = FRotator::ZeroRotator;   // anchored: extra local rotation of thumb_01_l (lays Epic's raised foregrip thumb along the handguard)

	bool bMannyBuilt = false;
	struct FFingerAxis { int32 MeshIndex = INDEX_NONE; FVector CurlAxis = FVector::ZeroVector; };
	FFingerAxis Fingers[2][4][3];   // index, middle, ring, pinky x 3 joints (thumb separately)
	FFingerAxis Thumbs[2][3];
};

/**
 * Drives Epic's mannequin (Manny) as the first-person arms. The pose comes from Epic's rifle or pistol clips, then
 * both hands are solved onto targets the view model component computes from the gun (see ULDSViewModelComponent).
 */
UCLASS(Transient, NotBlueprintable)
class LATTERDAYSAINTS_API ULDSMannyAnimInstance : public ULDSViewModelAnimInstance
{
	GENERATED_BODY()

public:
	FLDSMannyHand Hands[2];
	float MannyArmBulk = 1.f;
	float MannyHandBulk = 1.f;
	float ThumbCurlAdd = 0.f;
	FRotator ThumbBaseL = FRotator::ZeroRotator;   // anchored: extra local rotation of thumb_01_l (lays Epic's raised foregrip thumb along the handguard)

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
};
