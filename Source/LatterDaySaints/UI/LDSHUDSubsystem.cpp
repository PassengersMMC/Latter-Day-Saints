#include "UI/LDSHUDSubsystem.h"
#include "Abilities/LDSGameplayTags.h"

#include "UI/LDSHUDWidget.h"
#include "Abilities/LDSAttributeSet.h"
#include "Audio/LDSSound.h"
#include "Enemies/LDSEnemy.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Game/LDSPlayerState.h"
#include "Game/LDSWaveDirector.h"
#include "HAL/IConsoleManager.h"
#include "Weapons/LDSWeaponComponent.h"
#include "Widgets/SWindow.h"

#define LOCTEXT_NAMESPACE "LDSHUD"

static TAutoConsoleVariable<int32> CVarHideLegacy(TEXT("lds.HUD.HideLegacyOverlay"), 1,
	TEXT("Collapse the temporary SLDSWaveOverlay read-out so only this HUD shows."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarHUD(TEXT("lds.HUD"), 1, TEXT("Show the LDS HUD."), ECVF_Default);

namespace
{
	constexpr int32 ViewportZ = 4;

	void HideLegacy(const TSharedRef<SWidget>& W, bool& bFound)
	{
		if (W->GetTypeAsString().Contains(TEXT("SLDSWaveOverlay")))
		{
			W->SetVisibility(EVisibility::Collapsed);
			bFound = true;
			return;
		}
		FChildren* Kids = W->GetChildren();
		for (int32 I = 0; Kids && I < Kids->Num(); ++I)
		{
			HideLegacy(Kids->GetChildAt(I), bFound);
		}
	}

	FText EnemyName(const AActor* Enemy)
	{
		return LOCTEXT("Zouave", "Zouave");
	}
}

void ULDSHUDSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// A soft radial falloff, white with alpha: tinted red for the damage vignette.
	constexpr int32 N = 128;
	VignetteTexture = UTexture2D::CreateTransient(N, N, PF_B8G8R8A8);
	VignetteTexture->Filter = TF_Bilinear;
	VignetteTexture->AddressX = VignetteTexture->AddressY = TA_Clamp;
	VignetteTexture->SRGB = false;
	FTexture2DMipMap& Mip = VignetteTexture->GetPlatformData()->Mips[0];
	uint8* Data = static_cast<uint8*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
	for (int32 Y = 0; Y < N; ++Y)
	{
		for (int32 X = 0; X < N; ++X)
		{
			const float Dx = (X + 0.5f) / N * 2.f - 1.f, Dy = (Y + 0.5f) / N * 2.f - 1.f;
			const float R = FMath::Sqrt(Dx * Dx + Dy * Dy);
			const float T = FMath::Clamp((R - 0.45f) / 0.75f, 0.f, 1.f);
			const float A = T * T * (3.f - 2.f * T);
			uint8* Px = Data + (Y * N + X) * 4;
			Px[0] = Px[1] = Px[2] = 255;
			Px[3] = static_cast<uint8>(FMath::RoundToInt(255.f * A));
		}
	}
	Mip.BulkData.Unlock();
	VignetteTexture->UpdateResource();

	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ULDSHUDSubsystem::Tick));
}

void ULDSHUDSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	RemoveWidget();
	Super::Deinitialize();
}

ULDSHUDSubsystem* ULDSHUDSubsystem::Get(const APlayerController* PC)
{
	const ULocalPlayer* LP = PC ? PC->GetLocalPlayer() : nullptr;
	return LP ? LP->GetSubsystem<ULDSHUDSubsystem>() : nullptr;
}

void ULDSHUDSubsystem::SetPrompt(APlayerController* PC, FText Text)
{
	if (ULDSHUDSubsystem* S = Get(PC)) { S->Model.Prompt = Text; }
}

void ULDSHUDSubsystem::SetBossBar(APlayerController* PC, FText Name, float Fraction)
{
	if (ULDSHUDSubsystem* S = Get(PC))
	{
		if (!S->Model.bBoss) { S->Model.BossShown = Fraction; }
		S->Model.bBoss = true;
		S->Model.BossName = Name;
		S->Model.BossFrac = FMath::Clamp(Fraction, 0.f, 1.f);
	}
}

