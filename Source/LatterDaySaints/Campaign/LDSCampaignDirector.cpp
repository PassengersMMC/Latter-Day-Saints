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
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "Styling/CoreStyle.h"
#include "UI/LDSHUDSubsystem.h"
#include "UObject/UnrealType.h"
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

	// The base ALDSWaveDirector keeps its state in private UPROPERTYs and has no hook for a wave override, so the campaign writes
	// them by reflection. When the lead adds the hooks (docs/campaign.md), this goes.
	template <class TProp, class TVal>
	void CampSetBase(UObject* O, const TCHAR* Name, TVal V)
	{
		if (TProp* P = FindFProperty<TProp>(O->GetClass(), Name))
		{
			P->SetPropertyValue_InContainer(O, V);
		}
		else
		{
			UE_LOG(LogLDSCampaign, Error, TEXT("ALDSWaveDirector::%s is gone: the campaign's reflection hook is broken"), Name);
		}
	}

	const TCHAR* CampTakeTitle = TEXT("You took the gold");
	const TCHAR* CampTakeSub = TEXT("The valley is richer, and the lodge will not forget who opened its wall.");
	const TCHAR* CampSealTitle = TEXT("You sealed the cache");
	const TCHAR* CampSealSub = TEXT("The markers are set back. The gold of Bentley Branch stays where the lodge put it.");

	FVector CampNearestTo(const TArray<FVector>& Pl, const FVector& P)
	{
		FVector Best = Pl[0];
		for (const FVector& V : Pl)
		{
			if (FVector::Dist2D(V, P) < FVector::Dist2D(Best, P)) { Best = V; }
		}
		return Best;
	}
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

void ALDSCampaignDirector::SetWaveState(int32 InWave, bool bInLull, double LullEnds)
{
	CampSetBase<FIntProperty>(this, TEXT("Wave"), InWave);
	CampSetBase<FBoolProperty>(this, TEXT("bLull"), bInLull);
	CampSetBase<FFloatProperty>(this, TEXT("LullEndsAt"), (float)LullEnds);
}

void ALDSCampaignDirector::SetRemainingState(int32 InRemaining)
{
	CampSetBase<FIntProperty>(this, TEXT("Remaining"), InRemaining);
}

void ALDSCampaignDirector::SetWipedState(bool bInWiped)
{
	CampSetBase<FBoolProperty>(this, TEXT("bWiped"), bInWiped);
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
	KillAllCampaign();
	StartMatch();   // the base class: players back to the start, wave 0, the first lull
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
		StartMatch();   // after the finale the base was stopped
	}
	Schedule.Reset();
	ActiveDig = FDig();
	RemoveEndingCard();
	Fin = 0;
	Ending = ELDSCampaignEnding::None;
	SetWipedState(false);
	KillAllCampaign();
	if (N > 5) { Nums.AddUnique(9); }
	if (N > 10) { Nums.AddUnique(15); }
	SetWaveState(N - 1, true, GetWorld()->GetTimeSeconds());
	UE_LOG(LogLDSCampaign, Log, TEXT("jump: wave %d (chapter %d) begins now"), N, LDSCampaignData::ChapterIndexFor(N) + 1);
}

// ---- tick -----------------------------------------------------------------------------------------------------------------

