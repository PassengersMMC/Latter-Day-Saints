#include "Player/LDSCharacter.h"

#include "AbilitySystemComponent.h"
#include "Game/LDSPlayerState.h"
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

ALDSCharacter::ALDSCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(34.f, 92.f);

	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(GetCapsuleComponent());
	FirstPersonCamera->SetRelativeLocation(FVector(0.f, 0.f, EyeHeight - 92.f));
	FirstPersonCamera->bUsePawnControlRotation = true;
	FirstPersonCamera->SetFieldOfView(90.f);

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
	AddControllerYawInput(Axis.X);
	AddControllerPitchInput(-Axis.Y);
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
	const float HalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	FirstPersonCamera->SetRelativeLocation(FVector(0.f, 0.f, CurrentEyeHeight - HalfHeight));
}
