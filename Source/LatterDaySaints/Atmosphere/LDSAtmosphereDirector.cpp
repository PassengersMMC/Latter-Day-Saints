#include "Atmosphere/LDSAtmosphereDirector.h"

#include "Audio/LDSSound.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/LightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Components/WindDirectionalSourceComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Engine/WindDirectionalSource.h"
#include "EngineUtils.h"
#include "Game/LDSWaveDirector.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Engine/RendererSettings.h"
#include "Scalability.h"

static TAutoConsoleVariable<float> CVarSunStep(TEXT("lds.atmos.SunStep"), 0.4f, TEXT("The sun turns in steps of this many degrees during a blend (0 = every frame). Steps keep the shadow cache and stop shadows crawling."));

DEFINE_LOG_CATEGORY(LogLDSAtmos);

static TAutoConsoleVariable<int32> CVarAtmosEnable(TEXT("lds.Atmos.Enable"), 1, TEXT("Spawn the atmosphere director (time of day, weather, red mist) in game worlds."));
static TAutoConsoleVariable<FString> CVarAtmosStart(TEXT("lds.Atmos.Start"), TEXT("Golden"), TEXT("Preset the director starts in (the browser game opens at golden hour), and returns to when no survival match is running."));
static TAutoConsoleVariable<int32> CVarAtmosRain(TEXT("lds.Atmos.RainDrops"), -1, TEXT("Rain streak instances. -1: 2200 on High and below, 4500 at Epic."));
static TAutoConsoleVariable<int32> CVarAtmosHook(TEXT("lds.Atmos.Hook"), 1, TEXT("1: presets follow the wave director (red mist during waves, weather and time of day in lulls)."));

static float SmoothStep01(float X) { X = FMath::Clamp(X, 0.f, 1.f); return X * X * (3.f - 2.f * X); }

#define LDS_FLOATS(X) \
	X(SunPitch) X(SunMul) X(SunAngle) X(SunVolScatter) X(SunDisk) X(MoonPitch) X(MoonMul) X(SkyMul) X(FogDensityMul) X(FogFalloffMul) X(FogColorAdd) \
	X(VolAlbedoMix) X(VolExtinction) X(VolScatterDist) X(Fog2Density) X(Fog2Falloff) X(Fog2Height) X(MistFollow) X(Saturation) X(Contrast) \
	X(Gamma) X(Bloom) X(Vignette) X(ExposureMinEV) X(ExposureBias) X(Stars) X(Rain) X(Wind) X(Storm) X(MieMul) X(RayleighMul) X(CloudDark) X(CloudCoverAdd) X(CloudDensityMul) X(LampMul) X(RainBright) X(LightShafts)
#define LDS_COLORS(X) X(SunColor) X(MoonColor) X(SkyTint) X(FogColor) X(FogAddColor) X(VolAlbedo) X(VolEmissive) X(Gain) X(Tint) X(Lift)

FLDSAtmoState ALDSAtmosphereDirector::Lerp(const FLDSAtmoState& A, const FLDSAtmoState& B, float T)
{
	FLDSAtmoState R = B;
#define F(N) R.N = FMath::Lerp(A.N, B.N, T);
#define K(N) R.N = FMath::Lerp(A.N, B.N, T);
	LDS_FLOATS(F)
	LDS_COLORS(K)
#undef F
#undef K
	R.SunYaw = A.SunYaw + FRotator::NormalizeAxis(B.SunYaw - A.SunYaw) * T;
	R.MoonYaw = A.MoonYaw + FRotator::NormalizeAxis(B.MoonYaw - A.MoonYaw) * T;
	return R;
}

ALDSAtmosphereDirector::ALDSAtmosphereDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	SetActorEnableCollision(false);
}

void ALDSAtmosphereDirector::FindLevelActors()
{
	UWorld* W = GetWorld();
	// The sun: the directional light that drives the atmosphere (index 0), else the first one.
	for (TActorIterator<ADirectionalLight> It(W); It; ++It)
	{
		if (*It == Moon) continue;
		UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(It->GetLightComponent());
		if (!L) continue;
		if (!Sun.IsValid() || (L->IsUsedAsAtmosphereSunLight() && L->GetAtmosphereSunLightIndex() == 0)) Sun = *It;
	}
	for (TActorIterator<ASkyLight> It(W); It; ++It) { Sky = *It; break; }
	for (TActorIterator<AExponentialHeightFog> It(W); It; ++It) { Fog = *It; break; }
	for (TActorIterator<AVolumetricCloud> It(W); It; ++It) { Clouds = *It; break; }
	for (TActorIterator<ASkyAtmosphere> It(W); It; ++It) { SkyAtm = *It; break; }
	for (TActorIterator<APostProcessVolume> It(W); It; ++It) { if (*It != Grade) { LevelPPV = *It; break; } }
}

