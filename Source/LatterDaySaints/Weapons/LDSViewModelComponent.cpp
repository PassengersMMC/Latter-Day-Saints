#include "Weapons/LDSViewModelComponent.h"

#include "Animation/AnimSequence.h"
#include "Materials/MaterialInterface.h"
#include "Camera/CameraComponent.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Player/LDSCharacter.h"
#include "Player/LDSScopeHUD.h"
#include "Weapons/LDSGripPose.h"
#include "Weapons/LDSViewModelAnimInstance.h"
#include "Weapons/LDSViewModelManny.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "AnimationRuntime.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Engine/World.h"
#include "Engine/HitResult.h"
#include "CollisionQueryParams.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "ReferenceSkeleton.h"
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
	TAutoConsoleVariable<float> CVarThumbX(TEXT("lds.vm.ThumbRotX"), 0.f, TEXT("Curl added to every thumb bone: local roll (deg)."));
	TAutoConsoleVariable<float> CVarThumbY(TEXT("lds.vm.ThumbRotY"), 0.f, TEXT("Curl added to every thumb bone: local pitch (deg)."));
	TAutoConsoleVariable<float> CVarThumbZ(TEXT("lds.vm.ThumbRotZ"), 0.f, TEXT("Curl added to every thumb bone: local yaw (deg)."));
	TAutoConsoleVariable<float> CVarGripWeight(TEXT("lds.vm.Grip.Weight"), 1.f, TEXT("Procedural finger grip over the clips: 0 = the clips' fingers, 1 = the grip pose."));
	TAutoConsoleVariable<FString> CVarGripForce(TEXT("lds.vm.Grip.Force"), TEXT(""), TEXT("Use this grip family for every weapon (rifle, pistol, shotgun, heavy, melee1, melee2, none); empty = per weapon."));
	TAutoConsoleVariable<float> CVarGripSign(TEXT("lds.vm.Grip.Sign"), 1.f, TEXT("1 or -1: flips which way the fingers curl (the palm side)."));
	TAutoConsoleVariable<float> CVarGripCurl(TEXT("lds.vm.Grip.Curl"), 0.f, TEXT("Degrees of extra curl on every wrapped finger."));
	TAutoConsoleVariable<float> CVarGripSpread(TEXT("lds.vm.Grip.Spread"), 0.f, TEXT("Degrees added to every finger's spread."));
	TAutoConsoleVariable<float> CVarGripOppose(TEXT("lds.vm.Grip.Oppose"), 0.f, TEXT("Degrees added to the thumb's opposition."));
	TAutoConsoleVariable<float> CVarGripAbduct(TEXT("lds.vm.Grip.Abduct"), 0.f, TEXT("Degrees added to the thumb's abduction."));
	TAutoConsoleVariable<float> CVarGripTwist(TEXT("lds.vm.Grip.Twist"), 0.f, TEXT("Degrees added to the thumb's twist."));
	TAutoConsoleVariable<float> CVarGripThumbCurl(TEXT("lds.vm.Grip.ThumbCurl"), 0.f, TEXT("Degrees added to the thumb's curl."));
	TAutoConsoleVariable<float> CVarArmBulk(TEXT("lds.vm.ArmBulk"), 1.1f, TEXT("Upper arm and forearm thickness (1 = as authored)."));
	TAutoConsoleVariable<float> CVarHandBulk(TEXT("lds.vm.HandBulk"), 0.95f, TEXT("Hand size (1 = as authored)."));
	TAutoConsoleVariable<float> CVarFov(TEXT("lds.vm.Fov"), 100.f, TEXT("Horizontal field of view the view model is drawn with (deg)."));
	TAutoConsoleVariable<int32> CVarDump(TEXT("lds.vm.Dump"), 0, TEXT("Set to 1: log every view-model bone position in camera space, once."));
	TAutoConsoleVariable<float> CVarSupWeight(TEXT("lds.vm.Sup.Weight"), 1.f, TEXT("Support-hand IK strength: 0 = the clips' hand, 1 = on the fore-end."));
	TAutoConsoleVariable<float> CVarSupX(TEXT("lds.vm.Sup.X"), 0.f, TEXT("Added to the support hand target: along the barrel (cm)."));
	TAutoConsoleVariable<float> CVarSupY(TEXT("lds.vm.Sup.Y"), 0.f, TEXT("Added to the support hand target: right of the bore line (cm)."));
	TAutoConsoleVariable<float> CVarSupZ(TEXT("lds.vm.Sup.Z"), 0.f, TEXT("Added to the support hand target: above the bore line (cm)."));
	TAutoConsoleVariable<float> CVarSupPitch(TEXT("lds.vm.Sup.Pitch"), 0.f, TEXT("Added to the support hand rotation: pitch (deg)."));
	TAutoConsoleVariable<float> CVarSupYaw(TEXT("lds.vm.Sup.Yaw"), 0.f, TEXT("Added to the support hand rotation: yaw (deg)."));
	TAutoConsoleVariable<float> CVarSupRoll(TEXT("lds.vm.Sup.Roll"), 0.f, TEXT("Added to the support hand rotation: roll (deg)."));
	TAutoConsoleVariable<float> CVarSupPalm(TEXT("lds.vm.Sup.PalmSign"), 1.f, TEXT("1 or -1: which side of the hand bone is the palm."));
	TAutoConsoleVariable<float> CVarOrbitDist(TEXT("lds.vm.Orbit.Dist"), 0.f, TEXT("Debug: > 0 turns the view model about a pivot and puts the pivot this far in front of the camera (cm)."));
	TAutoConsoleVariable<float> CVarOrbitYaw(TEXT("lds.vm.Orbit.Yaw"), 0.f, TEXT("Debug: orbit yaw (deg)."));
	TAutoConsoleVariable<float> CVarOrbitPitch(TEXT("lds.vm.Orbit.Pitch"), 0.f, TEXT("Debug: orbit pitch (deg)."));
	TAutoConsoleVariable<FString> CVarOrbitPivot(TEXT("lds.vm.Orbit.Pivot"), TEXT("32 6 -14"), TEXT("Debug: orbit pivot in camera space (cm), 'x y z'."));
	TAutoConsoleVariable<int32> CVarManny(TEXT("lds.vm.Manny"), 1, TEXT("1 = Epic's mannequin arms (hands follow the gun, Epic's finger poses); 0 = the browser rig's own arms."));
	TAutoConsoleVariable<FString> CVarMannyShoulder(TEXT("lds.vm.M.Shoulder"), TEXT("-7 0 -24"), TEXT("Manny: where the middle of the shoulders sits in camera space (cm), 'x y z'."));
	TAutoConsoleVariable<float> CVarMannyArmBulk(TEXT("lds.vm.M.ArmBulk"), 1.18f, TEXT("Manny: arm thickness (1 = Epic's mannequin; the male arms are a little bigger)."));
	TAutoConsoleVariable<float> CVarMannyHandBulk(TEXT("lds.vm.M.HandBulk"), 1.f, TEXT("Manny: hand size."));
	TAutoConsoleVariable<float> CVarMannyScale(TEXT("lds.vm.M.Scale"), 1.f, TEXT("Manny: size of the whole mannequin about the camera."));
	TAutoConsoleVariable<FString> CVarMannyR(TEXT("lds.vm.M.R"), TEXT("0 0 0 0 0 0"), TEXT("Manny right palm, added to the weapon's MnR*: x y z (cm along fingers, across, palm normal) pitch yaw roll (deg)."));
	TAutoConsoleVariable<FString> CVarMannyL(TEXT("lds.vm.M.L"), TEXT("6 0 0 0 0 0"), TEXT("Manny left palm, added to the weapon's MnL*: x y z (cm along fingers, across, palm normal) pitch yaw roll (deg)."));
	TAutoConsoleVariable<float> CVarMannyCurlL(TEXT("lds.vm.M.CurlL"), 0.f, TEXT("Manny: extra finger curl on the left hand (deg), added to the weapon's MnLCurl."));
	TAutoConsoleVariable<float> CVarMannyCurlR(TEXT("lds.vm.M.CurlR"), 0.f, TEXT("Manny: extra finger curl on the right hand (deg), added to the weapon's MnRCurl."));
	TAutoConsoleVariable<float> CVarMannyThumb(TEXT("lds.vm.M.Thumb"), 0.f, TEXT("Manny: extra thumb curl (deg)."));
	TAutoConsoleVariable<float> CVarMannyHands(TEXT("lds.vm.M.Hands"), 1.f, TEXT("Manny: hand IK strength (0 = Epic's clip hands, 1 = on the gun)."));
	TAutoConsoleVariable<int32> CVarMannyMaterial(TEXT("lds.vm.M.Material"), 1, TEXT("Manny: 1 = the period arms material (linen sleeves, bare skin hands), 0 = Epic's grey mannequin."));
	TAutoConsoleVariable<int32> CVarMannySupport(TEXT("lds.vm.M.Support"), 1, TEXT("Manny: 1 = the left palm goes to the fore-end underside found from the gun's geometry; 0 = follow the old rig's hand."));
	TAutoConsoleVariable<int32> CVarMannySupFlip(TEXT("lds.vm.M.SupFlip"), 0, TEXT("Manny: 1 = turn the support palm over (if it lands back of hand up)."));
	TAutoConsoleVariable<float> CVarMannySupThick(TEXT("lds.vm.M.SupThick"), 2.f, TEXT("Manny: how far below the gun's underside the palm centre sits (cm)."));
	TAutoConsoleVariable<int32> CVarMannyHide(TEXT("lds.vm.M.Hide"), 1, TEXT("Manny: hide the head, neck and legs."));
	TAutoConsoleVariable<int32> CVarMannyAnchor(TEXT("lds.vm.M.Anchor"), 1, TEXT("Manny: 1 = keep Epic's authored arms and fingers and place the mannequin on the gun by its right palm (left hand slides to the fore-end); 0 = the older per-hand solve."));
	TAutoConsoleVariable<FString> CVarMannyAimRifle(TEXT("lds.vm.M.AimRifle"), TEXT("7.15 32.27 1.77"), TEXT("Manny anchored: the rifle clip's barrel direction in Manny's component space (right hand to left hand on Epic's rifle)."));
	TAutoConsoleVariable<FString> CVarMannyAimPistol(TEXT("lds.vm.M.AimPistol"), TEXT("0 1 0"), TEXT("Manny anchored: the pistol clip's barrel direction in Manny's component space."));
	TAutoConsoleVariable<FString> CVarMannyGripOff(TEXT("lds.vm.M.GripOff"), TEXT("0 0 0"), TEXT("Manny anchored: right palm offset from the gun's grip, in the gun's frame (cm: along the barrel, right, up)."));
	TAutoConsoleVariable<float> CVarMannySupReach(TEXT("lds.vm.M.SupReach"), 40.f, TEXT("Manny anchored: the furthest the left palm goes up the barrel from the right palm (cm, at gun scale 1); Epic's rifle hold is about 36."));
	TAutoConsoleVariable<float> CVarMannyAnchorBulk(TEXT("lds.vm.M.AnchorBulk"), 1.f, TEXT("Manny anchored: arm thickness. Above 1 the shoulder skin tears away from the torso, so it stays 1."));
	TAutoConsoleVariable<int32> CVarMannyFpPrim(TEXT("lds.vm.M.FpPrim"), 0, TEXT("Manny anchored: draw gun and arms as 5.9 first-person primitives. Off by default: that projection breaks down for vertices at or behind the eye, and Epic's aim pose puts the shoulders there (long torn ribbons across the screen)."));
	TAutoConsoleVariable<FString> CVarMannyHip(TEXT("lds.vm.M.Hip"), TEXT("-6 -1 1 3"), TEXT("Manny anchored: added hip offset, forward right up (cm) and yaw (deg), framed against Modern Warfare's hip view: bigger, closer, muzzle toward the centre."));
	TAutoConsoleVariable<FString> CVarMannyHipPistol(TEXT("lds.vm.M.HipPistol"), TEXT("12 1 1 0"), TEXT("Manny anchored, pistols: hip offset as lds.vm.M.Hip (both hands up in the lower centre, not at the screen edge)."));
	TAutoConsoleVariable<FString> CVarMannyCloth(TEXT("lds.vm.M.Cloth"), TEXT(""), TEXT("Arm material: sleeve colour override, linear r g b (empty = the material's own)."));
	TAutoConsoleVariable<FString> CVarMannySkin(TEXT("lds.vm.M.Skin"), TEXT(""), TEXT("Arm material: skin colour override, linear r g b (empty = the material's own)."));
	TAutoConsoleVariable<float> CVarMannyRollL(TEXT("lds.vm.M.RollL"), 0.f, TEXT("Manny anchored: left hand rolled about the barrel (deg, + toward the near/left side) so it wraps the handguard you can see."));
	TAutoConsoleVariable<int32> CVarMannyFreeze(TEXT("lds.vm.M.Freeze"), 1, TEXT("Manny anchored: during draw, reload and inspect the body holds its idle place by the camera, the right arm follows the grip by IK and the left hand follows the gun rig's own reload hand (0 = the body follows the gun)."));
	TAutoConsoleVariable<float> CVarMannyPistolCurlL(TEXT("lds.vm.M.PistolCurlL"), 25.f, TEXT("Manny anchored, pistols: extra left finger curl (deg): Epic's support hand is shaped for a thicker grip."));
	TAutoConsoleVariable<float> CVarMannyPistolCurlR(TEXT("lds.vm.M.PistolCurlR"), 10.f, TEXT("Manny anchored, pistols: extra right finger curl (deg)."));
	TAutoConsoleVariable<float> CVarMannyMeleeCurl(TEXT("lds.vm.M.MeleeCurl"), 50.f, TEXT("Manny, melee: extra finger curl (deg) so both hands close round a handle (Epic's rifle fingers are open for a handguard)."));
	TAutoConsoleVariable<float> CVarWallReach(TEXT("lds.vm.WallReach"), 75.f, TEXT("View model: a wall closer than this (cm, along the view) tucks the gun back and muzzle-down. 0 = off."));
	TAutoConsoleVariable<FString> CVarMannyThumbL(TEXT("lds.vm.M.ThumbL"), TEXT("45 0 0"), TEXT("Manny anchored: left thumb base rotation, pitch yaw roll (deg)."));
	TAutoConsoleVariable<float> CVarMannyNearCut(TEXT("lds.vm.M.NearCut"), 14.f, TEXT("Manny anchored: the arm material drops skin within this many cm of the eye (the aim pose sweeps the shoulder past the camera)."));
	TAutoConsoleVariable<float> CVarMannyAnchorCurlL(TEXT("lds.vm.M.AnchorCurlL"), 35.f, TEXT("Manny anchored: extra left finger curl (deg) so Epic's foregrip hand closes on a slimmer handguard."));
	TAutoConsoleVariable<FString> CVarMannyAimTwist(TEXT("lds.vm.M.AimTwist"), TEXT("0 0 0"), TEXT("Manny anchored: extra turn of the mannequin about the grip (pitch yaw roll, deg)."));

	void ParseVec(const FString& Text, float* Out, int32 N)
	{
		TArray<FString> P;
		Text.ParseIntoArrayWS(P);
		for (int32 i = 0; i < N; ++i)
		{
			Out[i] = P.IsValidIndex(i) ? FCString::Atof(*P[i]) : 0.f;
		}
	}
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
		bMannyActive = CVarManny.GetValueOnGameThread() != 0;
		if (MannyMesh)
		{
			MannyMesh->SetVisibility(false, true);
		}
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
	GunMesh->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);   // the anchored Manny rig turns this off while it runs
	ArmsMesh->SetSkeletalMeshAsset(Arms);
	GunMesh->SetAnimInstanceClass(ULDSViewModelAnimInstance::StaticClass());
	ArmsMesh->SetLeaderPoseComponent(GunMesh, true);
	bMannyActive = CVarManny.GetValueOnGameThread() != 0;
	if (bMannyActive)
	{
		ArmsMesh->SetSkeletalMeshAsset(nullptr);   // Epic's arms replace the browser rig's
		SetupManny(Row);
	}
	else
	{
		GunMesh->SetComponentTickEnabled(true);
		if (MannyMesh)
		{
			MannyMesh->SetVisibility(false, true);
		}
	}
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
	if ((CVarManny.GetValueOnGameThread() != 0) != bMannyActive)
	{
		CurrentViewModel = TEXT("__reequip");
	}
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
			if (Clip(TEXT("draw")))
			{
				OpenUntil = GetWorld()->GetTimeSeconds() + Clip(TEXT("draw"))->GetPlayLength();
				MannyPlayOnce(TEXT("equip"), Clip(TEXT("draw"))->GetPlayLength());
			}
		}
	}

	// A scoped weapon hides its view model while aiming: the scope overlay takes over.
	const bool bScoped = Weapons->IsAiming() && Weapons->IsScopedWeapon() && !Weapons->IsReloading();   // or the telescopic sight is fitted
	ScopeAlpha = FMath::FInterpConstantTo(ScopeAlpha, bScoped ? 1.f : 0.f, GetWorld()->GetDeltaSeconds(), 1.f / 0.12f);
	const bool bHide = bScoped && ScopeAlpha >= 0.5f;
	GunMesh->SetVisibility(!bHide, true);
	ArmsMesh->SetVisibility(!bHide, true);
	if (MannyMesh)
	{
		MannyMesh->SetVisibility(!bHide && bMannyActive, true);
	}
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
	UpdateGrip(DeltaTime);
	if (bMannyActive)
	{
		UpdateManny(DeltaTime, HipBlend);
	}

	if (CVarDump.GetValueOnGameThread() != 0)
	{
		CVarDump->Set(0);
		const FTransform CameraToWorld = GetAttachParent() ? GetAttachParent()->GetComponentTransform() : GetComponentTransform();
		for (USkeletalMeshComponent* Mesh : { GunMesh.Get(), ArmsMesh.Get() })
		{
			if (!Mesh)
			{
				continue;
			}
			UE_LOG(LogTemp, Log, TEXT("VMDUMP mesh %s weapon %s bounds-extent %s sockets %d"), *Mesh->GetName(), *CurrentWeaponKey.ToString(),
				*Mesh->Bounds.BoxExtent.ToString(), Mesh->GetSkeletalMeshAsset() ? Mesh->GetSkeletalMeshAsset()->GetActiveSocketList().Num() : 0);
			for (int32 i = 0; i < Mesh->GetNumBones(); ++i)
			{
				const FVector P = CameraToWorld.InverseTransformPosition(Mesh->GetBoneTransform(i).GetLocation());
				const FVector Axis = CameraToWorld.InverseTransformVector(Mesh->GetBoneTransform(i).GetScaledAxis(EAxis::X));
				UE_LOG(LogTemp, Log, TEXT("VMDUMP %s bone %s %.2f %.2f %.2f scaleX %.2f"), *Mesh->GetName(), *Mesh->GetBoneName(i).ToString(), P.X, P.Y, P.Z, Axis.Size());
			}
			if (const USkeletalMesh* Asset = Mesh->GetSkeletalMeshAsset())
			{
				for (const USkeletalMeshSocket* Socket : Asset->GetActiveSocketList())
				{
					const FVector P = CameraToWorld.InverseTransformPosition(Mesh->GetSocketTransform(Socket->SocketName).GetLocation());
					UE_LOG(LogTemp, Log, TEXT("VMDUMP %s socket %s (bone %s) %.2f %.2f %.2f"), *Mesh->GetName(), *Socket->SocketName.ToString(), *Socket->BoneName.ToString(), P.X, P.Y, P.Z);
				}
			}
		}
	}
}

