#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayEffectTypes.h"
#include "LDSShopComponent.generated.h"

class APawn;
class APlayerState;

/** The browser's six drinks (PERKS in main.js). */
UENUM(BlueprintType)
enum class ELDSPerk : uint8
{
	Tonic,   // Tyler's Tonic: 175 max health instead of 100
	Fizz,    // Fellowcraft Fizz: reloads take half the time
	Punch,   // Plumb Line Punch: every hit does 1.3x damage
	Ale,     // Acacia Ale: health returns after 3 s instead of 6, at 20 hp/s instead of 9
	Lager,   // Level Lager: 1.2x movement speed
	Kola,    // Keystone Kola: 1.5x magazines
	Count UMETA(Hidden)
};

/** The browser's RELICS table (main.js ~8042): timed power-ups that appear every 24 s. */
UENUM(BlueprintType)
enum class ELDSRelic : uint8
{
	None,
	Amber,        // Heart of amber: full health, and it keeps mending (35 s)
	Chain,        // The unbroken chain: double damage (35 s)
	Redstone,     // The red stone: faster fire and no reloading (35 s)
	Purplestone,  // The purple stone: swift feet (35 s)
	Base,         // The Fifteen: a spell in which hits barely hurt (30 s)
	Shard,        // The sharp shard: every hit lands like a headshot (35 s)
	Heart,        // A second life: your next fall is undone (120 s)
	Cairn,        // The cairn: a blast against everything near you (instant)
	Bar,          // The iron bar: blades and tools hit three times as hard (45 s)
	Count UMETA(Hidden)
};

/** One weapon's forge level, kept per weapon key for the match. */
USTRUCT()
struct FLDSForgeEntry
{
	GENERATED_BODY()
	UPROPERTY() FName Key;
	UPROPERTY() int32 Level = 0;
};

/**
 * What a player has bought this match, on their ALDSPlayerState (added by ALDSGameMode, so it survives respawns):
 * the drinks and a record of the weapons bought at walls and from the serpent's egg.
 *
 * Effects:
 *  - Tonic: a GAS infinite effect adds 75 to MaxHealth (ULDSAttributeSet) and heals to full.
 *  - Ale: this component tops up regeneration on the server (a second, faster regen after 2 s of quiet).
 *  - Lager: ULDSInteractComponent multiplies the pawn's walk speed after ALDSCharacter sets it each frame.
 *  - Fizz, Punch, Kola: no hook in the weapon code yet. Weapon code should multiply by
 *    GetReloadTimeMultiplier(), GetDamageMultiplier() and GetMagazineMultiplier().
 */
