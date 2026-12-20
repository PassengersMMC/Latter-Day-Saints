#include "Campaign/LDSCampaignDirector.h"

#include "Abilities/LDSAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Atmosphere/LDSAtmosphereDirector.h"
#include "Audio/LDSSound.h"
#include "Campaign/LDSCampaignDigSpot.h"
#include "Enemies/LDSEnemy.h"
#include "Enemies/LDSEnemyTypes.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/LDSPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Styling/CoreStyle.h"
#include "UI/LDSHUDSubsystem.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Text/STextBlock.h"

DEFINE_LOG_CATEGORY_STATIC(LogLDSCampaign, Log, All);

namespace
{
	constexpr float CampRegenDelay = 4.f, CampRegenRate = 12.f;

	const TCHAR* CampTakeTitle = TEXT("You took the gold");
	const TCHAR* CampTakeSub = TEXT("The valley is richer, and the lodge will not forget who opened its wall.");
	const TCHAR* CampSealTitle = TEXT("You sealed the cache");
	const TCHAR* CampSealSub = TEXT("The markers are set back. The gold of Bentley Branch stays where the lodge put it.");
}

/** The ending card: the box under the cross, "Take the gold" or "Seal it again" (the browser's storyEnding). */
class SLDSEndingOverlay : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SLDSEndingOverlay) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ALDSCampaignDirector>, Director)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args)
	{
		Director = Args._Director;
		const FSlateFontInfo Head = FCoreStyle::GetDefaultFontStyle("Bold", 34);
		const FSlateFontInfo Body = FCoreStyle::GetDefaultFontStyle("Regular", 20);
		const FSlateFontInfo Btn = FCoreStyle::GetDefaultFontStyle("Bold", 20);
		const FLinearColor Parchment(0.95f, 0.9f, 0.78f);
		auto Button = [&](const TCHAR* Label, ELDSCampaignEnding Choice, bool bGold) -> TSharedRef<SWidget>
		{
			return SNew(SButton)
				.ContentPadding(FMargin(26.f, 12.f))
				.ButtonColorAndOpacity(bGold ? FLinearColor(0.78f, 0.58f, 0.18f) : FLinearColor(0.22f, 0.19f, 0.15f))
				.OnClicked_Lambda([this, Choice]() { if (ALDSCampaignDirector* D = Director.Get()) { D->ChooseEnding(Choice); } return FReply::Handled(); })
				[ SNew(STextBlock).Font(Btn).ColorAndOpacity(bGold ? FLinearColor(0.1f, 0.07f, 0.02f) : Parchment).Text(FText::FromString(Label)) ];
		};
		ChildSlot
		[
			SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.03f, 0.024f, 0.016f, 0.72f))
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(620.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 12.f)
					[ SNew(STextBlock).Font(Head).ColorAndOpacity(Parchment).Text(FText::FromString(TEXT("The Bentley Branch gold"))) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 24.f)
					[ SNew(STextBlock).Font(Body).ColorAndOpacity(FLinearColor(0.95f, 0.9f, 0.78f, 0.9f)).AutoWrapText(true).Justification(ETextJustify::Center)
						.Text(FText::FromString(TEXT("Under the stone cross, five feet down: a box of oak and leather, and six thousand dollars in gold coin, twenty-two pounds of it, where Bentley Lodge put it in 1863."))) ]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(6.f) [ Button(TEXT("Take the gold"), ELDSCampaignEnding::TookTheGold, true) ]
						+ SHorizontalBox::Slot().AutoWidth().Padding(6.f) [ Button(TEXT("Seal it again"), ELDSCampaignEnding::SealedIt, false) ]
					]
				]
			]
		];
	}
	TWeakObjectPtr<ALDSCampaignDirector> Director;
};

// -------------------------------------------------------------------------------------------------------------------------

