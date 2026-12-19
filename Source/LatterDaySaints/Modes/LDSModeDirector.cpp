#include "Modes/LDSModeDirector.h"

#include "Modes/LDSExploreDirector.h"

#include "Abilities/LDSAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Abilities/LDSGameplayTags.h"
#include "Audio/LDSSound.h"
#include "Combat/LDSCombatLibrary.h"
#include "Enemies/LDSEnemy.h"
#include "Enemies/LDSEnemyTypes.h"
#include "Engine/GameViewportClient.h"
#include "UI/LDSHUDSubsystem.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/LDSPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Progression/LDSProgressSave.h"
#include "Progression/LDSProgressionSubsystem.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Text/STextBlock.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDSModes, Log, All);

namespace
{
	// The browser's MODE_INFO for the two games.
	const TCHAR* RigTitle = TEXT("Face the Rig");
	const TCHAR* RigBlurb = TEXT("One great machine. Only its eyes can be hurt. Jump the rings of sound it throws.");
	const TCHAR* MonstersTitle = TEXT("Among monsters");
	const TCHAR* MonstersSolo = TEXT("Monsters hunt you. See how many you can put down.");
}

/** The results card (the browser's resultsSoon): a title, a line, rows of value / label / note, and two ways on. */
class SLDSModeResults : public SCompoundWidget
{
public:
	struct FRow { FString Value, Label, Note; };

	SLATE_BEGIN_ARGS(SLDSModeResults) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ALDSModeDirector>, Director)
		SLATE_ARGUMENT(FString, Title)
		SLATE_ARGUMENT(FString, Sub)
		SLATE_ARGUMENT(TArray<FRow>, Rows)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args)
	{
		Director = Args._Director;
		const FSlateFontInfo Head = FCoreStyle::GetDefaultFontStyle("Bold", 34);
		const FSlateFontInfo Body = FCoreStyle::GetDefaultFontStyle("Italic", 18);
		const FSlateFontInfo Big = FCoreStyle::GetDefaultFontStyle("Bold", 26);
		const FSlateFontInfo Small = FCoreStyle::GetDefaultFontStyle("Regular", 17);
		const FSlateFontInfo Btn = FCoreStyle::GetDefaultFontStyle("Bold", 20);
		const FLinearColor Parchment(0.95f, 0.9f, 0.78f), Brass(0.86f, 0.68f, 0.3f);
		TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
		for (const FRow& R : Args._Rows)
		{
			Rows->AddSlot().AutoHeight().Padding(0.f, 3.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()
				[ SNew(SBox).WidthOverride(150.f).HAlign(HAlign_Right) [ SNew(STextBlock).Font(Big).ColorAndOpacity(Parchment).Text(FText::FromString(R.Value)) ] ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(16.f, 0.f).VAlign(VAlign_Center)
				[ SNew(SBox).WidthOverride(230.f) [ SNew(STextBlock).Font(Small).ColorAndOpacity(FLinearColor(0.95f, 0.9f, 0.78f, 0.8f)).Text(FText::FromString(R.Label)) ] ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[ SNew(STextBlock).Font(Small).ColorAndOpacity(Brass).Text(FText::FromString(R.Note)) ]
			];
		}
		auto Button = [&](const TCHAR* Label, bool bGold, TFunction<void()> Do) -> TSharedRef<SWidget>
		{
			return SNew(SButton)
				.ContentPadding(FMargin(26.f, 12.f))
				.ButtonColorAndOpacity(bGold ? FLinearColor(0.78f, 0.58f, 0.18f) : FLinearColor(0.22f, 0.19f, 0.15f))
				.OnClicked_Lambda([Do]() { Do(); return FReply::Handled(); })
				[ SNew(STextBlock).Font(Btn).ColorAndOpacity(bGold ? FLinearColor(0.1f, 0.07f, 0.02f) : Parchment).Text(FText::FromString(Label)) ];
		};
		ChildSlot
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.03f, 0.024f, 0.016f, 0.78f))
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 6.f)
				[ SNew(STextBlock).Font(Head).ColorAndOpacity(Parchment).Text(FText::FromString(Args._Title)) ]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 22.f)
				[ SNew(STextBlock).Font(Body).ColorAndOpacity(FLinearColor(0.95f, 0.9f, 0.78f, 0.85f)).Text(FText::FromString(Args._Sub)) ]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 24.f) [ Rows ]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(6.f) [ Button(TEXT("Try again"), true, [this]() { if (ALDSModeDirector* D = Director.Get()) { D->PlayAgain(); } }) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(6.f) [ Button(TEXT("Back to the menu"), false, [this]() { if (ALDSModeDirector* D = Director.Get()) { D->LeaveToMenu(); } }) ]
				]
			]
		];
	}

	virtual bool SupportsKeyboardFocus() const override { return true; }

	TWeakObjectPtr<ALDSModeDirector> Director;
};