void ULDSViewModelComponent::UpdateFraming(float DeltaTime)
{
	const bool bAiming = Weapons->IsAiming() && !Weapons->GetCurrentRow().IsMelee();
	AdsAlpha = FMath::FInterpConstantTo(AdsAlpha, bAiming ? 1.f : 0.f, DeltaTime, 1.f / AdsBlendTime);
	const float Hip = FMath::InterpEaseInOut(0.f, 1.f, 1.f - AdsAlpha, 2.f);
	HipBlend = Hip;

	// The rigs look down -Y; the base 90 degree yaw turns them to the camera's +X. The hip pose is applied on top,
	// in camera space, and fades out while aiming so the sights stay on the camera axis.
	const FLDSWeaponRow& Row = Weapons->GetCurrentRow();
	const FRotator HipRotation((Row.VmHipPitch + CVarHipPitch.GetValueOnGameThread()) * Hip,
		(Row.VmHipYaw + CVarHipYaw.GetValueOnGameThread()) * Hip, (Row.VmHipRoll + CVarHipRoll.GetValueOnGameThread()) * Hip);
	const FVector HipOffset = FVector(Row.VmHipX + CVarHipX.GetValueOnGameThread(), Row.VmHipY + CVarHipY.GetValueOnGameThread(),
		Row.VmHipZ + CVarHipZ.GetValueOnGameThread()) * Hip
		+ FVector(Row.VmAdsX + CVarAdsX.GetValueOnGameThread(), 0.f, 0.f) * (1.f - Hip);
	FVector Location = HipOffset;
	FQuat Rotation = HipRotation.Quaternion() * FRotator(0.f, 90.f, 0.f).Quaternion();
	if (bMannyActive && bAnchorOk && CVarMannyAnchor.GetValueOnGameThread() != 0)
	{
		float MH[4];
		ParseVec((bMannyPistol ? CVarMannyHipPistol : CVarMannyHip).GetValueOnGameThread(), MH, 4);
		Location += FVector(MH[0], MH[1], MH[2]) * Hip;
		Rotation = FRotator(0.f, MH[3] * Hip, 0.f).Quaternion() * Rotation;
	}

	// up against a wall: pull the gun in and dip the muzzle (turned about the grip) instead of pushing it through the wall
	float TuckTarget = 0.f;
	const float Reach = CVarWallReach.GetValueOnGameThread();
	if (const USceneComponent* Eye = GetAttachParent(); Eye && Reach > 0.f && CVarOrbitDist.GetValueOnGameThread() <= 0.f)
	{
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSViewModelWall), false, GetOwner());
		const FVector From = Eye->GetComponentLocation();
		if (GetWorld()->SweepSingleByChannel(Hit, From, From + Eye->GetForwardVector() * Reach, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(4.f), Params))
		{
			TuckTarget = FMath::Clamp((Reach - Hit.Distance) / (Reach * 0.6f), 0.f, 1.f);
		}
	}
	WallTuck = FMath::FInterpTo(WallTuck, TuckTarget, DeltaTime, 10.f);
	if (WallTuck > 0.001f)
	{
		const float T = FMath::InterpEaseInOut(0.f, 1.f, WallTuck, 2.f);
		const FVector Pivot(30.f, 8.f, -16.f);
		const FQuat Tuck = FRotator(-32.f * T, 14.f * T, -8.f * T).Quaternion();
		Location = Pivot + Tuck.RotateVector(Location - Pivot) + FVector(-14.f, 0.f, -4.f) * T;
		Rotation = Tuck * Rotation;
	}
	if (CVarOrbitDist.GetValueOnGameThread() > 0.f)
	{
		FVector Pivot(32.f, 6.f, -14.f);
		TArray<FString> P;
		CVarOrbitPivot.GetValueOnGameThread().ParseIntoArrayWS(P);
		if (P.Num() >= 3)
		{
			Pivot = FVector(FCString::Atof(*P[0]), FCString::Atof(*P[1]), FCString::Atof(*P[2]));
		}
		const FQuat Turn = FRotator(CVarOrbitPitch.GetValueOnGameThread(), CVarOrbitYaw.GetValueOnGameThread(), 0.f).Quaternion();
		Location = FVector(CVarOrbitDist.GetValueOnGameThread(), 0.f, 0.f) + Turn.RotateVector(Location - Pivot);
		Rotation = Turn * Rotation;
	}
	SetRelativeLocationAndRotation(Location, Rotation.Rotator());
	// Heavy weapons are drawn smaller at the hip so they don't fill the screen; scaled about the camera, so the
	// sights still sit on the camera axis when aiming (the scale fades back to 1 with the hip pose).
	SetRelativeScale3D(FVector(Row.VmHipScale * CVarHipScale.GetValueOnGameThread() * Hip + (1.f - Hip)));

	if (ULDSViewModelAnimInstance* Anim = GetAnim())
	{
		// the pistols' hands are the reference look: they keep the original proportions; the other hands are slimmer
		const bool bPistol = Row.GripFamily == TEXT("pistol");
		Anim->ArmBulk = bPistol ? 1.2f : CVarArmBulk.GetValueOnGameThread();
		Anim->HandBulk = bPistol ? 1.05f : CVarHandBulk.GetValueOnGameThread();
		Anim->ThumbScale = CVarThumbScale.GetValueOnGameThread();
		Anim->ThumbRot = FVector(CVarThumbX.GetValueOnGameThread(), CVarThumbY.GetValueOnGameThread(), CVarThumbZ.GetValueOnGameThread());
	}
	if (UCameraComponent* Camera = Cast<UCameraComponent>(GetAttachParent()))
	{
		Camera->FirstPersonFieldOfView = CVarFov.GetValueOnGameThread();
	}
}

