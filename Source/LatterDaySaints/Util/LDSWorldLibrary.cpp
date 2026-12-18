#include "Util/LDSWorldLibrary.h"

#include "LandscapeHeightfieldCollisionComponent.h"
#include "LandscapeProxy.h"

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