// ---------------------------------------------------------------------------------------------------------------------------

ALDSModeDirector::ALDSModeDirector()
{
	PrimaryActorTick.bCanEverTick = true;
}

ELDSModeKind ALDSModeDirector::ParseOption(const FString& Mode)
{
	if (Mode.Equals(TEXT("rig"), ESearchCase::IgnoreCase) || Mode.Equals(TEXT("boss"), ESearchCase::IgnoreCase)) { return ELDSModeKind::Rig; }
	if (Mode.Equals(TEXT("monsters"), ESearchCase::IgnoreCase)) { return ELDSModeKind::Monsters; }
	return ELDSModeKind::None;
}

void ALDSModeDirector::EndPlay(const EEndPlayReason::Type Reason)
{
	RemoveResults();
	if (bActive && Kind == ELDSModeKind::Monsters) { if (ULDSProgressionSubsystem* P = ULDSProgressionSubsystem::Get(this)) { P->ReportSlain(Slain); } }
	Super::EndPlay(Reason);
}

// ---- helpers ---------------------------------------------------------------------------------------------------------------

void ALDSModeDirector::Caption(const FString& Title, const FString& Sub, float Secs, bool bStamp) const
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		ULDSHUDSubsystem::ShowCaption(It->Get(), FText::FromString(Title), FText::FromString(Sub), Secs, bStamp);
	}
	UE_LOG(LogLDSModes, Log, TEXT("caption: %s | %s (%.1fs)"), *Title, *Sub, Secs);
}

void ALDSModeDirector::Feed(const FString& Line) const
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		ULDSHUDSubsystem::AddFeedLine(It->Get(), FText::FromString(Line));
	}
}

void ALDSModeDirector::At(float DelaySecs, TFunction<void()> Fn)
{
	FScheduled S;
	S.At = GetWorld()->GetTimeSeconds() + DelaySecs;
	S.Fn = MoveTemp(Fn);
	Schedule.Add(MoveTemp(S));
}

int32 ALDSModeDirector::CountLive(bool bIncludeBees) const
{
	int32 N = 0;
	for (const ALDSEnemy* E : Alive)
	{
		if (IsValid(E) && !E->IsDead() && (bIncludeBees || E->GetEnemyType() != ELDSEnemyType::Bee)) { ++N; }
	}
	return N;
}

int32 ALDSModeDirector::CountBees() const
{
	int32 N = 0;
	for (const ALDSEnemy* E : Alive)
	{
		if (IsValid(E) && !E->IsDead() && E->GetEnemyType() == ELDSEnemyType::Bee) { ++N; }
	}
	return N;
}

ALDSEnemy* ALDSModeDirector::SpawnOne(ELDSEnemyType Type)
{
	if (!LDSEnemies::ClassForType(Type))
	{
		if (Type != ELDSEnemyType::Wisp) { return nullptr; }   // a bee or the Rig with no class: nothing
		Type = ELDSEnemyType::Shambler;                         // a wisp's place goes to a shambler
	}
	FVector Where;
	// The ground dead rise outside the wire (near a breach); the flyers and the Rig come up inside the ring.
	const bool bGround = Type != ELDSEnemyType::Wisp && Type != ELDSEnemyType::Bee && Type != ELDSEnemyType::Rig;
	if (!FindSpawnPoint(Where, bGround))
	{
		return nullptr;
	}
	// The browser: hp x (1 + 0.04 wave), with wave 0 in these games.
	ALDSEnemy* E = LDSEnemies::Spawn(GetWorld(), Type, Where, FMath::FRand() * 360.f, 0);
	if (E)
	{
		E->OnEnemyDied.AddUObject(this, &ALDSModeDirector::HandleDied);
		Alive.Add(E);
	}
	return E;
}

void ALDSModeDirector::HandleDied(ALDSEnemy* E)
{
	if (IsValid(E) && !bOver && E->GetEnemyType() != ELDSEnemyType::Rig) { ++Slain; }
	OnEnemyDied(E);
}

