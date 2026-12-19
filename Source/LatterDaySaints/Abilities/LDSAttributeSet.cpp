#include "Abilities/LDSAttributeSet.h"

#include "GameplayEffectExtension.h"
#include "Net/UnrealNetwork.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "UI/LDSHUDSubsystem.h"
#include "World/LDSShopComponent.h"

namespace
{
	/** The shop of the player this attribute set belongs to (owner is the pawn or the player state); null for enemies. */
	ULDSShopComponent* ShopOf(AActor* Owner)
	{
		if (const APawn* Pawn = Cast<APawn>(Owner))
		{
			return Pawn->GetPlayerState() ? ULDSShopComponent::Get(Pawn->GetPlayerState()) : nullptr;
		}
		if (const APlayerState* PS = Cast<APlayerState>(Owner))
		{
			return ULDSShopComponent::Get(PS);
		}
		return nullptr;
	}
}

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
		ULDSShopComponent* Shop = ShopOf(GetOwningActor());
		const float Final = Raw * GetDamageTakenMultiplier() * (Shop ? Shop->GetDamageTakenMultiplier() : 1.f);
		if (Shop) { UE_LOG(LogTemp, Log, TEXT("LDSTMP: player damage raw %.1f final %.1f hp %.1f"), Raw, Final, GetHealth()); } // TMPLOG
		SetHealth(FMath::Clamp(GetHealth() - Final, 0.f, GetMaxHealth()));

		if (GetHealth() <= 0.f && Shop && Shop->ConsumeSecondLife())
		{
			// the heart relic: the fall is undone (browser: hp = 50, "A second life / The relic is spent")
			SetHealth(FMath::Min(50.f, GetMaxHealth()));
			UE_LOG(LogTemp, Log, TEXT("LDSMod: second life consumed, health restored to %.0f"), GetHealth());
			const APawn* Pawn = Cast<APawn>(GetOwningActor());
			if (!Pawn)
			{
				if (const APlayerState* PS = Cast<APlayerState>(GetOwningActor())) { Pawn = PS->GetPawn(); }
			}
			if (APlayerController* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr)
			{
				ULDSHUDSubsystem::ShowCaption(PC, FText::FromString(TEXT("A second life")), FText::FromString(TEXT("The relic is spent")), 3.f);
			}
		}
		else if (GetHealth() <= 0.f)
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