void ALDSAtmosphereDirector::BeginPlay()
{
	Super::BeginPlay();
	UWorld* W = GetWorld();
	FindLevelActors();

	// ---- baseline: what the level was built with
	if (ADirectionalLight* S = Sun.Get())
	{
		UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(S->GetLightComponent());
		BaseSunLux = L->Intensity; BaseSunColor = L->GetLightColor(); BaseSunRot = S->GetActorRotation();
		BaseVolScatter = L->VolumetricScatteringIntensity; BaseSunDisk = 1.f;
		L->SetMobility(EComponentMobility::Movable);
	}
	if (ASkyLight* S = Sky.Get())
	{
		USkyLightComponent* L = S->GetLightComponent();
		BaseSkyLux = L->Intensity; BaseSkyColor = L->GetLightColor();
	}
	if (AExponentialHeightFog* F = Fog.Get())
	{
		UExponentialHeightFogComponent* C = F->GetComponent();
		BaseFogDensity = C->FogDensity; BaseFogFalloff = C->FogHeightFalloff; BaseFogColor = C->FogInscatteringLuminance;
		BaseVolAlbedo = FLinearColor(C->VolumetricFogAlbedo); BaseVolExt = C->VolumetricFogExtinctionScale; BaseVolDist = C->VolumetricFogScatteringDistribution;
		BaseFogZ = F->GetActorLocation().Z;
	}
	if (APostProcessVolume* P = LevelPPV.Get())
	{
		if (P->Settings.bOverride_AutoExposureMinBrightness) BaseExposureMin = P->Settings.AutoExposureMinBrightness;
	}
	if (ASkyAtmosphere* A = SkyAtm.Get())
	{
		if (USkyAtmosphereComponent* K = A->GetComponent()) { BaseMie = K->MieScatteringScale; BaseRayleigh = K->RayleighScatteringScale; }
	}
	bBaselineTaken = true;

	// ---- our own actors: moon, grade volume, wind, parameter collection
	MPC = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Atmosphere/MPC_Atmosphere.MPC_Atmosphere"));
	{
		FActorSpawnParameters P; P.ObjectFlags |= RF_Transient; P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		P.bDeferConstruction = true;
		Moon = W->SpawnActor<ADirectionalLight>(FVector(0, 0, 40000), FRotator(-48, 40, 0), P);
		if (Moon)
		{
			UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(Moon->GetLightComponent());
			L->SetMobility(EComponentMobility::Movable);
			L->SetAtmosphereSunLight(true);
			L->SetAtmosphereSunLightIndex(1);
			L->SetIntensity(0.f);
			L->SetLightColor(FLinearColor(0.62f, 0.74f, 1.f));
			L->SetCastShadows(true);
			L->SetVolumetricScatteringIntensity(1.f);
			Moon->FinishSpawning(Moon->GetTransform());
			Moon->SetActorHiddenInGame(false);
			L->SetVisibility(false);
		}
		FActorSpawnParameters P2; P2.ObjectFlags |= RF_Transient;
		Grade = W->SpawnActor<APostProcessVolume>(FVector::ZeroVector, FRotator::ZeroRotator, P2);
		if (Grade)
		{
			Grade->bUnbound = true; Grade->Priority = 50.f; Grade->BlendWeight = 1.f;
			FPostProcessSettings& S = Grade->Settings;
			S.bOverride_ColorSaturation = S.bOverride_ColorContrast = S.bOverride_ColorGamma = S.bOverride_ColorGain = S.bOverride_SceneColorTint = true;
			S.bOverride_ColorOffset = true;
			S.bOverride_VignetteIntensity = S.bOverride_BloomIntensity = S.bOverride_AutoExposureMinBrightness = S.bOverride_AutoExposureBias = true;
			S.AutoExposureMinBrightness = BaseExposureMin;
		}
		Wind = W->SpawnActor<AWindDirectionalSource>(FVector::ZeroVector, FRotator(0, 30, 0), P2);
		if (Wind) { Wind->GetComponent()->SetStrength(0.4f); Wind->GetComponent()->SetSpeed(0.4f); }
	}

	// ---- rain: instanced streaks whose positions are computed in the vertex shader (no CPU cost per drop)
	if (UMaterialInterface* RainMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Atmosphere/M_RainStreak.M_RainStreak")))
	{
		UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
		if (Plane)
		{
			RainMesh = NewObject<UInstancedStaticMeshComponent>(this, TEXT("Rain"));
			RainMesh->SetStaticMesh(Plane);
			RainMesh->SetMaterial(0, RainMat);
			RainMesh->SetCastShadow(false);
			RainMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			RainMesh->SetGenerateOverlapEvents(false);
			RainMesh->bReceivesDecals = false;
			RainMesh->SetCanEverAffectNavigation(false);
			RainMesh->bAffectDistanceFieldLighting = false;
			RainMesh->bAffectDynamicIndirectLighting = false;
			RainMesh->bVisibleInRayTracing = false;
			RainMesh->BoundsScale = 400.f;
			RainMesh->NumCustomDataFloats = 4;
			RainMesh->SetupAttachment(GetRootComponent());
			RainMesh->SetMobility(EComponentMobility::Movable);
			RainMesh->RegisterComponent();
			const bool bEpic = Scalability::GetQualityLevels().EffectsQuality >= 3;
			int32 N = CVarAtmosRain.GetValueOnGameThread();
			if (N < 0) N = bEpic ? 4500 : 2200;
			FRandomStream R(1863);
			TArray<FTransform> T; T.Reserve(N);
			for (int32 i = 0; i < N; ++i) T.Add(FTransform::Identity);
			RainMesh->AddInstances(T, false, false);
			for (int32 i = 0; i < N; ++i)
				for (int32 k = 0; k < 4; ++k) RainMesh->SetCustomDataValue(i, k, R.FRand(), false);
			RainMesh->MarkRenderStateDirty();
			RainMesh->SetVisibility(false);
		}
	}
	// ---- stars: an additive dome around the camera
	if (UMaterialInterface* StarMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Atmosphere/M_Stars.M_Stars")))
	{
		if (UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
		{
			StarDome = NewObject<UStaticMeshComponent>(this, TEXT("Stars"));
			StarDome->SetStaticMesh(Sphere);
			StarMID = UMaterialInstanceDynamic::Create(StarMat, this);
			StarDome->SetMaterial(0, StarMID);
			StarDome->SetCastShadow(false);
			StarDome->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			StarDome->bAffectDistanceFieldLighting = false;
			StarDome->bAffectDynamicIndirectLighting = false;
			StarDome->SetupAttachment(GetRootComponent());
			StarDome->SetMobility(EComponentMobility::Movable);
			StarDome->SetWorldScale3D(FVector(40000.f));
			StarDome->RegisterComponent();
			StarDome->SetVisibility(false);
		}
	}
	// ---- clouds: darken them through the material when it has a parameter for it
	if (AVolumetricCloud* VC = Clouds.Get())
	{
		if (UVolumetricCloudComponent* C = VC->FindComponentByClass<UVolumetricCloudComponent>())
		{
			if (UMaterialInterface* M = C->GetMaterial())
			{
				CloudMID = UMaterialInstanceDynamic::Create(M, this);
				CloudMID->GetScalarParameterValue(FName("Cloud_GlobalCoverage"), BaseCloudCover);
				CloudMID->GetScalarParameterValue(FName("Cloud_GlobalDensity"), BaseCloudDensity);
				C->SetMaterial(CloudMID);
				UE_LOG(LogLDSAtmos, Log, TEXT("Cloud material %s: coverage %.2f density %.2f"), *M->GetPathName(), BaseCloudCover, BaseCloudDensity);
			}
		}
	}

	BuildPresets();
	FString Start = CVarAtmosStart.GetValueOnGameThread();
	FName StartName(*Start);
	if (!Presets.Contains(StartName)) StartName = "Afternoon";
	TargetName = StartName;
	Cur = From = To = Presets[StartName];
	Elapsed = Duration = 1.f;
	ScanLamps();
	UE_LOG(LogLDSAtmos, Log, TEXT("Atmosphere director up in %s: sun=%s sky=%s fog=%s clouds=%s ppv=%s; start preset %s"), *W->GetName(),
		Sun.IsValid() ? TEXT("y") : TEXT("n"), Sky.IsValid() ? TEXT("y") : TEXT("n"), Fog.IsValid() ? TEXT("y") : TEXT("n"),
		Clouds.IsValid() ? TEXT("y") : TEXT("n"), LevelPPV.IsValid() ? TEXT("y") : TEXT("n"), *StartName.ToString());
	Apply(Cur, 0.f);
}

void ALDSAtmosphereDirector::EndPlay(const EEndPlayReason::Type Reason)
{
	// restore the baseline lamps
	for (auto& P : Lamps) if (ULightComponent* L = P.Key.Get()) L->SetIntensity(P.Value);
	if (Moon) Moon->Destroy();
	if (Grade) Grade->Destroy();
	if (Wind) Wind->Destroy();
	Super::EndPlay(Reason);
}

bool ALDSAtmosphereDirector::BlendTo(FName Name, float BlendTime)
{
	const FLDSAtmoState* S = Presets.Find(Name);
	if (!S) return false;
	Chain.Reset();
	From = Cur; To = *S; TargetName = Name;
	Elapsed = 0.f; Duration = FMath::Max(BlendTime, 0.0001f);
	if (BlendTime <= 0.f) { Cur = To; Elapsed = Duration; }
	return true;
}

void ALDSAtmosphereDirector::BlendChain(const TArray<TPair<FName, float>>& Steps)
{
	if (!Steps.Num()) return;
	BlendTo(Steps[0].Key, Steps[0].Value);   // clears the old chain
	for (int32 i = 1; i < Steps.Num(); ++i) Chain.Add(Steps[i]);
}

bool ALDSAtmosphereDirector::SetPreset(FName Name, float BlendTime)
{
	// accept any case
	for (const FName& N : PresetNames()) if (N.ToString().Equals(Name.ToString(), ESearchCase::IgnoreCase)) { Name = N; break; }
	if (!BlendTo(Name, BlendTime)) return false;
	bAuto = false;
	return true;
}

FName ALDSAtmosphereDirector::PresetForWaveState(int32 Wave, bool bRunning, bool bLull)
{
	if (!bRunning) return FName(*CVarAtmosStart.GetValueOnGameThread());
	if (!bLull) return (Wave > 0 && Wave % 5 == 0) ? FName("RedMistNight") : FName("RedMist");
	if (Wave > 0 && Wave % 5 == 0) return "Dawn";
	static const FName Lulls[5] = { "Golden", "Afternoon", "Storm", "Golden", "Dusk" };
	return Lulls[Wave % 5];
}

void ALDSAtmosphereDirector::UpdateHook()
{
	if (!bAuto || CVarAtmosHook.GetValueOnGameThread() == 0) return;
	if (!Waves.IsValid())
	{
		for (TActorIterator<ALDSWaveDirector> It(GetWorld()); It; ++It) { Waves = *It; break; }
		if (!Waves.IsValid()) return;
	}
	const ALDSWaveDirector* WD = Waves.Get();
	const bool bRun = WD->IsRunning() && !WD->IsWiped();
	if (bRun && WD->UsesDayCycle())
	{
		// The day cycle: the preset follows the wave director's phase.
		const ELDSDayPhase Ph = WD->GetDayPhase();
		const int32 PKey = WD->GetWave() * 8 + 4 + (int32)Ph;
		if (PKey == LastHookKey) return;
		LastHookKey = PKey;
		static const TCHAR* Names[4] = { TEXT("Day"), TEXT("Afternoon"), TEXT("Night"), TEXT("RedSun") };
		const FName Want = Names[(int32)Ph];
		if (Want == TargetName && Chain.Num() == 0) return;
		const FName Was = TargetName;
		UE_LOG(LogLDSAtmos, Log, TEXT("Hook: wave %d phase %s -> %s (was %s)"), WD->GetWave(), Names[(int32)Ph], *Want.ToString(), *Was.ToString());
		if (Ph == ELDSDayPhase::Night && (Was == "Afternoon" || Chain.Num() > 0 || Was == "Golden"))
		{
			// The sunset: the sun goes down through a golden hour and a dusk, about ten seconds in all.
			const float T = FMath::Max(WD->SunsetBlendSeconds, 3.f);
			BlendChain({ { FName("Golden"), T * 0.35f }, { FName("Dusk"), T * 0.3f }, { FName("Night"), T * 0.35f } });
		}
		else
		{
			float T = 4.f;
			if (Ph == ELDSDayPhase::Day) T = Was == "RedSun" ? 8.f : 6.f;           // the wave is cleared: night or red sun lifts
			else if (Ph == ELDSDayPhase::Afternoon) T = 5.f;                       // the bell
			else if (Ph == ELDSDayPhase::RedSun) T = 7.f;
			BlendTo(Want, T);
		}
		return;
	}
	const int32 Key = bRun ? (WD->GetWave() * 4 + (WD->IsLull() ? 2 : 1)) : -1;
	if (Key == LastHookKey) return;
	LastHookKey = Key;
	const FName P = PresetForWaveState(WD->GetWave(), bRun, WD->IsLull());
	if (P != TargetName)
	{
		UE_LOG(LogLDSAtmos, Log, TEXT("Hook: wave %d running=%d lull=%d -> %s"), WD->GetWave(), bRun, WD->IsLull(), *P.ToString());
		BlendTo(P, HookBlendTime);
	}
}

bool ALDSAtmosphereDirector::GetCamera(FVector& Loc, FVector& Floor) const
{
	if (const APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0))
	{
		if (PC->PlayerCameraManager) Loc = PC->PlayerCameraManager->GetCameraLocation();
		else if (const APawn* P = PC->GetPawn()) Loc = P->GetActorLocation();
		else return false;
		Floor = Loc - FVector(0, 0, 160);
		if (const APawn* P = PC->GetPawn())
		{
			float R, H; P->GetSimpleCollisionCylinder(R, H);
			Floor = P->GetActorLocation() - FVector(0, 0, H);
		}
		return true;
	}
	return false;
}

void ALDSAtmosphereDirector::ScanLamps()
{
	UWorld* W = GetWorld();
	for (TObjectIterator<UPointLightComponent> It; It; ++It)
	{
		UPointLightComponent* L = *It;
		if (L->GetWorld() != W || L->IsTemplate() || !L->IsRegistered()) continue;
		const AActor* O = L->GetOwner();
		if (!O || O == this) continue;
		if (L->Mobility == EComponentMobility::Movable && (O->IsA<APawn>() || O->GetAttachParentActor())) continue;   // muzzle flashes, fireballs, wisps: not lamps
		if (!Lamps.Contains(L)) Lamps.Add(L, L->Intensity);
	}
	LastLevelCount = W->GetNumLevels();
	AppliedLampMul = -1.f;
}

void ALDSAtmosphereDirector::TriggerLightning(float ThunderDelayOverride)
{
	FlashAge = 0.f;
	FVector Cam, Floor;
	if (!GetCamera(Cam, Floor)) return;
	const float Delay = ThunderDelayOverride >= 0.f ? ThunderDelayOverride : FMath::FRandRange(0.5f, 4.5f);
	const FVector Dir = FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), 0.f).GetSafeNormal();
	// The later the thunder, the farther the strike: quieter and deeper, and the nearest ones crack.
	const float Far = FMath::Clamp(Delay / 4.5f, 0.f, 1.f);
	Thunders.Add({ Clock + Delay, Cam + Dir * FMath::Lerp(5000.f, 15000.f, Far), FMath::FRandRange(0.8f, 1.f) * FMath::Lerp(1.f, 0.65f, Far), FMath::Lerp(1.08f, 0.88f, Far) * FMath::FRandRange(0.97f, 1.03f) });
	UE_LOG(LogTemp, Log, TEXT("[atmos] lightning: thunder in %.1f s from %.0f m"), Delay, FMath::Lerp(50.f, 150.f, Far));
}

