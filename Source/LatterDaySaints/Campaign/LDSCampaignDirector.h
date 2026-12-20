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
 * working) that rides the base wave loop through its hooks: BuildWaveList, OnWaveBegan, OnWaveCleared, GetLullSeconds, OnPlayersWiped
 * and the virtual StartMatch / StopMatch / KillAll (so LDSWaves start | stop | kill work in a campaign too).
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

	// The base wave loop's hooks.
	virtual void StartMatch() override;   // a campaign director starts the campaign
	virtual void StopMatch() override;
	virtual void ResumeMatch(int32 InWave, float LullSeconds) override;   // map travel: the same campaign, the same wave, in the other map
	virtual void KillAll() override;
	virtual TArray<ELDSEnemyType> BuildWaveList(int32 WaveNumber) const override;
	virtual void OnWaveBegan(int32 WaveNumber) override;
	virtual void OnWaveCleared(int32 WaveNumber) override;
	virtual float GetLullSeconds(int32 ClearedWave) const override;
	virtual bool OnPlayersWiped() override;
	virtual bool UsesDayCycle() const override { return !bCampaignOn; }   // the campaign keeps its own sky

	/** The URL option a menu appends to the valley's URL to start the campaign: OpenLevel("L_Valley", true, "mode=campaign"). */
	static FString MapOptions() { return TEXT("mode=campaign"); }

	/** Server. A fresh campaign: wave 0, the first lull (100 s, or ring the muster bell), chapter one. */
	void StartCampaign();
	/** Server, testing. Jumps so that wave N (1-20) begins in a moment, with the clues of the waves before it. */
	void JumpToWave(int32 WaveNumber);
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

	void UpdatePlayers(double Now);
	void UpdateSpots();
	void UpdateDig(double Now);
	void UpdateBossBar();
	void SiteDone(FName Key, APawn* Digger);
	void ShowEndingCard();
	void RemoveEndingCard();
	void ApplyChapterLighting(int32 ChapterIndex, bool bReset);
	ALDSEnemy* SpawnExtra(ELDSEnemyType Type);

	/** A caption for every local player; one slot, so a later one replaces an earlier one, as in the browser. */
	void Caption(const FString& Title, const FString& Sub, float Secs, bool bStamp = false) const;
	void Feed(const FString& Line) const;
	/** Queues lines one after the other (the browser's storySay); returns the seconds they take. */
	float Say(const TArray<FLDSCaptionLine>& Lines, float StartDelay = 0.f);
	void At(float DelaySecs, TFunction<void()> Fn);
	void Chime();
	void GrantNumber(int32 Value);

	bool bCampaignOn = false;
	int32 Fin = 0;
	ELDSCampaignEnding Ending = ELDSCampaignEnding::None;
	TArray<int32> Nums;
	TSet<FName> Dug;
	TArray<FScheduled> Schedule;
	FDig ActiveDig;
	int32 LastChapter = -1;

	TWeakObjectPtr<ALDSEnemy> Boss;
	double WipeRestartAt = -1.0, FinDownSince = -1.0;

	TSharedPtr<SLDSEndingOverlay> EndingCard;
	friend class SLDSEndingOverlay;
};
