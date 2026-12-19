#include "Player/LDSCharacter.h"

#include "AbilitySystemComponent.h"
#include "Abilities/LDSAttributeSet.h"
#include "Audio/LDSSound.h"
#include "Game/LDSPlayerState.h"
#include "Weapons/LDSViewModelComponent.h"
#include "Weapons/LDSWeaponComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "TimerManager.h"
#include "Menu/LDSMenuSettings.h"

ALDSCharacter::ALDSCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(34.f, 92.f);

	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(GetCapsuleComponent());
	FirstPersonCamera->SetRelativeLocation(FVector(0.f, 0.f, EyeHeight - 92.f));
	FirstPersonCamera->bUsePawnControlRotation = true;
	FirstPersonCamera->SetFieldOfView(90.f);
	// The view models were previewed at 58 degrees vertical in Blender but played at the browser game's default
	// 68 degrees vertical, about 100 degrees across at 16:9: keep what players saw.
	// Drawing them with a fixed first-person FOV keeps that framing whatever the world FOV or ADS zoom, and the
	// first-person scale squashes them toward the eye so they never poke through walls.
	FirstPersonCamera->bEnableFirstPersonFieldOfView = true;
	FirstPersonCamera->FirstPersonFieldOfView = 100.f;
	FirstPersonCamera->bEnableFirstPersonScale = true;
	FirstPersonCamera->FirstPersonScale = 0.6f;

	Weapons = CreateDefaultSubobject<ULDSWeaponComponent>(TEXT("Weapons"));
	ViewModel = CreateDefaultSubobject<ULDSViewModelComponent>(TEXT("ViewModel"));
	ViewModel->SetupAttachment(FirstPersonCamera);

	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = WalkSpeed;
	Move->MaxWalkSpeedCrouched = CrouchSpeed;
	Move->JumpZVelocity = 540.f;   // 5.4 m/s
	Move->GravityScale = 1.53f;    // 15 m/s^2, as in the browser game
	Move->AirControl = 0.35f;
	Move->BrakingDecelerationWalking = DefaultBrakingDecel;
	Move->GroundFriction = DefaultGroundFriction;
	Move->SetCrouchedHalfHeight(58.f);
	Move->GetNavAgentPropertiesRef().bCanCrouch = true;
	Move->bCanWalkOffLedgesWhenCrouching = true;
}

UAbilitySystemComponent* ALDSCharacter::GetAbilitySystemComponent() const
{
	const ALDSPlayerState* PS = GetPlayerState<ALDSPlayerState>();
	return PS ? PS->GetAbilitySystemComponent() : nullptr;
}

void ALDSCharacter::InitAbilityActorInfo()
{
	if (ALDSPlayerState* PS = GetPlayerState<ALDSPlayerState>())
	{
		PS->GetAbilitySystemComponent()->InitAbilityActorInfo(PS, this);
	}
}

void ALDSCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	InitAbilityActorInfo();
}

void ALDSCharacter::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();
	InitAbilityActorInfo();
}

