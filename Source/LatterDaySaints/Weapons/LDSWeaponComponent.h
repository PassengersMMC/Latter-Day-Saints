#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "Weapons/LDSWeaponTypes.h"
#include "Weapons/Attachments/LDSAttachmentTypes.h"
#include "LDSWeaponComponent.generated.h"

class UDataTable;
class ULDSMuzzleFlash;
class ULDSShopComponent;
class UPhysicalMaterial;

// bEmptied: this shot spent the magazine's last round (pistols lock their slide open).
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLDSWeaponFired, FName, WeaponKey, bool, bEmptied);
// Duration is the reload time actually used; bEmpty picks the empty-magazine reload.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLDSReloadStarted, bool, bEmpty, float, Duration);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLDSWeaponHit, AActor*, Target, float, Damage);
// Every landed hit with its details: the hit zone tag, whether this hit killed, and where it landed.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FiveParams(FLDSWeaponHitDetailed, AActor*, Target, float, Damage, FGameplayTag, Zone, bool, bKilled, FVector, Location);
// Where a shot landed, for effects and the HUD: location, surface normal, physical material, UPhysicalMaterial (may be null) and the actor.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FLDSWeaponImpact, FVector, Location, FVector, Normal, UObject*, PhysMaterial, AActor*, HitActor);

/**
 * The player's three-slot kit (main, side arm, blade) and the firing rules of the browser game:
 * hitscan pellets with per-component noise spread, melee in a 60-degree cone, magazine and reload.
 * The client predicts cooldown and ammo for responsiveness; the server re-traces with the same
 * random seed and is the only one that applies damage.
 * Rockets, grenades, crossbow bolts and flares are real projectiles (ALDSProjectile); every other weapon is hitscan.
 * Effects (muzzle flash, tracers, impacts, casings) come from ULDSWeaponFX and are only spawned for the local shooter.
 */
UCLASS(ClassGroup = (LDS), meta = (BlueprintSpawnableComponent))
class LATTERDAYSAINTS_API ULDSWeaponComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULDSWeaponComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// Input (local player)
	void StartFire();
	void StopFire();
	void StartAim();
	void StopAim();
	void Reload();
	void SelectSlot(int32 Index);
	void CycleWeapon(int32 Direction);

	UFUNCTION(BlueprintPure, Category = "Weapon")
	const FLDSWeaponRow& GetCurrentRow() const;

	UFUNCTION(BlueprintPure, Category = "Weapon")
	FLDSCarriedWeapon GetCurrentWeapon() const;

	UFUNCTION(BlueprintPure, Category = "Weapon")
	bool IsAiming() const { return bAiming; }

	/** Weapons safe (the scenic walks): blocks fire, aim and reload, and lets go of the trigger and the sights. */
	UFUNCTION(BlueprintCallable, Category = "Weapon")
	void SetWeaponsSafe(bool bSafe);

	UFUNCTION(BlueprintPure, Category = "Weapon")
	bool AreWeaponsSafe() const { return bWeaponsSafe; }

	UFUNCTION(BlueprintPure, Category = "Weapon")
	bool IsReloading() const { return ReloadTimeLeft > 0.f; }

	/** Seconds until the next shot is allowed (local prediction). */
	UFUNCTION(BlueprintPure, Category = "Weapon")
	float GetCooldownRemaining() const { return Cooldown; }

	/** True if this key is in any slot right now (the live record; follows `LDSWeapon give`). */
	UFUNCTION(BlueprintPure, Category = "Weapon")
	bool HasWeapon(FName Key) const;

	/** Rounds the current weapon holds: the table's magazine x Kola x forge. */
	UFUNCTION(BlueprintPure, Category = "Weapon")
	int32 GetMagazineSize() const;

	/**
	 * The gunsmith's attachments, in one place: the product of one stat over the attachments fitted to a weapon (chosen in the
	 * gunsmith and unlocked by that weapon's forge level). Damage, spread, rate, magazine, reload, range, reach and zoom all ask this.
	 */
	float GetAttachmentMultiplier(FName Key, ELDSAttStat Stat) const;
	float GetAttachmentMultiplier(ELDSAttStat Stat) const;
	TArray<FName> GetFittedAttachments(FName Key) const;
	/** Aiming through a scope: the weapon is a scoped one by default, or has the telescopic sight fitted. */
	bool IsScopedWeapon() const;

	/** The carried weapons (main, side arm, blade) and which is in hand, for the gunsmith. */
	const TArray<FLDSCarriedWeapon>& GetKit() const { return Kit; }
	int32 GetCurrentIndex() const { return CurrentIndex; }
	/** A weapon's table row by key (null if unknown). */
	const FLDSWeaponRow* GetRow(FName Key) const { return FindRow(Key); }

	/** Spare rounds for the current weapon. The browser game has unlimited reserves, so this is -1 (unlimited). */
	UFUNCTION(BlueprintPure, Category = "Weapon")
	int32 GetReserveAmmo() const { return -1; }

	/** Server: report a landed hit from something this weapon fired (projectiles): broadcasts OnHit and awards points. */
	void ReportHit(AActor* Target, float Damage, FGameplayTag Zone, bool bKilled, const FVector& Location);

	// Server: replace the weapon in a slot (wall buy, serpent's egg).
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Weapon")
	void GiveWeapon(FName Key);

	/** Server: back to the starting kit (carbine, ray pistol, knife) at full magazines, as at the start of a match. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Weapon")
	void ResetLoadout();

	/** Server: carry only this weapon, at a full magazine (the gun game's ladder: no other slot to swap to). */
	void SetSoleWeapon(FName Key);
	/** Map travel (Game/LDSTravel): put back the guns, their ammo and the selected slot carried over from the other map. Server. */
	void RestoreKit(const TArray<FLDSCarriedWeapon>& InKit, int32 InIndex);

	// Local events for the shooter's own view model, sounds and HUD.
	UPROPERTY(BlueprintAssignable) FLDSWeaponFired OnFired;
	UPROPERTY(BlueprintAssignable) FLDSReloadStarted OnReloadStarted;
	UPROPERTY(BlueprintAssignable) FLDSWeaponHit OnHit;
	UPROPERTY(BlueprintAssignable) FLDSWeaponHitDetailed OnHitDetailed;
	UPROPERTY(BlueprintAssignable) FLDSWeaponImpact OnImpact;

