#pragma once

#include "CoreMinimal.h"
#include "World/LDSInteractActor.h"
#include "LDSCampaignDigSpot.generated.h"

class ALDSCampaignDirector;

/**
 * A mark on the Bentley Branch survey, to be dug with F (the browser's SITE.spots, main.js ~7344). Placed in L_Valley_Campaign by
 * tools/unreal/build_campaign_level.py. Dormant (hidden, no prompt) until an ALDSCampaignDirector is running; the director decides
 * when each spot may be dug, runs the dig, and calls ShowDug() when it is done.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSCampaignDigSpot : public ALDSInteractActor
{
	GENERATED_BODY()

public:
	ALDSCampaignDigSpot();

	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual bool GetInteractionPrompt(const APawn* User, FText& OutPrompt) const override;
	virtual FText Interact(APawn* User) override;
	virtual float GetInteractionRadius() const override { return 170.f; }   // the browser's 1.7 m

	/** node chain ouro cap pocket wall cross gold */
	UPROPERTY(EditAnywhere, Replicated, Category = "Campaign") FName SpotKey;
	UPROPERTY(EditAnywhere, Category = "Campaign") FString SpotName;
	UPROPERTY(EditAnywhere, Category = "Campaign") FString Verb = TEXT("Dig");
	UPROPERTY(EditAnywhere, Category = "Campaign") float DigSeconds = 3.f;

	/** Server: the director's word on whether this may be dug now. */
	void SetAvailable(bool bOn);
	UFUNCTION(BlueprintPure, Category = "Campaign") bool IsAvailable() const { return bAvailable; }
	UFUNCTION(BlueprintPure, Category = "Campaign") bool IsDug() const { return bDug; }
	void SetDigPercent(float Pct) { const float Old = DigPct; DigPct = Pct; DigSound(Old); }
	/** Server: dormant until a campaign runs. */
	void SetCampaignActive(bool bOn);
	/** Server: the hole is open and what came out of it lies beside it. */
	void MarkDug();
	/** Server: back to an undug mound (a restart). */
	void ResetSpot();

	/** Where the dig stands: the spot's own ground. */
	FVector GetDigCentre() const { return GetActorLocation(); }

protected:
	UFUNCTION() void OnRep_Dug();
	UFUNCTION() void OnRep_DigPct();
	void DigSound(float OldPct);   // a shovel thud at every eighth of the dig
	UFUNCTION() void OnRep_Active();

private:
	void ApplyVisibility();
	void BuildDugVisuals();
	void ClearDugVisuals();
	void SnapToGround();
	UStaticMeshComponent* AddPiece(const TCHAR* Mesh, const FVector& Loc, const FRotator& Rot, const FVector& Scale, const FLinearColor& Colour, float Roughness = 0.9f);

	UPROPERTY(ReplicatedUsing = OnRep_Active) bool bActive = false;
	UPROPERTY(Replicated) bool bAvailable = false;
	UPROPERTY(ReplicatedUsing = OnRep_Dug) bool bDug = false;
	UPROPERTY(ReplicatedUsing = OnRep_DigPct) float DigPct = -1.f;   // < 0: nobody is digging here

	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Mound;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> DugPieces;
};
