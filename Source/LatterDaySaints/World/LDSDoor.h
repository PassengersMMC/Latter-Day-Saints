#pragma once

#include "CoreMinimal.h"
#include "World/LDSInteractActor.h"
#include "LDSDoor.generated.h"

class UBoxComponent;
class UStaticMeshComponent;

/**
 * One of the town's eight nailed-up doors (chapmanville_data.json doors[]). The actor sits at the doorway's floor
 * centre, facing out (+X = the way the door faces; Ry is the browser's rotation about the vertical).
 *
 * At BeginPlay it finds the leaf, brace and knob meshes the town glb put there (static mesh actors in L_Valley_Town
 * whose asset names contain Doors_x16, Door_braces, Door_knobs), hides them and shows its own copies, so the leaves
 * can swing. A blocking box fills the doorway while closed. Buying (browser: 750 to 1,500 points, F) opens the leaves
 * inward, removes the braces and the blocker.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSDoor : public ALDSInteractActor
{
	GENERATED_BODY()

public:
	ALDSDoor();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	virtual bool GetInteractionPrompt(const APawn* User, FText& OutPrompt) const override;
	virtual FText Interact(APawn* User) override;

	UPROPERTY(EditAnywhere, Category = "Door") FString DoorName = TEXT("the door");
	UPROPERTY(EditAnywhere, Category = "Door") int32 Cost = 1000;
	// Doorway width and height in cm.
	UPROPERTY(EditAnywhere, Category = "Door") float Width = 200.f;
	UPROPERTY(EditAnywhere, Category = "Door") float Height = 225.f;

	bool IsOpen() const { return bOpen; }
	/** Opens it without charging (console and tests). */
	void Open();
	/** Closes it again and puts the braces back (a match restart: the browser's startGame re-nails every door). */
	void ResetDoor();

protected:
	UFUNCTION()
	void OnRep_Open();

	UPROPERTY(ReplicatedUsing = OnRep_Open) bool bOpen = false;

private:
	struct FPart
	{
		TObjectPtr<UStaticMeshComponent> Comp;
		int32 Side = 0;       // which leaf's pivot it rides on (-1 or +1)
		bool bBrace = false;  // boards: removed when the door opens
		FName Profile;        // the collision profile to restore on a reset
	};

	void GatherTownParts();
	void StartOpening();

	UPROPERTY() TObjectPtr<UBoxComponent> Blocker;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Copies;
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> Pivots;   // [0] side -1, [1] side +1
	TArray<FPart> Parts;
	float SwingSign[2] = { 1.f, 1.f };
	float Alpha = 0.f;
	bool bSwinging = false;
	bool bGathered = false;
	int32 GatherTries = 0;
	float RetryAt = 0.f;
};