void ALDSCharacter::BuildDefaultInput()
{
	auto MakeAction = [this](TObjectPtr<UInputAction>& Slot, const TCHAR* Name, EInputActionValueType Type)
	{
		if (!Slot)
		{
			Slot = NewObject<UInputAction>(this, Name);
			Slot->ValueType = Type;
		}
	};
	MakeAction(MoveAction, TEXT("IA_Move"), EInputActionValueType::Axis2D);
	MakeAction(LookAction, TEXT("IA_Look"), EInputActionValueType::Axis2D);
	MakeAction(JumpAction, TEXT("IA_Jump"), EInputActionValueType::Boolean);
	MakeAction(SprintAction, TEXT("IA_Sprint"), EInputActionValueType::Boolean);
	MakeAction(CrouchAction, TEXT("IA_Crouch"), EInputActionValueType::Boolean);
	MakeAction(FireAction, TEXT("IA_Fire"), EInputActionValueType::Boolean);
	MakeAction(AimAction, TEXT("IA_Aim"), EInputActionValueType::Boolean);
	MakeAction(ReloadAction, TEXT("IA_Reload"), EInputActionValueType::Boolean);
	MakeAction(NextWeaponAction, TEXT("IA_NextWeapon"), EInputActionValueType::Boolean);
	MakeAction(PrevWeaponAction, TEXT("IA_PrevWeapon"), EInputActionValueType::Boolean);
	MakeAction(Slot1Action, TEXT("IA_Slot1"), EInputActionValueType::Boolean);
	MakeAction(Slot2Action, TEXT("IA_Slot2"), EInputActionValueType::Boolean);
	MakeAction(Slot3Action, TEXT("IA_Slot3"), EInputActionValueType::Boolean);
	MakeAction(InspectAction, TEXT("IA_Inspect"), EInputActionValueType::Boolean);

	if (MappingContext)
	{
		return;
	}
	MappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_Default"));

	auto Swizzle = [this]() { return NewObject<UInputModifierSwizzleAxis>(this); };
	auto Negate = [this]() { return NewObject<UInputModifierNegate>(this); };

	// WASD into a 2D move vector: X = right, Y = forward.
	MappingContext->MapKey(MoveAction, EKeys::W).Modifiers.Add(Swizzle());
	{
		FEnhancedActionKeyMapping& S = MappingContext->MapKey(MoveAction, EKeys::S);
		S.Modifiers.Add(Swizzle());
		S.Modifiers.Add(Negate());
	}
	MappingContext->MapKey(MoveAction, EKeys::A).Modifiers.Add(Negate());
	MappingContext->MapKey(MoveAction, EKeys::D);
	MappingContext->MapKey(MoveAction, EKeys::Gamepad_Left2D);

	MappingContext->MapKey(LookAction, EKeys::Mouse2D);
	MappingContext->MapKey(LookAction, EKeys::Gamepad_Right2D);

	MappingContext->MapKey(JumpAction, EKeys::SpaceBar);
	MappingContext->MapKey(JumpAction, EKeys::Gamepad_FaceButton_Bottom);
	MappingContext->MapKey(SprintAction, EKeys::LeftShift);
	MappingContext->MapKey(SprintAction, EKeys::Gamepad_LeftThumbstick);
	MappingContext->MapKey(CrouchAction, EKeys::C);
	MappingContext->MapKey(CrouchAction, EKeys::LeftControl);
	MappingContext->MapKey(CrouchAction, EKeys::Gamepad_FaceButton_Right);

	// Weapons (browser game: left click or E fires, right click or Z aims, R reloads, Q or wheel cycles, 1-3 slots)
	MappingContext->MapKey(FireAction, EKeys::LeftMouseButton);
	MappingContext->MapKey(FireAction, EKeys::Gamepad_RightTrigger);
	MappingContext->MapKey(AimAction, EKeys::RightMouseButton);
	MappingContext->MapKey(AimAction, EKeys::Gamepad_LeftTrigger);
	MappingContext->MapKey(ReloadAction, EKeys::R);
	MappingContext->MapKey(ReloadAction, EKeys::Gamepad_FaceButton_Left);
	MappingContext->MapKey(NextWeaponAction, EKeys::Q);
	MappingContext->MapKey(NextWeaponAction, EKeys::MouseScrollDown);
	MappingContext->MapKey(NextWeaponAction, EKeys::Gamepad_FaceButton_Top);
	MappingContext->MapKey(PrevWeaponAction, EKeys::MouseScrollUp);
	MappingContext->MapKey(Slot1Action, EKeys::One);
	MappingContext->MapKey(Slot2Action, EKeys::Two);
	MappingContext->MapKey(Slot3Action, EKeys::Three);
	MappingContext->MapKey(InspectAction, EKeys::I);   // as in the browser game
	MappingContext->MapKey(InspectAction, EKeys::Gamepad_DPad_Up);
}

void ALDSCharacter::AddMappingContext() const
{
	const APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC || !MappingContext)
	{
		return;
	}
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem =
			ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
	{
		Subsystem->RemoveMappingContext(MappingContext);
		Subsystem->AddMappingContext(MappingContext, 0);
	}
}

void ALDSCharacter::PawnClientRestart()
{
	BuildDefaultInput();
	Super::PawnClientRestart();
	AddMappingContext();
}

void ALDSCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	BuildDefaultInput();

	UEnhancedInputComponent* Input = CastChecked<UEnhancedInputComponent>(PlayerInputComponent);
	Input->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ALDSCharacter::Move);
	Input->BindAction(LookAction, ETriggerEvent::Triggered, this, &ALDSCharacter::Look);
	Input->BindAction(JumpAction, ETriggerEvent::Started, this, &ACharacter::Jump);
	Input->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);
	Input->BindAction(SprintAction, ETriggerEvent::Started, this, &ALDSCharacter::ToggleSprint);
	Input->BindAction(CrouchAction, ETriggerEvent::Started, this, &ALDSCharacter::CrouchPressed);
	Input->BindAction(CrouchAction, ETriggerEvent::Completed, this, &ALDSCharacter::CrouchReleased);
	Input->BindAction(FireAction, ETriggerEvent::Started, this, &ALDSCharacter::FirePressed);
	Input->BindAction(FireAction, ETriggerEvent::Completed, this, &ALDSCharacter::FireReleased);
	Input->BindAction(AimAction, ETriggerEvent::Started, this, &ALDSCharacter::AimPressed);
	Input->BindAction(AimAction, ETriggerEvent::Completed, this, &ALDSCharacter::AimReleased);
	Input->BindAction(ReloadAction, ETriggerEvent::Started, this, &ALDSCharacter::ReloadPressed);
	Input->BindAction(NextWeaponAction, ETriggerEvent::Started, this, &ALDSCharacter::NextWeapon);
	Input->BindAction(PrevWeaponAction, ETriggerEvent::Started, this, &ALDSCharacter::PrevWeapon);
	Input->BindAction(Slot1Action, ETriggerEvent::Started, this, &ALDSCharacter::SelectSlot1);
	Input->BindAction(Slot2Action, ETriggerEvent::Started, this, &ALDSCharacter::SelectSlot2);
	Input->BindAction(Slot3Action, ETriggerEvent::Started, this, &ALDSCharacter::SelectSlot3);
	Input->BindAction(InspectAction, ETriggerEvent::Started, this, &ALDSCharacter::InspectPressed);
}

void ALDSCharacter::Move(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	if (!Controller)
	{
		return;
	}
	const FRotator Yaw(0.f, Controller->GetControlRotation().Yaw, 0.f);
	AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::X), Axis.Y);
	AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y), Axis.X);
}

void ALDSCharacter::Look(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	const float Sensitivity = FLDSMenuSettings::GetSensitivity();
	const float PitchSign = FLDSMenuSettings::GetInvertY() ? 1.f : -1.f;
	AddControllerYawInput(Axis.X * Sensitivity);
	AddControllerPitchInput(PitchSign * Axis.Y * Sensitivity);
}

void ALDSCharacter::ToggleSprint()
{
	if (bIsCrouched && !IsSliding())
	{
		UnCrouch();
	}
	bSprinting = !bSprinting;
	StillTime = 0.f;
}

void ALDSCharacter::CrouchPressed()
{
	const UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	const bool bFastEnough = GetVelocity().Size2D() > WalkSpeed + 50.f;
	if (bSprinting && bFastEnough && MoveComp->IsMovingOnGround())
	{
		StartSlide();
		return;
	}
	if (bIsCrouched)
	{
		UnCrouch();
	}
	else
	{
		bSprinting = false;
		Crouch();
	}
}

void ALDSCharacter::CrouchReleased()
{
	// Crouch is a toggle; a slide ends on its own timer and leaves the player crouched.
}

void ALDSCharacter::FirePressed()
{
	// Firing ends a sprint, as in most shooters.
	bSprinting = false;
	Weapons->StartFire();
}

void ALDSCharacter::FireReleased() { Weapons->StopFire(); }
void ALDSCharacter::AimPressed() { bSprinting = false; Weapons->StartAim(); }
void ALDSCharacter::AimReleased() { Weapons->StopAim(); }
void ALDSCharacter::ReloadPressed() { Weapons->Reload(); }
void ALDSCharacter::NextWeapon() { Weapons->CycleWeapon(1); }
void ALDSCharacter::PrevWeapon() { Weapons->CycleWeapon(-1); }
void ALDSCharacter::SelectSlot1() { Weapons->SelectSlot(0); }
void ALDSCharacter::SelectSlot2() { Weapons->SelectSlot(1); }
void ALDSCharacter::LDSWeapon(const FString& Action, const FString& Arg)
{
#if !UE_BUILD_SHIPPING
	if (Action == TEXT("fire"))
	{
		Weapons->StartFire();
		FTimerHandle Release;
		GetWorldTimerManager().SetTimer(Release, FTimerDelegate::CreateWeakLambda(this, [this]() { Weapons->StopFire(); }), 0.05f, false);
	}
	else if (Action == TEXT("aim"))
	{
		AimPressed();
	}
	else if (Action == TEXT("unaim"))
	{
		AimReleased();
	}
	else if (Action == TEXT("reload"))
	{
		ReloadPressed();
	}
	else if (Action == TEXT("inspect"))
	{
		InspectPressed();
	}
	else if (Action == TEXT("slot"))
	{
		Weapons->SelectSlot(FCString::Atoi(*Arg) - 1);
	}
	else if (Action == TEXT("give") && HasAuthority())
	{
		Weapons->GiveWeapon(FName(*Arg));
	}
#endif
}

void ALDSCharacter::InspectPressed()
{
	if (!Weapons->IsAiming())
	{
		ViewModel->Inspect();
	}
}
void ALDSCharacter::SelectSlot3() { Weapons->SelectSlot(2); }

