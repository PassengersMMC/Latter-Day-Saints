#include "Weapons/LDSViewModelComponent.h"

#include "Animation/AnimSequence.h"
#include "Camera/CameraComponent.h"
#include "HAL/IConsoleManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Player/LDSCharacter.h"
#include "Player/LDSScopeHUD.h"
#include "Weapons/LDSViewModelAnimInstance.h"
#include "Weapons/LDSWeaponComponent.h"

namespace
{
	// View model framing. Console variables so they can be tuned live; the defaults are the tuned values.
	TAutoConsoleVariable<float> CVarHipX(TEXT("lds.vm.HipX"), 0.f, TEXT("Added to the weapon's VmHipX: view model hip offset forward (cm, camera space). Blends to 0 when aiming."));
	TAutoConsoleVariable<float> CVarHipY(TEXT("lds.vm.HipY"), 0.f, TEXT("Added to the weapon's VmHipY: view model hip offset right (cm)."));
	TAutoConsoleVariable<float> CVarHipZ(TEXT("lds.vm.HipZ"), 0.f, TEXT("Added to the weapon's VmHipZ: view model hip offset up (cm)."));
	TAutoConsoleVariable<float> CVarHipPitch(TEXT("lds.vm.HipPitch"), 0.f, TEXT("Added to the weapon's VmHipPitch: view model hip pitch (deg)."));
	TAutoConsoleVariable<float> CVarHipYaw(TEXT("lds.vm.HipYaw"), 0.f, TEXT("Added to the weapon's VmHipYaw: view model hip yaw (deg, + turns the muzzle right)."));
	TAutoConsoleVariable<float> CVarHipRoll(TEXT("lds.vm.HipRoll"), 0.f, TEXT("Added to the weapon's VmHipRoll: view model hip roll (deg)."));
	TAutoConsoleVariable<float> CVarHipScale(TEXT("lds.vm.HipScale"), 1.f, TEXT("Multiplies the weapon's VmHipScale: view model size at the hip (1 = as authored)."));
	TAutoConsoleVariable<float> CVarAdsX(TEXT("lds.vm.AdsX"), 0.f, TEXT("Added to the weapon's VmAdsX: view model push forward along the aim axis while aiming (cm)."));
	TAutoConsoleVariable<float> CVarThumbScale(TEXT("lds.vm.ThumbScale"), 0.8f, TEXT("Size of the thumbs (1 = as authored; they are long)."));
	TAutoConsoleVariable<float> CVarThumbX(TEXT("lds.vm.ThumbRotX"), 30.f, TEXT("Curl added to every thumb bone: local roll (deg)."));
	TAutoConsoleVariable<float> CVarThumbY(TEXT("lds.vm.ThumbRotY"), 0.f, TEXT("Curl added to every thumb bone: local pitch (deg)."));
	TAutoConsoleVariable<float> CVarThumbZ(TEXT("lds.vm.ThumbRotZ"), 0.f, TEXT("Curl added to every thumb bone: local yaw (deg)."));
	TAutoConsoleVariable<float> CVarArmBulk(TEXT("lds.vm.ArmBulk"), 1.2f, TEXT("Upper arm and forearm thickness (1 = as authored)."));
	TAutoConsoleVariable<float> CVarHandBulk(TEXT("lds.vm.HandBulk"), 1.05f, TEXT("Hand size (1 = as authored)."));
	TAutoConsoleVariable<float> CVarFov(TEXT("lds.vm.Fov"), 100.f, TEXT("Horizontal field of view the view model is drawn with (deg)."));
	constexpr float AdsBlendTime = 0.139f;   // the browser game's ads crossfade

	// Every clip name the Blender view models use (docs/agents/vmbrief.md in the browser game).
	const FName ClipNames[] = {
		TEXT("idle"), TEXT("walk"), TEXT("sprint"), TEXT("ads"), TEXT("fire"), TEXT("fire_ads"), TEXT("fire_last"),
		TEXT("reload"), TEXT("reload_empty"), TEXT("draw"), TEXT("holster"), TEXT("inspect"), TEXT("cycle"),
		TEXT("cycle_ads"), TEXT("spin"), TEXT("slash_a"), TEXT("slash_b"), TEXT("stab"),
	};

