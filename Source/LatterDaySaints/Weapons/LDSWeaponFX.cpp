#include "Weapons/LDSWeaponFX.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Abilities/LDSGameplayTags.h"
#include "Audio/LDSSound.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "EngineUtils.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Landscape.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Weapons/LDSViewModelComponent.h"
#include "Weapons/LDSWeaponTypes.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDSFX, Log, All);

namespace LDSWFXPriv
{
	// Sprite budget: 420 additive-ish (procedural 276 + fireball 24 + lick 120) and 260 translucent (procedural 120 + smoke 100 + dust 40).
	constexpr int32 LayerCaps[] = { 276, 120, 24, 120, 100, 40 };
	constexpr int32 CasingCap = 24;
	constexpr int32 LightCap = 8;
	constexpr int32 DecalCap = 40;
	constexpr int32 FireCap = 5;
	constexpr int32 NumCustom = 11;      // 0-2 colour, 3 alpha, 4 hardness, 5 shape / sheet, 6 frame, 7-9 sun in sprite space, 10 sun visibility
	constexpr int32 NumMuzzleCustom = 6;

	TAutoConsoleVariable<float> CVarFxQuality(TEXT("lds.fx.Quality"), 1.f,
		TEXT("Scales the optional weapon effect particle counts (0.5 = half). Hard caps still apply."));
	TAutoConsoleVariable<float> CVarFlashHold(TEXT("lds.fx.FlashHold"), 1.f, TEXT("Multiplies how long muzzle flashes stay up (for screenshots)."));
	TAutoConsoleVariable<int32> CVarFxLights(TEXT("lds.fx.Lights"), 1, TEXT("0 turns off the short point lights of muzzle flashes and explosions."));
	TAutoConsoleVariable<int32> CVarFxDecals(TEXT("lds.fx.Decals"), 1, TEXT("0 turns off bullet hole, blood and scorch decals."));

	FLinearColor Hex(uint32 Rgb, float Mul = 1.f)
	{
		FLinearColor C = FLinearColor::FromSRGBColor(FColor((Rgb >> 16) & 255, (Rgb >> 8) & 255, Rgb & 255));
		C.R *= Mul; C.G *= Mul; C.B *= Mul;
		return C;
	}
	float Rnd(float K) { return FMath::FRandRange(-K, K); }
	float Rf() { return FMath::FRand(); }
	float LickShape() { return LDSFXShape::Lick + FMath::FRand() * 0.98f; }
	FVector RndV(float K) { return FVector(Rnd(K), Rnd(K), Rnd(K)); }

	FTransform Hidden(const FVector& Where)
	{
		return FTransform(FQuat::Identity, Where, FVector(0.0001f));
	}

	FQuat Facing(const FVector& ToCam, const FVector& Along, float Roll)
	{
		FVector X = Along;
		if (X.IsNearlyZero() || FMath::Abs(FVector::DotProduct(X.GetSafeNormal(), ToCam)) > 0.995f)
		{
			X = FMath::Abs(ToCam.Z) > 0.95f ? FVector::ForwardVector : FVector::UpVector;
		}
		FQuat Q = FRotationMatrix::MakeFromZX(ToCam, X).ToQuat();
		if (Roll != 0.f)
		{
			Q = Q * FQuat(FVector::ZAxisVector, Roll);
		}
		return Q;
	}

	UMaterialInterface* LoadMat(const TCHAR* Path)
	{
		return LoadObject<UMaterialInterface>(nullptr, Path);
	}
}
using namespace LDSWFXPriv;

// ------------------------------------------------------------------------------------------------ camera shake

void ULDSExplosionShakePattern::GetShakePatternInfoImpl(FCameraShakeInfo& OutInfo) const
{
	OutInfo.Duration = FCameraShakeDuration(Duration);
	OutInfo.BlendIn = 0.02f;
	OutInfo.BlendOut = 0.3f;
}

void ULDSExplosionShakePattern::StartShakePatternImpl(const FCameraShakePatternStartParams& Params)
{
	Elapsed = 0.f;
	Seed = FMath::FRand() * 100.f;
}

void ULDSExplosionShakePattern::UpdateShakePatternImpl(const FCameraShakePatternUpdateParams& Params, FCameraShakePatternUpdateResult& OutResult)
{
	Elapsed += Params.DeltaTime;
	const float A = FMath::Square(1.f - FMath::Clamp(Elapsed / Duration, 0.f, 1.f));
	const float T = Elapsed * 34.f;
	OutResult.Rotation = FRotator(FMath::Sin(T + Seed) * 1.5f * A, FMath::Sin(T * 1.27f + Seed * 2.f) * 1.1f * A, FMath::Sin(T * 0.73f + Seed * 3.f) * 1.7f * A);
	OutResult.Location = FVector(FMath::Sin(T * 0.6f + Seed) * 1.5f * A, FMath::Sin(T * 1.1f + Seed * 5.f) * 2.f * A, FMath::Sin(T * 0.9f + Seed * 7.f) * 2.5f * A);
	OutResult.ApplyScale(Params.GetTotalScale());
}

ULDSExplosionShake::ULDSExplosionShake(const FObjectInitializer& Init)
	: Super(Init)
{
	SetRootShakePattern(CreateDefaultSubobject<ULDSExplosionShakePattern>(TEXT("Pattern")));
}

// ------------------------------------------------------------------------------------------------ view model flash

ULDSMuzzleFlash::ULDSMuzzleFlash()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;   // after the view model's animation, so the flash sits on this frame's muzzle
}

void ULDSMuzzleFlash::EnsureParts()
{
	AActor* Owner = GetOwner();
	if (!Owner || !Owner->GetRootComponent())
	{
		return;
	}
	if (!Quads)
	{
		UMaterialInterface* Mat = LoadMat(TEXT("/Game/FX/M_FX_Add.M_FX_Add"));
		UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
		if (!Mat || !Plane)
		{
			return;
		}
		Quads = NewObject<UInstancedStaticMeshComponent>(Owner, TEXT("MuzzleFlashQuads"));
		Quads->SetStaticMesh(Plane);
		Quads->SetMaterial(0, Mat);
		Quads->SetNumCustomDataFloats(NumMuzzleCustom);
		Quads->SetMobility(EComponentMobility::Movable);
		Quads->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Quads->SetCastShadow(false);
		Quads->bReceivesDecals = false;
		Quads->bNeverDistanceCull = true;
		Quads->SetOnlyOwnerSee(true);
		Quads->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
		Quads->SetupAttachment(Owner->GetRootComponent());
		Quads->RegisterComponent();
		TArray<FTransform> Init;
		Init.Init(Hidden(Owner->GetActorLocation()), 3);
		Quads->AddInstances(Init, false, true);
		Quads->SetVisibility(false);
	}
	if (!Light)
	{
		Light = NewObject<UPointLightComponent>(Owner, TEXT("MuzzleFlashLight"));
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetCastShadows(false);
		Light->SetVolumetricScatteringIntensity(0.f);
		Light->SetAffectTranslucentLighting(false);
		Light->SetAttenuationRadius(450.f);
		Light->SetIntensity(0.f);
		Light->SetupAttachment(Owner->GetRootComponent());
		Light->RegisterComponent();
		Light->SetVisibility(false);
	}
}

FVector ULDSMuzzleFlash::GetMuzzleWorld() const
{
	const AActor* Owner = GetOwner();
	if (const ULDSViewModelComponent* VM = Owner ? Owner->FindComponentByClass<ULDSViewModelComponent>() : nullptr)
	{
		FTransform T;
		if (VM->GetGunSocketTransform(TEXT("muzzle"), T))
		{
			return T.GetLocation();
		}
	}
	FVector Loc; FRotator Rot;
	if (const APawn* Pawn = Cast<APawn>(Owner))
	{
		Pawn->GetActorEyesViewPoint(Loc, Rot);
		return Loc + Rot.Vector() * 60.f;
	}
	return Owner ? Owner->GetActorLocation() : FVector::ZeroVector;
}

FVector ULDSMuzzleFlash::GetMuzzleForward() const
{
	FVector Loc; FRotator Rot = FRotator::ZeroRotator;
	if (const APawn* Pawn = Cast<APawn>(GetOwner()))
	{
		Pawn->GetActorEyesViewPoint(Loc, Rot);
	}
	return Rot.Vector();
}

void ULDSMuzzleFlash::Fire(const FLDSFlashStyle& InStyle, float InScale)
{
	EnsureParts();
	if (!Quads)
	{
		return;
	}
	Style = InStyle;
	LightDuration = Style.Duration;
	Style.Duration *= FMath::Max(0.1f, CVarFlashHold.GetValueOnGameThread());
	Scale = InScale;
	Age = 0.f;
	Roll = Rf() * UE_TWO_PI;
	PlumeRoll = Rf() * UE_PI;
	bActive = true;
	Quads->SetVisibility(true);
	if (Light && CVarFxLights.GetValueOnGameThread() > 0)
	{
		Light->SetLightColor(Style.Tint);
		Light->SetIntensity(Style.Light * 0.3f * Scale);
		Light->SetVisibility(true);
	}
	SetComponentTickEnabled(true);
	TickComponent(0.f, LEVELTICK_All, nullptr);
}

void ULDSMuzzleFlash::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bActive || !Quads)
	{
		return;
	}
	Age += DeltaTime;
	const float K = Age / FMath::Max(Style.Duration, 0.01f);
	if (K >= 1.f)
	{
		bActive = false;
		Quads->SetVisibility(false);
		if (Light) { Light->SetVisibility(false); Light->SetIntensity(0.f); }
		SetComponentTickEnabled(false);
		return;
	}
	const FVector Muzzle = GetMuzzleWorld();
	const FVector Fwd = GetMuzzleForward();
	APlayerController* PC = Cast<APlayerController>(Cast<APawn>(GetOwner()) ? Cast<APawn>(GetOwner())->GetController() : nullptr);
	const FVector Cam = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : Muzzle - Fwd * 50.f;
	const FVector ToCam = (Cam - Muzzle).GetSafeNormal();
	const float Fade = 1.f - K * K;
	const float S = Style.Size * Scale * (0.8f + 0.4f * Rf());

	TArray<FTransform> Xf;
	Xf.SetNum(3);
	Xf[0] = FTransform(Facing(ToCam, FVector::UpVector, Roll), Muzzle, FVector(S / 100.f * (1.f + K * 0.4f)));
	Xf[1] = FTransform(Facing(ToCam, FVector::UpVector, Roll), Muzzle, FVector(S * 0.55f / 100.f));
	const float PL = Style.PlumeLength * Scale * (0.7f + 0.6f * Rf());
	const float PlumeDot = FMath::Abs(FVector::DotProduct(Fwd, ToCam));
	const float PlumeEff = FMath::Max(PL * FMath::Sqrt(FMath::Max(0.f, 1.f - PlumeDot * PlumeDot)), S * 0.5f);
	Xf[2] = FTransform(Facing(ToCam, Fwd, 0.f), Muzzle + Fwd * PL * 0.5f, FVector(PlumeEff / 100.f, S * 0.5f / 100.f, 1.f));
	Quads->BatchUpdateInstancesTransforms(0, Xf, true, true, true);

	const FLinearColor Tint = Style.Tint;
	const FLinearColor Hot = Style.Hot;
	const float D0[] = { Tint.R * 2.f, Tint.G * 2.f, Tint.B * 2.f, Fade, 1.4f, LDSFXShape::Star,
		Hot.R * 3.f, Hot.G * 3.f, Hot.B * 3.f, Fade, 2.2f, LDSFXShape::Dot,
		Tint.R * 1.6f, Tint.G * 1.6f, Tint.B * 1.6f, Fade * 0.9f, 1.4f, LDSFXShape::Line };
	Quads->SetCustomData(0, 2, MakeArrayView(D0), true);

	if (Light && Light->IsVisible())
	{
		Light->SetWorldLocation(Muzzle + Fwd * 18.f);
		const float LK = FMath::Clamp(1.f - Age / FMath::Max(LightDuration, 0.01f), 0.f, 1.f);
		Light->SetIntensity(Style.Light * 0.3f * Scale * LK * LK);
	}
}

