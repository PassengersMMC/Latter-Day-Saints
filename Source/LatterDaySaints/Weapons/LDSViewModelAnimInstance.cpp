#include "Weapons/LDSViewModelAnimInstance.h"

#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "Animation/Skeleton.h"
#include "ReferenceSkeleton.h"

namespace
{
	bool IsStride(const UAnimSequence* Sequence)
	{
		if (!Sequence)
		{
			return false;
		}
		const FString Name = Sequence->GetName();
		return Name.EndsWith(TEXT("walk")) || Name.EndsWith(TEXT("sprint"));
	}
}

// ------------------------------------------------------------------------------------------ instance

FAnimInstanceProxy* ULDSViewModelAnimInstance::CreateAnimInstanceProxy()
{
	return new FLDSViewModelAnimProxy(this);
}

void ULDSViewModelAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete static_cast<FLDSViewModelAnimProxy*>(InProxy);
}

const UAnimSequence* ULDSViewModelAnimInstance::GetBaseSequence() const
{
	return Layers.IsValidIndex(Base) ? Layers[Base].Sequence.Get() : nullptr;
}

void ULDSViewModelAnimInstance::ResetLayers()
{
	Layers.Reset();
	Base = INDEX_NONE;
	OneShot = INDEX_NONE;
	OneShotLeft = 0.f;
}

void ULDSViewModelAnimInstance::FadeTo(int32 Index, float FadeTime)
{
	// three.js crossFadeTo: the new action rises 0 -> 1 and the others fall to 0, linearly, over FadeTime.
	const float Rate = FadeTime > KINDA_SMALL_NUMBER ? 1.f / FadeTime : 0.f;
	for (int32 i = 0; i < Layers.Num(); ++i)
	{
		Layers[i].TargetWeight = i == Index ? 1.f : 0.f;
		Layers[i].FadeRate = Rate;
	}
}

void ULDSViewModelAnimInstance::PlayBase(UAnimSequence* Sequence, float Rate, float FadeTime)
{
	if (!Sequence)
	{
		return;
	}
	if (Layers.IsValidIndex(Base) && Layers[Base].Sequence == Sequence)
	{
		Layers[Base].Rate = Rate;
		return;
	}

	FLDSViewModelLayer Layer;
	Layer.Sequence = Sequence;
	Layer.Rate = Rate;
	Layer.bLoop = true;
	if (Layers.IsValidIndex(Base) && IsStride(Layers[Base].Sequence) && IsStride(Sequence))
	{
		// keep the stride phase so the feet (and the gun's bob) don't jump between walk and sprint
		const float OldLength = FMath::Max(Layers[Base].Sequence->GetPlayLength(), KINDA_SMALL_NUMBER);
		Layer.Time = Layers[Base].Time / OldLength * Sequence->GetPlayLength();
	}

	const bool bUnderOneShot = OneShot != INDEX_NONE;
	if (bUnderOneShot && Layers.IsValidIndex(Base))
	{
		// hidden under a one-shot: swap the base outright, it fades in when the one-shot ends
		Layers[Base] = Layer;
		return;
	}
	Base = Layers.Add(Layer);
	if (!bUnderOneShot)
	{
		FadeTo(Base, Layers.Num() == 1 ? 0.f : FadeTime);
	}
}

void ULDSViewModelAnimInstance::PlayOnce(UAnimSequence* Sequence, float Duration, float FadeTime)
{
	if (!Sequence)
	{
		return;
	}
	const float Length = FMath::Max(Sequence->GetPlayLength(), KINDA_SMALL_NUMBER);
	FLDSViewModelLayer Layer;
	Layer.Sequence = Sequence;
	Layer.bLoop = false;
	Layer.Rate = Duration > 0.f ? Length / Duration : 1.f;
	OneShot = Layers.Add(Layer);
	OneShotLeft = Length / Layer.Rate;
	FadeTo(OneShot, Layers.Num() == 1 ? 0.f : FadeTime);
}

