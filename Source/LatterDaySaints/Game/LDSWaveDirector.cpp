#include "Game/LDSWaveDirector.h"

#include "Abilities/LDSAttributeSet.h"
#include "Enemies/LDSEnemy.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fonts/SlateFontInfo.h"
#include "Game/LDSPlayerState.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "LDSWaves"

namespace
{
	// Health regenerates after this long without a hit, at this rate (hp/s).
	constexpr float RegenDelay = 4.f;
	constexpr float RegenRate = 12.f;

	ALDSPlayerState* LocalPlayerState(const UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		return PC ? PC->GetPlayerState<ALDSPlayerState>() : nullptr;
	}
}

/** The survival read-out: wave and points at top left, a caption in the middle for a new wave or a fall. */
class SLDSWaveOverlay : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SLDSWaveOverlay) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ALDSWaveDirector>, Director)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args)
	{
		Director = Args._Director;
		const FSlateFontInfo Small = FCoreStyle::GetDefaultFontStyle("Bold", 18);
		const FSlateFontInfo Big = FCoreStyle::GetDefaultFontStyle("Bold", 40);
		const FLinearColor Parchment(0.95f, 0.89f, 0.76f);

		ChildSlot
		[
			SNew(SOverlay)
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(28.f, 22.f)
			[
				SNew(STextBlock).Font(Small).ColorAndOpacity(Parchment).ShadowOffset(FVector2D(1.5f, 1.5f))
					.Text(this, &SLDSWaveOverlay::StatusText)
			]
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(28.f, 22.f)
			[
				SNew(STextBlock).Font(Small).ColorAndOpacity(this, &SLDSWaveOverlay::HealthColour).ShadowOffset(FVector2D(1.5f, 1.5f))
					.Text(this, &SLDSWaveOverlay::HealthText)
			]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0.f, 0.f, 0.f, 260.f)
			[
				SNew(STextBlock).Font(Big).ColorAndOpacity(Parchment).ShadowOffset(FVector2D(2.f, 2.f)).Justification(ETextJustify::Center)
					.Text(this, &SLDSWaveOverlay::CaptionText)
			]
		];
	}

private:
	FText StatusText() const
	{
		const ALDSWaveDirector* D = Director.Get();
		const ALDSPlayerState* PS = D ? LocalPlayerState(D->GetWorld()) : nullptr;
		if (!D || !D->IsRunning())
		{
			return FText::GetEmpty();
		}
		const FText Points = FText::AsNumber(PS ? PS->GetPoints() : 0);
		if (D->IsLull())
		{
			return FText::Format(LOCTEXT("Lull", "Wave {0} in {1}s   ·   {2} points"),
				FText::AsNumber(D->GetWave() + 1), FText::AsNumber(FMath::CeilToInt(D->GetLullLeft())), Points);
		}
		return FText::Format(LOCTEXT("Fight", "Wave {0}   ·   {1} left   ·   {2} points"),
			FText::AsNumber(D->GetWave()), FText::AsNumber(D->GetRemaining()), Points);
	}

	FText HealthText() const
	{
		const ALDSWaveDirector* D = Director.Get();
		const ALDSPlayerState* PS = D ? LocalPlayerState(D->GetWorld()) : nullptr;
		if (!D || !D->IsRunning() || !PS || !PS->GetAttributes())
		{
			return FText::GetEmpty();
		}
		return FText::Format(LOCTEXT("Health", "{0} health"), FText::AsNumber(FMath::CeilToInt(PS->GetAttributes()->GetHealth())));
	}

	FSlateColor HealthColour() const
	{
		const ALDSWaveDirector* D = Director.Get();
		const ALDSPlayerState* PS = D ? LocalPlayerState(D->GetWorld()) : nullptr;
		const float H = PS && PS->GetAttributes() ? PS->GetAttributes()->GetHealth() : 100.f;
		return H < 35.f ? FLinearColor(0.9f, 0.25f, 0.2f) : FLinearColor(0.95f, 0.89f, 0.76f);
	}

	FText CaptionText() const
	{
		const ALDSWaveDirector* D = Director.Get();
		if (!D || !D->IsRunning())
		{
			return FText::GetEmpty();
		}
		if (D->IsWiped())
		{
			return FText::Format(LOCTEXT("Wiped", "You fell on wave {0}"), FText::AsNumber(D->GetWave()));
		}
		const ALDSPlayerState* PS = LocalPlayerState(D->GetWorld());
		if (PS && PS->GetAttributes() && PS->GetAttributes()->IsDead())
		{
			return LOCTEXT("Down", "You are down");
		}
		// Show "Wave n" for the first few seconds of a wave.
		if (!D->IsLull() && D->GetWave() != ShownWave)
		{
			ShownWave = D->GetWave();
			ShownAt = FPlatformTime::Seconds();
		}
		if (!D->IsLull() && FPlatformTime::Seconds() - ShownAt < 3.0)
		{
			return FText::Format(LOCTEXT("Wave", "Wave {0}"), FText::AsNumber(D->GetWave()));
		}
		return FText::GetEmpty();
	}

	TWeakObjectPtr<ALDSWaveDirector> Director;
	mutable int32 ShownWave = 0;
	mutable double ShownAt = -100.0;
};

