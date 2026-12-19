#pragma once

#include "CoreMinimal.h"
#include "Campaign/LDSCampaignData.h"
#include "Game/LDSWaveDirector.h"
#include "LDSCampaignDirector.generated.h"

class ALDSCampaignDigSpot;
class ALDSEnemy;
class SLDSEndingOverlay;

UENUM(BlueprintType)
enum class ELDSCampaignEnding : uint8
{
	None,
	TookTheGold,
	SealedIt,
};

DECLARE_MULTICAST_DELEGATE_OneParam(FLDSCampaignEnded, ELDSCampaignEnding /*Choice*/);

/**
 * "The gold of Bentley Branch": the campaign, after the browser's STORY (main.js ~7496-7565) and SITE (~7341-7445).
 * Four chapters and twenty waves (bosses at 5 and 20), captions, two clues won in the town, the Euclid's-47th dig at Bentley Branch,
 * and the ending choice.
 *
 * It is an ALDSWaveDirector (so the wave read-out, the muster bell, the atmosphere hook and the game mode's GetWaveDirector() all keep
 * working) that runs its own wave loop: the base class has no hooks for a wave override, so the base's Tick is not called while a
 * campaign runs and its replicated state (Wave, Remaining, lull) is written by reflection. See docs/campaign.md "Hooks wanted".
 *
 * Started by ALDSGameMode::StartPlay for ?mode=campaign, or by the console: LDSCampaign start | chapter N | wave N | ending take|seal
 * | dig <spot> | kill | status.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSCampaignDirector : public ALDSWaveDirector
{
	GENERATED_BODY()

public:
	ALDSCampaignDirector();

	virtual void Tick(float DeltaSeconds) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	/** The URL option a menu appends to the valley's URL to start the campaign: OpenLevel("L_Valley", true, "mode=campaign"). */
	static FString MapOptions() { return TEXT("mode=campaign"); }

	/** Server. A fresh campaign: wave 0, the first lull (100 s, or ring the muster bell), chapter one. */
	void StartCampaign();
	/** Server, testing. Jumps so that wave N (1-20) begins in a moment, with the clues of the waves before it. */
	void JumpToWave(int32 WaveNumber);
	/** Server, testing. Kills every campaign enemy (LDSWaves kill only reaches the survival director's list). */
	void KillAllCampaign();
	/** Server. Completes a dig at once, whatever the rules say (testing). */
	void ForceDig(FName SpotKey);
	/** The dig at a spot, begun by F. */
	bool BeginDig(ALDSCampaignDigSpot* Spot, APawn* User);
	/** The ending choice, from the overlay's buttons or the console. */
	void ChooseEnding(ELDSCampaignEnding Choice);
	FString Describe() const;

	UFUNCTION(BlueprintPure, Category = "Campaign") int32 GetChapter() const;   // 1-4
	UFUNCTION(BlueprintPure, Category = "Campaign") bool IsCampaignOn() const { return bCampaignOn; }
	UFUNCTION(BlueprintPure, Category = "Campaign") ELDSCampaignEnding GetEnding() const { return Ending; }
	/** 0 while waves run, 1 once wave 20 is cleared (dig under the cross), 2 once the choice is made. */
	UFUNCTION(BlueprintPure, Category = "Campaign") int32 GetFinale() const { return Fin; }
	/** "9  ·  15  ·  ?  ·  ?  ·  ?" */
	UFUNCTION(BlueprintPure, Category = "Campaign") FString GetNumbersText() const;
	const TArray<int32>& GetNumbers() const { return Nums; }
	bool HasDug(FName Key) const { return Dug.Contains(Key); }

	FLDSCampaignEnded OnEnded;

	/** The seconds between a gold dig and the ending card (the browser's 2.5 s). */
	UPROPERTY(EditAnywhere, Category = "Campaign") float EndingDelay = 2.5f;
	/** Atmosphere presets per chapter are applied through ULDSAtmosphereSubsystem; off for tests that grade their own light. */
	UPROPERTY(EditAnywhere, Category = "Campaign") bool bChapterLighting = true;

private:
	struct FScheduled
	{
		double At = 0.0;
		TFunction<void()> Fn;
	};
	struct FDig
	{
		TWeakObjectPtr<ALDSCampaignDigSpot> Spot;
		TWeakObjectPtr<APawn> Pawn;
		double T0 = 0.0;
	};

	void BeginCampaignWave(int32 N);
	void CampaignWaveCleared(int32 N);
	void UpdatePlayers(double Now);
	void UpdateSpots();
	void UpdateDig(double Now);
	void UpdateBossBar();
	void SiteDone(FName Key, APawn* Digger);
	void ShowEndingCard();
	void RemoveEndingCard();
	void ApplyChapterLighting(int32 ChapterIndex, bool bReset);
	bool TrySpawnOne();
	bool FindSpawnPointCampaign(FVector& Out) const;
	bool FindTownSpotCampaign(const TArray<FVector>& Players, FVector& Out) const;
	bool IsReachableCampaign(const FVector& From, const FVector& To) const;
	void OnCampaignEnemyDied(ALDSEnemy* Enemy);
	void CullStuckCampaign(double Now);
	ALDSEnemy* SpawnExtra(ELDSEnemyType Type);

	/** A caption for every local player; one slot, so a later one replaces an earlier one, as in the browser. */
	void Caption(const FString& Title, const FString& Sub, float Secs, bool bStamp = false) const;
	void Feed(const FString& Line) const;
	/** Queues lines one after the other (the browser's storySay); returns the seconds they take. */
	float Say(const TArray<FLDSCaptionLine>& Lines, float StartDelay = 0.f);
	void At(float DelaySecs, TFunction<void()> Fn);
	void Chime();
	void GrantNumber(int32 Value);

	void SetWaveState(int32 InWave, bool bInLull, double LullEnds);
	void SetRemainingState(int32 InRemaining);
	void SetWipedState(bool bInWiped);

	bool bCampaignOn = false;
	int32 Fin = 0;
	ELDSCampaignEnding Ending = ELDSCampaignEnding::None;
	TArray<int32> Nums;
	TSet<FName> Dug;
	TArray<FScheduled> Schedule;
	FDig ActiveDig;
	int32 LastChapter = -1;

	TArray<ELDSEnemyType> CQueue;
	TArray<TObjectPtr<ALDSEnemy>> CAlive;
	TWeakObjectPtr<ALDSEnemy> Boss;
	TMap<TWeakObjectPtr<ALDSEnemy>, TPair<FVector, double>> Tracks;
	double NextTrickleAt = 0.0, NextCullAt = 0.0, WipeRestartAt = 0.0, FinDownSince = -1.0;
	FVector PackSpot = FVector::ZeroVector;
	double PackUntil = 0.0;
	bool bWipedLocal = false;
	TMap<TWeakObjectPtr<ALDSCampaignDigSpot>, bool> SpotsSeen;

	TSharedPtr<SLDSEndingOverlay> EndingCard;
	friend class SLDSEndingOverlay;
};
