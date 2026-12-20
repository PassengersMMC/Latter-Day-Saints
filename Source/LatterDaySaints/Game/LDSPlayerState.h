#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/PlayerState.h"
#include "LDSPlayerState.generated.h"

class UAbilitySystemComponent;
class ULDSAttributeSet;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLDSPointsChanged, int32, NewPoints, int32, Delta);

/**
 * Owns the player's ability system (so perks, relics and forge levels survive a respawn) and the
 * in-match points economy: start with 500, earn per hit and kill, spend on doors, wall guns,
 * perks, the serpent's egg and the forge.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSPlayerState : public APlayerState, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	ALDSPlayerState();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	ULDSAttributeSet* GetAttributes() const { return Attributes; }

	UFUNCTION(BlueprintPure, Category = "Points")
	int32 GetPoints() const { return Points; }

	// Server only. Negative deltas fail (return false) if the player can't afford them.
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Points")
	bool AddPoints(int32 Delta);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Points")
	void ResetForMatch();

	UPROPERTY(BlueprintAssignable, Category = "Points")
	FLDSPointsChanged OnPointsChanged;

	// PvP scoreboard (Modes/LDSPvpDirector): kills this match, the gun game's rung (0-based; 11 = won), and deaths.
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "PvP") int32 PvpKills = 0;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "PvP") int32 PvpRank = 0;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "PvP") int32 PvpDeaths = 0;

	/** Server: world time until which positive AddPoints deltas are doubled (the double-points coin, World/LDSDrop*). */
	double DoublePointsUntil = 0.0;

	// Server bookkeeping for health regeneration (ALDSWaveDirector).
	float RegenLastHealth = 100.f;
	float RegenLastHurt = -100.f;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Abilities")
	TObjectPtr<UAbilitySystemComponent> AbilitySystem;

	UPROPERTY()
	TObjectPtr<ULDSAttributeSet> Attributes;

	UPROPERTY(EditDefaultsOnly, Category = "Points")
	int32 StartingPoints = 500;

	UPROPERTY(ReplicatedUsing = OnRep_Points)
	int32 Points = 500;

	UFUNCTION()
	void OnRep_Points(int32 OldPoints);
};