void ALDSCampaignDirector::Tick(float DeltaSeconds)
{
	if (!bCampaignOn)
	{
		Super::Tick(DeltaSeconds);   // adds the wave read-out; the base returns early while it is not running
		return;
	}
	if (!HasAuthority())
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
		else
		{
			++i;
		}
	}
	UpdatePlayers(Now);
	UpdateSpots();
	UpdateDig(Now);
	if (!IsRunning())
	{
		return;   // the finale: the waves are over
	}
	if (IsWiped())
	{
		if (Now > WipeRestartAt)
		{
			StartCampaign();
		}
		return;
	}
	if (IsLull())
	{
		if (GetLullLeft() <= 0.f)
		{
			BeginCampaignWave(GetWave() + 1);
		}
		return;
	}

	CAlive.RemoveAll([](const TObjectPtr<ALDSEnemy>& E) { return !IsValid(E) || E->IsDead(); });
	const int32 Cap = FMath::Min(MaxAlive, 5 + FMath::Min(7, GetWave()));
	if (Now > NextCullAt)
	{
		NextCullAt = Now + 1.0;
		CullStuckCampaign(Now);
	}
	if (CQueue.Num() > 0 && CAlive.Num() < Cap && Now > NextTrickleAt)
	{
		NextTrickleAt = Now + TrickleInterval;
		TrySpawnOne();
	}
	SetRemainingState(CQueue.Num() + CAlive.Num());
	UpdateBossBar();
	if (CQueue.Num() + CAlive.Num() == 0)
	{
		CampaignWaveCleared(GetWave());
	}
}

void ALDSCampaignDirector::UpdatePlayers(double Now)
{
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
	if (IsRunning())
	{
		if (!IsWiped())
		{
			SetWipedState(true);
			WipeRestartAt = Now + RestartDelay;
			for (ALDSEnemy* E : CAlive) { if (IsValid(E)) { E->SetActorTickEnabled(false); } }
		}
	}
	else
	{
		// The finale has no wipe: whoever falls at the hole gets up again after a few seconds.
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
}

// ---- waves ----------------------------------------------------------------------------------------------------------------

void ALDSCampaignDirector::BeginCampaignWave(int32 N)
{
	const double Now = GetWorld()->GetTimeSeconds();
	const FLDSChapterDef& C = LDSCampaignData::ChapterFor(N);
	const int32 ChapterIdx = LDSCampaignData::ChapterIndexFor(N);
	SetWaveState(N, false, Now);
	CQueue = LDSCampaignData::BuildWaveList(N);
	SetRemainingState(CQueue.Num());
	NextTrickleAt = Now + 1.0;
	PackUntil = 0.0;
	const bool bBossWave = N == C.To && C.bHasBoss;
	ULDSSound::PlayUI(this, bBossWave ? TEXT("bell_deep") : TEXT("wave"));
	UE_LOG(LogLDSCampaign, Log, TEXT("wave %d (%s) begins: %d to come"), N, *C.Name, CQueue.Num());

	const FString Stamp = FString::Printf(TEXT("Wave %s"), *LDSCampaignData::Roman(N));
	if (N == C.From)
	{
		ApplyChapterLighting(ChapterIdx, false);
		LastChapter = ChapterIdx;
		const float Wait = Say(C.Intro, 0.4f);
		const int32 Count = CQueue.Num();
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

void ALDSCampaignDirector::CampaignWaveCleared(int32 N)
{
	const double Now = GetWorld()->GetTimeSeconds();
	const FLDSChapterDef& C = LDSCampaignData::ChapterFor(N);
	UE_LOG(LogLDSCampaign, Log, TEXT("wave %d cleared"), N);
	SetRemainingState(0);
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

	// Anyone down comes back between waves.
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		ALDSPlayerState* PS = It->Get() ? It->Get()->GetPlayerState<ALDSPlayerState>() : nullptr;
		if (PS && PS->GetAttributes() && PS->GetAttributes()->IsDead())
		{
			PS->GetAttributes()->Revive();
			PS->RegenLastHealth = PS->GetAttributes()->GetHealth();
			It->Get()->ResetIgnoreMoveInput();
		}
	}

	if (N >= 20)
	{
		// The last wave is down. The waves are over; what is left is to find the cross and dig under it.
		Fin = 1;
		StopMatch();   // the base: no more wave read-out, no bell
		At(Wait + 0.5f, [this]()
		{
			const bool bCross = Dug.Contains(TEXT("cross"));
			Caption(bCross ? TEXT("Dig straight down under the cross") : TEXT("Find the cross"),
				bCross ? TEXT("Six feet south of the serpent stone.") : TEXT("Twenty-seven, thirty-six, forty-five, and then six feet south of the serpent stone."), 7.f);
		});
		return;
	}
	SetWaveState(N, true, Now + FMath::Max(Lull, Wait + 1.5f));
}

// ---- spawning (the base class's rules; its spawn code is private) ---------------------------------------------------------

bool ALDSCampaignDirector::TrySpawnOne()
{
	if (CQueue.Num() == 0)
	{
		return false;
	}
	const ELDSEnemyType Type = CQueue.Last();
	const double Now = GetWorld()->GetTimeSeconds();
	FVector Where;
	if (Type == ELDSEnemyType::Hound && Now < PackUntil)
	{
		const float A = FMath::FRand() * UE_TWO_PI;
		Where = PackSpot + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * FMath::FRandRange(80.f, 260.f);
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSCampPack), false);
		if (GetWorld()->LineTraceSingleByChannel(Hit, Where + FVector(0.f, 0.f, 400.f), Where - FVector(0.f, 0.f, 800.f), ECC_WorldStatic, Params)) { Where = Hit.ImpactPoint; }
	}
	else if (!FindSpawnPointCampaign(Where))
	{
		return false;
	}
	ALDSEnemy* E = LDSEnemies::Spawn(GetWorld(), Type, Where, FMath::FRand() * 360.f, GetWave());
	if (!E)
	{
		return false;
	}
	if (Type == ELDSEnemyType::Hound && Now >= PackUntil)
	{
		PackSpot = Where;
		PackUntil = Now + 12.0;
	}
	CQueue.Pop(EAllowShrinking::No);
	E->OnEnemyDied.AddUObject(this, &ALDSCampaignDirector::OnCampaignEnemyDied);
	CAlive.Add(E);
	if (Type == ELDSEnemyType::Captain || Type == ELDSEnemyType::Colonel)
	{
		Boss = E;
		UE_LOG(LogLDSCampaign, Log, TEXT("boss risen: %s at (%.0f, %.0f)"), *E->GetDisplayName().ToString(), Where.X, Where.Y);
	}
	return true;
}

