#include "Menu/LDSMenuGameMode.h"

#include "Atmosphere/LDSAtmosphereDirector.h"
#include "Camera/CameraActor.h"
#include "HAL/IConsoleManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Menu/LDSMenuSettings.h"
#include "Menu/LDSMenuWidget.h"

ALDSMenuGameMode::ALDSMenuGameMode()
{
	DefaultPawnClass = nullptr;
	HUDClass = nullptr;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
}

void ALDSMenuGameMode::StartPlay()
{
	Super::StartPlay();
	FLDSMenuSettings::Load();
	for (TActorIterator<ACameraActor> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(TEXT("LDSMenuCamera")) || !Camera.IsValid())
		{
			Camera = *It;
		}
	}
	if (Camera.IsValid())
	{
		CameraBase = Camera->GetActorTransform();
	}
	// Coming back from a game: viewport widgets of the destroyed world (the HUD's, which it cannot remove once its world is gone) outlive the travel.
	if (GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveAllViewportWidgets();
	}
	// The title screen is not the game: no HUD read-outs, no on-screen engine messages.
	if (IConsoleVariable* Hud = IConsoleManager::Get().FindConsoleVariable(TEXT("lds.HUD")))
	{
		Hud->Set(0, ECVF_SetByGameSetting);
		bHidHud = true;
	}
	if (GEngine)
	{
		bHidMessages = GEngine->bEnableOnScreenDebugMessages;
		GEngine->bEnableOnScreenDebugMessages = false;
	}
}

void ALDSMenuGameMode::Restore()
{
	if (bHidHud)
	{
		if (IConsoleVariable* Hud = IConsoleManager::Get().FindConsoleVariable(TEXT("lds.HUD"))) Hud->Set(1, ECVF_SetByGameSetting);
		bHidHud = false;
	}
	if (GEngine && bHidMessages)
	{
		GEngine->bEnableOnScreenDebugMessages = true;
		bHidMessages = false;
	}
}

void ALDSMenuGameMode::LightGoldenHour()
{
	UWorld* World = GetWorld();
	// The atmosphere director owns the sun, sky and fog: ask it for its Golden preset (the sun low ahead of the camera, warm haze).
	if (ULDSAtmosphereSubsystem* Atmos = World->GetSubsystem<ULDSAtmosphereSubsystem>())
	{
		if (ALDSAtmosphereDirector* Director = Atmos->GetDirector())
		{
			bGolden = Director->SetPreset(TEXT("Golden"), 0.f);
			if (bGolden) return;
		}
		else
		{
			return;   // not spawned yet: try again next tick
		}
	}
	bGolden = true;
	if (SunPitch > 0.f) return;
	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		It->SetActorRotation(FRotator(SunPitch, SunYaw, 0.f));
		if (UDirectionalLightComponent* C = Cast<UDirectionalLightComponent>(It->GetLightComponent()))
		{
			C->SetLightColor(SunColor);
		}
	}
	for (TActorIterator<ASkyLight> It(World); It; ++It)
	{
		if (USkyLightComponent* C = It->GetLightComponent()) C->RecaptureSky();
	}
}

void ALDSMenuGameMode::EnsureUI()
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !GEngine || !GEngine->GameViewport || !FSlateApplication::IsInitialized()) return;
	if (!Widget.IsValid())
	{
		Widget = SNew(SLDSMenuWidget).Mode(ELDSMenuMode::Main).World(GetWorld());
		GEngine->GameViewport->AddViewportWidgetContent(Widget.ToSharedRef(), 50);
		PC->SetShowMouseCursor(true);
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(Widget);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
		FSlateApplication::Get().SetAllUserFocus(Widget, EFocusCause::SetDirectly);
	}
	if (!bViewSet && Camera.IsValid())
	{
		PC->SetViewTarget(Camera.Get());
		bViewSet = true;
	}
}

void ALDSMenuGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	EnsureUI();
	if (!bGolden && Time > 0.1f) LightGoldenHour();
	if (Camera.IsValid())
	{
		const FVector Right = CameraBase.GetRotation().GetRightVector();
		const float A = Time * 0.12f;
		FVector Pos = CameraBase.GetLocation() + Right * FMath::Sin(A) * DriftDistance + FVector(0.f, 0.f, FMath::Sin(A * 0.7f) * DriftDistance * 0.15f);
		FRotator Rot = CameraBase.Rotator();
		Rot.Yaw += FMath::Sin(A + 1.2f) * DriftYaw;
		Camera->SetActorLocationAndRotation(Pos, Rot);
	}
}

void ALDSMenuGameMode::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Widget.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Widget.ToSharedRef());
	}
	Widget.Reset();
	Restore();
	Super::EndPlay(Reason);
}
