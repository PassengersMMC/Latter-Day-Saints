#include "World/LDSShopComponent.h"

#include "AbilitySystemComponent.h"
#include "Abilities/LDSAttributeSet.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Game/LDSPlayerState.h"
#include "GameplayEffect.h"
#include "Net/UnrealNetwork.h"
#include "Audio/LDSSound.h"
#include "Combat/LDSCombatLibrary.h"
#include "Abilities/LDSGameplayTags.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Enemies/LDSEnemy.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "UI/LDSHUDSubsystem.h"

ULDSShopComponent::ULDSShopComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
	SlotOf.Add(TEXT("carbine"), TEXT("p"));
	SlotOf.Add(TEXT("ray"), TEXT("s"));
	SlotOf.Add(TEXT("claw"), TEXT("m"));
}

ULDSShopComponent* ULDSShopComponent::Get(const APlayerState* PS)
{
	return PS ? PS->FindComponentByClass<ULDSShopComponent>() : nullptr;
}

ULDSShopComponent* ULDSShopComponent::Get(const APawn* Pawn)
{
	return Pawn ? Get(Pawn->GetPlayerState()) : nullptr;
}

void ULDSShopComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULDSShopComponent, PerkBits);
	DOREPLIFETIME(ULDSShopComponent, Carried);
	DOREPLIFETIME(ULDSShopComponent, Forged);
	DOREPLIFETIME(ULDSShopComponent, ActiveRelic);
	DOREPLIFETIME(ULDSShopComponent, RelicUntil);
	DOREPLIFETIME(ULDSShopComponent, bSecondLife);
}

void ULDSShopComponent::GrantPerk(ELDSPerk Perk)
{
	if (!GetOwner()->HasAuthority() || HasPerk(Perk))
	{
		return;
	}
	PerkBits |= (1 << static_cast<uint8>(Perk));

	if (Perk == ELDSPerk::Tonic)
	{
		ALDSPlayerState* PS = Cast<ALDSPlayerState>(GetOwner());
		if (PS && PS->GetAbilitySystemComponent())
		{
			// An infinite effect that adds 75 max health (browser: 175 instead of 100).
			UGameplayEffect* GE = NewObject<UGameplayEffect>(GetTransientPackage(), TEXT("GE_TylersTonic"));
			GE->DurationPolicy = EGameplayEffectDurationType::Infinite;
			FGameplayModifierInfo Mod;
			Mod.Attribute = ULDSAttributeSet::GetMaxHealthAttribute();
			Mod.ModifierOp = EGameplayModOp::Additive;
			Mod.ModifierMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(75.f));
			GE->Modifiers.Add(Mod);
			UAbilitySystemComponent* ASC = PS->GetAbilitySystemComponent();
			TonicHandle = ASC->ApplyGameplayEffectToSelf(GE, 1.f, ASC->MakeEffectContext());
			PS->GetAbilitySystemComponent()->SetNumericAttributeBase(ULDSAttributeSet::GetHealthAttribute(), PS->GetAttributes()->GetMaxHealth());
		}
	}
}

void ULDSShopComponent::ResetPerks()
{
	if (!GetOwner()->HasAuthority())
	{
		return;
	}
	if (TonicHandle.IsValid())
	{
		if (ALDSPlayerState* PS = Cast<ALDSPlayerState>(GetOwner()))
		{
			PS->GetAbilitySystemComponent()->RemoveActiveGameplayEffect(TonicHandle);
		}
		TonicHandle.Invalidate();
	}
	PerkBits = 0;
	Forged.Reset();
	ActiveRelic = ELDSRelic::None;
	RelicUntil = 0.f;
	bSecondLife = false;
	Carried = { TEXT("carbine"), TEXT("ray"), TEXT("claw") };
}

void ULDSShopComponent::ExportState(uint8& OutPerkBits, TArray<FLDSForgeEntry>& OutForged, TArray<FName>& OutCarried, TMap<FName, FName>& OutSlotOf) const
{
	OutPerkBits = PerkBits;
	OutForged = Forged;
	OutCarried = Carried;
	OutSlotOf = SlotOf;
}

