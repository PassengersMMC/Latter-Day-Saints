#pragma once

#include "CoreMinimal.h"
#include "Enemies/LDSEnemy.h"
#include "LDSCraftsman.generated.h"

class UStaticMeshComponent;

/**
 * The Craftsman (MOBS.brute): twice a man's height, 220 HP, 1.95 m/s, a fist of 16 every 1.6 s within 3 m.
 * His main weapon is the tape-measure lash (main.js LASH ~7647): from 4 to 9 m, with a clear line, he hunches
 * and his braces creak (the wind-up: leave his reach or his sight and they miss), then they whip out and coil
 * round your chest. He hauls you in a little, lifts you, and flings you about 10 m off to his right and back.
 * You land hard: 12 to 25 damage by the speed you hit the ground.
 * Server side: the victim is held by moving the pawn and ignoring its move input, then launched.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSCraftsman : public ALDSEnemy
{
	GENERATED_BODY()

public:
	ALDSCraftsman();
	virtual void Tick(float DeltaSeconds) override;

	// The browser's LASH table, in cm and seconds.
	UPROPERTY(EditAnywhere, Category = "Lash") float LashMin = 400.f;
	UPROPERTY(EditAnywhere, Category = "Lash") float LashMax = 900.f;
	UPROPERTY(EditAnywhere, Category = "Lash") float LashReach = 1000.f;    // a catch holds out to here
	UPROPERTY(EditAnywhere, Category = "Lash") float LashCooldown = 6.5f;
	UPROPERTY(EditAnywhere, Category = "Lash") float LashDuration = 1.9f;
	UPROPERTY(EditAnywhere, Category = "Lash") float LashOut = 0.5f;        // the braces leave the clips
	UPROPERTY(EditAnywhere, Category = "Lash") float LashCatch = 0.74f;     // the moment they either hold or miss
	UPROPERTY(EditAnywhere, Category = "Lash") float LashFlingAt = 1.18f;
	UPROPERTY(EditAnywhere, Category = "Lash") float LashHome = 1.52f;      // the braces are reeled in
	UPROPERTY(EditAnywhere, Category = "Lash") float FlingMin = 850.f;
	UPROPERTY(EditAnywhere, Category = "Lash") float FlingMax = 1100.f;
	UPROPERTY(EditAnywhere, Category = "Lash") float FlingHeight = 260.f;
	UPROPERTY(EditAnywhere, Category = "Lash") float LashHold = 100.f;      // how far he lifts you
	UPROPERTY(EditAnywhere, Category = "Lash") float LashNear = 260.f;      // he doesn't haul you closer than this

	UPROPERTY(EditAnywhere, Category = "Enemy|Anim") TSoftObjectPtr<UAnimSequenceBase> AnimLash;

	/** True while a victim is in his braces or in the air. */
	bool IsLashing() const { return LashPhase != ELashPhase::None; }

protected:
	virtual void BeginPlay() override;
	virtual void Think(APawn* Target, float Dist, float Now, float DeltaSeconds) override;
	virtual void OnMeleeLanded(APawn* Target, bool bStillInRange) override;
	virtual void OnDied() override;
	virtual float FacingSpeed() const override { return LashPhase != ELashPhase::None ? 12.f : 6.f; }

private:
	enum class ELashPhase : uint8 { None, Windup, Held, Retract };

	bool TryLash(APawn* Target, float Dist, float Now);
	void UpdateLash(float Now, float DeltaSeconds);
	void BeginHold(ACharacter* Victim);
	void Fling(ACharacter* Victim, float Now);
	void ReleaseHold(bool bSoft);
	void UpdateFlight(float Now);
	void EndFlight(bool bLanded, float Now);
	void SetTapes(float Alpha, const FVector& End);
	bool LineClear(const FVector& From, const FVector& To) const;
	float FreeRun(const FVector& From, const FVector& Dir, float Want) const;
	FVector Eye() const;

	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Tapes;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> Lash;

	ELashPhase LashPhase = ELashPhase::None;
	TWeakObjectPtr<ACharacter> LashVictim;
	float LashNext = 0.f;
	float LashRollAt = 0.f;
	float LashStartAt = 0.f;
	float RetractFrom = 0.f;
	float LossAt = 0.f;
	bool bLosOk = false;
	FVector LashAim = FVector::ZeroVector;
	FVector HeldFrom = FVector::ZeroVector;
	FVector HeldPull = FVector::ZeroVector;     // unit, from the victim toward him
	float HeldPullDist = 0.f;
	bool bHoldingInput = false;                 // we've bumped the victim's move-ignore count

	// The victim in the air, until they land.
	TWeakObjectPtr<ACharacter> FlyVictim;
	float FlyStart = 0.f;
	float FlyMaxFall = 0.f;
	float FlyHoriz = 0.f;
	bool bFlySoft = false;
};
