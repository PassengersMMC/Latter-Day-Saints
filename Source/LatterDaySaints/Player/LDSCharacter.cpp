#include "Player/LDSCharacter.h"

#include "AbilitySystemComponent.h"
#include "Abilities/LDSAttributeSet.h"
#include "Audio/LDSSound.h"
#include "Interaction/LDSInteractComponent.h"
#include "Game/LDSPlayerState.h"
#include "Player/LDSBodyComponent.h"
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
#include "HAL/IConsoleManager.h"
#include "TimerManager.h"
#include "Menu/LDSMenuSettings.h"
#include "Enemies/LDSEnemy.h"
#include "Combat/LDSCombatLibrary.h"
#include "Abilities/LDSGameplayTags.h"
#include "Game/LDSWaveDirector.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "World/LDSBreach.h"
#include "World/LDSDoor.h"
#include "World/LDSDrop.h"
#include "World/LDSMysteryBox.h"
#include "World/LDSRelic.h"
#include "World/LDSShopComponent.h"

namespace
{
	TAutoConsoleVariable<float> CVarStrideWalk(TEXT("lds.Feel.StrideWalk"), 98.f, TEXT("Walking: cm between footfalls (the browser used 87)."));
	TAutoConsoleVariable<float> CVarStrideSprint(TEXT("lds.Feel.StrideSprint"), 150.f, TEXT("Sprinting: cm between footfalls."));
	TAutoConsoleVariable<float> CVarBob(TEXT("lds.Feel.HeadBob"), 1.f, TEXT("Head bob scale (0 off). 1 = the browser's 2.2 cm."));
	TAutoConsoleVariable<float> CVarBreath(TEXT("lds.Feel.Breath"), 1.f, TEXT("Idle breathing sway scale (0 off)."));
}

ALDSCharacter::ALDSCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	SpawnCollisionHandlingMethod = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	GetCapsuleComponent()->InitCapsuleSize(34.f, 92.f);
	// Shots trace the Visibility channel: a player's capsule must stop them for the PvP games (the owner's own shots ignore it).
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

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
	Body = CreateDefaultSubobject<ULDSBodyComponent>(TEXT("Body"));
	InteractComp = CreateDefaultSubobject<ULDSInteractComponent>(TEXT("InteractComponent"));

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

void ALDSCharacter::BeginPlay()
{
	Super::BeginPlay();
	ULDSInteractComponent::RegisterInteractable(this);
}

void ALDSCharacter::EndPlay(const EEndPlayReason::Type Reason)
{
	ULDSInteractComponent::UnregisterInteractable(this);
	Super::EndPlay(Reason);
}

bool ALDSCharacter::GetInteractionPrompt(const APawn* User, FText& OutPrompt) const
{
	const ALDSPlayerState* PS = GetPlayerState<ALDSPlayerState>();
	const ALDSPlayerState* UserPS = User ? User->GetPlayerState<ALDSPlayerState>() : nullptr;
	if (User == this || !PS || !PS->GetAttributes() || !PS->GetAttributes()->IsDead()
		|| !UserPS || !UserPS->GetAttributes() || UserPS->GetAttributes()->IsDead())
	{
		return false;
	}
	OutPrompt = FText::FromString(FString::Printf(TEXT("F  ·  Raise %s"), *PS->GetPlayerName()));
	return true;
}