void ALDSAtmosphereDirector::UpdateLightning(float Dt)
{
	const float Storm = Cur.Storm;
	if (Storm > 0.6f)
	{
		NextStrike -= Dt;
		if (NextStrike <= 0.f) { NextStrike = FMath::FRandRange(8.f, 21.f); TriggerLightning(); }
	}
	else NextStrike = FMath::Max(NextStrike, 3.f + FMath::FRand() * 4.f);
	FlashAge += Dt;
	Flash = FMath::Exp(-13.f * FlashAge) + 0.42f * FMath::Exp(-FMath::Square(FlashAge - 0.18f) / 0.002f);
	if (FlashAge > 2.f) Flash = 0.f;
	for (int32 i = Thunders.Num() - 1; i >= 0; --i)
	{
		if (Clock >= Thunders[i].At)
		{
			const FThunder T = Thunders[i];
			Thunders.RemoveAtSwap(i);
			if (ULDSSound::LoadSfx("thunder")) { UE_LOG(LogTemp, Log, TEXT("[atmos] thunder (vol %.2f pitch %.2f)"), T.Vol, T.Pitch); ULDSSound::PlayNamedAtLocation(this, "thunder", T.Loc, ELDSAttenuation::GunFar, T.Vol, T.Pitch); }
			else ULDSSound::PlayNamedAtLocation(this, "explosion", T.Loc, ELDSAttenuation::GunFar, 0.55f * T.Vol, FMath::FRandRange(0.28f, 0.4f));   // stand-in until thunder.wav exists
		}
	}
}

