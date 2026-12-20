#pragma once

#include "CoreMinimal.h"
#include "World/LDSInteractActor.h"
#include "LDSMysteryBox.generated.h"

class UPointLightComponent;
class UStaticMeshComponent;
class UTextRenderComponent;

/**
 * The serpent's egg (main.js boxGrant, shopUse, boxMoved). 950 points; the serpent turns for 1.6 s, then you are given a
 * weapon at random: uniform over every weapon you don't already carry, except the spade. It replaces whatever you hold in
 * that slot and you switch to it. Draws are tracked; after 5 to 8 of them the serpent moves to another of its spots.
 * Props: serpentbox chest, coil and egg. Under a green light.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSMysteryBox : public ALDSInteractActor
{
	GENERATED_BODY()

public:
	ALDSMysteryBox();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual bool GetInteractionPrompt(const APawn* User, FText& OutPrompt) const override;
	virtual FText Interact(APawn* User) override;

	UPROPERTY(EditAnywhere, Category = "Box") int32 Cost = 950;
	// The browser's six spots, world cm (x, y) and the floor height; the serpent starts at a random one.
	UPROPERTY(EditAnywhere, Category = "Box") TArray<FVector> Spots;
	UPROPERTY(EditAnywhere, Category = "Box") TArray<float> SpotYaws;

	/** Match restart: a draw in flight is dropped and the use count starts over (the serpent stays where it is). */
	void ResetBox();
	int32 GetUses() const { return Uses; }

	/** Console and tests: the next draw gives this weapon. */
	FName ForcedKey;

private:
	void Grant();
	void RefundBuyer();
	bool HasAnythingToGive(const class ULDSShopComponent* Shop) const;
	void MoveOn();
	void PlaceAt(int32 Index);

	UPROPERTY() TObjectPtr<UStaticMeshComponent> Chest;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Coil;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Egg;
	UPROPERTY() TObjectPtr<UPointLightComponent> Light;
	UPROPERTY() TObjectPtr<UTextRenderComponent> Result;

	// Replicated so every machine shows the same serpent: where it sits, the turn, and the weapon it gave.
	UFUNCTION() void OnRep_Spot();
	UFUNCTION() void OnRep_Rolling();
	UFUNCTION() void OnRep_ResultSeq();

	TWeakObjectPtr<APawn> Buyer;
	float RollStarted = -100.f;
	UPROPERTY(ReplicatedUsing = OnRep_Rolling) bool bRolling = false;
	float ResultUntil = 0.f;
	float EggBaseZ = 0.f;
	int32 Uses = 0;
	int32 MoveAfter = 6;
	UPROPERTY(ReplicatedUsing = OnRep_Spot) int32 SpotIndex = -1;
	UPROPERTY(Replicated) FString ResultName;
	UPROPERTY(ReplicatedUsing = OnRep_ResultSeq) int32 ResultSeq = 0;
};