void ULDSViewModelComponent::UpdateGrip(float DeltaTime)
{
	ULDSViewModelAnimInstance* Anim = GetAnim();
	if (!Anim)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (!GripTable.IsValid() || Now >= GripCheckAt)
	{
		GripCheckAt = Now + 0.5;
		if (!GripTable.IsValid() || IFileManager::Get().GetTimeStamp(*FLDSGripTable::FilePath()) != GripStamp)
		{
			GripTable = FLDSGripTable::Load(GripStamp);
		}
	}

	const FLDSWeaponRow& Row = Weapons->GetCurrentRow();
	if (bMannyActive)
	{
		// the browser rig's own fingers and support-hand IK are not drawn; Manny's hands follow its animated hands
		Anim->GripWeight = 0.f;
		Anim->SupportWeight = 0.f;
		return;
	}
	FString Force = CVarGripForce.GetValueOnGameThread();
	FName Family = Force.IsEmpty() ? Row.GripFamily : FName(*Force);
	if (Family == TEXT("none"))
	{
		Family = NAME_None;
	}
	// open the fingers while a clip needs them (reload, inspect, draw), close them back over about a tenth of a second
	const bool bOpen = Weapons->IsReloading() || Now < OpenUntil;
	GripWeight = FMath::FInterpTo(GripWeight, bOpen ? 0.f : 1.f, DeltaTime, 10.f);

	Anim->GripTable = GripTable;
	Anim->GripFamily = Family;
	Anim->GripWeight = GripWeight * CVarGripWeight.GetValueOnGameThread();
	Anim->GripSign = CVarGripSign.GetValueOnGameThread() < 0.f ? -1.f : 1.f;
	Anim->GripCurlAdd = CVarGripCurl.GetValueOnGameThread();
	Anim->GripSpreadAdd = CVarGripSpread.GetValueOnGameThread();
	Anim->GripThumbAdd = FVector4(CVarGripOppose.GetValueOnGameThread(), CVarGripAbduct.GetValueOnGameThread(),
		CVarGripTwist.GetValueOnGameThread(), CVarGripThumbCurl.GetValueOnGameThread());
	Anim->GripBias = Row.GripBias;

	// support-hand IK: only for firearms whose family has a "support" line; off while a clip needs the hand (reload, inspect, draw)
	const FLDSFamilyGrip* FamilyGrip = GripTable.IsValid() ? GripTable->Families.Find(Family) : nullptr;
	const bool bSupport = FamilyGrip && FamilyGrip->Support.bActive && !Row.IsMelee();
	SupportWeight = FMath::FInterpTo(SupportWeight, bSupport && !bOpen ? 1.f : 0.f, DeltaTime, 8.f);
	Anim->SupportWeight = SupportWeight * CVarSupWeight.GetValueOnGameThread() * (bSupport ? FamilyGrip->Support.Weight : 0.f);
	if (bSupport)
	{
		const FLDSSupportPose& S = FamilyGrip->Support;
		Anim->SupportPos = S.Pos + FVector(Row.SupX + CVarSupX.GetValueOnGameThread(), Row.SupY + CVarSupY.GetValueOnGameThread(), Row.SupZ + CVarSupZ.GetValueOnGameThread());
		Anim->SupportRot = S.Rot + FVector(Row.SupPitch + CVarSupPitch.GetValueOnGameThread(), Row.SupYaw + CVarSupYaw.GetValueOnGameThread(), Row.SupRoll + CVarSupRoll.GetValueOnGameThread());
	}
	Anim->SupportPalmSign = CVarSupPalm.GetValueOnGameThread() < 0.f ? -1.f : 1.f;
	Anim->GripThumbBias = Row.GripThumbBias;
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
		MannyPlayOnce(TEXT("reload"), Duration);
	}
}

