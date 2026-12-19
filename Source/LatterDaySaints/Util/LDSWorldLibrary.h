#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "LDSWorldLibrary.generated.h"

class ALandscapeProxy;
class UHierarchicalInstancedStaticMeshComponent;
class UStaticMesh;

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

	/**
	 * Adds a hierarchical instanced static mesh component to Owner holding one instance per world transform, and makes it
	 * an instance component so it is saved with the level. For tools that place many trees, rocks or grass clumps.
	 * @param CullStart, CullEnd	Distance fade in cm (0, 0 = never culled).
	 * @param bCollision			Query-and-physics collision (trees, rocks) or none (grass).
	 */
	UFUNCTION(BlueprintCallable, Category = "LDS|World")
	static UHierarchicalInstancedStaticMeshComponent* AddInstancedMesh(AActor* Owner, UStaticMesh* Mesh,
		const TArray<FTransform>& WorldTransforms, int32 CullStart = 0, int32 CullEnd = 0, bool bCollision = true,
		bool bCastShadow = true);
};
