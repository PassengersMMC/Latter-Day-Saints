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
	return true;
}