void ULDSHUDSubsystem::ClearBossBar(APlayerController* PC)
{
	if (ULDSHUDSubsystem* S = Get(PC)) { S->Model.bBoss = false; }
}

void ULDSHUDSubsystem::ShowCaption(APlayerController* PC, FText Title, FText Sub, float Seconds, bool bStamp)
{
	if (ULDSHUDSubsystem* S = Get(PC)) { S->SetCaption(Title, Sub, Seconds, bStamp); }
}

void ULDSHUDSubsystem::AddFeedLine(APlayerController* PC, FText Text)
{
	if (ULDSHUDSubsystem* S = Get(PC))
	{
		FLDSHUDModel::FFeedRow Row;
		Row.Whom = Text;
		S->Model.Feed.Add(Row);
		if (S->Model.Feed.Num() > 5) { S->Model.Feed.RemoveAt(0); }
	}
}

void ULDSHUDSubsystem::SetCombatHudVisible(APlayerController* PC, bool bVisible)
{
	if (ULDSHUDSubsystem* S = Get(PC)) { S->Model.bCombatHidden = !bVisible; }
}

void ULDSHUDSubsystem::SetCounter(APlayerController* PC, FText Text)
{
	if (ULDSHUDSubsystem* S = Get(PC)) { S->Model.Counter = Text; }
}

void ULDSHUDSubsystem::PopPoints(APlayerController* PC, int32 Amount)
{
	if (ULDSHUDSubsystem* S = Get(PC))
	{
		S->AddPop(FText::FromString(FString::Printf(TEXT("%+d"), Amount)), Amount >= 50);
	}
}

void ULDSHUDSubsystem::SetCaption(const FText& Title, const FText& Sub, float Seconds, bool bStamp)
{
	Model.CapTitle = Title;
	Model.CapSub = Sub;
	Model.CapAge = 0.f;
	Model.CapLife = Seconds;
	Model.bCapStamp = bStamp;
}

void ULDSHUDSubsystem::AddPop(const FText& Text, bool bKill)
{
	FLDSHUDModel::FPop Pop;
	Pop.Text = Text;
	Pop.Life = bKill ? 1.3f : 0.9f;
	Pop.bKill = bKill;
	// Stagger kills to the left of hits so they don't overprint.
	Pop.Drift = bKill ? 0.f : 90.f + FMath::FRand() * 24.f;
	Model.Pops.Add(Pop);
	if (Model.Pops.Num() > 8) { Model.Pops.RemoveAt(0); }
}

void ULDSHUDSubsystem::RemoveWidget()
{
	if (Widget.IsValid())
	{
		// The viewport outlives the world: after level travel the old world is gone, but the widget is still on screen.
		UGameViewportClient* VC = GetLocalPlayer() ? GetLocalPlayer()->ViewportClient.Get() : nullptr;
		if (!VC)
		{
			UWorld* World = WidgetWorld.Get();
			VC = World ? World->GetGameViewport() : (GEngine ? GEngine->GameViewport.Get() : nullptr);
		}
		if (VC)
		{
			VC->RemoveViewportWidgetContent(Widget.ToSharedRef());
		}
		Widget.Reset();
	}
	WidgetWorld.Reset();
}

void ULDSHUDSubsystem::EnsureWidget(UWorld* World, APlayerController* PC)
{
	if (Widget.IsValid() && WidgetWorld.Get() == World)
	{
		return;
	}
	RemoveWidget();
	UGameViewportClient* VC = World->GetGameViewport();
	if (!VC || !FSlateApplication::IsInitialized())
	{
		return;
	}
	Widget = SNew(SLDSHUDWidget).Owner(this);
	VC->AddViewportWidgetContent(Widget.ToSharedRef(), ViewportZ);
	WidgetWorld = World;
	LegacyHideIn = 0.f;
	Model = FLDSHUDModel();
	BoundEnemies.Reset();
	PrevWave = -1;
	PrevHealth = -1.f;
}