UCLASS(ClassGroup = (LDS))
class LATTERDAYSAINTS_API ULDSShopComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULDSShopComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static ULDSShopComponent* Get(const APlayerState* PS);
	static ULDSShopComponent* Get(const APawn* Pawn);

	UFUNCTION(BlueprintPure, Category = "Perks")
	bool HasPerk(ELDSPerk Perk) const { return (PerkBits & (1 << static_cast<uint8>(Perk))) != 0; }

	/** Server. */
	void GrantPerk(ELDSPerk Perk);
	/** Server: on a fresh match. */
	void ResetPerks();

	UFUNCTION(BlueprintPure, Category = "Perks") float GetReloadTimeMultiplier() const { return HasPerk(ELDSPerk::Fizz) ? 0.5f : 1.f; }
	/** Punch (1.3) x the chain relic (2). The weapon component also multiplies by GetForgeDamageMultiplier(Key). */
	UFUNCTION(BlueprintPure, Category = "Perks") float GetDamageMultiplier() const { return (HasPerk(ELDSPerk::Punch) ? 1.3f : 1.f) * (RelicActive(ELDSRelic::Chain) ? 2.f : 1.f); }
	UFUNCTION(BlueprintPure, Category = "Perks") float GetMagazineMultiplier() const { return HasPerk(ELDSPerk::Kola) ? 1.5f : 1.f; }
	/** Lager (1.2) x the purple stone (1.6), capped at 1.7 as the browser does. */
	UFUNCTION(BlueprintPure, Category = "Perks") float GetSpeedMultiplier() const { return FMath::Min(1.7f, (HasPerk(ELDSPerk::Lager) ? 1.2f : 1.f) * (RelicActive(ELDSRelic::Purplestone) ? 1.6f : 1.f)); }

	// ---- The forge (main.js ~9514): +25% damage and +10% magazine (cap +100%) per level, kept per weapon for the match.
	UFUNCTION(BlueprintPure, Category = "Forge") int32 GetForgeLevel(FName WeaponKey) const;
	UFUNCTION(BlueprintPure, Category = "Forge") float GetForgeDamageMultiplier(FName WeaponKey) const { return 1.f + 0.25f * GetForgeLevel(WeaponKey); }
	UFUNCTION(BlueprintPure, Category = "Forge") float GetForgeMagazineMultiplier(FName WeaponKey) const { return 1.f + FMath::Min(1.f, 0.1f * GetForgeLevel(WeaponKey)); }
	/** 3000 + 1500 per level already reached. */
	static int32 ForgeCost(int32 CurrentLevel) { return 3000 + 1500 * CurrentLevel; }
	static const TCHAR* FinishName(int32 Level);
	static const TCHAR* FinishLine(int32 Level);
	/** Server. Takes the weapon one level up (the caller has charged the points). Returns the new level. */
	int32 ForgeWeapon(FName WeaponKey);

	// ---- Relics (main.js ~8042). One timed relic at a time, plus the second-life flag.
	/** Server. Cairn is an instant blast and never becomes the active relic. */
	void GrantRelic(ELDSRelic Relic);
	bool RelicActive(ELDSRelic Relic) const { return ActiveRelic == Relic && Relic != ELDSRelic::None && NowServer() < RelicUntil; }
	UFUNCTION(BlueprintPure, Category = "Relics") ELDSRelic GetActiveRelic() const { return RelicActive(ActiveRelic) ? ActiveRelic : ELDSRelic::None; }
	UFUNCTION(BlueprintPure, Category = "Relics") float GetRelicTimeLeft() const { return RelicActive(ActiveRelic) ? RelicUntil - NowServer() : 0.f; }
	UFUNCTION(BlueprintPure, Category = "Relics") bool HasSecondLife() const { return bSecondLife; }
	/** Server: spends the second life; the caller restores 50 health. */
	bool ConsumeSecondLife() { const bool b = bSecondLife; bSecondLife = false; return b; }
	/** Red stone: the delay between shots is multiplied by this (0.6), and reloads are skipped (the magazine never empties). */
	UFUNCTION(BlueprintPure, Category = "Relics") float GetFireIntervalMultiplier() const { return RelicActive(ELDSRelic::Redstone) ? 0.6f : 1.f; }
	UFUNCTION(BlueprintPure, Category = "Relics") bool IsInfiniteMagazine() const { return RelicActive(ELDSRelic::Redstone); }
	/** Iron bar: x3 on top of GetDamageMultiplier for melee. */
	UFUNCTION(BlueprintPure, Category = "Relics") float GetMeleeDamageMultiplier() const { return RelicActive(ELDSRelic::Bar) ? 3.f : 1.f; }
	/** Sharp shard: every hit counts as a headshot. */
	UFUNCTION(BlueprintPure, Category = "Relics") bool AllHitsAreHeadshots() const { return RelicActive(ELDSRelic::Shard); }
	/** The Fifteen: damage taken is multiplied by this (0.3). */
	UFUNCTION(BlueprintPure, Category = "Relics") float GetDamageTakenMultiplier() const { return RelicActive(ELDSRelic::Base) ? 0.3f : 1.f; }

	/** Server -> owning client: a HUD caption, a feed line, a 2D sound and a floating +N, in one go. */
	UFUNCTION(Client, Reliable) void ClientNotify(const FString& Title, const FString& Sub, FName Sound, float Seconds, const FString& FeedLine);

	/** Weapons the player holds, as far as the shop knows: starts with the default loadout, updated by every purchase. */
	bool HasWeapon(FName Key) const { return Carried.Contains(Key); }
	int32 GetPerkBits() const { return PerkBits; }
	int32 NumCarried() const { return Carried.Num(); }
	/** Server. Replaces whatever sat in that weapon's slot. */
	void RecordWeapon(FName Key, FName Slot);
	/** Map travel (Game/LDSTravel): what crosses the pillars between L_Town and L_Woods. Server. */
	void ExportState(uint8& OutPerkBits, TArray<FLDSForgeEntry>& OutForged, TArray<FName>& OutCarried, TMap<FName, FName>& OutSlotOf) const;
	void ImportState(uint8 InPerkBits, const TArray<FLDSForgeEntry>& InForged, const TArray<FName>& InCarried, const TMap<FName, FName>& InSlotOf);

protected:
	UPROPERTY(Replicated)
	uint8 PerkBits = 0;

	UPROPERTY(Replicated) TArray<FLDSForgeEntry> Forged;
	UPROPERTY(Replicated) ELDSRelic ActiveRelic = ELDSRelic::None;
	UPROPERTY(Replicated) float RelicUntil = 0.f;   // server world time
	UPROPERTY(Replicated) bool bSecondLife = false;

	float NowServer() const;

	UPROPERTY(Replicated)
	TArray<FName> Carried = { TEXT("carbine"), TEXT("ray"), TEXT("claw") };

private:
	TMap<FName, FName> SlotOf;   // weapon key -> slot, filled as weapons are recorded
	FActiveGameplayEffectHandle TonicHandle;
};
