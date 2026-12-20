#pragma once

#include "CoreMinimal.h"
#include "Enemies/LDSEnemy.h"
#include "LDSZouave.generated.h"

class UPointLightComponent;

/**
 * The Zouave shambler, ported from the browser game's MOBS.shambler and its step code (main.js ~7940):
 * - 60 HP, scaled by the wave; walks at 1.7 m/s, a little faster each wave.
 * - Fires his musket out to 27 m (16 damage, about 4.8 s between shots, hit chance falling with range
 *   and the target's speed), needs a clear line to shoot, and moves up when he hasn't one.
 * - Inside 2.3 m he uses the bayonet (12 damage).
 * - Most stand and shoot once inside 13 m; about a third keep pressing in.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSZouave : public ALDSEnemy
{
	GENERATED_BODY()

public:
	ALDSZouave();
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(EditAnywhere, Category = "Enemy|Musket") float MusketDamage = 16.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Musket") float MusketCooldown = 4.8f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Musket") float MusketRange = 2700.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Musket") float HoldDistance = 1300.f;  // stands and shoots outside this no more
	UPROPERTY(EditAnywhere, Category = "Enemy|Bayonet") float StabDamage = 12.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Bayonet") float StabRange = 230.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Bayonet") float StabCooldown = 1.2f;

protected:
	virtual void BeginPlay() override;
	virtual void Think(APawn* Target, float Dist, float Now, float DeltaSeconds) override;
	virtual void UpdateLocomotionAnim(float Now, float Dist) override;
	virtual void ApplyTestPose(int32 Pose) override;

	/** A hat, badge or blade that follows the body's pose. */
	USkeletalMeshComponent* AddAccessory(const FName& Name, const TCHAR* MeshPath);
	/** Constructor helper: swaps the fez for the officer's kepi, epaulettes and sword (and sash), at the officer's size. */
	void DressAsOfficer(float Scale, float Radius, float Height, bool bSash);

	UPROPERTY(VisibleAnywhere, Category = "Enemy")
	TObjectPtr<UPointLightComponent> MuzzleFlash;

	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> AimClip;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> FireClip;

	// The officers' extras; null on the plain soldier.
	UPROPERTY() TArray<TObjectPtr<USkeletalMeshComponent>> Accessories;

	UFUNCTION(NetMulticast, Unreliable) void MulticastMusket(FVector_NetQuantize Muzzle);

private:
	void FireMusket(APawn* Target, float Dist);
	void Stab(APawn* Target);
	bool ClearLine(const FVector& From, const FVector& To, const AActor* Target) const;

	float BlindUntil = 0.f;     // no clear line: press in instead of standing
	float LastShot = -100.f;
	float FlashUntil = 0.f;
	bool bPresses = false;      // keeps closing in rather than holding at range
};

/** The Zouave captain: 900 HP, 24 per ball, 22 per stab, kepi, epaulettes and sword; 1.14x a man. */
UCLASS()
class LATTERDAYSAINTS_API ALDSCaptain : public ALDSZouave
{
	GENERATED_BODY()
public:
	ALDSCaptain();
};

/** The Zouave colonel: 2,400 HP, 30 per ball, 30 per stab, as the captain plus a sash; 1.26x a man. */
UCLASS()
class LATTERDAYSAINTS_API ALDSColonel : public ALDSZouave
{
	GENERATED_BODY()
public:
	ALDSColonel();
};