void ULDSMuzzleFlash::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Quads) { Quads->DestroyComponent(); Quads = nullptr; }
	if (Light) { Light->DestroyComponent(); Light = nullptr; }
	Super::EndPlay(Reason);
}

// ------------------------------------------------------------------------------------------------ the subsystem

ULDSWeaponFX* ULDSWeaponFX::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<ULDSWeaponFX>() : nullptr;
}

bool ULDSWeaponFX::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && World->GetNetMode() != NM_DedicatedServer && Super::ShouldCreateSubsystem(Outer);
}

TStatId ULDSWeaponFX::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULDSWeaponFX, STATGROUP_Tickables);
}

void ULDSWeaponFX::Deinitialize()
{
	if (Holder)
	{
		Holder->Destroy();
		Holder = nullptr;
	}
	Super::Deinitialize();
}

void ULDSWeaponFX::MakeLayer(FLayer& L, UMaterialInterface* Mat, int32 Count, int32 SortPriority)
{
	UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	UInstancedStaticMeshComponent* Ism = NewObject<UInstancedStaticMeshComponent>(Holder);
	Ism->SetStaticMesh(Plane);
	Ism->SetMaterial(0, Mat);
	Ism->SetNumCustomDataFloats(NumCustom);
	Ism->SetMobility(EComponentMobility::Movable);
	Ism->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ism->SetCastShadow(false);
	Ism->bReceivesDecals = false;
	Ism->bNeverDistanceCull = true;
	Ism->SetGenerateOverlapEvents(false);
	Ism->SetCanEverAffectNavigation(false);
	Ism->bAffectDistanceFieldLighting = false;
	Ism->bAffectDynamicIndirectLighting = false;
	Ism->SetupAttachment(Holder->GetRootComponent());
	Ism->RegisterComponent();
	TArray<FTransform> Init;
	Init.Init(Hidden(FVector::ZeroVector), Count);
	Ism->AddInstances(Init, false, true);
	Ism->SetTranslucentSortPriority(SortPriority);
	L.Ism = Ism;
	L.Pool.SetNum(Count);
	L.Xf = Init;
	L.Data.Init(0.f, Count * NumCustom);
}

void ULDSWeaponFX::EnsureReady()
{
	if (IsReady() || bTried)
	{
		return;
	}
	bTried = true;
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FxMpc = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/FX/MPC_FX.MPC_FX"));
	AddMat = LoadMat(TEXT("/Game/FX/M_FX_Add.M_FX_Add"));
	AlphaMat = LoadMat(TEXT("/Game/FX/M_FX_Alpha.M_FX_Alpha"));
	LitMat = LoadMat(TEXT("/Game/FX/M_FX_Lit.M_FX_Lit"));
	DecalMat = LoadMat(TEXT("/Game/FX/M_FX_Decal.M_FX_Decal"));
	if (!AddMat || !AlphaMat)
	{
		UE_LOG(LogLDSFX, Warning, TEXT("Weapon effect materials missing under /Game/FX: run tools/unreal/build_fx_assets.py"));
		return;
	}
	FActorSpawnParameters SP;
	SP.ObjectFlags |= RF_Transient;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Holder = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SP);
	if (!Holder)
	{
		return;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("FXRoot"));
	Holder->SetRootComponent(Root);
	Root->SetMobility(EComponentMobility::Movable);
	Root->RegisterComponent();
	Holder->SetActorEnableCollision(false);

	// draw order (translucent sort priority): smoke and dust at the back, then procedural translucent, then fire on top
	MakeLayer(Layers[LayerAdd], AddMat, LayerCaps[LayerAdd], 4);
	MakeLayer(Layers[LayerAlpha], AlphaMat, LayerCaps[LayerAlpha], 2);
	static const TCHAR* FlipPaths[LDSFlip::Count] = { TEXT("/Game/FX/M_FX_FB_Fireball.M_FX_FB_Fireball"), TEXT("/Game/FX/M_FX_FB_Lick.M_FX_FB_Lick"),
		TEXT("/Game/FX/M_FX_FB_Smoke.M_FX_FB_Smoke"), TEXT("/Game/FX/M_FX_FB_Dust.M_FX_FB_Dust") };
	static const int32 FlipSort[LDSFlip::Count] = { 5, 5, 0, 1 };
	for (int32 i = 0; i < LDSFlip::Count; ++i)
	{
		if (UMaterialInterface* FM = LoadMat(FlipPaths[i]))
		{
			MakeLayer(Layers[LayerFireball + i], FM, LayerCaps[LayerFireball + i], FlipSort[i]);
		}
		else
		{
			UE_LOG(LogLDSFX, Warning, TEXT("Flipbook material %s missing: that effect falls back to the procedural sprite"), FlipPaths[i]);
		}
	}

	// casings: a cylinder per brass or shell, tinted by custom data
	if (LitMat)
	{
		if (UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")))
		{
			UMaterialInstanceDynamic* BrassMat = UMaterialInstanceDynamic::Create(LitMat, Holder);
			BrassMat->SetScalarParameterValue(TEXT("Metallic"), 0.85f);
			BrassMat->SetScalarParameterValue(TEXT("Roughness"), 0.32f);
			BrassMat->SetVectorParameterValue(TEXT("Color"), FLinearColor::White);
			CasingIsm = NewObject<UInstancedStaticMeshComponent>(Holder, TEXT("Casings"));
			CasingIsm->SetStaticMesh(Cyl);
			CasingIsm->SetMaterial(0, BrassMat);
			CasingIsm->SetNumCustomDataFloats(3);
			CasingIsm->SetMobility(EComponentMobility::Movable);
			CasingIsm->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			CasingIsm->SetCastShadow(false);
			CasingIsm->bNeverDistanceCull = true;
			CasingIsm->SetupAttachment(Root);
			CasingIsm->RegisterComponent();
			TArray<FTransform> Init;
			Init.Init(Hidden(FVector::ZeroVector), CasingCap);
			CasingIsm->AddInstances(Init, false, true);
			Casings.SetNum(CasingCap);
		}
	}

	for (int32 i = 0; i < LightCap; ++i)
	{
		UPointLightComponent* L = NewObject<UPointLightComponent>(Holder);
		L->SetMobility(EComponentMobility::Movable);
		L->SetIntensityUnits(ELightUnits::Candelas);
		L->SetCastShadows(false);
		L->SetVolumetricScatteringIntensity(0.f);
		L->SetAffectTranslucentLighting(false);
		L->SetIntensity(0.f);
		L->SetupAttachment(Root);
		L->RegisterComponent();
		L->SetVisibility(false);
		FLight Entry;
		Entry.Comp = L;
		Lights.Add(Entry);
	}

	if (DecalMat)
	{
		for (int32 i = 0; i < DecalCap; ++i)
		{
			UDecalComponent* D = NewObject<UDecalComponent>(Holder);
			UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(DecalMat, Holder);
			D->SetDecalMaterial(Mid);
			D->SetMobility(EComponentMobility::Movable);
			D->SetupAttachment(Root);
			D->RegisterComponent();
			D->SetVisibility(false);
			FDecal Entry;
			Entry.Comp = D;
			Entry.Mat = Mid;
			Decals.Add(Entry);
		}
	}
	Fires.SetNum(FireCap);
	UE_LOG(LogLDSFX, Log, TEXT("Weapon FX ready: %d additive, %d translucent sprites, %d casings, %d lights, %d decals"),
		LayerCaps[LayerAdd] + LayerCaps[LayerFireball] + LayerCaps[LayerLick], LayerCaps[LayerAlpha] + LayerCaps[LayerSmoke] + LayerCaps[LayerDust], Casings.Num(), Lights.Num(), Decals.Num());
}

FVector ULDSWeaponFX::CameraLocation() const
{
	if (const UWorld* World = GetWorld())
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (const APlayerController* PC = It->Get())
			{
				if (PC->IsLocalController() && PC->PlayerCameraManager)
				{
					return PC->PlayerCameraManager->GetCameraLocation();
				}
			}
		}
	}
	return LastCam;
}

void ULDSWeaponFX::Emit(const FLDSEmit& P)
{
	EnsureReady();
	if (!IsReady())
	{
		return;
	}
	int32 Li = P.bAdd ? LayerAdd : LayerAlpha;
	const bool bFlip = P.Flip > 0 && P.Flip <= LDSFlip::Count && Layers[LayerFireball + P.Flip - 1].Ism;
	if (bFlip)
	{
		Li = LayerFireball + P.Flip - 1;
	}
	FLayer& L = Layers[Li];
	FParticle& Slot = L.Pool[L.Cursor];
	L.Cursor = (L.Cursor + 1) % L.Pool.Num();
	Slot.E = P;
	if (!bFlip)
	{
		Slot.E.Flip = 0;
		if (P.Flip == LDSFlip::Lick) { Slot.E.Shape = LickShape(); }
	}
	Slot.Age = -FMath::Max(0.f, P.Delay);
	Slot.bAlive = true;
	Slot.Roll = Rf() * UE_TWO_PI;
	Slot.Phase = Rf() * 100.f;
	Slot.Mirror = Rf() < 0.5f ? 1.f : -1.f;
	if (P.Flip == LDSFlip::Dust) { Slot.Roll = Rnd(0.12f); }   // a ground burst stays flat
	Slot.SunVis = 1.f;
	if (bFlip && (P.Flip == LDSFlip::Smoke || P.Flip == LDSFlip::Dust))
	{
		// shade the puff when something stands between it and the sun (woods, a wall): one trace per puff
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LDSFXSun), false);
		Slot.SunVis = bSunUp && !GetWorld()->LineTraceTestByChannel(P.Pos + SunDir * 25.f, P.Pos + SunDir * 3500.f, ECC_Visibility, Q) ? 1.f : 0.f;
	}
}

