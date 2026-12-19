#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

class UWorld;

enum class ELDSMenuMode : uint8 { Main, Pause };

/**
 * The whole menu in one self-painting Slate widget: the title screen's list of modes, the pause menu and the settings page both share.
 * Mouse, keyboard and gamepad (d-pad, left stick, A/B) all drive the same selection. Layout is in 1080p units scaled by the viewport height.
 */
class SLDSMenuWidget : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SLDSMenuWidget) : _Mode(ELDSMenuMode::Main) {}
		SLATE_ARGUMENT(ELDSMenuMode, Mode)
		SLATE_ARGUMENT(TWeakObjectPtr<UWorld>, World)
		/** Pause mode: Resume or Esc on the first page. */
		SLATE_EVENT(FSimpleDelegate, OnResume)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual ~SLDSMenuWidget() override;

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1920.0, 1080.0); }
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect, FSlateWindowElementList& Out,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent) override;
	virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void OnMouseLeave(const FPointerEvent& Event) override;
	virtual FCursorReply OnCursorQuery(const FGeometry& Geometry, const FPointerEvent& Event) const override;

	/** Test hooks, used by the LDSMenu console command. */
	void OpenSettings();
	void OpenHome();
	bool IsSettings() const { return Page == EPage::Settings; }
	/** "up", "down", "left", "right", "confirm", "back". */
	bool SimulateNav(const FString& What);
	void SelectIndex(int32 Index);
	FString Describe() const;

	static TSharedPtr<SLDSMenuWidget> GetActive() { return Active.Pin(); }

private:
	enum class EPage : uint8 { Home, Settings };

	struct FItem
	{
		enum class EKind : uint8 { Button, Choice, Slider };
		FText Label;
		FText Note;                       // small italic tag, e.g. "Soon"
		EKind Kind = EKind::Button;
		bool bEnabled = true;
		bool bSmall = false;
		bool bBack = false;
		TFunction<void()> OnActivate;
		TArray<FText> Options;
		TFunction<int32()> GetIndex;
		TFunction<void(int32)> SetIndex;
		float Min = 0.f, Max = 1.f, Step = 0.05f;
		TFunction<float()> GetValue;
		TFunction<void(float)> SetValue;
		TFunction<FText(float)> Format;
	};

	struct FLayout
	{
		float S = 1.f;
		FVector2D Size = FVector2D::ZeroVector;
		FBox2D Panel = FBox2D(ForceInit);
		FBox2D Header = FBox2D(ForceInit);
		FVector2D HeadingPos = FVector2D::ZeroVector;   // "More ways to play"
		TArray<FBox2D> Rects;
		TArray<FBox2D> Controls;        // the right-hand control zone of a settings row
		float ControlX = 0.f;
	};

	void BuildHome();
	void BuildSettings();
	void SetPage(EPage NewPage);
	void ComputeLayout(const FVector2D& Size) const;
	int32 ItemAt(const FVector2D& Local) const;
	void Move(int32 Dir);
	void Adjust(int32 Dir);
	void Activate(int32 Index);
	void Back();
	void SetSliderFromX(int32 Index, float LocalX);
	bool IsSelectable(int32 Index) const { return Items.IsValidIndex(Index) && Items[Index].bEnabled; }
	void Select(int32 Index, bool bSound);
	void Sound(FName Name, float Volume) const;
	void OpenMap(const FString& Map, const FString& Options) const;

	ELDSMenuMode Mode = ELDSMenuMode::Main;
	EPage Page = EPage::Home;
	TWeakObjectPtr<UWorld> World;
	FSimpleDelegate OnResume;
	TArray<FItem> Items;
	int32 Selected = 0;
	int32 Pressed = INDEX_NONE;
	bool bDragging = false;
	double OpenTime = 0.0;
	double PageTime = 0.0;
	mutable FLayout Layout;

	static TWeakPtr<SLDSMenuWidget> Active;
};