void ULDSViewModelComponent::Inspect()
{
	if (ULDSViewModelAnimInstance* Anim = GetAnim(); Anim && !Weapons->IsReloading())
	{
		Anim->PlayOnce(Clip(TEXT("inspect")));
		if (Clip(TEXT("inspect")))
		{
			OpenUntil = GetWorld()->GetTimeSeconds() + Clip(TEXT("inspect"))->GetPlayLength();
		}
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


// ------------------------------------------------------------------------------------------ Epic's mannequin arms

ULDSMannyAnimInstance* ULDSViewModelComponent::GetMannyAnim() const
{
	return MannyMesh ? Cast<ULDSMannyAnimInstance>(MannyMesh->GetAnimInstance()) : nullptr;
}

void ULDSViewModelComponent::MannyPlayOnce(FName Name, float Duration)
{
	// the anchored rig keeps Epic's idle hold and moves the hands with the gun rig's clips: Epic's own reload and equip are for Epic's rifle
	if (!bMannyActive || (bAnchorOk && CVarMannyAnchor.GetValueOnGameThread() != 0 && CVarMannyFreeze.GetValueOnGameThread() != 0))
	{
		return;
	}
	if (ULDSMannyAnimInstance* Anim = GetMannyAnim())
	{
		if (const TObjectPtr<UAnimSequence>* Found = MannyClips.Find(Name))
		{
			Anim->PlayOnce(Found->Get(), Duration, 0.15f);
		}
	}
}

void ULDSViewModelComponent::SetupManny(const FLDSWeaponRow& Row)
{
	if (!MannyAsset)
	{
		MannyAsset = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	}
	if (!MannyAsset)
	{
		UE_LOG(LogTemp, Warning, TEXT("LDSViewModel: Manny mesh missing, falling back to the browser arms"));
		bMannyActive = false;
		return;
	}
	if (!MannyMesh)
	{
		USceneComponent* Parent = GetAttachParent() ? GetAttachParent() : this;
		MannyMesh = MakeMesh(Parent, TEXT("ViewModelManny"));
		MannyMesh->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
	}
	MannyMesh->SetSkeletalMeshAsset(MannyAsset);
	MannyMesh->SetAnimInstanceClass(ULDSMannyAnimInstance::StaticClass());
	MannyMesh->SetVisibility(true, true);
	bool bArmMaterialOn = false;
	// the mesh is reused across weapons: start from Epic's own materials each time so the cvar can switch back
	MannyMesh->EmptyOverrideMaterials();
	MannyMIDs.Reset();
	if (CVarMannyMaterial.GetValueOnGameThread() != 0)
	{
		// one material for every section: linen sleeves to the wrist, bare skin hands (tools/unreal/build_vm_arm_materials.py)
		const int32 Variant = CVarMannyMaterial.GetValueOnGameThread();
		const TCHAR* MatName = Variant == 2 ? TEXT("M_VmArmFlat") : Variant == 3 ? TEXT("M_VmArmLit") : Variant == 4 ? TEXT("M_VmArmDbg") : TEXT("M_VmArm");
		if (UMaterialInterface* Arm = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Characters/Mannequins/Materials/VmArms/%s.%s"), MatName, MatName)))
		{
			MannyMIDs.Reset();
			for (int32 Slot = 0; Slot < MannyMesh->GetNumMaterials(); ++Slot)
			{
				UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Arm, this);
				MannyMesh->SetMaterial(Slot, Mid);
				MannyMIDs.Add(Mid);
			}
			bArmMaterialOn = true;
		}
	}
	// both meshes are posed by hand, in order, each frame: the gun first, then Manny's hands onto it
	MannyMesh->SetComponentTickEnabled(false);
	GunMesh->SetComponentTickEnabled(false);
	// torso, neck, head and legs: the arm material drops them per pixel (its opacity mask); if that material is not in use, collapse their bones instead
	// Epic's mannequin is two material sections: head and legs (M_HeadLegs) and torso with arms (M_Torso). Hide the first outright;
	// it is cheap, exact and leaves no stretched vertices the way collapsing the neck bone did.
	if (CVarMannyHide.GetValueOnGameThread() != 0)
	{
		const int32 HeadLegs = MannyMesh->GetMaterialIndex(TEXT("M_HeadLegs"));
		if (const FSkeletalMeshRenderData* RD = MannyAsset->GetResourceForRendering(); RD && HeadLegs != INDEX_NONE)
		{
			for (int32 Lod = 0; Lod < RD->LODRenderData.Num(); ++Lod)
			{
				const TArray<FSkelMeshRenderSection>& Sections = RD->LODRenderData[Lod].RenderSections;
				for (int32 Sec = 0; Sec < Sections.Num(); ++Sec)
				{
					if (Sections[Sec].MaterialIndex == HeadLegs)
					{
						MannyMesh->ShowMaterialSection(HeadLegs, Sec, false, Lod);
					}
				}
			}
		}
		else if (!bArmMaterialOn)
		{
			for (const TCHAR* Bone : { TEXT("neck_01"), TEXT("thigh_l"), TEXT("thigh_r") })
			{
				MannyMesh->HideBoneByName(FName(Bone), PBO_None);
			}
		}
	}

	// Epic's clips: the idle hold supplies the fingers and elbows (the hands themselves follow the gun)
	bMannyPistol = Row.GripFamily == TEXT("pistol");
	const TCHAR* Set = bMannyPistol ? TEXT("Pistol") : TEXT("Rifle");
	const TCHAR* Prefix = bMannyPistol ? TEXT("Pistol") : TEXT("Rifle");
	MannyClips.Reset();
	auto Epic = [&](const FString& Asset) -> UAnimSequence*
	{
		return LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/Characters/Mannequins/Anims/%s/%s.%s"), Set, *Asset, *Asset));
	};
	MannyClips.Add(TEXT("idle"), Epic(FString::Printf(TEXT("MF_%s_Idle_ADS"), Prefix)));
	MannyClips.Add(TEXT("equip"), Epic(FString::Printf(TEXT("MM_%s_Equip"), Prefix)));
	MannyClips.Add(TEXT("reload"), Epic(FString::Printf(TEXT("MM_%s_Reload"), Prefix)));
	MannyClips.Add(TEXT("dry"), Epic(FString::Printf(TEXT("MM_%s_DryFire"), Prefix)));

	// palm frames: the middle of the palm, fingers along X, knuckle line along Y, in the hand bone's own space
	auto MakePalm = [](const FReferenceSkeleton& Ref, const TCHAR* Side) -> FPalm
	{
		FPalm Out;
		auto Find = [&](const TCHAR* Name) { return Ref.FindBoneIndex(FName(*FString::Printf(TEXT("%s_%s"), Name, Side))); };
		const int32 Hand = Find(TEXT("hand")), IndexK = Find(TEXT("index_01")), PinkyK = Find(TEXT("pinky_01")), MiddleK = Find(TEXT("middle_01"));
		if (Hand == INDEX_NONE || IndexK == INDEX_NONE || PinkyK == INDEX_NONE || MiddleK == INDEX_NONE)
		{
			return Out;
		}
		auto Comp = [&](int32 Bone) { return FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Bone); };
		const FTransform H = Comp(Hand);
		const FVector Wrist = H.GetLocation(), Mid = Comp(MiddleK).GetLocation();
		const FVector Fwd = (Mid - Wrist).GetSafeNormal();
		FVector Across = Comp(IndexK).GetLocation() - Comp(PinkyK).GetLocation();
		Across = (Across - Fwd * FVector::DotProduct(Across, Fwd)).GetSafeNormal();
		const FQuat Frame = FRotationMatrix::MakeFromXY(Fwd, Across).ToQuat();
		Out.Location = H.GetRotation().UnrotateVector(Wrist + (Mid - Wrist) * 0.5f - Wrist);
		Out.Rotation = H.GetRotation().Inverse() * Frame;
		Out.Bone = Hand;
		Out.bOk = true;
		return Out;
	};
	const USkeletalMesh* Gun = GunMesh ? GunMesh->GetSkeletalMeshAsset() : nullptr;
	for (int32 Hand = 0; Hand < 2; ++Hand)
	{
		const TCHAR* Side = Hand == 0 ? TEXT("l") : TEXT("r");
		OldPalm[Hand] = Gun ? MakePalm(Gun->GetRefSkeleton(), Side) : FPalm();
		MannyPalm[Hand] = MakePalm(MannyAsset->GetRefSkeleton(), Side);
	}
	{
		const FReferenceSkeleton& Ref = MannyAsset->GetRefSkeleton();
		const int32 L = Ref.FindBoneIndex(TEXT("upperarm_l")), R = Ref.FindBoneIndex(TEXT("upperarm_r"));
		if (L != INDEX_NONE && R != INDEX_NONE)
		{
			MannyShoulderMesh = (FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, L).GetLocation()
				+ FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, R).GetLocation()) * 0.5f;
		}
	}
	// ---- the support point, from the gun's own vertices: the underside of the fore-end a fraction of the way to the muzzle
	bSupportOk = false;
	SupportBlend = 0.f;
	if (Gun && !Row.IsMelee() && !bMannyPistol && !Row.GripFamily.IsNone())
	{
		const FReferenceSkeleton& GRef = Gun->GetRefSkeleton();
		const int32 WeaponBone = GRef.FindBoneIndex(TEXT("weapon")), MuzzleBone = GRef.FindBoneIndex(TEXT("muzzle"));
		if (WeaponBone != INDEX_NONE && MuzzleBone != INDEX_NONE)
		{
			const FTransform W = FAnimationRuntime::GetComponentSpaceTransformRefPose(GRef, WeaponBone);
			const FVector Fwd = (FAnimationRuntime::GetComponentSpaceTransformRefPose(GRef, MuzzleBone).GetLocation() - W.GetLocation()).GetSafeNormal();
			const float Length = FMath::Max(1.f, static_cast<float>((FAnimationRuntime::GetComponentSpaceTransformRefPose(GRef, MuzzleBone).GetLocation() - W.GetLocation()).Size()));
			const FQuat GunQ = FRotationMatrix::MakeFromXZ(Fwd, FVector::UpVector).ToQuat();
			const FVector Right = GunQ.GetAxisY(), Up = GunQ.GetAxisZ();
			float Fraction = Row.MnLAlong > 0.f ? Row.MnLAlong : (Row.GripFamily == TEXT("rifle") ? 0.62f : 0.5f);
			// every vertex in the gun's frame: along the barrel, to the right, up
			TArray<FVector> Verts;
			if (const FSkeletalMeshRenderData* RenderData = Gun->GetResourceForRendering(); RenderData && RenderData->LODRenderData.Num() > 0)
			{
				const FPositionVertexBuffer& Positions = RenderData->LODRenderData[0].StaticVertexBuffers.PositionVertexBuffer;
				if (Positions.GetAllowCPUAccess())
				{
					for (uint32 i = 0; i < Positions.GetNumVertices(); ++i)
					{
						const FVector Rel = FVector(Positions.VertexPosition(i)) - W.GetLocation();
						const FVector G(FVector::DotProduct(Rel, Fwd), FVector::DotProduct(Rel, Right), FVector::DotProduct(Rel, Up));
						if (FMath::Abs(G.Y) < 9.f && G.X > -0.1f * Length && G.X < 1.1f * Length)
						{
							Verts.Add(G);
						}
					}
				}
			}
			if (Row.MnLAlong <= 0.f && Row.GripFamily != TEXT("rifle") && Verts.Num() > 50)
			{
				// Fore-end from geometry: the underside profile along the barrel (lowest points in 1.5 cm bins). The pump's slide, a handguard or a
				// fore-grip hangs below the barrel/tube line, so take the middle of the longest stretch that dips clearly below the line of the forward third.
				const float Bin = 1.5f;
				const int32 NumBins = FMath::CeilToInt(Length * 1.2f / Bin);
				TArray<TArray<float>> PerBin;
				PerBin.SetNum(NumBins);
				for (const FVector& V : Verts)
				{
					const int32 B = FMath::FloorToInt((V.X + 0.1f * Length) / Bin);
					if (PerBin.IsValidIndex(B)) { PerBin[B].Add(V.Z); }
				}
				TArray<float> Under;
				Under.Init(TNumericLimits<float>::Max(), NumBins);
				for (int32 B = 0; B < NumBins; ++B)
				{
					if (PerBin[B].Num() > 3)
					{
						PerBin[B].Sort();
						Under[B] = PerBin[B][PerBin[B].Num() / 33];
					}
				}
				auto BinX = [&](int32 B) { return (B + 0.5f) * Bin - 0.1f * Length; };
				TArray<float> Front;
				for (int32 B = 0; B < NumBins; ++B)
				{
					if (Under[B] < 1e8f && BinX(B) > 0.6f * Length && BinX(B) < 0.95f * Length) { Front.Add(Under[B]); }
				}
				if (Front.Num() > 3)
				{
					Front.Sort();
					const float Line = Front[Front.Num() / 2];
					const float Dip = 1.2f;
					int32 BestStart = -1, BestLen = 0, Start = -1;
					for (int32 B = 0; B <= NumBins; ++B)
					{
						const bool bIn = B < NumBins && Under[B] < Line - Dip && BinX(B) > 0.12f * Length && BinX(B) < 0.92f * Length;
						if (bIn && Start < 0) { Start = B; }
						if (!bIn && Start >= 0)
						{
							if (B - Start > BestLen) { BestLen = B - Start; BestStart = Start; }
							Start = -1;
						}
					}
					UE_LOG(LogTemp, Log, TEXT("LDSViewModel: fore-end search for %s: line %.1f, dip run %d bins from %.1f cm"), *Row.ViewModel.ToString(), Line, BestLen, BestStart >= 0 ? BinX(BestStart) : -1.f);
					if (BestLen >= 3)
					{
						Fraction = BinX(BestStart + BestLen / 2) / Length;
					}
				}
				FString Profile;
				for (int32 B = 0; B < NumBins; B += 2) { Profile += Under[B] < 1e8f ? FString::Printf(TEXT(" %.0f:%.1f"), BinX(B), Under[B]) : TEXT(" -"); }
				UE_LOG(LogTemp, Log, TEXT("LDSViewModel: underside profile %s (cm along: z)%s"), *Row.ViewModel.ToString(), *Profile);
			}
			TArray<FVector> Slab;
			for (const FVector& V : Verts)
			{
				if (FMath::Abs(V.X / Length - Fraction) < 0.06f)
				{
					Slab.Add(V);
				}
			}
			float Side = 0.f, Bottom = -4.f;
			if (Slab.Num() > 8)
			{
				TArray<float> Sides, Heights;
				for (const FVector& V : Slab) { Sides.Add(V.Y); }
				Sides.Sort();
				Side = Sides[Sides.Num() / 2];
				for (const FVector& V : Slab) { if (FMath::Abs(V.Y - Side) < 6.f) { Heights.Add(V.Z); } }
				Heights.Sort();
				Bottom = Heights.Num() > 0 ? Heights[FMath::Min(Heights.Num() - 1, Heights.Num() / 33)] : -4.f;
			}
			const FVector PointRef = W.GetLocation() + Fwd * (Fraction * Length) + Right * Side + Up * Bottom;
			// The left palm lies up against the underside with the fingers across to the gun's right and curling up its far side, the index
			// finger toward the muzzle. Manny's left palm frame has X along the fingers, Y toward the index finger and Z out of the BACK of the
			// hand (derived from the reference pose), so: X = right, Y = muzzle, Z = down.
			const FQuat FrameRef = FRotationMatrix::MakeFromXY(Right, Fwd).ToQuat();
			const FQuat WInv = W.GetRotation().Inverse();
			SupWeaponBone = GunMesh->GetBoneIndex(TEXT("weapon"));
			SupLocal = WInv.RotateVector(PointRef - W.GetLocation());
			SupRotLocal = WInv * FrameRef;
			SupGunFrameLocal = WInv * GunQ;
			bSupportOk = SupWeaponBone != INDEX_NONE;
			UE_LOG(LogTemp, Log, TEXT("LDSViewModel: support point for %s: slab %d verts, along %.1f cm of %.1f, side %.1f, underside %.1f"), *Row.ViewModel.ToString(), Slab.Num(), Fraction * Length, Length, Side, Bottom);
		}
	}
	// anchored placement: the gun's own frame (any gun with weapon and muzzle bones) and the clip's barrel direction
	bAnchorOk = false;
	bAnchorPoseValid = false;
	MannyHandRBone = MannyMesh->GetBoneIndex(TEXT("hand_r"));
	if (Gun && !Row.IsMelee() && OldPalm[1].bOk && MannyPalm[1].bOk && MannyHandRBone != INDEX_NONE)
	{
		const FReferenceSkeleton& GRef = Gun->GetRefSkeleton();
		const int32 WeaponBone = GRef.FindBoneIndex(TEXT("weapon")), MuzzleBone = GRef.FindBoneIndex(TEXT("muzzle"));
		if (WeaponBone != INDEX_NONE && MuzzleBone != INDEX_NONE)
		{
			const FTransform W = FAnimationRuntime::GetComponentSpaceTransformRefPose(GRef, WeaponBone);
			const FVector Fwd = (FAnimationRuntime::GetComponentSpaceTransformRefPose(GRef, MuzzleBone).GetLocation() - W.GetLocation()).GetSafeNormal();
			AnchorGunFrameLocal = W.GetRotation().Inverse() * FRotationMatrix::MakeFromXZ(Fwd, FVector::UpVector).ToQuat();
			AnchorWeaponBone = GunMesh->GetBoneIndex(TEXT("weapon"));
			float A[3];
			ParseVec(bMannyPistol ? CVarMannyAimPistol.GetValueOnGameThread() : CVarMannyAimRifle.GetValueOnGameThread(), A, 3);
			AnchorAimE = FVector(A[0], A[1], A[2]).GetSafeNormal();
			if (AnchorAimE.IsNearlyZero()) { AnchorAimE = FVector(0.f, 1.f, 0.f); }
			bAnchorOk = AnchorWeaponBone != INDEX_NONE;
		}
	}
	UE_LOG(LogTemp, Log, TEXT("LDSViewModel: Manny arms for %s (%s clips), old palms %d%d, manny palms %d%d"), *Row.ViewModel.ToString(), Set,
		OldPalm[0].bOk, OldPalm[1].bOk, MannyPalm[0].bOk, MannyPalm[1].bOk);

	if (ULDSMannyAnimInstance* Anim = GetMannyAnim())
	{
		Anim->ResetLayers();
		Anim->PlayBase(MannyClips.FindRef(TEXT("idle")), 1.f, 0.f);
	}
}