void ALDSAtmosphereDirector::UpdateRain(const FLDSAtmoState& S, const FVector& Cam, float Dt)
{
	// the browser's climate: wetness fills while it rains and dries slowly
	Wet = FMath::Clamp(Wet + Dt * (S.Rain * 0.09f - 0.016f), 0.f, 1.f);
	GustPhase += Dt;
	const float Gust = 0.5f + 0.32f * FMath::Sin(0.74f * GustPhase) + 0.18f * FMath::Sin(1.63f * GustPhase + 1.3f) + S.Storm * 0.64f;
	if (RainMesh)
	{
		const bool bOn = S.Rain > 0.01f;
		if (RainMesh->IsVisible() != bOn) RainMesh->SetVisibility(bOn);
		if (bOn) RainMesh->SetWorldLocation(Cam);
	}
	if (Wind)
	{
		Wind->GetComponent()->SetStrength(FMath::Lerp(0.25f, 2.f, S.Wind) * Gust);
		Wind->GetComponent()->SetSpeed(FMath::Lerp(0.3f, 1.4f, S.Wind));
	}
	if (MPC)
	{
		if (UMaterialParameterCollectionInstance* I = GetWorld()->GetParameterCollectionInstance(MPC))
		{
			I->SetScalarParameterValue("Rain", S.Rain);
			I->SetScalarParameterValue("Wetness", Wet);
			I->SetScalarParameterValue("Storm", S.Storm);
			I->SetScalarParameterValue("Gust", Gust);
			I->SetScalarParameterValue("Mist", FMath::Clamp(S.MistFollow, 0.f, 1.f));
			I->SetScalarParameterValue("RainBright", S.RainBright);
			I->SetScalarParameterValue("Night", FMath::Clamp(1.f - S.SunMul * 2.f, 0.f, 1.f));
			I->SetVectorParameterValue("CameraPos", FLinearColor(Cam.X, Cam.Y, Cam.Z, 0));
			I->SetVectorParameterValue("WindDir", FLinearColor(0.7f * Gust * S.Wind, 0.25f * Gust * S.Wind, 0, 0));
		}
	}
}