void ULDSHUDSubsystem::BindPawn(APawn* Pawn)
{
	ULDSWeaponComponent* Comp = Pawn ? Pawn->FindComponentByClass<ULDSWeaponComponent>() : nullptr;
	if (Comp == BoundWeapon)
	{
		return;
	}
	if (BoundWeapon)
	{
		BoundWeapon->OnHitDetailed.RemoveDynamic(this, &ULDSHUDSubsystem::HandleWeaponHit);
		BoundWeapon->OnFired.RemoveDynamic(this, &ULDSHUDSubsystem::HandleWeaponFired);
		BoundWeapon->OnReloadStarted.RemoveDynamic(this, &ULDSHUDSubsystem::HandleReloadStarted);
	}
	BoundWeapon = Comp;
	if (Comp)
	{
		Comp->OnHitDetailed.AddDynamic(this, &ULDSHUDSubsystem::HandleWeaponHit);
		Comp->OnFired.AddDynamic(this, &ULDSHUDSubsystem::HandleWeaponFired);
		Comp->OnReloadStarted.AddDynamic(this, &ULDSHUDSubsystem::HandleReloadStarted);
	}
}

void ULDSHUDSubsystem::BindPlayerState(ALDSPlayerState* PS)
{
	if (PS == BoundState)
	{
		return;
	}
	if (BoundState)
	{
		BoundState->OnPointsChanged.RemoveDynamic(this, &ULDSHUDSubsystem::HandlePoints);
	}
	BoundState = PS;
	if (PS)
	{
		PS->OnPointsChanged.AddDynamic(this, &ULDSHUDSubsystem::HandlePoints);
		Model.Points = Model.PointsShown = PS->GetPoints();
	}
}

void ULDSHUDSubsystem::PollEnemies()
{
	UWorld* World = GetWorld();
	if (!World) return;
	for (TActorIterator<ALDSEnemy> It(World); It; ++It)
	{
		ALDSEnemy* E = *It;
		if (!BoundEnemies.Contains(E))
		{
			BoundEnemies.Add(E);
			if (!E->IsDead())
			{
				E->OnEnemyDied.AddUObject(this, &ULDSHUDSubsystem::HandleEnemyDied);
			}
		}
	}
	for (auto It = BoundEnemies.CreateIterator(); It; ++It)
	{
		if (!It->IsValid()) It.RemoveCurrent();
	}
}

void ULDSHUDSubsystem::HandleEnemyDied(ALDSEnemy* Enemy)
{
	FLDSHUDModel::FFeedRow Row;
	Row.Victim = Enemy;
	Row.Who = FText::GetEmpty();
	Row.Verb = LOCTEXT("Fell", "has fallen:");
	Row.Whom = EnemyName(Enemy);
	// The weapon's OnHit follows straight after and claims the kill if it was ours.
	Model.Feed.Add(Row);
	if (Model.Feed.Num() > 5) { Model.Feed.RemoveAt(0); }
}

void ULDSHUDSubsystem::HandleWeaponHit(AActor* Target, float Damage, FGameplayTag Zone, bool bKilled, FVector Location)
{
	const bool bKill = bKilled && LastKilled.Get() != Target;
	bool bHead = false;
	if (BoundWeapon)
	{
		const FLDSWeaponRow& Row = BoundWeapon->GetCurrentRow();
		bHead = !Row.IsMelee() && (Zone == LDSTags::HitZone_Head || Zone == LDSTags::HitZone_WeakPoint);
	}
	const bool bSameVolley = Model.bHitKill && Model.HitAge < 0.05f;
	Model.HitAge = 0.f;
	Model.bHitKill = bKill || bSameVolley;
	Model.bHitHead = bHead;
	ULDSSound::PlayUI(GetWorld(), bKill ? FName(TEXT("kill")) : (bHead ? FName(TEXT("headshot")) : FName(TEXT("hit"))));
	if (bKill)
	{
		LastKilled = Target;
		Model.Slain++;
		for (FLDSHUDModel::FFeedRow& Row : Model.Feed)
		{
			if (Row.Victim.Get() == Target)
			{
				Row.bMine = true;
				Row.Who = LOCTEXT("You", "You");
				Row.Verb = bHead ? LOCTEXT("Headshot", "put a ball through") : LOCTEXT("Felled", "felled");
				break;
			}
		}
	}
}