FText ALDSCharacter::Interact(APawn* User)
{
	ALDSPlayerState* PS = GetPlayerState<ALDSPlayerState>();
	FText Unused;
	if (!HasAuthority() || !PS || !PS->GetAttributes() || !GetInteractionPrompt(User, Unused))
	{
		return FText::GetEmpty();
	}
	PS->GetAttributes()->Revive();
	PS->GetAbilitySystemComponent()->SetNumericAttributeBase(ULDSAttributeSet::GetHealthAttribute(), PS->GetAttributes()->GetMaxHealth() * 0.5f);
	PS->RegenLastHealth = PS->GetAttributes()->GetHealth();
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->ResetIgnoreMoveInput();
	}
	if (ALDSPlayerState* UserPS = User ? User->GetPlayerState<ALDSPlayerState>() : nullptr)
	{
		UserPS->AddPoints(100);
	}
	UE_LOG(LogTemp, Display, TEXT("[net] %s raised %s"), User ? *User->GetName() : TEXT("?"), *GetName());
	return FText::FromString(FString::Printf(TEXT("You raised %s"), *PS->GetPlayerName()));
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

	// The main menu leaves the viewport in UI-only mode with Slate focus on its (now destroyed) widget, and that
	// survives level travel: hand input back to the game so keys and mouse reach this pawn.
	if (APlayerController* PC = Cast<APlayerController>(GetController()); PC && PC->IsLocalController())
	{
		PC->SetShowMouseCursor(false);
		PC->SetInputMode(FInputModeGameOnly());
	}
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
	if (!HasAuthority()) { ServerSetSprinting(bSprinting); }   // the server's movement must use the same speed or it corrects the client
}

void ALDSCharacter::ServerSetSprinting_Implementation(bool bNewSprinting)
{
	bSprinting = bNewSprinting;
	StillTime = 0.f;
}

void ALDSCharacter::ServerSlide_Implementation()
{
	StartSlide();
}

void ALDSCharacter::CrouchPressed()
{
	const UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	const bool bFastEnough = GetVelocity().Size2D() > WalkSpeed + 50.f;
	if (bSprinting && bFastEnough && MoveComp->IsMovingOnGround())
	{
		StartSlide();
		if (!HasAuthority()) { ServerSlide(); }
		return;
	}
	if (bIsCrouched)
	{
		UnCrouch();
	}
	else
	{
		bSprinting = false;
		if (!HasAuthority()) { ServerSetSprinting(false); }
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
	if (bSprinting && !HasAuthority()) { ServerSetSprinting(false); }
	bSprinting = false;
	Weapons->StartFire();
}

void ALDSCharacter::FireReleased() { Weapons->StopFire(); }
void ALDSCharacter::AimPressed() { if (bSprinting && !HasAuthority()) { ServerSetSprinting(false); } bSprinting = false; Weapons->StartAim(); }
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

void ALDSCharacter::LDSThirdPerson(const FString& OnOff, float Distance)
{
	if (!Body)
	{
		return;
	}
	const bool bOn = OnOff.IsEmpty() ? !Body->IsThirdPerson() : !(OnOff.Equals(TEXT("off"), ESearchCase::IgnoreCase) || OnOff == TEXT("0"));
	Body->SetThirdPerson(bOn, Distance > 10.f ? Distance : 260.f);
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
	if (IsLocallyControlled())
	{
		// Head bob, in step with the footfalls: the browser's 2.2 cm rise and fall once per step, a little side sway
		// at half that rate, and a slow breath when standing. It fades while aiming so the sights stay steady.
		const float Speed = GetVelocity().Size2D();
		const bool bGround = GetCharacterMovement()->IsMovingOnGround() && SlideTimeLeft <= 0.f;
		const float WantBob = bGround ? FMath::Clamp(Speed / 170.f, 0.f, 1.f) * (Speed > 30.f ? 1.f : 0.f) : 0.f;
		BobAmount = FMath::FInterpTo(BobAmount, WantBob, DeltaSeconds, 8.f);
		const float Stride = FMath::Max(40.f, bSprinting ? CVarStrideSprint.GetValueOnGameThread() : CVarStrideWalk.GetValueOnGameThread());
		if (bGround && Speed > 30.f)
		{
			BobPhase += Speed * DeltaSeconds * UE_PI / Stride;
		}
		const float Calm = (Weapons && Weapons->IsAiming()) ? 0.25f : 1.f;
		const float Now = GetWorld()->GetTimeSeconds();
		const float Breath = CVarBreath.GetValueOnGameThread() * (1.f - BobAmount) * Calm;
		BobZ = (FMath::Sin(BobPhase * 2.f) * 2.2f * BobAmount * (bSprinting ? 1.35f : 1.f) * CVarBob.GetValueOnGameThread() + FMath::Sin(Now * 1.3f) * 0.22f * Breath) * Calm;
		BobY = FMath::Sin(BobPhase) * 0.7f * BobAmount * CVarBob.GetValueOnGameThread() * Calm + FMath::Sin(Now * 0.8f) * 0.12f * Breath;
	}
	FirstPersonCamera->SetRelativeLocation(FVector(0.f, BobY, CurrentEyeHeight - EyeCapsuleHalf + BobZ));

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
		LastStepIndex = FMath::FloorToInt(BobPhase / UE_PI);   // the next footfall lands a half step after starting off
		return;
	}
	// One footfall per half cycle of the bob (see Tick): the sound and the head dip land together.
	const int32 StepIndex = FMath::FloorToInt(BobPhase / UE_PI);
	if (StepIndex == LastStepIndex)
	{
		return;
	}
	LastStepIndex = StepIndex;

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

// ---------------------------------------------------------------------------------------- multiplayer console (P7)

void ALDSCharacter::LDSHost(const FString& Map, const FString& Mode)
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC || !IsLocallyControlled())
	{
		return;
	}
	const FString Level = Map.IsEmpty() ? FString(TEXT("/Game/Maps/L_Town")) : (Map.Contains(TEXT("/")) ? Map : FString(TEXT("/Game/Maps/")) + Map);
	FString Url = Level + TEXT("?listen");
	if (!Mode.IsEmpty() && !Mode.Equals(TEXT("coop"), ESearchCase::IgnoreCase))
	{
		Url += TEXT("?mode=") + Mode;
	}
	UE_LOG(LogTemp, Display, TEXT("[net] hosting: %s"), *Url);
	PC->ClientTravel(Url, TRAVEL_Absolute);
}