ALDSWaveDirector::ALDSWaveDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	EnemyClass = ALDSEnemy::StaticClass();
}

void ALDSWaveDirector::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALDSWaveDirector, Wave);
	DOREPLIFETIME(ALDSWaveDirector, Remaining);
	DOREPLIFETIME(ALDSWaveDirector, bLull);
	DOREPLIFETIME(ALDSWaveDirector, bRunning);
	DOREPLIFETIME(ALDSWaveDirector, bWiped);
	DOREPLIFETIME(ALDSWaveDirector, LullEndsAt);
}

void ALDSWaveDirector::BeginPlay()
{
	Super::BeginPlay();
	AddOverlay();
}

void ALDSWaveDirector::EndPlay(const EEndPlayReason::Type Reason)
{
	RemoveOverlay();
	Super::EndPlay(Reason);
}

void ALDSWaveDirector::AddOverlay()
{
	UWorld* World = GetWorld();
	if (Overlay.IsValid() || !World || World->GetNetMode() == NM_DedicatedServer || !GEngine)
	{
		return;
	}
	if (UGameViewportClient* Viewport = World->GetGameViewport())
	{
		Overlay = SNew(SLDSWaveOverlay).Director(this);
		Viewport->AddViewportWidgetContent(Overlay.ToSharedRef(), 5);
	}
}

void ALDSWaveDirector::RemoveOverlay()
{
	if (!Overlay.IsValid())
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		if (UGameViewportClient* Viewport = World->GetGameViewport())
		{
			Viewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
		}
	}
	Overlay.Reset();
}

float ALDSWaveDirector::GetLullLeft() const
{
	const UWorld* World = GetWorld();
	return World ? FMath::Max(0.f, LullEndsAt - World->GetTimeSeconds()) : 0.f;
}

void ALDSWaveDirector::StartMatch()
{
	if (!HasAuthority())
	{
		return;
	}
	StopMatch();
	ResetPlayers();
	bRunning = true;
	bWiped = false;
	Wave = 0;
	bLull = true;
	LullEndsAt = GetWorld()->GetTimeSeconds() + FirstLull;
}

void ALDSWaveDirector::StopMatch()
{
	if (!HasAuthority())
	{
		return;
	}
	for (ALDSEnemy* E : Alive)
	{
		if (IsValid(E))
		{
			E->Destroy();
		}
	}
	Alive.Reset();
	Queued = 0;
	Remaining = 0;
	bRunning = false;
}

void ALDSWaveDirector::SkipLull()
{
	if (HasAuthority() && bRunning && bLull)
	{
		LullEndsAt = GetWorld()->GetTimeSeconds();
	}
}

