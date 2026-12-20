#include "Weapons/LDSViewModelManny.h"

#include "Animation/AnimSequence.h"
#include "AnimationRuntime.h"
#include "ReferenceSkeleton.h"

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

	void SetCompRotation(FCompactPose& Pose, FCompactPoseBoneIndex Bone, const FQuat& CompRotation)
	{
		const FCompactPoseBoneIndex Parent = Pose.GetParentBoneIndex(Bone);
		const FQuat ParentRot = Parent.IsValid() ? CompOf(Pose, Parent).GetRotation() : FQuat::Identity;
		Pose[Bone].SetRotation((ParentRot.Inverse() * CompRotation).GetNormalized());
	}

	FCompactPoseBoneIndex FindBone(const FBoneContainer& Bones, const FString& Name)
	{
		const int32 Index = Bones.GetPoseBoneIndexForBoneName(FName(*Name));
		return Index == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
	}
}

FAnimInstanceProxy* ULDSMannyAnimInstance::CreateAnimInstanceProxy()
{
	return new FLDSMannyAnimProxy(this);
}

void FLDSMannyAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FLDSViewModelAnimProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	if (const ULDSMannyAnimInstance* Instance = Cast<ULDSMannyAnimInstance>(InAnimInstance))
	{
		Hands[0] = Instance->Hands[0];
		Hands[1] = Instance->Hands[1];
		MannyArmBulk = Instance->MannyArmBulk;
		MannyHandBulk = Instance->MannyHandBulk;
		ThumbCurlAdd = Instance->ThumbCurlAdd;
		ThumbBaseL = Instance->ThumbBaseL;
	}
}

bool FLDSMannyAnimProxy::Evaluate(FPoseContext& Output)
{
	BlendSamples(Output);
	if (!bMannyBuilt)
	{
		BuildMannyAxes(Output.Pose.GetBoneContainer());
	}
	SolveHand(Output, false);
	SolveHand(Output, true);
	ApplyMannyCurl(Output);
	ApplyMannyBulk(Output);
	return true;
}

// Two-bone solve of upperarm/lowerarm onto the hand target, keeping the clip's elbow side, then the hand's rotation.
void FLDSMannyAnimProxy::SolveHand(FPoseContext& Output, bool bRight) const
{
	const FLDSMannyHand& Target = Hands[bRight ? 1 : 0];
	if (Target.Weight <= 0.001f)
	{
		return;
	}
	FCompactPose& Pose = Output.Pose;
	const FBoneContainer& Bones = Pose.GetBoneContainer();
	const TCHAR* Side = bRight ? TEXT("r") : TEXT("l");
	const FCompactPoseBoneIndex Upper = FindBone(Bones, FString::Printf(TEXT("upperarm_%s"), Side));
	const FCompactPoseBoneIndex Fore = FindBone(Bones, FString::Printf(TEXT("lowerarm_%s"), Side));
	const FCompactPoseBoneIndex Hand = FindBone(Bones, FString::Printf(TEXT("hand_%s"), Side));
	if (!Upper.IsValid() || !Fore.IsValid() || !Hand.IsValid())
	{
		return;
	}

	const FTransform UpperC = CompOf(Pose, Upper);
	const FTransform ForeC = CompOf(Pose, Fore);
	const FTransform HandC = CompOf(Pose, Hand);
	const FVector R = UpperC.GetLocation(), J = ForeC.GetLocation(), E = HandC.GetLocation();
	// anchored: the target is the palm centre; the hand bone sits behind it along the clip's own hand orientation
	const FQuat KeptRotation = (Target.ExtraRotation * HandC.GetRotation()).GetNormalized();
	const FVector HandGoal = Target.bKeepRotation ? Target.Location - KeptRotation.RotateVector(Target.PalmLocal * HandC.GetScale3D()) : Target.Location;
	const FVector Goal = FMath::Lerp(E, HandGoal, Target.Weight);

	const float L1 = (J - R).Size(), L2 = (E - J).Size();
	FVector ToTarget = Goal - R;
	const float Dist = FMath::Clamp(static_cast<float>(ToTarget.Size()), FMath::Abs(L1 - L2) + 0.5f, L1 + L2 - 0.05f);
	ToTarget = ToTarget.GetSafeNormal();
	const float A = (L1 * L1 - L2 * L2 + Dist * Dist) / (2.f * Dist);
	const float H = FMath::Sqrt(FMath::Max(L1 * L1 - A * A, 0.f));
	// elbow side: the clip's own, pushed a little down and outward so a far target doesn't fold the elbow up
	FVector Pole = (J - R) - ToTarget * FVector::DotProduct(J - R, ToTarget);
	Pole = Pole.GetSafeNormal();
	const FVector NewJ = R + ToTarget * A + Pole * H;

	const FQuat UpperDelta = FQuat::FindBetweenNormals((J - R).GetSafeNormal(), (NewJ - R).GetSafeNormal());
	SetCompRotation(Pose, Upper, UpperDelta * UpperC.GetRotation());
	const FTransform ForeNow = CompOf(Pose, Fore);
	const FVector HandNow = CompOf(Pose, Hand).GetLocation();
	const FVector EndPoint = R + ToTarget * Dist;
	const FQuat ForeDelta = FQuat::FindBetweenNormals((HandNow - ForeNow.GetLocation()).GetSafeNormal(), (EndPoint - ForeNow.GetLocation()).GetSafeNormal());
	SetCompRotation(Pose, Fore, ForeDelta * ForeNow.GetRotation());
	SetCompRotation(Pose, Hand, Target.bKeepRotation ? KeptRotation : FQuat::Slerp(CompOf(Pose, Hand).GetRotation(), Target.Rotation, Target.Weight).GetNormalized());
}

