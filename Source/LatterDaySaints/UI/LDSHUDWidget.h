#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

class ULDSHUDSubsystem;

/** The whole HUD, painted by hand in one pass. Reads ULDSHUDSubsystem::GetModel(). */
class SLDSHUDWidget : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SLDSHUDWidget) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ULDSHUDSubsystem>, Owner)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1.0, 1.0); }

private:
	TWeakObjectPtr<ULDSHUDSubsystem> Owner;
	FSlateBrush VignetteBrush;
};
