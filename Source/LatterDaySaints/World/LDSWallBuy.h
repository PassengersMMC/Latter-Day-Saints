#pragma once

#include "CoreMinimal.h"
#include "World/LDSInteractActor.h"
#include "LDSWallBuy.generated.h"

class USkeletalMeshComponent;
class UTextRenderComponent;

/**
 * A chalk wall-buy (chapmanville_data.json chalks[]): the weapon drawn on the wall in white chalk, flattened, with its
 * price underneath. F takes the gun (browser: 500 to 2,000 points) into the weapon's slot and switches to it.
 * Like the browser, buying a gun you already carry does nothing ("you carry it already"): the game has no spare ammo
 * to refill, magazines are the only ammo.
 *
 * The actor sits on the wall at the chalk's centre; +X points out of the wall.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSWallBuy : public ALDSInteractActor
{
	GENERATED_BODY()

public:
	ALDSWallBuy();

	virtual void BeginPlay() override;
	virtual bool GetInteractionPrompt(const APawn* User, FText& OutPrompt) const override;
	virtual FText Interact(APawn* User) override;

	UPROPERTY(EditAnywhere, Category = "Wall buy") FName WeaponKey = TEXT("carbine");
	UPROPERTY(EditAnywhere, Category = "Wall buy") int32 Cost = 1000;
	// Long side of the chalk drawing, cm.
	UPROPERTY(EditAnywhere, Category = "Wall buy") float DrawingLength = 125.f;
	// Spin the drawing about the wall normal (degrees): the view model meshes don't agree on which way is up.
	UPROPERTY(EditAnywhere, Category = "Wall buy") float DrawingRoll = 0.f;

private:
	void BuildDrawing(const struct FLDSWeaponRow& Row);
	FString GunName() const { return DisplayName; }

	UPROPERTY() TObjectPtr<USkeletalMeshComponent> Drawing;
	UPROPERTY() TObjectPtr<UTextRenderComponent> Label;
	FString DisplayName;
	FName Slot;
};