void ULDSHUDSubsystem::HandleWeaponFired(FName Key, bool bEmptied)
{
	FireKick = FMath::Min(FireKick + 0.9f, 2.2f);
}

void ULDSHUDSubsystem::HandleReloadStarted(bool bEmpty, float Duration)
{
	Model.ReloadLen = Duration;
	Model.ReloadAge = 0.f;
}

void ULDSHUDSubsystem::HandlePoints(int32 NewPoints, int32 Delta)
{
	Model.Points = NewPoints;
	if (Delta > 0)
	{
		AddPop(FText::FromString(FString::Printf(TEXT("+%d"), Delta)), Delta >= 50);
		Model.PointsBump = 1.f;
	}
	else if (Delta < 0)
	{
		AddPop(FText::FromString(FString::Printf(TEXT("%d"), Delta)), false);
	}
}

AActor* ULDSHUDSubsystem::GuessAttacker(const APawn* Pawn) const
{
	// The damage effect carries no instigator to the HUD yet, so the likeliest culprit is the nearest living enemy.
	AActor* Best = nullptr;
	float BestD = FMath::Square(6000.f);
	for (const TWeakObjectPtr<ALDSEnemy>& W : BoundEnemies)
	{
		ALDSEnemy* E = W.Get();
		if (!E || E->IsDead()) continue;
		const float D = FVector::DistSquared(E->GetActorLocation(), Pawn->GetActorLocation());
		if (D < BestD) { BestD = D; Best = E; }
	}
	return Best;
}

void ULDSHUDSubsystem::AddDirection(AActor* Source, float Strength)
{
	if (!Source) return;
	for (FLDSHUDModel::FDirHit& H : Model.Hurt)
	{
		if (H.Source.Get() == Source) { H.Age = 0.f; H.Strength = FMath::Max(H.Strength, Strength); return; }
	}
	FLDSHUDModel::FDirHit H;
	H.Source = Source;
	H.Strength = Strength;
	Model.Hurt.Add(H);
	if (Model.Hurt.Num() > 4) { Model.Hurt.RemoveAt(0); }
}

bool ULDSHUDSubsystem::Tick(float Dt)
{
	ULocalPlayer* LP = GetLocalPlayer();
	UWorld* World = LP ? LP->GetWorld() : nullptr;
	APlayerController* PC = LP && World ? LP->GetPlayerController(World) : nullptr;
	if (!World || !PC || !(World->IsGameWorld()) || World->GetNetMode() == NM_DedicatedServer || CVarHUD.GetValueOnGameThread() == 0)
	{
		if (Widget.IsValid()) { RemoveWidget(); }
		return true;
	}
	Dt = FMath::Min(Dt, 0.1f);
	EnsureWidget(World, PC);
	UpdateModel(Dt, PC);
	return true;
}

