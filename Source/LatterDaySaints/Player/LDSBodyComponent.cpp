#include "Player/LDSBodyComponent.h"

#include "Animation/AnimInstance.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Character.h"
#include "GameFramework/SpringArmComponent.h"
#include "HAL/IConsoleManager.h"
#include "Player/LDSBodyAnimInstance.h"
#include "ReferenceSkeleton.h"
#include "AnimationRuntime.h"
#include "Weapons/LDSWeaponComponent.h"
#include "Weapons/LDSWeaponTypes.h"

namespace
{
	TAutoConsoleVariable<int32> CVarBody(TEXT("lds.body"), 1, TEXT("1 = the player has a full Manny body that others see; 0 = none."));
	TAutoConsoleVariable<FString> CVarGunPos(TEXT("lds.body.GunPos"), TEXT("0 0 0"), TEXT("Held gun, extra offset from the right hand grip (cm, in the grip's frame)."));
	TAutoConsoleVariable<FString> CVarGunRot(TEXT("lds.body.GunRot"), TEXT("0 90 0"), TEXT("Held gun, extra rotation from the right hand grip (pitch yaw roll, degrees)."));
	TAutoConsoleVariable<FString> CVarGunBone(TEXT("lds.body.GunSocket"), TEXT("HandGrip_R"), TEXT("Socket or bone on Manny that holds the gun."));

	TAutoConsoleVariable<float> CVarCamYaw(TEXT("lds.body.CamYaw"), 0.f, TEXT("Debug third-person camera: swing around the player by this many degrees (180 = from the front)."));
	TAutoConsoleVariable<float> CVarCamPitch(TEXT("lds.body.CamPitch"), 0.f, TEXT("Debug third-person camera: tilt added to the view pitch (negative looks down on the player)."));
	TAutoConsoleVariable<float> CVarCamUp(TEXT("lds.body.CamUp"), 20.f, TEXT("Debug third-person camera: height (cm) of the point it orbits above the capsule centre."));
	TAutoConsoleVariable<float> CVarCamSide(TEXT("lds.body.CamSide"), 0.f, TEXT("Debug third-person camera: sideways shoulder offset (cm)."));

	FVector ParseVec(const FString& S)
	{
		TArray<FString> P;
		S.ParseIntoArrayWS(P);
		return P.Num() >= 3 ? FVector(FCString::Atof(*P[0]), FCString::Atof(*P[1]), FCString::Atof(*P[2])) : FVector::ZeroVector;
	}
}

ULDSBodyComponent::ULDSBodyComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void ULDSBodyComponent::BeginPlay()
{
	Super::BeginPlay();
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (!Character || GetNetMode() == NM_DedicatedServer || CVarBody.GetValueOnGameThread() == 0)
	{
		return;
	}
	Body = Character->GetMesh();
	Weapons = Character->FindComponentByClass<ULDSWeaponComponent>();
	if (USkeletalMesh* Manny = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple")))
	{
		Body->SetSkeletalMeshAsset(Manny);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("LDSBody: Manny mesh missing"));
		return;
	}
	Body->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	Body->SetAnimInstanceClass(ULDSBodyAnimInstance::StaticClass());
	Body->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), FRotator(0.f, -90.f, 0.f));
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetGenerateOverlapEvents(false);
	Body->bReceivesDecals = false;
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;

	Gun = NewObject<USkeletalMeshComponent>(Character, TEXT("BodyGun"));
	Gun->SetupAttachment(Body, FName(*CVarGunBone.GetValueOnGameThread()));
	Gun->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Gun->SetGenerateOverlapEvents(false);
	Gun->SetCastShadow(true);
	Gun->bReceivesDecals = false;
	Gun->RegisterComponent();

	Arm = NewObject<USpringArmComponent>(Character, TEXT("ThirdPersonArm"));
	Arm->SetupAttachment(Character->GetCapsuleComponent());
	Arm->SetRelativeLocation(FVector(0.f, 0.f, 20.f));
	Arm->TargetArmLength = 260.f;
	Arm->SocketOffset = FVector::ZeroVector;
	Arm->bUsePawnControlRotation = false;   // turned by hand in TickComponent so the debug camera can swing around
	Arm->bInheritYaw = true;
	Arm->bDoCollisionTest = true;
	Arm->RegisterComponent();
	Camera = NewObject<UCameraComponent>(Character, TEXT("ThirdPersonCamera"));
	Camera->SetupAttachment(Arm);
	Camera->SetFieldOfView(80.f);
	Camera->RegisterComponent();
	Camera->SetActive(false);

	bSetup = true;
	ApplyOwnerVisibility();
}

void ULDSBodyComponent::ApplyOwnerVisibility()
{
	if (!bSetup)
	{
		return;
	}
	// the local player never sees their own body, except through the debug camera
	Body->SetOwnerNoSee(!bThirdPerson);
	Gun->SetOwnerNoSee(!bThirdPerson);

	// in the debug camera the first-person arms and gun (OnlyOwnerSee) are hidden from everyone, including the owner
	if (AActor* Owner = GetOwner())
	{
		TInlineComponentArray<UPrimitiveComponent*> Prims;
		Owner->GetComponents(Prims);
		for (UPrimitiveComponent* Prim : Prims)
		{
			if (Prim == Body || Prim == Gun || !Prim->bOnlyOwnerSee)
			{
				continue;
			}
			Prim->SetOwnerNoSee(bThirdPerson);
		}
	}
}