void ULDSWeaponFX::Streak(const FVector& A, const FVector& B, float Life, float Width, float Length, const FLinearColor& Tint, float Intensity, bool bTravel)
{
	const FVector D = (B - A).GetSafeNormal();
	const float Dist = FVector::Dist(A, B);
	FLDSEmit E;
	E.Shape = LDSFXShape::Line;
	E.Hardness = 1.4f;
	E.Color0 = E.Color1 = FLinearColor(Tint.R * Intensity, Tint.G * Intensity, Tint.B * Intensity);
	E.Size0 = E.Size1 = Width;
	E.Drag = 0.f;
	E.Alpha = 1.f;
	if (bTravel)
	{
		const float Len = FMath::Min(Length, Dist);
		const float Speed = FMath::Max(1.f, (Dist - Len) / FMath::Max(Life, 0.01f));
		E.Length = Len;
		E.Pos = A + D * Len * 0.5f;
		E.Vel = D * Speed;
		E.Life = FMath::Max(0.02f, (Dist - Len) / Speed);
		E.Size1 = Width;
	}
	else
	{
		E.Length = Dist;
		E.Pos = (A + B) * 0.5f;
		E.Vel = D * 0.01f;
		E.Life = Life;
	}
	Emit(E);
}

// ------------------------------------------------------------------------------------------------ per frame

void ULDSWeaponFX::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!IsReady())
	{
		return;
	}
	const float Dt = FMath::Min(DeltaTime, 0.05f);
	const FVector Cam = CameraLocation();
	LastCam = Cam;
	Quality = FMath::Clamp(CVarFxQuality.GetValueOnGameThread(), 0.1f, 1.5f);
	UpdateSun();
	TickFires(Dt);
	if (HoldUntil > GetWorld()->GetTimeSeconds() && GetWorld()->GetTimeSeconds() >= HoldNext)
	{
		HoldNext = GetWorld()->GetTimeSeconds() + 0.05;
		FlameStream(HoldMuzzle, HoldDir, 900.f, false, false, HoldMuzzle + HoldDir * 900.f, FVector::UpVector);
	}
	for (FLayer& L : Layers)
	{
		if (L.Ism)
		{
			TickLayer(L, Dt, Cam);
		}
	}
	TickCasings(Dt);
	TickLights(Dt);
	TickDecals();
}

void ULDSWeaponFX::UpdateSun()
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < NextSunCheck)
	{
		return;
	}
	NextSunCheck = Now + 0.4;
	FLinearColor Col = FLinearColor::Black;
	bool bFound = false;
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
	{
		UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(It->GetLightComponent());
		if (!L || !L->IsVisible() || L->Intensity < 0.01f || (L->IsUsedAsAtmosphereSunLight() && L->GetAtmosphereSunLightIndex() != 0))
		{
			continue;
		}
		const FVector Dir = -L->GetComponentRotation().Vector();
		if (!bFound || L->IsUsedAsAtmosphereSunLight())
		{
			SunDir = Dir.GetSafeNormal();
			const FLinearColor LC = L->GetLightColor();
			const float Mx = FMath::Max3(LC.R, LC.G, LC.B);
			Col = Mx > 0.001f ? FLinearColor(LC.R / Mx, LC.G / Mx, LC.B / Mx) : FLinearColor::White;
			bFound = true;
		}
	}
	bSunUp = bFound && SunDir.Z > -0.05f;
	if (FxMpc)
	{
		const float Up = bSunUp ? FMath::Clamp(SunDir.Z * 6.f + 0.25f, 0.f, 1.f) : 0.f;   // dims toward the horizon
		UKismetMaterialLibrary::SetVectorParameterValue(this, FxMpc, TEXT("SunColor"), FLinearColor(Col.R * Up, Col.G * Up, Col.B * Up, 1.f));
	}
}

void ULDSWeaponFX::TickLayer(FLayer& L, float Dt, FVector Cam)
{
	int32 Live = 0;
	const int32 N = L.Pool.Num();
	for (int32 i = 0; i < N; ++i)
	{
		FParticle& P = L.Pool[i];
		float* D = &L.Data[i * NumCustom];
		if (!P.bAlive)
		{
			if (L.Xf[i].GetScale3D().X > 0.001f)
			{
				L.Xf[i] = Hidden(Cam);
				D[3] = 0.f;
			}
			continue;
		}
		FLDSEmit& E = P.E;
		P.Age += Dt;
		if (P.Age >= E.Life)
		{
			P.bAlive = false;
			L.Xf[i] = Hidden(Cam);
			D[3] = 0.f;
			continue;
		}
		++Live;
		if (P.Age < 0.f)
		{
			L.Xf[i] = Hidden(Cam);
			D[3] = 0.f;
			continue;
		}
		const float K = P.Age / E.Life;
		const float Drag = E.Drag < 0.f ? (E.bAdd ? 1.2f : 2.2f) : E.Drag;
		const float Dm = 1.f - FMath::Min(1.f, Dt * Drag);
		E.Vel.X *= Dm; E.Vel.Y *= Dm;
		E.Vel.Z = E.Vel.Z * Dm - E.Gravity * Dt;
		if (E.Turb > 0.f)
		{
			const float T = P.Age * 7.f + P.Phase;
			E.Vel += FVector(FMath::Sin(T * 1.3f + P.Phase * 3.f), FMath::Cos(T * 1.1f + P.Phase * 5.f), FMath::Sin(T * 0.9f + P.Phase * 7.f) * 0.6f) * (E.Turb * Dt);
		}
		E.Pos += E.Vel * Dt;
		P.Roll += E.Spin * Dt;

		const float Size = FMath::Lerp(E.Size0, E.Size1, E.bAdd ? K : FMath::Sqrt(K));
		FLinearColor C;
		if (E.Mid.IsSet())
		{
			C = K < 0.3f ? FMath::Lerp(E.Color0, E.Mid.GetValue(), K / 0.3f) : FMath::Lerp(E.Mid.GetValue(), E.Color1, (K - 0.3f) / 0.7f);
		}
		else
		{
			C = FMath::Lerp(E.Color0, E.Color1, K);
		}
		// a sprite right at the eye is a screen-filling blob: fade it in over the first metre
		const float NearFade = E.Normal.IsNearlyZero() ? FMath::Clamp((FVector::Dist(E.Pos, Cam) - 30.f) / 90.f, 0.f, 1.f) : 1.f;
		float A = E.Alpha * NearFade * (E.bAdd ? 1.f - K * K : (1.f - K) * FMath::Min(1.f, K * 8.f + 0.4f));
		if (E.Flip > 0)
		{
			// the sheet carries its own fade-out; this just takes the last bit of the life and the first frames
			const bool bSoft = E.Flip == LDSFlip::Smoke || E.Flip == LDSFlip::Dust;
			A = E.Alpha * NearFade * (bSoft ? FMath::Min(1.f, K * 14.f + 0.1f) * FMath::Clamp((1.f - K) * 2.2f, 0.f, 1.f) : FMath::Clamp((1.f - K) * 7.f, 0.f, 1.f));
		}

		FQuat Q;
		FVector Scale;
		if (!E.Normal.IsNearlyZero())
		{
			Q = FRotationMatrix::MakeFromZX(E.Normal, FMath::Abs(E.Normal.Z) > 0.9f ? FVector::ForwardVector : FVector::UpVector).ToQuat() * FQuat(FVector::ZAxisVector, P.Roll);
			Scale = FVector(Size / 100.f, Size / 100.f, 1.f);
		}
		else
		{
			const FVector ToCam = (Cam - E.Pos).GetSafeNormal();
			if (E.Length > 0.f)
			{
				// seen end-on a streak shortens to its projection (a beam fired away from you is a dot, not a pole)
				const float Dot = FMath::Abs(FVector::DotProduct(E.Vel.GetSafeNormal(), ToCam));
				const float Eff = FMath::Max(E.Length * FMath::Sqrt(FMath::Max(0.f, 1.f - Dot * Dot)), Size);
				Q = Facing(ToCam, E.Vel, 0.f);
				Scale = FVector(Eff / 100.f, Size / 100.f, 1.f);
			}
			else
			{
				Q = Facing(ToCam, FVector::UpVector, P.Roll);
				Scale = FVector(Size / 100.f, Size / 100.f, 1.f);
			}
		}
		if (E.Flip > 0)
		{
			Scale.Y *= P.Mirror;
			D[5] = 0.f;
			D[6] = FMath::Clamp(FMath::Lerp(E.Frame0, E.Frame1, K), 0.f, 1.f) * 63.f;
			// the sun in the sprite's own texture space (right = local Y, up = local X, toward the viewer = local Z), for the smoke's lighting
			const FVector Ll = Q.UnrotateVector(SunDir);
			D[7] = Ll.Y * P.Mirror; D[8] = Ll.X; D[9] = Ll.Z;
			D[10] = P.SunVis;
		}
		else
		{
			D[5] = E.Shape;
		}
		L.Xf[i] = FTransform(Q, E.Pos, Scale);
		D[0] = C.R; D[1] = C.G; D[2] = C.B; D[3] = A; D[4] = E.Hardness;
	}
	if (Live > 0 || L.Live > 0)
	{
		L.Ism->BatchUpdateInstancesTransforms(0, L.Xf, true, true, true);
		L.Ism->SetCustomData(0, N - 1, L.Data, false);
	}
	L.Live = Live;
}

void ULDSWeaponFX::TickCasings(float Dt)
{
	if (!CasingIsm)
	{
		return;
	}
	UWorld* World = GetWorld();
	bool bAny = false;
	TArray<FTransform> Xf;
	Xf.SetNum(Casings.Num());
	float Data[3 * CasingCap];
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSCasing), false);
	for (int32 i = 0; i < Casings.Num(); ++i)
	{
		FCasing& C = Casings[i];
		if (!C.bAlive)
		{
			Xf[i] = Hidden(LastCam);
			continue;
		}
		bAny = true;
		C.Age += Dt;
		if (C.Age > 4.f)
		{
			C.bAlive = false;
			Xf[i] = Hidden(LastCam);
			continue;
		}
		if (!C.bRest)
		{
			C.Vel.Z -= 980.f * Dt;
			const FVector Old = C.Pos;
			C.Pos += C.Vel * Dt;
			C.Rot = (FQuat(C.Spin.GetSafeNormal(), C.Spin.Size() * Dt) * C.Rot).GetNormalized();
			FHitResult Hit;
			if (World->LineTraceSingleByChannel(Hit, Old, C.Pos - FVector(0, 0, 0.6f), ECC_Visibility, Params))
			{
				C.Pos = Hit.ImpactPoint + Hit.ImpactNormal * 0.6f;
				const float Vn = FVector::DotProduct(C.Vel, Hit.ImpactNormal);
				C.Vel = (C.Vel - Hit.ImpactNormal * Vn) * 0.55f - Hit.ImpactNormal * Vn * 0.32f;
				C.Spin *= 0.5f;
				if (C.Vel.Size() < 70.f)
				{
					C.bRest = true;
					// lie on its side
					C.Rot = FRotationMatrix::MakeFromZX(Hit.ImpactNormal.Cross(FVector::RightVector).GetSafeNormal() + FVector(0, 0, 0.001f), Hit.ImpactNormal).ToQuat();
				}
			}
		}
		const float Fade = C.Age > 3.4f ? FMath::Max(0.01f, 1.f - (C.Age - 3.4f) / 0.6f) : 1.f;
		const float Len = (C.bShell ? 5.f : 3.2f) * C.Scale * 0.5f, Dia = (C.bShell ? 2.f : 1.0f) * C.Scale * 0.5f;   // the first-person gun is drawn small, so brass near the eye must be too
		Xf[i] = FTransform(C.Rot, C.Pos, FVector(Dia / 100.f, Dia / 100.f, Len / 100.f) * Fade);
		Data[i * 3 + 0] = C.bShell ? 0.9f : 1.f;
		Data[i * 3 + 1] = C.bShell ? 0.16f : 1.f;
		Data[i * 3 + 2] = C.bShell ? 0.1f : 1.f;
	}
	if (bAny || CasingIsm->GetInstanceCount() > 0)
	{
		CasingIsm->BatchUpdateInstancesTransforms(0, Xf, true, true, true);
		for (int32 i = 0; i < Casings.Num(); ++i)
		{
			if (Casings[i].bAlive)
			{
				CasingIsm->SetCustomData(i, MakeArrayView(&Data[i * 3], 3), false);
			}
		}
	}
}

