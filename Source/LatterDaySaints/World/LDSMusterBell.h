#pragma once

#include "CoreMinimal.h"
#include "World/LDSInteractActor.h"
#include "LDSMusterBell.generated.h"

class UStaticMeshComponent;

/**
 * The muster bell in the square (main.js bellNear, bellRing). F during a lull rings it and the next wave comes now;
 * outside a lull there is no prompt (the browser says "the dead are already here" when pressed).
 */
UCLASS()
class LATTERDAYSAINTS_API ALDSMusterBell : public ALDSInteractActor
{
	GENERATED_BODY()

public:
	ALDSMusterBell();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool GetInteractionPrompt(const APawn* User, FText& OutPrompt) const override;
	virtual FText Interact(APawn* User) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UFUNCTION() void OnRep_Rings();
	UPROPERTY(ReplicatedUsing = OnRep_Rings) int32 Rings = 0;   // each ring swings the bell and sounds it on the clients
	bool IsLull() const;

	UPROPERTY() TObjectPtr<UStaticMeshComponent> Frame;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Bell;
	float SwingTime = -10.f;
};
