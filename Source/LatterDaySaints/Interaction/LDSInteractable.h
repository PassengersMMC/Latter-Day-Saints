#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "LDSInteractable.generated.h"

UINTERFACE(MinimalAPI)
class ULDSInteractable : public UInterface
{
	GENERATED_BODY()
};

/**
 * Something the player can use with F: doors, wall guns, drink machines, the serpent's egg, the muster bell.
 * Implementers add themselves to ULDSInteractComponent's registry in BeginPlay (RegisterInteractable).
 */
class LATTERDAYSAINTS_API ILDSInteractable
{
	GENERATED_BODY()

public:
	/** Client and server. False: nothing to show. OutPrompt is the line shown at the bottom of the screen. */
	virtual bool GetInteractionPrompt(const APawn* User, FText& OutPrompt) const = 0;

	/** Server. Returns a short message for the player (denials, results); empty for none. */
	virtual FText Interact(APawn* User) = 0;

	/** 2D UI sound for the last Interact() result (purchase, perk, mystery, deny), played on the user's client. */
	virtual FName GetResultSound() const { return NAME_None; }

	virtual FVector GetInteractionPoint() const = 0;

	/** cm, measured on the ground plane (the browser uses 2.3 m for doors and machines, 1.7 m for chalk). */
	virtual float GetInteractionRadius() const { return 220.f; }
};
