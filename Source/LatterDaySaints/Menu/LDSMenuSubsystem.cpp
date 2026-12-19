#include "Menu/LDSMenuSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Kismet/GameplayStatics.h"
#include "Menu/LDSMenuGameMode.h"
#include "Menu/LDSMenuSettings.h"
#include "Menu/LDSMenuWidget.h"

static constexpr int32 LDSMenuViewportZ = 60;

void ULDSMenuSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	FLDSMenuSettings::Load();
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ULDSMenuSubsystem::Tick), 0.f);
}

void ULDSMenuSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	if (Widget.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Widget.ToSharedRef());
	}
	Widget.Reset();
	Super::Deinitialize();
}

bool ULDSMenuSubsystem::CanPauseHere(UWorld* World, APlayerController* PC) const
{
	return World && PC && World->IsGameWorld() && !World->GetAuthGameMode<ALDSMenuGameMode>()
		&& World->GetNetMode() != NM_DedicatedServer;
}

bool ULDSMenuSubsystem::Tick(float DeltaTime)
{
	ULocalPlayer* LP = GetLocalPlayer();
	UWorld* World = LP ? LP->GetWorld() : nullptr;
	if (!World || !World->IsGameWorld()) return true;

	if (World != LastWorld.Get())
	{
		// A new level: the old menu (if any) died with its viewport content.
		if (Widget.IsValid() && GEngine && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(Widget.ToSharedRef());
		Widget.Reset();
		bPausedWorld = false;
		LastWorld = World;
		WorldAge = 0.f;
		bAudioApplied = false;
		BoundPC.Reset();
	}
	WorldAge += DeltaTime;
	APlayerController* PC = LP->GetPlayerController(World);
	if (PC && !bAudioApplied && WorldAge > 0.5f)
	{
		bAudioApplied = true;
		FLDSMenuSettings::ApplyAudio(World);
	}
	if (CanPauseHere(World, PC) && PC != BoundPC.Get())
	{
		BindInput(PC);
	}
	return true;
}

void ULDSMenuSubsystem::BindInput(APlayerController* PC)
{
	ULocalPlayer* LP = GetLocalPlayer();
	UEnhancedInputLocalPlayerSubsystem* Input = LP ? LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	UEnhancedInputComponent* Component = Cast<UEnhancedInputComponent>(PC->InputComponent);
	if (!Input || !Component) return;

	if (!PauseAction)
	{
		PauseAction = NewObject<UInputAction>(this, TEXT("IA_LDSPause"));
		PauseAction->ValueType = EInputActionValueType::Boolean;
		PauseAction->bTriggerWhenPaused = true;
		PauseContext = NewObject<UInputMappingContext>(this, TEXT("IMC_LDSPause"));
		PauseContext->MapKey(PauseAction, EKeys::Escape);
		PauseContext->MapKey(PauseAction, EKeys::Gamepad_Special_Right);
	}
	Input->AddMappingContext(PauseContext, 100);
	Component->BindAction(PauseAction, ETriggerEvent::Started, this, &ULDSMenuSubsystem::TogglePause);
	BoundPC = PC;
}

void ULDSMenuSubsystem::TogglePause()
{
	SetPaused(!IsPaused());
}

void ULDSMenuSubsystem::SetPaused(bool bPause)
{
	ULocalPlayer* LP = GetLocalPlayer();
	UWorld* World = LP ? LP->GetWorld() : nullptr;
	APlayerController* PC = World ? LP->GetPlayerController(World) : nullptr;
	if (!CanPauseHere(World, PC) || !GEngine || !GEngine->GameViewport) return;
	if (bPause == IsPaused()) return;

	if (bPause)
	{
		TWeakObjectPtr<ULDSMenuSubsystem> Weak(this);
		Widget = SNew(SLDSMenuWidget)
			.Mode(ELDSMenuMode::Pause)
			.World(World)
			.OnResume(FSimpleDelegate::CreateLambda([Weak] { if (Weak.IsValid()) Weak->SetPaused(false); }));
		GEngine->GameViewport->AddViewportWidgetContent(Widget.ToSharedRef(), LDSMenuViewportZ);
		if (World->GetNetMode() == NM_Standalone)
		{
			UGameplayStatics::SetGamePaused(World, true);
			bPausedWorld = true;
		}
		PC->SetShowMouseCursor(true);
		FInputModeGameAndUI Mode;
		Mode.SetWidgetToFocus(Widget);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Mode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(Mode);
		if (FSlateApplication::IsInitialized()) FSlateApplication::Get().SetAllUserFocus(Widget, EFocusCause::SetDirectly);
	}
	else
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Widget.ToSharedRef());
		Widget.Reset();
		if (bPausedWorld)
		{
			UGameplayStatics::SetGamePaused(World, false);
			bPausedWorld = false;
		}
		PC->SetShowMouseCursor(false);
		PC->SetInputMode(FInputModeGameOnly());
		PC->FlushPressedKeys();
	}
}

// ---------------------------------------------------------------- console, for scripted checks
//   LDSMenu pause | resume | open settings | open home | nav up/down/left/right/confirm/back | select <n> | status

static void LDSMenuRunCommand(const TArray<FString>& Args, UWorld* World)
{
	const FString Cmd = Args.Num() > 0 ? Args[0].ToLower() : FString();
	ULocalPlayer* LP = GEngine ? GEngine->GetFirstGamePlayer(World) : nullptr;
	ULDSMenuSubsystem* Sub = LP ? LP->GetSubsystem<ULDSMenuSubsystem>() : nullptr;
	if (Cmd == TEXT("pause")) { if (Sub) Sub->TogglePause(); return; }
	if (Cmd == TEXT("resume")) { if (Sub) Sub->SetPaused(false); return; }
	const TSharedPtr<SLDSMenuWidget> W = SLDSMenuWidget::GetActive();
	if (!W.IsValid()) { UE_LOG(LogTemp, Warning, TEXT("LDSMenu: no menu is showing")); return; }
	if (Cmd == TEXT("open")) { if (Args.Num() > 1 && Args[1].ToLower() == TEXT("settings")) W->OpenSettings(); else W->OpenHome(); }
	else if (Cmd == TEXT("nav") && Args.Num() > 1) { if (!W->SimulateNav(Args[1].ToLower())) UE_LOG(LogTemp, Warning, TEXT("LDSMenu: unknown nav %s"), *Args[1]); }
	else if (Cmd == TEXT("select") && Args.Num() > 1) W->SelectIndex(FCString::Atoi(*Args[1]));
	UE_LOG(LogTemp, Display, TEXT("LDSMenu: %s"), *W->Describe());
}

static FAutoConsoleCommandWithWorldAndArgs GLDSMenuCommand(TEXT("LDSMenu"),
	TEXT("LDSMenu pause|resume|open settings|open home|nav up/down/left/right/confirm/back|select <n>|status"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&LDSMenuRunCommand));