void ULDSWeaponFX::TickLights(float Dt)
{
	for (FLight& L : Lights)
	{
		if (!L.Comp || L.Life <= 0.f)
		{
			continue;
		}
		L.Age += Dt;
		if (L.Age >= L.Life)
		{
			L.Life = 0.f;
			L.Comp->SetVisibility(false);
			L.Comp->SetIntensity(0.f);
			continue;
		}
		const float K = 1.f - L.Age / L.Life;
		L.Comp->SetIntensity(L.Peak * K * K);
	}
}

void ULDSWeaponFX::TickDecals()
{
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	for (FDecal& D : Decals)
	{
		if (!D.Comp || D.Born < 0.0)
		{
			continue;
		}
		const float Age = float(Now - D.Born);
		if (Age >= D.Life)
		{
			D.Born = -1.0;
			D.Comp->SetVisibility(false);
			continue;
		}
		const float FadeTime = FMath::Min(6.f, D.Life * 0.4f);
		if (Age > D.Life - FadeTime)
		{
			D.Mat->SetScalarParameterValue(TEXT("Opacity"), D.BaseOpacity * (D.Life - Age) / FadeTime);
		}
	}
}

void ULDSWeaponFX::TickFires(float Dt)
{
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	for (FFire& F : Fires)
	{
		if (F.Until <= Now || Now < F.Next)
		{
			continue;
		}
		F.Next = Now + 0.1f / FMath::Max(Quality, 0.3f);
		const float Left = FMath::Clamp((F.Until - Now) / 1.2f, 0.25f, 1.f);
		FLDSEmit E;   // a tongue of flame standing on the ground
		E.Flip = LDSFlip::Lick;
		E.Pos = F.Pos + FVector(Rnd(45), Rnd(45), 6);
		E.Vel = FVector(Rnd(14), Rnd(14), 70 + Rf() * 70);
		E.Life = 0.7f + Rf() * 0.3f;
		E.Size0 = 38.f * Left; E.Size1 = 62.f * Left; E.Length = (110.f + Rf() * 50.f) * Left;
		E.Color0 = E.Color1 = FLinearColor(2.4f, 2.3f, 2.2f);
		E.Alpha = 0.95f; E.Gravity = -40.f; E.Drag = 1.5f; E.Frame1 = 0.9f;
		Emit(E);
		if (Rf() < 0.18f)
		{
			FLDSEmit S;
			S.Pos = F.Pos + FVector(Rnd(30), Rnd(30), 30);
			S.Vel = FVector(Rnd(80), Rnd(80), 150 + Rf() * 150);
			S.Life = 1.f + Rf() * 0.6f; S.Size0 = 3.5f; S.Size1 = 0.8f;
			S.Color0 = Hex(0xffe08a); S.Color1 = Hex(0xff3a06); S.Gravity = -80.f; S.Length = 8.f; S.Hardness = 1.2f;
			Emit(S);
		}
		if (Rf() < 0.12f)
		{
			FLDSEmit S;
			S.bAdd = false; S.Flip = LDSFlip::Smoke;
			S.Pos = F.Pos + FVector(0, 0, 70);
			S.Vel = FVector(Rnd(20), Rnd(20), 80);
			S.Life = 2.4f; S.Size0 = 50.f; S.Size1 = 160.f;
			S.Color0 = FLinearColor(0.2f, 0.19f, 0.18f); S.Color1 = FLinearColor(0.3f, 0.29f, 0.28f); S.Alpha = 0.6f; S.Gravity = -30.f; S.Drag = 1.f;
			Emit(S);
		}
	}
}

// ------------------------------------------------------------------------------------------------ lights and decals

void ULDSWeaponFX::FlashLight(const FVector& Location, const FLinearColor& Color, float Candelas, float RadiusCm, float Duration)
{
	EnsureReady();
	if (!IsReady() || Lights.Num() == 0 || CVarFxLights.GetValueOnGameThread() <= 0)
	{
		return;
	}
	FLight& L = Lights[LightCursor];
	LightCursor = (LightCursor + 1) % Lights.Num();
	L.Age = 0.f; L.Life = Duration; L.Peak = Candelas;
	L.Comp->SetWorldLocation(Location);
	L.Comp->SetLightColor(Color);
	L.Comp->SetAttenuationRadius(RadiusCm);
	L.Comp->SetIntensity(Candelas);
	L.Comp->SetVisibility(true);
}

void ULDSWeaponFX::PlaceDecal(const FVector& Location, const FVector& Normal, int32 Kind, float SizeCm, float Lifetime)
{
	EnsureReady();
	if (!IsReady() || Decals.Num() == 0 || CVarFxDecals.GetValueOnGameThread() <= 0)
	{
		return;
	}
	// a scorch or a blot over an older one of the same kind nearby reuses it
	FDecal* Slot = nullptr;
	const double Now = GetWorld()->GetTimeSeconds();
	for (FDecal& D : Decals)
	{
		if (D.Born >= 0.0 && D.Kind == Kind && Kind == 1 && FVector::DistSquared(D.Pos, Location) < FMath::Square(SizeCm * 0.4f))
		{
			Slot = &D;
			break;
		}
	}
	if (!Slot)
	{
		Slot = &Decals[DecalCursor];
		DecalCursor = (DecalCursor + 1) % Decals.Num();
	}
	Slot->Born = Now; Slot->Life = Lifetime; Slot->Pos = Location; Slot->Kind = Kind;
	FLinearColor Color; float Soft = 3.f, Pow = 0.8f, Halo = 0.35f, Wobble = 0.1f, Opacity = 1.f;
	switch (Kind)
	{
	case 1: Color = FLinearColor(0.012f, 0.011f, 0.01f); Soft = 1.7f; Pow = 1.3f; Halo = 0.f; Wobble = 0.1f; Opacity = 0.88f; break;   // scorch
	case 2: Color = Hex(0x6a0c08); Soft = 2.2f; Pow = 0.8f; Halo = 0.f; Wobble = 0.07f; Opacity = 0.92f; break;                           // blood
	case 3: Color = Hex(0x1c140d); Soft = 1.6f; Pow = 1.0f; Halo = 0.25f; Wobble = 0.09f; Opacity = 0.7f; break;                         // scuffed dirt
	default: Color = FLinearColor(0.008f, 0.008f, 0.008f); Soft = 3.2f; Pow = 0.7f; Halo = 0.45f; Wobble = 0.05f; Opacity = 0.95f; break; // hole
	}
	float Rough = 0.9f, NStr = 0.f;
	switch (Kind)
	{
	case 1: Rough = 0.97f; break;
	case 2: Rough = 0.22f; break;
	case 3: Rough = 0.95f; NStr = 0.4f; break;
	default: Rough = 0.7f; NStr = 1.2f; break;
	}
	Slot->Mat->SetScalarParameterValue(TEXT("Roughness"), Rough);
	Slot->Mat->SetScalarParameterValue(TEXT("NormalStrength"), NStr);

	Slot->BaseOpacity = Opacity;
	UMaterialInstanceDynamic* M = Slot->Mat;
	M->SetVectorParameterValue(TEXT("Color"), Color);
	M->SetScalarParameterValue(TEXT("Opacity"), Opacity);
	M->SetScalarParameterValue(TEXT("Soft"), Soft);
	M->SetScalarParameterValue(TEXT("Pow"), Pow);
	M->SetScalarParameterValue(TEXT("Halo"), Halo);
	M->SetScalarParameterValue(TEXT("Wobble"), Wobble);
	M->SetScalarParameterValue(TEXT("Seed"), Rf() * 6.f);
	UDecalComponent* D = Slot->Comp;
	D->DecalSize = FVector(FMath::Clamp(SizeCm * 0.35f, 4.f, 40.f), SizeCm * 0.5f, SizeCm * 0.5f);
	D->SetFadeScreenSize(0.f);               // small holes must not fade out at range
	D->SetSortOrder(Kind == 1 ? 1 : Kind == 2 ? 2 : Kind == 3 ? 3 : 4);   // scorch under blood under scuffs under bullet holes
	const FQuat Q = FRotationMatrix::MakeFromX(-Normal).ToQuat() * FQuat(FVector::XAxisVector, Rf() * UE_TWO_PI);
	D->SetWorldLocationAndRotation(Location, Q);
	D->SetVisibility(true);
	D->MarkRenderStateDirty();
}

void ULDSWeaponFX::GroundFire(const FVector& Location, float Seconds)
{
	EnsureReady();
	if (!IsReady())
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	FFire* Slot = nullptr;
	for (FFire& F : Fires)
	{
		if (F.Until > Now && FVector::DistSquared(F.Pos, Location) < FMath::Square(90.f))
		{
			Slot = &F;
			break;
		}
	}
	if (!Slot)
	{
		for (FFire& F : Fires)
		{
			if (F.Until <= Now) { Slot = &F; break; }
		}
	}
	if (!Slot)
	{
		Slot = &*Algo::MinElement(Fires, [](const FFire& A, const FFire& B) { return A.Until < B.Until; });
	}
	if (Slot->Until <= Now)
	{
		Slot->Pos = Location;
		Slot->Next = 0.f;
	}
	Slot->Until = Now + Seconds;
}

// ------------------------------------------------------------------------------------------------ weapon effects

