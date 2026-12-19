#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "LDSViewModelComponent.generated.h"

class UAnimSequence;
class USkeletalMeshComponent;
class ULDSViewModelAnimInstance;
class ULDSWeaponComponent;
struct FLDSWeaponRow;
struct FLDSGripTable;

/**
 * The local player's first-person weapon: the browser game's Blender view models (gun + gloved arms, one skeleton,
 * clips idle/walk/sprint/ads/fire/fire_ads/reload/reload_empty/draw/inspect/...) drawn with the camera's
 * first-person field of view so they never clip into walls.
 *
 * Attach it to the first-person camera. The rigs were authored with their "camera" bone at the origin looking down
 * -Y (after Interchange's axis conversion), so this component turns them 90 degrees to look down the camera's +X.
 * Only the locally controlled pawn builds the meshes; other players will see a third-person weapon instead.
 * Clip choice follows src/main.js vmaFrame.
 */
UCLASS(ClassGroup = (LDS), meta = (BlueprintSpawnableComponent))
class LATTERDAYSAINTS_API ULDSViewModelComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	ULDSViewModelComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Play the inspect move (the browser game's F key). */
	void Inspect();

	USkeletalMeshComponent* GetGunMesh() const { return GunMesh; }

	/** 0..1: how far into the scope view a scoped weapon is (the HUD draws the overlay from it). */
	float GetScopeAlpha() const { return ScopeAlpha; }

	/** World transform of an empty on the gun (muzzle, ejection, sight), for flashes and tracers. */
	bool GetGunSocketTransform(FName Socket, FTransform& OutTransform) const;

protected:
	/** Folder that holds one sub-folder per view model, as imported by tools/unreal/import_browser_art.py. */
	UPROPERTY(EditDefaultsOnly, Category = "View Model")
	FString ViewModelRoot = TEXT("/Game/Imported/BrowserGame/Viewmodels");

	/** Speeds (cm/s) the walk and sprint loops were authored for: their play rate scales with the real speed. */
	UPROPERTY(EditDefaultsOnly, Category = "View Model")
	float WalkClipSpeed = 220.f;
	UPROPERTY(EditDefaultsOnly, Category = "View Model")
	float SprintClipSpeed = 500.f;

private:
	void EnsureMeshes();
	void Equip(const FLDSWeaponRow& Row);
	UAnimSequence* Clip(FName Name) const;
	void UpdateBasePose();
	void UpdateFraming(float DeltaTime);
	void UpdateGrip(float DeltaTime);

	UFUNCTION()
	void HandleFired(FName WeaponKey, bool bEmptied);
	UFUNCTION()
	void HandleReloadStarted(bool bEmpty, float Duration);

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> GunMesh;
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> ArmsMesh;
	UPROPERTY(Transient)
	TObjectPtr<ULDSWeaponComponent> Weapons;
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UAnimSequence>> Clips;

	ULDSViewModelAnimInstance* GetAnim() const;

	TSharedPtr<const FLDSGripTable> GripTable;
	FDateTime GripStamp;
	double GripCheckAt = 0.0;
	double OpenUntil = 0.0;   // fingers relax (clip pose) until then: draw, inspect
	float GripWeight = 0.f;
	float SupportWeight = 0.f;   // support-hand IK blend
	float AdsAlpha = 0.f;   // 0 at the hip, 1 aimed
	float ScopeAlpha = 0.f; // 0 normal view, 1 looking through a scope
	FName CurrentViewModel;
	FName CurrentWeaponKey;
	int32 SwingCount = 0;
	double CycleAt = 0.0;   // when to work the pump or bolt after a shot (0 = not pending)
};
