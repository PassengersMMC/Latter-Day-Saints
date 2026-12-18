#include "Abilities/LDSBurnEffect.h"

#include "Abilities/LDSAttributeSet.h"
#include "Abilities/LDSGameplayTags.h"
#include "GameplayEffectComponents/TargetTagsGameplayEffectComponent.h"

ULDSBurnEffect::ULDSBurnEffect()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;

	FSetByCallerFloat DurationByCaller;
	DurationByCaller.DataTag = LDSTags::Data_Duration;
	DurationMagnitude = FGameplayEffectModifierMagnitude(DurationByCaller);

	Period = TickPeriod;
	bExecutePeriodicEffectOnApplication = false;

	FSetByCallerFloat DamageByCaller;
	DamageByCaller.DataTag = LDSTags::Data_Damage;
	FGameplayModifierInfo Mod;
	Mod.Attribute = ULDSAttributeSet::GetIncomingDamageAttribute();
	Mod.ModifierOp = EGameplayModOp::Additive;
	Mod.ModifierMagnitude = FGameplayEffectModifierMagnitude(DamageByCaller);
	Modifiers.Add(Mod);

	// One burn per target; re-igniting refreshes the timer but keeps the tick rhythm.
	StackingType = EGameplayEffectStackingType::AggregateByTarget;
	StackLimitCount = 1;
	StackDurationRefreshPolicy = EGameplayEffectStackingDurationPolicy::RefreshOnSuccessfulApplication;
	StackPeriodResetPolicy = EGameplayEffectStackingPeriodPolicy::NeverReset;

	FInheritedTagContainer Granted;
	Granted.AddTag(LDSTags::State_Burning);
	FindOrAddComponent<UTargetTagsGameplayEffectComponent>().SetAndApplyTargetTagChanges(Granted);
}
