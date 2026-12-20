#include "Player/LDSBodyAnimInstance.h"

#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "ReferenceSkeleton.h"

namespace
{
	TAutoConsoleVariable<float> CVarWalkRef(TEXT("lds.body.WalkRef"), 150.f, TEXT("Speed (cm/s) at which the body's walk clips play at 1x."));
	TAutoConsoleVariable<float> CVarJogRef(TEXT("lds.body.JogRef"), 380.f, TEXT("Speed (cm/s) at which the body's jog clips play at 1x."));
	TAutoConsoleVariable<float> CVarJogFrom(TEXT("lds.body.JogFrom"), 300.f, TEXT("Speed where the body starts blending from walk to jog (full jog 100 cm/s above)."));
	TAutoConsoleVariable<float> CVarAimRange(TEXT("lds.body.AimRange"), 60.f, TEXT("Pitch (degrees) where the aim offset reaches its up and down poses."));
	TAutoConsoleVariable<float> CVarCrouchDrop(TEXT("lds.body.CrouchDrop"), 38.f, TEXT("How far (cm) the pelvis drops in a crouch; the legs fold with IK."));

	const TCHAR* const Dirs[8] = { TEXT("Fwd"), TEXT("Fwd_Right"), TEXT("Right"), TEXT("Bwd_Right"), TEXT("Bwd"), TEXT("Bwd_Left"), TEXT("Left"), TEXT("Fwd_Left") };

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

	FCompactPoseBoneIndex FindBone(const FBoneContainer& Bones, const TCHAR* Name)
	{
		const int32 Index = Bones.GetPoseBoneIndexForBoneName(FName(Name));
		return Index == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
	}

	UAnimSequence* LoadSeq(const FString& Folder, const FString& Name)
	{
		return LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/Characters/Mannequins/Anims/%s/%s.%s"), *Folder, *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
}

// ------------------------------------------------------------------------------------------ instance

void ULDSBodyAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	LoadClips();
}

void ULDSBodyAnimInstance::SetPistol(bool bInPistol)
{
	bPistol = bInPistol;
}

void ULDSBodyAnimInstance::LoadClips()
{
	bLoaded = true;
	bLoadedPistol = bPistol;
	const FString Set = bPistol ? TEXT("Pistol") : TEXT("Rifle");
	const FString Pre = bPistol ? TEXT("MF_Pistol_") : TEXT("MF_Rifle_");
	Walk.Reset();
	Jog.Reset();
	for (const TCHAR* Dir : Dirs)
	{
		Walk.Add(LoadSeq(Set + TEXT("/Walk"), Pre + TEXT("Walk_") + Dir));
		Jog.Add(LoadSeq(Set + TEXT("/Jog"), Pre + TEXT("Jog_") + Dir));
	}
	Idle = LoadSeq(Set, Pre + TEXT("Idle_ADS"));
	if (bPistol)
	{
		AoC = LoadSeq(TEXT("Pistol/Aim"), TEXT("MF_Pistol_Idle_ADS1"));
		AoU = LoadSeq(TEXT("Pistol/Aim"), TEXT("MF_Pistol_Idle_ADS_AO_CU"));
		AoD = LoadSeq(TEXT("Pistol/Aim"), TEXT("MF_Pistol_Idle_ADS_AO_CD"));
	}
	else
	{
		AoC = LoadSeq(TEXT("Rifle/AIM"), TEXT("MM_Rifle_Idle_ADS_AO_CC"));
		AoU = LoadSeq(TEXT("Rifle/AIM"), TEXT("MM_Rifle_Idle_ADS_AO_CU"));
		AoD = LoadSeq(TEXT("Rifle/AIM"), TEXT("MM_Rifle_Idle_ADS_AO_CD"));
	}
}

void ULDSBodyAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	const ACharacter* Character = Cast<ACharacter>(GetOwningActor());
	if (!Character)
	{
		return;
	}
	const FVector Velocity = Character->GetVelocity();
	const FVector Flat(Velocity.X, Velocity.Y, 0.f);
	Speed = Flat.Size();
	if (Speed > 5.f)
	{
		// the mesh faces the pawn's yaw (replicated), the velocity gives the strafe direction
		const float MoveYaw = Flat.Rotation().Yaw;
		Direction = FRotator::NormalizeAxis(MoveYaw - Character->GetActorRotation().Yaw);
	}
	// the aim pitch is replicated to everyone (RemoteViewPitch); locally it is the control rotation
	AimPitch = FRotator::NormalizeAxis(Character->GetBaseAimRotation().Pitch);
	bCrouched = Character->bIsCrouched;
	const UCharacterMovementComponent* Move = Character->GetCharacterMovement();
	bInAir = Move && Move->IsFalling();
}