void ALDSWaveDirector::KillAll()
{
	if (!HasAuthority())
	{
		return;
	}
	Queued = 0;
	for (ALDSEnemy* E : TArray<TObjectPtr<ALDSEnemy>>(Alive))
	{
		if (IsValid(E) && E->GetAbilitySystemComponent())
		{
			E->GetAbilitySystemComponent()->SetNumericAttributeBase(ULDSAttributeSet::GetHealthAttribute(), 0.f);
			OnEnemyDied(E);
			E->Destroy();
		}
	}
}

void ALDSWaveDirector::BeginWave()
{
	++Wave;
	bLull = false;
	Queued = FMath::RoundToInt(3.f + 1.75f * Wave);
	Remaining = Queued;
	NextTrickle = GetWorld()->GetTimeSeconds() + 1.f;
}

void ALDSWaveDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Overlay.IsValid())
	{
		AddOverlay();   // the viewport may not exist yet on the first frame
	}
	if (!HasAuthority() || !bRunning)
	{
		return;
	}

	const float Now = GetWorld()->GetTimeSeconds();
	CheckPlayers();

	if (bWiped)
	{
		if (Now > RestartAt)
		{
			StartMatch();
		}
		return;
	}

	if (bLull)
	{
		if (Now >= LullEndsAt)
		{
			BeginWave();
		}
		return;
	}

	Alive.RemoveAll([](const TObjectPtr<ALDSEnemy>& E) { return !IsValid(E) || E->IsDead(); });
	const int32 Cap = FMath::Min(MaxAlive, 5 + FMath::Min(7, Wave));
	if (Queued > 0 && Alive.Num() < Cap && Now > NextTrickle)
	{
		NextTrickle = Now + TrickleInterval;
		if (TrySpawn())
		{
			--Queued;
		}
	}
	Remaining = Queued + Alive.Num();

	if (Remaining == 0)
	{
		bLull = true;
		LullEndsAt = Now + Lull;
		ResetPlayers();   // anyone down comes back between waves, as in the browser
	}
}

void ALDSWaveDirector::CheckPlayers()
{
	const float Now = GetWorld()->GetTimeSeconds();
	int32 Players = 0, Down = 0;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		ALDSPlayerState* PS = PC ? PC->GetPlayerState<ALDSPlayerState>() : nullptr;
		ULDSAttributeSet* Attr = PS ? PS->GetAttributes() : nullptr;
		if (!Attr)
		{
			continue;
		}
		++Players;
		if (Attr->IsDead())
		{
			++Down;
			if (!PC->IsMoveInputIgnored())
			{
				PC->SetIgnoreMoveInput(true);
			}
			continue;
		}
		// Regeneration after a few quiet seconds.
		float& LastHealth = PS->RegenLastHealth;
		float& LastHurt = PS->RegenLastHurt;
		const float H = Attr->GetHealth();
		if (H < LastHealth - 0.01f)
		{
			LastHurt = Now;
		}
		if (H < Attr->GetMaxHealth() && Now - LastHurt > RegenDelay)
		{
			PS->GetAbilitySystemComponent()->SetNumericAttributeBase(ULDSAttributeSet::GetHealthAttribute(),
				FMath::Min(Attr->GetMaxHealth(), H + RegenRate * GetWorld()->GetDeltaSeconds()));
		}
		LastHealth = Attr->GetHealth();
	}
	if (!bWiped && Players > 0 && Down == Players)
	{
		bWiped = true;
		RestartAt = Now + RestartDelay;
		for (ALDSEnemy* E : Alive)
		{
			if (IsValid(E))
			{
				E->SetActorTickEnabled(false);   // the dead stand over you
			}
		}
	}
}

