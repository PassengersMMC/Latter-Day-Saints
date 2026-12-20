#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LDSPortal.generated.h"

class UBoxComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * A pair of stone pillars with brass globes, on a chequered mosaic (main.js FORT.portals). Walk between them and you come
 * out between the partner pair, facing the way you were facing relative to the portal.
 *
 * Origin on the ground at the middle of the pair. Actor +X is the pair's front (the browser's (fx, fz): the side you
 * step out onto and, for the woods pairs, the side that faces the field's centre); the pillars stand at +-95 cm along Y.
 *
 * Open or shut: it is shut only while the wave director is running and not in a lull ("The pillars sleep while the dead
 * walk"). With no director, or none running, it is always open. A veil of light shimmers between the pillars when open.
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSPortal : public AActor
{
	GENERATED_BODY()

public:
	ALDSPortal();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** The pair you come out of. Set both ways. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Portal") TObjectPtr<ALDSPortal> Partner;
	/** Identifies this pair in its map, so the other map can come out of it (arrival after a map change). -1: none. */
	UPROPERTY(EditAnywhere, Category = "Portal") int32 PortalId = -1;
	/** A pair in the OTHER map (a short map name, "L_Town"): walking between the pillars opens that map, carries the run over
	 *  (Game/LDSTravel) and comes out of its portal DestPortalId. Used instead of Partner. */
	UPROPERTY(EditAnywhere, Category = "Portal") FName DestMap;
	UPROPERTY(EditAnywhere, Category = "Portal") int32 DestPortalId = -1;

	/** The caption shown on arrival (title; the line under it is ArrivalSub). Empty: none. */
	UPROPERTY(EditAnywhere, Category = "Portal") FString ArrivalTitle;
	UPROPERTY(EditAnywhere, Category = "Portal") FString ArrivalSub;
	/** Ignore the wave director (tests). */
	UPROPERTY(EditAnywhere, Category = "Portal") bool bAlwaysOpen = false;

	UFUNCTION(BlueprintPure, Category = "Portal")
	bool IsPortalOpen() const { return bOpen; }

	/** Server. Moves the pawn to the partner and turns its view to match. False if it is shut or has no partner. */
	bool Teleport(APawn* Pawn);

	/** Put Pawn on the floor 1.7 m in front of this pair, facing out (arrival after a map change). */
	void PlaceArrival(APawn* Pawn);

	/** The wave director says it is a lull, or there is no running director. */
	static bool WorldPortalsOpen(const UWorld* World);

protected:
	UFUNCTION()
	void OnRep_Open();
	void ApplyOpen();
	UPROPERTY(Transient) TObjectPtr<class UAudioComponent> Hum;   // portal_hum loop while open

	UPROPERTY(ReplicatedUsing = OnRep_Open) bool bOpen = true;

	UPROPERTY() TObjectPtr<UBoxComponent> Trigger;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Veil;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Mosaic;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Stone;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Brass;
	UPROPERTY() TObjectPtr<UPointLightComponent> Glow;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> VeilMID;

	TMap<TWeakObjectPtr<AActor>, double> Cooldown;
	float OpenCheckAt = 0.f;
	float OpenLevel = 1.f;
	double ShutNoteAt = 0.0;
};
