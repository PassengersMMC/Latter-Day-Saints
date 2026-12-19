#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LDSExploreDirector.generated.h"

class ALDSDegreeStone;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class ELDSWalkStudy : uint8
{
	None,
	Woods,   // Bentley Branch, golden hour
	Town,    // Chapmanville Hospital, nightfall
	River,   // the Guyandotte at the landing, first light
};

/**
 * The two walking modes of the browser, with no monsters:
 *  - "Explore the woods" (goExplore ~9913 + the 33 degrees journey, main.js ~3066-3255): a free walk through the Bentley Branch woods, with
 *    the 33 stones of src/layout.json laid in their spiral. A shaft of light stands over the next stone; reach them in order to light them;
 *    each one reads its degree, name and motto, and the world brightens from darkness to light as they are won.
 *  - "Scenic walks" (showcase ~9788, src/studies.js): three lighting studies you walk free in, with the arms put away:
 *    Bentley Branch (golden hour), Chapmanville Hospital (nightfall), the Guyandotte River (first light).
 *
 * Client-side, single player. Started by ALDSGameMode::StartPlay for ?mode=explore, or ?mode=walk&study=woods|town|river; or by the
 * console: LDSMode explore | walk woods|town|river | stone N | lit N | status.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSExploreDirector : public AActor
{
	GENERATED_BODY()

public:
	ALDSExploreDirector();

	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	static FString MapOptions() { return TEXT("mode=explore"); }
	static FString WalkOptions(ELDSWalkStudy Study);
	static ELDSWalkStudy ParseStudy(const FString& Name);

	/** Explore: the stones are laid, the dark world, the caption. */
	void StartExplore();
	/** A scenic walk: lighting, the place, the view, the caption, the arms put away. */
	void StartWalk(ELDSWalkStudy Study);
	/** Testing: go to stone N (stand beside it), or light the first N stones. */
	void GoToStone(int32 N);
	void LightFirst(int32 N);
	FString Describe() const;

	UFUNCTION(BlueprintPure, Category = "Modes") bool IsExplore() const { return bExplore; }
	UFUNCTION(BlueprintPure, Category = "Modes") ELDSWalkStudy GetStudy() const { return Study; }
	UFUNCTION(BlueprintPure, Category = "Modes") int32 GetLitCount() const { return LitCount; }
	UFUNCTION(BlueprintPure, Category = "Modes") int32 GetStoneCount() const { return Stones.Num(); }
	/** The next stone to find (1..33), 0 when every one is lit. */
	UFUNCTION(BlueprintPure, Category = "Modes") int32 GetNextStone() const;
	UFUNCTION(BlueprintPure, Category = "Modes") bool IsComplete() const { return bExplore && Stones.Num() > 0 && LitCount >= Stones.Num(); }

	/** Reach, in cm, within which a stone is touched (the browser's clamp(gap * 0.6, 0.9, 1.6) m with the saved gap of 5.99 m). */
	UPROPERTY(EditAnywhere, Category = "Modes") float ReachCm = 160.f;
	UPROPERTY(EditAnywhere, Category = "Modes") bool bAtmosphere = true;

private:
	void Say(const FString& Title, const FString& Sub, float Secs) const;
	void BuildStones();
	void ClearStones();
	void Attain(ALDSDegreeStone* S, bool bQuiet);
	void ApplyJourneyLight();
	void UpdateBeacon(double Now);
	void HideArms(bool bHide);
	/** Pushes the HUD walk mode (combat plates hidden, the n / 33 counter) and the weapons-safe flag to the local players; bRestore undoes it. */
	void SyncPlayers(bool bRestore);
	bool GroundAt(const FVector2D& XY, float NearZ, FVector& Out, bool bInterior = false) const;
	void Place(const FVector& Ground, float YawDeg, float PitchDeg);
	void SetPreset(FName Name, float Blend);
	void At(float DelaySecs, TFunction<void()> Fn);

	UPROPERTY(Transient) TArray<TObjectPtr<ALDSDegreeStone>> Stones;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Beacon;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Flash;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BeaconMid;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> FlashMid;

	struct FScheduled
	{
		double At = 0.0;
		TFunction<void()> Fn;
	};
	TArray<FScheduled> Schedule;
	bool bExplore = false;
	ELDSWalkStudy Study = ELDSWalkStudy::None;
	int32 LitCount = 0;
	int32 LightStage = -1;
	float Gain = 1.f;
	bool bArmsHidden = false;
	double SyncAt = 0.0;
	bool bSynced = false;
	double FlashAt = -99.0, WarnedAt = -99.0, ArmsAt = 0.0;
	FVector FlashPos = FVector::ZeroVector;
	FLinearColor FlashColour = FLinearColor::White;
};
