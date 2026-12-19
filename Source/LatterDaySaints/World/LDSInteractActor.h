#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interaction/LDSInteractable.h"
#include "LDSInteractActor.generated.h"

class ALDSPlayerState;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMeshComponent;
class UTextRenderComponent;

/** Shared bits of the world's buyables: registration with the interact component, floor snapping, small helpers. */
UCLASS()
class LATTERDAYSAINTS_API ALDSInteractActor : public AActor, public ILDSInteractable
{
	GENERATED_BODY()

public:
	ALDSInteractActor();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	virtual bool GetInteractionPrompt(const APawn*, FText&) const override { return false; }
	virtual FText Interact(APawn*) override { return FText::GetEmpty(); }
	virtual FName GetResultSound() const override { return ResultSound; }
	virtual FVector GetInteractionPoint() const override { return GetActorLocation() + GetActorRotation().RotateVector(InteractOffset); }
	virtual float GetInteractionRadius() const override { return InteractRadius; }

	/** Where the use point sits, in actor space (cm). */
	UPROPERTY(EditAnywhere, Category = "Interaction") FVector InteractOffset = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, Category = "Interaction") float InteractRadius = 230.f;
	/** Drop to the ground at BeginPlay (props whose height the data doesn't give). */
	UPROPERTY(EditAnywhere, Category = "Interaction") bool bSnapToFloor = false;

protected:
	static ALDSPlayerState* GetPlayerState(const APawn* Pawn);
	/** Takes the points, or returns false. */
	static bool Spend(const APawn* Pawn, int32 Cost);
	static bool CanAfford(const APawn* Pawn, int32 Cost);
	static FString Points(int32 N);

	void SnapToFloor(float StartAbove = 150.f);

	UStaticMeshComponent* AddMesh(const FName Name, const TCHAR* AssetPath, const FVector& Loc = FVector::ZeroVector,
		const FRotator& Rot = FRotator::ZeroRotator, const FVector& Scale = FVector::OneVector, USceneComponent* Parent = nullptr);
	/** Tints a mesh with /Game/World/M_WorldTint (falls back to the mesh's own materials if it isn't built yet). */
	UMaterialInstanceDynamic* Tint(UStaticMeshComponent* Mesh, const FLinearColor& Colour, float Emissive = 0.f, float Roughness = 0.6f);
	UTextRenderComponent* AddText(const FName Name, const FString& Text, const FVector& Loc, const FRotator& Rot, float Size, const FColor& Colour);
	UPointLightComponent* AddLight(const FName Name, const FVector& Loc, const FLinearColor& Colour, float Candelas, float Radius);

	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	FName ResultSound;
	FText Deny(const FString& Text) { ResultSound = TEXT("deny"); return FText::FromString(Text); }
};
