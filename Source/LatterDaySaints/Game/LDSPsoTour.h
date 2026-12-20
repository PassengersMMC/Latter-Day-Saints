#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Containers/Ticker.h"
#include "LDSPsoTour.generated.h"

/** Starts the scripted PSO tour when the exe is run with `-PsoTour` (see LDSPsoTour.cpp and docs/packaging.md). Does nothing otherwise. */
UCLASS()
class LATTERDAYSAINTS_API ULDSPsoTourSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

private:
	FTSTicker::FDelegateHandle Handle;
};
