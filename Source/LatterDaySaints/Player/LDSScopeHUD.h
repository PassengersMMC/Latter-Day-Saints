#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "LDSScopeHUD.generated.h"

class UTexture2D;

/**
 * Draws the sniper-scope view on the canvas while a scoped weapon is aimed: a black vignette with a circular
 * window, a fine mil-dot reticle and a red centre dot. The zoom itself is the weapon's AdsZoom FOV multiplier
 * (LDSWeaponComponent::ApplyFov) and the gun is hidden by the view model component; this only draws the overlay.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSScopeHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> VignetteTexture;   // alpha 0 inside the scope circle, 1 outside, soft edge

	void BuildVignette();
};