FLDSFlashStyle ULDSWeaponFX::StyleFor(const FLDSWeaponRow& Row, FName Key)
{
	FLDSFlashStyle S;
	const bool bShotgun = Row.Pellets > 1;
	const bool bPistol = Row.Slot == TEXT("s");
	if (Row.Kind == TEXT("energy"))
	{
		const FLinearColor T = Row.Tint.IsEmpty() ? FLinearColor(0.6f, 1.f, 0.7f) : FLinearColor::FromSRGBColor(FColor::FromHex(Row.Tint));
		S.Tint = T; S.Hot = FLinearColor::White;
		S.Size = Key == TEXT("rail") ? 30.f : 18.f; S.PlumeLength = 14.f; S.Light = 3000.f; S.Duration = 0.07f;
	}
	else if (Key == TEXT("flint"))
	{
		S.Size = 38.f; S.PlumeLength = 80.f; S.Light = 18000.f; S.Duration = 0.07f;
	}
	else if (bShotgun)
	{
		S.Size = 36.f; S.PlumeLength = 80.f; S.Light = 16000.f; S.Duration = 0.065f;
	}
	else if (Row.Kind == TEXT("rocket") || Row.Kind == TEXT("nade"))
	{
		S.Size = 44.f; S.PlumeLength = 90.f; S.Light = 22000.f; S.Duration = 0.09f;
	}
	else if (bPistol)
	{
		S.Size = 20.f; S.PlumeLength = 38.f; S.Light = 6500.f; S.Duration = 0.05f;
	}
	else
	{
		S.Size = Row.Damage > 50.f ? 34.f : 26.f; S.PlumeLength = Row.Damage > 50.f ? 70.f : 52.f;
		S.Light = Row.Damage > 50.f ? 14000.f : 9000.f; S.Duration = 0.055f;
	}
	return S;
}

void ULDSWeaponFX::MuzzleSmoke(const FLDSWeaponRow& Row, FName Key, const FVector& Muzzle, const FVector& Dir, bool bLocalView)
{
	if (Row.Kind == TEXT("energy") || Row.Kind == TEXT("flame") || Row.Quiet)
	{
		return;
	}
	const FVector At = bLocalView ? Muzzle + Dir * 28.f : Muzzle;   // the first-person gun is drawn a little off its true place
	if (Key == TEXT("flint"))
	{
		// black powder: a thick white jet rolling into a bank that hangs for seconds
		const int32 N = FMath::Max(2, FMath::RoundToInt(6 * Quality));
		for (int32 i = 0; i < N; ++i)
		{
			const float F = 120.f + Rf() * 520.f;
			FLDSEmit E;
			E.bAdd = false; E.Flip = LDSFlip::Smoke; E.Pos = At + Dir * (Rf() * 20.f);
			E.Vel = Dir * F + FVector(Rnd(35), Rnd(35), 15 + Rnd(25));
			E.Life = 3.f + Rf() * 2.f; E.Size0 = 18.f; E.Size1 = 130.f + Rf() * 90.f;
			E.Color0 = FLinearColor(0.92f, 0.9f, 0.86f); E.Color1 = FLinearColor(0.72f, 0.7f, 0.67f); E.Alpha = 0.7f; E.Gravity = -8.f; E.Drag = 2.4f; E.Delay = Rf() * 0.05f;
			Emit(E);
		}
		return;
	}
	const int32 N = FMath::Max(1, FMath::RoundToInt((Row.Pellets > 1 ? 3 : 1) * Quality));
	for (int32 i = 0; i < N; ++i)
	{
		FLDSEmit E;
		E.bAdd = false; E.Flip = LDSFlip::Smoke; E.Pos = At;
		E.Vel = Dir * (70.f + Rf() * 110.f) + FVector(Rnd(22), Rnd(22), 22 + Rnd(18));
		E.Life = 1.1f + Rf() * 0.6f; E.Size0 = 7.f; E.Size1 = 48.f + Rf() * 14.f;
		E.Color0 = FLinearColor(0.78f, 0.76f, 0.73f); E.Color1 = FLinearColor(0.6f, 0.58f, 0.56f); E.Alpha = 0.5f; E.Gravity = -22.f; E.Drag = 2.2f;
		Emit(E);
	}
}

void ULDSWeaponFX::WorldFlash(const FLDSWeaponRow& Row, FName Key, const FVector& Muzzle, const FVector& Dir)
{
	const FLDSFlashStyle S = StyleFor(Row, Key);
	FLDSEmit Star;
	Star.Pos = Muzzle; Star.Life = S.Duration; Star.Size0 = S.Size * 0.9f; Star.Size1 = S.Size * 1.3f;
	Star.Color0 = Star.Color1 = FLinearColor(S.Tint.R * 2.f, S.Tint.G * 2.f, S.Tint.B * 2.f);
	Star.Shape = LDSFXShape::Star; Star.Hardness = 1.4f; Star.Drag = 0.f; Star.Spin = Rnd(6);
	Emit(Star);
	FLDSEmit Plume;
	Plume.Pos = Muzzle + Dir * S.PlumeLength * 0.5f; Plume.Vel = Dir * 0.01f; Plume.Life = S.Duration; Plume.Length = S.PlumeLength;
	Plume.Size0 = Plume.Size1 = S.Size * 0.5f; Plume.Shape = LDSFXShape::Line; Plume.Drag = 0.f;
	Plume.Color0 = Plume.Color1 = FLinearColor(S.Tint.R * 1.6f, S.Tint.G * 1.6f, S.Tint.B * 1.6f);
	Emit(Plume);
	FlashLight(Muzzle + Dir * 20.f, S.Tint, S.Light * 0.3f, 450.f, S.Duration);
}

void ULDSWeaponFX::ShotTracer(const FLDSWeaponRow& Row, FName Key, const FVector& Muzzle, const FVector& End, bool bLocalView)
{
	const bool bEnergy = Row.Kind == TEXT("energy");
	const bool bShell = Row.Pellets > 1;
	const bool bSide = Row.Slot == TEXT("s");
	const float Speed = bEnergy ? 12000.f : bShell ? 19000.f : bSide ? 21500.f : 30000.f;
	const float Len = bEnergy ? 130.f : bShell ? 130.f : bSide ? 240.f : 380.f;
	float Width = bEnergy ? 7.5f : bShell ? 2.f : 2.8f + FMath::Min(2.4f, Row.Damage * 0.03f);
	Width *= 1.6f;   // sub-pixel at range otherwise
	FLinearColor Tint = FLinearColor(1.f, 0.9f, 0.69f);
	float Intensity = 2.2f;
	if (bEnergy)
	{
		Tint = Row.Tint.IsEmpty() ? FLinearColor(0.6f, 1.f, 0.7f) : FLinearColor::FromSRGBColor(FColor::FromHex(Row.Tint));
		Intensity = 3.8f;
	}
	FVector Start = Muzzle;
	if (bLocalView)
	{
		Start += (End - Muzzle).GetSafeNormal() * 25.f;
	}
	const float Dist = FVector::Dist(Start, End);
	if (Dist < 120.f)
	{
		return;
	}
	Streak(Start, End, Dist / Speed, Width, Len, Tint, Intensity, true);
}

ELDSImpactSurface ULDSWeaponFX::ClassifyHit(const FHitResult& Hit, bool bEnemyArmoured)
{
	AActor* A = Hit.GetActor();
	if (A && UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(A))
	{
		return bEnemyArmoured ? ELDSImpactSurface::Armor : ELDSImpactSurface::Flesh;
	}
	if (Cast<ALandscapeProxy>(A))
	{
		return ELDSImpactSurface::Ground;
	}
	if (const UPrimitiveComponent* C = Hit.GetComponent())
	{
		FString Names = C->GetName() + TEXT(" ") + (A ? A->GetName() : FString());
		if (const UMaterialInterface* M = C->GetMaterial(FMath::Max<int32>(0, Hit.ElementIndex)))
		{
			Names += TEXT(" ") + M->GetName();
		}
		if (const UStaticMeshComponent* SM = Cast<UStaticMeshComponent>(C))
		{
			if (SM->GetStaticMesh())
			{
				Names += TEXT(" ") + SM->GetStaticMesh()->GetName();
			}
		}
		Names = Names.ToLower();
		auto Has = [&Names](const TCHAR* S) { return Names.Contains(S); };
		if (Has(TEXT("wood")) || Has(TEXT("plank")) || Has(TEXT("bark")) || Has(TEXT("tree")) || Has(TEXT("trunk")) || Has(TEXT("log"))
			|| Has(TEXT("door")) || Has(TEXT("fence")) || Has(TEXT("crate")) || Has(TEXT("board")) || Has(TEXT("timber")) || Has(TEXT("roof")) || Has(TEXT("shingle")))
		{
			return ELDSImpactSurface::Wood;
		}
		if (Has(TEXT("stone")) || Has(TEXT("brick")) || Has(TEXT("rock")) || Has(TEXT("cobble")) || Has(TEXT("wall")) || Has(TEXT("iron")) || Has(TEXT("metal")) || Has(TEXT("chimney")))
		{
			return ELDSImpactSurface::Stone;
		}
		if (Has(TEXT("grass")) || Has(TEXT("dirt")) || Has(TEXT("soil")) || Has(TEXT("ground")) || Has(TEXT("terrain")) || Has(TEXT("landscape")) || Has(TEXT("scan")) || Has(TEXT("mud")) || Has(TEXT("sand")) || Has(TEXT("hill")))
		{
			return ELDSImpactSurface::Ground;
		}
	}
	// level geometry that is mostly facing up is ground
	return Hit.ImpactNormal.Z > 0.7f ? ELDSImpactSurface::Ground : ELDSImpactSurface::Stone;
}