void ALDSAtmosphereDirector::Apply(const FLDSAtmoState& S, float Dt)
{
	FVector Cam = FVector::ZeroVector, Floor = FVector::ZeroVector;
	const bool bCam = GetCamera(Cam, Floor);
	const float Fl = Flash * S.Storm;

	if (ADirectionalLight* SunA = Sun.Get())
	{
		UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(SunA->GetLightComponent());
		const float Lux = BaseSunLux * S.SunMul;
		const bool bVis = Lux > 0.01f;
		L->SetVisibility(bVis);
		L->SetCastShadows(Lux > 1.5f);   // a faint sun at dusk is only a sky glow: one shadow-casting light at a time
		if (bVis)
		{
			L->SetIntensity(Lux);
			L->SetLightColor(BaseSunColor * S.SunColor);
			L->SetVolumetricScatteringIntensity(BaseVolScatter * S.SunVolScatter);
			L->SetEnableLightShaftBloom(S.LightShafts > 0.3f);
			L->SetBloomScale(0.25f * S.LightShafts); L->SetBloomThreshold(0.f);
		}
		{
			const FRotator Want(S.SunPitch, S.SunYaw, 0.f);
			const float Step = CVarSunStep.GetValueOnGameThread();
			const bool bSettled = Elapsed >= Duration;
			const FRotator D = (Want - AppliedSunRot).GetNormalized();
			if (Step <= 0.f || FMath::Abs(D.Pitch) >= Step || FMath::Abs(D.Yaw) >= Step || (bSettled && !D.IsNearlyZero(0.001f)))
			{
				SunA->SetActorRotation(Want);
				AppliedSunRot = Want;
			}
		}
		if (!FMath::IsNearlyEqual(L->LightSourceAngle, S.SunAngle, 0.01f)) L->SetLightSourceAngle(S.SunAngle);
		L->SetAtmosphereSunDiskColorScale(FLinearColor(S.SunDisk, S.SunDisk, S.SunDisk, 1.f));
	}
	if (Moon)
	{
		UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(Moon->GetLightComponent());
		const float Lux = BaseSunLux * S.MoonMul;
		const bool bVis = Lux > 0.002f;
		L->SetVisibility(bVis);
		L->SetCastShadows(Lux > 0.1f);
		if (bVis) { L->SetIntensity(Lux); L->SetLightColor(S.MoonColor); }
		Moon->SetActorRotation(FRotator(S.MoonPitch, S.MoonYaw, 0.f));
	}
	if (ASkyLight* SkyA = Sky.Get())
	{
		USkyLightComponent* L = SkyA->GetLightComponent();
		L->SetIntensity(BaseSkyLux * S.SkyMul * (1.f + Fl * 6.f));
		L->SetLightColor(BaseSkyColor * S.SkyTint);
	}
	if (AExponentialHeightFog* FogA = Fog.Get())
	{
		UExponentialHeightFogComponent* C = FogA->GetComponent();
		C->SetFogDensity(BaseFogDensity * S.FogDensityMul);
		C->SetFogHeightFalloff(BaseFogFalloff * S.FogFalloffMul);
		C->SetFogInscatteringColor(BaseFogColor * S.FogColor * (1.f + Fl * 4.f) + S.FogAddColor * S.FogColorAdd);
		C->SetVolumetricFogAlbedo(FLinearColor::LerpUsingHSV(BaseVolAlbedo, S.VolAlbedo, S.VolAlbedoMix).ToFColor(true));
		C->SetVolumetricFogExtinctionScale(BaseVolExt * S.VolExtinction);
		C->SetVolumetricFogScatteringDistribution(S.VolScatterDist);
		C->SetVolumetricFogEmissive(S.VolEmissive * (1.f + Fl * 30.f));
		// the ground mist breathes and drifts: slow, out-of-step waves in its density and thickness
		const float Sw = 1.f + 0.28f * FMath::Sin(Clock * 0.31f) + 0.17f * FMath::Sin(Clock * 0.83f + 1.3f);
		const float Sf = 1.f + 0.22f * FMath::Sin(Clock * 0.23f + 2.1f) + 0.12f * FMath::Sin(Clock * 0.61f);
		C->SetSecondFogDensity(S.Fog2Density * Sw);
		C->SetSecondFogHeightFalloff(S.Fog2Falloff * Sf);
		C->SetSecondFogHeightOffset(S.Fog2Height);
		// the mist rides at the player's feet so it hugs the ground wherever they stand (the valley floor is not flat)
		if (bCam)
		{
			if (!bFloorInit) { SmoothFloorZ = Floor.Z; bFloorInit = true; }
			SmoothFloorZ = FMath::FInterpTo(SmoothFloorZ, Floor.Z, Dt, 0.8f);
		}
		const float Z = FMath::Lerp(BaseFogZ, bFloorInit ? SmoothFloorZ : BaseFogZ, S.MistFollow);
		if (!FMath::IsNearlyEqual(FogA->GetActorLocation().Z, Z, 1.f)) FogA->SetActorLocation(FVector(FogA->GetActorLocation().X, FogA->GetActorLocation().Y, Z));
	}
	if (Grade)
	{
		FPostProcessSettings& P = Grade->Settings;
		P.ColorSaturation = FVector4(S.Saturation, S.Saturation, S.Saturation, 1.f);
		P.ColorContrast = FVector4(S.Contrast, S.Contrast, S.Contrast, 1.f);
		P.ColorGamma = FVector4(S.Gamma, S.Gamma, S.Gamma, 1.f);
		P.ColorGain = FVector4(S.Gain.R, S.Gain.G, S.Gain.B, 1.f);
		P.SceneColorTint = S.Tint;
		P.ColorOffset = FVector4(S.Lift.R, S.Lift.G, S.Lift.B, 0.f);
		P.VignetteIntensity = S.Vignette;
		P.BloomIntensity = S.Bloom * (1.f + Fl * 3.f);
		P.AutoExposureMinBrightness = S.ExposureMinEV;
		P.AutoExposureBias = S.ExposureBias - Fl * 1.5f;
	}
	if (StarDome)
	{
		const bool bOn = S.Stars > 0.01f;
		if (StarDome->IsVisible() != bOn) StarDome->SetVisibility(bOn);
		if (bOn && bCam) StarDome->SetWorldLocation(Cam);
		if (StarMID) StarMID->SetScalarParameterValue("Alpha", S.Stars);
	}
	if (ASkyAtmosphere* A = SkyAtm.Get())
	{
		if (USkyAtmosphereComponent* K = A->GetComponent())
		{
			const float M = BaseMie * S.MieMul, R = BaseRayleigh * S.RayleighMul;
			if (!FMath::IsNearlyEqual(K->MieScatteringScale, M, M * 0.002f)) K->SetMieScatteringScale(M);
			if (!FMath::IsNearlyEqual(K->RayleighScatteringScale, R, R * 0.002f)) K->SetRayleighScatteringScale(R);
		}
	}
	if (CloudMID)
	{
		CloudMID->SetScalarParameterValue("StormClouds", S.CloudDark);
		CloudMID->SetScalarParameterValue("Cloud_GlobalCoverage", FMath::Clamp(BaseCloudCover + S.CloudCoverAdd, -2.f, 2.f));
		CloudMID->SetScalarParameterValue("Cloud_GlobalDensity", BaseCloudDensity * S.CloudDensityMul);
	}
	// town lamps
	if (!FMath::IsNearlyEqual(AppliedLampMul, S.LampMul, 0.002f))
	{
		AppliedLampMul = S.LampMul;
		for (auto It = Lamps.CreateIterator(); It; ++It)
		{
			if (ULightComponent* L = It.Key().Get()) L->SetIntensity(It.Value() * S.LampMul);
			else It.RemoveCurrent();
		}
	}
	UpdateRain(S, Cam, Dt);
}

