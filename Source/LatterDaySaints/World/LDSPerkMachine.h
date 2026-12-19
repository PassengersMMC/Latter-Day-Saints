#pragma once

#include "CoreMinimal.h"
#include "World/LDSInteractActor.h"
#include "World/LDSShopComponent.h"
#include "LDSPerkMachine.generated.h"

class UPointLightComponent;
class UStaticMeshComponent;
class UTextRenderComponent;

/**
 * A drink machine (PERKS in main.js): an enamelled cabinet in the drink's colour with its name above, a glowing lamp and
 * a bottle in the window. One drink per player per match. The front faces +X.
 * Prices: Tonic 2,500, Fizz 2,000, Punch 2,000, Ale 1,500, Lager 1,800, Kola 1,500.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSPerkMachine : public ALDSInteractActor
{
	GENERATED_BODY()

public:
	ALDSPerkMachine();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool GetInteractionPrompt(const APawn* User, FText& OutPrompt) const override;
	virtual FText Interact(APawn* User) override;

	UPROPERTY(EditAnywhere, Category = "Perk") ELDSPerk Perk = ELDSPerk::Tonic;

	static FString PerkName(ELDSPerk P);
	static FString PerkEffect(ELDSPerk P);
	static int32 PerkCost(ELDSPerk P);
	static FLinearColor PerkColour(ELDSPerk P);

private:
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Cap;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Window;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Bottle;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Lamp;
	UPROPERTY() TObjectPtr<UTextRenderComponent> Title;
	UPROPERTY() TObjectPtr<UPointLightComponent> Glow;
	float Time = 0.f;
};