void ULDSWeaponFX::Impact(ELDSImpactSurface Surface, const FVector& P, const FVector& N, const FVector& ShotDir, const FLinearColor& Tint, bool bDecal)
{
	EnsureReady();
	if (!IsReady())
	{
		return;
	}
	const float Q = Quality;
	auto Count = [Q](float N0) { return FMath::Max(1, FMath::RoundToInt(N0 * Q)); };
	switch (Surface)
	{
	case ELDSImpactSurface::Ground:
	{
		for (int32 i = 0; i < Count(7); ++i)   // clods
		{
			FLDSEmit E; E.bAdd = false; E.Pos = P + N * 2.f;
			E.Vel = FVector(Rnd(170), Rnd(170), 150.f + Rf() * 270.f); E.Life = 0.55f; E.Size0 = 3.5f; E.Size1 = 2.f;
			E.Color0 = Hex(0x4a3826); E.Color1 = Hex(0x2e2216); E.Gravity = 980.f; E.Hardness = 0.7f;
			Emit(E);
		}
		FLDSEmit D;   // the puff of dust the shot kicks up
		D.bAdd = false; D.Flip = LDSFlip::Dust; D.Pos = P + N * 6.f;
		D.Vel = N * 40.f + FVector(Rnd(25), Rnd(25), 20.f); D.Life = 1.1f + Rf() * 0.4f; D.Size0 = 50.f; D.Size1 = 160.f + Rf() * 50.f;
		D.Color0 = D.Color1 = FLinearColor(0.62f, 0.52f, 0.4f); D.Alpha = 0.95f; D.Gravity = -8.f; D.Drag = 2.5f;
		Emit(D);
		if (Q > 0.6f)
		{
			FLDSEmit S = D;
			S.Flip = LDSFlip::Smoke; S.Pos = P + N * 10.f; S.Vel = N * 70.f + FVector(Rnd(20), Rnd(20), 30.f);
			S.Size0 = 20.f; S.Size1 = 80.f; S.Life = 0.9f; S.Alpha = 0.55f; S.Delay = 0.02f;
			Emit(S);
		}
		if (bDecal)
		{
			PlaceDecal(P + N * 0.5f, N, 3, 26.f + Rf() * 12.f, 24.f);
		}
		break;
	}
	case ELDSImpactSurface::Wood:
	{
		for (int32 i = 0; i < Count(10); ++i)   // splinters: pale slivers with a dark end
		{
			FLDSEmit E; E.bAdd = false; E.Pos = P;
			E.Vel = N * (100.f + Rf() * 230.f) + FVector(Rnd(150), Rnd(150), 70.f + Rf() * 170.f); E.Life = 0.6f + Rf() * 0.15f; E.Size0 = 2.4f + Rf() * 1.4f; E.Size1 = 1.6f;
			E.Color0 = Hex(0xd9b98a); E.Color1 = Hex(0x7a5c3c); E.Gravity = 980.f; E.Hardness = 0.6f; E.Length = 10.f + Rf() * 12.f; E.Spin = Rnd(15);
			Emit(E);
		}
		for (int32 i = 0; i < Count(3); ++i)   // chips
		{
			FLDSEmit E; E.bAdd = false; E.Pos = P;
			E.Vel = N * (60.f + Rf() * 120.f) + FVector(Rnd(90), Rnd(90), 40.f + Rf() * 90.f); E.Life = 0.5f; E.Size0 = 2.6f; E.Size1 = 2.2f;
			E.Color0 = Hex(0xb88a58); E.Color1 = Hex(0x5a4228); E.Gravity = 980.f; E.Hardness = 0.5f;
			Emit(E);
		}
		FLDSEmit D;   // fine sawdust
		D.bAdd = false; D.Flip = LDSFlip::Smoke; D.Pos = P + N * 3.f;
		D.Vel = N * 45.f + FVector(Rnd(20), Rnd(20), 25.f); D.Life = 1.0f + Rf() * 0.3f; D.Size0 = 16.f; D.Size1 = 100.f;
		D.Color0 = D.Color1 = FLinearColor(0.62f, 0.52f, 0.4f); D.Alpha = 0.55f; D.Gravity = -6.f; D.Drag = 2.5f;
		Emit(D);
		if (bDecal)
		{
			PlaceDecal(P + N * 0.3f, N, 0, 18.f + Rf() * 4.f, 40.f);
		}
		break;
	}
	case ELDSImpactSurface::Stone:
	{
		for (int32 i = 0; i < Count(4); ++i)
		{
			FLDSEmit E; E.Pos = P + N * 1.f;
			E.Vel = N * 200.f + FVector(Rnd(300), Rnd(300), 50.f + Rf() * 300.f); E.Life = 0.22f; E.Size0 = 2.2f; E.Size1 = 0.8f; E.Length = 7.f;
			E.Color0 = Hex(0xfff1c8, 2.f); E.Color1 = Hex(0xff9a3c); E.Gravity = 1100.f; E.Hardness = 1.f; E.Drag = 0.4f;
			Emit(E);
		}
		FLDSEmit D;   // pulverised mortar
		D.bAdd = false; D.Flip = LDSFlip::Smoke; D.Pos = P + N * 3.f;
		D.Vel = N * 55.f + FVector(Rnd(30), Rnd(30), 25.f); D.Life = 1.1f + Rf() * 0.3f; D.Size0 = 18.f; D.Size1 = 120.f;
		D.Color0 = D.Color1 = FLinearColor(0.7f, 0.68f, 0.64f); D.Alpha = 0.6f; D.Gravity = -8.f; D.Drag = 2.4f;
		Emit(D);
		FLDSEmit F; F.Pos = P + N * 2.f; F.Life = 0.07f; F.Size0 = 10.f; F.Size1 = 4.f; F.Color0 = Hex(0xffe9b0, 2.f); F.Color1 = Hex(0xff9a3c); F.Hardness = 1.5f;
		Emit(F);
		if (bDecal)
		{
			PlaceDecal(P + N * 0.3f, N, 0, 17.f + Rf() * 4.f, 40.f);
		}
		break;
	}
	case ELDSImpactSurface::Flesh:
	{
		const FVector D = ShotDir.GetSafeNormal();
		for (int32 i = 0; i < Count(3); ++i)
		{
			FLDSEmit E; E.bAdd = false; E.Pos = P;
			E.Vel = D * 160.f + FVector(Rnd(80), Rnd(80), 30.f + Rnd(60)); E.Life = 0.3f + Rf() * 0.15f; E.Size0 = 8.f; E.Size1 = 32.f + Rf() * 15.f;
			E.Color0 = Hex(0x7a120c); E.Color1 = Hex(0x3a0605); E.Gravity = 250.f; E.Alpha = 0.8f; E.Hardness = 0.9f;
			Emit(E);
		}
		for (int32 i = 0; i < Count(6); ++i)
		{
			FLDSEmit E; E.bAdd = false; E.Pos = P;
			E.Vel = D * (100.f + Rf() * 200.f) + FVector(Rnd(120), Rnd(120), 80.f + Rnd(120)); E.Life = 0.5f; E.Size0 = 2.2f; E.Size1 = 1.6f;
			E.Color0 = Hex(0x5a0a07); E.Color1 = Hex(0x3a0605); E.Gravity = 980.f; E.Hardness = 0.6f;
			Emit(E);
		}
		if (bDecal && Rf() < 0.35f)
		{
			FHitResult Hit;
			if (GetWorld()->LineTraceSingleByChannel(Hit, P, P - FVector(0, 0, 300.f), ECC_Visibility))
			{
				PlaceDecal(Hit.ImpactPoint + Hit.ImpactNormal * 0.4f, Hit.ImpactNormal, 2, 35.f + Rf() * 30.f, 30.f);
			}
		}
		break;
	}
	case ELDSImpactSurface::Armor:
	{
		for (int32 i = 0; i < Count(9); ++i)
		{
			FLDSEmit E; E.Pos = P + N;
			E.Vel = FVector(Rnd(600), Rnd(600), 200.f + Rf() * 400.f) ; E.Life = 0.32f; E.Size0 = 2.5f; E.Size1 = 0.6f; E.Length = 8.f;
			E.Color0 = FLinearColor(2.f, 2.2f, 2.5f); E.Color1 = Hex(0x9fd0ff); E.Gravity = 1200.f; E.Hardness = 1.f; E.Drag = 0.5f;
			Emit(E);
		}
		FLDSEmit F; F.Pos = P + N * 2.f; F.Life = 0.1f; F.Size0 = 10.f; F.Size1 = 40.f; F.Color0 = FLinearColor(2.f, 2.2f, 2.5f); F.Color1 = Hex(0x9fd0ff);
		Emit(F);
		break;
	}
	case ELDSImpactSurface::Energy:
	{
		FLDSEmit F; F.Pos = P + N * 2.f; F.Life = 0.2f; F.Size0 = 12.f; F.Size1 = 70.f; F.Color0 = F.Color1 = FLinearColor(Tint.R * 3.f, Tint.G * 3.f, Tint.B * 3.f);
		Emit(F);
		for (int32 i = 0; i < Count(4); ++i)
		{
			FLDSEmit E; E.Pos = P + N * 2.f;
			E.Vel = N * 100.f + FVector(Rnd(300), Rnd(300), 100.f + Rf() * 200.f); E.Life = 0.3f; E.Size0 = 2.5f; E.Size1 = 0.5f; E.Length = 8.f;
			E.Color0 = FLinearColor::White; E.Color1 = Tint; E.Gravity = 600.f; E.Hardness = 1.f; E.Drag = 0.5f;
			Emit(E);
		}
		FLDSEmit R; R.Pos = P + N * 1.5f; R.Normal = N; R.Shape = LDSFXShape::Ring; R.Life = 0.4f; R.Size0 = 8.f; R.Size1 = 90.f;
		R.Color0 = R.Color1 = FLinearColor(Tint.R * 2.f, Tint.G * 2.f, Tint.B * 2.f); R.Hardness = 1.6f; R.Drag = 0.f;
		Emit(R);
		FlashLight(P + N * 25.f, Tint, 2500.f, 400.f, 0.15f);
		break;
	}
	}
}

void ULDSWeaponFX::RailBeam(const FVector& A, const FVector& B, const FLinearColor& Tint)
{
	Streak(A, B, 0.55f, 11.f, 0.f, Tint, 3.f, false);
	Streak(A, B, 0.30f, 4.f, 0.f, FLinearColor::White, 4.f, false);
	const float Dist = FVector::Dist(A, B);
	const FVector D = (B - A).GetSafeNormal();
	const int32 N = FMath::Min(FMath::RoundToInt(34.f * Quality), FMath::FloorToInt(Dist / 140.f));
	for (int32 k = 1; k <= N; ++k)
	{
		const float T = (float(k) / (N + 1)) * Dist;
		FLDSEmit E; E.Pos = A + D * T; E.Vel = RndV(15.f); E.Life = 0.55f + Rf() * 0.25f; E.Size0 = 10.f; E.Size1 = 2.f;
		E.Color0 = FLinearColor::White * 2.f; E.Color1 = Tint; E.Hardness = 1.3f;
		Emit(E);
	}
	FLDSEmit R; R.Pos = A + D * 30.f; R.Normal = D; R.Shape = LDSFXShape::Ring; R.Life = 0.3f; R.Size0 = 10.f; R.Size1 = 70.f;
	R.Color0 = R.Color1 = FLinearColor(Tint.R * 3.f, Tint.G * 3.f, Tint.B * 3.f); R.Drag = 0.f;
	Emit(R);
}

void ULDSWeaponFX::RayRings(const FVector& A, const FVector& B, const FLinearColor& Tint)
{
	const float Dist = FVector::Dist(A, B);
	const FVector D = (B - A).GetSafeNormal();
	const int32 N = FMath::Min(FMath::RoundToInt(10.f * Quality), FMath::FloorToInt(Dist / 150.f));
	const float Speed = 9500.f;
	for (int32 i = 1; i <= N; ++i)
	{
		const float S = i * 150.f + 30.f;
		FLDSEmit R; R.Pos = A + D * S; R.Normal = D; R.Shape = LDSFXShape::Ring; R.Life = 0.5f + i * 0.02f;
		R.Size0 = 7.f; R.Size1 = FMath::Min(60.f, 40.f + i * 7.f); R.Hardness = 1.6f; R.Drag = 0.f; R.Alpha = 0.85f;
		R.Color0 = R.Color1 = FLinearColor(Tint.R * 2.4f, Tint.G * 2.4f, Tint.B * 2.4f);
		Emit(R);
		(void)Speed;
	}
}