ALDSEnemy* ALDSCampaignDirector::SpawnExtra(ELDSEnemyType Type)
{
	FVector Where;
	if (!FindSpawnPointCampaign(Where))
	{
		return nullptr;
	}
	ALDSEnemy* E = LDSEnemies::Spawn(GetWorld(), Type, Where, FMath::FRand() * 360.f, FMath::Max(1, GetWave()));
	if (E)
	{
		E->OnEnemyDied.AddUObject(this, &ALDSCampaignDirector::OnCampaignEnemyDied);
		CAlive.Add(E);
	}
	return E;
}

void ALDSCampaignDirector::OnCampaignEnemyDied(ALDSEnemy* Enemy)
{
	CAlive.Remove(Enemy);
	SetRemainingState(CQueue.Num() + CAlive.Num());
	if (Boss.Get() == Enemy)
	{
		Boss.Reset();
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) { ULDSHUDSubsystem::ClearBossBar(PC); }
		UE_LOG(LogLDSCampaign, Log, TEXT("boss down"));
	}
}

void ALDSCampaignDirector::KillAllCampaign()
{
	if (!HasAuthority())
	{
		return;
	}
	CQueue.Reset();
	for (ALDSEnemy* E : TArray<TObjectPtr<ALDSEnemy>>(CAlive))
	{
		if (IsValid(E))
		{
			if (E->GetAbilitySystemComponent())
			{
				E->GetAbilitySystemComponent()->SetNumericAttributeBase(ULDSAttributeSet::GetHealthAttribute(), 0.f);
			}
			OnCampaignEnemyDied(E);
			E->Destroy();
		}
	}
	CAlive.Reset();
	Boss.Reset();
}