	USkeletalMeshComponent* MakeMesh(USceneComponent* Parent, const TCHAR* Name)
	{
		USkeletalMeshComponent* Mesh = NewObject<USkeletalMeshComponent>(Parent->GetOwner(), Name);
		Mesh->SetupAttachment(Parent);
		Mesh->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
		Mesh->SetOnlyOwnerSee(true);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCastShadow(false);   // as in the browser game; 5.9's first-person self-shadow still shades it
		Mesh->bReceivesDecals = false;
		Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Mesh->RegisterComponent();
		return Mesh;
	}
}

ULDSViewModelComponent::ULDSViewModelComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	// The rigs look down -Y with the camera bone at their origin: turn them to look down the camera's +X.
	SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
}

void ULDSViewModelComponent::BeginPlay()
{
	Super::BeginPlay();
	Weapons = GetOwner()->FindComponentByClass<ULDSWeaponComponent>();
	if (Weapons)
	{
		Weapons->OnFired.AddDynamic(this, &ULDSViewModelComponent::HandleFired);
		Weapons->OnReloadStarted.AddDynamic(this, &ULDSViewModelComponent::HandleReloadStarted);
	}
}

ULDSViewModelAnimInstance* ULDSViewModelComponent::GetAnim() const
{
	return GunMesh ? Cast<ULDSViewModelAnimInstance>(GunMesh->GetAnimInstance()) : nullptr;
}

void ULDSViewModelComponent::EnsureMeshes()
{
	if (!GunMesh)
	{
		GunMesh = MakeMesh(this, TEXT("ViewModelGun"));
		ArmsMesh = MakeMesh(this, TEXT("ViewModelArms"));
		ArmsMesh->SetLeaderPoseComponent(GunMesh);
	}
}

UAnimSequence* ULDSViewModelComponent::Clip(FName Name) const
{
	const TObjectPtr<UAnimSequence>* Found = Clips.Find(Name);
	return Found ? Found->Get() : nullptr;
}

void ULDSViewModelComponent::Equip(const FLDSWeaponRow& Row)
{
	CurrentViewModel = Row.ViewModel;
	Clips.Reset();
	CycleAt = 0.0;
	SwingCount = 0;
	if (Row.ViewModel.IsNone())
	{
		GunMesh->SetSkeletalMeshAsset(nullptr);
		ArmsMesh->SetSkeletalMeshAsset(nullptr);
		return;
	}

	const FString VM = Row.ViewModel.ToString();
	const FString Dir = FString::Printf(TEXT("%s/%s/%s/SkeletalMeshes"), *ViewModelRoot, *VM, *VM);
	auto Load = [&Dir](const FString& Asset, UClass* Class) -> UObject*
	{
		return StaticLoadObject(Class, nullptr, *FString::Printf(TEXT("%s/%s.%s"), *Dir, *Asset, *Asset), nullptr, LOAD_NoWarn | LOAD_Quiet);
	};

	USkeletalMesh* Gun = Cast<USkeletalMesh>(Load(Row.ViewModelMesh.ToString(), USkeletalMesh::StaticClass()));
	USkeletalMesh* Arms = Cast<USkeletalMesh>(Load(TEXT("arms"), USkeletalMesh::StaticClass()));
	if (!Gun)
	{
		UE_LOG(LogTemp, Warning, TEXT("LDSViewModel: no gun mesh %s in %s"), *Row.ViewModelMesh.ToString(), *Dir);
	}
	for (const FName& Name : ClipNames)
	{
		if (UAnimSequence* Sequence = Cast<UAnimSequence>(Load(VM + Name.ToString(), UAnimSequence::StaticClass())))
		{
			Clips.Add(Name, Sequence);
		}
	}

	UE_LOG(LogTemp, Log, TEXT("LDSViewModel: %s -> gun %s, arms %s, %d clips"), *Row.ViewModel.ToString(),
		*GetNameSafe(Gun), *GetNameSafe(Arms), Clips.Num());
	GunMesh->SetSkeletalMeshAsset(Gun);
	ArmsMesh->SetSkeletalMeshAsset(Arms);
	GunMesh->SetAnimInstanceClass(ULDSViewModelAnimInstance::StaticClass());
	ArmsMesh->SetLeaderPoseComponent(GunMesh, true);
	if (ULDSViewModelAnimInstance* Anim = GetAnim())
	{
		Anim->ResetLayers();
		Anim->PlayBase(Clip(TEXT("idle")));
	}
}

void ULDSViewModelComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Weapons || !Pawn || !Pawn->IsLocallyControlled())
	{
		if (GunMesh)
		{
			GunMesh->SetVisibility(false, true);
		}
		return;
	}
	EnsureMeshes();

	const FLDSWeaponRow& Row = Weapons->GetCurrentRow();
	const FName Key = Weapons->GetCurrentWeapon().Key;
	if (Row.ViewModel != CurrentViewModel)
	{
		Equip(Row);
	}
	if (Key != CurrentWeaponKey)
	{
		CurrentWeaponKey = Key;
		if (ULDSViewModelAnimInstance* Anim = GetAnim())
		{
			Anim->PlayOnce(Clip(TEXT("draw")));   // once, when the new weapon comes up
		}
	}

	// A scoped weapon hides its view model while aiming: the scope overlay takes over.
	const bool bScoped = Weapons->IsAiming() && Row.ScopedByDefault && !Weapons->IsReloading();
	ScopeAlpha = FMath::FInterpConstantTo(ScopeAlpha, bScoped ? 1.f : 0.f, GetWorld()->GetDeltaSeconds(), 1.f / 0.12f);
	const bool bHide = bScoped && ScopeAlpha >= 0.5f;
	GunMesh->SetVisibility(!bHide, true);
	ArmsMesh->SetVisibility(!bHide, true);
	if (APlayerController* PC = Cast<APlayerController>(Pawn->GetController()))
	{
		if (!PC->MyHUD || !PC->MyHUD->IsA<ALDSScopeHUD>())
		{
			PC->ClientSetHUD(ALDSScopeHUD::StaticClass());   // draws the scope overlay
		}
	}

	// Work the pump or bolt after the shot, from the shoulder when aiming.
	if (CycleAt > 0.0 && GetWorld()->GetTimeSeconds() >= CycleAt && !Weapons->IsReloading())
	{
		CycleAt = 0.0;
		const FName Name = Weapons->IsAiming() && Clip(TEXT("cycle_ads")) ? FName(TEXT("cycle_ads")) : FName(TEXT("cycle"));
		if (UAnimSequence* Cycle = Clip(Name))
		{
			GetAnim()->PlayOnce(Cycle, FMath::Max(0.2f, FMath::Min(Cycle->GetPlayLength(), Weapons->GetCooldownRemaining())));
		}
	}

	UpdateBasePose();
	UpdateFraming(DeltaTime);
}

void ULDSViewModelComponent::UpdateFraming(float DeltaTime)
{
	const bool bAiming = Weapons->IsAiming() && !Weapons->GetCurrentRow().IsMelee();
	AdsAlpha = FMath::FInterpConstantTo(AdsAlpha, bAiming ? 1.f : 0.f, DeltaTime, 1.f / AdsBlendTime);
	const float Hip = FMath::InterpEaseInOut(0.f, 1.f, 1.f - AdsAlpha, 2.f);

	// The rigs look down -Y; the base 90 degree yaw turns them to the camera's +X. The hip pose is applied on top,
	// in camera space, and fades out while aiming so the sights stay on the camera axis.
	const FLDSWeaponRow& Row = Weapons->GetCurrentRow();
	const FRotator HipRotation((Row.VmHipPitch + CVarHipPitch.GetValueOnGameThread()) * Hip,
		(Row.VmHipYaw + CVarHipYaw.GetValueOnGameThread()) * Hip, (Row.VmHipRoll + CVarHipRoll.GetValueOnGameThread()) * Hip);
	const FVector HipOffset = FVector(Row.VmHipX + CVarHipX.GetValueOnGameThread(), Row.VmHipY + CVarHipY.GetValueOnGameThread(),
		Row.VmHipZ + CVarHipZ.GetValueOnGameThread()) * Hip
		+ FVector(Row.VmAdsX + CVarAdsX.GetValueOnGameThread(), 0.f, 0.f) * (1.f - Hip);
	SetRelativeLocationAndRotation(HipOffset, (HipRotation.Quaternion() * FRotator(0.f, 90.f, 0.f).Quaternion()).Rotator());
	// Heavy weapons are drawn smaller at the hip so they don't fill the screen; scaled about the camera, so the
	// sights still sit on the camera axis when aiming (the scale fades back to 1 with the hip pose).
	SetRelativeScale3D(FVector(Row.VmHipScale * CVarHipScale.GetValueOnGameThread() * Hip + (1.f - Hip)));

	if (ULDSViewModelAnimInstance* Anim = GetAnim())
	{
		Anim->ArmBulk = CVarArmBulk.GetValueOnGameThread();
		Anim->HandBulk = CVarHandBulk.GetValueOnGameThread();
		Anim->ThumbScale = CVarThumbScale.GetValueOnGameThread();
		Anim->ThumbRot = FVector(CVarThumbX.GetValueOnGameThread(), CVarThumbY.GetValueOnGameThread(), CVarThumbZ.GetValueOnGameThread());
	}
	if (UCameraComponent* Camera = Cast<UCameraComponent>(GetAttachParent()))
	{
		Camera->FirstPersonFieldOfView = CVarFov.GetValueOnGameThread();
	}
}