// ---- starting and stopping -------------------------------------------------------------------------------------------------

void ALDSModeDirector::StartMode(ELDSModeKind K)
{
	if (!HasAuthority() || K == ELDSModeKind::None)
	{
		return;
	}
	StopMatch();
	RemoveResults();
	Kind = K;
	Schedule.Reset();
	bActive = true;
	bOver = bWon = bWiped = false;
	Slain = RigSeconds = 0;
	bRigSpawned = false;
	Rig.Reset();
	RespawnAt = -1.0;
	const double Now = GetWorld()->GetTimeSeconds();
	StartedAt = Now;
	RigAt = Now + RigDelay;
	NextBee = Now + 6.0;
	NextMob = Now + (K == ELDSModeKind::Monsters ? 3.0 : 0.0);
	ResetPlayers();   // the base's full reset (not running): health, points, perks, back to the start
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It) { ULDSHUDSubsystem::ClearBossBar(It->Get()); }
	if (K == ELDSModeKind::Rig)
	{
		Caption(RigTitle, RigBlurb, 3.4f);
	}
	else
	{
		Caption(MonstersTitle, MonstersSolo, 4.f);
	}
	UE_LOG(LogLDSModes, Log, TEXT("mode started: %s"), K == ELDSModeKind::Rig ? TEXT("rig") : TEXT("monsters"));
}

void ALDSModeDirector::StopMatch()
{
	if (!HasAuthority())
	{
		return;
	}
	if (bActive && Kind == ELDSModeKind::Monsters) { if (ULDSProgressionSubsystem* P = ULDSProgressionSubsystem::Get(this)) { P->ReportSlain(Slain); } }
	bActive = false;
	RemoveResults();
	Super::StopMatch();   // destroys every enemy
}

void ALDSModeDirector::KillAll()
{
	if (!HasAuthority())
	{
		return;
	}
	for (ALDSEnemy* E : TArray<TObjectPtr<ALDSEnemy>>(Alive))
	{
		if (IsValid(E) && !E->IsDead())
		{
			// struck by itself, so the death and its sound play but nobody is paid for it
			ULDSCombatLibrary::ApplyDamage(E, E, E, 1.0e7f, LDSTags::Damage_Bullet, LDSTags::HitZone_Chest);
		}
	}
}

void ALDSModeDirector::KillRemaining()
{
	// Whatever is left falls with the Rig (the browser's mobKill(mb, -1)): they die, they are not struck.
	for (ALDSEnemy* E : TArray<TObjectPtr<ALDSEnemy>>(Alive))
	{
		if (IsValid(E) && !E->IsDead())
		{
			// struck by itself, so the death and its sound play but nobody is paid for it
			ULDSCombatLibrary::ApplyDamage(E, E, E, 1.0e7f, LDSTags::Damage_Bullet, LDSTags::HitZone_Chest);
		}
	}
}

void ALDSModeDirector::PlayAgain()
{
	StartMode(Kind);
}

void ALDSModeDirector::LeaveToMenu()
{
	RemoveResults();
	UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Maps/L_MainMenu")));
}

// ---- the loop --------------------------------------------------------------------------------------------------------------

void ALDSModeDirector::Tick(float DeltaSeconds)
{
	AActor::Tick(DeltaSeconds);   // not the wave loop: this mode keeps bRunning false
	if (!HasAuthority() || !bActive)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	for (int32 i = 0; i < Schedule.Num();)
	{
		if (Schedule[i].At <= Now)
		{
			TFunction<void()> Fn = MoveTemp(Schedule[i].Fn);
			Schedule.RemoveAt(i);
			Fn();
		}
		else { ++i; }
	}
	Alive.RemoveAll([](const TObjectPtr<ALDSEnemy>& E) { return !IsValid(E) || E->IsDead(); });

	if (bOver)
	{
		// After a win everyone is up and regenerates; after a loss nothing moves.
		if (bWon) { CheckPlayers(); }
		return;
	}
	if (!bWiped || Kind == ELDSModeKind::Monsters)
	{
		CheckPlayers();   // regeneration, and the wipe (-> OnPlayersWiped)
	}
	if (bWiped)
	{
		if (Kind == ELDSModeKind::Monsters && RespawnAt > 0.0 && Now > RespawnAt)
		{
			RespawnAt = -1.0;
			ReviveAll(true);
			bWiped = false;
			for (ALDSEnemy* E : Alive) { if (IsValid(E)) { E->SetActorTickEnabled(true); } }
		}
		return;
	}
	Remaining = Alive.Num();
	if (Kind == ELDSModeKind::Rig) { TickRig(Now); }
	else if (Kind == ELDSModeKind::Monsters) { TickMonsters(Now); }
}