void ULDSViewModelAnimInstance::Advance(float DeltaSeconds)
{
	for (FLDSViewModelLayer& Layer : Layers)
	{
		if (!Layer.Sequence)
		{
			continue;
		}
		const float Length = Layer.Sequence->GetPlayLength();
		Layer.Time += DeltaSeconds * Layer.Rate;
		Layer.Time = Layer.bLoop && Length > 0.f ? FMath::Fmod(Layer.Time, Length) : FMath::Min(Layer.Time, Length);
		if (Layer.Time < 0.f)
		{
			Layer.Time += Length;
		}
		Layer.Weight = Layer.FadeRate > 0.f
			? FMath::FInterpConstantTo(Layer.Weight, Layer.TargetWeight, DeltaSeconds, Layer.FadeRate)
			: Layer.TargetWeight;
	}

	if (OneShot != INDEX_NONE)
	{
		OneShotLeft -= DeltaSeconds;
		if (OneShotLeft <= 0.f)
		{
			// hand back to the base pose; the one-shot holds its last frame while it fades
			if (Layers.IsValidIndex(Base))
			{
				FadeTo(Base, 0.13f);
			}
			OneShot = INDEX_NONE;
		}
	}

	// drop layers that have faded out, keeping the indices of the base and the one-shot right
	for (int32 i = Layers.Num() - 1; i >= 0; --i)
	{
		if (i == Base || i == OneShot || Layers[i].Weight > 0.f || Layers[i].TargetWeight > 0.f)
		{
			continue;
		}
		Layers.RemoveAt(i);
		Base -= Base > i ? 1 : 0;
		OneShot -= OneShot > i ? 1 : 0;
	}
}

// ------------------------------------------------------------------------------------------ proxy

void FLDSViewModelAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);

	Samples.Reset();
	ULDSViewModelAnimInstance* Instance = Cast<ULDSViewModelAnimInstance>(InAnimInstance);
	if (!Instance)
	{
		return;
	}
	Instance->Advance(DeltaSeconds);
	ArmBulk = Instance->ArmBulk;
	HandBulk = Instance->HandBulk;
	ThumbScale = Instance->ThumbScale;
	ThumbRot = Instance->ThumbRot;
	GripTable = Instance->GripTable;
	GripFamily = Instance->GripFamily;
	GripWeight = Instance->GripWeight;
	GripSign = Instance->GripSign;
	GripCurlAdd = Instance->GripCurlAdd;
	GripSpreadAdd = Instance->GripSpreadAdd;
	GripThumbAdd = Instance->GripThumbAdd;
	GripBias = Instance->GripBias;
	GripThumbBias = Instance->GripThumbBias;
	SupportWeight = Instance->SupportWeight;
	SupportPos = Instance->SupportPos;
	SupportRot = Instance->SupportRot;
	SupportPalmSign = Instance->SupportPalmSign;
	for (const FLDSViewModelLayer& Layer : Instance->GetLayers())
	{
		if (Layer.Sequence && Layer.Weight > 1e-3f)
		{
			Samples.Add({ Layer.Sequence.Get(), Layer.Time, Layer.bLoop, Layer.Weight });
		}
	}
}

bool FLDSViewModelAnimProxy::Evaluate(FPoseContext& Output)
{
	BlendSamples(Output);
	ApplySupportIK(Output);
	ApplyArmBulk(Output);
	ApplyThumb(Output);
	ApplyGrip(Output);
	return true;
}

void FLDSViewModelAnimProxy::BlendSamples(FPoseContext& Output)
{
	// n-way blend as a running normalised sum: each layer is mixed in at weight w / (sum so far + w)
	float Total = 0.f;
	for (const FLDSViewModelSample& Sample : Samples)
	{
		const FAnimExtractContext Extract(static_cast<double>(Sample.Time), false, {}, Sample.bLoop);
		if (Total <= 0.f)
		{
			FAnimationPoseData OutData(Output);
			Sample.Sequence->GetAnimationPose(OutData, Extract);
			Total = Sample.Weight;
			continue;
		}
		FPoseContext Layer(this);
		FAnimationPoseData LayerData(Layer);
		Sample.Sequence->GetAnimationPose(LayerData, Extract);

		const float Before = Total;
		Total += Sample.Weight;
		FAnimationPoseData OutData(Output);
		FAnimationRuntime::BlendTwoPosesTogetherInPlace(OutData, LayerData, Before / Total);
	}
	if (Total <= 0.f)
	{
		Output.ResetToRefPose();
	}
}


// ------------------------------------------------------------------------------------------ support-hand IK

namespace
{
	FTransform CompOf(const FCompactPose& Pose, FCompactPoseBoneIndex Bone)
	{
		FTransform T = Pose[Bone];
		for (FCompactPoseBoneIndex P = Pose.GetParentBoneIndex(Bone); P.IsValid(); P = Pose.GetParentBoneIndex(P))
		{
			T = T * Pose[P];
		}
		return T;
	}

