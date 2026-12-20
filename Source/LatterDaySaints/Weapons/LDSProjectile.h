#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "LDSProjectile.generated.h"

class ULDSWeaponComponent;
class UPointLightComponent;
class UStaticMeshComponent;
class UAudioComponent;
struct FLDSWeaponRow;

UENUM(BlueprintType)
enum class ELDSProjectileKind : uint8
{
	Rocket,    // flies straight, radial damage on contact, smoke trail
	Grenade,   // lobbed, bounces, short fuse after the first bounce (or contact with a body)
	Bolt,      // crossbow: fast, slight drop, pins into what it hits
	Flare      // flare pistol: glowing, burns what it hits
};

/**
 * A weapon projectile. The server owns the hit and the damage; every machine integrates the same flight from the same launch
 * state for the visuals (no movement replication), and the detonation is replicated so every client plays the explosion at the
 * server's point. Flight tests the Visibility channel exactly like the hitscan weapons, so enemy hit zones (bones) work for bolts.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSProjectile : public AActor
{
	GENERATED_BODY()

public:
	ALDSProjectile();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Which projectile, if any, a weapon fires. */
	static bool KindForWeapon(FName Key, const FLDSWeaponRow& Row, ELDSProjectileKind& OutKind);

	/** Server: spawns and launches one. Dir is a unit vector. */
	static ALDSProjectile* Launch(UWorld* World, ELDSProjectileKind Kind, const FVector& Origin, const FVector& Dir,
		APawn* Shooter, ULDSWeaponComponent* Weapon, const FLDSWeaponRow& Row);

	/**
	 * Server: damage every ability-system actor within RadiusCm of Center that the blast can see, linearly down to nothing at the
	 * edge (the browser's fall-off). Instigator takes SelfScale of it. Returns the number of actors hurt.
	 */
	static int32 RadialDamage(UWorld* World, AActor* Instigator, AActor* Causer, const FVector& Center, float RadiusCm, float Damage,
		FGameplayTag DamageType, float SelfScale, ULDSWeaponComponent* Report);

protected:
	UPROPERTY(Replicated) ELDSProjectileKind Kind = ELDSProjectileKind::Rocket;
	UPROPERTY(Replicated) FVector_NetQuantize100 LaunchVelocity = FVector::ZeroVector;
	UPROPERTY(Replicated) float SplashCm = 0.f;
	UPROPERTY(ReplicatedUsing = OnRep_Detonated) bool bDetonated = false;
	UPROPERTY(Replicated) FVector_NetQuantize100 DetonationPoint = FVector::ZeroVector;
	UPROPERTY(Replicated) FVector_NetQuantizeNormal DetonationNormal = FVector::UpVector;

	UFUNCTION() void OnRep_Detonated();

private:
	void BuildVisuals();
	UStaticMeshComponent* AddPart(const TCHAR* MeshPath, const FVector& Loc, const FRotator& Rot, const FVector& Scale, const FLinearColor& Color, float Metallic, float Roughness, const FLinearColor& Emissive = FLinearColor::Black);
	void Trail(float Dt);
	void Step(float Dt);
	void OnHitSurface(const FHitResult& Hit);
	void Detonate(const FVector& Where, const FVector& Normal);
	void PlayDetonationFx();
	void Freeze();

	// server-side damage settings
	float Damage = 0.f;
	float HeadMultiplier = 2.f;
	float BurnDps = 0.f;
	float BurnDuration = 0.f;
	float GravityCmS2 = 0.f;
	float FuseAfterBounce = 0.6f;
	int32 Bounces = 0;
	float FuseLeft = -1.f;
	float Age = 0.f;
	float TrailAcc = 0.f;
	bool bFrozen = false;
	bool bPinned = false;
	FVector Velocity = FVector::ZeroVector;
	FName WeaponKey;
	TWeakObjectPtr<ULDSWeaponComponent> Weapon;
	TWeakObjectPtr<APawn> Shooter;

	UPROPERTY(Transient) TObjectPtr<USceneComponent> Visual;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> Glow;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Parts;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> FlightLoop;   // the rocket's burning loop; faded out at the blast
	void StopFlightLoop();
};
