#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "AttributeSet.h"
#include "LDSAttributeSet.generated.h"

#define LDS_ATTRIBUTE_ACCESSORS(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_GETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_SETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_INITTER(PropertyName)

DECLARE_MULTICAST_DELEGATE_ThreeParams(FLDSOnDeath, AActor* /*Victim*/, AActor* /*Instigator*/, float /*FinalDamage*/);

/**
 * Health for players and monsters. Damage is a meta attribute: effects write to it and
 * PostGameplayEffectExecute turns it into health loss, so armour-like modifiers (the Fifteen relic,
 * difficulty scaling) can sit in one place.
 * Browser values: players 100 HP (175 with Tyler's Tonic); monsters per enemies.json.
 */
UCLASS()
class LATTERDAYSAINTS_API ULDSAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	ULDSAttributeSet();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Health, Category = "Health")
	FGameplayAttributeData Health;
	LDS_ATTRIBUTE_ACCESSORS(ULDSAttributeSet, Health)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxHealth, Category = "Health")
	FGameplayAttributeData MaxHealth;
	LDS_ATTRIBUTE_ACCESSORS(ULDSAttributeSet, MaxHealth)

	// Multiplier on incoming damage (difficulty, the Fifteen relic = 0.3).
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_DamageTaken, Category = "Health")
	FGameplayAttributeData DamageTakenMultiplier;
	LDS_ATTRIBUTE_ACCESSORS(ULDSAttributeSet, DamageTakenMultiplier)

	// Meta attribute, server only, never replicated.
	UPROPERTY(BlueprintReadOnly, Category = "Health")
	FGameplayAttributeData IncomingDamage;
	LDS_ATTRIBUTE_ACCESSORS(ULDSAttributeSet, IncomingDamage)

	FLDSOnDeath OnDeath;

	// bDead is server state; clients read it from the replicated health (0 is always down, a second life resets it before it counts).
	bool IsDead() const { return bDead || Health.GetCurrentValue() <= 0.f; }

	/** Server only. Back to full health and alive, for a respawn. */
	void Revive() { bDead = false; SetHealth(GetMaxHealth()); }

protected:
	UFUNCTION()
	void OnRep_Health(const FGameplayAttributeData& Old);
	UFUNCTION()
	void OnRep_MaxHealth(const FGameplayAttributeData& Old);
	UFUNCTION()
	void OnRep_DamageTaken(const FGameplayAttributeData& Old);

private:
	bool bDead = false;
};
