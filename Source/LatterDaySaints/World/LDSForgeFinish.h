#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Materials/MaterialInterface.h"
#include "LDSForgeFinish.generated.h"

class UMaterialInstanceDynamic;
class USkeletalMeshComponent;
class UStaticMeshComponent;

/** One level of the forge's finish (src/forge.js table R): colours are linear. */
struct FLDSFinishLook
{
	FLinearColor Base;
	float Roughness;
	FLinearColor Accent;   // the inlay or edge light; shows on grazing angles
	float AccentAmount;
	FLinearColor GlowColour;
	float GlowStrength;
	int32 Pulse;           // 0 steady, 1 embers breathe, 2 ghost light swells, 3 the gold smoulders
};

/** Shared material helpers for the forge, relics and drops (Content/World/Forge/M_Forge, Content/World/Drops/M_DropGlow). */
UCLASS()
class LATTERDAYSAINTS_API ULDSForgeLibrary : public UObject
{
	GENERATED_BODY()

public:
	static const FLDSFinishLook& LookFor(int32 Level);
	/** A fresh M_Forge instance with the given look (metal). Null if the asset is missing. */
	static UMaterialInstanceDynamic* MakeMetal(UObject* Outer, const FLinearColor& Base, float Roughness, const FLinearColor& Glow = FLinearColor::Black, float GlowStrength = 0.f, float Metallic = 1.f);
	static UMaterialInstanceDynamic* MakeFinish(UObject* Outer, int32 Level);
	/** M_DropGlow: an additive glow (halo, light shaft). */
	static UMaterialInstanceDynamic* MakeGlow(UObject* Outer, const FLinearColor& Colour, float Intensity, float Opacity);
	/** A runtime-built, non-colliding basic-shape part (Shape: "Cube", "Sphere", "Cylinder", "Cone"), registered and attached. */
	static UStaticMeshComponent* AddPart(AActor* Owner, USceneComponent* Parent, const TCHAR* Shape, const FVector& Loc, const FRotator& Rot, const FVector& Scale, UMaterialInterface* Mat);
	/** The pulse factor of a finish at a time. */
	static float Beat(int32 Pulse, float Time);
};

/**
 * Local only: dresses the first-person gun in the finish of the held weapon's forge level (replaces the gun mesh's
 * materials, never the arms; restores them at level 0). Reads ULDSShopComponent::GetForgeLevel on the player state.
 */
UCLASS()
class LATTERDAYSAINTS_API ULDSForgeFinishSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(ULDSForgeFinishSubsystem, STATGROUP_Tickables); }

	/** Debug override for the screenshot checks: force this level on the view model (-1 = follow the shop). */
	int32 DebugLevel = -1;

private:
	UPROPERTY(Transient) TMap<int32, TObjectPtr<UMaterialInstanceDynamic>> Mids;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> Originals;
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Dressed;
	TWeakObjectPtr<UObject> DressedAsset;
	int32 DressedLevel = 0;
};
