#include "Abilities/LDSAttributeSet.h"

#include "GameplayEffectExtension.h"
#include "Net/UnrealNetwork.h"

ULDSAttributeSet::ULDSAttributeSet()
{
	InitHealth(100.f);
	InitMaxHealth(100.f);
	InitDamageTakenMultiplier(1.f);
	InitIncomingDamage(0.f);
}

void ULDSAttributeSet::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION_NOTIFY(ULDSAttributeSet, Health, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(ULDSAttributeSet, MaxHealth, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(ULDSAttributeSet, DamageTakenMultiplier, COND_None, REPNOTIFY_Always);
}

void ULDSAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);
	if (Attribute == GetHealthAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxHealth());
	}
	else if (Attribute == GetMaxHealthAttribute())
	{
		NewValue = FMath::Max(NewValue, 1.f);
	}
	else if (Attribute == GetDamageTakenMultiplierAttribute())
	{
		NewValue = FMath::Max(NewValue, 0.f);
	}
}

void ULDSAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);

	if (Data.EvaluatedData.Attribute == GetIncomingDamageAttribute())
	{
		const float Raw = GetIncomingDamage();
		SetIncomingDamage(0.f);
		if (Raw <= 0.f || bDead)
		{
			return;
		}
		const float Final = Raw * GetDamageTakenMultiplier();
		SetHealth(FMath::Clamp(GetHealth() - Final, 0.f, GetMaxHealth()));

		if (GetHealth() <= 0.f)
		{
			bDead = true;
			AActor* Instigator = Data.EffectSpec.GetContext().GetOriginalInstigator();
			OnDeath.Broadcast(GetOwningActor(), Instigator, Final);
		}
	}
	else if (Data.EvaluatedData.Attribute == GetHealthAttribute())
	{
		SetHealth(FMath::Clamp(GetHealth(), 0.f, GetMaxHealth()));
		if (GetHealth() > 0.f)
		{
			bDead = false; // healed or revived
		}
	}
}

void ULDSAttributeSet::OnRep_Health(const FGameplayAttributeData& Old)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(ULDSAttributeSet, Health, Old);
}

void ULDSAttributeSet::OnRep_MaxHealth(const FGameplayAttributeData& Old)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(ULDSAttributeSet, MaxHealth, Old);
}

void ULDSAttributeSet::OnRep_DamageTaken(const FGameplayAttributeData& Old)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(ULDSAttributeSet, DamageTakenMultiplier, Old);
}
