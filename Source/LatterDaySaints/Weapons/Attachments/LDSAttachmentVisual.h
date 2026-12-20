#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LDSAttachmentVisual.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class USkeletalMeshComponent;
class ULDSViewModelComponent;
class ULDSWeaponComponent;

/**
 * Draws the fitted attachments on the first-person weapon: compensators, barrels, magazines, sights, stocks, cartridges and the
 * blade fittings, built from engine primitives and attached to the gun's "weapon" bone so they ride its animation.
 * Placement comes from the gun mesh itself (its muzzle bone, its bounds and a slice of its vertices), so one recipe fits every gun.
 * It never touches the hand or grip code: it only reads the view model's gun mesh and the weapon component's fitted list.
 * Added to the pawn by ULDSWeaponComponent::BeginPlay.
 */
UCLASS(ClassGroup = (LDS))
class LATTERDAYSAINTS_API ULDSAttachmentVisualComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULDSAttachmentVisualComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Force a rebuild on the next tick. */
	void MarkDirty() { Signature.Reset(); }
	int32 GetPartCount() const { return Parts.Num(); }

private:
	void Rebuild(USkeletalMeshComponent* Gun, FName Key, const TArray<FName>& Fitted);
	void Clear();

	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Parts;
	UPROPERTY(Transient) TObjectPtr<ULDSViewModelComponent> ViewModel;
	UPROPERTY(Transient) TObjectPtr<ULDSWeaponComponent> Weapons;
	UPROPERTY(Transient) TMap<FName, TObjectPtr<UMaterialInstanceDynamic>> Materials;
	FString Signature;
	FDelegateHandle ChangedHandle;
};