void FLDSMannyAnimProxy::BuildMannyAxes(const FBoneContainer& Bones)
{
	bMannyBuilt = true;
	const FReferenceSkeleton& Ref = Bones.GetReferenceSkeleton();
	auto Index = [&Ref](const FString& Name) { return Ref.FindBoneIndex(FName(*Name)); };
	auto Comp = [&Ref](int32 Bone) { return FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Bone); };
	static const TCHAR* Names[4] = { TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky") };
	for (int32 Hand = 0; Hand < 2; ++Hand)
	{
		const TCHAR* Side = Hand == 0 ? TEXT("l") : TEXT("r");
		const int32 IndexK = Index(FString::Printf(TEXT("index_01_%s"), Side));
		const int32 PinkyK = Index(FString::Printf(TEXT("pinky_01_%s"), Side));
		const int32 MiddleK = Index(FString::Printf(TEXT("middle_01_%s"), Side));
		const int32 MiddleN = Index(FString::Printf(TEXT("middle_02_%s"), Side));
		if (IndexK == INDEX_NONE || PinkyK == INDEX_NONE || MiddleK == INDEX_NONE || MiddleN == INDEX_NONE)
		{
			continue;
		}
		const FVector Across = (Comp(IndexK).GetLocation() - Comp(PinkyK).GetLocation()).GetSafeNormal();
		const FVector Forward = (Comp(MiddleN).GetLocation() - Comp(MiddleK).GetLocation()).GetSafeNormal();
		const FVector Normal = FVector::CrossProduct(Across, Forward).GetSafeNormal();
		auto AxisFor = [&](int32 Bone, int32 Next, int32 Prev) -> FVector
		{
			const FTransform C = Comp(Bone);
			const FVector Dir = Next != INDEX_NONE ? (Comp(Next).GetLocation() - C.GetLocation()).GetSafeNormal()
				: (C.GetLocation() - Comp(Prev).GetLocation()).GetSafeNormal();
			return C.GetRotation().Inverse().RotateVector(FVector::CrossProduct(Normal, Dir).GetSafeNormal());
		};
		for (int32 F = 0; F < 4; ++F)
		{
			int32 Chain[3];
			for (int32 J = 0; J < 3; ++J)
			{
				Chain[J] = Index(FString::Printf(TEXT("%s_0%d_%s"), Names[F], J + 1, Side));
			}
			for (int32 J = 0; J < 3; ++J)
			{
				Fingers[Hand][F][J].MeshIndex = Chain[J];
				if (Chain[J] != INDEX_NONE)
				{
					Fingers[Hand][F][J].CurlAxis = AxisFor(Chain[J], J < 2 ? Chain[J + 1] : INDEX_NONE, J > 0 ? Chain[J - 1] : INDEX_NONE);
				}
			}
		}
		int32 T[3];
		for (int32 J = 0; J < 3; ++J)
		{
			T[J] = Index(FString::Printf(TEXT("thumb_0%d_%s"), J + 1, Side));
		}
		for (int32 J = 0; J < 3; ++J)
		{
			Thumbs[Hand][J].MeshIndex = T[J];
			if (T[J] != INDEX_NONE)
			{
				Thumbs[Hand][J].CurlAxis = AxisFor(T[J], J < 2 ? T[J + 1] : INDEX_NONE, J > 0 ? T[J - 1] : INDEX_NONE);
			}
		}
	}
}