void ULDSBodyAnimInstance::BuildSamples(float DeltaSeconds, TArray<FLDSBodySample>& Out, const UAnimSequence*& C, const UAnimSequence*& U, const UAnimSequence*& D, float& Aim, float& Crouch)
{
	if (!bLoaded || bLoadedPistol != bPistol)
	{
		LoadClips();
	}
	Out.Reset();

	SmoothDir = Speed > 5.f ? FMath::RInterpTo(FRotator(0.f, SmoothDir, 0.f), FRotator(0.f, Direction, 0.f), DeltaSeconds, 14.f).Yaw : SmoothDir;
	SmoothMove = FMath::FInterpTo(SmoothMove, Speed, DeltaSeconds, 12.f);
	SmoothAim = FMath::FInterpTo(SmoothAim, AimPitch, DeltaSeconds, 18.f);
	SmoothCrouch = FMath::FInterpConstantTo(SmoothCrouch, bCrouched ? 1.f : 0.f, DeltaSeconds, 5.f);

	const float WalkRef = FMath::Max(CVarWalkRef.GetValueOnGameThread(), 1.f);
	const float JogRef = FMath::Max(CVarJogRef.GetValueOnGameThread(), 1.f);
	const float JogFrom = CVarJogFrom.GetValueOnGameThread();
	const float Move = FMath::Clamp((SmoothMove - 8.f) / 50.f, 0.f, 1.f);
	const float JogMix = FMath::Clamp((SmoothMove - JogFrom) / 100.f, 0.f, 1.f);
	const float IdleW = 1.f - Move, WalkW = Move * (1.f - JogMix), JogW = Move * JogMix;

	IdleTime += DeltaSeconds;
	const float Rate = JogMix > 0.5f ? SmoothMove / JogRef : SmoothMove / WalkRef;
	const UAnimSequence* Lead = Walk.IsValidIndex(0) && Walk[0] ? Walk[0].Get() : nullptr;
	if (Lead && Move > 0.01f)
	{
		Phase = FMath::Fmod(Phase + DeltaSeconds * FMath::Clamp(Rate, 0.4f, 1.8f) / FMath::Max(Lead->GetPlayLength(), 0.1f), 1.f);
	}

	if (IdleW > 0.001f && Idle)
	{
		Out.Add({ Idle, FMath::Fmod(IdleTime, FMath::Max(Idle->GetPlayLength(), 0.05f)), IdleW });
	}
	const float Wrapped = FMath::Fmod(SmoothDir + 360.f, 360.f) / 45.f;
	const int32 I0 = FMath::FloorToInt(Wrapped) % 8, I1 = (I0 + 1) % 8;
	const float Frac = Wrapped - FMath::FloorToFloat(Wrapped);
	auto AddGait = [&](const TArray<TObjectPtr<UAnimSequence>>& Clips, float Weight)
	{
		if (Weight <= 0.001f)
		{
			return;
		}
		for (int32 k = 0; k < 2; ++k)
		{
			const int32 Index = k == 0 ? I0 : I1;
			const float W = Weight * (k == 0 ? 1.f - Frac : Frac);
			if (W > 0.001f && Clips.IsValidIndex(Index) && Clips[Index])
			{
				Out.Add({ Clips[Index], Phase * Clips[Index]->GetPlayLength(), W });
			}
		}
	};
	AddGait(Walk, WalkW);
	AddGait(Jog, JogW);

	C = AoC;
	U = AoU;
	D = AoD;
	Aim = FMath::Clamp(SmoothAim / FMath::Max(CVarAimRange.GetValueOnGameThread(), 1.f), -1.f, 1.f);
	Crouch = SmoothCrouch;
}

FAnimInstanceProxy* ULDSBodyAnimInstance::CreateAnimInstanceProxy()
{
	return new FLDSBodyAnimProxy(this);
}

void ULDSBodyAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete static_cast<FLDSBodyAnimProxy*>(InProxy);
}

// ------------------------------------------------------------------------------------------ proxy

void FLDSBodyAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	if (ULDSBodyAnimInstance* Instance = Cast<ULDSBodyAnimInstance>(InAnimInstance))
	{
		Instance->BuildSamples(DeltaSeconds, Samples, AimCenter, AimUp, AimDown, AimAlpha, CrouchAlpha);
	}
}