void ALDSWaveDirector::ResetPlayers()
{
	const bool bFullReset = !bRunning || bWiped;
	TArray<AActor*> Starts;
	UGameplayStatics::GetAllActorsOfClass(this, APlayerStart::StaticClass(), Starts);
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		ALDSPlayerState* PS = PC ? PC->GetPlayerState<ALDSPlayerState>() : nullptr;
		if (!PS || !PS->GetAttributes())
		{
			continue;
		}
		const bool bWasDown = PS->GetAttributes()->IsDead();
		if (bWasDown || bFullReset)
		{
			PS->GetAttributes()->Revive();
			PS->RegenLastHealth = PS->GetAttributes()->GetHealth();
			PC->ResetIgnoreMoveInput();
		}
		if (bFullReset)
		{
			PS->ResetForMatch();
			if (APawn* Pawn = PC->GetPawn(); Pawn && Starts.Num() > 0)
			{
				Pawn->TeleportTo(Starts[0]->GetActorLocation(), Starts[0]->GetActorRotation());
				PC->SetControlRotation(Starts[0]->GetActorRotation());
			}
		}
	}
}

bool ALDSWaveDirector::FindSpawnPoint(FVector& Out) const
{
	TArray<FVector> Players;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (const APawn* P = It->Get() ? It->Get()->GetPawn() : nullptr)
		{
			Players.Add(P->GetActorLocation());
		}
	}
	if (Players.Num() == 0)
	{
		return false;
	}

	// In the woods the dead rise round the field; anywhere else, round the first player.
	const bool bInWoods = FVector::Dist2D(Players[0], WoodsCentre) < WoodsRadius;
	const FVector Centre = bInWoods ? WoodsCentre : Players[0];

	for (int32 Try = 0; Try < 12; ++Try)
	{
		const float A = FMath::FRand() * UE_TWO_PI;
		const float R = 2000.f + FMath::FRand() * 1000.f;
		FVector P = Centre + FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, 0.f);
		if (bInWoods)
		{
			P.X = FMath::Clamp(P.X, WoodsCentre.X - WoodsHalfExtent.X, WoodsCentre.X + WoodsHalfExtent.X);
			P.Y = FMath::Clamp(P.Y, WoodsCentre.Y - WoodsHalfExtent.Y, WoodsCentre.Y + WoodsHalfExtent.Y);
		}
		bool bTooClose = false;
		for (const FVector& Pl : Players)
		{
			bTooClose |= FVector::Dist2D(Pl, P) < 1100.f;
		}
		if (bTooClose)
		{
			continue;
		}

		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSWaveSpawn), false);
		const FVector From(P.X, P.Y, Players[0].Z + 6000.f), To(P.X, P.Y, Players[0].Z - 8000.f);
		if (!GetWorld()->LineTraceSingleByChannel(Hit, From, To, ECC_WorldStatic, Params) || Hit.ImpactNormal.Z < 0.7f)
		{
			continue;
		}
		Out = Hit.ImpactPoint + FVector(0.f, 0.f, 96.f);
		return true;
	}
	return false;
}

bool ALDSWaveDirector::TrySpawn()
{
	FVector Where;
	if (!EnemyClass || !FindSpawnPoint(Where))
	{
		return false;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
	const FTransform Xf(FRotator(0.f, FMath::FRand() * 360.f, 0.f), Where);
	ALDSEnemy* Enemy = GetWorld()->SpawnActorDeferred<ALDSEnemy>(EnemyClass, Xf, this, nullptr, Params.SpawnCollisionHandlingOverride);
	if (!Enemy)
	{
		return false;
	}
	Enemy->SetWave(Wave);
	Enemy->FinishSpawning(Xf);
	if (!IsValid(Enemy))
	{
		return false;
	}
	Enemy->OnEnemyDied.AddUObject(this, &ALDSWaveDirector::OnEnemyDied);
	Alive.Add(Enemy);
	return true;
}

void ALDSWaveDirector::OnEnemyDied(ALDSEnemy* Enemy)
{
	Alive.Remove(Enemy);
	Remaining = Queued + Alive.Num();
}

#undef LOCTEXT_NAMESPACE
