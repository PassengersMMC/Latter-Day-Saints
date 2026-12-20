#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "LDSAtmosphereDirector.generated.h"

class ADirectionalLight;
class ASkyLight;
class AExponentialHeightFog;
class AVolumetricCloud;
class ASkyAtmosphere;
class APostProcessVolume;
class AWindDirectionalSource;
class AAtmosphericFog;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UMaterialParameterCollection;
class UMaterialInstanceDynamic;
class ULightComponent;
class ALDSWaveDirector;

DECLARE_LOG_CATEGORY_EXTERN(LogLDSAtmos, Log, All);

/** Everything the director blends. Intensities are multiples of what the level was built with; the rest are absolute. */
struct FLDSAtmoState
{
	// Sun (the level's DirectionalLight) and moon (the director's own, atmosphere light index 1). Rotation is pitch/yaw in degrees: pitch -90 is straight down.
	float SunPitch = -42.f, SunYaw = -35.f, SunMul = 1.f;
	FLinearColor SunColor = FLinearColor::White;
	float SunAngle = 0.5357f;        // the sun disk's angular diameter in degrees (also softens its shadows): the red sun is a big one
	float SunVolScatter = 1.f;       // directional light's volumetric scattering intensity multiplier
	float SunDisk = 1.f;
	float MoonPitch = -50.f, MoonYaw = 40.f, MoonMul = 0.f;   // MoonMul is a multiple of the baseline sun intensity
	FLinearColor MoonColor = FLinearColor(0.62f, 0.74f, 1.f);
	float SkyMul = 1.f;
	FLinearColor SkyTint = FLinearColor::White;
	// Height fog
	float FogDensityMul = 1.f, FogFalloffMul = 1.f;
	FLinearColor FogColor = FLinearColor::White;     // multiplies the level's inscattering luminance
	float FogColorAdd = 0.f;                          // luminance added to the fog colour (so a night fog is not simply black)
	FLinearColor FogAddColor = FLinearColor::Black;
	float VolAlbedoMix = 0.f;                         // 0 = level albedo, 1 = VolAlbedo
	FLinearColor VolAlbedo = FLinearColor(0.9f, 0.9f, 0.9f);
	float VolExtinction = 1.f;
	float VolScatterDist = 0.2f;
	FLinearColor VolEmissive = FLinearColor::Black;
	// Second fog layer: the ground mist
	float Fog2Density = 0.f, Fog2Falloff = 0.4f, Fog2Height = 0.f;
	float MistFollow = 0.f;                           // 1 = the fog actor rides at the player's feet so the mist hugs the ground wherever they stand
	// Grade (a private post process volume above the level's)
	float Saturation = 1.f, Contrast = 1.f, Gamma = 1.f, Bloom = 1.f, Vignette = 0.4f;
	FLinearColor Gain = FLinearColor::White;
	FLinearColor Tint = FLinearColor::White;          // scene colour tint
	FLinearColor Lift = FLinearColor::Black;          // additive floor for the blacks (readable woods at night)
	float ExposureMinEV = -0.5f, ExposureBias = 0.f;
	// World
	float Stars = 0.f;
	float Rain = 0.f, Wind = 0.f, Storm = 0.f;       // Storm drives lightning and the wet-down
	float MieMul = 1.f, RayleighMul = 1.f;          // sky atmosphere scattering: a big Mie scale whitens the sky into overcast
	float CloudDark = 0.f;                            // 0..1: the cloud material's StormClouds switch (dark, heavy clouds)
	float CloudCoverAdd = 0.f, CloudDensityMul = 1.f; // on top of the level's cloud coverage and density
	float LampMul = 1.f;                              // town lamps and windows
	float RainBright = 1.f;
	float LightShafts = 0.f;                          // sun light-shaft bloom (golden hour, red mist)
};

/**
 * Time of day, weather and the red mist. Finds the level's sun, sky light, fog, clouds and post process volume, and blends
 * between named presets over a few seconds. Spawned by ULDSAtmosphereSubsystem into any game world
 * that has a DirectionalLight and a SkyAtmosphere.
 *
 * Console: LDSAtmos <preset> [seconds] | auto | list | flash | status.  Presets: Afternoon Golden Dusk Night Dawn Storm RedMist RedMistNight Day RedSun.
 * With a wave director that UsesDayCycle() the hook follows its day phase (Day / Afternoon / Night / RedSun, docs/time_of_day.md).
 */
UCLASS(NotPlaceable, Transient)
class LATTERDAYSAINTS_API ALDSAtmosphereDirector : public AActor
{
	GENERATED_BODY()

public:
	ALDSAtmosphereDirector();

	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	/** Blend to a preset by name. Returns false for an unknown name. Switches off the gameplay hook until SetAuto(true). */
	UFUNCTION(BlueprintCallable, Category = "Atmosphere")
	bool SetPreset(FName Name, float BlendTime = 4.f);
	/** Same, without touching the hook mode: used by the gameplay hook itself. */
	bool BlendTo(FName Name, float BlendTime);
	UFUNCTION(BlueprintCallable, Category = "Atmosphere")
	void SetAuto(bool bOn) { bAuto = bOn; LastHookKey = -999; }
	UFUNCTION(BlueprintPure, Category = "Atmosphere")
	FName GetPresetName() const { return TargetName; }
	UFUNCTION(BlueprintCallable, Category = "Atmosphere")
	void TriggerLightning(float ThunderDelayOverride = -1.f);
	static TArray<FName> PresetNames();
	/** Tuning: set a field of a preset by name (LDSAtmosSet <preset> <Field> <v...>). Re-applies it at once if it is the current target. */
	bool SetField(FName Preset, const FString& Field, const TArray<float>& V);
	FString Describe() const;

