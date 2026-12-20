#include "UI/LDSGunsmithSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Kismet/GameplayStatics.h"
#include "Menu/LDSMenuGameMode.h"
#include "Menu/LDSMenuSubsystem.h"
#include "UI/LDSGunsmithWidget.h"
#include "Weapons/Attachments/LDSAttachmentSubsystem.h"
#include "Weapons/LDSWeaponComponent.h"
#include "World/LDSShopComponent.h"

static constexpr int32 LDSGunsmithViewportZ = 58;

void ULDSGunsmithSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ULDSGunsmithSubsystem::Tick), 0.f);
}

void ULDSGunsmithSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	Close();
	Super::Deinitialize();
}

bool ULDSGunsmithSubsystem::CanOpenHere(UWorld* World, APlayerController* PC) const
{
	if (!World || !PC || !World->IsGameWorld() || World->GetAuthGameMode<ALDSMenuGameMode>() || World->GetNetMode() == NM_DedicatedServer) { return false; }
	const APawn* Pawn = PC->GetPawn();
	return Pawn && Pawn->FindComponentByClass<ULDSWeaponComponent>();
}

bool ULDSGunsmithSubsystem::Tick(float)
{
	ULocalPlayer* LP = GetLocalPlayer();
	UWorld* World = LP ? LP->GetWorld() : nullptr;
	if (!World || !World->IsGameWorld()) { return true; }
	if (World != LastWorld.Get())
	{
		if (Widget.IsValid() && GEngine && GEngine->GameViewport) { GEngine->GameViewport->RemoveViewportWidgetContent(Widget.ToSharedRef()); }
		Widget.Reset();
		bPausedWorld = false;
		LastWorld = World;
		BoundPC.Reset();
	}
	APlayerController* PC = LP->GetPlayerController(World);
	if (PC && PC != BoundPC.Get() && CanOpenHere(World, PC)) { BindInput(PC); }
	// the pawn died or the pause menu came up under it: let go
	if (Widget.IsValid() && (!PC || !PC->GetPawn())) { Close(); }
	return true;
}

void ULDSGunsmithSubsystem::BindInput(APlayerController* PC)
{
	ULocalPlayer* LP = GetLocalPlayer();
	UEnhancedInputLocalPlayerSubsystem* Input = LP ? LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	UEnhancedInputComponent* Component = Cast<UEnhancedInputComponent>(PC->InputComponent);
	if (!Input || !Component) { return; }
	if (!OpenAction)
	{
		OpenAction = NewObject<UInputAction>(this, TEXT("IA_LDSGunsmith"));
		OpenAction->ValueType = EInputActionValueType::Boolean;
		OpenContext = NewObject<UInputMappingContext>(this, TEXT("IMC_LDSGunsmith"));
		OpenContext->MapKey(OpenAction, EKeys::B);
		OpenContext->MapKey(OpenAction, EKeys::Gamepad_FaceButton_Top);
	}
	Input->AddMappingContext(OpenContext, 90);
	Component->BindAction(OpenAction, ETriggerEvent::Started, this, &ULDSGunsmithSubsystem::Open);
	BoundPC = PC;
}

void ULDSGunsmithSubsystem::Open()
{
	ULocalPlayer* LP = GetLocalPlayer();
	UWorld* World = LP ? LP->GetWorld() : nullptr;
	APlayerController* PC = World ? LP->GetPlayerController(World) : nullptr;
	if (!CanOpenHere(World, PC) || !GEngine || !GEngine->GameViewport || Widget.IsValid()) { return; }
	if (const ULDSMenuSubsystem* Menu = LP->GetSubsystem<ULDSMenuSubsystem>()) { if (Menu->IsPaused()) { return; } }
	ULDSWeaponComponent* Weapons = PC->GetPawn()->FindComponentByClass<ULDSWeaponComponent>();
	Weapons->StopFire();
	Weapons->StopAim();

	TWeakObjectPtr<ULDSGunsmithSubsystem> Weak(this);
	Widget = SNew(SLDSGunsmithWidget)
		.Weapons(Weapons)
		.OnClose(FSimpleDelegate::CreateLambda([Weak] { if (Weak.IsValid()) Weak->Close(); }));
	GEngine->GameViewport->AddViewportWidgetContent(Widget.ToSharedRef(), LDSGunsmithViewportZ);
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
	if (FSlateApplication::IsInitialized()) { FSlateApplication::Get().SetAllUserFocus(Widget, EFocusCause::SetDirectly); }
}