void ULDSShopComponent::ImportState(uint8 InPerkBits, const TArray<FLDSForgeEntry>& InForged, const TArray<FName>& InCarried, const TMap<FName, FName>& InSlotOf)
{
	if (!GetOwner()->HasAuthority())
	{
		return;
	}
	for (int32 i = 0; i < static_cast<int32>(ELDSPerk::Count); ++i)
	{
		if (InPerkBits & (1 << i)) { GrantPerk(static_cast<ELDSPerk>(i)); }   // the tonic's health effect is applied again
	}
	Forged = InForged;
	Carried = InCarried;
	SlotOf = InSlotOf;
}

void ULDSShopComponent::RecordWeapon(FName Key, FName Slot)
{
	if (!GetOwner()->HasAuthority())
	{
		return;
	}
	SlotOf.Add(Key, Slot);
	Carried.RemoveAll([&](const FName& K) { const FName* S = SlotOf.Find(K); return S && *S == Slot; });
	Carried.Add(Key);
}

void ULDSShopComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!GetOwner()->HasAuthority())
	{
		return;
	}
	if (RelicActive(ELDSRelic::Amber))
	{
		// Heart of amber keeps mending: 14 hp/s.
		if (ALDSPlayerState* APS = Cast<ALDSPlayerState>(GetOwner()))
		{
			ULDSAttributeSet* AA = APS->GetAttributes();
			if (AA && !AA->IsDead() && AA->GetHealth() > 0.f && AA->GetHealth() < AA->GetMaxHealth())
			{
				const float H = FMath::Min(AA->GetMaxHealth(), AA->GetHealth() + 14.f * DeltaTime);
				APS->GetAbilitySystemComponent()->SetNumericAttributeBase(ULDSAttributeSet::GetHealthAttribute(), H);
				APS->RegenLastHealth = H;
			}
		}
	}
	if (!HasPerk(ELDSPerk::Ale))
	{
		return;
	}
	// Acacia Ale: the director regenerates 12 hp/s after 4 s; with the ale it starts after 2 s and adds 12 more.
	ALDSPlayerState* PS = Cast<ALDSPlayerState>(GetOwner());
	ULDSAttributeSet* Attr = PS ? PS->GetAttributes() : nullptr;
	if (!Attr || Attr->IsDead() || Attr->GetHealth() <= 0.f)
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	if (Attr->GetHealth() < Attr->GetMaxHealth() && Now - PS->RegenLastHurt > 2.f)
	{
		const float Extra = Now - PS->RegenLastHurt > 4.f ? 12.f : 24.f;
		const float NewHealth = FMath::Min(Attr->GetMaxHealth(), Attr->GetHealth() + Extra * DeltaTime);
		PS->GetAbilitySystemComponent()->SetNumericAttributeBase(ULDSAttributeSet::GetHealthAttribute(), NewHealth);
		PS->RegenLastHealth = NewHealth;   // the director must not read this top-up as a fresh hit
	}
}

float ULDSShopComponent::NowServer() const
{
	const UWorld* W = GetWorld();
	if (!W)
	{
		return 0.f;
	}
	const AGameStateBase* GS = W->GetGameState();
	return GS ? GS->GetServerWorldTimeSeconds() : W->GetTimeSeconds();
}

int32 ULDSShopComponent::GetForgeLevel(FName WeaponKey) const
{
	for (const FLDSForgeEntry& E : Forged)
	{
		if (E.Key == WeaponKey)
		{
			return E.Level;
		}
	}
	return 0;
}

int32 ULDSShopComponent::ForgeWeapon(FName WeaponKey)
{
	if (!GetOwner()->HasAuthority())
	{
		return GetForgeLevel(WeaponKey);
	}
	for (FLDSForgeEntry& E : Forged)
	{
		if (E.Key == WeaponKey)
		{
			return ++E.Level;
		}
	}
	FLDSForgeEntry N;
	N.Key = WeaponKey;
	N.Level = 1;
	Forged.Add(N);
	return 1;
}

