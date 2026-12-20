#include "Combat/LDSCombatLibrary.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Abilities/LDSBurnEffect.h"
#include "Abilities/LDSDamageEffect.h"
#include "Abilities/LDSGameplayTags.h"
#include "Modes/LDSPvpDirector.h"
#include "Player/LDSCharacter.h"

namespace
{
	/** Player against player: only in a live duel or gun game (co-op has no friendly fire). Hurting yourself (your own rocket) is always allowed. */
	bool PlayerHitBlocked(const AActor* Instigator, const AActor* Target)
	{
		return Instigator && Target && Instigator != Target && Cast<ALDSCharacter>(Target) && Cast<ALDSCharacter>(Instigator)
			&& !ALDSPvpDirector::PlayersCanHurt(Target->GetWorld());
	}
}

FGameplayTag ULDSCombatLibrary::HitZoneFromBone(FName BoneName)
{
	const FString Bone = BoneName.ToString().ToLower();
	if (Bone.Contains(TEXT("eye")) || Bone.Contains(TEXT("weak")))
	{
		return LDSTags::HitZone_WeakPoint;
	}
	if (Bone.Contains(TEXT("head")) || Bone.Contains(TEXT("jaw")) || Bone.Contains(TEXT("skull")))
	{
		return LDSTags::HitZone_Head;
	}
	if (Bone.Contains(TEXT("neck")))
	{
		return LDSTags::HitZone_Neck;
	}
	if (Bone.Contains(TEXT("arm")) || Bone.Contains(TEXT("hand")) || Bone.Contains(TEXT("clavicle"))
		|| Bone.Contains(TEXT("shoulder")) || Bone.Contains(TEXT("elbow")) || Bone.Contains(TEXT("wrist")))
	{
		return LDSTags::HitZone_Arms;
	}
	if (Bone.Contains(TEXT("leg")) || Bone.Contains(TEXT("thigh")) || Bone.Contains(TEXT("calf"))
		|| Bone.Contains(TEXT("foot")) || Bone.Contains(TEXT("toe")) || Bone.Contains(TEXT("knee"))
		|| Bone.Contains(TEXT("shin")))
	{
		return LDSTags::HitZone_Legs;
	}
	return LDSTags::HitZone_Chest;
}

float ULDSCombatLibrary::HitZoneMultiplier(FGameplayTag Zone, float HeadMultiplierOverride)
{
	if (Zone == LDSTags::HitZone_Head)
	{
		return HeadMultiplierOverride > 0.f ? HeadMultiplierOverride : 2.f;
	}
	if (Zone == LDSTags::HitZone_Neck)
	{
		return 1.5f;
	}
	if (Zone == LDSTags::HitZone_Arms)
	{
		return 0.75f;
	}
	if (Zone == LDSTags::HitZone_Legs)
	{
		return 0.6f;
	}
	return 1.f; // chest, weak point (the Rig's eyes are its only damageable part)
}

bool ULDSCombatLibrary::ApplyDamage(AActor* Instigator, AActor* Causer, AActor* Target, float Damage,
	FGameplayTag DamageType, FGameplayTag Zone)
{
	if (!Target || !Target->HasAuthority() || Damage <= 0.f || PlayerHitBlocked(Instigator, Target))
	{
		return false;
	}
	UAbilitySystemComponent* TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
	if (!TargetASC || IsBlockedByArmour(Target, Zone))
	{
		return false;
	}

	FGameplayEffectContextHandle Context = TargetASC->MakeEffectContext();
	Context.AddInstigator(Instigator, Causer);

	FGameplayEffectSpec Spec(GetDefault<ULDSDamageEffect>(), Context, 1.f);
	Spec.SetSetByCallerMagnitude(LDSTags::Data_Damage, Damage);
	if (DamageType.IsValid())
	{
		Spec.AddDynamicAssetTag(DamageType);
	}
	if (Zone.IsValid())
	{
		Spec.AddDynamicAssetTag(Zone);
	}
	TargetASC->ApplyGameplayEffectSpecToSelf(Spec);
	return true;
}

bool ULDSCombatLibrary::IsBlockedByArmour(AActor* Target, FGameplayTag Zone)
{
	const UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
	return ASC && ASC->HasMatchingGameplayTag(LDSTags::State_Armoured) && Zone != LDSTags::HitZone_WeakPoint;
}

bool ULDSCombatLibrary::ApplyBurn(AActor* Instigator, AActor* Causer, AActor* Target, float DamagePerSecond, float Duration)
{
	if (!Target || !Target->HasAuthority() || DamagePerSecond <= 0.f || Duration <= 0.f || PlayerHitBlocked(Instigator, Target))
	{
		return false;
	}
	UAbilitySystemComponent* TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
	if (!TargetASC || TargetASC->HasMatchingGameplayTag(LDSTags::State_Armoured))
	{
		return false;   // the Rig's plating doesn't catch fire
	}

	FGameplayEffectContextHandle Context = TargetASC->MakeEffectContext();
	Context.AddInstigator(Instigator, Causer);

	FGameplayEffectSpec Spec(GetDefault<ULDSBurnEffect>(), Context, 1.f);
	Spec.SetSetByCallerMagnitude(LDSTags::Data_Damage, DamagePerSecond * ULDSBurnEffect::TickPeriod);
	Spec.SetSetByCallerMagnitude(LDSTags::Data_Duration, Duration);
	Spec.AddDynamicAssetTag(LDSTags::Damage_Fire);
	TargetASC->ApplyGameplayEffectSpecToSelf(Spec);
	return true;
}