void ALDSCampaignDirector::UpdateBossBar()
{
	ALDSEnemy* B = Boss.Get();
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !IsValid(B) || B->IsDead())
	{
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

void ALDSCampaignDirector::CullStuckCampaign(double Now)
{
	for (int32 i = CAlive.Num() - 1; i >= 0; --i)
	{
		ALDSEnemy* E = CAlive[i];
		if (!IsValid(E)) { continue; }
		const ELDSEnemyType T = E->GetEnemyType();
		if (T == ELDSEnemyType::Rig || T == ELDSEnemyType::Wisp || T == ELDSEnemyType::Bee || T == ELDSEnemyType::Captain || T == ELDSEnemyType::Colonel) { continue; }
		TPair<FVector, double>& Track = Tracks.FindOrAdd(E, TPair<FVector, double>(FVector::ZeroVector, 0.0));
		if (Track.Value == 0.0 || FVector::Dist(Track.Key, E->GetActorLocation()) > 150.f)
		{
			Track = TPair<FVector, double>(E->GetActorLocation(), Now);
			continue;
		}
		float Nearest = TNumericLimits<float>::Max();
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			if (const APawn* P = It->Get() ? It->Get()->GetPawn() : nullptr) { Nearest = FMath::Min(Nearest, FVector::Dist2D(P->GetActorLocation(), E->GetActorLocation())); }
		}
		if (Now - Track.Value > 8.0 && Nearest > 1800.f)
		{
			Tracks.Remove(E);
			CAlive.RemoveAt(i);
			E->Destroy();
			CQueue.Add(T);
		}
	}
	for (auto It = Tracks.CreateIterator(); It; ++It) { if (!It.Key().IsValid()) { It.RemoveCurrent(); } }
}

bool ALDSCampaignDirector::IsReachableCampaign(const FVector& From, const FVector& To) const
{
	if (UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		if (const UNavigationPath* Path = Nav->FindPathToLocationSynchronously(GetWorld(), From, To))
		{
			if (Path->IsValid() && !Path->IsPartial()) { return true; }
		}
	}
	const float Dist = FVector::Dist2D(From, To);
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dist / 150.f), 1, 60);
	const float LowLimit = FMath::Min(From.Z, To.Z) - 250.f;
	float PrevZ = From.Z;
	int32 Blocked = 0;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSCampReach), false);
	for (int32 i = 1; i <= Steps; ++i)
	{
		const FVector P = FMath::Lerp(From, To, float(i) / Steps);
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByChannel(Hit, FVector(P.X, P.Y, PrevZ + 300.f), FVector(P.X, P.Y, PrevZ - 1000.f), ECC_WorldStatic, Params)) { return false; }
		const float Step = Hit.ImpactPoint.Z - PrevZ;
		if (Step < -130.f || Hit.ImpactPoint.Z < LowLimit) { return false; }
		if (Step > 130.f) { if (++Blocked > 3) { return false; } continue; }
		Blocked = 0;
		PrevZ = Hit.ImpactPoint.Z;
	}
	return true;
}

bool ALDSCampaignDirector::FindTownSpotCampaign(const TArray<FVector>& Players, FVector& Out) const
{
	// The browser's TW_RISE, in town-local metres [x0, z0, x1, z1] (as ALDSWaveDirector::FindTownSpot).
	static const float Rise[][4] = {
		{ 34, 20, 47, 40 }, { 34, 20, 47, 40 }, { -64, -34, -48, 34 }, { 48, -34, 64, 34 }, { -60, -60, -12, -57 },
		{ 12, -60, 60, -57 }, { -48, 34, 12, 44 }, { -44, -40, -14, -22 }, { 22, -30, 44, -14 },
	};
	constexpr float Far = 4800.f, Near = 1300.f;
	for (int32 Try = 0; Try < 40; ++Try)
	{
		const float* Q = Rise[FMath::RandRange(0, UE_ARRAY_COUNT(Rise) - 1)];
		const float X = TownOrigin.X + FMath::Lerp(Q[0], Q[2], FMath::FRand()) * 100.f;
		const float Y = TownOrigin.Y + FMath::Lerp(Q[1], Q[3], FMath::FRand()) * 100.f;
		float Nearest = TNumericLimits<float>::Max();
		for (const FVector& P : Players) { Nearest = FMath::Min(Nearest, FVector::Dist2D(P, FVector(X, Y, 0.f))); }
		if ((Nearest > Far && Try < 30) || Nearest < Near) { continue; }
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSCampTown), false);
		if (!GetWorld()->LineTraceSingleByChannel(Hit, FVector(X, Y, Players[0].Z + 300.f), FVector(X, Y, Players[0].Z - 2500.f), ECC_WorldStatic, Params)
			|| Hit.ImpactNormal.Z < 0.7f || !IsReachableCampaign(Hit.ImpactPoint, CampNearestTo(Players, Hit.ImpactPoint))) { continue; }
		Out = Hit.ImpactPoint;
		return true;
	}
	return false;
}

