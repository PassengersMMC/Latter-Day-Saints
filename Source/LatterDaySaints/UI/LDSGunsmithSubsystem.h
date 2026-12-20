#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "LDSGunsmithSubsystem.generated.h"

class SLDSGunsmithWidget;
class UInputAction;
class UInputMappingContext;
class APlayerController;

/**
 * Per local player: opens the gunsmith (B, as the browser's "box" key, or Y on a pad, or `LDSGunsmith open`). In a single-player game
 * the world is paused while it is open, as the browser's solo game is. The key is bound with an input action made in code, so the
 * character needs to know nothing about it (the same pattern as the pause menu).
 */
UCLASS()
class LATTERDAYSAINTS_API ULDSGunsmithSubsystem : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintCallable, Category = "Gunsmith") void Open();
	UFUNCTION(BlueprintCallable, Category = "Gunsmith") void Close();
	UFUNCTION(BlueprintPure, Category = "Gunsmith") bool IsOpen() const { return Widget.IsValid(); }

private:
	bool Tick(float DeltaTime);
	bool CanOpenHere(UWorld* World, APlayerController* PC) const;
	void BindInput(APlayerController* PC);

	FTSTicker::FDelegateHandle TickHandle;
	TWeakObjectPtr<UWorld> LastWorld;
	TWeakObjectPtr<APlayerController> BoundPC;
	bool bPausedWorld = false;
	TSharedPtr<SLDSGunsmithWidget> Widget;

	UPROPERTY(Transient) TObjectPtr<UInputAction> OpenAction;
	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> OpenContext;
};
