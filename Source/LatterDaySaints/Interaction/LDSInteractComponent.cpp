#include "Interaction/LDSInteractComponent.h"

#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "World/LDSShopComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "Audio/LDSSound.h"
#include "Abilities/LDSAttributeSet.h"
#include "Game/LDSPlayerState.h"
#include "Modes/LDSPvpDirector.h"
#include "Interaction/LDSInteractable.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	TArray<TWeakObjectPtr<AActor>>& Registry()
	{
		static TArray<TWeakObjectPtr<AActor>> R;
		return R;
	}
}

/** The prompt: a line near the bottom of the screen, and a short message above it after a denial or a purchase. */
class SLDSInteractOverlay : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SLDSInteractOverlay) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ULDSInteractComponent>, Owner)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args)
	{
		Owner = Args._Owner;
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", 20);
		const FSlateFontInfo MsgFont = FCoreStyle::GetDefaultFontStyle("Bold", 26);
		const FLinearColor Parchment(0.95f, 0.89f, 0.76f);
		SetVisibility(EVisibility::HitTestInvisible);
		ChildSlot
		[
			SNew(SOverlay)
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0.f, 0.f, 0.f, 190.f)
			[
				SNew(STextBlock).Font(Font).ColorAndOpacity(Parchment).ShadowOffset(FVector2D(1.5f, 1.5f))
					.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.9f)).Justification(ETextJustify::Center)
					.Text(this, &SLDSInteractOverlay::PromptText)
			]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0.f, 0.f, 0.f, 240.f)
			[
				SNew(STextBlock).Font(MsgFont).ColorAndOpacity(FLinearColor(1.f, 0.82f, 0.45f)).ShadowOffset(FVector2D(2.f, 2.f))
					.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.9f)).Justification(ETextJustify::Center)
					.Text(this, &SLDSInteractOverlay::MessageText)
			]
		];
	}

private:
	FText PromptText() const
	{
		const ULDSInteractComponent* C = Owner.Get();
		return C ? FText::FromString(C->GetPromptText()) : FText::GetEmpty();
	}
	FText MessageText() const
	{
		const ULDSInteractComponent* C = Owner.Get();
		return C && C->GetWorld() && C->GetWorld()->GetTimeSeconds() < C->MessageUntil ? FText::FromString(C->Message) : FText::GetEmpty();
	}

	TWeakObjectPtr<ULDSInteractComponent> Owner;
};

ULDSInteractComponent::ULDSInteractComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.f;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(true);
}

void ULDSInteractComponent::RegisterInteractable(AActor* Actor)
{
	Registry().AddUnique(Actor);
}

void ULDSInteractComponent::UnregisterInteractable(AActor* Actor)
{
	Registry().Remove(Actor);
}

void ULDSInteractComponent::BeginPlay()
{
	Super::BeginPlay();
	// Level Lager scales the walk speed ALDSCharacter writes every frame: tick after physics, with no prerequisites
	// (a prerequisite on the movement component made a cycle with the pawn's own tick).
}

void ULDSInteractComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	HideOverlay();
	Super::EndPlay(Reason);
}

void ULDSInteractComponent::TryBindInput()
{
	APawn* Pawn = Cast<APawn>(GetOwner());
	APlayerController* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!PC || !PC->IsLocalController() || !Pawn->InputComponent)
	{
		return;
	}
	UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(Pawn->InputComponent);
	UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer());
	if (!EIC || !Subsystem)
	{
		return;
	}
	if (!UseAction)
	{
		UseAction = NewObject<UInputAction>(this, TEXT("IA_Use"));
		UseAction->ValueType = EInputActionValueType::Boolean;
		UseContext = NewObject<UInputMappingContext>(this, TEXT("IMC_Use"));
		UseContext->MapKey(UseAction, EKeys::F);
		UseContext->MapKey(UseAction, EKeys::Gamepad_FaceButton_Left);
	}
	if (!bBound)
	{
		EIC->BindAction(UseAction, ETriggerEvent::Started, this, &ULDSInteractComponent::OnUsePressed);
		bBound = true;
	}
	if (!Subsystem->HasMappingContext(UseContext))
	{
		Subsystem->AddMappingContext(UseContext, 1);
	}
}

void ULDSInteractComponent::OnUsePressed(const FInputActionValue&)
{
	Use();
}

void ULDSInteractComponent::Use()
{
	AActor* Target = Focus.Get();
	if (!Target)
	{
		return;
	}
	if (GetOwner()->HasAuthority())
	{
		ServerUse_Implementation(Target);
	}
	else
	{
		ServerUse(Target);
	}
}