ALDSCampaignDirector::ALDSCampaignDirector()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ALDSCampaignDirector::BeginPlay()
{
	Super::BeginPlay();
	// The level's campaign props (stakes, string, the stone stack) are tagged and sleep until a campaign is on.
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(TEXT("LDSCampaign")) || It->ActorHasTag(TEXT("LDSCampaignWall")))
		{
			It->SetActorHiddenInGame(false);
		}
	}
}

void ALDSCampaignDirector::EndPlay(const EEndPlayReason::Type Reason)
{
	RemoveEndingCard();
	if (UWorld* W = GetWorld())
	{
		if (APlayerController* PC = W->GetFirstPlayerController()) { ULDSHUDSubsystem::ClearBossBar(PC); }
	}
	Super::EndPlay(Reason);
}

// ---- small helpers --------------------------------------------------------------------------------------------------------

void ALDSCampaignDirector::Caption(const FString& Title, const FString& Sub, float Secs, bool bStamp) const
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		ULDSHUDSubsystem::ShowCaption(It->Get(), FText::FromString(Title), FText::FromString(Sub), Secs, bStamp);
	}
	UE_LOG(LogLDSCampaign, Log, TEXT("caption: %s | %s (%.1fs)"), *Title, *Sub, Secs);
}

void ALDSCampaignDirector::Feed(const FString& Line) const
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		ULDSHUDSubsystem::AddFeedLine(It->Get(), FText::FromString(Line));
	}
}

void ALDSCampaignDirector::At(float DelaySecs, TFunction<void()> Fn)
{
	FScheduled S;
	S.At = GetWorld()->GetTimeSeconds() + DelaySecs;
	S.Fn = MoveTemp(Fn);
	Schedule.Add(MoveTemp(S));
}

float ALDSCampaignDirector::Say(const TArray<FLDSCaptionLine>& Lines, float StartDelay)
{
	float Offset = StartDelay;
	for (const FLDSCaptionLine& L : Lines)
	{
		const FLDSCaptionLine Copy = L;
		At(Offset, [this, Copy]() { Caption(Copy.Title, Copy.Sub, Copy.Secs); });
		Offset += L.Secs + 0.4f;
	}
	return Offset;
}

void ALDSCampaignDirector::Chime()
{
	ULDSSound::PlayUI(this, TEXT("bell_muster"));
}

FString ALDSCampaignDirector::GetNumbersText() const
{
	TArray<FString> Parts;
	for (int32 V : LDSCampaignData::AllNumbers())
	{
		Parts.Add(Nums.Contains(V) ? FString::FromInt(V) : FString(TEXT("?")));
	}
	return FString::Join(Parts, TEXT("  ·  "));
}

void ALDSCampaignDirector::GrantNumber(int32 Value)
{
	Nums.AddUnique(Value);
	Chime();
}

int32 ALDSCampaignDirector::GetChapter() const
{
	return LDSCampaignData::ChapterIndexFor(FMath::Max(1, GetWave())) + 1;
}

void ALDSCampaignDirector::ApplyChapterLighting(int32 ChapterIndex, bool bReset)
{
	if (!bChapterLighting || !GetWorld())
	{
		return;
	}
	if (ULDSAtmosphereSubsystem* Sub = GetWorld()->GetSubsystem<ULDSAtmosphereSubsystem>())
	{
		if (ALDSAtmosphereDirector* A = Sub->GetDirector())
		{
			if (bReset)
			{
				A->SetAuto(true);   // the browser's storyReset puts the scene back
			}
			else
			{
				A->SetPreset(LDSCampaignData::Chapters()[ChapterIndex].AtmosPreset, 6.f);
			}
		}
	}
}

// ---- the base wave loop's hooks -------------------------------------------------------------------------------------------

void ALDSCampaignDirector::StartMatch()
{
	StartCampaign();   // LDSWaves start, a wipe's restart: a campaign director always starts the campaign
}

void ALDSCampaignDirector::StopMatch()
{
	Boss.Reset();
	if (bCampaignOn && GetWorld())
	{
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) { ULDSHUDSubsystem::ClearBossBar(PC); }
	}
	Super::StopMatch();
}