// Extra curl over Epic's finger pose: a per-hand "squeeze" for guns whose grip is thicker or thinner than Epic's prop.
void FLDSMannyAnimProxy::ApplyMannyCurl(FPoseContext& Output) const
{
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	for (int32 Hand = 0; Hand < 2; ++Hand)
	{
		const float Curl = Hands[Hand].Curl;
		if (FMath::IsNearlyZero(Curl) && (Hand == 1 || (FMath::IsNearlyZero(ThumbCurlAdd) && ThumbBaseL.IsNearlyZero())))
		{
			continue;
		}
		const float Direction = Hand == 0 ? -1.f : 1.f;   // + curls toward the palm (tested on the left hand; the right mannequin hand is the left one mirrored)
		auto Bend = [&](const FFingerAxis& Axis, float Degrees)
		{
			if (Axis.MeshIndex == INDEX_NONE)
			{
				return;
			}
			const FCompactPoseBoneIndex Compact = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Axis.MeshIndex));
			FTransform& Bone = Output.Pose[Compact];
			Bone.SetRotation((Bone.GetRotation() * FQuat(Axis.CurlAxis, FMath::DegreesToRadians(Degrees * Direction))).GetNormalized());
		};
		for (int32 F = 0; F < 4; ++F)
		{
			Bend(Fingers[Hand][F][0], Curl * 0.8f);
			Bend(Fingers[Hand][F][1], Curl);
			Bend(Fingers[Hand][F][2], Curl * 0.6f);
		}
		if (Hand == 0 && !ThumbBaseL.IsNearlyZero() && Thumbs[0][0].MeshIndex != INDEX_NONE)
		{
			FTransform& Base = Output.Pose[Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Thumbs[0][0].MeshIndex))];
			Base.SetRotation((Base.GetRotation() * ThumbBaseL.Quaternion()).GetNormalized());
		}
		Bend(Thumbs[Hand][1], Curl * 0.5f + ThumbCurlAdd);
		Bend(Thumbs[Hand][2], Curl * 0.4f + ThumbCurlAdd);
	}
}

void FLDSMannyAnimProxy::ApplyMannyBulk(FPoseContext& Output) const
{
	if (FMath::IsNearlyEqual(MannyArmBulk, 1.f) && FMath::IsNearlyEqual(MannyHandBulk, 1.f))
	{
		return;
	}
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	for (const TCHAR* Side : { TEXT("l"), TEXT("r") })
	{
		const FCompactPoseBoneIndex Upper = FindBone(Bones, FString::Printf(TEXT("upperarm_%s"), Side));
		const FCompactPoseBoneIndex Fore = FindBone(Bones, FString::Printf(TEXT("lowerarm_%s"), Side));
		const FCompactPoseBoneIndex Hand = FindBone(Bones, FString::Printf(TEXT("hand_%s"), Side));
		if (!Upper.IsValid() || !Fore.IsValid() || !Hand.IsValid())
		{
			continue;
		}
		// thickness only: the axis the arm runs along (where the child sits) keeps its length; the hand takes the bulk back off
		const FVector T = Bones.GetRefPoseTransform(Fore).GetTranslation().GetAbs();
		const int32 Axis = T.X >= T.Y && T.X >= T.Z ? 0 : (T.Y >= T.Z ? 1 : 2);
		FVector Scale(MannyArmBulk);
		Scale[Axis] = 1.f;
		Output.Pose[Upper].SetScale3D(Output.Pose[Upper].GetScale3D() * Scale);
		Output.Pose[Hand].SetScale3D(Output.Pose[Hand].GetScale3D() * FVector(MannyHandBulk) / Scale);
	}
}
