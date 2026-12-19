#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LDSInteractComponent.generated.h"

class AActor;
class UInputAction;
class UInputMappingContext;
class SLDSInteractOverlay;
struct FInputActionValue;

/**
 * F to use. Added to every player pawn by ALDSGameMode. Finds the nearest ILDSInteractable within its radius
 * (about 2.2 m) that is in front of the camera, shows its prompt in a small Slate overlay, and asks the server to
 * interact on F. Input is an Enhanced Input action and mapping context built in code.
 */
UCLASS(ClassGroup = (LDS), meta = (BlueprintSpawnableComponent))
class LATTERDAYSAINTS_API ULDSInteractComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULDSInteractComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	/** Interactables add and remove themselves here. */
	static void RegisterInteractable(AActor* Actor);
	static void UnregisterInteractable(AActor* Actor);

	/** Same as pressing F (also used by the LDSUse console command). */
	void Use();

	AActor* GetFocus() const { return Focus.Get(); }
	const FString& GetPromptText() const { return Prompt; }

	UPROPERTY(EditAnywhere, Category = "Interaction")
	float MaxDistance = 220.f;

	// Dot product of the view direction with the direction to the thing: roughly "in view".
	UPROPERTY(EditAnywhere, Category = "Interaction")
	float MinViewDot = 0.35f;

	/** For the overlay. */
	FString Message;
	float MessageUntil = 0.f;

private:
	UFUNCTION(Server, Reliable)
	void ServerUse(AActor* Target);
	UFUNCTION(Client, Reliable)
	void ClientMessage(const FString& Text, FName Sound);

	void TryBindInput();
	void OnUsePressed(const FInputActionValue& Value);
	void Refresh();
	void ShowOverlay();
	void HideOverlay();

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> UseAction;
	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> UseContext;

	TWeakObjectPtr<AActor> Focus;
	FString Prompt;
	FString LastLoggedPrompt;
	bool bBound = false;
	TSharedPtr<SLDSInteractOverlay> Overlay;
	float NextScan = 0.f;
};
