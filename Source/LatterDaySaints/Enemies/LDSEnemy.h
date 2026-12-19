#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Character.h"
#include "LDSEnemy.generated.h"

class UAbilitySystemComponent;
class UAnimSequenceBase;
class ULDSAttributeSet;
class UPointLightComponent;
class USkeletalMeshComponent;

DECLARE_MULTICAST_DELEGATE_OneParam(FLDSEnemyDied, class ALDSEnemy* /*Enemy*/);

/**
 * The Zouave shambler, ported from the browser game's MOBS.shambler and its step code (main.js ~7940):
 * - 60 HP, scaled by the wave; walks at 1.7 m/s, a little faster each wave.
 * - Fires his musket out to 27 m (16 damage, about 4.8 s between shots, hit chance falling with range
 *   and the target's speed), needs a clear line to shoot, and moves up when he hasn't one.
 * - Inside 2.3 m he uses the bayonet (12 damage).
 * - Most stand and shoot once inside 13 m; about a third keep pressing in.
 * Server authoritative. Steers straight at the nearest living player; the capsule slides round trunks and walls.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSEnemy : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	ALDSEnemy();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual void Tick(float DeltaSeconds) override;

	/** Server: set the wave scaling before (or just after) BeginPlay. */
	void SetWave(int32 Wave);

	bool IsDead() const { return bDead; }

	FLDSEnemyDied OnEnemyDied;

	// Points to whoever lands the killing blow (the browser's bounty for a shambler).
	UPROPERTY(EditAnywhere, Category = "Enemy") int32 KillBounty = 60;

	UPROPERTY(EditAnywhere, Category = "Enemy") float BaseHealth = 60.f;
	UPROPERTY(EditAnywhere, Category = "Enemy") float BaseSpeed = 170.f;            // cm/s
	UPROPERTY(EditAnywhere, Category = "Enemy|Musket") float MusketDamage = 16.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Musket") float MusketCooldown = 4.8f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Musket") float MusketRange = 2700.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Musket") float HoldDistance = 1300.f;  // stands and shoots inside this
	UPROPERTY(EditAnywhere, Category = "Enemy|Bayonet") float StabDamage = 12.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Bayonet") float StabRange = 230.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Bayonet") float StabCooldown = 1.2f;

	// Animations (single-node playback). Left unset, the zouave clips from the browser import are used.
	UPROPERTY(EditAnywhere, Category = "Enemy|Anim") TSoftObjectPtr<UAnimSequenceBase> AnimRise;
	UPROPERTY(EditAnywhere, Category = "Enemy|Anim") TSoftObjectPtr<UAnimSequenceBase> AnimIdle;
	UPROPERTY(EditAnywhere, Category = "Enemy|Anim") TSoftObjectPtr<UAnimSequenceBase> AnimRun;
	UPROPERTY(EditAnywhere, Category = "Enemy|Anim") TSoftObjectPtr<UAnimSequenceBase> AnimAim;
	UPROPERTY(EditAnywhere, Category = "Enemy|Anim") TSoftObjectPtr<UAnimSequenceBase> AnimFire;
	UPROPERTY(EditAnywhere, Category = "Enemy|Anim") TSoftObjectPtr<UAnimSequenceBase> AnimStab;
	UPROPERTY(EditAnywhere, Category = "Enemy|Anim") TSoftObjectPtr<UAnimSequenceBase> AnimHit;
	UPROPERTY(EditAnywhere, Category = "Enemy|Anim") TSoftObjectPtr<UAnimSequenceBase> AnimDeathA;
	UPROPERTY(EditAnywhere, Category = "Enemy|Anim") TSoftObjectPtr<UAnimSequenceBase> AnimDeathB;
	// The run clip's own ground speed, so the feet don't slide.
	UPROPERTY(EditAnywhere, Category = "Enemy|Anim") float RunClipSpeed = 240.f;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "Enemy")
	TObjectPtr<UAbilitySystemComponent> AbilitySystem;

	UPROPERTY()
	TObjectPtr<ULDSAttributeSet> Attributes;

	UPROPERTY(VisibleAnywhere, Category = "Enemy")
	TObjectPtr<USkeletalMeshComponent> Hat;

	UPROPERTY(VisibleAnywhere, Category = "Enemy")
	TObjectPtr<UPointLightComponent> MuzzleFlash;

private:
	enum class EAnimState : uint8 { None, Rise, Idle, Run, Aim, OneShot, Dead };

	APawn* FindTarget(float& OutDist) const;
	void FireMusket(APawn* Target, float Dist);
	void Stab(APawn* Target);
	bool ClearLine(const FVector& From, const FVector& To, const AActor* Target) const;
	void HandleDeath(AActor* Victim, AActor* Killer, float Damage);
	void HandleHealthChanged(const struct FOnAttributeChangeData& Data);
	void PlayLoop(EAnimState State, UAnimSequenceBase* Anim, float Rate = 1.f);
	void PlayOnce(UAnimSequenceBase* Anim, float Rate = 1.f);

	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> Rise;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> Idle;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> Run;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> Aim;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> Fire;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> StabAnim;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> Hit;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> DeathA;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> DeathB;

	EAnimState AnimState = EAnimState::None;
	float BusyUntil = 0.f;      // a one-shot clip (rise, fire, stab, hit) is playing
	float NextAttack = 0.f;
	float BlindUntil = 0.f;     // no clear line: press in instead of standing
	float LastShot = -100.f;
	float FlashUntil = 0.f;
	float BornAt = 0.f;
	float SpeedScale = 1.f;
	float HealthScale = 1.f;
	bool bPresses = false;      // keeps closing in rather than holding at range
	bool bDead = false;
};