void ULDSGunsmithSubsystem::Close()
{
	if (!Widget.IsValid()) { return; }
	ULocalPlayer* LP = GetLocalPlayer();
	UWorld* World = LP ? LP->GetWorld() : nullptr;
	if (GEngine && GEngine->GameViewport) { GEngine->GameViewport->RemoveViewportWidgetContent(Widget.ToSharedRef()); }
	Widget.Reset();
	if (ULDSAttachmentSubsystem* Sub = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<ULDSAttachmentSubsystem>() : nullptr)
	{
		Sub->SetPreview(false);
	}
	if (World && bPausedWorld) { UGameplayStatics::SetGamePaused(World, false); }
	bPausedWorld = false;
	if (APlayerController* PC = World ? LP->GetPlayerController(World) : nullptr)
	{
		PC->SetShowMouseCursor(false);
		PC->SetInputMode(FInputModeGameOnly());
		PC->FlushPressedKeys();
	}
}

// ---------------------------------------------------------------- console, for scripted checks
//   LDSGunsmith open | close | kit <n> | slot <slot> | pick <id|none> | back | status

static void LDSGunsmithRun(const TArray<FString>& Args, UWorld* World)
{
	const FString Cmd = Args.Num() > 0 ? Args[0].ToLower() : FString(TEXT("status"));
	ULocalPlayer* LP = GEngine ? GEngine->GetFirstGamePlayer(World) : nullptr;
	ULDSGunsmithSubsystem* Sub = LP ? LP->GetSubsystem<ULDSGunsmithSubsystem>() : nullptr;
	if (!Sub) { return; }
#if !UE_BUILD_SHIPPING
	if (Cmd == TEXT("forge"))   // test only: raise the weapon in hand to forge level N (the real forge costs points)
	{
		APlayerController* PC = LP->GetPlayerController(World);
		ULDSWeaponComponent* Weapons = PC && PC->GetPawn() ? PC->GetPawn()->FindComponentByClass<ULDSWeaponComponent>() : nullptr;
		ULDSShopComponent* Shop = PC ? ULDSShopComponent::Get(PC->GetPawn()) : nullptr;
		if (Weapons && Shop)
		{
			const FName Key = Weapons->GetCurrentWeapon().Key;
			const int32 Want = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 10;
			while (Shop->GetForgeLevel(Key) < Want) { Shop->ForgeWeapon(Key); }
			UE_LOG(LogTemp, Display, TEXT("LDSGunsmith: %s forge level %d"), *Key.ToString(), Shop->GetForgeLevel(Key));
		}
		return;
	}
#endif
	if (Cmd == TEXT("open")) { Sub->Open(); }
	else if (Cmd == TEXT("close")) { Sub->Close(); }
	const TSharedPtr<SLDSGunsmithWidget> W = SLDSGunsmithWidget::GetActive();
	if (W.IsValid())
	{
		if (Cmd == TEXT("kit") && Args.Num() > 1) { W->SelectKit(FCString::Atoi(*Args[1])); }
		else if (Cmd == TEXT("slot") && Args.Num() > 1) { W->OpenSlot(FName(*Args[1])); }
		else if (Cmd == TEXT("pick") && Args.Num() > 1) { W->Choose(Args[1].ToLower() == TEXT("none") ? NAME_None : FName(*Args[1])); }
		else if (Cmd == TEXT("back")) { W->Back(); }
		UE_LOG(LogTemp, Display, TEXT("LDSGunsmith: %s"), *W->Describe());
	}
	else { UE_LOG(LogTemp, Display, TEXT("LDSGunsmith: closed")); }
}

static FAutoConsoleCommandWithWorldAndArgs GLDSGunsmithCommand(TEXT("LDSGunsmith"),
	TEXT("LDSGunsmith open|close|kit <n>|slot <slot>|pick <id|none>|back|status"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&LDSGunsmithRun));
