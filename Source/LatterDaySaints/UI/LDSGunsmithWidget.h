#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

class ULDSWeaponComponent;
struct FLDSWeaponRow;

/**
 * The gunsmith: the browser's loadout screen. Down the left are the three carried weapons and, for the one being worked on, its
 * attachment slots (7 on a gun, 3 on a blade); picking a slot opens its list of fittings. On the right are the weapon's numbers,
 * with the change a fitting would make drawn on the bars. The middle is left clear: the gun in the player's hands is the preview, with
 * the chosen fittings (and the one under the cursor) drawn on it. A fitting is chosen here and fitted when the forge reaches its level.
 * Self-painting, in 1080p units scaled by the viewport height, like SLDSMenuWidget.
 */
class SLDSGunsmithWidget : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SLDSGunsmithWidget) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ULDSWeaponComponent>, Weapons)
		SLATE_EVENT(FSimpleDelegate, OnClose)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual ~SLDSGunsmithWidget() override;

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1920.0, 1080.0); }
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect, FSlateWindowElementList& Out,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent) override;
	virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void OnMouseLeave(const FPointerEvent& Event) override;
	virtual FCursorReply OnCursorQuery(const FGeometry& Geometry, const FPointerEvent& Event) const override;

	/** Test hooks for the LDSGunsmith console command. */
	void SelectKit(int32 Index);
	void OpenSlot(FName Slot);
	void Choose(FName Id);   // NAME_None clears the open slot
	void Back();
	FString Describe() const;

	static TSharedPtr<SLDSGunsmithWidget> GetActive() { return Active.Pin(); }

private:
	enum class EHit : uint8 { Kit, Slot, Back, Option, Close };
	struct FHit { FBox2D Box; EHit Kind; int32 Index = 0; FName Name; };

	const FLDSWeaponRow* CurrentRow(FName& OutKey) const;
	int32 ForgeLevel(FName Key) const;
	void Activate(const FHit& Hit);
	void SetHover(int32 HitIndex);
	void RefreshPreview();
	int32 HitAt(const FVector2D& Local) const;
	void Move(int32 Dir);
	void Close();
	void Sound(FName Name, float Volume) const;

	TWeakObjectPtr<ULDSWeaponComponent> Weapons;
	FSimpleDelegate OnClose;
	int32 KitIndex = 0;       // which carried weapon is being worked on
	FName OpenSlotName;       // the slot whose fittings are listed (None = the slot list)
	int32 Hover = INDEX_NONE; // index into Hits
	double OpenTime = 0.0;
	mutable TArray<FHit> Hits;
	mutable float Scale = 1.f;

	static TWeakPtr<SLDSGunsmithWidget> Active;
};
