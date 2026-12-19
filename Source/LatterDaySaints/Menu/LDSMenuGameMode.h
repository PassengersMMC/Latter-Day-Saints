#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "LDSMenuGameMode.generated.h"

class SLDSMenuWidget;

/**
 * Game mode of /Game/Maps/L_MainMenu: no pawn, a free mouse cursor and the title screen. The camera is an actor tagged "LDSMenuCamera"
 * in the level (or a ACameraActor, or a fallback), drifting slowly; the level's sun is lowered to golden hour at start.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSMenuGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ALDSMenuGameMode();

	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

protected:
	/** Sun pitch (degrees, negative is above the horizon) and yaw for the golden hour. Set pitch above 0 to keep the level's sun. */
	UPROPERTY(EditAnywhere, Category = "Menu")
	float SunPitch = -9.f;
	UPROPERTY(EditAnywhere, Category = "Menu")
	float SunYaw = 200.f;
	UPROPERTY(EditAnywhere, Category = "Menu")
	FLinearColor SunColor = FLinearColor(1.f, 0.66f, 0.38f);
	/** Slow camera drift, in centimetres and degrees. */
	UPROPERTY(EditAnywhere, Category = "Menu")
	float DriftDistance = 120.f;
	UPROPERTY(EditAnywhere, Category = "Menu")
	float DriftYaw = 2.5f;

private:
	void EnsureUI();
	void LightGoldenHour();
	void Restore();

	TSharedPtr<SLDSMenuWidget> Widget;
	TWeakObjectPtr<AActor> Camera;
	FTransform CameraBase;
	float Time = 0.f;
	bool bViewSet = false;
	bool bGolden = false;
	bool bHidHud = false;
	bool bHidMessages = false;
};
