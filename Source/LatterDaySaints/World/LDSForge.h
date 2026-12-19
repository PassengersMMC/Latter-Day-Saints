#pragma once

#include "CoreMinimal.h"
#include "World/LDSInteractActor.h"
#include "LDSForge.generated.h"

class UPointLightComponent;
class UStaticMeshComponent;

/**
 * The mason's forge (main.js shopBuild 'forge' ~8198, forgeUse ~9543): a hewn stone hearth with coals, an iron hood, an anvil
 * and the perfect ashlar turning in the heat. F takes the held weapon up one forge level: +25% damage and +10% magazine per
 * level, a new finish per level (Blued ... Bentley gold). Costs 3,000 points plus 1,500 per level already reached.
 * Levels live on ULDSShopComponent (GetForgeLevel / GetForgeDamageMultiplier); ULDSForgeFinishSubsystem paints the gun.
 * The front faces +X. Placed in the town smithy by tools/unreal/build_gameplay_level.py.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSForge : public ALDSInteractActor
{
	GENERATED_BODY()

public:
	ALDSForge();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool GetInteractionPrompt(const APawn* User, FText& OutPrompt) const override;
	virtual FText Interact(APawn* User) override;

private:
	UStaticMeshComponent* Block(const TCHAR* Name, const TCHAR* Shape, const FVector& Loc, const FVector& Scale, const FLinearColor& Colour, float Rough, const FRotator& Rot = FRotator::ZeroRotator);

	UStaticMeshComponent* StoneBlock(const TCHAR* Name, const TCHAR* Shape, const FVector& Loc, const FVector& Scale, const FLinearColor& Tint, float Tile, const FRotator& Rot = FRotator::ZeroRotator);

	UPROPERTY() TObjectPtr<UStaticMeshComponent> Ashlar;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Coals;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Shaft;
	UPROPERTY() TObjectPtr<UPointLightComponent> Fire;
	float Time = 0.f;
};