void ULDSViewModelComponent::UpdateManny(float DeltaTime, float Hip)
{
	ULDSMannyAnimInstance* MA = GetMannyAnim();
	if (!MannyMesh || !MA || !GunMesh || !GunMesh->GetSkeletalMeshAsset())
	{
		return;
	}
	const FLDSWeaponRow& Row = Weapons->GetCurrentRow();
	if (bAnchorOk && CVarMannyAnchor.GetValueOnGameThread() != 0)
	{
		UpdateMannyAnchored(DeltaTime, Hip);
		return;
	}
	// melee and anything else on the per-hand solve: drawn as plain meshes too. The first-person projection moves vertices away from the
	// world positions the arm material masks skin by (the hands came out sleeve-brown), and tears geometry at the eye
	if (CVarMannyFpPrim.GetValueOnGameThread() == 0)
	{
		MannyMesh->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::None);
		GunMesh->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::None);
		if (UCameraComponent* Camera = Cast<UCameraComponent>(GetAttachParent()))
		{
			Camera->FirstPersonFieldOfView = Camera->FieldOfView;
		}
	}

	// the gun's clips first, so its hands are where this frame puts them
	GunMesh->TickAnimation(DeltaTime, false);
	GunMesh->RefreshBoneTransforms();

	// Manny's shoulders sit still beside the camera (scaled about it like the gun at the hip); the hands reach for the gun
	const float HipScale = Row.VmHipScale * CVarHipScale.GetValueOnGameThread() * Hip + (1.f - Hip);
	const float Scale = HipScale * CVarMannyScale.GetValueOnGameThread();
	float Sh[3];
	ParseVec(CVarMannyShoulder.GetValueOnGameThread(), Sh, 3);
	const FQuat MeshRot = FRotator(0.f, -90.f, 0.f).Quaternion();
	FVector Location = FVector(Sh[0], Sh[1], Sh[2]) * HipScale - MeshRot.RotateVector(MannyShoulderMesh) * Scale;
	FQuat Rotation = MeshRot;
	if (CVarOrbitDist.GetValueOnGameThread() > 0.f)
	{
		FVector Pivot(32.f, 6.f, -14.f);
		TArray<FString> P;
		CVarOrbitPivot.GetValueOnGameThread().ParseIntoArrayWS(P);
		if (P.Num() >= 3)
		{
			Pivot = FVector(FCString::Atof(*P[0]), FCString::Atof(*P[1]), FCString::Atof(*P[2]));
		}
		const FQuat Turn = FRotator(CVarOrbitPitch.GetValueOnGameThread(), CVarOrbitYaw.GetValueOnGameThread(), 0.f).Quaternion();
		Location = FVector(CVarOrbitDist.GetValueOnGameThread(), 0.f, 0.f) + Turn.RotateVector(Location - Pivot);
		Rotation = Turn * Rotation;
	}
	MannyMesh->SetRelativeLocationAndRotation(Location, Rotation);
	MannyMesh->SetRelativeScale3D(FVector(Scale));
	const FTransform MannyToWorld = MannyMesh->GetComponentTransform();

	const bool bBusy = false;
	const bool bSupportWanted = bSupportOk && CVarMannySupport.GetValueOnGameThread() != 0 && !Weapons->IsReloading() && GetWorld()->GetTimeSeconds() >= OpenUntil;
	SupportBlend = FMath::FInterpTo(SupportBlend, bSupportWanted ? 1.f : 0.f, DeltaTime, 8.f);
	MannyHandWeight = FMath::FInterpTo(MannyHandWeight, bBusy ? 0.f : CVarMannyHands.GetValueOnGameThread(), DeltaTime, 12.f);
	for (int32 Hand = 0; Hand < 2; ++Hand)
	{
		FLDSMannyHand& Out = MA->Hands[Hand];
		const FPalm& Old = OldPalm[Hand];
		const FPalm& Man = MannyPalm[Hand];
		if (!Old.bOk || !Man.bOk)
		{
			Out.Weight = 0.f;
			continue;
		}
		float Cv[6];
		ParseVec(Hand == 0 ? CVarMannyL.GetValueOnGameThread() : CVarMannyR.GetValueOnGameThread(), Cv, 6);
		const FVector Offset = Hand == 0 ? FVector(Row.MnLX + Cv[0], Row.MnLY + Cv[1], Row.MnLZ + Cv[2]) : FVector(Row.MnRX + Cv[0], Row.MnRY + Cv[1], Row.MnRZ + Cv[2]);
		const FRotator Turn = Hand == 0 ? FRotator(Row.MnLPitch + Cv[3], Row.MnLYaw + Cv[4], Row.MnLRoll + Cv[5]) : FRotator(Row.MnRPitch + Cv[3], Row.MnRYaw + Cv[4], Row.MnRRoll + Cv[5]);

		// the browser rig's hand, then its palm frame, in the world
		const FTransform OldHand = GunMesh->GetBoneTransform(Old.Bone);
		const FQuat OldRot = OldHand.GetRotation();
		FQuat FrameRot = OldRot * Old.Rotation;
		FVector FrameLoc = OldHand.GetLocation() + OldRot.RotateVector(Old.Location * OldHand.GetScale3D());
		if (Hand == 0 && bSupportOk)
		{
			// the support palm: under the fore-end, fingers across to the far side. Blends back to the clip's hand for reload, draw, inspect.
			const FTransform WB = GunMesh->GetBoneTransform(SupWeaponBone);
			const float GunScale = static_cast<float>(WB.GetScale3D().X);
			FVector SupLoc = WB.GetLocation() + WB.GetRotation().RotateVector(SupLocal * WB.GetScale3D());
			const FQuat GunAxes = WB.GetRotation() * SupGunFrameLocal;
			SupLoc += GunAxes.RotateVector(FVector(Offset.X, Offset.Y, Offset.Z - CVarMannySupThick.GetValueOnGameThread()) * GunScale);
			FQuat SupRot = WB.GetRotation() * SupRotLocal * Turn.Quaternion();
			if (CVarMannySupFlip.GetValueOnGameThread() != 0)
			{
				SupRot = SupRot * FQuat(FVector::XAxisVector, PI);
			}
			FrameLoc = FMath::Lerp(FrameLoc, SupLoc, SupportBlend);
			FrameRot = FQuat::Slerp(FrameRot, SupRot, SupportBlend).GetNormalized();
		}
		else
		{
			FrameLoc += FrameRot.RotateVector(Offset * OldHand.GetScale3D().X);
			FrameRot = FrameRot * Turn.Quaternion();
		}
		// Manny's hand bone puts his palm frame there
		const FQuat HandRot = FrameRot * Man.Rotation.Inverse();
		const FVector HandLoc = FrameLoc - HandRot.RotateVector(Man.Location * MannyToWorld.GetScale3D());
		Out.Location = MannyToWorld.InverseTransformPosition(HandLoc);
		Out.Rotation = MannyToWorld.InverseTransformRotation(HandRot);
		Out.Weight = MannyHandWeight;
		Out.Curl = Hand == 0 ? Row.MnLCurl + CVarMannyCurlL.GetValueOnGameThread() : Row.MnRCurl + CVarMannyCurlR.GetValueOnGameThread();
		if (Row.IsMelee())
		{
			Out.Curl += CVarMannyMeleeCurl.GetValueOnGameThread();
		}
	}
	MA->MannyArmBulk = CVarMannyArmBulk.GetValueOnGameThread();
	MA->MannyHandBulk = CVarMannyHandBulk.GetValueOnGameThread();
	MA->ThumbCurlAdd = CVarMannyThumb.GetValueOnGameThread();

	MannyMesh->TickAnimation(DeltaTime, false);
	MannyMesh->RefreshBoneTransforms();

	FeedMannyMaterial(true);
}