void ALDSModeDirector::TickRig(double Now)
{
	if (!bRigSpawned)
	{
		if (Now >= RigAt)
		{
			if (ALDSEnemy* R = SpawnOne(ELDSEnemyType::Rig))
			{
				Rig = R;
				bRigSpawned = true;
				RigBornAt = Now;
				NextMob = Now + 9.0;   // GAME.trickle = t + 9
				Caption(TEXT("The Rig awakens"), TEXT("Only its eyes can be hurt. Jump the rings of sound."), 5.f);
				ULDSSound::PlayUI(this, TEXT("bell_deep"));
				UE_LOG(LogLDSModes, Log, TEXT("the Rig rises at (%.0f, %.0f)"), R->GetActorLocation().X, R->GetActorLocation().Y);
			}
			else if (Now > RigAt + 20.0)
			{
				UE_LOG(LogLDSModes, Warning, TEXT("no room for the Rig (no class or no spawn point)"));
				RigAt = Now + 5.0;
			}
		}
		return;
	}
	const ALDSEnemy* R = Rig.Get();
	if (!IsValid(R) || R->IsDead())
	{
		Win();
		return;
	}
	// else if (t > trickle && live < 4) { trickle = t + 7; mobSpawn(rand < 0.18 ? 'brute' : 'shambler') }
	if (Now > NextMob && CountLive(false) < 4 && Alive.Num() < MaxAlive)
	{
		NextMob = Now + 7.0;
		SpawnOne(FMath::FRand() < 0.18f ? ELDSEnemyType::Brute : ELDSEnemyType::Shambler);
	}
	TickBees(Now, 3);
}

void ALDSModeDirector::TickMonsters(double Now)
{
	// else if (monsters && t > trickle && live < 7) { trickle = t + 4; mobSpawn(rand of the eight) }
	if (Now > NextMob && CountLive(false) < 7 && Alive.Num() < MaxAlive)
	{
		NextMob = Now + 4.0;
		static const ELDSEnemyType Mix[8] = {
			ELDSEnemyType::Shambler, ELDSEnemyType::Shambler, ELDSEnemyType::Shambler, ELDSEnemyType::Wisp,
			ELDSEnemyType::Brute, ELDSEnemyType::Brute, ELDSEnemyType::Shambler, ELDSEnemyType::Hound };
		SpawnOne(Mix[FMath::RandRange(0, 7)]);
	}
	TickBees(Now, 3);
}

void ALDSModeDirector::TickBees(double Now, int32 Most)
{
	// beesCome: every 5-9 s, if fewer than `most` are up, one drifts in.
	if (Now < NextBee) { return; }
	NextBee = Now + 5.0 + FMath::FRand() * 4.0;
	if (CountBees() < Most) { SpawnOne(ELDSEnemyType::Bee); }
}

// ---- the ends --------------------------------------------------------------------------------------------------------------

void ALDSModeDirector::ReviveAll(bool bMove)
{
	TArray<AActor*> Starts;
	UGameplayStatics::GetAllActorsOfClass(this, APlayerStart::StaticClass(), Starts);
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		ALDSPlayerState* PS = PC ? PC->GetPlayerState<ALDSPlayerState>() : nullptr;
		if (!PS || !PS->GetAttributes() || !PS->GetAttributes()->IsDead()) { continue; }
		PS->GetAttributes()->Revive();
		PS->RegenLastHealth = PS->GetAttributes()->GetHealth();
		PC->ResetIgnoreMoveInput();
		if (bMove)
		{
			// spawn(): a random place 9-17 m from the field's centre, on the ground
			FVector At = WoodsCentre;
			for (int32 Try = 0; Try < 8; ++Try)
			{
				const float A = FMath::FRand() * UE_TWO_PI, R = 900.f + FMath::FRand() * 800.f;
				const FVector P = WoodsCentre + FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, 0.f);
				FHitResult Hit;
				FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSModeRespawn), false);
				const float Z0 = Starts.Num() > 0 ? Starts[0]->GetActorLocation().Z : 0.f;
				if (GetWorld()->LineTraceSingleByChannel(Hit, FVector(P.X, P.Y, Z0 + 6000.f), FVector(P.X, P.Y, Z0 - 8000.f), ECC_WorldStatic, Params) && Hit.ImpactNormal.Z > 0.7f)
				{
					At = Hit.ImpactPoint + FVector(0.f, 0.f, 110.f);
					break;
				}
			}
			if (APawn* Pawn = PC->GetPawn())
			{
				const FRotator Face = (WoodsCentre - At).Rotation();
				if (At != WoodsCentre) { Pawn->TeleportTo(At, FRotator(0.f, Face.Yaw, 0.f)); PC->SetControlRotation(FRotator(0.f, Face.Yaw, 0.f)); }
				else if (Starts.Num() > 0) { Pawn->TeleportTo(Starts[0]->GetActorLocation(), Starts[0]->GetActorRotation()); }
			}
		}
	}
}

