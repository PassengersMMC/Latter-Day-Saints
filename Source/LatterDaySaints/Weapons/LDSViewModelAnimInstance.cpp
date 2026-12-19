#include "Weapons/LDSViewModelAnimInstance.h"

#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"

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
	ApplyArmBulk(Output);
	ApplyThumb(Output);
	return true;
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