// Anchored Manny: Epic's authored clip poses both arms and every finger. Nothing about the right arm is solved; instead the whole
// mannequin is placed so its right palm sits on the gun's grip with the clip's barrel line along the gun's. Only the left arm reaches,
// and only its hand's position changes (to the fore-end), so the hand keeps Epic's grip.
void ULDSViewModelComponent::UpdateMannyAnchored(float DeltaTime, float Hip)
{
	ULDSMannyAnimInstance* MA = GetMannyAnim();
	const FLDSWeaponRow& Row = Weapons->GetCurrentRow();

	// gun and arms share one projection or the hands drift off the grip; see lds.vm.M.FpPrim
	const EFirstPersonPrimitiveType Prim = CVarMannyFpPrim.GetValueOnGameThread() != 0 ? EFirstPersonPrimitiveType::FirstPerson : EFirstPersonPrimitiveType::None;
	if (MannyMesh->FirstPersonPrimitiveType != Prim) { MannyMesh->SetFirstPersonPrimitiveType(Prim); }
	if (GunMesh->FirstPersonPrimitiveType != Prim) { GunMesh->SetFirstPersonPrimitiveType(Prim); }
	// first-person effects (the muzzle flash) still draw with the first-person FOV: match it to the world's so they sit on this gun
	if (UCameraComponent* Camera = Cast<UCameraComponent>(GetAttachParent()); Camera && Prim == EFirstPersonPrimitiveType::None)
	{
		Camera->FirstPersonFieldOfView = Camera->FieldOfView;
	}

	GunMesh->TickAnimation(DeltaTime, false);
	GunMesh->RefreshBoneTransforms();

	const float HipScale = Row.VmHipScale * CVarHipScale.GetValueOnGameThread() * Hip + (1.f - Hip);
	const float Scale = HipScale * CVarMannyScale.GetValueOnGameThread();

	// the gun: its frame, and the browser rig's right palm (which sits on the grip), in the world
	const FTransform WB = GunMesh->GetBoneTransform(AnchorWeaponBone);
	const FQuat GunAxes = WB.GetRotation() * AnchorGunFrameLocal;
	const FPalm& Old = OldPalm[1];
	const FTransform OldHand = GunMesh->GetBoneTransform(Old.Bone);
	FVector Grip = OldHand.GetLocation() + OldHand.GetRotation().RotateVector(Old.Location * OldHand.GetScale3D());
	float G[3];
	ParseVec(CVarMannyGripOff.GetValueOnGameThread(), G, 3);
	Grip += GunAxes.RotateVector(FVector(G[0], G[1], G[2]) * WB.GetScale3D().X);

	// Epic's right palm in Manny's component space, from the last evaluated pose (the clip's right hand hardly moves at idle)
	FVector PalmE(-17.f, 10.f, 140.f);
	if (bAnchorPoseValid)
	{
		const FTransform HR = MannyMesh->GetBoneTransform(MannyHandRBone, FTransform::Identity);
		PalmE = HR.GetLocation() + HR.GetRotation().RotateVector(MannyPalm[1].Location * HR.GetScale3D());
	}
	const FQuat FrameE = FRotationMatrix::MakeFromXZ(AnchorAimE, FVector::UpVector).ToQuat();
	float Tw[3];
	ParseVec(CVarMannyAimTwist.GetValueOnGameThread(), Tw, 3);
	const FQuat MannyRotA = (GunAxes * FRotator(Tw[0], Tw[1], Tw[2]).Quaternion() * FrameE.Inverse()).GetNormalized();

	// draw, reload and inspect: the gun rig spins and drops the gun. Hung on the gun, the whole mannequin would spin with it (arms sweeping across
	// the screen), so the body holds its idle place by the camera and the arms reach for the gun instead
	const bool bOpen = Weapons->IsReloading() || GetWorld()->GetTimeSeconds() < OpenUntil;
	OpenBlend = FMath::FInterpTo(OpenBlend, bOpen && CVarMannyFreeze.GetValueOnGameThread() != 0 ? 1.f : 0.f, DeltaTime, 10.f);
	const bool bIdle = OpenBlend < 0.01f;
	if (bIdle)
	{
		PalmEIdle = PalmE;   // the last pose had no right-hand IK in it
	}
	const FVector MannyLocA = Grip - MannyRotA.RotateVector(PalmEIdle * Scale);
	const FTransform Cam = GetAttachParent() ? GetAttachParent()->GetComponentTransform() : GetComponentTransform();
	FVector MannyLoc = MannyLocA;
	FQuat MannyRot = MannyRotA;
	if (bIdle)
	{
		MannyRelCam = FTransform(MannyRotA, MannyLocA).GetRelativeTransform(FTransform(Cam.GetRotation(), Cam.GetLocation()));
		bMannyRelValid = true;
		if (bAnchorPoseValid)
		{
			RightRelGun = (GunAxes.Inverse() * MannyRotA * MannyMesh->GetBoneTransform(MannyHandRBone, FTransform::Identity).GetRotation()).GetNormalized();
		}
	}
	else if (bMannyRelValid)
	{
		const FTransform Frozen = MannyRelCam * FTransform(Cam.GetRotation(), Cam.GetLocation());
		MannyLoc = FMath::Lerp(MannyLocA, Frozen.GetLocation(), OpenBlend);
		MannyRot = FQuat::Slerp(MannyRotA, Frozen.GetRotation(), OpenBlend).GetNormalized();
	}
	MannyMesh->SetWorldLocationAndRotation(MannyLoc, MannyRot);
	MannyMesh->SetRelativeScale3D(FVector(Scale));
	const FTransform MannyToWorld = MannyMesh->GetComponentTransform();

	// the left hand: Epic's hand, slid to the fore-end (blends back to the clip's own hand for reload, draw and inspect)
	const bool bSupportWanted = bSupportOk && !bMannyPistol && CVarMannySupport.GetValueOnGameThread() != 0 && !Weapons->IsReloading() && GetWorld()->GetTimeSeconds() >= OpenUntil;
	SupportBlend = FMath::FInterpTo(SupportBlend, bSupportWanted ? 1.f : 0.f, DeltaTime, 8.f);
	MannyHandWeight = FMath::FInterpTo(MannyHandWeight, CVarMannyHands.GetValueOnGameThread(), DeltaTime, 12.f);
	FLDSMannyHand& L = MA->Hands[0];
	L = FLDSMannyHand();
	// the gun rig's own left palm: on the fore-end at idle, on the magazine or the pump during its reload and draw clips
	FVector OldL = FVector::ZeroVector;
	if (OldPalm[0].bOk)
	{
		const FTransform OH = GunMesh->GetBoneTransform(OldPalm[0].Bone);
		OldL = OH.GetLocation() + OH.GetRotation().RotateVector(OldPalm[0].Location * OH.GetScale3D());
	}
	const bool bFollowOld = OldPalm[0].bOk && OpenBlend > 0.001f;
	if (bFollowOld && !(bSupportOk && SupportBlend > 0.001f))
	{
		L.Location = MannyToWorld.InverseTransformPosition(OldL);
		L.bKeepRotation = true;
		L.PalmLocal = MannyPalm[0].Location;
		L.Weight = OpenBlend * MannyHandWeight;
		L.Curl = CVarMannyAnchorCurlL.GetValueOnGameThread() * 0.6f * OpenBlend;   // a working hand, not a flat one
	}
	if (bSupportOk && SupportBlend > 0.001f)
	{
		const float GunScale = static_cast<float>(WB.GetScale3D().X);
		float Cv[6];
		ParseVec(CVarMannyL.GetValueOnGameThread(), Cv, 6);
		FVector SupLoc = WB.GetLocation() + WB.GetRotation().RotateVector(SupLocal * WB.GetScale3D());
		SupLoc += GunAxes.RotateVector(FVector(Cv[0], Cv[1], Cv[2] - CVarMannySupThick.GetValueOnGameThread()) * GunScale);
		// a human support hand stays within a forearm's reach of the grip, whatever the geometry search found
		const FVector Muzzle = GunAxes.GetAxisX();
		const float Along = static_cast<float>(FVector::DotProduct(SupLoc - Grip, Muzzle));
		const float Reach = CVarMannySupReach.GetValueOnGameThread() * GunScale;
		if (Along > Reach)
		{
			SupLoc -= Muzzle * (Along - Reach);
		}
		// under the bore, not beside it: rails and sling studs pull the geometry search's side estimate off the centre line
		const FVector Side = GunAxes.GetAxisY();
		SupLoc -= Side * FVector::DotProduct(SupLoc - WB.GetLocation(), Side);
		L.Location = MannyToWorld.InverseTransformPosition(bFollowOld ? FMath::Lerp(SupLoc, OldL, OpenBlend) : SupLoc);
		L.bKeepRotation = true;
		L.PalmLocal = MannyPalm[0].Location;
		L.Weight = (bFollowOld ? FMath::Max(SupportBlend, OpenBlend) : SupportBlend) * MannyHandWeight;
		L.Curl = CVarMannyAnchorCurlL.GetValueOnGameThread() * FMath::Max(SupportBlend, bFollowOld ? 0.6f * OpenBlend : 0.f);
		// roll about the barrel, expressed in Manny's component space
		const FVector MuzzleC = MannyRot.Inverse().RotateVector(Muzzle);
		L.ExtraRotation = FQuat(MuzzleC, FMath::DegreesToRadians(CVarMannyRollL.GetValueOnGameThread() * SupportBlend));
	}
	// right hand: on the grip by IK while the body is held still, turned as it was on the gun at idle
	FLDSMannyHand& R = MA->Hands[1];
	R = FLDSMannyHand();
	if (!bIdle && bMannyRelValid)
	{
		const FQuat WantW = (GunAxes * RightRelGun).GetNormalized();
		R.Location = MannyToWorld.InverseTransformPosition(Grip - WantW.RotateVector(MannyPalm[1].Location * Scale));
		R.Rotation = (MannyRot.Inverse() * WantW).GetNormalized();
		R.Weight = OpenBlend;
	}
	if (bMannyPistol)
	{
		// slimmer grips than Epic's pistol: close both hands a little (curl needs no IK weight)
		L.Curl = FMath::Max(L.Curl, CVarMannyPistolCurlL.GetValueOnGameThread() * (1.f - OpenBlend));
		R.Curl = CVarMannyPistolCurlR.GetValueOnGameThread() * (1.f - OpenBlend);
	}
	MA->MannyArmBulk = CVarMannyAnchorBulk.GetValueOnGameThread();
	MA->MannyHandBulk = CVarMannyHandBulk.GetValueOnGameThread();
	MA->ThumbCurlAdd = 0.f;
	float Tl[3];
	ParseVec(CVarMannyThumbL.GetValueOnGameThread(), Tl, 3);
	MA->ThumbBaseL = FRotator(Tl[0], Tl[1], Tl[2]) * SupportBlend;

	MannyMesh->TickAnimation(DeltaTime, false);
	MannyMesh->RefreshBoneTransforms();
	bAnchorPoseValid = true;
	FeedMannyMaterial(false);
}