void ALDSCampaignDirector::KillAll()
{
	Boss.Reset();
	Super::KillAll();
}

TArray<ELDSEnemyType> ALDSCampaignDirector::BuildWaveList(int32 N) const
{
	return bCampaignOn ? LDSCampaignData::BuildWaveList(N) : Super::BuildWaveList(N);
}

float ALDSCampaignDirector::GetLullSeconds(int32 ClearedWave) const
{
	return Super::GetLullSeconds(ClearedWave);   // 100 s before wave 1, 75 s after each (OnWaveCleared stretches it for the captions)
}

bool ALDSCampaignDirector::OnPlayersWiped()
{
	if (!bCampaignOn)
	{
		return true;
	}
	WipeRestartAt = GetWorld()->GetTimeSeconds() + RestartDelay;   // Tick starts the campaign over
	return false;
}

// ---- starting -------------------------------------------------------------------------------------------------------------

void ALDSCampaignDirector::StartCampaign()
{
	if (!HasAuthority())
	{
		return;
	}
	Schedule.Reset();
	Nums.Reset();
	Dug.Reset();
	Fin = 0;
	Ending = ELDSCampaignEnding::None;
	ActiveDig = FDig();
	RemoveEndingCard();
	LastChapter = -1;
	FinDownSince = -1.0;
	WipeRestartAt = -1.0;
	Super::StartMatch();   // stops, resets the players, wave 0, the first lull
	bCampaignOn = true;
	ApplyChapterLighting(0, true);
	for (TActorIterator<ALDSCampaignDigSpot> It(GetWorld()); It; ++It)
	{
		It->ResetSpot();
		It->SetCampaignActive(true);
	}
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) { ULDSHUDSubsystem::ClearBossBar(PC); }
	UE_LOG(LogLDSCampaign, Log, TEXT("campaign started: first lull %.0fs, ring the muster bell to begin"), FirstLull);
}

void ALDSCampaignDirector::ResumeMatch(int32 InWave, float LullSeconds)
{
	if (!HasAuthority())
	{
		return;
	}
	StartCampaign();   // the survey, the spots, the first lull: replaced just below
	if (InWave > 5) { Nums.AddUnique(9); }
	if (InWave > 10) { Nums.AddUnique(15); }
	Super::ResumeMatch(InWave, LullSeconds);
}

void ALDSCampaignDirector::JumpToWave(int32 N)
{
	if (!HasAuthority())
	{
		return;
	}
	N = FMath::Clamp(N, 1, 20);
	if (!bCampaignOn)
	{
		StartCampaign();
	}
	if (!IsRunning())
	{
		Super::StartMatch();   // after the finale the base was stopped
	}
	Schedule.Reset();
	ActiveDig = FDig();
	RemoveEndingCard();
	Fin = 0;
	Ending = ELDSCampaignEnding::None;
	WipeRestartAt = -1.0;
	KillAll();
	bWiped = false;
	if (N > 5) { Nums.AddUnique(9); }
	if (N > 10) { Nums.AddUnique(15); }
	Wave = N - 1;
	bLull = true;
	LullEndsAt = GetWorld()->GetTimeSeconds();
	UE_LOG(LogLDSCampaign, Log, TEXT("jump: wave %d (chapter %d) begins now"), N, LDSCampaignData::ChapterIndexFor(N) + 1);
}

// ---- tick -----------------------------------------------------------------------------------------------------------------

void ALDSCampaignDirector::Tick(float DeltaSeconds)
{
	if (bCampaignOn && HasAuthority())
	{
		const double Now = GetWorld()->GetTimeSeconds();
		for (int32 i = 0; i < Schedule.Num();)
		{
			if (Schedule[i].At <= Now)
			{
				TFunction<void()> Fn = MoveTemp(Schedule[i].Fn);
				Schedule.RemoveAt(i);
				Fn();
			}
			else
			{
				++i;
			}
		}
	}
	Super::Tick(DeltaSeconds);   // the waves, the lulls, regeneration, the wipe check, the read-out
	if (!bCampaignOn || !HasAuthority())
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	UpdatePlayers(Now);
	UpdateSpots();
	UpdateDig(Now);
	if (bWiped && WipeRestartAt > 0.0 && Now > WipeRestartAt)
	{
		StartCampaign();
		return;
	}
	if (IsRunning() && !IsLull() && !IsWiped())
	{
		UpdateBossBar();
	}
}