void ULDSViewModelComponent::UpdateBasePose()
{
	ULDSViewModelAnimInstance* Anim = GetAnim();
	if (!Anim)
	{
		return;
	}
	const ALDSCharacter* Character = Cast<ALDSCharacter>(GetOwner());
	const float Speed = GetOwner()->GetVelocity().Size2D();
	const bool bAiming = Weapons->IsAiming() && !Weapons->GetCurrentRow().IsMelee();
	const bool bRunning = Character && Character->IsSprinting() && Speed > 50.f;

	if (bAiming && Clip(TEXT("ads")))
	{
		Anim->PlayBase(Clip(TEXT("ads")), 1.f, 0.139f);
	}
	else if (bRunning && Clip(TEXT("sprint")))
	{
		Anim->PlayBase(Clip(TEXT("sprint")), FMath::Clamp(Speed / SprintClipSpeed, 0.8f, 1.3f));
	}
	else if (Speed > 60.f && Clip(TEXT("walk")))
	{
		Anim->PlayBase(Clip(TEXT("walk")), FMath::Clamp(Speed / WalkClipSpeed, 0.7f, 1.5f));
	}
	else
	{
		Anim->PlayBase(Clip(TEXT("idle")));
	}
}

void ULDSViewModelComponent::HandleFired(FName WeaponKey, bool bEmptied)
{
	ULDSViewModelAnimInstance* Anim = GetAnim();
	if (!Anim || Weapons->IsReloading())
	{
		return;
	}
	const FLDSWeaponRow& Row = Weapons->GetCurrentRow();
	const float Interval = Weapons->GetCooldownRemaining();

	if (Row.IsMelee())
	{
		// forehand, backhand, thrust
		const int32 N = SwingCount++ % 3;
		const FName Name = N == 2 ? FName(TEXT("stab")) : N == 1 ? FName(TEXT("slash_b")) : FName(TEXT("slash_a"));
		if (UAnimSequence* Swing = Clip(Name))
		{
			Anim->PlayOnce(Swing, FMath::Min(Swing->GetPlayLength(), FMath::Max(0.2f, Interval) * 0.95f), 0.05f);
		}
		return;
	}

	const FName Name = bEmptied && Clip(TEXT("fire_last")) ? FName(TEXT("fire_last"))
		: Weapons->IsAiming() ? FName(TEXT("fire_ads")) : FName(TEXT("fire"));
	UAnimSequence* Fire = Clip(Name) ? Clip(Name) : Clip(TEXT("fire"));
	Anim->PlayOnce(Fire, 0.f, 0.02f);

	if (Clip(TEXT("cycle")) && !bEmptied)
	{
		const float FireLength = Fire ? Fire->GetPlayLength() : 0.15f;
		CycleAt = GetWorld()->GetTimeSeconds() + FMath::Min(FireLength, Row.Rate * 0.35f);
	}
}

void ULDSViewModelComponent::HandleReloadStarted(bool bEmpty, float Duration)
{
	if (ULDSViewModelAnimInstance* Anim = GetAnim())
	{
		CycleAt = 0.0;
		UAnimSequence* Reload = bEmpty && Clip(TEXT("reload_empty")) ? Clip(TEXT("reload_empty")) : Clip(TEXT("reload"));
		Anim->PlayOnce(Reload, Duration);
	}
}

void ULDSViewModelComponent::Inspect()
{
	if (ULDSViewModelAnimInstance* Anim = GetAnim(); Anim && !Weapons->IsReloading())
	{
		Anim->PlayOnce(Clip(TEXT("inspect")));
	}
}

bool ULDSViewModelComponent::GetGunSocketTransform(FName Socket, FTransform& OutTransform) const
{
	if (!GunMesh || !GunMesh->DoesSocketExist(Socket))
	{
		return false;
	}
	OutTransform = GunMesh->GetSocketTransform(Socket);
	return true;
}
