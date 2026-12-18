#include "Weapons/LDSViewModelComponent.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Pawn.h"
#include "Player/LDSCharacter.h"
#include "Weapons/LDSViewModelAnimInstance.h"
#include "Weapons/LDSWeaponComponent.h"

namespace
{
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
	const bool bScoped = Weapons->IsAiming() && Row.ScopedByDefault;
	GunMesh->SetVisibility(!bScoped, true);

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