bool ALDSCampaignDirector::FindSpawnPointCampaign(FVector& Out) const
{
	TArray<FVector> Players;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (const APawn* P = It->Get() ? It->Get()->GetPawn() : nullptr) { Players.Add(P->GetActorLocation()); }
	}
	if (Players.Num() == 0) { return false; }
	if (Players[0].X > TownMinX) { return FindTownSpotCampaign(Players, Out); }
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
		for (const FVector& Pl : Players) { bTooClose |= FVector::Dist2D(Pl, P) < 1100.f; }
		if (bTooClose) { continue; }
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSCampSpawn), false);
		if (!GetWorld()->LineTraceSingleByChannel(Hit, FVector(P.X, P.Y, Players[0].Z + 6000.f), FVector(P.X, P.Y, Players[0].Z - 8000.f), ECC_WorldStatic, Params)
			|| Hit.ImpactNormal.Z < 0.7f || !IsReachableCampaign(Hit.ImpactPoint, CampNearestTo(Players, Hit.ImpactPoint))) { continue; }
		Out = Hit.ImpactPoint;
		return true;
	}
	return false;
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
		bCampaignOn, GetWave(), GetChapter(), IsLull(), IsRunning(), CAlive.Num(), CQueue.Num(), Fin, (int32)Ending, *GetNumbersText(), Dug.Num());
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
			if (Args.Num() > 0 && Args[0] == TEXT("start"))
			{
				// Start from a game that was not opened with ?mode=campaign.
				FActorSpawnParameters P;
				P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				D = World->SpawnActor<ALDSCampaignDirector>(ALDSCampaignDirector::StaticClass(), FTransform::Identity, P);
			}
			if (!D) { UE_LOG(LogLDSCampaign, Warning, TEXT("no campaign director: open the map with ?mode=campaign, or LDSCampaign start")); return; }
		}
		const FString Cmd = Args.Num() > 0 ? Args[0].ToLower() : FString(TEXT("status"));
		const int32 N = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 0;
		if (Cmd == TEXT("start")) { D->StartCampaign(); }
		else if (Cmd == TEXT("chapter")) { D->JumpToWave(LDSCampaignData::Chapters()[FMath::Clamp(N, 1, 4) - 1].From); }
		else if (Cmd == TEXT("wave")) { D->JumpToWave(N); }
		else if (Cmd == TEXT("kill")) { D->KillAllCampaign(); }
		else if (Cmd == TEXT("dig") && Args.Num() > 1) { D->ForceDig(FName(*Args[1])); }
		else if (Cmd == TEXT("ending") && Args.Num() > 1)
		{
			const bool bTake = Args[1].StartsWith(TEXT("t"), ESearchCase::IgnoreCase);
			D->ChooseEnding(bTake ? ELDSCampaignEnding::TookTheGold : ELDSCampaignEnding::SealedIt);
		}
		UE_LOG(LogLDSCampaign, Log, TEXT("[LDSCampaign] %s"), *D->Describe());
	}));
