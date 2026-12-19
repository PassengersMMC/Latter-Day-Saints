#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "Containers/Ticker.h"
#include "LDSHUDSubsystem.generated.h"

class ALDSEnemy;
class ALDSPlayerState;
class ALDSWaveDirector;
class APlayerController;
class SLDSHUDWidget;
class ULDSWeaponComponent;
class UTexture2D;

/** Everything the HUD paints, updated once per frame by ULDSHUDSubsystem. Plain data so the Slate widget can read it freely. */
struct FLDSHUDModel
{
	struct FPop { FText Text; float Age = 0.f; float Life = 1.f; bool bKill = false; float Drift = 0.f; };
	struct FFeedRow { FText Who; FText Verb; FText Whom; float Age = 0.f; bool bMine = false; TWeakObjectPtr<AActor> Victim; };
	struct FDirHit { TWeakObjectPtr<AActor> Source; FVector Pos = FVector::ZeroVector; float Age = 0.f; float Strength = 1.f; };

	// Crosshair
	float Gap = 8.f;               // px from the centre to the inner end of each tick (1080p units)
	bool bShowCrosshair = true;
	bool bMeleeDot = false;
	// Hit markers
	float HitAge = 99.f;
	bool bHitKill = false;
	bool bHitHead = false;
	// Health
	float Health = 100.f, MaxHealth = 100.f, HealthGhost = 100.f;
	bool bDead = false;
	float HurtVignette = 0.f;       // 0..1
	float LowPulse = 0.f;
	// Points
	int32 Points = 0;
	int32 PointsShown = 0;
	float PointsBump = 0.f;
	TArray<FPop> Pops;
	// Weapon
	FText WeaponName;
	int32 Ammo = 0, Magazine = 0;
	bool bMelee = false, bReloading = false, bHasWeapon = false;
	float ReloadLen = 0.f, ReloadAge = 0.f;
	bool bAiming = false;
	// Rounds
	bool bWaves = false;
	int32 Wave = 0, Remaining = 0, Slain = 0;
	bool bLull = false, bWiped = false;
	float LullLeft = 0.f;
	// Centre text
	FText CapTitle, CapSub;
	float CapAge = 99.f, CapLife = 4.f;
	bool bCapStamp = false;
	FText Prompt;
	float PromptFade = 0.f;
	FText BossName;
	float BossFrac = 0.f, BossShown = 0.f, BossFade = 0.f;
	bool bBoss = false;
	TArray<FFeedRow> Feed;
	TArray<FDirHit> Hurt;
	// Walk modes: the combat plates are hidden, and an optional counter ("n / 33°") takes the top right
	bool bCombatHidden = false;
	FText Counter;
	// Camera, for the damage indicators
	float CameraYaw = 0.f;
};

/**
 * The player's HUD: one full-screen Slate widget per local player, in game worlds only.
 * Adds itself, needs nothing from the pawn, player controller or game mode. Reads the weapon component,
 * player state, wave director and enemies through their public API.
 *
 * Other systems talk to it through the static functions below (all safe to call with a null controller).
 */
UCLASS()
class LATTERDAYSAINTS_API ULDSHUDSubsystem : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	static ULDSHUDSubsystem* Get(const APlayerController* PC);

	/** The interaction prompt ("[F] Open the door  400"). Empty text clears it. */
	UFUNCTION(BlueprintCallable, Category = "HUD")
	static void SetPrompt(APlayerController* PC, FText Text);

	/** The boss bar at the top of the screen. Fraction 0..1. */
	UFUNCTION(BlueprintCallable, Category = "HUD")
	static void SetBossBar(APlayerController* PC, FText Name, float Fraction);
	UFUNCTION(BlueprintCallable, Category = "HUD")
	static void ClearBossBar(APlayerController* PC);

	/** The browser's caption: a title and an italic line under it. bStamp makes it the big ruled "Wave n" style. */
	UFUNCTION(BlueprintCallable, Category = "HUD")
	static void ShowCaption(APlayerController* PC, FText Title, FText Sub, float Seconds = 4.f, bool bStamp = false);

	/** A line in the kill feed's style (events: "The bell tolls."). */
	UFUNCTION(BlueprintCallable, Category = "HUD")
	static void AddFeedLine(APlayerController* PC, FText Text);

	/** Hides (false) or shows the combat HUD: points, ammo, health, wave plate, crosshair, hit markers, kill feed. For the scenic walks and Explore. */
	UFUNCTION(BlueprintCallable, Category = "HUD")
	static void SetCombatHudVisible(APlayerController* PC, bool bVisible);

	/** A small counter at the top right ("7 / 33\u00B0"), shown even while the combat HUD is hidden. Empty text clears it. */
	UFUNCTION(BlueprintCallable, Category = "HUD")
	static void SetCounter(APlayerController* PC, FText Text);

	/** A floating "+N" under the points counter. */
	UFUNCTION(BlueprintCallable, Category = "HUD")
	static void PopPoints(APlayerController* PC, int32 Amount);

	const FLDSHUDModel& GetModel() const { return Model; }
	UTexture2D* GetVignetteTexture() const { return VignetteTexture; }

private:
	bool Tick(float DeltaTime);
	void EnsureWidget(UWorld* World, APlayerController* PC);
	void RemoveWidget();
	void BindPawn(APawn* Pawn);
	void BindPlayerState(ALDSPlayerState* PS);
	void PollEnemies();
	void UpdateModel(float Dt, APlayerController* PC);
	void SetCaption(const FText& Title, const FText& Sub, float Seconds, bool bStamp);
	void AddPop(const FText& Text, bool bKill);
	void AddDirection(AActor* Source, float Strength);
	AActor* GuessAttacker(const APawn* Pawn) const;

	UFUNCTION() void HandleWeaponHit(AActor* Target, float Damage, FGameplayTag Zone, bool bKilled, FVector Location);
	UFUNCTION() void HandleWeaponFired(FName Key, bool bEmptied);
	UFUNCTION() void HandleReloadStarted(bool bEmpty, float Duration);
	UFUNCTION() void HandlePoints(int32 NewPoints, int32 Delta);
	void HandleEnemyDied(ALDSEnemy* Enemy);

	FLDSHUDModel Model;
	FTSTicker::FDelegateHandle TickHandle;
	TSharedPtr<SLDSHUDWidget> Widget;
	TWeakObjectPtr<UWorld> WidgetWorld;

	UPROPERTY(Transient) TObjectPtr<UTexture2D> VignetteTexture;
	UPROPERTY(Transient) TObjectPtr<ULDSWeaponComponent> BoundWeapon;
	UPROPERTY(Transient) TObjectPtr<ALDSPlayerState> BoundState;
	UPROPERTY(Transient) TObjectPtr<ALDSWaveDirector> Director;

	TSet<TWeakObjectPtr<ALDSEnemy>> BoundEnemies;
	TWeakObjectPtr<AActor> LastKilled;
	float EnemyPollIn = 0.f;
	float DirectorPollIn = 0.f;
	float FireKick = 0.f;
	float PrevHealth = -1.f;
	int32 PrevWave = -1;
	bool bPrevWiped = false;
	bool bPrevDead = false;
	float LegacyHideIn = 0.f;
};