	// Set a bone's component-space rotation by writing its local rotation (the parent's component rotation is taken as is).
	void SetCompRotation(FCompactPose& Pose, FCompactPoseBoneIndex Bone, const FQuat& CompRotation)
	{
		const FCompactPoseBoneIndex Parent = Pose.GetParentBoneIndex(Bone);
		const FQuat ParentRot = Parent.IsValid() ? CompOf(Pose, Parent).GetRotation() : FQuat::Identity;
		Pose[Bone].SetRotation((ParentRot.Inverse() * CompRotation).GetNormalized());
	}
}

void FLDSViewModelAnimProxy::ApplySupportIK(FPoseContext& Output)
{
	if (SupportWeight <= 0.001f)
	{
		return;
	}
	FCompactPose& Pose = Output.Pose;
	const FBoneContainer& Bones = Pose.GetBoneContainer();
	auto Find = [&Bones](const TCHAR* Name)
	{
		const int32 Index = Bones.GetPoseBoneIndexForBoneName(FName(Name));
		return Index == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
	};
	const FCompactPoseBoneIndex Upper = Find(TEXT("upperarm_L")), Fore = Find(TEXT("forearm_L")), Hand = Find(TEXT("hand_L"));
	const FCompactPoseBoneIndex Weapon = Find(TEXT("weapon")), Muzzle = Find(TEXT("muzzle"));
	if (!Upper.IsValid() || !Fore.IsValid() || !Hand.IsValid() || !Weapon.IsValid() || !Muzzle.IsValid())
	{
		return;
	}

	if (!bSupportBuilt)
	{
		bSupportBuilt = true;
		const FReferenceSkeleton& Ref = Bones.GetReferenceSkeleton();
		auto Comp = [&Ref](const TCHAR* Name) { return FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Ref.FindBoneIndex(FName(Name))); };
		const FTransform HandRef = Comp(TEXT("hand_L"));
		const FVector Across = (Comp(TEXT("index_01_L")).GetLocation() - Comp(TEXT("pinky_01_L")).GetLocation()).GetSafeNormal();
		const FVector Forward = (Comp(TEXT("middle_02_L")).GetLocation() - Comp(TEXT("middle_01_L")).GetLocation()).GetSafeNormal();
		const FVector Normal = FVector::CrossProduct(Across, Forward).GetSafeNormal();
		// into the hand bone's own frame
		SupportFingers = HandRef.GetRotation().UnrotateVector(Forward);
		SupportNormal = HandRef.GetRotation().UnrotateVector(Normal);
	}

	const FTransform WeaponC = CompOf(Pose, Weapon);
	const FTransform MuzzleC = CompOf(Pose, Muzzle);
	const FVector Fwd = (MuzzleC.GetLocation() - WeaponC.GetLocation()).GetSafeNormal();
	const FQuat GunFrame = FRotationMatrix::MakeFromXZ(Fwd, FVector::UpVector).ToQuat();
	const FVector Right = GunFrame.GetAxisY();
	const FVector Up = GunFrame.GetAxisZ();

	const FTransform UpperC = CompOf(Pose, Upper);
	const FTransform ForeC = CompOf(Pose, Fore);
	const FTransform HandC = CompOf(Pose, Hand);
	const FVector R = UpperC.GetLocation(), J = ForeC.GetLocation(), E = HandC.GetLocation();

	const float Along = FVector::DotProduct(E - WeaponC.GetLocation(), Fwd) + SupportPos.X;
	const FVector Goal = WeaponC.GetLocation() + Fwd * Along + Right * SupportPos.Y + Up * SupportPos.Z;
	const FVector Target = FMath::Lerp(E, Goal, SupportWeight);

	// two-bone solve, keeping the clip's elbow side
	const float L1 = (J - R).Size(), L2 = (E - J).Size();
	FVector ToTarget = Target - R;
	const float Dist = FMath::Clamp(static_cast<float>(ToTarget.Size()), FMath::Abs(L1 - L2) + 0.5f, L1 + L2 - 0.05f);
	ToTarget = ToTarget.GetSafeNormal();
	const float A = (L1 * L1 - L2 * L2 + Dist * Dist) / (2.f * Dist);
	const float H = FMath::Sqrt(FMath::Max(L1 * L1 - A * A, 0.f));
	FVector Pole = (J - R) - ToTarget * FVector::DotProduct(J - R, ToTarget);
	Pole = Pole.GetSafeNormal();
	const FVector NewJ = R + ToTarget * A + Pole * H;

	const FQuat UpperDelta = FQuat::FindBetweenNormals((J - R).GetSafeNormal(), (NewJ - R).GetSafeNormal());
	SetCompRotation(Pose, Upper, UpperDelta * UpperC.GetRotation());
	// the forearm (with its twist bone and the hand) moved with the upper arm: aim it at the target from the new elbow
	const FTransform ForeNow = CompOf(Pose, Fore);
	const FVector HandNow = CompOf(Pose, Hand).GetLocation();
	const FVector EndPoint = R + ToTarget * Dist;
	const FQuat ForeDelta = FQuat::FindBetweenNormals((HandNow - ForeNow.GetLocation()).GetSafeNormal(), (EndPoint - ForeNow.GetLocation()).GetSafeNormal());
	SetCompRotation(Pose, Fore, ForeDelta * ForeNow.GetRotation());

	// hand orientation: fingers across to the right, palm up, then the data's pitch, yaw and roll in the gun's frame
	// pitch tilts the fingers up or down (about the gun's forward), yaw swings them forward or back (about up), roll turns the hand about its fingers
	const FQuat Offset = FQuat(FVector::UpVector, FMath::DegreesToRadians(SupportRot.Y)) * FQuat(FVector::ForwardVector, FMath::DegreesToRadians(SupportRot.X))
		* FQuat(FVector::RightVector, FMath::DegreesToRadians(SupportRot.Z));
	const FVector FingerDir = GunFrame.RotateVector(Offset.RotateVector(FVector(0.f, 1.f, 0.f)));
	const FVector PalmDir = GunFrame.RotateVector(Offset.RotateVector(FVector(0.f, 0.f, 1.f)));
	const FQuat Desired = FRotationMatrix::MakeFromXZ(FingerDir, PalmDir).ToQuat();
	const FQuat BoneFrame = FRotationMatrix::MakeFromXZ(SupportFingers, SupportNormal * SupportPalmSign).ToQuat();
	const FQuat HandTarget = Desired * BoneFrame.Inverse();
	SetCompRotation(Pose, Hand, FQuat::Slerp(CompOf(Pose, Hand).GetRotation(), HandTarget, SupportWeight).GetNormalized());
}

