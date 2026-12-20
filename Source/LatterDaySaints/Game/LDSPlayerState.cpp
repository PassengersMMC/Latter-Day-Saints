#include "Game/LDSPlayerState.h"

#include "AbilitySystemComponent.h"
#include "Abilities/LDSAttributeSet.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "World/LDSShopComponent.h"

ALDSPlayerState::ALDSPlayerState()
{
	AbilitySystem = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystem"));
	AbilitySystem->SetIsReplicated(true);
	AbilitySystem->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);

	Attributes = CreateDefaultSubobject<ULDSAttributeSet>(TEXT("Attributes"));

	// A default subobject so every machine has it (perks, forge levels, relics and carried weapons replicate from it).
	CreateDefaultSubobject<ULDSShopComponent>(TEXT("ShopComponent"));

	// Ability systems on a player state need a faster update than the 1 Hz default.
	SetNetUpdateFrequency(100.f);
}

UAbilitySystemComponent* ALDSPlayerState::GetAbilitySystemComponent() const
{
	return AbilitySystem;
}

bool ALDSPlayerState::AddPoints(int32 Delta)
{
	if (!HasAuthority() || (Delta < 0 && Points + Delta < 0))
	{
		return false;
	}
	const int32 Old = Points;
	// The double-points coin (browser addPts): earnings count twice while it lasts. Spending is never doubled.
	if (Delta > 0 && GetWorld() && GetWorld()->GetTimeSeconds() < DoublePointsUntil)
	{
		Delta *= 2;
	}
	Points += Delta;
	OnPointsChanged.Broadcast(Points, Points - Old);
	return true;
}

void ALDSPlayerState::ResetForMatch()
{
	if (HasAuthority())
	{
		const int32 Old = Points;
		DoublePointsUntil = 0.0;
		Points = StartingPoints;
		OnPointsChanged.Broadcast(Points, Points - Old);
	}
}

void ALDSPlayerState::OnRep_Points(int32 OldPoints)
{
	OnPointsChanged.Broadcast(Points, Points - OldPoints);
}

void ALDSPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALDSPlayerState, Points);
	DOREPLIFETIME(ALDSPlayerState, PvpKills);
	DOREPLIFETIME(ALDSPlayerState, PvpRank);
	DOREPLIFETIME(ALDSPlayerState, PvpDeaths);
}