void ULDSWeaponFX::FlameStream(const FVector& Muzzle, const FVector& Dir, float Dist, bool bHitBody, bool bHitGround, const FVector& End, const FVector& EndNormal)
{
	EnsureReady();
	if (!IsReady())
	{
		return;
	}
	const float DistM = Dist / 100.f;
	const double NowT = GetWorld()->GetTimeSeconds();
	const float Gap = (LastFlameTime < 0.0 || NowT - LastFlameTime > 0.3) ? 0.05f : float(FMath::Clamp(NowT - LastFlameTime, 0.02, 0.25));
	LastFlameTime = NowT;
	const float Rate = Gap / 0.05f;
	// the shot is called ~20 times a second: each call lays a slice of the stream, its particles spread along the
	// distance travelled since the last call so the stream is continuous, not a string of clumps
	const int32 N = FMath::Clamp(FMath::RoundToInt(7.f * Quality * Rate), 3, 22);
	for (int32 k = 0; k < FMath::Max(2, FMath::RoundToInt(N * 0.55f)); ++k)   // the body of the fire: tongues of flame streaming downrange
	{
		const float Sp = 950.f + Rf() * 700.f;
		FLDSEmit E;
		E.Flip = LDSFlip::Lick;
		E.Pos = Muzzle + Dir * (5.f + Sp * Gap * Rf()) + FVector(Rnd(2), Rnd(2), Rnd(2));
		E.Vel = Dir * Sp + FVector(Rnd(60), Rnd(60), Rnd(40));
		E.Life = FMath::Clamp(Dist / (Sp * 0.6f) + 0.1f, 0.35f, 0.8f);
		E.Size0 = 34.f + Rf() * 12.f; E.Size1 = 70.f + DistM * 9.f + Rf() * 28.f;
		E.Length = 170.f + Rf() * 90.f;   // the long axis of the tongue lies along the flow
		E.Color0 = FLinearColor(2.6f, 2.5f, 2.4f); E.Color1 = FLinearColor(2.f, 1.8f, 1.7f);
		E.Alpha = 0.95f; E.Gravity = -300.f; E.Turb = 380.f; E.Drag = 0.55f; E.Frame0 = Rf() * 0.1f; E.Frame1 = 0.95f;
		Emit(E);
	}
	for (int32 k = 0; k < FMath::Clamp(FMath::RoundToInt(3.f * Quality * Rate), 1, 8); ++k)   // the hot core: fast, narrow, nearly white
	{
		const float Sp = 1500.f + Rf() * 600.f;
		FLDSEmit E;
		E.Pos = Muzzle + Dir * (5.f + Sp * Gap * Rf());
		E.Vel = Dir * Sp + FVector(Rnd(25), Rnd(25), Rnd(20));
		E.Life = FMath::Clamp(Dist / (Sp * 0.7f) + 0.05f, 0.15f, 0.45f);
		E.Size0 = 12.f; E.Size1 = 30.f + DistM * 3.f;
		E.Color0 = FLinearColor(1.8f, 1.6f, 1.1f); E.Color1 = FLinearColor(0.6f, 0.06f, 0.f); E.Mid = FLinearColor(1.5f, 0.75f, 0.14f);
		E.Length = 70.f;
		E.Alpha = 0.35f; E.Gravity = -120.f; E.Turb = 220.f; E.Drag = 0.3f;
		E.Spin = Rnd(3); E.Hardness = 1.1f; E.Shape = LickShape();
		Emit(E);
	}
	{
		FLDSEmit E;   // the jet at the nozzle burns blue
		E.Pos = Muzzle; E.Vel = Dir * 1300.f; E.Life = 0.1f; E.Size0 = 4.f; E.Size1 = 15.f;
		E.Color0 = Hex(0xdff0ff, 1.5f); E.Color1 = Hex(0x3f7dff); E.Alpha = 0.9f; E.Hardness = 1.6f;
		Emit(E);
	}
	if (Quality >= 0.6f)
	{
		if (Rf() < 0.7f)
		{
			const float S = Rf() * Dist * 0.85f;
			FLDSEmit E; E.Pos = Muzzle + Dir * S; E.Vel = FVector(Rnd(120), Rnd(120), 120.f + Rf() * 220.f); E.Life = 0.8f + Rf() * 0.7f;
			E.Size0 = 3.f; E.Size1 = 0.8f; E.Length = 9.f; E.Color0 = Hex(0xffe08a, 1.5f); E.Color1 = Hex(0xff3a06); E.Gravity = 120.f; E.Hardness = 1.2f;
			Emit(E);
		}
		if (Rf() < 0.5f)   // soot rolling off the far end
		{
			const float S = Dist * (0.55f + Rf() * 0.45f);
			FLDSEmit E; E.bAdd = false; E.Flip = LDSFlip::Smoke; E.Pos = Muzzle + Dir * S + FVector(0, 0, 25); E.Vel = Dir * 200.f + FVector(Rnd(40), Rnd(40), 110.f + Rf() * 80.f);
			E.Life = 2.0f; E.Size0 = 50.f; E.Size1 = 190.f; E.Color0 = FLinearColor(0.1f, 0.095f, 0.09f); E.Color1 = FLinearColor(0.2f, 0.19f, 0.18f); E.Alpha = 0.6f; E.Gravity = -50.f; E.Drag = 1.2f;
			Emit(E);
		}
	}
	if (bHitBody)
	{
		for (int32 k = 0; k < 2; ++k)
		{
			FLDSEmit E; E.Pos = End; E.Vel = FVector(Rnd(220), Rnd(220), 80.f + Rf() * 160.f); E.Life = 0.4f; E.Size0 = 25.f; E.Size1 = 70.f;
			E.Color0 = Hex(0xfff0b8); E.Color1 = Hex(0x7a1404); E.Mid = Hex(0xff7e14); E.Alpha = 0.55f; E.Gravity = -200.f; E.Spin = Rnd(6);
			Emit(E);
		}
	}
	else if (bHitGround)
	{
		GroundFire(End, 2.6f);
		PlaceDecal(End + EndNormal * 0.5f, EndNormal, 1, 150.f + Rf() * 70.f, 20.f);
	}
	// the stream throws light along its length
	FlashLight(Muzzle + Dir * FMath::Min(Dist, 500.f) * 0.5f, FLinearColor(1.f, 0.5f, 0.15f), 1800.f * (0.8f + 0.4f * Rf()), 600.f, 0.09f);
}

void ULDSWeaponFX::Explosion(const FVector& P, const FVector& N, float R, float ShakeScale)
{
	EnsureReady();
	if (!IsReady())
	{
		return;
	}
	const float Q = Quality;
	auto Count = [Q](float N0) { return FMath::Max(2, FMath::RoundToInt(N0 * Q)); };
	const FVector Up = N.IsNearlyZero() ? FVector::UpVector : N;
	const FVector C = P + Up * 8.f;
	const FVector Rise = (Up * 0.5f + FVector::UpVector * 0.9f).GetSafeNormal();   // the fireball climbs even when the blast is on a wall

	// the flash
	{
		FLDSEmit E; E.Pos = C; E.Life = 0.12f; E.Size0 = R * 0.5f; E.Size1 = R * 1.1f;
		E.Color0 = FLinearColor(2.2f, 1.8f, 1.1f); E.Color1 = FLinearColor(1.6f, 0.8f, 0.3f); E.Hardness = 1.8f; E.Drag = 0.f; E.Alpha = 0.8f;
		Emit(E);
		FLDSEmit S = E; S.Shape = LDSFXShape::Star; S.Life = 0.18f; S.Size0 = R * 0.9f; S.Size1 = R * 1.7f; S.Spin = Rnd(2); S.Alpha = 0.6f;
		Emit(S);
	}
	// the fireball: a big billowing flipbook, with smaller lobes that bulge out of it a moment later
	auto Fire = [&](const FVector& Pos, const FVector& Vel, float Size, float Life, float Delay, float Gain)
	{
		FLDSEmit E; E.Flip = LDSFlip::Fireball; E.Pos = Pos; E.Vel = Vel; E.Life = Life; E.Size0 = Size * 0.85f; E.Size1 = Size;
		E.Color0 = FLinearColor(Gain, Gain * 0.97f, Gain * 0.92f); E.Color1 = FLinearColor(Gain * 0.8f, Gain * 0.7f, Gain * 0.65f);
		E.Alpha = 1.f; E.Drag = 1.6f; E.Gravity = -70.f; E.Delay = Delay; E.Spin = Rnd(0.3f);
		Emit(E);
	};
	Fire(C + Rise * (R * 0.3f), Rise * R * 0.35f, R * 2.9f, 1.2f, 0.f, 3.4f);
	for (int32 i = 0; i < Count(4); ++i)
	{
		Fire(C + Rise * (R * 0.25f) + RndV(R * 0.45f), RndV(R * 0.5f) + Rise * R * 0.5f, R * (1.4f + Rf() * 0.9f), 0.9f + Rf() * 0.5f, 0.04f + Rf() * 0.2f, 2.8f);
	}
	// shock ring on the surface (ground only: on a wall it reads as a donut)
	if (Up.Z > 0.6f)
	{
		FLDSEmit E; E.Pos = P + Up * 4.f; E.Normal = Up; E.Shape = LDSFXShape::Ring; E.Life = 0.45f; E.Size0 = R * 0.3f; E.Size1 = R * 2.3f;
		E.Color0 = FLinearColor(2.4f, 1.7f, 1.1f); E.Color1 = FLinearColor(1.2f, 0.6f, 0.3f); E.Hardness = 1.5f; E.Drag = 0.f; E.Alpha = 0.6f;
		Emit(E);
	}
	// smoke: black at first, then a grey column that climbs and thins
	for (int32 i = 0; i < Count(10); ++i)
	{
		FLDSEmit E; E.bAdd = false; E.Flip = LDSFlip::Smoke;
		E.Pos = C + Rise * (R * 0.1f) + FVector(Rnd(R * 0.35f), Rnd(R * 0.35f), R * 0.05f + Rf() * R * 0.5f);
		E.Vel = FVector(Rnd(R * 0.25f), Rnd(R * 0.25f), 70.f + Rf() * 130.f) + Rise * R * 0.2f; E.Life = 4.5f + Rf() * 2.5f; E.Size0 = R * 0.6f; E.Size1 = R * (1.1f + Rf() * 0.8f);
		const float G = 0.5f + Rf() * 0.14f;
		E.Color0 = FLinearColor(G * 0.2f, G * 0.185f, G * 0.17f); E.Color1 = FLinearColor(G * 0.62f, G * 0.6f, G * 0.58f); E.Alpha = 0.92f; E.Gravity = -30.f; E.Drag = 1.1f; E.Delay = 0.1f + Rf() * 0.5f; E.Spin = Rnd(0.3f);
		Emit(E);
	}
	// a skirt of dust shoved out along the surface
	{
		const FVector T1 = FVector::CrossProduct(Up, FMath::Abs(Up.Z) > 0.9f ? FVector::ForwardVector : FVector::UpVector).GetSafeNormal();
		const FVector T2 = FVector::CrossProduct(Up, T1);
		const int32 Nd = Count(6);
		for (int32 i = 0; i < Nd; ++i)
		{
			const float Ang = (float(i) + Rf()) / Nd * UE_TWO_PI;
			const FVector Dir = T1 * FMath::Cos(Ang) + T2 * FMath::Sin(Ang);
			FLDSEmit E; E.bAdd = false; E.Flip = LDSFlip::Dust; E.Pos = P + Up * 18.f + Dir * R * 0.15f;
			E.Vel = Dir * R * (0.7f + Rf() * 0.5f) + Up * 55.f; E.Life = 2.0f + Rf() * 0.8f; E.Size0 = R * 0.4f; E.Size1 = R * (0.95f + Rf() * 0.4f);
			E.Color0 = FLinearColor(0.5f, 0.42f, 0.33f); E.Color1 = FLinearColor(0.42f, 0.36f, 0.3f); E.Alpha = 0.85f; E.Gravity = -6.f; E.Drag = 2.2f; E.Delay = Rf() * 0.1f;
			Emit(E);
		}
	}
	// embers drifting up out of the fire
	for (int32 i = 0; i < Count(10); ++i)
	{
		FLDSEmit E; E.Pos = C + RndV(R * 0.3f);
		E.Vel = RndV(R * 0.5f) + Rise * R * 0.7f; E.Life = 1.2f + Rf() * 1.2f; E.Size0 = 3.5f; E.Size1 = 1.f;
		E.Color0 = FLinearColor(3.f, 1.5f, 0.45f); E.Color1 = FLinearColor(0.8f, 0.1f, 0.f); E.Gravity = -60.f; E.Hardness = 1.2f; E.Drag = 1.4f; E.Turb = 220.f;
		Emit(E);
	}
	// sparks and glowing chunks
	for (int32 i = 0; i < Count(26); ++i)
	{
		FLDSEmit E; E.Pos = C;
		E.Vel = FVector(Rnd(R * 3.f), Rnd(R * 3.f), Rf() * R * 3.2f) + Up * R; E.Life = 0.6f + Rf() * 0.5f; E.Size0 = 3.f; E.Size1 = 0.6f; E.Length = 12.f + Rf() * 14.f;
		E.Color0 = FLinearColor(3.f, 2.6f, 1.8f); E.Color1 = Hex(0xff6a1c); E.Gravity = 1300.f; E.Hardness = 1.f; E.Drag = 0.5f;
		Emit(E);
	}
	// dirt and debris
	for (int32 i = 0; i < Count(16); ++i)
	{
		FLDSEmit E; E.bAdd = false; E.Pos = C;
		E.Vel = FVector(Rnd(R * 1.6f), Rnd(R * 1.6f), 120.f + Rf() * R * 2.f); E.Life = 1.2f + Rf() * 0.5f; E.Size0 = 5.f + Rf() * 6.f; E.Size1 = 3.f;
		E.Color0 = Hex(0x3a2c1f); E.Color1 = Hex(0x1e160e); E.Gravity = 980.f; E.Alpha = 1.f; E.Hardness = 0.5f; E.Drag = 0.6f;
		Emit(E);
	}
	PlaceDecal(P + Up * 0.5f, Up, 1, R * 0.95f, 70.f);
	FlashLight(C + Up * 40.f, FLinearColor(1.f, 0.55f, 0.2f), 4500.f * FMath::Clamp(R / 400.f, 0.5f, 1.5f), R * 2.f, 0.4f);
	ULDSSound::PlayNamedAtLocation(this, TEXT("explosion"), P, ELDSAttenuation::GunFar, FMath::Clamp(0.6f + R / 800.f, 0.6f, 1.2f));

	// camera shake, by distance
	const double Now = GetWorld()->GetTimeSeconds();
	if (ShakeScale > 0.f && Now - LastShake > 0.05)
	{
		LastShake = Now;
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			APlayerController* PC = It->Get();
			if (PC && PC->IsLocalController() && PC->PlayerCameraManager)
			{
				const float Dist = FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), P);
				const float K = FMath::Clamp(1.f - Dist / (R * 7.f), 0.f, 1.f) * ShakeScale;
				if (K > 0.02f)
				{
					PC->PlayerCameraManager->StartCameraShake(ULDSExplosionShake::StaticClass(), K);
				}
			}
		}
	}
}

