#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "LDSViewModelComponent.generated.h"

class UAnimSequence;
class UMaterialInstanceDynamic;
class USkeletalMeshComponent;
class ULDSViewModelAnimInstance;
class ULDSMannyAnimInstance;
class USkeletalMesh;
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

	// ---- Epic's mannequin as the arms (lds.vm.Manny). The gun and its clips are unchanged; Manny's hands follow the
	// old rig's animated hands (mapped palm to palm) and the elbows are solved by two-bone IK. See LDSViewModelManny.h.
	void SetupManny(const FLDSWeaponRow& Row);
	void UpdateManny(float DeltaTime, float Hip);
	ULDSMannyAnimInstance* GetMannyAnim() const;
	void MannyPlayOnce(FName Name, float Duration);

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
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> MannyMesh;
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMesh> MannyAsset;
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UAnimSequence>> MannyClips;
	/** One dynamic instance of the arm material per Manny slot; UpdateManny feeds it the hands and the body frame (world space). */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> MannyMIDs;
	bool bMannyActive = false;
	bool bMannyPistol = false;
	/** A palm frame in a hand bone's own space: where the middle of the palm is and which way the fingers and knuckle line run. */
	struct FPalm { FVector Location = FVector::ZeroVector; FQuat Rotation = FQuat::Identity; int32 Bone = INDEX_NONE; bool bOk = false; };
	FPalm OldPalm[2];     // the browser rig's hands (0 left, 1 right), in the gun mesh's bone space
	FPalm MannyPalm[2];   // Epic's, in the Manny mesh's bone space
	float MannyHandWeight = 0.f;
	FVector MannyShoulderMesh = FVector(0.f, -2.6f, 143.6f);   // middle of Manny's shoulders in his mesh space
	float HipBlend = 1.f;
	// support point on the gun, found from its own geometry (SetupManny): in the weapon bone's local space
	bool bSupportOk = false;
	int32 SupWeaponBone = INDEX_NONE;
	FVector SupLocal = FVector::ZeroVector;
	FQuat SupRotLocal = FQuat::Identity;
	FQuat SupGunFrameLocal = FQuat::Identity;   // the gun's own axes (X muzzle, Y right, Z up) in the weapon bone's space
	float SupportBlend = 0.f;

	// Anchored Manny (lds.vm.M.Anchor): Epic's clip is left as authored and the whole mannequin is placed so its right palm sits on the
	// gun's grip, barrel lined up with the clip's own aim; only the left hand moves (to the fore-end), keeping Epic's hand pose.
	bool bAnchorOk = false;
	int32 AnchorWeaponBone = INDEX_NONE;
	FQuat AnchorGunFrameLocal = FQuat::Identity;   // X muzzle, Y right, Z up, in the weapon bone's space
	FVector AnchorAimE = FVector(0.f, 1.f, 0.f);    // the clip's barrel direction in Manny's component space
	int32 MannyHandRBone = INDEX_NONE;
	bool bAnchorPoseValid = false;
	void FeedMannyMaterial(bool bCutBody);
	float WallTuck = 0.f;
	float OpenBlend = 0.f;                        // anchored: 0 idle, 1 while draw/reload/inspect hold the body still
	FTransform MannyRelCam;                       // anchored: Manny's idle place relative to the camera
	bool bMannyRelValid = false;
	FQuat RightRelGun = FQuat::Identity;          // anchored: Manny's right hand rotation relative to the gun frame at idle
	FVector PalmEIdle = FVector(-17.f, 10.f, 140.f);   // 0..1, eased: how far the gun is tucked away from a wall in front
	void UpdateMannyAnchored(float DeltaTime, float Hip);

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