void FLDSViewModelAnimProxy::ApplyArmBulk(FPoseContext& Output) const
{
	if (FMath::IsNearlyEqual(ArmBulk, 1.f) && FMath::IsNearlyEqual(HandBulk, 1.f))
	{
		return;
	}
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	auto Find = [&Bones](const TCHAR* Name)
	{
		const int32 Index = Bones.GetPoseBoneIndexForBoneName(FName(Name));
		return Index == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
	};
	// The axis a bone runs along is the one its child sits on in the reference pose.
	auto LengthAxis = [&Bones](FCompactPoseBoneIndex Child)
	{
		const FVector T = Bones.GetRefPoseTransform(Child).GetTranslation().GetAbs();
		return T.X >= T.Y && T.X >= T.Z ? 0 : (T.Y >= T.Z ? 1 : 2);
	};

	for (const TCHAR* Side : { TEXT("L"), TEXT("R") })
	{
		const FCompactPoseBoneIndex Upper = Find(*FString::Printf(TEXT("upperarm_%s"), Side));
		const FCompactPoseBoneIndex Fore = Find(*FString::Printf(TEXT("forearm_%s"), Side));
		const FCompactPoseBoneIndex Hand = Find(*FString::Printf(TEXT("hand_%s"), Side));
		if (!Upper.IsValid() || !Fore.IsValid() || !Hand.IsValid())
		{
			continue;
		}
		// Thicken the upper arm across its length; the forearm, twist bone and hand inherit that scale
		// (Unreal multiplies scale down the chain per axis), so the hand takes it back off.
		FVector Scale(ArmBulk);
		Scale[LengthAxis(Fore)] = 1.f;
		Output.Pose[Upper].SetScale3D(Output.Pose[Upper].GetScale3D() * Scale);
		Output.Pose[Hand].SetScale3D(Output.Pose[Hand].GetScale3D() * FVector(HandBulk) / Scale);
	}
}