void ULDSHUDSubsystem::UpdateModel(float Dt, APlayerController* PC)
{
	UWorld* World = PC->GetWorld();
	APawn* Pawn = PC->GetPawn();
	FLDSHUDModel& M = Model;

	BindPawn(Pawn);
	BindPlayerState(PC->GetPlayerState<ALDSPlayerState>());

	// Slow polls: the wave director and enemy list.
	EnemyPollIn -= Dt;
	if (EnemyPollIn <= 0.f) { EnemyPollIn = 0.25f; PollEnemies(); }
	DirectorPollIn -= Dt;
	if (!Director && DirectorPollIn <= 0.f)
	{
		DirectorPollIn = 0.5f;
		for (TActorIterator<ALDSWaveDirector> It(World); It; ++It) { Director = *It; break; }
	}
	if (CVarHideLegacy.GetValueOnGameThread() != 0 && Widget.IsValid())
	{
		LegacyHideIn -= Dt;
		if (LegacyHideIn <= 0.f)
		{
			LegacyHideIn = 1.f;
			if (UGameViewportClient* VC = World->GetGameViewport())
			{
				if (TSharedPtr<SWindow> Win = VC->GetWindow())
				{
					bool bFound = false;
					HideLegacy(Win.ToSharedRef(), bFound);
				}
			}
		}
	}

	// Camera yaw, for the damage indicators.
	FVector CamLoc; FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);
	M.CameraYaw = CamRot.Yaw;

	// ---- Weapon and crosshair
	M.bHasWeapon = BoundWeapon != nullptr;
	if (BoundWeapon)
	{
		const FLDSWeaponRow& Row = BoundWeapon->GetCurrentRow();
		const FLDSCarriedWeapon Carried = BoundWeapon->GetCurrentWeapon();
		M.WeaponName = Row.DisplayName;
		M.Ammo = Carried.Ammo;
		M.Magazine = Row.Magazine;
		M.bMelee = Row.IsMelee();
		M.bAiming = BoundWeapon->IsAiming();
		const bool bWasReloading = M.bReloading;
		M.bReloading = BoundWeapon->IsReloading();
		if (M.bReloading) { M.ReloadAge += Dt; } else { M.ReloadAge = 0.f; }
		(void)bWasReloading;

		const float Speed = Pawn ? Pawn->GetVelocity().Size2D() : 0.f;
		const float Move = FMath::Clamp(Speed / 500.f, 0.f, 1.f);
		float Fov = 90.f;
		if (PC->PlayerCameraManager) { Fov = PC->PlayerCameraManager->GetFOVAngle(); }
		// Spread is a tangent on the unit aim vector, so on screen it is Spread * the focal length (540 px at 90 degrees, 1080p).
		const float Focal = 540.f / FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Fov, 20.f, 120.f) * 0.5f));
		const float SpreadPx = Row.Spread * Focal * (1.f + Move * 1.2f);
		const float Target = 5.f + FMath::Min(SpreadPx, 60.f) + FireKick * 4.f;
		M.Gap = FMath::FInterpTo(M.Gap, Target, Dt, 14.f);
		FireKick = FMath::Max(0.f, FireKick - Dt * 5.f);
		M.bMeleeDot = M.bMelee;
		M.bShowCrosshair = !M.bAiming && !Row.ScopedByDefault && !(Row.Kind == TEXT("rocket") && false);
	}
	else
	{
		M.bShowCrosshair = false;
	}

	// ---- Markers and timers
	M.HitAge += Dt;
	if (M.HitAge > 1.f) { M.bHitKill = false; }
	M.PointsBump = FMath::Max(0.f, M.PointsBump - Dt * 3.f);

	if (BoundState)
	{
		M.Points = BoundState->GetPoints();
		// Count the number up rather than snapping.
		const int32 Diff = M.Points - M.PointsShown;
		if (Diff != 0)
		{
			const int32 Step = FMath::Max(1, FMath::CeilToInt(FMath::Abs(Diff) * Dt * 9.f));
			M.PointsShown += FMath::Sign(Diff) * FMath::Min(Step, FMath::Abs(Diff));
		}
	}
	for (int32 I = M.Pops.Num() - 1; I >= 0; --I)
	{
		M.Pops[I].Age += Dt;
		if (M.Pops[I].Age > M.Pops[I].Life) M.Pops.RemoveAt(I);
	}
	for (int32 I = M.Feed.Num() - 1; I >= 0; --I)
	{
		M.Feed[I].Age += Dt;
		if (M.Feed[I].Age > 6.3f) M.Feed.RemoveAt(I);
	}
	M.CapAge += Dt;

	// ---- Health
	if (const ULDSAttributeSet* Attr = BoundState ? BoundState->GetAttributes() : nullptr)
	{
		M.Health = Attr->GetHealth();
		M.MaxHealth = FMath::Max(1.f, Attr->GetMaxHealth());
		M.bDead = Attr->IsDead();
		if (PrevHealth < 0.f) { PrevHealth = M.Health; M.HealthGhost = M.Health; }
		if (M.Health < PrevHealth - 0.01f)
		{
			const float Lost = PrevHealth - M.Health;
			M.HurtVignette = FMath::Clamp(M.HurtVignette + 0.35f + Lost / M.MaxHealth * 2.f, 0.f, 1.f);
			if (Pawn)
			{
				AddDirection(GuessAttacker(Pawn), FMath::Clamp(0.55f + Lost / 20.f, 0.55f, 1.f));
			}
		}
		else if (M.Health > PrevHealth)
		{
			M.HealthGhost = FMath::Max(M.HealthGhost, M.Health);
		}
		PrevHealth = M.Health;
		// The pale "chip" behind the bar lags the real value.
		if (M.HealthGhost > M.Health) { M.HealthGhost = FMath::Max(M.Health, M.HealthGhost - M.MaxHealth * 0.35f * Dt - (M.HealthGhost - M.Health) * Dt * 1.5f); }
		else { M.HealthGhost = M.Health; }
		M.LowPulse = M.Health / M.MaxHealth < 0.3f && !M.bDead
			? (0.5f + 0.5f * FMath::Sin(World->GetTimeSeconds() * 5.f)) * (1.f - M.Health / M.MaxHealth / 0.3f) : 0.f;
	}
	M.HurtVignette = FMath::Max(0.f, M.HurtVignette - Dt * 0.9f);

	// Bearing of each attacker relative to where the camera looks, in degrees.
	for (int32 I = M.Hurt.Num() - 1; I >= 0; --I)
	{
		FLDSHUDModel::FDirHit& H = M.Hurt[I];
		H.Age += Dt;
		const AActor* Src = H.Source.Get();
		if (!Src || H.Age > 2.4f) { M.Hurt.RemoveAt(I); continue; }
		const FVector D = Src->GetActorLocation() - (Pawn ? Pawn->GetActorLocation() : CamLoc);
		H.Pos.X = FRotator::NormalizeAxis(FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)) - M.CameraYaw);
	}

	// ---- Rounds
	M.bWaves = Director && Director->IsRunning();
	if (Director)
	{
		M.Wave = Director->GetWave();
		M.Remaining = Director->GetRemaining();
		M.bLull = Director->IsLull();
		M.LullLeft = Director->GetLullLeft();
		M.bWiped = Director->IsWiped();
		if (Director->IsRunning())
		{
			if (M.Wave != PrevWave && M.Wave > 0 && !M.bLull)
			{
				const bool bBig = M.Wave % 5 == 0;
				SetCaption(FText::Format(LOCTEXT("WaveN", "Wave {0}"), FText::AsNumber(M.Wave)),
					bBig ? LOCTEXT("Ruffians", "The ruffians are coming")
					     : FText::Format(LOCTEXT("NMonsters", "{0} monsters"), FText::AsNumber(M.Remaining)), 3.5f, true);
			}
			if (M.bWiped && !bPrevWiped)
			{
				SetCaption(FText::Format(LOCTEXT("Fell", "You fell on wave {0}"), FText::AsNumber(M.Wave)),
					LOCTEXT("Again", "The dead will rise again"), 6.f, false);
			}
			if (M.Wave < PrevWave) { M.Slain = 0; }
		}
		PrevWave = Director->IsRunning() ? M.Wave : -1;
		bPrevWiped = M.bWiped;
	}

	// ---- Prompt and boss fades
	const bool bPrompt = !M.Prompt.IsEmpty();
	M.PromptFade = FMath::FInterpConstantTo(M.PromptFade, bPrompt ? 1.f : 0.f, Dt, 7.f);
	M.BossFade = FMath::FInterpConstantTo(M.BossFade, M.bBoss ? 1.f : 0.f, Dt, 3.f);
	if (M.BossShown > M.BossFrac) { M.BossShown = FMath::Max(M.BossFrac, M.BossShown - Dt * 0.25f - (M.BossShown - M.BossFrac) * Dt); }
	else { M.BossShown = M.BossFrac; }
}

#undef LOCTEXT_NAMESPACE