bool FLDSBodyAnimProxy::Evaluate(FPoseContext& Output)
{
	// 1) locomotion: a running normalised sum of the clips
	float Total = 0.f;
	for (const FLDSBodySample& Sample : Samples)
	{
		const FAnimExtractContext Extract(static_cast<double>(Sample.Time), false, {}, true);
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

	FCompactPose& Pose = Output.Pose;
	const FBoneContainer& Bones = Pose.GetBoneContainer();

	// the locomotion clips carry root motion: keep the body on its capsule
	{
		const FCompactPoseBoneIndex Root = FindBone(Bones, TEXT("root"));
		if (Root.IsValid())
		{
			Pose[Root].SetIdentity();
		}
	}

	// 2) aim offset: Epic's up or down pose is a mesh-space additive on the aimed idle
	if (FMath::Abs(AimAlpha) > 0.01f)
	{
		const UAnimSequence* Target = AimAlpha > 0.f ? AimUp : AimDown;
		if (Target)
		{
			FPoseContext Additive(this);
			{
				FAnimationPoseData B(Additive);
				Target->GetAnimationPose(B, FAnimExtractContext(0.0, false, {}, false));
			}
			FAnimationRuntime::ConvertPoseToMeshRotation(Pose);
			{
				FAnimationPoseData Base(Output);
				const FAnimationPoseData Add(Additive);
				FAnimationRuntime::AccumulateAdditivePose(Base, Add, FMath::Abs(AimAlpha), AAT_RotationOffsetMeshSpace);
			}
			FAnimationRuntime::ConvertMeshRotationPoseToLocalSpace(Pose);
		}
	}

	// 3) crouch: drop the pelvis and fold both legs with two-bone IK so the feet stay on the floor
	if (CrouchAlpha > 0.01f)
	{
		const FCompactPoseBoneIndex Pelvis = FindBone(Bones, TEXT("pelvis"));
		if (Pelvis.IsValid())
		{
			struct FLeg { FCompactPoseBoneIndex Thigh, Calf, Foot; FVector Target; FVector Knee; FQuat FootRot; };
			FLeg Legs[2];
			bool bOk = true;
			const TCHAR* Sides[2] = { TEXT("l"), TEXT("r") };
			for (int32 i = 0; i < 2; ++i)
			{
				Legs[i].Thigh = FindBone(Bones, *FString::Printf(TEXT("thigh_%s"), Sides[i]));
				Legs[i].Calf = FindBone(Bones, *FString::Printf(TEXT("calf_%s"), Sides[i]));
				Legs[i].Foot = FindBone(Bones, *FString::Printf(TEXT("foot_%s"), Sides[i]));
				bOk &= Legs[i].Thigh.IsValid() && Legs[i].Calf.IsValid() && Legs[i].Foot.IsValid();
			}
			if (bOk)
			{
				for (FLeg& Leg : Legs)
				{
					const FTransform Foot = CompOf(Pose, Leg.Foot);
					Leg.Target = Foot.GetLocation();
					Leg.FootRot = Foot.GetRotation();
					Leg.Knee = CompOf(Pose, Leg.Calf).GetLocation();
				}
				const FCompactPoseBoneIndex PelvisParent = Pose.GetParentBoneIndex(Pelvis);
				const FTransform ParentComp = PelvisParent.IsValid() ? CompOf(Pose, PelvisParent) : FTransform::Identity;
				const FTransform PelvisComp = CompOf(Pose, Pelvis);
				const float Drop = CVarCrouchDrop.GetValueOnGameThread() * CrouchAlpha;
				const FVector NewLoc = PelvisComp.GetLocation() - FVector(0.f, 0.f, Drop);
				Pose[Pelvis].SetTranslation(ParentComp.InverseTransformPosition(NewLoc));

				for (FLeg& Leg : Legs)
				{
					const FTransform Thigh = CompOf(Pose, Leg.Thigh), Calf = CompOf(Pose, Leg.Calf), Foot = CompOf(Pose, Leg.Foot);
					const FVector T = Thigh.GetLocation();
					const float A = static_cast<float>((Calf.GetLocation() - T).Size());
					const float B = static_cast<float>((Foot.GetLocation() - Calf.GetLocation()).Size());
					FVector ToTarget = Leg.Target - T;
					const float Dist = FMath::Clamp(static_cast<float>(ToTarget.Size()), FMath::Abs(A - B) + 0.5f, A + B - 0.1f);
					const FVector Along = ToTarget.GetSafeNormal();
					const float X = (Dist * Dist + A * A - B * B) / (2.f * Dist);
					const float H = FMath::Sqrt(FMath::Max(A * A - X * X, 0.f));
					FVector Pole = (Leg.Knee - T);
					Pole -= Along * FVector::DotProduct(Pole, Along);
					Pole = Pole.GetSafeNormal();
					if (Pole.IsNearlyZero())
					{
						Pole = FVector::CrossProduct(Along, FVector::RightVector).GetSafeNormal();
					}
					const FVector NewKnee = T + Along * X + Pole * H;

					// thigh: swing so the calf's origin lands on the new knee
					const FQuat ThighSwing = FQuat::FindBetweenNormals((Calf.GetLocation() - T).GetSafeNormal(), (NewKnee - T).GetSafeNormal());
					SetCompRotation(Pose, Leg.Thigh, ThighSwing * Thigh.GetRotation());
					// calf: swing so the foot reaches the target
					const FTransform Calf2 = CompOf(Pose, Leg.Calf), Foot2 = CompOf(Pose, Leg.Foot);
					const FVector FootDir = (Foot2.GetLocation() - Calf2.GetLocation()).GetSafeNormal();
					const FVector WantDir = (T + Along * Dist - Calf2.GetLocation()).GetSafeNormal();
					const FQuat CalfSwing = FQuat::FindBetweenNormals(FootDir, WantDir);
					SetCompRotation(Pose, Leg.Calf, CalfSwing * Calf2.GetRotation());
					SetCompRotation(Pose, Leg.Foot, Leg.FootRot);
				}
			}
		}
	}
	return true;
}