bool ALDSModeDirector::OnPlayersWiped()
{
	if (!bActive || bOver) { return false; }
	if (Kind == ELDSModeKind::Rig)
	{
		Lose();
	}
	else
	{
		Caption(TEXT("The monsters got you"), TEXT("Back in three seconds"), 4.f);
		if (ULDSProgressionSubsystem* P = ULDSProgressionSubsystem::Get(this)) { P->ReportSlain(Slain); }
		RespawnAt = GetWorld()->GetTimeSeconds() + RespawnDelay;
	}
	return false;   // never the survival restart
}

void ALDSModeDirector::Lose()
{
	if (bOver) { return; }
	bOver = true;
	bWon = false;
	Caption(TEXT("The Rig still stands"), TEXT("Shoot it in the eyes."), 6.f);
	if (ULDSProgressionSubsystem* P = ULDSProgressionSubsystem::Get(this)) { P->BumpStat(TEXT("games")); }
	At(ResultsDelay, [this]() { ShowResults(false); });
	UE_LOG(LogLDSModes, Log, TEXT("LOST: the Rig still stands (%.0fs)"), GetWorld()->GetTimeSeconds() - StartedAt);
}

void ALDSModeDirector::Win()
{
	if (bOver) { return; }
	const double Now = GetWorld()->GetTimeSeconds();
	bOver = true;
	bWon = true;
	RigSeconds = FMath::Max(1, FMath::RoundToInt((float)(Now - RigBornAt)));
	KillRemaining();
	ReviveAll(false);
	Caption(TEXT("The Rig is silenced"), FString::Printf(TEXT("Both eyes out in %d seconds"), RigSeconds), 7.f);
	Feed(FString::Printf(TEXT("The Rig was silenced in %d seconds."), RigSeconds));
	// [196, 261.6, 329.6, 392, 523.3] each 0.16 s apart: the chime, five times
	for (int32 i = 0; i < 5; ++i) { At(i * 0.16f, [this]() { ULDSSound::PlayUI(this, TEXT("win")); }); }
	At(ResultsDelay, [this]() { ShowResults(true); });
	UE_LOG(LogLDSModes, Log, TEXT("WON: the Rig is silenced in %d s"), RigSeconds);
}

void ALDSModeDirector::ForceWin()
{
	if (Kind != ELDSModeKind::Rig) { return; }
	if (ALDSEnemy* R = Rig.Get())
	{
		APawn* Player = GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->GetPawn() : nullptr;
		ULDSCombatLibrary::ApplyDamage(Player, Player, R, 1.0e7f, LDSTags::Damage_Bullet, LDSTags::HitZone_WeakPoint);   // an eye
	}
}

void ALDSModeDirector::ForceLose()
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (APawn* Pawn = It->Get() ? It->Get()->GetPawn() : nullptr)
		{
			ULDSCombatLibrary::ApplyDamage(this, this, Pawn, 100000.f, LDSTags::Damage_Melee, LDSTags::HitZone_Chest);
		}
	}
}

// ---- the results card ------------------------------------------------------------------------------------------------------