void ULDSWeaponFX::EjectCasing(const FVector& From, const FVector& Right, const FVector& Forward, const FVector& ShooterVelocity, bool bShell, float Scale)
{
	EnsureReady();
	if (!IsReady() || Casings.Num() == 0)
	{
		return;
	}
	FCasing& C = Casings[CasingCursor];
	CasingCursor = (CasingCursor + 1) % Casings.Num();
	C.bAlive = true; C.bRest = false; C.bShell = bShell; C.Age = 0.f; C.Scale = Scale;
	C.Pos = From;
	C.Vel = Right * (150.f + Rf() * 100.f) + FVector(0, 0, 150.f + Rf() * 80.f) + Forward * 30.f + ShooterVelocity;
	C.Spin = RndV(1.f).GetSafeNormal() * 22.f;
	C.Rot = FQuat::MakeFromRotator(FRotator(Rf() * 360.f, Rf() * 360.f, Rf() * 360.f));
}

// ------------------------------------------------------------------------------------------------ debug

void ULDSWeaponFX::DebugShow(const FString& What)
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		return;
	}
	FVector Loc; FRotator Rot;
	PC->GetPlayerViewPoint(Loc, Rot);
	const FVector Fwd = Rot.Vector();
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSFXDebug), false, PC->GetPawn());
	FVector Point = Loc + Fwd * 1200.f, Normal = FVector::UpVector;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Loc, Loc + Fwd * 6000.f, ECC_Visibility, Params))
	{
		Point = Hit.ImpactPoint; Normal = Hit.ImpactNormal;
	}
	UE_LOG(LogLDSFX, Log, TEXT("LDSFX %s: aim point %.0f cm away, normal %s, hit %s"), *What, FVector::Dist(Loc, Point), *Normal.ToCompactString(), Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("none"));
	const FString W = What.ToLower();
	if (W == TEXT("explosion")) { Explosion(Point, Normal, 420.f); }
	else if (W == TEXT("small")) { Explosion(Point, Normal, 360.f); }
	else if (W == TEXT("ground") || W == TEXT("wood") || W == TEXT("stone") || W == TEXT("flesh") || W == TEXT("armor") || W == TEXT("energy"))
	{
		const ELDSImpactSurface S = W == TEXT("ground") ? ELDSImpactSurface::Ground : W == TEXT("wood") ? ELDSImpactSurface::Wood
			: W == TEXT("stone") ? ELDSImpactSurface::Stone : W == TEXT("flesh") ? ELDSImpactSurface::Flesh : W == TEXT("armor") ? ELDSImpactSurface::Armor : ELDSImpactSurface::Energy;
		Impact(S, Point, Normal, Fwd, FLinearColor(0.6f, 1.f, 0.7f));
	}
	else if (W == TEXT("smoke") || W == TEXT("dust"))
	{
		// a row of puffs of rising albedo, to judge the lighting: 0.1 0.25 0.5 0.8 (smoke) in front of the player
		const FVector Right = Fwd.Cross(FVector::UpVector).GetSafeNormal();
		const float Alb[] = { 0.1f, 0.25f, 0.5f, 0.8f };
		for (int32 i = 0; i < 4; ++i)
		{
			FLDSEmit E; E.bAdd = false; E.Flip = W == TEXT("smoke") ? LDSFlip::Smoke : LDSFlip::Dust;
			E.Pos = Loc + Fwd * 700.f + Right * (i - 1.5f) * 190.f + FVector(0, 0, -40.f);
			E.Life = 6.f; E.Size0 = E.Size1 = 220.f; E.Color0 = E.Color1 = FLinearColor(Alb[i], Alb[i], Alb[i]); E.Alpha = 1.f; E.Drag = 10.f; E.Frame0 = 0.5f; E.Frame1 = 0.6f;
			Emit(E);
		}
	}
	else if (W == TEXT("flamehold")) { EnsureReady(); HoldMuzzle = Loc + Fwd * 60.f - FVector(0, 0, 15); HoldDir = Fwd; HoldUntil = GetWorld()->GetTimeSeconds() + 6.0; HoldNext = 0.0; }
	else if (W == TEXT("flame")) { FlameStream(Loc + Fwd * 60.f - FVector(0, 0, 15), Fwd, 900.f, false, true, Point, Normal); }
	else if (W == TEXT("rail")) { RailBeam(Loc + Fwd * 60.f - FVector(0, 0, 15), Point, FLinearColor(0.5f, 0.83f, 1.f)); }
	else if (W == TEXT("ray")) { RayRings(Loc + Fwd * 60.f, Point, FLinearColor(0.6f, 1.f, 0.7f)); }
	else if (W == TEXT("decal"))
	{
		FHitResult G;
		const FVector At = Loc + FVector(Fwd.X, Fwd.Y, 0).GetSafeNormal() * 300.f;
		if (GetWorld()->LineTraceSingleByChannel(G, At + FVector(0, 0, 200), At - FVector(0, 0, 500), ECC_Visibility, Params))
		{
			const FVector R = FVector::CrossProduct(Fwd, FVector::UpVector).GetSafeNormal();
			PlaceDecal(G.ImpactPoint + G.Normal * 0.5f - R * 70.f, G.Normal, 0, 12.f, 60.f);
			PlaceDecal(G.ImpactPoint + G.Normal * 0.5f, G.Normal, 1, 150.f, 60.f);
			PlaceDecal(G.ImpactPoint + G.Normal * 0.5f + R * 90.f, G.Normal, 2, 70.f, 60.f);
			PlaceDecal(G.ImpactPoint + G.Normal * 0.5f + R * 180.f, G.Normal, 3, 40.f, 60.f);
		}
	}
	else if (W.StartsWith(TEXT("look")))
	{
		PC->SetControlRotation(FRotator(FCString::Atof(*W.Mid(4)), Rot.Yaw, 0.f));
	}
	else if (W == TEXT("casings"))
	{
		const FVector Right = Fwd.Cross(FVector::UpVector).GetSafeNormal();
		for (int32 i = 0; i < 6; ++i) { EjectCasing(Loc + Fwd * 60.f + Right * 12.f, Right, Fwd, FVector::ZeroVector, i % 3 == 2, 1.4f); }
	}
}

namespace
{
	FAutoConsoleCommandWithWorldAndArgs GLDSFxCommand(
		TEXT("LDSFX"),
		TEXT("LDSFX <explosion|ground|wood|stone|flesh|armor|energy|flame|rail|ray|decal|casings> spawns that effect where the player is looking"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (ULDSWeaponFX* Fx = ULDSWeaponFX::Get(World))
			{
				Fx->DebugShow(Args.Num() ? Args[0] : TEXT("explosion"));
			}
		}));
}
