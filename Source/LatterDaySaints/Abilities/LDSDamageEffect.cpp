#include "Abilities/LDSDamageEffect.h"

#include "Abilities/LDSAttributeSet.h"
#include "Abilities/LDSGameplayTags.h"

ULDSDamageEffect::ULDSDamageEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;

	FSetByCallerFloat SetByCaller;
	SetByCaller.DataTag = LDSTags::Data_Damage;

	FGameplayModifierInfo Mod;
	Mod.Attribute = ULDSAttributeSet::GetIncomingDamageAttribute();
	Mod.ModifierOp = EGameplayModOp::Additive;
	Mod.ModifierMagnitude = FGameplayEffectModifierMagnitude(SetByCaller);
	Modifiers.Add(Mod);
}