void ALDSCharacter::StartSlide()
{
	bSprinting = false;
	Crouch();
	SlideTimeLeft = SlideDuration;

	UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	MoveComp->GroundFriction = 0.5f;
	MoveComp->BrakingDecelerationWalking = 350.f;
	MoveComp->MaxWalkSpeedCrouched = SprintSpeed + SlideBoost;

	// Add the boost straight to ground velocity; LaunchCharacter would switch to falling.
	MoveComp->Velocity += GetVelocity().GetSafeNormal2D() * SlideBoost;
}

void ALDSCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	UCharacterMovementComponent* MoveComp = GetCharacterMovement();

	if (SlideTimeLeft > 0.f)
	{
		SlideTimeLeft -= DeltaSeconds;
		if (SlideTimeLeft <= 0.f || GetVelocity().Size2D() < CrouchSpeed)
		{
			SlideTimeLeft = 0.f;
			MoveComp->GroundFriction = DefaultGroundFriction;
			MoveComp->BrakingDecelerationWalking = DefaultBrakingDecel;
			MoveComp->MaxWalkSpeedCrouched = CrouchSpeed;
		}
	}

	if (bSprinting)
	{
		StillTime = GetVelocity().Size2D() < 10.f ? StillTime + DeltaSeconds : 0.f;
		if (StillTime > SprintIdleCancel)
		{
			bSprinting = false;
		}
	}
	MoveComp->MaxWalkSpeed = bSprinting ? SprintSpeed : WalkSpeed;

	// Keep the eye at a height above the floor and ease it when the capsule changes size.
	const float TargetEye = bIsCrouched ? CrouchEyeHeight : EyeHeight;
	CurrentEyeHeight = FMath::FInterpTo(CurrentEyeHeight, TargetEye, DeltaSeconds, 12.f);
	const float EyeCapsuleHalf = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	FirstPersonCamera->SetRelativeLocation(FVector(0.f, 0.f, CurrentEyeHeight - EyeCapsuleHalf));

	if (IsLocallyControlled())
	{
		UpdateFootsteps(DeltaSeconds);
		UpdateHurtSounds();
	}
}

void ALDSCharacter::UpdateFootsteps(float DeltaSeconds)
{
	const UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	const float Speed = GetVelocity().Size2D();
	if (!MoveComp->IsMovingOnGround() || Speed < 50.f)
	{
		StepBob = FMath::Min(StepBob, 60.f);   // the next step lands a little sooner after stopping
		return;
	}
	StepBob += Speed * DeltaSeconds;
	const float Stride = bSprinting ? 170.f : 120.f;   // cm between footfalls
	if (StepBob < Stride)
	{
		return;
	}
	StepBob = 0.f;

	// wood on porches and inside buildings, dirt otherwise: look at what the feet are on
	ELDSSurface Surface = ELDSSurface::Dirt;
	FHitResult Hit;
	const FVector Feet = GetActorLocation() - FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSFootstep), false, this);
	Params.bReturnPhysicalMaterial = true;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Feet + FVector(0, 0, 20.f), Feet - FVector(0, 0, 40.f), ECC_Visibility, Params))
	{
		const AActor* Floor = Hit.GetActor();
		const FString FloorName = Floor ? Floor->GetName().ToLower() : FString();
		if (Floor && (Floor->ActorHasTag(TEXT("Wood")) || FloorName.Contains(TEXT("floor")) || FloorName.Contains(TEXT("porch"))
			|| FloorName.Contains(TEXT("plank")) || FloorName.Contains(TEXT("wood"))))
		{
			Surface = ELDSSurface::Wood;
		}
	}
	ULDSSound::PlayFootstep(this, Surface, Feet, bSprinting);
}

void ALDSCharacter::UpdateHurtSounds()
{
	const UAbilitySystemComponent* ASC = GetAbilitySystemComponent();
	const ULDSAttributeSet* Attributes = ASC ? ASC->GetSet<ULDSAttributeSet>() : nullptr;
	if (!Attributes)
	{
		return;
	}
	const float Health = Attributes->GetHealth();
	const float Max = FMath::Max(1.f, Attributes->GetMaxHealth());
	if (Attributes->IsDead())
	{
		if (!bDeathPlayed)
		{
			bDeathPlayed = true;
			ULDSSound::PlayUI(this, TEXT("death"));
		}
	}
	else
	{
		bDeathPlayed = false;
		if (LastHealth >= 0.f && Health < LastHealth - 0.5f)
		{
			ULDSSound::PlayUI(this, Health / Max < 0.25f ? TEXT("hurt_low") : TEXT("hurt"));
		}
	}
	LastHealth = Health;
}
