#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LDSBodyComponent.generated.h"

class UCameraComponent;
class USkeletalMesh;
class USkeletalMeshComponent;
class USpringArmComponent;
class ULDSWeaponComponent;

/**
 * The player's full body for other players and the debug third-person camera. Dresses the character's own mesh as
 * Epic's Manny with ULDSBodyAnimInstance, hides it from the local player (OwnerNoSee; the first-person arms are
 * OnlyOwnerSee), and holds the equipped weapon in the right hand. Everything it shows is derived from replicated
 * state (movement, aim rotation, crouch flag, the weapon kit), so remote clients see the same.
 */
UCLASS(ClassGroup = (LDS), meta = (BlueprintSpawnableComponent))
class LATTERDAYSAINTS_API ULDSBodyComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULDSBodyComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Debug camera behind the player; shows the body and hides the first-person arms and gun. */
	UFUNCTION(BlueprintCallable, Category = "Body")
	void SetThirdPerson(bool bOn, float Distance = 260.f);

	UFUNCTION(BlueprintPure, Category = "Body")
	bool IsThirdPerson() const { return bThirdPerson; }

private:
	void EquipGun(const struct FLDSWeaponRow& Row);
	void ApplyOwnerVisibility();

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> Body;
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> Gun;
	UPROPERTY(Transient)
	TObjectPtr<ULDSWeaponComponent> Weapons;
	UPROPERTY(Transient)
	TObjectPtr<USpringArmComponent> Arm;
	UPROPERTY(Transient)
	TObjectPtr<UCameraComponent> Camera;

	FName CurrentViewModel = TEXT("__none");
	FString GunTuning;
	bool bThirdPerson = false;
	bool bSetup = false;
	TArray<TWeakObjectPtr<UPrimitiveComponent>> HiddenFirstPerson;
};
