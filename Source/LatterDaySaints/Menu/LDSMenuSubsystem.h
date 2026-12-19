#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "LDSMenuSubsystem.generated.h"

class APlayerController;
class SLDSMenuWidget;
class UInputAction;
class UInputMappingContext;

/**
 * Per local player: the in-game pause menu, and the one place that re-applies the saved options (volumes) on every level change.
 *
 * Esc (and a gamepad's Start) is bound here with an Enhanced Input action and mapping context created in code, so the character and
 * game mode need to know nothing about it. In a single-player game the menu pauses the world. It is never active on the main menu map
 * (ALDSMenuGameMode) or in a world that has no player controller.
 */
UCLASS()
class LATTERDAYSAINTS_API ULDSMenuSubsystem : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintCallable, Category = "Menu")
	void TogglePause();
	UFUNCTION(BlueprintCallable, Category = "Menu")
	void SetPaused(bool bPause);
	UFUNCTION(BlueprintPure, Category = "Menu")
	bool IsPaused() const { return Widget.IsValid(); }

private:
	bool Tick(float DeltaTime);
	bool CanPauseHere(UWorld* World, APlayerController* PC) const;
	void BindInput(APlayerController* PC);

	FTSTicker::FDelegateHandle TickHandle;
	TWeakObjectPtr<UWorld> LastWorld;
	TWeakObjectPtr<APlayerController> BoundPC;
	float WorldAge = 0.f;
	bool bAudioApplied = false;
	bool bPausedWorld = false;
	TSharedPtr<SLDSMenuWidget> Widget;

	UPROPERTY(Transient) TObjectPtr<UInputAction> PauseAction;
	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> PauseContext;
};