void ULDSInteractComponent::ServerUse_Implementation(AActor* Target)
{
	APawn* Pawn = Cast<APawn>(GetOwner());
	ILDSInteractable* I = Cast<ILDSInteractable>(Target);
	if (!Pawn || !I)
	{
		return;
	}
	if (const ALDSPlayerState* Own = Pawn->GetPlayerState<ALDSPlayerState>(); Own && Own->GetAttributes() && Own->GetAttributes()->IsDead())
	{
		return;   // the fallen use nothing
	}
	if (ALDSPvpDirector::IsPvp(GetWorld()) && !Cast<ACharacter>(Target))
	{
		ClientMessage(TEXT("Not during the gun game"), TEXT("deny"));   // the browser's words: no buying, no forge
		return;
	}
	const FVector P = I->GetInteractionPoint();
	const FVector D = P - Pawn->GetActorLocation();
	if (FVector(D.X, D.Y, 0.f).Size() > I->GetInteractionRadius() + 120.f || FMath::Abs(D.Z) > 350.f)
	{
		return;
	}
	const FText Result = I->Interact(Pawn);
	if (!Result.IsEmpty())
	{
		ClientMessage(Result.ToString(), I->GetResultSound());
	}
}

void ULDSInteractComponent::ClientMessage_Implementation(const FString& Text, FName Sound)
{
	UE_LOG(LogTemp, Log, TEXT("[interact] message: %s (%s)"), *Text, *Sound.ToString());
	if (!Sound.IsNone())
	{
		ULDSSound::PlayUI(this, Sound);
	}
	Message = Text;
	MessageUntil = GetWorld()->GetTimeSeconds() + 2.2f;
}

void ULDSInteractComponent::Refresh()
{
	Focus.Reset();
	Prompt.Empty();
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const APlayerController* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!PC)
	{
		return;
	}
	FVector EyeLoc;
	FRotator EyeRot;
	PC->GetPlayerViewPoint(EyeLoc, EyeRot);
	FVector Fwd = EyeRot.Vector();
	Fwd.Z = 0.f;
	Fwd = Fwd.GetSafeNormal();
	const FVector Feet = Pawn->GetActorLocation();

	float Best = TNumericLimits<float>::Max();
	for (const TWeakObjectPtr<AActor>& W : Registry())
	{
		AActor* A = W.Get();
		const ILDSInteractable* I = Cast<ILDSInteractable>(A);
		if (!A || !I || A->IsHidden())
		{
			continue;
		}
		const FVector To = I->GetInteractionPoint() - Feet;
		const float Dist = FVector(To.X, To.Y, 0.f).Size();
		if (Dist > FMath::Min(MaxDistance, I->GetInteractionRadius()) || FMath::Abs(To.Z) > 300.f || Dist >= Best)
		{
			continue;
		}
		if (Dist > 80.f && (FVector(To.X, To.Y, 0.f).GetSafeNormal() | Fwd) < MinViewDot)
		{
			continue;
		}
		FText Text;
		if (!I->GetInteractionPrompt(Pawn, Text))
		{
			continue;
		}
		Best = Dist;
		Focus = A;
		Prompt = Text.ToString();
	}
	if (Prompt != LastLoggedPrompt)
	{
		LastLoggedPrompt = Prompt;
		UE_LOG(LogTemp, Log, TEXT("[interact] prompt: %s"), *Prompt);
	}
}

void ULDSInteractComponent::ShowOverlay()
{
	if (Overlay.IsValid() || !GetWorld())
	{
		return;
	}
	if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport())
	{
		Overlay = SNew(SLDSInteractOverlay).Owner(this);
		Viewport->AddViewportWidgetContent(Overlay.ToSharedRef(), 6);
	}
}

void ULDSInteractComponent::HideOverlay()
{
	if (Overlay.IsValid() && GetWorld())
	{
		if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport())
		{
			Viewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
		}
	}
	Overlay.Reset();
}

void ULDSInteractComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (const ULDSShopComponent* Shop = ULDSShopComponent::Get(Pawn))
	{
		if (const ACharacter* Char = Cast<ACharacter>(Pawn); Char && Shop->HasPerk(ELDSPerk::Lager))
		{
			Char->GetCharacterMovement()->MaxWalkSpeed *= Shop->GetSpeedMultiplier();
		}
	}
	if (!Pawn || !Pawn->IsLocallyControlled())
	{
		return;
	}
	TryBindInput();
	ShowOverlay();
	Refresh();
}
