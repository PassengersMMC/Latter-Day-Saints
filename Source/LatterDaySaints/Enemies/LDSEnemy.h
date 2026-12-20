#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Character.h"
#include "GameplayTagContainer.h"
#include "Subsystems/WorldSubsystem.h"
#include "Enemies/LDSEnemyTypes.h"
#include "Audio/LDSSound.h"
#include "LDSEnemy.generated.h"

class UAbilitySystemComponent;
class ALDSBreach;
class UAnimSequenceBase;
class ULDSAttributeSet;
class USkeletalMeshComponent;
class UPointLightComponent;

DECLARE_MULTICAST_DELEGATE_OneParam(FLDSEnemyDied, class ALDSEnemy* /*Enemy*/);
/** As FLDSEnemyDied, with whoever landed the killing blow (may be null): for the kill feed. */
DECLARE_MULTICAST_DELEGATE_TwoParams(FLDSEnemyKilled, class ALDSEnemy* /*Enemy*/, AActor* /*Killer*/);

/**
 * The base of every ground enemy, after the browser's MOBS table and step code (main.js ~7920):
 * health through the ability system (scaled by the wave), a speed that grows with the wave, a rise out
 * of the ground, a single-node animation state machine, targeting of the nearest living player,
 * a generic wind-up-and-strike melee, a death and a bounty.
 *
 * Subclasses set their mesh and clips in the constructor (ConfigureBody, Anim* soft pointers), and change
 * behaviour by overriding Think() (called each tick on the server once the enemy has risen) and the
 * OnMeleeLanded()/OnDied() hooks. The Rig boss derives from this too: keep the public API below stable.
 * Server authoritative. Steers straight at its target; the capsule slides round trunks and walls.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSEnemy : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	ALDSEnemy();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server: set the wave scaling before (or just after) BeginPlay. */
	void SetWave(int32 Wave);

	UFUNCTION(BlueprintPure, Category = "Enemy")
	bool IsDead() const { return bDead; }
	ELDSEnemyType GetEnemyType() const { return EnemyType; }

	FLDSEnemyDied OnEnemyDied;
	FLDSEnemyKilled OnEnemyKilled;

	/** "Zouave", "Hound", "The Craftsman", "Ruffian", "Zouave captain"... for the kill feed. */
	UFUNCTION(BlueprintPure, Category = "Enemy")
	virtual FText GetDisplayName() const;

	// Points to whoever lands the killing blow.
	UPROPERTY(EditAnywhere, Category = "Enemy") int32 KillBounty = 60;

	UPROPERTY(EditAnywhere, Category = "Enemy") float BaseHealth = 60.f;
	UPROPERTY(EditAnywhere, Category = "Enemy") float BaseSpeed = 170.f;            // cm/s

	// Generic melee. Damage lands MeleeWindup after the swing starts, if the target is still within 1.3x the range.
	UPROPERTY(EditAnywhere, Category = "Enemy|Melee") float MeleeDamage = 10.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Melee") float MeleeRange = 150.f;      // centre to centre, cm
	UPROPERTY(EditAnywhere, Category = "Enemy|Melee") float MeleeCooldown = 1.5f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Melee") float MeleeWindup = 0.2f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Melee") float AttackPlayRate = 1.f;

	// Animations (single-node playback). Each subclass fills these in its constructor.
	UPROPERTY(EditAnywhere, Category = "Enemy|Anim") TSoftObjectPtr<UAnimSequenceBase> AnimRise;
	UPROPERTY(EditAnywhere, Category = "Enemy|Anim") TSoftObjectPtr<UAnimSequenceBase> AnimIdle;
	UPROPERTY(EditAnywhere, Category = "Enemy|Anim") TSoftObjectPtr<UAnimSequenceBase> AnimRun;
	UPROPERTY(EditAnywhere, Category = "Enemy|Anim") TSoftObjectPtr<UAnimSequenceBase> AnimWalk;
	UPROPERTY(EditAnywhere, Category = "Enemy|Anim") TSoftObjectPtr<UAnimSequenceBase> AnimHit;
	UPROPERTY(EditAnywhere, Category = "Enemy|Anim") TSoftObjectPtr<UAnimSequenceBase> AnimDeathA;
	UPROPERTY(EditAnywhere, Category = "Enemy|Anim") TSoftObjectPtr<UAnimSequenceBase> AnimDeathB;
	UPROPERTY(EditAnywhere, Category = "Enemy|Anim") TArray<TSoftObjectPtr<UAnimSequenceBase>> AnimAttacks;
	// The musket men's clips. Unused by the others; kept here so a subclass can clear them (the Rig does).
	UPROPERTY(EditAnywhere, Category = "Enemy|Anim") TSoftObjectPtr<UAnimSequenceBase> AnimAim;
	UPROPERTY(EditAnywhere, Category = "Enemy|Anim") TSoftObjectPtr<UAnimSequenceBase> AnimFire;
	UPROPERTY(EditAnywhere, Category = "Enemy|Anim") TSoftObjectPtr<UAnimSequenceBase> AnimStab;
	// The clips' own ground speeds (cm/s, as drawn: already scaled), so the feet don't slide.
	UPROPERTY(EditAnywhere, Category = "Enemy|Anim") float RunClipSpeed = 240.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Anim") float WalkClipSpeed = 0.f;      // 0: never use the walk clip