void ALDSAtmosphereDirector::Tick(float Dt)
{
	Super::Tick(Dt);
	Clock += Dt;
	if (Elapsed < Duration)
	{
		Elapsed = FMath::Min(Elapsed + Dt, Duration);
		Cur = Lerp(From, To, SmoothStep01(Elapsed / Duration));
	}
	if (Elapsed >= Duration && Chain.Num() > 0)
	{
		const TPair<FName, float> Next = Chain[0];
		TArray<TPair<FName, float>> Rest = Chain; Rest.RemoveAt(0);
		BlendTo(Next.Key, Next.Value);
		Chain = MoveTemp(Rest);
	}
	if (Clock >= NextHookPoll) { NextHookPoll = Clock + 0.5f; UpdateHook(); }
	if (GetWorld()->GetNumLevels() != LastLevelCount && Clock >= NextLampScan) { NextLampScan = Clock + 2.f; ScanLamps(); }
	UpdateLightning(Dt);
	Apply(Cur, Dt);
}

bool ALDSAtmosphereDirector::SetField(FName Preset, const FString& Field, const TArray<float>& V)
{
	FLDSAtmoState* S = Presets.Find(Preset);
	if (!S || !V.Num()) return false;
	bool bDone = false;
#define F(N) if (Field.Equals(TEXT(#N), ESearchCase::IgnoreCase)) { S->N = V[0]; bDone = true; }
#define K(N) if (Field.Equals(TEXT(#N), ESearchCase::IgnoreCase)) { S->N = FLinearColor(V[0], V.IsValidIndex(1) ? V[1] : V[0], V.IsValidIndex(2) ? V[2] : V[0], 1.f); bDone = true; }
	LDS_FLOATS(F)
	LDS_COLORS(K)
#undef F
#undef K
	if (Field.Equals(TEXT("SunYaw"), ESearchCase::IgnoreCase)) { S->SunYaw = V[0]; bDone = true; }
	if (Field.Equals(TEXT("MoonYaw"), ESearchCase::IgnoreCase)) { S->MoonYaw = V[0]; bDone = true; }
	if (bDone && Preset == TargetName) { To = *S; Elapsed = 0.f; Duration = 0.0001f; From = *S; Cur = *S; }
	return bDone;
}