void ULDSViewModelComponent::FeedMannyMaterial(bool bCutBody)
{
	// the arm material works in world space: where each hand is and which way its forearm points (skin starts at the wrist), and Manny's own frame
	// (the torso, neck, head and legs are cut away by where they are in that frame)
	if (MannyMIDs.Num() > 0)
	{
		const FTransform MT = MannyMesh->GetComponentTransform();
		auto Param = [this](FName Name, const FVector& V)
		{
			for (UMaterialInstanceDynamic* M : MannyMIDs) { if (M) { M->SetVectorParameterValue(Name, FLinearColor(static_cast<float>(V.X), static_cast<float>(V.Y), static_cast<float>(V.Z), 0.f)); } }
		};
		for (int32 Hand = 0; Hand < 2; ++Hand)
		{
			const TCHAR* Side = Hand == 0 ? TEXT("l") : TEXT("r");
			const FVector H = MannyMesh->GetBoneLocation(FName(*FString::Printf(TEXT("hand_%s"), Side)), EBoneSpaces::WorldSpace);
			const FVector E = MannyMesh->GetBoneLocation(FName(*FString::Printf(TEXT("lowerarm_%s"), Side)), EBoneSpaces::WorldSpace);
			Param(Hand == 0 ? TEXT("HandL") : TEXT("HandR"), H);
			Param(Hand == 0 ? TEXT("AxisL") : TEXT("AxisR"), (H - E).GetSafeNormal());
		}
		// the material drops whatever sits in front of Manny's chest (the procedural rig keeps the arms out of that box). Epic's clip crosses the
		// left arm through it, so the anchored rig moves the box's origin far behind the mannequin: nothing falls inside, nothing is cut
		Param(TEXT("BodyO"), bCutBody ? MT.GetLocation() : MT.GetLocation() - MT.GetUnitAxis(EAxis::Y) * 1.0e5);
		Param(TEXT("BodyX"), MT.GetUnitAxis(EAxis::X));
		Param(TEXT("BodyY"), MT.GetUnitAxis(EAxis::Y));
		Param(TEXT("BodyZ"), MT.GetUnitAxis(EAxis::Z));
		for (UMaterialInstanceDynamic* M : MannyMIDs) { if (M) { M->SetScalarParameterValue(TEXT("BodyScale"), static_cast<float>(MT.GetScale3D().X)); } }
		for (const auto& [CVar, ParamName] : { TPair<FString, const TCHAR*>(CVarMannyCloth.GetValueOnGameThread(), TEXT("ClothColor")), TPair<FString, const TCHAR*>(CVarMannySkin.GetValueOnGameThread(), TEXT("SkinColor")) })
		{
			if (!CVar.IsEmpty())
			{
				float RGB[3];
				ParseVec(CVar, RGB, 3);
				Param(ParamName, FVector(RGB[0], RGB[1], RGB[2]));
			}
		}
		const float NearCut = bCutBody ? 0.f : CVarMannyNearCut.GetValueOnGameThread();
		for (UMaterialInstanceDynamic* M : MannyMIDs) { if (M) { M->SetScalarParameterValue(TEXT("NearCut"), NearCut); } }
	}
}
