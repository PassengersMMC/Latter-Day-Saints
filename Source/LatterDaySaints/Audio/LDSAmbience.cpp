#include "Audio/LDSAmbience.h"

#include "Audio/LDSSound.h"
#include "Atmosphere/LDSAtmosphereDirector.h"
#include "Game/LDSWaveDirector.h"
#include "Engine/World.h"
#include "Math/RotationMatrix.h"
#include "EngineUtils.h"
#include "Sound/ReverbEffect.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Math/RotationMatrix.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundMix.h"

static TAutoConsoleVariable<int32> CVarInterior(TEXT("lds.Audio.Interior"), -1, TEXT("Interior reverb: -1 automatic (roof and wall traces), 0 off, 1 forced on (for testing)."));
static TAutoConsoleVariable<int32> CVarStings(TEXT("lds.Audio.Stings"), 1, TEXT("Play the wave start and wave end music stings."));

static const FName InteriorReverbTag(TEXT("LDSInterior"));

static TAutoConsoleVariable<int32> CVarMusicPad(TEXT("lds.Audio.MusicPad"), 1, TEXT("Play the background chord pad (music_drone)."));
static TAutoConsoleVariable<int32> CVarAmbience(TEXT("lds.Audio.Ambience"), 1, TEXT("Spawn the woods/town ambience loops in game worlds."));

ALDSAmbienceActor::ALDSAmbienceActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	WoodsLoop = MakeBed(TEXT("WoodsLoop"));
	TownLoop = MakeBed(TEXT("TownLoop"));
	NightLoop = MakeBed(TEXT("NightLoop"));
	StormLoop = MakeBed(TEXT("StormLoop"));
	RainLightLoop = MakeBed(TEXT("RainLightLoop"));
	RainHeavyLoop = MakeBed(TEXT("RainHeavyLoop"));
	MusicLoop = MakeBed(TEXT("MusicLoop"));
}

UAudioComponent* ALDSAmbienceActor::MakeBed(const TCHAR* Name)
{
	UAudioComponent* C = CreateDefaultSubobject<UAudioComponent>(Name);
	C->SetupAttachment(GetRootComponent());
	C->bAutoActivate = false;
	C->bAllowSpatialization = false;   // 2D stereo bed
	C->bIsUISound = false;
	return C;
}

bool ALDSAmbienceActor::GetListener(FVector& Out) const
{
	if (const UWorld* W = GetWorld())
	{
		if (const APlayerController* PC = UGameplayStatics::GetPlayerController(W, 0))
		{
			if (PC->PlayerCameraManager)
			{
				Out = PC->PlayerCameraManager->GetCameraLocation();
				return true;
			}
			if (const APawn* P = PC->GetPawn())
			{
				Out = P->GetActorLocation();
				return true;
			}
		}
	}
	return false;
}

void ALDSAmbienceActor::BeginPlay()
{
	Super::BeginPlay();
	USoundBase* Woods = ULDSSound::LoadSfx("amb_woods");
	USoundBase* Town = ULDSSound::LoadSfx("amb_town");
	if (Woods) { WoodsLoop->SetSound(Woods); WoodsLoop->SetVolumeMultiplier(0.f); WoodsLoop->Play(); }
	if (Town) { TownLoop->SetSound(Town); TownLoop->SetVolumeMultiplier(0.f); TownLoop->Play(); }
	// weather beds start silent and are faded in by UpdateWeather; a sound at volume 0 is virtualised, so they cost almost nothing while off
	struct FBed { UAudioComponent* C; const TCHAR* Name; };
	for (const FBed& B : { FBed{ NightLoop, TEXT("amb_night") }, FBed{ StormLoop, TEXT("amb_storm") }, FBed{ RainLightLoop, TEXT("rain_light") }, FBed{ RainHeavyLoop, TEXT("rain_heavy") } })
	{
		if (USoundBase* S = ULDSSound::LoadSfx(B.Name)) { B.C->SetSound(S); B.C->SetVolumeMultiplier(0.f); B.C->Play(); }
	}
	if (CVarMusicPad.GetValueOnGameThread() != 0)
	{
		if (USoundBase* M = ULDSSound::LoadSfx("music_drone")) { MusicLoop->SetSound(M); MusicLoop->SetVolumeMultiplier(0.f); MusicLoop->Play(); }
	}
	UE_LOG(LogLDSAudio, Log, TEXT("Ambience started: woods=%s town=%s (components playing: %d/%d)"),
		Woods ? TEXT("yes") : TEXT("MISSING"), Town ? TEXT("yes") : TEXT("MISSING"), WoodsLoop->IsPlaying() ? 1 : 0, TownLoop->IsPlaying() ? 1 : 0);
	SetActorTickEnabled(true);
}

void ALDSAmbienceActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	FVector L;
	if (!GetListener(L)) return;

	const float D = FVector2D::Distance(FVector2D(L.X, L.Y), TownCentre);
	const float Target = 1.f - FMath::SmoothStep(TownFadeInner, TownFadeOuter, D);
	SmoothedBlend = SmoothedBlend < 0.f ? Target : FMath::FInterpTo(SmoothedBlend, Target, DeltaSeconds, 1.5f);
	TownBlend = SmoothedBlend;

	const float Now = GetWorld()->GetTimeSeconds();
	if (Now >= NextInteriorPoll) { NextInteriorPoll = Now + 0.2f; UpdateInterior(L); }
	if (Now >= NextWeatherPoll) { NextWeatherPoll = Now + 0.25f; UpdateWeather(0.25f); }
	if (Now >= NextStingPoll) { NextStingPoll = Now + 0.25f; UpdateStings(); }

	// indoors the outdoor beds are muffled; rain still pattering on the roof is heard at a lower level
	InteriorMul = FMath::FInterpTo(InteriorMul, bInterior ? 0.4f : 1.f, DeltaSeconds, 2.5f);
	RainLevel = FMath::FInterpTo(RainLevel, WeatherRain, DeltaSeconds, 0.7f);
	NightLevel = FMath::FInterpTo(NightLevel, WeatherNight, DeltaSeconds, 0.5f);
	StormLevel = FMath::FInterpTo(StormLevel, WeatherStorm, DeltaSeconds, 0.6f);

	// weather ducks the fair-weather beds (a storm drowns the birds)
	const float Duck = 1.f - 0.75f * FMath::Max(RainLevel, StormLevel);
	const float Fair = Duck * InteriorMul;
	// equal-power cross-fade
	WoodsLoop->SetVolumeMultiplier(WoodsVolume * FMath::Cos(TownBlend * HALF_PI) * Fair);
	TownLoop->SetVolumeMultiplier(TownVolume * FMath::Sin(TownBlend * HALF_PI) * Fair);
	const float Dry = 1.f - 0.6f * (bInterior ? 1.f : 0.f);
	NightLoop->SetVolumeMultiplier(0.8f * NightLevel * InteriorMul * (1.f - 0.8f * RainLevel));
	StormLoop->SetVolumeMultiplier(0.9f * StormLevel * (bInterior ? 0.5f : 1.f));
	const float Heavy = FMath::SmoothStep(0.45f, 0.85f, RainLevel);
	RainLightLoop->SetVolumeMultiplier(0.7f * RainLevel * (1.f - Heavy) * Dry);
	RainHeavyLoop->SetVolumeMultiplier(0.85f * RainLevel * Heavy * Dry);
	// the browser runs its pad at half the music setting, always on; fade it in over the first seconds
	MusicLevel = FMath::FInterpTo(MusicLevel, 1.f, DeltaSeconds, 0.3f);
	MusicLoop->SetVolumeMultiplier(0.5f * MusicLevel * (bInterior ? 0.7f : 1.f));
}

namespace
{
	/** Pulls "key=1.23" out of ALDSAtmosphereDirector::Describe(). */
	float ReadField(const FString& S, const TCHAR* Key)
	{
		const int32 I = S.Find(Key, ESearchCase::CaseSensitive);
		return I == INDEX_NONE ? 0.f : FCString::Atof(*S.Mid(I + FCString::Strlen(Key)));
	}
}

void ALDSAmbienceActor::UpdateWeather(float)
{
	const ULDSAtmosphereSubsystem* Sub = GetWorld()->GetSubsystem<ULDSAtmosphereSubsystem>();
	const ALDSAtmosphereDirector* D = Sub ? Sub->GetDirector() : nullptr;
	if (!D) { WeatherRain = WeatherNight = WeatherStorm = 0.f; return; }
	const FString Desc = D->Describe();
	WeatherRain = FMath::Clamp(ReadField(Desc, TEXT(" rain=")), 0.f, 1.f);
	WeatherNight = FMath::SmoothStep(0.25f, 0.9f, ReadField(Desc, TEXT(" stars=")));   // stars fade in with the dark
	const FString P = D->GetPresetName().ToString();
	WeatherStorm = P == TEXT("Storm") ? 1.f : ((P.StartsWith(TEXT("RedMist")) || P == TEXT("RedSun")) ? 0.45f : (WeatherRain > 0.6f ? 0.6f : 0.f));
}

