#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LDSDrop.generated.h"

class UPointLightComponent;

UENUM(BlueprintType)
enum class ELDSDropKind : uint8 { Honey, Double, Gavel };

/**
 * A pickup that falls from a slain enemy (main.js dropMaybe/dropsFrame ~9948): a crock of honey (+30 health, only taken when hurt),
 * the double-points coin (30 s of doubled earnings), the gavel (kills every live enemy except the Rig, paying the bounties).
 * Spins and bobs, glows, and fades after 25 s. Server-side pickup within 1.2 m; clients only draw it.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSDrop : public AActor
{
	GENERATED_BODY()

public:
	ALDSDrop();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(ReplicatedUsing = OnRep_Kind, EditAnywhere, BlueprintReadWrite, Category = "Drop") ELDSDropKind Kind = ELDSDropKind::Honey;

	/** Honey: +30 health. */
	static constexpr float HoneyHealth = 30.f;
	/** Double points: seconds. */
	static constexpr float DoubleSeconds = 30.f;
	static constexpr float LifeSeconds = 25.f;

private:
	UFUNCTION() void OnRep_Kind() { BuildVisual(); }
	void BuildVisual();
	void TryPickup();
	void Gavel(APawn* By);

	UPROPERTY() TObjectPtr<USceneComponent> Visual;
	UPROPERTY() TObjectPtr<UPointLightComponent> Glow;
	bool bBuilt = false;
	float Age = 0.f;
	float Phase = 0.f;
};