void ALDSModeDirector::ShowResults(bool bWonGame)
{
	UWorld* W = GetWorld();
	if (!W || !W->GetGameViewport() || Results.IsValid()) { return; }
	const ALDSPlayerState* PS = nullptr;
	APlayerController* PC = W->GetFirstPlayerController();
	if (PC) { PS = PC->GetPlayerState<ALDSPlayerState>(); }
	const int32 Secs = FMath::Max(1, FMath::RoundToInt((float)(W->GetTimeSeconds() - StartedAt - ResultsDelay)));
	TArray<SLDSModeResults::FRow> Rows;
	if (bWonGame)
	{
		FString Note;
		if (const ULDSProgressionSubsystem* P = ULDSProgressionSubsystem::Get(this))
		{
			const int32 Best = P->GetSave() ? P->GetSave()->BestRigSeconds : 0;
			Note = (Best > 0 && Best >= RigSeconds) ? TEXT("A new best") : (Best > 0 ? FString::Printf(TEXT("Best %d s"), Best) : FString());
		}
		Rows.Add({ FString::Printf(TEXT("%d s"), RigSeconds), TEXT("To silence the Rig"), Note });
	}
	Rows.Add({ FString::FromInt(Slain), TEXT("Monsters slain"), TEXT("") });
	Rows.Add({ FString::FromInt(PS ? PS->GetPoints() : 0), TEXT("Points in hand"), TEXT("") });
	Rows.Add({ FString::Printf(TEXT("%d:%02d"), Secs / 60, Secs % 60), TEXT("Time"), TEXT("") });
	Results = SNew(SLDSModeResults).Director(this)
		.Title(bWonGame ? TEXT("The Rig is silenced") : TEXT("The Rig still stands"))
		.Sub(bWonGame ? FString::Printf(TEXT("Both eyes out in %d seconds"), RigSeconds) : FString(TEXT("Only its eyes can be hurt")))
		.Rows(Rows);
	W->GetGameViewport()->AddViewportWidgetContent(Results.ToSharedRef(), 60);
	if (PC)
	{
		FInputModeGameAndUI Mode;
		Mode.SetWidgetToFocus(Results);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
		PC->SetShowMouseCursor(true);
	}
	UE_LOG(LogLDSModes, Log, TEXT("results card shown (won=%d)"), bWonGame);
}

void ALDSModeDirector::RemoveResults()
{
	if (!Results.IsValid()) { return; }
	if (UWorld* W = GetWorld())
	{
		if (UGameViewportClient* VP = W->GetGameViewport()) { VP->RemoveViewportWidgetContent(Results.ToSharedRef()); }
		if (APlayerController* PC = W->GetFirstPlayerController())
		{
			PC->SetInputMode(FInputModeGameOnly());
			PC->SetShowMouseCursor(false);
		}
	}
	Results.Reset();
}

FString ALDSModeDirector::Describe() const
{
	return FString::Printf(TEXT("kind=%d on=%d over=%d won=%d wiped=%d alive=%d slain=%d rig=%d rigSecs=%d results=%d"),
		(int32)Kind, bActive, bOver, bWon, bWiped, Alive.Num(), Slain, bRigSpawned, RigSeconds, Results.IsValid());
}

// ---- console ---------------------------------------------------------------------------------------------------------------
// LDSMode is shared with the explore / walk directors (Modes/LDSExploreDirector.cpp); this is the part for the Rig and Monsters.
bool LDSModeDirectorCommand(const TArray<FString>& Args, UWorld* World, FString& OutLine)
{
	ALDSModeDirector* D = nullptr;
	for (TActorIterator<ALDSModeDirector> It(World); It; ++It) { D = *It; break; }
	const FString Cmd = Args.Num() > 0 ? Args[0].ToLower() : FString();
	const ELDSModeKind K = ALDSModeDirector::ParseOption(Cmd);
	if (K != ELDSModeKind::None)
	{
		for (TActorIterator<ALDSExploreDirector> It(World); It; ++It) { It->Destroy(); }   // one game at a time
	}
	if (!D && K != ELDSModeKind::None)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		D = World->SpawnActor<ALDSModeDirector>(ALDSModeDirector::StaticClass(), FTransform::Identity, Params);
	}
	if (!D) { return false; }
	if (K != ELDSModeKind::None) { D->StartMode(K); }
	else if (Cmd == TEXT("stop")) { D->StopMatch(); }
	else if (Cmd == TEXT("kill")) { D->KillAll(); }
	else if (Cmd == TEXT("win")) { D->ForceWin(); }
	else if (Cmd == TEXT("lose")) { D->ForceLose(); }
	else if (Cmd == TEXT("again")) { D->PlayAgain(); }
	else if (Cmd != TEXT("status")) { return false; }
	OutLine = D->Describe();
	return true;
}