void ALDSCampaignDirector::UpdatePlayers(double Now)
{
	if (IsRunning())
	{
		FinDownSince = -1.0;   // the base regenerates and handles a wipe
		return;
	}
	// The finale (the waves are over) has no wipe: whoever falls at the hole gets up again after a few seconds.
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
			if (!PC->IsMoveInputIgnored()) { PC->SetIgnoreMoveInput(true); }
			continue;
		}
		const float H = Attr->GetHealth();
		if (H < PS->RegenLastHealth - 0.01f) { PS->RegenLastHurt = (float)Now; }
		if (H < Attr->GetMaxHealth() && Now - PS->RegenLastHurt > CampRegenDelay)
		{
			PS->GetAbilitySystemComponent()->SetNumericAttributeBase(ULDSAttributeSet::GetHealthAttribute(),
				FMath::Min(Attr->GetMaxHealth(), H + CampRegenRate * GetWorld()->GetDeltaSeconds()));
		}
		PS->RegenLastHealth = Attr->GetHealth();
	}
	if (Players == 0 || Down != Players)
	{
		FinDownSince = -1.0;
		return;
	}
	if (FinDownSince < 0.0) { FinDownSince = Now; }
	if (Now - FinDownSince > RestartDelay)
	{
		FinDownSince = -1.0;
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			ALDSPlayerState* PS = It->Get() ? It->Get()->GetPlayerState<ALDSPlayerState>() : nullptr;
			if (PS && PS->GetAttributes())
			{
				PS->GetAttributes()->Revive();
				PS->RegenLastHealth = PS->GetAttributes()->GetHealth();
				It->Get()->ResetIgnoreMoveInput();
			}
		}
	}
}

// ---- waves ----------------------------------------------------------------------------------------------------------------

void ALDSCampaignDirector::OnWaveBegan(int32 N)
{
	Super::OnWaveBegan(N);
	if (!bCampaignOn)
	{
		return;
	}
	const FLDSChapterDef& C = LDSCampaignData::ChapterFor(N);
	const int32 ChapterIdx = LDSCampaignData::ChapterIndexFor(N);
	const int32 Count = Queue.Num();
	const bool bBossWave = N == C.To && C.bHasBoss;
	if (bBossWave && N % 10 != 0)
	{
		ULDSSound::PlayUI(this, TEXT("bell_deep"));   // the base rings it for every tenth wave only
	}
	UE_LOG(LogLDSCampaign, Log, TEXT("wave %d (%s) begins: %d to come"), N, *C.Name, Count);

	const FString Stamp = FString::Printf(TEXT("Wave %s"), *LDSCampaignData::Roman(N));
	if (ChapterIdx != LastChapter)
	{
		ApplyChapterLighting(ChapterIdx, false);   // also when a test jumps into the middle of a chapter
		LastChapter = ChapterIdx;
	}
	if (N == C.From)
	{
		const float Wait = Say(C.Intro, 0.4f);
		const FString Name = C.Name;
		At(Wait, [this, Stamp, Name, Count]() { Caption(Stamp, FString::Printf(TEXT("%s. %d are coming."), *Name, Count), 4.f, true); });
	}
	else if (bBossWave)
	{
		const FLDSCaptionLine B = C.BossSay;
		At(0.4f, [this, B]() { Caption(B.Title, B.Sub, B.Secs); });
	}
	else
	{
		const FString Name = C.Name;
		At(0.4f, [this, Stamp, Name]() { Caption(Stamp, Name, 3.f, true); });
	}
}