void ULDSBodyComponent::SetThirdPerson(bool bOn, float Distance)
{
	if (!bSetup)
	{
		return;
	}
	bThirdPerson = bOn;
	Arm->TargetArmLength = Distance;
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (UCameraComponent* First = Character ? Character->FindComponentByTag<UCameraComponent>(TEXT("FirstPerson")) : nullptr)
	{
		First->SetActive(!bOn);
	}
	else if (Character)
	{
		TInlineComponentArray<UCameraComponent*> Cameras;
		Character->GetComponents(Cameras);
		for (UCameraComponent* C : Cameras)
		{
			if (C != Camera)
			{
				C->SetActive(!bOn);
			}
		}
	}
	Camera->SetActive(bOn);
	ApplyOwnerVisibility();
}

void ULDSBodyComponent::EquipGun(const FLDSWeaponRow& Row)
{
	CurrentViewModel = Row.ViewModel;
	if (Row.ViewModel.IsNone())
	{
		Gun->SetSkeletalMeshAsset(nullptr);
		return;
	}
	const FString VM = Row.ViewModel.ToString();
	const FString Path = FString::Printf(TEXT("/Game/Imported/BrowserGame/Viewmodels/%s/%s/SkeletalMeshes/%s.%s"), *VM, *VM, *Row.ViewModelMesh.ToString(), *Row.ViewModelMesh.ToString());
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	Gun->SetSkeletalMeshAsset(Mesh);
	if (!Mesh)
	{
		UE_LOG(LogTemp, Warning, TEXT("LDSBody: no gun mesh at %s"), *Path);
		return;
	}
	// Put the gun's own axes (X muzzle, Z up) on the grip socket's, with the receiver (the "weapon" bone) at the grip
	FQuat GunQ = FQuat::Identity;
	FVector WeaponPos = FVector::ZeroVector;
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	const int32 WeaponBone = Ref.FindBoneIndex(TEXT("weapon")), MuzzleBone = Ref.FindBoneIndex(TEXT("muzzle"));
	if (WeaponBone != INDEX_NONE && MuzzleBone != INDEX_NONE)
	{
		WeaponPos = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, WeaponBone).GetLocation();
		const FVector Fwd = (FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, MuzzleBone).GetLocation() - WeaponPos).GetSafeNormal();
		GunQ = FRotationMatrix::MakeFromXZ(Fwd, FVector::UpVector).ToQuat();
	}
	if (Row.IsMelee())
	{
		WeaponPos = FVector::ZeroVector;   // the blades' weapon bone is far from the hilt: hold them by the mesh origin
	}
	const FQuat Extra = FRotator(ParseVec(CVarGunRot.GetValueOnGameThread()).X, ParseVec(CVarGunRot.GetValueOnGameThread()).Y, ParseVec(CVarGunRot.GetValueOnGameThread()).Z).Quaternion();
	const FQuat R = Extra * GunQ.Inverse();
	UE_LOG(LogTemp, Log, TEXT("LDSBody: %s weapon bone %s, forward %s, mesh bounds %s"), *Row.ViewModel.ToString(), *WeaponPos.ToString(), *(GunQ.GetForwardVector()).ToString(), *Mesh->GetBounds().BoxExtent.ToString());
	Gun->SetRelativeLocationAndRotation(R.RotateVector(-WeaponPos) + ParseVec(CVarGunPos.GetValueOnGameThread()), R);
}

void ULDSBodyComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bSetup)
	{
		return;
	}
	if (Weapons)
	{
		const FLDSWeaponRow& Row = Weapons->GetCurrentRow();
		const bool bPistol = Row.GripFamily == TEXT("pistol") || Row.IsMelee();   // one-handed holds
		if (ULDSBodyAnimInstance* Anim = Cast<ULDSBodyAnimInstance>(Body->GetAnimInstance()))
		{
			Anim->SetPistol(bPistol);
		}
		const FString Tuning = CVarGunPos.GetValueOnGameThread() + CVarGunRot.GetValueOnGameThread();
		if (Row.ViewModel != CurrentViewModel || Tuning != GunTuning)
		{
			GunTuning = Tuning;
			EquipGun(Row);
		}
	}
	if (bThirdPerson)
	{
		Arm->SocketOffset.Y = CVarCamSide.GetValueOnGameThread();
		Arm->SetRelativeLocation(FVector(0.f, 0.f, CVarCamUp.GetValueOnGameThread()));
		if (const APawn* Pawn = Cast<APawn>(GetOwner()))
		{
			FRotator View = Pawn->GetControlRotation();
			View.Yaw += CVarCamYaw.GetValueOnGameThread();
			View.Pitch += CVarCamPitch.GetValueOnGameThread();
			Arm->SetWorldRotation(View);
		}
		ApplyOwnerVisibility();   // the first-person meshes are created and swapped lazily
	}
}
