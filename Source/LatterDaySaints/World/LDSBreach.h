#pragma once

#include "CoreMinimal.h"
#include "World/LDSInteractActor.h"
#include "LDSBreach.generated.h"

class UBoxComponent;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * One of the fort's twelve breaches (main.js ~6320 to 6420): a timber frame set in the barbed wire, two heavy posts,
 * a lintel with the emblem and a lamp, a sill, and five planks nailed across the inside.
 *
 * Placed with its origin on the ground at the opening's centre. Actor +X points OUT of the field (the browser's outward
 * normal n), +Y is along the wire (the browser's tangent t), +Z is up.
 *
 * Planks (Boards, 0..5):
 *  - TearPlank() takes one off (the dead do this, server); BoardPlank(Boarder) nails one back for 10 points (F).
 *  - While any plank is up a Pawn-only blocker fills the opening. It ignores every other channel, so ECC_Visibility
 *    (the weapon trace) goes straight through the planks, as the browser's shots do. At 0 planks the way is open.
 *
 * Enemies: see FindNearestBreach and the Get*Point helpers. The browser's gateStep is: walk to GetOutsidePoint, then tear
 * a plank every 1.25 to 1.75 s until IsOpen(), then walk to GetInsidePoint.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSBreach : public ALDSInteractActor
{
	GENERATED_BODY()

public:
	ALDSBreach();

	static constexpr int32 MaxPlanks = 5;
	static constexpr int32 PointsPerPlank = 10;

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// ---- the planks

	/** Server. Takes one plank off. False if there was none left. */
	UFUNCTION(BlueprintCallable, Category = "Breach")
	bool TearPlank();

	/** Server. Nails one back and pays the instigator's player state 10 points. False if it is already fully boarded,
	 *  or a plank went up less than 0.45 s ago (the browser's rate limit). Boarder may be null (no points). */
	UFUNCTION(BlueprintCallable, Category = "Breach")
	bool BoardPlank(APawn* Boarder);

	/** Server. Back to five planks (a new match). */
	UFUNCTION(BlueprintCallable, Category = "Breach")
	void ResetPlanks();

	/** Planks still up, 0..5. */
	UFUNCTION(BlueprintPure, Category = "Breach")
	int32 NumPlanks() const { return Boards; }
	/** No planks left: the way is clear and nothing blocks pawns. */
	UFUNCTION(BlueprintPure, Category = "Breach")
	bool IsOpen() const { return Boards <= 0; }

	// ---- for the enemy AI

	/** Breach number 0..11 as the browser has them: sides (0,-1), (0,1), (-1,0), (1,0), three to a side. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Breach") int32 BreachIndex = 0;

	/** Outward unit vector on the ground plane (actor +X). */
	FVector GetOutward() const { return GetActorForwardVector().GetSafeNormal2D(); }
	/** Where a monster stands to tear planks: 110 cm outside the opening (browser: n * 1.1 m). */
	FVector GetOutsidePoint(float OutCm = 110.f) const { return GetActorLocation() + GetOutward() * OutCm; }
	/** Where it goes once the way is open: 170 cm inside (browser: -n * 1.7 m). */
	FVector GetInsidePoint(float InCm = 170.f) const { return GetActorLocation() - GetOutward() * InCm; }

	/** All breaches in the world. */
	UFUNCTION(BlueprintCallable, Category = "Breach")
	static void GetAllBreaches(const UWorld* World, TArray<ALDSBreach*>& Out);

	/**
	 * The breach nearest Location (ground plane distance), or null if the world has none (no fort).
	 * bOnlyBlocked: skip breaches that are already open (Boards == 0), unless every breach is.
	 */
	UFUNCTION(BlueprintCallable, Category = "Breach")
	static ALDSBreach* FindNearestBreach(const UWorld* World, const FVector& Location, bool bOnlyBlocked = false);

	// ---- ILDSInteractable ("Board the breach  ·  n of 5  ·  10 points a plank")
	virtual bool GetInteractionPrompt(const APawn* User, FText& OutPrompt) const override;
	virtual FText Interact(APawn* User) override;

protected:
	UFUNCTION()
	void OnRep_Boards();
	void ApplyBoards();
	int32 LastBoards = -1;   // for the tear / board sounds
	void ApplyMaterials();

	UPROPERTY(ReplicatedUsing = OnRep_Boards) int32 Boards = MaxPlanks;

	UPROPERTY() TObjectPtr<UBoxComponent> Blocker;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Planks;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Timber;   // posts, lintel, sill, braces: the weathered wood
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Plaque;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> LampGlobe;
	UPROPERTY() TObjectPtr<UPointLightComponent> LampLight;

	float LastBoardTime = -10.f;

private:
	UStaticMeshComponent* Stick(const FName Name, const FVector& A, const FVector& B, float RadiusCm, bool bCollide);
};