protected:
	enum class EAnimState : uint8 { None, Rise, Idle, Run, Walk, Aim, Attack, OneShot, Dead };

	virtual void BeginPlay() override;

	/** Server, every tick once risen and while a living target exists. Default: close in and use the generic melee. */
	virtual void Think(APawn* Target, float Dist, float Now, float DeltaSeconds);
	/** A melee swing's wind-up has run out. Default: damage the target if it is still close. */
	virtual void OnMeleeLanded(APawn* Target, bool bStillInRange);
	/** Choose the loop for the current movement. Default: walk or run by speed, else idle. */
	virtual void UpdateLocomotionAnim(float Now, float Dist);
	/** lds.enemy.Pose: 1 aim (if the type has one), 2 idle, 3 attack, 4 run, 5 walk. */
	virtual void ApplyTestPose(int32 Pose);
	virtual UAnimSequenceBase* PickAttackAnim() const;
	virtual void OnDied() {}
	virtual float ComputeHealthScale(int32 Wave) const { return 1.f + 0.04f * Wave; }
	virtual float FacingSpeed() const { return 6.f; }

	/** Constructor helper: the capsule, and a skeletal mesh standing in it (MeshScale applies to the mesh only). */
	void ConfigureBody(const TCHAR* MeshPath, float Radius, float HalfHeight, float MeshScale = 1.f);
	static TSoftObjectPtr<UAnimSequenceBase> AnimAsset(const TCHAR* Dir, const TCHAR* Name);

	/**
	 * Walk along Dir (2D) this tick, with the cheap navigation every ground enemy shares: it won't step off a
	 * ledge or into a gully (it turns to the side that has ground instead), and if it makes no progress for 3 s
	 * while trying to move, it sidesteps for 1.5 s. There is no navmesh yet (P9).
	 */
	void SteerAlong(const FVector& Dir, float Now);
	/** Seconds this enemy has been trying to move without getting anywhere. */
	float GetStuckTime() const { return StuckTime; }

	bool HasGroundAhead(const FVector& Dir) const;
	APawn* FindTarget(float& OutDist) const;
	static bool IsAlivePlayer(const APawn* Pawn);
	void BeginMelee(APawn* Target, float Now);
	void PlaySfx(ELDSEnemyEvent Event, float Volume = 1.f) const;
	/** PlaySfx here and on every client (an attack's cry: the server's event, not a cue relative to the local player). */
	void PlaySfxNet(ELDSEnemyEvent Event, float Volume = 1.f) const;
	void Hurt(APawn* Target, float Damage, FGameplayTag Type, FGameplayTag Zone) const;

	void PlayLoop(EAnimState State, UAnimSequenceBase* Anim, float Rate = 1.f);
	void PlayOnce(UAnimSequenceBase* Anim, float Rate = 1.f);
	bool IsBusy(float Now) const { return Now < BusyUntil; }
	bool IsRising(float Now) const { return Now - BornAt < RiseSeconds; }
	float BodyHalfHeight() const;

	UPROPERTY(VisibleAnywhere, Category = "Enemy")
	TObjectPtr<UAbilitySystemComponent> AbilitySystem;

	UPROPERTY()
	TObjectPtr<ULDSAttributeSet> Attributes;

	ELDSEnemyType EnemyType = ELDSEnemyType::Shambler;

	// The zouaves' fez (null on the others; the Rig checks it).
	UPROPERTY(VisibleAnywhere, Category = "Enemy")
	TObjectPtr<USkeletalMeshComponent> Hat;

	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> RiseClip;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> IdleClip;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> RunClip;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> WalkClip;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> HitClip;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> DeathAClip;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> DeathBClip;
	UPROPERTY(Transient) TArray<TObjectPtr<UAnimSequenceBase>> AttackClips;

	EAnimState AnimState = EAnimState::None;
	float BusyUntil = 0.f;      // a one-shot clip (rise, attack, hit) is playing
	float NextAttack = 0.f;
	float BornAt = 0.f;
	float RiseSeconds = 1.f;    // no movement or attacks until this long after birth
	float SpeedScale = 1.f;
	float HealthScale = 1.f;
	float BodyBaseZ = 0.f;      // the mesh's resting height relative to the capsule
	bool bSinkWhenRising = true; // no rise clip: come up out of the ground instead

	// Multiplayer: the server decides one-shot clips (rise, flinch, swing); clients play what they are told and derive loops from replicated velocity.
	UFUNCTION(NetMulticast, Unreliable) void MulticastPlayOnce(UAnimSequenceBase* Anim, float Rate);
	UFUNCTION(NetMulticast, Unreliable) void MulticastSfx(uint8 Event, float Volume);
	void DoPlayOnce(UAnimSequenceBase* Anim, float Rate);

