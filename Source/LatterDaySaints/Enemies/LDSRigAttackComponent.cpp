#include "Enemies/LDSRigAttackComponent.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Abilities/LDSAttributeSet.h"
#include "Abilities/LDSGameplayTags.h"
#include "Combat/LDSCombatLibrary.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Enemies/LDSFireball.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"

ULDSRigAttackComponent::ULDSRigAttackComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	FireballClass = ALDSFireball::StaticClass();
}

bool ULDSRigAttackComponent::IsFrenzied() const
{
	const UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(GetOwner());
	if (!ASC)
	{
		return false;
	}
	const float Health = ASC->GetNumericAttribute(ULDSAttributeSet::GetHealthAttribute());
	const float MaxHealth = ASC->GetNumericAttribute(ULDSAttributeSet::GetMaxHealthAttribute());
	return MaxHealth > 0.f && Health / MaxHealth < FrenzyHealthFraction;
}

void ULDSRigAttackComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!GetOwner()->HasAuthority())
	{
		return;
	}
	const UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(GetOwner());
	if (ASC && ASC->GetNumericAttribute(ULDSAttributeSet::GetHealthAttribute()) <= 0.f)
	{
		Shockwaves.Reset();
		Strikes.Reset();
		VolleyLeft = 0;
		return;   // dead machines don't strike
	}

	NextAttackIn -= DeltaTime;
	if (NextAttackIn <= 0.f)
	{
		StartAttack();
		NextAttackIn = AttackCooldown * (IsFrenzied() ? FrenzyCooldownMultiplier : 1.f);
	}
	TickShockwaves(DeltaTime);
	TickStrikes(DeltaTime);
	TickVolley(DeltaTime);
}

void ULDSRigAttackComponent::TriggerAttack(ELDSRigAttack Attack)
{
	switch (Attack)
	{
	case ELDSRigAttack::Shockwave: StartShockwave(); break;
	case ELDSRigAttack::Strike:    StartStrikes();   break;
	case ELDSRigAttack::Fireballs: StartVolley();    break;
	}
	OnAttackStarted.Broadcast(Attack);
}

void ULDSRigAttackComponent::StartAttack()
{
	static const ELDSRigAttack Cycle[] = { ELDSRigAttack::Shockwave, ELDSRigAttack::Strike, ELDSRigAttack::Fireballs };
	const ELDSRigAttack Attack = Cycle[AttackIndex % UE_ARRAY_COUNT(Cycle)];
	++AttackIndex;

	switch (Attack)
	{
	case ELDSRigAttack::Shockwave: StartShockwave(); break;
	case ELDSRigAttack::Strike:    StartStrikes();   break;
	case ELDSRigAttack::Fireballs: StartVolley();    break;
	}
	OnAttackStarted.Broadcast(Attack);
}

void ULDSRigAttackComponent::GetTargets(TArray<APawn*>& Out) const
{
	const FVector Here = GetOwner()->GetActorLocation();
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APawn* Pawn = It->Get() ? It->Get()->GetPawn() : nullptr;
		if (!Pawn || FVector::DistSquared(Pawn->GetActorLocation(), Here) > FMath::Square(TargetSearchRadius))
		{
			continue;
		}
		const UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Pawn);
		if (ASC && ASC->GetNumericAttribute(ULDSAttributeSet::GetHealthAttribute()) <= 0.f)
		{
			continue;
		}
		Out.Add(Pawn);
	}
	Out.Sort([&Here](const APawn& A, const APawn& B)
	{
		return FVector::DistSquared(A.GetActorLocation(), Here) < FVector::DistSquared(B.GetActorLocation(), Here);
	});
}

bool ULDSRigAttackComponent::IsAirborne(const APawn* Pawn, float Clearance)
{
	const ACharacter* Character = Cast<ACharacter>(Pawn);
	if (!Character || Character->GetCharacterMovement()->IsMovingOnGround())
	{
		return false;
	}
	const FVector Feet = Character->GetActorLocation()
		- FVector(0.f, 0.f, Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	FHitResult Ground;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LDSRigClearance), false, Character);
	if (!Pawn->GetWorld()->LineTraceSingleByChannel(Ground, Feet, Feet - FVector(0.f, 0.f, 500.f), ECC_Visibility, Params))
	{
		return true;
	}
	return Feet.Z - Ground.ImpactPoint.Z > Clearance;
}

// ------------------------------------------------------------------------------------- shockwave

void ULDSRigAttackComponent::StartShockwave()
{
	FLDSRigShockwave Wave;
	Wave.Centre = GetOwner()->GetActorLocation();
	Wave.Radius = ShockwaveStartRadius;
	Shockwaves.Add(MoveTemp(Wave));
}