void ALDSCharacter::LDSJoin(const FString& Address)
{
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		UE_LOG(LogTemp, Display, TEXT("[net] joining %s"), *Address);
		PC->ClientTravel(Address.IsEmpty() ? FString(TEXT("127.0.0.1")) : Address, TRAVEL_Absolute);
	}
}

void ALDSCharacter::LDSNet(const FString& Tag)
{
	UWorld* W = GetWorld();
	if (!W)
	{
		return;
	}
	const TCHAR* NetMode = W->GetNetMode() == NM_Client ? TEXT("client") : W->GetNetMode() == NM_ListenServer ? TEXT("listen") : W->GetNetMode() == NM_Standalone ? TEXT("standalone") : TEXT("server");
	auto Health = [](const AActor* A) -> float
	{
		const IAbilitySystemInterface* I = Cast<IAbilitySystemInterface>(A);
		const UAbilitySystemComponent* ASC = I ? I->GetAbilitySystemComponent() : nullptr;
		const ULDSAttributeSet* Set = ASC ? ASC->GetSet<ULDSAttributeSet>() : nullptr;
		return Set ? Set->GetHealth() : -1.f;
	};
	UE_LOG(LogTemp, Display, TEXT("[netcheck] %s ---- %s (%s) at %.1f s"), *Tag, NetMode, *GetName(), W->GetTimeSeconds());
	// every player this machine knows about
	if (const AGameStateBase* GS = W->GetGameState())
	{
		for (APlayerState* PSBase : GS->PlayerArray)
		{
			const ALDSPlayerState* PS = Cast<ALDSPlayerState>(PSBase);
			const ULDSShopComponent* Shop = ULDSShopComponent::Get(PSBase);
			const APawn* P = PSBase ? PSBase->GetPawn() : nullptr;
			const ALDSCharacter* C = Cast<ALDSCharacter>(P);
			const FLDSCarriedWeapon Wpn = C && C->Weapons ? C->Weapons->GetCurrentWeapon() : FLDSCarriedWeapon();
			UE_LOG(LogTemp, Display, TEXT("[netcheck] %s player %s: points %d perks %d carried %d health %.0f dead %d pawn %s at %s vel %.0f weapon %s ammo %d forge %d%s"), *Tag,
				PSBase ? *PSBase->GetPlayerName() : TEXT("?"), PS ? PS->GetPoints() : -1, Shop ? Shop->GetPerkBits() : -1, Shop ? Shop->NumCarried() : -1,
				PS && PS->GetAttributes() ? PS->GetAttributes()->GetHealth() : -1.f, PS && PS->GetAttributes() ? (int32)PS->GetAttributes()->IsDead() : -1,
				P ? *P->GetName() : TEXT("none"), P ? *P->GetActorLocation().ToCompactString() : TEXT("-"), P ? P->GetVelocity().Size() : 0.f,
				*Wpn.Key.ToString(), Wpn.Ammo, Wpn.ForgeLevel, P && P == this ? TEXT(" (me)") : TEXT(""));
		}
	}
	for (TActorIterator<ALDSWaveDirector> It(W); It; ++It)
	{
		UE_LOG(LogTemp, Display, TEXT("[netcheck] %s waves: wave %d remaining %d running %d lull %d wiped %d lullLeft %.0f"), *Tag, It->GetWave(), It->GetRemaining(), (int32)It->IsRunning(), (int32)It->IsLull(), (int32)It->IsWiped(), It->GetLullLeft());
	}
	int32 Alive = 0, Dead = 0, Shown = 0;
	for (TActorIterator<ALDSEnemy> It(W); It; ++It)
	{
		(It->IsDead() ? Dead : Alive)++;
		if (Shown < 4 && !It->IsDead())
		{
			++Shown;
			UE_LOG(LogTemp, Display, TEXT("[netcheck] %s enemy %s type %d at %s vel %.0f health %.0f"), *Tag, *It->GetName(), (int32)It->GetEnemyType(), *It->GetActorLocation().ToCompactString(), It->GetVelocity().Size(), Health(*It));
		}
	}
	int32 DoorsOpen = 0, Doors = 0, Planks = 0, Drops = 0, Relics = 0, Box = -1;
	for (TActorIterator<ALDSDoor> It(W); It; ++It) { ++Doors; DoorsOpen += It->IsOpen(); }
	for (TActorIterator<ALDSBreach> It(W); It; ++It) { Planks += It->NumPlanks(); }
	for (TActorIterator<ALDSDrop> It(W); It; ++It) { ++Drops; }
	for (TActorIterator<ALDSRelic> It(W); It; ++It) { ++Relics; }
	FString BoxAt;
	for (TActorIterator<ALDSMysteryBox> It(W); It; ++It) { BoxAt = It->GetActorLocation().ToCompactString(); }
	UE_LOG(LogTemp, Display, TEXT("[netcheck] %s world: enemies alive %d dead %d | doors %d/%d open | planks %d | drops %d relics %d | box at %s"), *Tag, Alive, Dead, DoorsOpen, Doors, Planks, Drops, Relics, *BoxAt);
}

void ALDSCharacter::LDSUseNow()
{
#if !UE_BUILD_SHIPPING
	if (InteractComp && IsLocallyControlled())
	{
		InteractComp->Use();
	}
#endif
}

void ALDSCharacter::LDSDownOther()
{
#if !UE_BUILD_SHIPPING
	if (!HasAuthority())
	{
		return;
	}
	for (TActorIterator<ALDSCharacter> It(GetWorld()); It; ++It)
	{
		if (*It != this)
		{
			ULDSCombatLibrary::ApplyDamage(nullptr, nullptr, *It, 99999.f, LDSTags::Damage_Bullet, LDSTags::HitZone_Chest);
		}
	}
#endif
}
