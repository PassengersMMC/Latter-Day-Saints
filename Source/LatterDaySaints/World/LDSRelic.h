#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/LDSShopComponent.h"
#include "LDSRelic.generated.h"

class UPointLightComponent;

/**
 * A relic standing in a shaft of light (main.js relicAdd/relicsFrame ~8049-8100). Every 24 s (first at 12 s into the run), while fewer
 * than two stand, ULDSDropSubsystem places a random one 6 m or more from the players. Walk within 1.3 m to take it; it stays until taken.
 * The effect lives on ULDSShopComponent (GrantRelic).
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSRelic : public AActor
{
	GENERATED_BODY()

public:
	ALDSRelic();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(ReplicatedUsing = OnRep_Relic, EditAnywhere, BlueprintReadWrite, Category = "Relic") ELDSRelic Relic = ELDSRelic::Redstone;

	/** [name, what it does, seconds] from RELICS. */
	static void Describe(ELDSRelic R, FString& Name, FString& What, float& Seconds);

private:
	UFUNCTION() void OnRep_Relic() { BuildVisual(); }
	void BuildVisual();
	void TryTake();

	UPROPERTY() TObjectPtr<USceneComponent> Card;
	UPROPERTY() TObjectPtr<UPointLightComponent> Glow;
	bool bBuilt = false;
	float Phase = 0.f;
};
