#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Weapons/LDSWeaponTypes.h"
#include "World/LDSShopComponent.h"
#include "LDSTravel.generated.h"

class ALDSPortal;
class APawn;
class UWorld;

/** What crosses the pillars from one map to the other (the browser stays in one scene, so everything carried over there simply stays). */
USTRUCT()
struct FLDSTravelState
{
	GENERATED_BODY()

	bool bValid = false;
	int32 ArrivalPortalId = -1;     // the portal (ALDSPortal::PortalId) in the new map to come out of
	FString ArrivalTitle, ArrivalSub;

	// the player
	int32 Points = 500;
	uint8 PerkBits = 0;
	TArray<FLDSForgeEntry> Forged;
	TArray<FName> Carried;
	TMap<FName, FName> SlotOf;
	TArray<FLDSCarriedWeapon> Kit;
	int32 CurrentIndex = 0;
	float HealthFraction = 1.f;

	// the match
	bool bWaveRunning = false;
	int32 Wave = 0;
	float LullLeft = 0.f;
	bool bCampaign = false;
};

/**
 * Carries a survival run between L_Town and L_Woods. The pillar portals (ALDSPortal with a DestMap) call Go(): it snapshots the first
 * player (points, perks, forge levels, guns and their ammo, health) and the wave director (wave number, lull left), then opens the other
 * map. ALDSGameMode::StartPlay asks BeginArrival() once the new map is running: the wave director resumes at the same wave, and a moment
 * later the player is put on the floor in front of the destination portal and the snapshot is restored.
 *
 * A GameInstance subsystem, so it outlives the map change. Single player and the listen server's host only: other players of a
 * listen server drop out with the map change (ServerTravel is not seamless here) and must join again.
 */
UCLASS()
class LATTERDAYSAINTS_API ULDSTravelSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static ULDSTravelSubsystem* Get(const UObject* WorldContext);

	/** True when a survival run (the plain wave director or the campaign, not a mode's) is the sort the pillars may carry. */
	static bool CanTravel(const UWorld* World);

	/** Server. Snapshot Pawn's player and the match, open Map (a short name, "L_Woods") and come out of portal ArrivalPortalId. */
	bool Go(APawn* Pawn, const FString& Map, int32 ArrivalPortalId, const FString& ArrivalTitle, const FString& ArrivalSub);

	bool HasPending() const { return Pending.bValid; }
	const FLDSTravelState& GetPending() const { return Pending; }

	/** Game mode, from StartPlay: the pending snapshot is applied to the new map shortly (the pawn and the portals are there by then). */
	void BeginArrival(UWorld* World);

	/** Drop a snapshot nobody will use (a map opened by hand, a mode that ignores it). */
	void Clear() { Pending = FLDSTravelState(); }

private:
	void Arrive(TWeakObjectPtr<UWorld> World);
	void Restore(APawn* Pawn);

	FLDSTravelState Pending;
	FTimerHandle ArriveTimer;
	int32 Tries = 0;
};
