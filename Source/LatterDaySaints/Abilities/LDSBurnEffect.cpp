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
	// StackingType is deprecated for direct access (5.7) and SetStackingType is editor-only, so a native
	// effect can't set it in a packaged game any other way. TODO: move burn to a GE asset before UE 6.
	PRAGMA_DISABLE_DEPRECATION_WARNINGS
	StackingType = EGameplayEffectStackingType::AggregateByTarget;
	PRAGMA_ENABLE_DEPRECATION_WARNINGS
	StackLimitCount = 1;
	StackDurationRefreshPolicy = EGameplayEffectStackingDurationPolicy::RefreshOnSuccessfulApplication;
	StackPeriodResetPolicy = EGameplayEffectStackingPeriodPolicy::NeverReset;

	FInheritedTagContainer Granted;
	Granted.AddTag(LDSTags::State_Burning);
	// GE components must be default subobjects when created in a constructor (FindOrAddComponent uses NewObject).
	UTargetTagsGameplayEffectComponent* TargetTags =
		CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(TEXT("TargetTags"));
	GEComponents.Add(TargetTags);
	TargetTags->SetAndApplyTargetTagChanges(Granted);
}