void ULDSRigAttackComponent::TickShockwaves(float DeltaTime)
{
	if (Shockwaves.IsEmpty())
	{
		return;
	}
	TArray<APawn*> Targets;
	GetTargets(Targets);

	for (int32 i = Shockwaves.Num() - 1; i >= 0; --i)
	{
		FLDSRigShockwave& Wave = Shockwaves[i];
		Wave.Radius += ShockwaveSpeed * DeltaTime;
		if (Wave.Radius > ShockwaveMaxRadius)
		{
			Shockwaves.RemoveAtSwap(i);
			continue;
		}
		for (APawn* Pawn : Targets)
		{
			if (Wave.AlreadyHit.Contains(Pawn))
			{
				continue;
			}
			const float Dist = FVector::Dist2D(Pawn->GetActorLocation(), Wave.Centre);
			if (FMath::Abs(Dist - Wave.Radius) > ShockwaveBand)
			{
				continue;
			}
			Wave.AlreadyHit.Add(Pawn);   // one chance per ring: clear it or take it
			if (!IsAirborne(Pawn, ShockwaveJumpClearance))
			{
				ULDSCombatLibrary::ApplyDamage(GetOwner(), GetOwner(), Pawn, ShockwaveDamage,
					LDSTags::Damage_Explosive, LDSTags::HitZone_Legs);
			}
		}
	}
}

// ---------------------------------------------------------------------------------------- strike

void ULDSRigAttackComponent::StartStrikes()
{
	TArray<APawn*> Targets;
	GetTargets(Targets);
	if (Targets.IsEmpty())
	{
		return;
	}
	const bool bFrenzied = IsFrenzied();
	const float Warning = bFrenzied ? StrikeWarningFrenzied : StrikeWarning;
	const int32 Count = bFrenzied ? Targets.Num() : 1;   // frenzied: one mark under every player

	for (int32 i = 0; i < Count && Strikes.Num() < MaxActiveStrikes; ++i)
	{
		const APawn* Pawn = Targets[i];
		FVector At = Pawn->GetActorLocation();
		if (const ACharacter* Character = Cast<ACharacter>(Pawn))
		{
			At.Z -= Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		}
		Strikes.Add({ At, Warning });
		OnStrikeMarked.Broadcast(At, Warning);
	}
}

void ULDSRigAttackComponent::TickStrikes(float DeltaTime)
{
	for (int32 i = Strikes.Num() - 1; i >= 0; --i)
	{
		FLDSRigStrike& Strike = Strikes[i];
		Strike.TimeLeft -= DeltaTime;
		if (Strike.TimeLeft > 0.f)
		{
			continue;
		}
		TArray<APawn*> Targets;
		GetTargets(Targets);
		for (APawn* Pawn : Targets)
		{
			const FVector P = Pawn->GetActorLocation();
			if (FVector::Dist2D(P, Strike.Location) <= StrikeRadius
				&& FMath::Abs(P.Z - Strike.Location.Z) <= StrikeVerticalTolerance)
			{
				ULDSCombatLibrary::ApplyDamage(GetOwner(), GetOwner(), Pawn, StrikeDamage,
					LDSTags::Damage_Explosive, LDSTags::HitZone_Chest);
			}
		}
		Strikes.RemoveAtSwap(i);
	}
}

// ---------------------------------------------------------------------------------------- volley

void ULDSRigAttackComponent::StartVolley()
{
	TArray<APawn*> Targets;
	GetTargets(Targets);
	if (Targets.IsEmpty() || !FireballClass)
	{
		return;
	}
	VolleyTarget = Targets[0];
	VolleyLeft = IsFrenzied() ? FireballsPerVolleyFrenzied : FireballsPerVolley;
	VolleyTimer = 0.f;
}

void ULDSRigAttackComponent::TickVolley(float DeltaTime)
{
	if (VolleyLeft <= 0)
	{
		return;
	}
	VolleyTimer -= DeltaTime;
	if (VolleyTimer > 0.f)
	{
		return;
	}
	VolleyTimer = FireballInterval;
	--VolleyLeft;

	APawn* Target = VolleyTarget.Get();
	if (!Target)
	{
		VolleyLeft = 0;
		return;
	}

	FVector From = GetOwner()->GetActorLocation() + FVector(0.f, 0.f, 160.f);
	FString EyeName = FireballSocket.ToString();
	if ((VolleyLeft & 1) && EyeName.EndsWith(TEXT("_l")))
	{
		EyeName = EyeName.LeftChop(2) + TEXT("_r");   // alternate eyes
	}
	if (const USkeletalMeshComponent* Mesh = GetOwner()->FindComponentByClass<USkeletalMeshComponent>();
		Mesh && Mesh->DoesSocketExist(FName(*EyeName)))
	{
		From = Mesh->GetSocketLocation(FName(*EyeName));
	}
	else
	{
		TInlineComponentArray<USceneComponent*> Parts(GetOwner());
		for (const USceneComponent* Part : Parts)
		{
			if (Part->GetName() == EyeName)
			{
				From = Part->GetComponentLocation();
				break;
			}
		}
	}
	// Lead the target a little so strafing in a straight line doesn't dodge every bolt.
	const float Flight = FVector::Dist(From, Target->GetActorLocation()) / FireballSpeed;
	const FVector Aim = Target->GetActorLocation() + Target->GetVelocity() * Flight * 0.5f;
	FVector Dir = (Aim - From).GetSafeNormal();
	Dir = FMath::VRandCone(Dir, FMath::DegreesToRadians(FireballSpreadDegrees));

	FActorSpawnParameters Params;
	Params.Owner = GetOwner();
	Params.Instigator = Cast<APawn>(GetOwner());
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ALDSFireball* Ball = GetWorld()->SpawnActor<ALDSFireball>(FireballClass, From, Dir.Rotation(), Params))
	{
		Ball->Launch(Dir * FireballSpeed, FireballDamage, FireballBurnDps, FireballBurnDuration);
	}
}