void FLDSViewModelAnimProxy::ApplyThumb(FPoseContext& Output) const
{
	if (FMath::IsNearlyEqual(ThumbScale, 1.f) && ThumbRot.IsNearlyZero())
	{
		return;
	}
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	for (const TCHAR* Side : { TEXT("L"), TEXT("R") })
	{
		// the right rig is the left one mirrored across X: its local y and z turn the other way
		const FVector Euler = FCString::Strcmp(Side, TEXT("R")) == 0 ? ThumbRot * FVector(1.f, -1.f, -1.f) : ThumbRot;
		const FQuat Curl = FQuat::MakeFromEuler(Euler);
		for (int32 Segment = 1; Segment <= 3; ++Segment)
		{
			const int32 Index = Bones.GetPoseBoneIndexForBoneName(FName(*FString::Printf(TEXT("thumb_0%d_%s"), Segment, Side)));
			if (Index == INDEX_NONE)
			{
				continue;
			}
			const FCompactPoseBoneIndex Bone = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
			if (Segment == 1)
			{
				// children inherit the scale, so only the root of the chain is scaled
				Output.Pose[Bone].SetScale3D(Output.Pose[Bone].GetScale3D() * ThumbScale);
			}
			Output.Pose[Bone].SetRotation((Output.Pose[Bone].GetRotation() * Curl).GetNormalized());
		}
	}
}

// ------------------------------------------------------------------------------------------ procedural grip

namespace
{
	const TCHAR* FingerNames[5] = { TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky"), TEXT("thumb") };
}

void FLDSViewModelAnimProxy::BuildGripAxes(const FBoneContainer& Bones)
{
	bGripAxesBuilt = true;
	const FReferenceSkeleton& Ref = Bones.GetReferenceSkeleton();
	auto Index = [&Ref](const FString& Name) { return Ref.FindBoneIndex(FName(*Name)); };
	auto Comp = [&Ref](int32 Bone) { return FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Bone); };

	for (int32 Hand = 0; Hand < 2; ++Hand)
	{
		const TCHAR* Side = Hand == 0 ? TEXT("L") : TEXT("R");
		const int32 IndexKnuckle = Index(FString::Printf(TEXT("index_01_%s"), Side));
		const int32 PinkyKnuckle = Index(FString::Printf(TEXT("pinky_01_%s"), Side));
		const int32 MiddleKnuckle = Index(FString::Printf(TEXT("middle_01_%s"), Side));
		const int32 MiddleNext = Index(FString::Printf(TEXT("middle_02_%s"), Side));
		if (IndexKnuckle == INDEX_NONE || PinkyKnuckle == INDEX_NONE || MiddleKnuckle == INDEX_NONE || MiddleNext == INDEX_NONE)
		{
			continue;
		}
		// Palm frame: across the knuckles (pinky to index) and along the fingers; the palm normal is their cross
		// product. The right rig is the left mirrored, so its cross product points the other way: GripSign handles that.
		const FVector Across = (Comp(IndexKnuckle).GetLocation() - Comp(PinkyKnuckle).GetLocation()).GetSafeNormal();
		const FVector Forward = (Comp(MiddleNext).GetLocation() - Comp(MiddleKnuckle).GetLocation()).GetSafeNormal();
		const FVector Normal = FVector::CrossProduct(Across, Forward).GetSafeNormal();
		const FVector MiddleCentre = Comp(MiddleKnuckle).GetLocation();

		for (int32 Finger = 0; Finger < 5; ++Finger)
		{
			int32 Chain[4];
			for (int32 J = 0; J < 3; ++J)
			{
				Chain[J] = Index(FString::Printf(TEXT("%s_0%d_%s"), FingerNames[Finger], J + 1, Side));
			}
			Chain[3] = INDEX_NONE;
			for (int32 J = 0; J < 3; ++J)
			{
				FGripBone& Out = GripBones[Hand][Finger][J];
				Out.MeshIndex = Chain[J];
				if (Chain[J] == INDEX_NONE)
				{
					continue;
				}
				const FTransform BoneComp = Comp(Chain[J]);
				const FVector From = BoneComp.GetLocation();
				const FVector Dir = J < 2 && Chain[J + 1] != INDEX_NONE
					? (Comp(Chain[J + 1]).GetLocation() - From).GetSafeNormal()
					: (From - Comp(Chain[J - 1]).GetLocation()).GetSafeNormal();
				// rotating about cross(normal, dir) moves a finger's tip toward -normal
				const FVector CurlComp = FVector::CrossProduct(Normal, Dir).GetSafeNormal();
				const FQuat Inverse = BoneComp.GetRotation().Inverse();
				Out.RefLocal = Ref.GetRefBonePose()[Chain[J]].GetRotation();
				Out.CurlAxis = Inverse.RotateVector(CurlComp);
				Out.SpreadAxis = Inverse.RotateVector(Normal);
				Out.LengthAxis = Inverse.RotateVector(Dir);
				// spreading pushes a finger away from the middle finger, along the knuckle line
				Out.SpreadSign = FVector::DotProduct(From - MiddleCentre, Across) >= 0.f ? 1.f : -1.f;
			}
		}
	}
}

