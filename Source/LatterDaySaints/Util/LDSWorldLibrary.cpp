#include "Util/LDSWorldLibrary.h"

#include "LandscapeHeightfieldCollisionComponent.h"
#include "LandscapeProxy.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/CollisionProfile.h"

bool ULDSWorldLibrary::GetLandscapeHeight(const ALandscapeProxy* Landscape, FVector Location, float& OutHeight)
{
	OutHeight = 0.f;
	if (!Landscape)
	{
		return false;
	}
#if WITH_EDITOR
	const EHeightfieldSource Source = EHeightfieldSource::Editor;
#else
	const EHeightfieldSource Source = EHeightfieldSource::Complex;
#endif
	const TOptional<float> Height = Landscape->GetHeightAtLocation(Location, Source);
	if (!Height.IsSet())
	{
		return false;
	}
	OutHeight = Height.GetValue();
	return true;
}

UHierarchicalInstancedStaticMeshComponent* ULDSWorldLibrary::AddInstancedMesh(AActor* Owner, UStaticMesh* Mesh,
	const TArray<FTransform>& WorldTransforms, int32 CullStart, int32 CullEnd, bool bCollision, bool bCastShadow)
{
	if (!Owner || !Mesh)
	{
		return nullptr;
	}
	if (!Owner->GetRootComponent())
	{
		USceneComponent* Root = NewObject<USceneComponent>(Owner, TEXT("Root"));
		Owner->SetRootComponent(Root);
		Owner->AddInstanceComponent(Root);
		Root->RegisterComponent();
	}
	Owner->Modify();
	const FName Name = MakeUniqueObjectName(Owner, UHierarchicalInstancedStaticMeshComponent::StaticClass(),
		FName(*FString::Printf(TEXT("HISM_%s"), *Mesh->GetName())));
	UHierarchicalInstancedStaticMeshComponent* Comp = NewObject<UHierarchicalInstancedStaticMeshComponent>(Owner, Name, RF_Transactional);
	Comp->SetStaticMesh(Mesh);
	Comp->SetMobility(EComponentMobility::Static);
	Comp->SetupAttachment(Owner->GetRootComponent());
	Comp->SetCullDistances(CullStart, CullEnd);
	// Set the profile, not just CollisionEnabled: a non-Custom profile is re-applied when the level loads, so
	// SetCollisionEnabled alone is lost and every instance would block (and cost physics) in game.
	Comp->SetCollisionProfileName(bCollision ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
	Comp->SetCastShadow(bCastShadow);
	Owner->AddInstanceComponent(Comp);
	Comp->RegisterComponent();
	Comp->AddInstances(WorldTransforms, /*bShouldReturnIndices*/ false, /*bWorldSpace*/ true);
	return Comp;
}