// src/main.js FINISH: the name of each level's finish; past the tenth, the weapon keeps the last.
const TCHAR* ULDSShopComponent::FinishName(int32 Level)
{
	static const TCHAR* N[] = { TEXT("Blued"), TEXT("Engraved"), TEXT("Brass"), TEXT("Case-hardened"), TEXT("Gold-inlaid"),
		TEXT("Damascus"), TEXT("Ember"), TEXT("Black chrome"), TEXT("Spectral"), TEXT("Bentley gold") };
	return N[FMath::Clamp(Level, 1, 10) - 1];
}

const TCHAR* ULDSShopComponent::FinishLine(int32 Level)
{
	static const TCHAR* N[] = { TEXT("deep blued steel"), TEXT("hand-cut scroll engraving"), TEXT("engraved brass"), TEXT("case colours under the scroll"),
		TEXT("gold laid into the cuts"), TEXT("Damascus steel, gold inlay"), TEXT("ember in the engraving"), TEXT("black chrome and bright gold"),
		TEXT("ghost light in the steel"), TEXT("the cursed gold itself") };
	return N[FMath::Clamp(Level, 1, 10) - 1];
}

void ULDSShopComponent::GrantRelic(ELDSRelic Relic)
{
	if (!GetOwner()->HasAuthority() || Relic == ELDSRelic::None)
	{
		return;
	}
	// Seconds, as RELICS in main.js; the Heart is a flag and the Cairn an instant blast.
	static const float Secs[] = { 0.f, 35.f, 35.f, 35.f, 35.f, 30.f, 35.f, 120.f, 0.f, 45.f };
	const ALDSPlayerState* PSc = Cast<ALDSPlayerState>(GetOwner());
	ALDSPlayerState* PS = const_cast<ALDSPlayerState*>(PSc);
	if (Relic == ELDSRelic::Heart)
	{
		bSecondLife = true;
		return;
	}
	if (Relic == ELDSRelic::Cairn)
	{
		// A blast against everything within 12 m: 170 damage (other players are not hurt in co-op).
		APawn* Pawn = PS ? PS->GetPawn() : nullptr;
		if (Pawn)
		{
			for (TActorIterator<ALDSEnemy> It(GetWorld()); It; ++It)
			{
				if (!It->IsDead() && FVector::Dist2D(It->GetActorLocation(), Pawn->GetActorLocation()) < 1200.f)
				{
					ULDSCombatLibrary::ApplyDamage(Pawn, Pawn, *It, 170.f, LDSTags::Damage_Bullet, LDSTags::HitZone_Chest);
				}
			}
			ULDSSound::PlayNamedAtLocation(this, TEXT("explosion"), Pawn->GetActorLocation(), ELDSAttenuation::GunFar, 0.8f);
		}
		return;
	}
	ActiveRelic = Relic;
	RelicUntil = NowServer() + Secs[static_cast<int32>(Relic)];
	if (Relic == ELDSRelic::Amber && PS && PS->GetAttributes())
	{
		PS->GetAbilitySystemComponent()->SetNumericAttributeBase(ULDSAttributeSet::GetHealthAttribute(), PS->GetAttributes()->GetMaxHealth());
		PS->RegenLastHealth = PS->GetAttributes()->GetMaxHealth();
	}
}

void ULDSShopComponent::ClientNotify_Implementation(const FString& Title, const FString& Sub, FName Sound, float Seconds, const FString& FeedLine)
{
	const APlayerState* PS = Cast<APlayerState>(GetOwner());
	APlayerController* PC = PS ? PS->GetPlayerController() : nullptr;
	if (!PC)
	{
		return;
	}
	if (!Title.IsEmpty())
	{
		ULDSHUDSubsystem::ShowCaption(PC, FText::FromString(Title), FText::FromString(Sub), Seconds);
	}
	if (!FeedLine.IsEmpty())
	{
		ULDSHUDSubsystem::AddFeedLine(PC, FText::FromString(FeedLine));
	}
	if (!Sound.IsNone())
	{
		ULDSSound::PlayUI(this, Sound);
	}
}