void ALDSCampaignDirector::OnWaveCleared(int32 N)
{
	Super::OnWaveCleared(N);
	if (!bCampaignOn)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	const FLDSChapterDef& C = LDSCampaignData::ChapterFor(N);
	UE_LOG(LogLDSCampaign, Log, TEXT("wave %d cleared"), N);
	Boss.Reset();
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) { ULDSHUDSubsystem::ClearBossBar(PC); }

	TArray<FLDSCaptionLine> Lines;
	if (const FLDSClueDef* Clue = LDSCampaignData::ClueFor(N))
	{
		GrantNumber(Clue->Value);
		FLDSCaptionLine L;
		L.Title = Clue->Title;
		L.Sub = Clue->Text + TEXT("   Numbers  ") + GetNumbersText();
		L.Secs = 6.f;
		Lines.Add(L);
	}
	if (N == C.To)
	{
		Lines.Add(C.Won);
	}
	float Wait = 0.f;
	if (Lines.Num() == 0)
	{
		const FString Held = FString::Printf(TEXT("Held %s"), *LDSCampaignData::Roman(N));
		At(0.3f, [this, Held]() { Caption(Held, TEXT("Catch your breath"), 3.f, true); });
	}
	else
	{
		Wait = Say(Lines, 0.3f);
	}

	if (N >= 20)
	{
		// The last wave is down. The waves are over; what is left is to find the cross and dig under it.
		Fin = 1;
		StopMatch();   // no more wave read-out, no bell
		At(Wait + 0.5f, [this]()
		{
			const bool bCross = Dug.Contains(TEXT("cross"));
			Caption(bCross ? TEXT("Dig straight down under the cross") : TEXT("Find the cross"),
				bCross ? TEXT("Six feet south of the serpent stone.") : TEXT("Twenty-seven, thirty-six, forty-five, and then six feet south of the serpent stone."), 7.f);
		});
		return;
	}
	LullEndsAt = FMath::Max(LullEndsAt, (float)Now + Wait + 1.5f);   // the captions finish before the next wave
}

// ---- extras and the boss bar ----------------------------------------------------------------------------------------------

ALDSEnemy* ALDSCampaignDirector::SpawnExtra(ELDSEnemyType Type)
{
	FVector Where;
	if (!FindSpawnPoint(Where))
	{
		return nullptr;
	}
	ALDSEnemy* E = LDSEnemies::Spawn(GetWorld(), Type, Where, FMath::FRand() * 360.f, FMath::Max(1, GetWave()));
	if (E)
	{
		E->OnEnemyDied.AddUObject(this, &ALDSCampaignDirector::OnEnemyDied);
		Alive.Add(E);
	}
	return E;
}

void ALDSCampaignDirector::UpdateBossBar()
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC) { return; }
	ALDSEnemy* B = Boss.Get();
	if (!B)
	{
		for (ALDSEnemy* E : Alive)
		{
			if (IsValid(E) && !E->IsDead() && (E->GetEnemyType() == ELDSEnemyType::Captain || E->GetEnemyType() == ELDSEnemyType::Colonel))
			{
				Boss = E;
				B = E;
				UE_LOG(LogLDSCampaign, Log, TEXT("boss risen: %s at (%.0f, %.0f)"), *E->GetDisplayName().ToString(), E->GetActorLocation().X, E->GetActorLocation().Y);
				break;
			}
		}
		if (!B) { return; }
	}
	if (!IsValid(B) || B->IsDead())
	{
		Boss.Reset();
		ULDSHUDSubsystem::ClearBossBar(PC);
		UE_LOG(LogLDSCampaign, Log, TEXT("boss down"));
		return;
	}
	float Frac = 1.f;
	if (UAbilitySystemComponent* ASC = B->GetAbilitySystemComponent())
	{
		const float Max = ASC->GetNumericAttribute(ULDSAttributeSet::GetMaxHealthAttribute());
		Frac = Max > 0.f ? ASC->GetNumericAttribute(ULDSAttributeSet::GetHealthAttribute()) / Max : 1.f;
	}
	ULDSHUDSubsystem::SetBossBar(PC, B->GetDisplayName(), Frac);
}

