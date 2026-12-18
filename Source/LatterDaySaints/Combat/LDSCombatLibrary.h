#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "LDSCombatLibrary.generated.h"

/** Shared damage helpers. Everything that hurts something goes through ApplyDamage on the server. */
UCLASS()
class LATTERDAYSAINTS_API ULDSCombatLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Hit zone from a skeleton bone name (head, neck, spine/chest, arms, legs). */
	UFUNCTION(BlueprintPure, Category = "Combat")
	static FGameplayTag HitZoneFromBone(FName BoneName);

	/** Browser BODY table: head 2, neck 1.5, chest 1, arms 0.75, legs 0.6. */
	UFUNCTION(BlueprintPure, Category = "Combat")
	static float HitZoneMultiplier(FGameplayTag Zone, float HeadMultiplierOverride = 0.f);

	/**
	 * Server only. Applies Damage to Target's ability system as a ULDSDamageEffect.
	 * DamageType and Zone are added to the spec so listeners can react (hit markers, kill feed).
	 * Returns false when the target has no ability system or this isn't the server.
	 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Combat")
	static bool ApplyDamage(AActor* Instigator, AActor* Causer, AActor* Target, float Damage,
		FGameplayTag DamageType, FGameplayTag Zone);

	/**
	 * Server only. Sets Target alight: DamagePerSecond for Duration seconds, ticking every 0.25 s.
	 * A new burn on a burning target refreshes the duration (no stacking).
	 * The browser game's burn was visual only; this one hurts.
	 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Combat")
	static bool ApplyBurn(AActor* Instigator, AActor* Causer, AActor* Target, float DamagePerSecond, float Duration);

	/** True when the hit would be stopped by armour (State.Armoured and not a weak point). */
	UFUNCTION(BlueprintPure, Category = "Combat")
	static bool IsBlockedByArmour(AActor* Target, FGameplayTag Zone);
};