FString ALDSAtmosphereDirector::Describe() const
{
	return FString::Printf(TEXT("preset=%s%s blend=%.1f/%.1fs sunMul=%.2f moonMul=%.3f sky=%.2f fog=%.2f fog2=%.3f rain=%.2f wet=%.2f stars=%.2f lamps=%.2f lamps_found=%d cloudCov=%.2f auto=%d rainInst=%d rainVis=%d"),
		*TargetName.ToString(), Elapsed < Duration ? TEXT(" (blending)") : TEXT(""), Elapsed, Duration, Cur.SunMul, Cur.MoonMul, Cur.SkyMul, Cur.FogDensityMul, Cur.Fog2Density, Cur.Rain, Wet, Cur.Stars, Cur.LampMul, Lamps.Num(), [this]{ float V = -99.f; if (CloudMID) CloudMID->GetScalarParameterValue(FName("Cloud_GlobalCoverage"), V); return V; }(), bAuto ? 1 : 0, RainMesh ? RainMesh->GetInstanceCount() : -1, RainMesh && RainMesh->IsVisible() ? 1 : 0);
}

// ------------------------------------------------------------------------------------------------------------------------------
bool ULDSAtmosphereSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* W = Cast<UWorld>(Outer);
	return W && W->IsGameWorld() && W->WorldType != EWorldType::GamePreview && W->GetNetMode() != NM_DedicatedServer && !IsRunningCommandlet()
		&& Super::ShouldCreateSubsystem(Outer);
}

void ULDSAtmosphereSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (CVarAtmosEnable.GetValueOnGameThread() == 0) return;
	bool bSun = false, bSky = false;
	for (TActorIterator<ADirectionalLight> It(&InWorld); It; ++It) { bSun = true; break; }
	for (TActorIterator<ASkyAtmosphere> It(&InWorld); It; ++It) { bSky = true; break; }
	if (!bSun || !bSky) return;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	P.ObjectFlags |= RF_Transient;
	Director = InWorld.SpawnActor<ALDSAtmosphereDirector>(FVector::ZeroVector, FRotator::ZeroRotator, P);
}

// ------------------------------------------------------------------------------------------------------------------------------
static void AtmosCommand(const TArray<FString>& Args, UWorld* World)
{
	ULDSAtmosphereSubsystem* Sub = World ? World->GetSubsystem<ULDSAtmosphereSubsystem>() : nullptr;
	ALDSAtmosphereDirector* D = Sub ? Sub->GetDirector() : nullptr;
	if (!D) { UE_LOG(LogLDSAtmos, Warning, TEXT("LDSAtmos: no director in this world (needs a DirectionalLight and a SkyAtmosphere)")); return; }
	if (!Args.Num() || Args[0].Equals(TEXT("status"), ESearchCase::IgnoreCase)) { UE_LOG(LogLDSAtmos, Display, TEXT("LDSAtmos %s"), *D->Describe()); return; }
	if (Args[0].Equals(TEXT("list"), ESearchCase::IgnoreCase))
	{
		FString S; for (const FName& N : ALDSAtmosphereDirector::PresetNames()) S += N.ToString() + TEXT(" ");
		UE_LOG(LogLDSAtmos, Display, TEXT("LDSAtmos presets: %s"), *S); return;
	}
	if (Args[0].Equals(TEXT("auto"), ESearchCase::IgnoreCase)) { D->SetAuto(true); UE_LOG(LogLDSAtmos, Display, TEXT("LDSAtmos: following the wave director")); return; }
	if (Args[0].Equals(TEXT("flash"), ESearchCase::IgnoreCase)) { D->TriggerLightning(Args.Num() > 1 ? FCString::Atof(*Args[1]) : -1.f); return; }
	const float T = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 4.f;
	if (!D->SetPreset(FName(*Args[0]), T)) { UE_LOG(LogLDSAtmos, Warning, TEXT("LDSAtmos: unknown preset '%s' (try LDSAtmos list)"), *Args[0]); }
	else { UE_LOG(LogLDSAtmos, Display, TEXT("LDSAtmos -> %s over %.1fs"), *Args[0], T); }
}

static void AtmosSetCommand(const TArray<FString>& Args, UWorld* World)
{
	ULDSAtmosphereSubsystem* Sub = World ? World->GetSubsystem<ULDSAtmosphereSubsystem>() : nullptr;
	ALDSAtmosphereDirector* D = Sub ? Sub->GetDirector() : nullptr;
	if (!D || Args.Num() < 3) return;
	TArray<float> V; for (int32 i = 2; i < Args.Num(); ++i) V.Add(FCString::Atof(*Args[i]));
	if (!D->SetField(FName(*Args[0]), Args[1], V)) { UE_LOG(LogLDSAtmos, Warning, TEXT("LDSAtmosSet: no preset/field %s %s"), *Args[0], *Args[1]); }
}

static FAutoConsoleCommandWithWorldAndArgs GAtmosSetCmd(TEXT("LDSAtmosSet"),
	TEXT("LDSAtmosSet <Preset> <Field> <value...>: tune a preset field live (colours take r g b)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(AtmosSetCommand));

static FAutoConsoleCommandWithWorldAndArgs GAtmosCmd(TEXT("LDSAtmos"),
	TEXT("LDSAtmos <Afternoon|Golden|Dusk|Night|Dawn|Storm|RedMist|RedMistNight|Day|RedSun> [seconds] | auto | list | flash [thunderDelay] | status"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(AtmosCommand));