	/** The gameplay hook: which preset the wave director's state asks for. Edit this to change what plays when. */
	static FName PresetForWaveState(int32 Wave, bool bRunning, bool bLull);
	/** Queues presets to blend through one after another (the sunset goes Golden, Dusk, Night); clears any chain in progress. */
	void BlendChain(const TArray<TPair<FName, float>>& Steps);
	float HookBlendTime = 4.f;

	/** Blend finished, ignoring the slow weather drifts. */
	bool IsSettled() const { return Elapsed >= Duration; }

protected:
	virtual void BeginPlay() override;

private:
	void FindLevelActors();
	void BuildPresets();
	void Apply(const FLDSAtmoState& S, float Dt);
	void UpdateHook();
	void UpdateLightning(float Dt);
	void UpdateRain(const FLDSAtmoState& S, const FVector& Cam, float Dt);
	void ScanLamps();
	bool GetCamera(FVector& Loc, FVector& Floor) const;
	static FLDSAtmoState Lerp(const FLDSAtmoState& A, const FLDSAtmoState& B, float T);

	// Found in the level
	TWeakObjectPtr<ADirectionalLight> Sun;
	TWeakObjectPtr<ASkyLight> Sky;
	TWeakObjectPtr<AExponentialHeightFog> Fog;
	TWeakObjectPtr<AVolumetricCloud> Clouds;
	TWeakObjectPtr<ASkyAtmosphere> SkyAtm;
	float BaseMie = 0.004f, BaseRayleigh = 0.03f;
	TWeakObjectPtr<APostProcessVolume> LevelPPV;
	UPROPERTY(Transient) TObjectPtr<ADirectionalLight> Moon;
	UPROPERTY(Transient) TObjectPtr<APostProcessVolume> Grade;
	UPROPERTY(Transient) TObjectPtr<AWindDirectionalSource> Wind;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> RainMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> StarDome;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> StarMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CloudMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialParameterCollection> MPC;
	float BaseCloudCover = 0.5f, BaseCloudDensity = 1.f;

	// Level baseline (what "Afternoon" is)
	float BaseSunLux = 10.f, BaseSkyLux = 1.f, BaseFogDensity = 0.01f, BaseFogFalloff = 0.2f, BaseFogZ = 0.f, BaseVolScatter = 1.f, BaseVolExt = 1.f, BaseVolDist = 0.2f, BaseSunDisk = 1.f;
	FLinearColor BaseFogColor = FLinearColor::White, BaseVolAlbedo = FLinearColor::White, BaseSunColor = FLinearColor::White, BaseSkyColor = FLinearColor::White;
	float BaseExposureMin = -0.5f;
	FRotator BaseSunRot = FRotator(-42.f, -35.f, 0.f);
	// the sun's last applied rotation: it moves in small steps, not every frame (a sun turning every frame re-renders every shadow page and makes shadows crawl on grazing surfaces such as door jambs)
	FRotator AppliedSunRot = FRotator(1000.f, 0.f, 0.f);
	bool bBaselineTaken = false;

	TMap<FName, FLDSAtmoState> Presets;
	FLDSAtmoState Cur, From, To;
	FName TargetName = "Afternoon";
	float Elapsed = 1.f, Duration = 1.f;

	// Hook
	bool bAuto = true;
	int32 LastHookKey = -999;
	float NextHookPoll = 0.f;
	TWeakObjectPtr<ALDSWaveDirector> Waves;
	int32 LastPhaseKey = -1;
	TArray<TPair<FName, float>> Chain;   // blends still to come after the current one

	// Weather state
	float Wet = 0.f, GustPhase = 0.f;
	float Flash = 0.f, FlashAge = 99.f, NextStrike = 6.f;
	struct FThunder { float At; FVector Loc; float Vol; float Pitch = 1.f; };
	TArray<FThunder> Thunders;
	float Clock = 0.f;
	float SmoothFloorZ = 0.f; bool bFloorInit = false;
	float ForcedBase = 0.f;

	// Lamps
	TMap<TWeakObjectPtr<ULightComponent>, float> Lamps;
	int32 LastLevelCount = -1;
	float NextLampScan = 0.f;
	float AppliedLampMul = -1.f;
};

/** Spawns the director in every game world that has a sun and a sky atmosphere. lds.Atmos.Enable 0 turns it off. */
UCLASS()
class LATTERDAYSAINTS_API ULDSAtmosphereSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	ALDSAtmosphereDirector* GetDirector() const { return Director; }

private:
	UPROPERTY(Transient) TObjectPtr<ALDSAtmosphereDirector> Director;
};