// ---- the survey -----------------------------------------------------------------------------------------------------------

void ALDSCampaignDirector::UpdateSpots()
{
	const int32 W = GetWave();
	auto Has = [this](const TCHAR* K) { return Dug.Contains(FName(K)); };
	for (TActorIterator<ALDSCampaignDigSpot> It(GetWorld()); It; ++It)
	{
		ALDSCampaignDigSpot* S = *It;
		const FName K = S->SpotKey;
		bool bNeed = false;
		if (K == "node") { bNeed = W >= 10; }
		else if (K == "chain" || K == "ouro") { bNeed = Has(TEXT("node")); }
		else if (K == "cap" || K == "pocket" || K == "wall") { bNeed = Has(TEXT("ouro")) && W >= 15; }
		else if (K == "cross") { bNeed = Has(TEXT("ouro")) && Has(TEXT("pocket")) && Has(TEXT("wall")); }
		else if (K == "gold") { bNeed = Has(TEXT("cross")) && Fin == 1; }
		S->SetAvailable(bNeed && !S->IsDug());
	}
}

bool ALDSCampaignDirector::BeginDig(ALDSCampaignDigSpot* Spot, APawn* User)
{
	if (!HasAuthority() || !bCampaignOn || !Spot || !Spot->IsAvailable() || ActiveDig.Spot.IsValid())
	{
		return false;
	}
	ActiveDig.Spot = Spot;
	ActiveDig.Pawn = User;
	ActiveDig.T0 = GetWorld()->GetTimeSeconds();
	Spot->SetDigPercent(0.f);
	UE_LOG(LogLDSCampaign, Log, TEXT("dig begins: %s"), *Spot->SpotKey.ToString());
	return true;
}

void ALDSCampaignDirector::UpdateDig(double Now)
{
	ALDSCampaignDigSpot* S = ActiveDig.Spot.Get();
	if (!S)
	{
		return;
	}
	APawn* P = ActiveDig.Pawn.Get();
	const ALDSPlayerState* PS = P ? P->GetPlayerState<ALDSPlayerState>() : nullptr;
	const bool bDead = !PS || !PS->GetAttributes() || PS->GetAttributes()->IsDead();
	if (!P || bDead || FVector::Dist2D(P->GetActorLocation(), S->GetDigCentre()) > 220.f)
	{
		S->SetDigPercent(-1.f);
		ActiveDig = FDig();
		Caption(TEXT("You left the hole"), TEXT(""), 1.4f);
		return;
	}
	const float Pct = FMath::Clamp(float((Now - ActiveDig.T0) / S->DigSeconds), 0.f, 1.f);
	S->SetDigPercent(Pct);
	if (Pct >= 1.f)
	{
		const FName Key = S->SpotKey;
		ActiveDig = FDig();
		SiteDone(Key, P);
	}
}

void ALDSCampaignDirector::ForceDig(FName Key)
{
	for (TActorIterator<ALDSCampaignDigSpot> It(GetWorld()); It; ++It)
	{
		if (It->SpotKey == Key)
		{
			APlayerController* PC = GetWorld()->GetFirstPlayerController();
			SiteDone(Key, PC ? PC->GetPawn() : nullptr);
			return;
		}
	}
	UE_LOG(LogLDSCampaign, Warning, TEXT("no dig spot %s in the level (is L_Valley_Campaign attached?)"), *Key.ToString());
}