private:
	UPROPERTY(ReplicatedUsing = OnRep_Dead) bool bDead = false;
	UPROPERTY(Replicated) uint8 DeathVariant = 0;
	UFUNCTION() void OnRep_Dead();
	void ApplyDeathVisuals();
	void HandleDeath(AActor* Victim, AActor* Killer, float Damage);
	void HandleHealthChanged(const struct FOnAttributeChangeData& Data);

	TWeakObjectPtr<APawn> PendingTarget;
	float PendingMeleeAt = 0.f;
	float LastHurtSound = -10.f;
	FVector StuckFrom = FVector::ZeroVector;
	float NextStuckCheck = 0.f;
	float StuckTime = 0.f;
	float SidestepUntil = 0.f;
	float SidestepSign = 1.f;

	// Navmesh path to the target (inside the NavMeshBoundsVolumes over the woods and the town); empty = steer straight.
	TArray<FVector> PathPoints;
	int32 PathIndex = 0;
	float NextPathAt = 0.f;
	FVector PathGoal = FVector::ZeroVector;
	FVector PathDirection(const FVector& Goal, float Now);
	bool bTriedMove = false;
	bool bAlerted = false;

	// Readability: a glow that builds through a swing's wind-up (the hit lands when it peaks), and a growl now and then
	// on the way in, louder the nearer it is. Both are local cosmetics: the wind-up itself is MeleeWindup.
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> TelegraphLight;
	float TelegraphFrom = 0.f;
	float TelegraphTo = 0.f;
	float NextApproachCue = 0.f;
	float NextHeavyStep = 0.f;
	void UpdateTelegraph(float Now);
	void UpdateApproachCues(float Now, float Dist, bool bRising);

	// The fort's gate (main.js gateStep ~6406): a ground, melee enemy that starts outside the wire makes for the nearest
	// breach, walks to its outside point, tears a plank every 1.25-1.75 s until it is open, then walks to the inside point
	// and chases normally. Flyers, the wisp and the Rig skip it; so does an enemy that starts inside, or whose prey is outside.
	enum class EGate : uint8 { Unchecked, ToOutside, Tearing, ToInside, Done };
	EGate Gate = EGate::Unchecked;
	TWeakObjectPtr<ALDSBreach> GateBreach;
	float NextTearAt = 0.f;
	float NextGateCheck = 0.f;
	float GateSince = 0.f;
	/** True while the gate logic owns movement this tick (Think is skipped). */
	bool TickGate(APawn* Target, float Now);
	bool UsesGate() const;

	// No progress toward the goal (target, or gate point) for 8 s: sidestep and log once.
	float BestGoalDist = 1e9f;
	float NoProgressTime = 0.f;
	bool bLoggedNoProgress = false;
public:
	/** Seconds without closing 80 cm on its goal while trying to move. */
	float GetNoProgressTime() const { return NoProgressTime; }
	bool IsGateBound() const { return Gate == EGate::ToOutside || Gate == EGate::Tearing || Gate == EGate::ToInside; }
protected:
	float CurrentGoalDist = 0.f;
};

/**
 * The navmesh that RuntimeGeneration=Dynamic builds at world start has no ground in it: the landscape and the streamed
 * sub-levels (woods, cover, town, fort) aren't registered with navigation yet, and nothing marks their tiles dirty when
 * they arrive. (Found with pie_nav.py: project_point_to_navigation fails everywhere in the woods until `RebuildNavigation`,
 * and succeeds everywhere after it.) So rebuild once after play begins and again, debounced, whenever a level is added.
 */
UCLASS()
class LATTERDAYSAINTS_API ULDSNavRebuild : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

private:
	void OnLevelAdded(ULevel* Level, UWorld* InWorld);
	void Schedule(float Delay);
	void Rebuild();

	FTimerHandle Timer;
	FDelegateHandle LevelAddedHandle;
	double LastBuildStart = 0.0;
	bool bWatching = false;
};
