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

	TWeakObjectPtr<APawn> Buyer;
	float RollStarted = -100.f;
	bool bRolling = false;
	float ResultUntil = 0.f;
	float EggBaseZ = 0.f;
	int32 Uses = 0;
	int32 MoveAfter = 6;
	int32 SpotIndex = -1;
};