void ALDSCampaignDirector::SiteDone(FName K, APawn* Digger)
{
	if (Dug.Contains(K))
	{
		return;
	}
	Dug.Add(K);
	for (TActorIterator<ALDSCampaignDigSpot> It(GetWorld()); It; ++It)
	{
		if (It->SpotKey == K) { It->MarkDug(); }
	}
	UE_LOG(LogLDSCampaign, Log, TEXT("dug: %s"), *K.ToString());
	auto Say1 = [this](const FString& A, const FString& B, float S = 6.f)
	{
		Caption(A, B + (B.IsEmpty() ? TEXT("") : TEXT("   ")) + TEXT("Numbers  ") + GetNumbersText(), S);
	};
	auto PointsTo = [Digger](int32 N)
	{
		if (ALDSPlayerState* PS = Digger ? Digger->GetPlayerState<ALDSPlayerState>() : nullptr) { PS->AddPoints(N); }
	};

	if (K == "node")
	{
		Say1(TEXT("The baseline"), TEXT("From the middle oak, sight west-south-west past the acacia. That is the line. Now dig where the feet fall."));
	}
	else if (K == "chain")
	{
		PointsTo(50);
		Say1(TEXT("Iron, eight feet out"), TEXT("Hand-forged chain and a bar: a screen of iron to fool a rod. Nothing under it."));
	}
	else if (K == "ouro")
	{
		GrantNumber(27);
		Say1(TEXT("The serpent stone, four feet down"), TEXT("An Ouroboros round an egg, mouth and tail apart, both stained red. It marks the hinge, not the vault."), 7.f);
		for (int32 i = 0; i < 3; ++i) { SpawnExtra(ELDSEnemyType::Hound); }
	}
	else if (K == "cap")
	{
		GrantNumber(33);
		Say1(TEXT("Triangular capstones"), TEXT("Laid flat in rock-free dirt at thirty-three feet. Nothing beneath them."));
	}
	else if (K == "pocket")
	{
		GrantNumber(36);
		Say1(TEXT("The pocket at thirty-six feet"), TEXT("Clean, undisturbed clay. Euclid's square was a riddle, not a vault."));
	}
	else if (K == "wall")
	{
		GrantNumber(45);
		if (Digger)
		{
			// takeDamage(55): the bank comes down on whoever dug its steep side. (Clamped to leave one health; the browser's can kill.)
			ALDSPlayerState* PS = Digger->GetPlayerState<ALDSPlayerState>();
			if (PS && PS->GetAttributes() && PS->GetAbilitySystemComponent())
			{
				PS->GetAbilitySystemComponent()->SetNumericAttributeBase(ULDSAttributeSet::GetHealthAttribute(), FMath::Max(1.f, PS->GetAttributes()->GetHealth() - 55.f));
			}
			Say1(TEXT("The bank comes down"), TEXT("They meant you to dig its steep side. Under the stones: a ten-inch chisel, left as a reward for fools."), 7.f);
		}
		SpawnExtra(ELDSEnemyType::Brute);
	}
	else if (K == "cross")
	{
		Say1(TEXT("A stone cross and a metal triangle"), TEXT("Six feet south of the serpent stone, in loose ground. The plus sign means one thing: go straight down."), 7.f);
		if (Fin != 1)
		{
			At(7.8f, [this]() { Caption(TEXT("Not yet"), TEXT("Hold Bentley Branch to the last wave, then dig straight down under the cross."), 5.f); });
		}
	}
	else if (K == "gold")
	{
		Caption(TEXT("Oak and leather, five feet down"), TEXT("The Bentley Branch gold."), 4.f);
		At(EndingDelay, [this]() { ShowEndingCard(); });
	}
}

// ---- the ending -----------------------------------------------------------------------------------------------------------

void ALDSCampaignDirector::ShowEndingCard()
{
	if (Fin == 2 || EndingCard.IsValid())
	{
		return;
	}
	UWorld* W = GetWorld();
	if (!W || !W->GetGameViewport())
	{
		UE_LOG(LogLDSCampaign, Log, TEXT("ending card: no viewport; use LDSCampaign ending take|seal"));
		return;
	}
	EndingCard = SNew(SLDSEndingOverlay).Director(this);
	W->GetGameViewport()->AddViewportWidgetContent(EndingCard.ToSharedRef(), 60);
	if (APlayerController* PC = W->GetFirstPlayerController())
	{
		FInputModeGameAndUI Mode;
		Mode.SetWidgetToFocus(EndingCard);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
		PC->SetShowMouseCursor(true);
	}
	UE_LOG(LogLDSCampaign, Log, TEXT("ending card shown"));
}

