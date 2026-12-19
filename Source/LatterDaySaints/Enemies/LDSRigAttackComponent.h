#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LDSRigAttackComponent.generated.h"

class ALDSFireball;

UENUM(BlueprintType)
enum class ELDSRigAttack : uint8
{
	Shockwave,
	Strike,
	Fireballs,
};

USTRUCT()
struct FLDSRigShockwave
{
	GENERATED_BODY()

	FVector Centre = FVector::ZeroVector;
	float Radius = 0.f;
	TSet<TWeakObjectPtr<AActor>> AlreadyHit;
};

USTRUCT()
struct FLDSRigStrike
{
	GENERATED_BODY()

	FVector Location = FVector::ZeroVector;
	float TimeLeft = 0.f;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLDSRigAttackStarted, ELDSRigAttack, Attack);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLDSRigStrikeMarked, FVector, Location, float, WarningSeconds);

/**
 * The Rig's attacks, run on the server. Numbers from the browser game (Data/enemies.json, _rules.rig)
 * with two fixes:
 *  1. The Rig was flagged as a ranged attacker but its fireballs never fired (the shockwave branch
 *     always ran first). The fireball volley is now the third attack of its cycle:
 *     shockwave -> strike -> fireballs -> shockwave ...
 *  2. The strike's radius and damage were hard-coded; every value is now an editable property.
 * Below FrenzyHealthFraction it attacks faster, its strike warning shortens, it marks one strike per
 * player and its volley grows.
 * Requires an ability system with ULDSAttributeSet on the owner (for the frenzy check).
 */
UCLASS(ClassGroup = (LDS), meta = (BlueprintSpawnableComponent))
class LATTERDAYSAINTS_API ULDSRigAttackComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULDSRigAttackComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UFUNCTION(BlueprintPure, Category = "Rig")
	bool IsFrenzied() const;

	/** Server: start this attack now, outside the cycle (used by the test console command). */
	void TriggerAttack(ELDSRigAttack Attack);

	UPROPERTY(BlueprintAssignable) FLDSRigAttackStarted OnAttackStarted;
	UPROPERTY(BlueprintAssignable) FLDSRigStrikeMarked OnStrikeMarked;

	// --- timing (seconds) ---
	UPROPERTY(EditAnywhere, Category = "Rig") float AttackCooldown = 4.4f;
	UPROPERTY(EditAnywhere, Category = "Rig") float FrenzyHealthFraction = 0.45f;
	UPROPERTY(EditAnywhere, Category = "Rig") float FrenzyCooldownMultiplier = 0.82f;

	// --- shockwave ring: jump it ---
	UPROPERTY(EditAnywhere, Category = "Rig|Shockwave") float ShockwaveDamage = 24.f;
	UPROPERTY(EditAnywhere, Category = "Rig|Shockwave") float ShockwaveStartRadius = 40.f;    // cm
	UPROPERTY(EditAnywhere, Category = "Rig|Shockwave") float ShockwaveSpeed = 1300.f;        // cm/s
	UPROPERTY(EditAnywhere, Category = "Rig|Shockwave") float ShockwaveMaxRadius = 6600.f;    // cm
	UPROPERTY(EditAnywhere, Category = "Rig|Shockwave") float ShockwaveBand = 60.f;           // cm either side
	UPROPERTY(EditAnywhere, Category = "Rig|Shockwave") float ShockwaveJumpClearance = 28.f;  // cm above the ground

	// --- marked ground strike: get out of the circle ---
	UPROPERTY(EditAnywhere, Category = "Rig|Strike") float StrikeDamage = 32.f;
	UPROPERTY(EditAnywhere, Category = "Rig|Strike") float StrikeRadius = 335.f;              // cm
	UPROPERTY(EditAnywhere, Category = "Rig|Strike") float StrikeVerticalTolerance = 250.f;   // cm
	UPROPERTY(EditAnywhere, Category = "Rig|Strike") float StrikeWarning = 1.7f;
	UPROPERTY(EditAnywhere, Category = "Rig|Strike") float StrikeWarningFrenzied = 1.4f;
	UPROPERTY(EditAnywhere, Category = "Rig|Strike") int32 MaxActiveStrikes = 8;

	// --- fireball volley (new: the browser game's dead ranged flag) ---
	UPROPERTY(EditAnywhere, Category = "Rig|Fireballs") TSubclassOf<ALDSFireball> FireballClass;
	UPROPERTY(EditAnywhere, Category = "Rig|Fireballs") float FireballDamage = 14.f;          // a wisp's bolt
	UPROPERTY(EditAnywhere, Category = "Rig|Fireballs") float FireballSpeed = 950.f;          // cm/s, as the wisp's
	UPROPERTY(EditAnywhere, Category = "Rig|Fireballs") float FireballBurnDps = 6.f;
	UPROPERTY(EditAnywhere, Category = "Rig|Fireballs") float FireballBurnDuration = 1.5f;
	UPROPERTY(EditAnywhere, Category = "Rig|Fireballs") int32 FireballsPerVolley = 3;
	UPROPERTY(EditAnywhere, Category = "Rig|Fireballs") int32 FireballsPerVolleyFrenzied = 5;
	UPROPERTY(EditAnywhere, Category = "Rig|Fireballs") float FireballSpreadDegrees = 9.f;
	UPROPERTY(EditAnywhere, Category = "Rig|Fireballs") float FireballInterval = 0.18f;
	UPROPERTY(EditAnywhere, Category = "Rig|Fireballs") FName FireballSocket = TEXT("eye_l");   // a socket, or a scene component of this name (the _l/_r pair alternates)

	// The Rig only damages players.
	UPROPERTY(EditAnywhere, Category = "Rig") float TargetSearchRadius = 8000.f;

private:
	void StartAttack();
	void StartShockwave();
	void StartStrikes();
	void StartVolley();
	void TickShockwaves(float DeltaTime);
	void TickStrikes(float DeltaTime);
	void TickVolley(float DeltaTime);
	void GetTargets(TArray<APawn*>& Out) const;
	static bool IsAirborne(const APawn* Pawn, float Clearance);

	TArray<FLDSRigShockwave> Shockwaves;
	TArray<FLDSRigStrike> Strikes;

	int32 AttackIndex = 0;
	float NextAttackIn = 3.f;
	int32 VolleyLeft = 0;
	float VolleyTimer = 0.f;
	TWeakObjectPtr<APawn> VolleyTarget;
};