void FLDSViewModelAnimProxy::ApplyGrip(FPoseContext& Output)
{
	if (!GripTable.IsValid() || GripFamily.IsNone() || GripWeight <= 0.001f)
	{
		return;
	}
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	if (!bGripAxesBuilt)
	{
		BuildGripAxes(Bones);
	}

	for (int32 Hand = 0; Hand < 2; ++Hand)
	{
		const FLDSHandGrip* Grip = GripTable->Find(GripFamily, Hand == 1);
		if (!Grip)
		{
			continue;
		}
		const float Alpha = FMath::Clamp(GripWeight * Grip->Weight, 0.f, 1.f);
		const float Direction = GripSign * (Hand == 0 ? 1.f : -1.f);   // right hand: the axes come out mirrored

		auto Bend = [&](int32 Finger, int32 Joint, float CurlDegrees, float SpreadDegrees, float TwistDegrees)
		{
			const FGripBone& B = GripBones[Hand][Finger][Joint];
			if (B.MeshIndex == INDEX_NONE)
			{
				return;
			}
			const FCompactPoseBoneIndex Compact = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(B.MeshIndex));
			FQuat Target = B.RefLocal;
			if (SpreadDegrees != 0.f)
			{
				Target = Target * FQuat(B.SpreadAxis, FMath::DegreesToRadians(SpreadDegrees * B.SpreadSign * Direction));
			}
			if (TwistDegrees != 0.f)
			{
				Target = Target * FQuat(B.LengthAxis, FMath::DegreesToRadians(TwistDegrees * Direction));
			}
			Target = Target * FQuat(B.CurlAxis, FMath::DegreesToRadians(CurlDegrees * Direction));
			FTransform& Pose = Output.Pose[Compact];
			Pose.SetRotation(FQuat::Slerp(Pose.GetRotation(), Target, Alpha).GetNormalized());
		};

		for (int32 Finger = 0; Finger < 4; ++Finger)
		{
			const FLDSFingerPose& P = Grip->Fingers[Finger];
			// the per-weapon bias and live offset only add to fingers that actually wrap (an extended finger stays)
			const float Wrap = FMath::Clamp(P.Knuckle / 40.f, 0.f, 1.f);
			const float Extra = (GripBias + GripCurlAdd) * Wrap;
			Bend(Finger, 0, P.Knuckle + Extra, P.Spread + GripSpreadAdd, 0.f);
			Bend(Finger, 1, P.Middle + Extra * 1.3f, 0.f, 0.f);
			Bend(Finger, 2, P.Tip + Extra * 0.6f, 0.f, 0.f);
		}
		const FLDSThumbPose& T = Grip->Thumb;
		// thumb_01: opposition across the palm, abduction in the palm plane, twist about its length
		const FGripBone& T1 = GripBones[Hand][4][0];
		if (T1.MeshIndex != INDEX_NONE)
		{
			const FCompactPoseBoneIndex Compact = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(T1.MeshIndex));
			FQuat Target = T1.RefLocal
				* FQuat(T1.SpreadAxis, FMath::DegreesToRadians((T.Abduct + GripThumbAdd.Y) * Direction))
				* FQuat(T1.LengthAxis, FMath::DegreesToRadians((T.Twist + GripThumbAdd.Z) * Direction))
				* FQuat(T1.CurlAxis, FMath::DegreesToRadians((T.Oppose + GripThumbAdd.X) * Direction));
			FTransform& Pose = Output.Pose[Compact];
			Pose.SetRotation(FQuat::Slerp(Pose.GetRotation(), Target, Alpha).GetNormalized());
		}
		const float ThumbCurl = T.Curl + GripThumbAdd.W + GripThumbBias;
		Bend(4, 1, ThumbCurl, 0.f, 0.f);
		Bend(4, 2, ThumbCurl * 0.8f, 0.f, 0.f);
	}
}