void ALDSCampaignDirector::RemoveEndingCard()
{
	if (!EndingCard.IsValid())
	{
		return;
	}
	if (UWorld* W = GetWorld())
	{
		if (UGameViewportClient* VP = W->GetGameViewport()) { VP->RemoveViewportWidgetContent(EndingCard.ToSharedRef()); }
		if (APlayerController* PC = W->GetFirstPlayerController())
		{
			PC->SetInputMode(FInputModeGameOnly());
			PC->SetShowMouseCursor(false);
		}
	}
	EndingCard.Reset();
}

void ALDSCampaignDirector::ChooseEnding(ELDSCampaignEnding Choice)
{
	if (Fin == 2 || Choice == ELDSCampaignEnding::None)
	{
		return;
	}
	RemoveEndingCard();
	Fin = 2;
	Ending = Choice;
	const bool bTake = Choice == ELDSCampaignEnding::TookTheGold;
	Caption(bTake ? CampTakeTitle : CampSealTitle, bTake ? CampTakeSub : CampSealSub, 9.f);
	for (int32 i = 0; i < 3; ++i) { At(i * 0.25f, [this]() { Chime(); }); }
	UE_LOG(LogLDSCampaign, Log, TEXT("ENDING: %s"), bTake ? TEXT("took the gold") : TEXT("sealed the cache"));
	OnEnded.Broadcast(Choice);
}

FString ALDSCampaignDirector::Describe() const
{
	return FString::Printf(TEXT("campaign=%d wave=%d chapter=%d lull=%d running=%d alive=%d queued=%d fin=%d ending=%d numbers=[%s] dug=%d"),
		bCampaignOn, GetWave(), GetChapter(), IsLull(), IsRunning(), Alive.Num(), Queue.Num(), Fin, (int32)Ending, *GetNumbersText(), Dug.Num());
}

// ---- console --------------------------------------------------------------------------------------------------------------

static FAutoConsoleCommandWithWorldAndArgs GCampaignCmd(
	TEXT("LDSCampaign"),
	TEXT("LDSCampaign start | chapter N | wave N | ending take|seal | dig <node|chain|ouro|cap|pocket|wall|cross|gold> | kill | status"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World) { return; }
		ALDSCampaignDirector* D = nullptr;
		for (TActorIterator<ALDSCampaignDirector> It(World); It; ++It) { D = *It; break; }
		if (!D)
		{
			UE_LOG(LogLDSCampaign, Warning, TEXT("no campaign director in this game: open L_Valley?mode=campaign (the main menu's Campaign) to play it"));
			return;
		}
		const FString Cmd = Args.Num() > 0 ? Args[0].ToLower() : FString(TEXT("status"));
		const int32 N = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 0;
		if (Cmd == TEXT("start")) { D->StartCampaign(); }
		else if (Cmd == TEXT("chapter")) { D->JumpToWave(LDSCampaignData::Chapters()[FMath::Clamp(N, 1, 4) - 1].From); }
		else if (Cmd == TEXT("wave")) { D->JumpToWave(N); }
		else if (Cmd == TEXT("kill")) { D->KillAll(); }
		else if (Cmd == TEXT("dig") && Args.Num() > 1) { D->ForceDig(FName(*Args[1])); }
		else if (Cmd == TEXT("ending") && Args.Num() > 1)
		{
			const bool bTake = Args[1].StartsWith(TEXT("t"), ESearchCase::IgnoreCase);
			D->ChooseEnding(bTake ? ELDSCampaignEnding::TookTheGold : ELDSCampaignEnding::SealedIt);
		}
		UE_LOG(LogLDSCampaign, Log, TEXT("[LDSCampaign] %s"), *D->Describe());
	}));