protected:
	UPROPERTY(EditDefaultsOnly, Category = "Weapon")
	TSoftObjectPtr<UDataTable> WeaponTable;

	// Default loadout from the browser game: M4A1, ray pistol, combat knife.
	UPROPERTY(EditDefaultsOnly, Category = "Weapon")
	TArray<FName> DefaultLoadout = { TEXT("carbine"), TEXT("ray"), TEXT("claw") };

	UPROPERTY(ReplicatedUsing = OnRep_Kit)
	TArray<FLDSCarriedWeapon> Kit;

	UPROPERTY(Replicated)
	int32 CurrentIndex = 0;

	UPROPERTY(Replicated)
	bool bAiming = false;
	bool bWeaponsSafe = false;

	UFUNCTION()
	void OnRep_Kit();

private:
	UFUNCTION(Server, Reliable)
	void ServerFire(FVector_NetQuantize Origin, FVector_NetQuantizeNormal Aim, int32 Seed, bool bMoving);
	UFUNCTION(Server, Reliable)
	void ServerReload();
	UFUNCTION(Server, Reliable)
	void ServerSelectSlot(int32 Index);
	UFUNCTION(Server, Unreliable)
	void ServerSetAiming(bool bNewAiming);
	// Server -> everyone but the shooter: tracers, impacts and the shot's sound, from the same seed the server resolved the shot with.
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastShotFx(FVector_NetQuantize Origin, FVector_NetQuantizeNormal Aim, int32 Seed, float MoveFactor);
	// Server -> the shooter: a landed hit, for hit markers and the HUD (the delegates only fire on the machine that owns the weapon).
	UFUNCTION(Client, Unreliable)
	void ClientHit(AActor* Target, float Damage, FGameplayTag Zone, bool bKilled, FVector_NetQuantize Location);
	bool OwnerDown() const;

	bool CanFire() const;
	bool InfiniteMagazine() const;
	void FireOnce();
	void TraceShot(const FLDSWeaponRow& Row, const FVector& Origin, const FVector& Aim, int32 Seed, float MoveFactor, bool bApplyDamage, bool bCosmetic, bool bRemoteView = false);
	bool SpawnProjectile(const FLDSWeaponRow& Row, const FVector& Origin, const FVector& Aim);
	void PlayLocalFireFx(const FLDSWeaponRow& Row, FName Key, const FVector& Origin, const FVector& Aim);
	void EjectCasingNow(const FLDSWeaponRow& Row, FName Key);
	ULDSMuzzleFlash* GetFlash();
	float MoveFactorNow() const;
	ULDSShopComponent* GetShop() const;
	int32 MagazineFor(const FLDSWeaponRow& Row, FName Key) const;
	float DamageMultiplierFor(const FLDSWeaponRow& Row, FName Key) const;
	float ReloadTimeFor(const FLDSWeaponRow& Row) const;
	void MeleeSwing(const FLDSWeaponRow& Row, const FVector& Origin, const FVector& Aim, bool bApplyDamage);
	void FinishReload();
	void PlayReloadSounds(const FLDSWeaponRow& Row);
	void SetFireLoop(FName LoopName);
	float ComputeSpread(const FLDSWeaponRow& Row, float MoveFactor) const;
	void GetView(FVector& Origin, FVector& Aim) const;
	void ApplyFov(float DeltaTime);
	void ApplyRecoil(const FLDSWeaponRow& Row);
	void UpdateRecoil(float DeltaTime);
	const FLDSWeaponRow* FindRow(FName Key) const;

	UPROPERTY(Transient)
	TObjectPtr<UDataTable> LoadedTable;

	bool bTriggerHeld = false;
	bool bFiredThisPress = false;
	float Cooldown = 0.f;
	float ReloadTimeLeft = 0.f;
	float BaseFov = 90.f;
	float LastServerFireTime = -1.f;
	bool bDryPlayed = false;
	// Camera recoil (degrees): what the shots have climbed and not yet recovered, the controller pitch last frame, and the burst's shot count.
	float RecoilPitch = 0.f;
	float RecoilYaw = 0.f;
	float LastShotAt = -10.f;
	int32 BurstShots = 0;
	float LastCtrlPitch = 0.f;
	bool bHaveCtrlPitch = false;

	UPROPERTY(Transient)
	TObjectPtr<ULDSMuzzleFlash> Flash;

	UPROPERTY(Transient)
	TObjectPtr<class UAudioComponent> FireLoop;   // minigun and flamethrower: one looping sound while the trigger is held
	FName FireLoopName;
};
