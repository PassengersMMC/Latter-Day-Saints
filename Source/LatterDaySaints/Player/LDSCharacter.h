#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Character.h"
#include "LDSCharacter.generated.h"

class UAbilitySystemComponent;
class UCameraComponent;
class ULDSWeaponComponent;
class ULDSViewModelComponent;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;

/**
 * First-person player. Movement numbers start from the browser game (walk 2.2 m/s, sprint 5.0 m/s,
 * eye height 1.66 m, jump 5.4 m/s against 15 m/s^2 gravity) and add crouch and slide.
 * Input actions are created in code when none are assigned, so the project runs with no input assets.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSCharacter : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	ALDSCharacter();

	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void PawnClientRestart() override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void OnRep_PlayerState() override;

	// The ability system lives on the player state (ALDSPlayerState).
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	UFUNCTION(BlueprintPure, Category = "Movement")
	bool IsSprinting() const { return bSprinting; }

	UFUNCTION(BlueprintPure, Category = "Movement")
	bool IsSliding() const { return SlideTimeLeft > 0.f; }

	/**
	 * Console: drive the weapon without input, for scripted checks (tools/unreal/pie_viewmodel_check.py).
	 * LDSWeapon fire | aim | unaim | reload | inspect | slot <1-3> | give <weapon key>. Does nothing in shipping builds.
	 */
	UFUNCTION(Exec)
	void LDSWeapon(const FString& Action, const FString& Arg);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UCameraComponent> FirstPersonCamera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon")
	TObjectPtr<ULDSWeaponComponent> Weapons;

	// First-person gun and arms, on the camera.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon")
	TObjectPtr<ULDSViewModelComponent> ViewModel;

	// Optional overrides. Left empty, defaults are built in code (WASD, mouse, Space, Shift, C/Ctrl).
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputMappingContext> MappingContext;
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> MoveAction;
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> LookAction;
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> JumpAction;
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> SprintAction;
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> CrouchAction;
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> FireAction;
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> AimAction;
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> ReloadAction;
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> NextWeaponAction;
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> PrevWeaponAction;
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> Slot1Action;
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> Slot2Action;
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> Slot3Action;
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> InspectAction;

	UPROPERTY(EditDefaultsOnly, Category = "Movement")
	float WalkSpeed = 220.f;
	UPROPERTY(EditDefaultsOnly, Category = "Movement")
	float SprintSpeed = 500.f;
	UPROPERTY(EditDefaultsOnly, Category = "Movement")
	float CrouchSpeed = 140.f;
	// Sprint stops after standing still this long, as in the original's toggle sprint.
	UPROPERTY(EditDefaultsOnly, Category = "Movement")
	float SprintIdleCancel = 0.8f;
	UPROPERTY(EditDefaultsOnly, Category = "Movement")
	float SlideBoost = 250.f;
	UPROPERTY(EditDefaultsOnly, Category = "Movement")
	float SlideDuration = 0.75f;
	UPROPERTY(EditDefaultsOnly, Category = "Camera")
	float EyeHeight = 166.f;
	UPROPERTY(EditDefaultsOnly, Category = "Camera")
	float CrouchEyeHeight = 110.f;

private:
	void InitAbilityActorInfo();
	void BuildDefaultInput();
	void AddMappingContext() const;

	void Move(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);
	void ToggleSprint();
	void CrouchPressed();
	void CrouchReleased();
	void StartSlide();
	void FirePressed();
	void FireReleased();
	void AimPressed();
	void AimReleased();
	void ReloadPressed();
	void NextWeapon();
	void PrevWeapon();
	void SelectSlot1();
	void SelectSlot2();
	void SelectSlot3();
	void InspectPressed();

	bool bSprinting = false;
	float StillTime = 0.f;
	float SlideTimeLeft = 0.f;
	float DefaultGroundFriction = 8.f;
	float DefaultBrakingDecel = 2048.f;
	float CurrentEyeHeight = 166.f;
	float StepBob = 0.f;        // distance walked since the last footstep (cm)
	float LastHealth = -1.f;
	bool bDeathPlayed = false;
	void UpdateFootsteps(float DeltaSeconds);
	void UpdateHurtSounds();
};
