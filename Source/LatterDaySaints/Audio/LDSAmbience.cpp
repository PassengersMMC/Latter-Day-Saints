#include "Audio/LDSAmbience.h"

#include "Audio/LDSSound.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundMix.h"

static TAutoConsoleVariable<int32> CVarAmbience(TEXT("lds.Audio.Ambience"), 1, TEXT("Spawn the woods/town ambience loops in game worlds."));

ALDSAmbienceActor::ALDSAmbienceActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	auto MakeLoop = [this](const TCHAR* Name)
	{
		UAudioComponent* C = CreateDefaultSubobject<UAudioComponent>(Name);
		C->SetupAttachment(GetRootComponent());
		C->bAutoActivate = false;
		C->bAllowSpatialization = false;   // 2D stereo bed
		C->bIsUISound = false;
		return C;
	};
	WoodsLoop = MakeLoop(TEXT("WoodsLoop"));
	TownLoop = MakeLoop(TEXT("TownLoop"));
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

	// equal-power cross-fade
	WoodsLoop->SetVolumeMultiplier(WoodsVolume * FMath::Cos(TownBlend * HALF_PI));
	TownLoop->SetVolumeMultiplier(TownVolume * FMath::Sin(TownBlend * HALF_PI));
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
