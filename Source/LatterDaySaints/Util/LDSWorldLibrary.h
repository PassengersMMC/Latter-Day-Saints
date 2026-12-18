#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "LDSWorldLibrary.generated.h"

class ALandscapeProxy;

/** World queries for tools and gameplay that the engine doesn't expose to Blueprint or Python. */
UCLASS()
class LATTERDAYSAINTS_API ULDSWorldLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Height of the landscape surface (world Z, cm) under Location's XY, read from the heightfield itself so it works
	 * in the editor before collision is built. Returns false when Location is outside the landscape.
	 */
	UFUNCTION(BlueprintCallable, Category = "LDS|World")
	static bool GetLandscapeHeight(const ALandscapeProxy* Landscape, FVector Location, float& OutHeight);
};