void ALDSAmbienceActor::SetInterior(bool bOn, float Size)
{
	RoomSize = Size;
	if (bOn == bInterior) return;
	bInterior = bOn;
	UWorld* W = GetWorld();
	if (bOn)
	{
		if (!InteriorReverb)
		{
			InteriorReverb = NewObject<UReverbEffect>(this, TEXT("LDSInteriorReverb"));
			InteriorReverb->Density = 0.9f; InteriorReverb->Diffusion = 0.85f; InteriorReverb->Gain = 0.32f; InteriorReverb->GainHF = 0.7f;
			InteriorReverb->DecayHFRatio = 0.7f; InteriorReverb->ReflectionsGain = 0.35f; InteriorReverb->ReflectionsDelay = 0.012f;
			InteriorReverb->LateGain = 0.9f; InteriorReverb->LateDelay = 0.02f; InteriorReverb->AirAbsorptionGainHF = 0.94f;
		}
		InteriorReverb->DecayTime = FMath::GetMappedRangeValueClamped(FVector2D(250.f, 1500.f), FVector2D(0.5f, 1.8f), Size);   // a cabin rings less than a hall
		UGameplayStatics::ActivateReverbEffect(W, InteriorReverb, InteriorReverbTag, 1.f, 0.8f, 0.4f);
	}
	else
	{
		UGameplayStatics::DeactivateReverbEffect(W, InteriorReverbTag);
	}
	UE_LOG(LogLDSAudio, Log, TEXT("Interior reverb %s (room %.1f m, decay %.2f s)"), bOn ? TEXT("ON") : TEXT("OFF"), Size / 100.f, bOn && InteriorReverb ? InteriorReverb->DecayTime : 0.f);
}

void ALDSAmbienceActor::UpdateInterior(const FVector& L)
{
	const int32 Force = CVarInterior.GetValueOnGameThread();
	if (Force >= 0) { SetInterior(Force > 0, Force > 0 ? 500.f : 0.f); return; }

	// indoors = a roof within 7 m overhead AND walls on most sides within 9 m. Nine short visibility traces at 5 Hz.
	UWorld* W = GetWorld();
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LDSInteriorProbe), false);
	if (const APlayerController* PC = UGameplayStatics::GetPlayerController(W, 0)) { if (const APawn* P = PC->GetPawn()) Q.AddIgnoredActor(P); }
	FHitResult H;
	const bool bRoof = W->LineTraceSingleByChannel(H, L, L + FVector(0, 0, 700.f), ECC_Visibility, Q);
	int32 Walls = 0;
	float Sum = 0.f;
	if (bRoof)
	{
		for (int32 i = 0; i < 8; ++i)
		{
			const FVector Dir = FRotationMatrix(FRotator(0.f, i * 45.f, 0.f)).GetUnitAxis(EAxis::X);
			if (W->LineTraceSingleByChannel(H, L, L + Dir * 900.f, ECC_Visibility, Q)) { ++Walls; Sum += H.Distance; }
		}
	}
	const bool bNow = bRoof && Walls >= 5;
	// hysteresis: three polls (0.6 s) in agreement before switching
	InteriorVotes = FMath::Clamp(InteriorVotes + (bNow ? 1 : -1), -3, 3);
	if (InteriorVotes >= 3 && !bInterior) SetInterior(true, Walls ? Sum / Walls * 2.f : 500.f);
	else if (InteriorVotes <= -3 && bInterior) SetInterior(false, 0.f);
}

void ALDSAmbienceActor::UpdateStings()
{
	if (CVarStings.GetValueOnGameThread() == 0) return;
	UWorld* W = GetWorld();
	if (!Waves.IsValid())
	{
		for (TActorIterator<ALDSWaveDirector> It(W); It; ++It) { Waves = *It; break; }
		if (!Waves.IsValid()) return;
	}
	const bool bRun = Waves->IsRunning(), bLull = Waves->IsLull();
	const int32 Wave = Waves->GetWave();
	if (bStingInit)
	{
		if (Wave != LastWave && bRun && !bLull) ULDSSound::PlayUI(this, TEXT("sting_wave_start"), 0.7f);   // a wave begins
		else if (bLull && !bWasLull && bRun) ULDSSound::PlayUI(this, TEXT("sting_wave_end"), 0.7f);        // the last of it falls
	}
	bStingInit = true;
	LastWave = Wave; bWasRunning = bRun; bWasLull = bLull;
}

bool ULDSAudioSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* W = Cast<UWorld>(Outer);
	return W && W->IsGameWorld() && W->WorldType != EWorldType::GamePreview && W->GetNetMode() != NM_DedicatedServer && !IsRunningCommandlet()
		&& Super::ShouldCreateSubsystem(Outer);
}

void ULDSAudioSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (CVarAmbience.GetValueOnGameThread() == 0) return;

	if (USoundMix* Mix = Cast<USoundMix>(FSoftObjectPath(TEXT("/Game/Audio/Control/SM_Default.SM_Default")).TryLoad()))
	{
		UGameplayStatics::PushSoundMixModifier(&InWorld, Mix);
	}

	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	P.ObjectFlags |= RF_Transient;
	Ambience = InWorld.SpawnActor<ALDSAmbienceActor>(FVector::ZeroVector, FRotator::ZeroRotator, P);
	UE_LOG(LogLDSAudio, Log, TEXT("Spawned ambience actor in %s"), *InWorld.GetName());
}
