#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "LDSWeaponTypes.generated.h"

/**
 * One row of Data/weapons.csv (imported as /Game/Data/DT_Weapons). Property names match the CSV
 * header exactly. Units are the browser game's: metres and seconds. See Data/README.md.
 */
USTRUCT(BlueprintType)
struct LATTERDAYSAINTS_API FLDSWeaponRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) FText DisplayName;
	// p = main, s = side arm, m = blade or tool
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Slot;
	// bullet, energy, flame, melee, nade, rocket
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Kind;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString WeaponClass;

	// Per pellet, before hit zone, forge, perks and attachments.
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float Damage = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Pellets = 1;
	// Seconds between shots or swings.
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float Rate = 0.2f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) bool Automatic = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Magazine = 0;
	// Raw table value; ReloadEffective (= Reload * 0.65) is what the game used.
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float Reload = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float ReloadEffective = 0.f;
	// Not an angle: +-Spread uniform noise per component of the unit aim vector, then renormalised.
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float Spread = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float Range = 130.f;
	// FOV multiplier while aiming.
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float AdsZoom = 0.8f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float HeadMultiplier = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) bool ScopedByDefault = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float MeleeReach = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float ProjectileSpeed = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float SplashRadius = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float ProjectileUpKick = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float ProjectileGravity = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) bool Quiet = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Tint;

	// Status effects (port additions: the browser game's burn was visual only).
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float BurnDuration = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float BurnDps = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float SlowDuration = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float SlowSpeedFactor = 1.f;

	// Browser sound recipe (sample + synth layer); kept for reference until MetaSounds replace it.
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName ShotSample;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float ShotSamplePitch = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float ShotSampleGain = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float SynthPitch = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float SynthLength = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float SynthWeight = 0.f;

	// Allowed attachment keys per slot, semicolon separated (see attachments.csv).
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Att_muzzle;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Att_barrel;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Att_under;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Att_optic;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Att_mag;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Att_stock;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Att_ammo;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Att_edge;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Att_hilt;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Att_metal;

	// First-person view model: the folder under /Game/Imported/BrowserGame/Viewmodels (clips are <ViewModel><clip>)
	// and the gun skeletal mesh in it. The arms are always "arms".
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName ViewModel;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName ViewModelMesh;

	// Hip pose added on top of the clips (cm / degrees, camera space), faded out while aiming.
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float VmHipX = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float VmHipY = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float VmHipZ = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float VmHipPitch = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float VmHipYaw = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float VmHipRoll = 0.f;
	// Size of the view model while at the hip (1 = as authored), scaled about the camera so ADS alignment is untouched.
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float VmHipScale = 1.f;
	// Pushes the view model forward along the aim axis while aiming (cm), so guns whose rear end sits close to the eye
	// don't fill the screen. The sight stays on the aim point; only its size changes.
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float VmAdsX = 0.f;

	// Procedural finger grip (Data/grip_poses.txt): the family (rifle, pistol, shotgun, heavy, melee1, melee2; empty =
	// the clips' own fingers) and per-weapon fitting offsets in degrees: extra curl on the wrapped fingers and on the thumb.
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName GripFamily;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float GripBias = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float GripThumbBias = 0.f;

	// Support-hand IK (left hand to the fore-end): offsets added to the family's "support" line in Data/grip_poses.txt.
	// Position in the gun's frame (cm: along the barrel, right, up); rotation in degrees (pitch, yaw, roll).
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float SupX = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float SupY = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float SupZ = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float SupPitch = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float SupYaw = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float SupRoll = 0.f;

	// Epic's mannequin arms (lds.vm.Manny): where each palm sits on the gun, added to the place the browser rig's hand
	// puts it. Offsets are in the palm's own frame: x along the fingers, y across the knuckles, z out of the palm (cm);
	// pitch, yaw, roll in degrees about those axes. Curl is extra finger wrap in degrees (negative opens the hand).
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float MnRX = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float MnRY = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float MnRZ = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float MnRPitch = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float MnRYaw = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float MnRRoll = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float MnRCurl = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float MnLX = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float MnLY = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float MnLZ = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float MnLPitch = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float MnLYaw = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float MnLRoll = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float MnLCurl = 0.f;
	// Long guns: how far along the barrel (0..1 of weapon bone to muzzle) the left palm goes; 0 = the family default. MnLX/Y/Z
	// then nudge the automatically found fore-end underside in the gun's axes (cm: along the barrel, right, up).
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float MnLAlong = 0.f;

	bool IsMelee() const { return Kind == TEXT("melee"); }
	bool IsProjectile() const { return Kind == TEXT("rocket") || Kind == TEXT("nade"); }
};

/** Runtime state of one carried weapon. */
USTRUCT(BlueprintType)
struct LATTERDAYSAINTS_API FLDSCarriedWeapon
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) FName Key;
	UPROPERTY(BlueprintReadOnly) int32 Ammo = 0;
	UPROPERTY(BlueprintReadOnly) int32 ForgeLevel = 0;
};
