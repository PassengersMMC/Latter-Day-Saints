#include "Menu/LDSMenuWidget.h"

#include "Audio/LDSSound.h"
#include "Engine/World.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Campaign/LDSCampaignDirector.h"
#include "Modes/LDSExploreDirector.h"
#include "Modes/LDSModeDirector.h"
#include "Modes/LDSPvpDirector.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Menu/LDSMenuSettings.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "LDSMenu"

TWeakPtr<SLDSMenuWidget> SLDSMenuWidget::Active;

namespace LDSMenuUI
{
	// The browser's palette (index.html :root), plus the parchment and ink of the plates.
	const FLinearColor Bone(0.925f, 0.886f, 0.800f);
	const FLinearColor BoneDim(0.925f, 0.886f, 0.800f, 0.62f);
	const FLinearColor Brass(0.839f, 0.651f, 0.290f);
	const FLinearColor BrassBright(0.96f, 0.78f, 0.38f);
	const FLinearColor Oxide(0.64f, 0.20f, 0.14f);
	const FLinearColor Parchment(0.84f, 0.74f, 0.54f);
	const FLinearColor ParchmentLight(0.90f, 0.82f, 0.64f);
	const FLinearColor Ink(0.075f, 0.05f, 0.03f);
	const FLinearColor Wood(0.040f, 0.028f, 0.019f);
	const FLinearColor Plate(0.050f, 0.036f, 0.025f);

	enum class EFace { Rye, Slab, Fell, FellItalic, FellSC };

	FSlateFontInfo MakeFont(EFace Face, float Size)
	{
		static TSharedPtr<FCompositeFont> Faces[5];
		static bool bInit = false;
		if (!bInit)
		{
			bInit = true;
			const TCHAR* Files[5] = { TEXT("rye"), TEXT("alfa"), TEXT("fell"), TEXT("fell-italic"), TEXT("fell-sc") };
			for (int32 I = 0; I < 5; ++I)
			{
				const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("UI/Fonts") / (FString(Files[I]) + TEXT(".ttf")));
				if (FPaths::FileExists(Path))
				{
					Faces[I] = MakeShared<FCompositeFont>();
					Faces[I]->DefaultTypeface.AppendFont(TEXT("Regular"), Path, EFontHinting::Auto, EFontLoadingPolicy::LazyLoad);
				}
			}
		}
		const int32 Px = FMath::Max(6, FMath::RoundToInt(Size));
		const TSharedPtr<FCompositeFont>& Comp = Faces[static_cast<int32>(Face)];
		return Comp.IsValid() ? FSlateFontInfo(Comp, Px) : FCoreStyle::GetDefaultFontStyle("Bold", Px);
	}

	float Smooth(float T) { T = FMath::Clamp(T, 0.f, 1.f); return T * T * (3.f - 2.f * T); }
	FLinearColor WithA(const FLinearColor& C, float A) { return FLinearColor(C.R, C.G, C.B, C.A * A); }

	struct FPainter
	{
		const FGeometry& G;
		FSlateWindowElementList& Out;
		int32 Layer;
		float S;
		float Fade = 1.f;
		const FSlateBrush* White = FCoreStyle::Get().GetBrush("GenericWhiteBox");
		TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();

		void Box(FVector2D Pos, FVector2D Size, FLinearColor C) const
		{
			C.A *= Fade;
			if (C.A <= 0.003f) return;
			FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(Size), FSlateLayoutTransform(FVector2f(Pos))), White, ESlateDrawEffect::None, C);
		}
		void Rect(const FBox2D& B, const FLinearColor& C) const { Box(B.Min, B.GetSize(), C); }
		void Frame(FVector2D Pos, FVector2D Size, const FLinearColor& C, float T) const
		{
			Box(Pos, FVector2D(Size.X, T), C);
			Box(FVector2D(Pos.X, Pos.Y + Size.Y - T), FVector2D(Size.X, T), C);
			Box(Pos, FVector2D(T, Size.Y), C);
			Box(FVector2D(Pos.X + Size.X - T, Pos.Y), FVector2D(T, Size.Y), C);
		}
		void Gradient(FVector2D Pos, FVector2D Size, FLinearColor A, FLinearColor B, bool bHorizontal) const
		{
			A.A *= Fade; B.A *= Fade;
			TArray<FSlateGradientStop> Stops;
			Stops.Emplace(FVector2f(0.f, 0.f), A);
			Stops.Emplace(bHorizontal ? FVector2f(Size.X, 0.f) : FVector2f(0.f, Size.Y), B);
			FSlateDrawElement::MakeGradient(Out, Layer, G.ToPaintGeometry(FVector2f(Size), FSlateLayoutTransform(FVector2f(Pos))), Stops,
				bHorizontal ? Orient_Vertical : Orient_Horizontal);
		}
		void Bar(FVector2D Centre, FVector2D Size, float Radians, FLinearColor C) const
		{
			C.A *= Fade;
			if (C.A <= 0.003f) return;
			FSlateDrawElement::MakeRotatedBox(Out, Layer,
				G.ToPaintGeometry(FVector2f(Size), FSlateLayoutTransform(FVector2f(Centre - Size * 0.5f))), White,
				ESlateDrawEffect::None, Radians, TOptional<FVector2f>(FVector2f(Size * 0.5f)), FSlateDrawElement::RelativeToElement, C);
		}
		FVector2D Size(const FText& T, const FSlateFontInfo& F) const { return FVector2D(Measure->Measure(T, F)); }
		void Text(FVector2D Pos, const FText& T, const FSlateFontInfo& F, FLinearColor C, float ShadowAlpha = 0.8f) const
		{
			C.A *= Fade;
			if (T.IsEmpty() || C.A <= 0.003f) return;
			if (ShadowAlpha > 0.f)
			{
				const float O = FMath::Max(1.f, S * 1.5f);
				FSlateDrawElement::MakeText(Out, Layer, G.ToPaintGeometry(FVector2f(1.f, 1.f), FSlateLayoutTransform(FVector2f(Pos + FVector2D(O, O)))),
					T, F, ESlateDrawEffect::None, FLinearColor(0.f, 0.f, 0.f, C.A * ShadowAlpha));
			}
			FSlateDrawElement::MakeText(Out, Layer, G.ToPaintGeometry(FVector2f(1.f, 1.f), FSlateLayoutTransform(FVector2f(Pos))), T, F, ESlateDrawEffect::None, C);
		}
		// Anchor 0 left, 0.5 centre, 1 right of Pos.X; Pos.Y is the vertical centre.
		void TextC(FVector2D Pos, float Anchor, const FText& T, const FSlateFontInfo& F, const FLinearColor& C, float ShadowAlpha = 0.8f) const
		{
			const FVector2D Sz = Size(T, F);
			Text(FVector2D(Pos.X - Sz.X * Anchor, Pos.Y - Sz.Y * 0.5f), T, F, C, ShadowAlpha);
		}
		void Next() { ++Layer; }
	};
}

void SLDSMenuWidget::Construct(const FArguments& Args)
{
	Mode = Args._Mode;
	World = Args._World;
	OnResume = Args._OnResume;
	SetCanTick(false);
	ForceVolatile(true);
	SetVisibility(EVisibility::Visible);
	OpenTime = PageTime = FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetCurrentTime() : 0.0;
	Active = SharedThis(this);
	BuildHome();
}

SLDSMenuWidget::~SLDSMenuWidget()
{
	if (Active.Pin().Get() == this) Active.Reset();
}

// ---------------------------------------------------------------- pages

void SLDSMenuWidget::BuildHome()
{
	Items.Reset();
	auto Button = [this](const FText& Label, TFunction<void()> Do)
	{
		FItem& I = Items.AddDefaulted_GetRef();
		I.Label = Label;
		I.OnActivate = MoveTemp(Do);
	};
	if (Mode == ELDSMenuMode::Main)
	{
		Button(LOCTEXT("PlaySurvival", "Play Survival"), [this] { OpenMap(TEXT("/Game/Maps/L_Town"), FString()); });   // the browser starts survival in the town square
		Button(LOCTEXT("Explore", "Explore"), [this] { OpenMap(TEXT("/Game/Maps/L_Woods"), ALDSExploreDirector::MapOptions()); });
		Button(LOCTEXT("Campaign", "Campaign"), [this] { OpenMap(TEXT("/Game/Maps/L_Town"), ALDSCampaignDirector::MapOptions()); });   // waves 1-10 in Chapmanville, then through the pillars to Bentley Branch
		Button(LOCTEXT("Settings", "Settings"), [this] { SetPage(EPage::Settings); });
		Button(LOCTEXT("Quit", "Quit"), [this]
		{
			UWorld* W = World.Get();
			UKismetSystemLibrary::QuitGame(W, W ? W->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
		});
		// "More ways to play": the single-player modes (Modes/*), then what still waits for another player (P7b) or the editor.
		auto Small = [this](const FText& Label, TFunction<void()> Do)
		{
			FItem& I = Items.AddDefaulted_GetRef();
			I.Label = Label;
			I.bSmall = true;
			I.bEnabled = static_cast<bool>(Do);
			I.OnActivate = MoveTemp(Do);
		};
		const FString Valley = TEXT("/Game/Maps/L_Woods");   // the monster and PvP modes, and the woods walk, are played in the wood
		const FString Town = TEXT("/Game/Maps/L_Town");
		Small(LOCTEXT("Rig", "Face the Rig"), [this, Valley] { OpenMap(Valley, ALDSModeDirector::MapOptions(ELDSModeKind::Rig)); });
		Small(LOCTEXT("Monsters", "Among monsters"), [this, Valley] { OpenMap(Valley, ALDSModeDirector::MapOptions(ELDSModeKind::Monsters)); });
		Small(LOCTEXT("WalkWoods", "Walk: the woods"), [this, Valley] { OpenMap(Valley, ALDSExploreDirector::WalkOptions(ELDSWalkStudy::Woods)); });
		Small(LOCTEXT("WalkTown", "Walk: Hospital"), [this, Town] { OpenMap(Town, ALDSExploreDirector::WalkOptions(ELDSWalkStudy::Town)); });
		Small(LOCTEXT("WalkRiver", "Walk: the river"), [this, Town] { OpenMap(Town, ALDSExploreDirector::WalkOptions(ELDSWalkStudy::River)); });
		Small(LOCTEXT("Build", "Build"), nullptr);
		// Multiplayer (LAN or a direct IP; Steam and EOS come later). Hosting opens the map as a listen server and waits for the others.
		Small(LOCTEXT("Duel", "Duel (host)"), [this, Valley] { OpenMap(Valley, ALDSPvpDirector::HostOptions(ELDSPvpKind::Duel)); });
		Small(LOCTEXT("GunGame", "Gun game (host)"), [this, Valley] { OpenMap(Valley, ALDSPvpDirector::HostOptions(ELDSPvpKind::GunGame)); });
		Small(LOCTEXT("HostCoop", "Host co-op"), [this, Town] { OpenMap(Town, TEXT("listen")); });
		Small(LOCTEXT("JoinGame", "Join (IP on clipboard)"), [this]
		{
			// Copy the host's address (a.b.c.d or a.b.c.d:port), then choose this; with nothing usable it tries this machine.
			FString Address;
			FPlatformApplicationMisc::ClipboardPaste(Address);
			Address = Address.TrimStartAndEnd();
			if (Address.IsEmpty() || Address.Len() > 64 || Address.Contains(TEXT(" "))) { Address = TEXT("127.0.0.1"); }
			if (UWorld* W = World.Get())
			{
				Sound(TEXT("chime"), 0.8f);
				if (APlayerController* PC = W->GetFirstPlayerController()) { PC->ClientTravel(Address, TRAVEL_Absolute); }
			}
		});
	}
	else
	{
		Button(LOCTEXT("Resume", "Resume"), [this] { OnResume.ExecuteIfBound(); });
		Button(LOCTEXT("Settings", "Settings"), [this] { SetPage(EPage::Settings); });
		Button(LOCTEXT("Restart", "Restart"), [this]
		{
			UWorld* W = World.Get();
			if (!W) return;
			FString Opts;
			for (const FString& Op : W->URL.Op)
			{
				if (!Opts.IsEmpty()) Opts += TEXT("?");
				Opts += Op;
			}
			const FString Map = UGameplayStatics::GetCurrentLevelName(W, true);
			OnResume.ExecuteIfBound();
			UGameplayStatics::OpenLevel(W, FName(*Map), true, Opts);
		});
		Button(LOCTEXT("QuitToMenu", "Quit to menu"), [this]
		{
			UWorld* W = World.Get();
			OnResume.ExecuteIfBound();
			if (W) UGameplayStatics::OpenLevel(W, FName(TEXT("/Game/Maps/L_MainMenu")));
		});
	}
}

void SLDSMenuWidget::BuildSettings()
{
	Items.Reset();
	const TWeakObjectPtr<UWorld> W = World;

	auto Choice = [this](const FText& Label, TArray<FText> Options, TFunction<int32()> Get, TFunction<void(int32)> Set)
	{
		FItem& I = Items.AddDefaulted_GetRef();
		I.Kind = FItem::EKind::Choice;
		I.Label = Label;
		I.Options = MoveTemp(Options);
		I.GetIndex = MoveTemp(Get);
		I.SetIndex = MoveTemp(Set);
	};
	auto Slider = [this](const FText& Label, float Min, float Max, float Step, TFunction<float()> Get, TFunction<void(float)> Set, TFunction<FText(float)> Fmt)
	{
		FItem& I = Items.AddDefaulted_GetRef();
		I.Kind = FItem::EKind::Slider;
		I.Label = Label;
		I.Min = Min; I.Max = Max; I.Step = Step;
		I.GetValue = MoveTemp(Get);
		I.SetValue = MoveTemp(Set);
		I.Format = MoveTemp(Fmt);
	};
	auto Percent = [](float V) { return FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(V))); };

	TArray<FText> Presets = FLDSMenuSettings::PresetNames();
	Presets.Add(LOCTEXT("Custom", "Custom"));
	Choice(LOCTEXT("Graphics", "Graphics quality"), Presets,
		[] { const int32 P = FLDSMenuSettings::GetPreset(); return P < 0 ? 4 : P; },
		[](int32 I) { if (I >= 0 && I <= 3) FLDSMenuSettings::SetPreset(I); });

	TArray<FText> Res;
	for (const FIntPoint& R : FLDSMenuSettings::Resolutions())
	{
		Res.Add(FText::FromString(FString::Printf(TEXT("%d × %d"), R.X, R.Y)));
	}
	Choice(LOCTEXT("Resolution", "Resolution"), Res, [] { return FLDSMenuSettings::GetResolutionIndex(); }, [](int32 I) { FLDSMenuSettings::SetResolutionIndex(I); });
	Choice(LOCTEXT("WindowMode", "Window mode"), { LOCTEXT("Windowed", "Windowed"), LOCTEXT("Borderless", "Borderless"), LOCTEXT("Fullscreen", "Fullscreen") },
		[] { return FLDSMenuSettings::GetWindowMode(); }, [](int32 I) { FLDSMenuSettings::SetWindowMode(I); });
	Slider(LOCTEXT("ScreenPct", "Resolution scale"), 50.f, 100.f, 5.f, [] { return FLDSMenuSettings::GetScreenPercent(); }, [](float V) { FLDSMenuSettings::SetScreenPercent(V); }, Percent);
	Slider(LOCTEXT("Fov", "Field of view"), 70.f, 110.f, 1.f, [] { return FLDSMenuSettings::GetFov(); }, [](float V) { FLDSMenuSettings::SetFov(V); },
		[](float V) { return FText::FromString(FString::Printf(TEXT("%d°"), FMath::RoundToInt(V))); });
	Slider(LOCTEXT("Sens", "Look sensitivity"), 0.2f, 3.f, 0.1f, [] { return FLDSMenuSettings::GetSensitivity(); }, [](float V) { FLDSMenuSettings::SetSensitivity(V); },
		[](float V) { return FText::FromString(FString::Printf(TEXT("%.1f×"), V)); });
	Choice(LOCTEXT("InvertY", "Invert Y axis"), { LOCTEXT("Off", "Off"), LOCTEXT("On", "On") },
		[] { return FLDSMenuSettings::GetInvertY() ? 1 : 0; }, [](int32 I) { FLDSMenuSettings::SetInvertY(I == 1); });
	auto Volume = [&](const FText& Label, ELDSAudioBus Bus)
	{
		Slider(Label, 0.f, 1.f, 0.05f, [Bus] { return FLDSMenuSettings::GetVolume(Bus); },
			[W, Bus](float V) { FLDSMenuSettings::SetVolume(W.Get(), Bus, V); }, [](float V) { return FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(V * 100.f))); });
	};
	Volume(LOCTEXT("Master", "Master volume"), ELDSAudioBus::Master);
	Volume(LOCTEXT("Sfx", "Effects volume"), ELDSAudioBus::SFX);
	Volume(LOCTEXT("Music", "Music volume"), ELDSAudioBus::Music);

	FItem& B = Items.AddDefaulted_GetRef();
	B.Label = LOCTEXT("Back", "Back");
	B.bBack = true;
	B.OnActivate = [this] { Back(); };
}

void SLDSMenuWidget::SetPage(EPage NewPage)
{
	if (NewPage == Page) return;
	Page = NewPage;
	PageTime = FSlateApplication::Get().GetCurrentTime();
	if (Page == EPage::Settings) { BuildSettings(); Selected = 0; }
	else
	{
		BuildHome();
		Selected = Mode == ELDSMenuMode::Pause ? 1 : 2;   // back on the Settings row
	}
}

void SLDSMenuWidget::OpenSettings() { SetPage(EPage::Settings); }
void SLDSMenuWidget::OpenHome() { SetPage(EPage::Home); }

// ---------------------------------------------------------------- actions

void SLDSMenuWidget::Sound(FName Name, float Volume) const
{
	if (UWorld* W = World.Get()) ULDSSound::PlayUI(W, Name, Volume);
}

void SLDSMenuWidget::OpenMap(const FString& Map, const FString& Options) const
{
	if (UWorld* W = World.Get())
	{
		Sound(TEXT("chime"), 0.8f);
		UGameplayStatics::OpenLevel(W, FName(*Map), true, Options);
	}
}

void SLDSMenuWidget::Select(int32 Index, bool bSound)
{
	if (!IsSelectable(Index) || Index == Selected) return;
	Selected = Index;
	if (bSound) Sound(TEXT("click"), 0.25f);
}

void SLDSMenuWidget::SelectIndex(int32 Index) { Select(Index, false); }

void SLDSMenuWidget::Move(int32 Dir)
{
	const int32 N = Items.Num();
	int32 I = Selected;
	for (int32 Step = 0; Step < N; ++Step)
	{
		I = (I + Dir + N) % N;
		if (IsSelectable(I)) { Select(I, true); return; }
	}
}

void SLDSMenuWidget::Adjust(int32 Dir)
{
	if (!Items.IsValidIndex(Selected)) return;
	FItem& It = Items[Selected];
	if (It.Kind == FItem::EKind::Choice)
	{
		const int32 Cur = It.GetIndex();
		const int32 New = FMath::Clamp(Cur + Dir, 0, It.Options.Num() - 1);
		if (New != Cur) { It.SetIndex(New); Sound(TEXT("click"), 0.5f); }
	}
	else if (It.Kind == FItem::EKind::Slider)
	{
		const float Cur = It.GetValue();
		const float New = FMath::Clamp(FMath::GridSnap(Cur + Dir * It.Step, It.Step), It.Min, It.Max);
		if (!FMath::IsNearlyEqual(New, Cur)) { It.SetValue(New); Sound(TEXT("click"), 0.3f); }
	}
}

void SLDSMenuWidget::Activate(int32 Index)
{
	if (!Items.IsValidIndex(Index)) return;
	const TSharedRef<SLDSMenuWidget> Keep = SharedThis(this);   // a callback may tear the menu down
	FItem& It = Items[Index];
	if (!It.bEnabled) { Sound(TEXT("deny"), 0.6f); return; }
	if (It.Kind == FItem::EKind::Button)
	{
		Sound(TEXT("click"), 0.8f);
		if (It.OnActivate) It.OnActivate();
	}
	else if (It.Kind == FItem::EKind::Choice)
	{
		const int32 Cur = It.GetIndex();
		const int32 Max = It.Options.Num() - (It.Options.Num() == 5 ? 2 : 1);   // the preset's "Custom" entry is read-only
		It.SetIndex(Cur >= Max ? 0 : Cur + 1);
		Sound(TEXT("click"), 0.5f);
	}
}

void SLDSMenuWidget::Back()
{
	if (Page == EPage::Settings) { SetPage(EPage::Home); Sound(TEXT("click"), 0.5f); }
	else if (Mode == ELDSMenuMode::Pause) OnResume.ExecuteIfBound();
}

void SLDSMenuWidget::SetSliderFromX(int32 Index, float LocalX)
{
	if (!Items.IsValidIndex(Index) || !Layout.Controls.IsValidIndex(Index)) return;
	FItem& It = Items[Index];
	if (It.Kind != FItem::EKind::Slider) return;
	const FBox2D& Z = Layout.Controls[Index];
	const float TrackW = Z.GetSize().X - 110.f * Layout.S;
	const float T = FMath::Clamp((LocalX - Z.Min.X) / FMath::Max(1.f, TrackW), 0.f, 1.f);
	const float V = FMath::Clamp(FMath::GridSnap(It.Min + T * (It.Max - It.Min), It.Step), It.Min, It.Max);
	if (!FMath::IsNearlyEqual(V, It.GetValue())) It.SetValue(V);
}

bool SLDSMenuWidget::SimulateNav(const FString& What)
{
	if (What == TEXT("up")) Move(-1);
	else if (What == TEXT("down")) Move(1);
	else if (What == TEXT("left")) Adjust(-1);
	else if (What == TEXT("right")) Adjust(1);
	else if (What == TEXT("confirm")) Activate(Selected);
	else if (What == TEXT("back")) Back();
	else return false;
	return true;
}

FString SLDSMenuWidget::Describe() const
{
	return FString::Printf(TEXT("mode=%s page=%s selected=%d (%s) items=%d"), Mode == ELDSMenuMode::Pause ? TEXT("pause") : TEXT("main"),
		Page == EPage::Settings ? TEXT("settings") : TEXT("home"), Selected,
		Items.IsValidIndex(Selected) ? *Items[Selected].Label.ToString() : TEXT("-"), Items.Num());
}

// ---------------------------------------------------------------- layout

void SLDSMenuWidget::ComputeLayout(const FVector2D& Size) const
{
	FLayout& L = Layout;
	L.Size = Size;
	L.S = FMath::Clamp(static_cast<float>(Size.Y) / 1080.f, 0.5f, 2.5f);
	const float S = L.S;
	const int32 N = Items.Num();
	L.Rects.Init(FBox2D(ForceInit), N);
	L.Controls.Init(FBox2D(ForceInit), N);
	auto Make = [](FVector2D P, FVector2D Sz) { return FBox2D(P, P + Sz); };

	if (Page == EPage::Home && Mode == ELDSMenuMode::Main)
	{
		const float X = 120.f * S, W = 520.f * S, H = 64.f * S, Gap = 10.f * S;
		float Y = 372.f * S;
		int32 I = 0;
		for (; I < N && !Items[I].bSmall; ++I)
		{
			L.Rects[I] = Make(FVector2D(X, Y), FVector2D(W, H));
			Y += H + Gap;
		}
		Y += 14.f * S;
		L.HeadingPos = FVector2D(X, Y);
		Y += 38.f * S;
		const float CW = (W - Gap) * 0.5f, CH = 42.f * S;
		for (int32 K = 0; I < N; ++I, ++K)
		{
			L.Rects[I] = Make(FVector2D(X + (K % 2) * (CW + Gap), Y + (K / 2) * (CH + Gap)), FVector2D(CW, CH));
		}
	}
	else if (Page == EPage::Home)
	{
		const float PW = 560.f * S, HeadH = 96.f * S, H = 62.f * S, Gap = 12.f * S;
		const float PH = HeadH + 26.f * S + N * H + (N - 1) * Gap + 38.f * S;
		L.Panel = Make(FVector2D((Size.X - PW) * 0.5f, (Size.Y - PH) * 0.5f), FVector2D(PW, PH));
		L.Header = Make(L.Panel.Min, FVector2D(PW, HeadH));
		float Y = L.Panel.Min.Y + HeadH + 26.f * S;
		for (int32 I = 0; I < N; ++I, Y += H + Gap)
		{
			L.Rects[I] = Make(FVector2D(L.Panel.Min.X + 60.f * S, Y), FVector2D(PW - 120.f * S, H));
		}
	}
	else
	{
		const float PW = 1100.f * S, HeadH = 96.f * S, RowH = 52.f * S;
		const int32 Rows = N - 1;
		const float PH = HeadH + 24.f * S + Rows * RowH + 16.f * S + 64.f * S + 30.f * S;
		L.Panel = Make(FVector2D((Size.X - PW) * 0.5f, FMath::Max(10.f * S, (Size.Y - PH) * 0.5f)), FVector2D(PW, PH));
		L.Header = Make(L.Panel.Min, FVector2D(PW, HeadH));
		float Y = L.Panel.Min.Y + HeadH + 24.f * S;
		L.ControlX = L.Panel.Min.X + 540.f * S;
		for (int32 I = 0; I < Rows; ++I, Y += RowH)
		{
			L.Rects[I] = Make(FVector2D(L.Panel.Min.X + 30.f * S, Y), FVector2D(PW - 60.f * S, RowH));
			L.Controls[I] = Make(FVector2D(L.ControlX, Y), FVector2D(L.Panel.Max.X - 60.f * S - L.ControlX, RowH));
		}
		Y += 16.f * S;
		L.Rects[Rows] = Make(FVector2D(L.Panel.Min.X + (PW - 300.f * S) * 0.5f, Y), FVector2D(300.f * S, 64.f * S));
	}
}

int32 SLDSMenuWidget::ItemAt(const FVector2D& Local) const
{
	for (int32 I = 0; I < Layout.Rects.Num(); ++I)
	{
		if (Layout.Rects[I].IsInside(Local)) return I;
	}
	return INDEX_NONE;
}

// ---------------------------------------------------------------- input

FReply SLDSMenuWidget::OnKeyDown(const FGeometry& Geometry, const FKeyEvent& E)
{
	const FKey K = E.GetKey();
	if (K == EKeys::Up || K == EKeys::W || K == EKeys::Gamepad_DPad_Up || K == EKeys::Gamepad_LeftStick_Up) { Move(-1); return FReply::Handled(); }
	if (K == EKeys::Down || K == EKeys::S || K == EKeys::Gamepad_DPad_Down || K == EKeys::Gamepad_LeftStick_Down) { Move(1); return FReply::Handled(); }
	if (K == EKeys::Left || K == EKeys::A || K == EKeys::Gamepad_DPad_Left || K == EKeys::Gamepad_LeftStick_Left) { Adjust(-1); return FReply::Handled(); }
	if (K == EKeys::Right || K == EKeys::D || K == EKeys::Gamepad_DPad_Right || K == EKeys::Gamepad_LeftStick_Right) { Adjust(1); return FReply::Handled(); }
	if (K == EKeys::Enter || K == EKeys::SpaceBar || K == EKeys::Gamepad_FaceButton_Bottom)
	{
		if (!E.IsRepeat()) Activate(Selected);
		return FReply::Handled();
	}
	if (K == EKeys::Escape || K == EKeys::BackSpace || K == EKeys::Gamepad_FaceButton_Right || K == EKeys::Gamepad_Special_Left)
	{
		if (!E.IsRepeat()) Back();
		return FReply::Handled();
	}
	if (K == EKeys::Gamepad_Special_Right && Mode == ELDSMenuMode::Pause)
	{
		OnResume.ExecuteIfBound();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply SLDSMenuWidget::OnMouseMove(const FGeometry& Geo, const FPointerEvent& E)
{
	ComputeLayout(FVector2D(Geo.GetLocalSize()));
	const FVector2D Local = Geo.AbsoluteToLocal(E.GetScreenSpacePosition());
	if (bDragging) { SetSliderFromX(Selected, Local.X); return FReply::Handled(); }
	if (E.GetCursorDelta().IsNearlyZero()) return FReply::Handled();   // Slate also fires synthetic moves when the layout changes
	const int32 I = ItemAt(Local);
	if (I != INDEX_NONE) Select(I, true);
	return FReply::Handled();
}

FReply SLDSMenuWidget::OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E)
{
	if (E.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Handled();
	ComputeLayout(FVector2D(Geo.GetLocalSize()));
	const FVector2D Local = Geo.AbsoluteToLocal(E.GetScreenSpacePosition());
	const int32 I = ItemAt(Local);
	FReply Reply = FReply::Handled().SetUserFocus(AsShared(), EFocusCause::Mouse);
	if (I == INDEX_NONE) return Reply;
	Pressed = I;
	if (!Items[I].bEnabled) { Sound(TEXT("deny"), 0.6f); return Reply; }
	Select(I, false);
	FItem& It = Items[I];
	if (It.Kind == FItem::EKind::Slider && Layout.Controls[I].IsInside(Local))
	{
		bDragging = true;
		SetSliderFromX(I, Local.X);
		return Reply.CaptureMouse(AsShared());
	}
	if (It.Kind == FItem::EKind::Choice)
	{
		if (Layout.Controls[I].IsInside(Local) || Local.X > Layout.ControlX - 40.f * Layout.S)
		{
			Adjust(Local.X < Layout.Controls[I].GetCenter().X ? -1 : 1);
		}
	}
	return Reply;
}

FReply SLDSMenuWidget::OnMouseButtonUp(const FGeometry& Geo, const FPointerEvent& E)
{
	if (E.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Handled();
	ComputeLayout(FVector2D(Geo.GetLocalSize()));
	const FVector2D Local = Geo.AbsoluteToLocal(E.GetScreenSpacePosition());
	FReply Reply = FReply::Handled();
	if (bDragging) { bDragging = false; Reply.ReleaseMouseCapture(); }
	const int32 I = ItemAt(Local);
	if (I != INDEX_NONE && I == Pressed && Items.IsValidIndex(I) && Items[I].Kind == FItem::EKind::Button && Items[I].bEnabled)
	{
		Activate(I);
	}
	Pressed = INDEX_NONE;
	return Reply;
}

void SLDSMenuWidget::OnMouseLeave(const FPointerEvent& E) {}

FCursorReply SLDSMenuWidget::OnCursorQuery(const FGeometry& Geo, const FPointerEvent& E) const
{
	return FCursorReply::Cursor(EMouseCursor::Default);
}

// ---------------------------------------------------------------- painting

int32 SLDSMenuWidget::OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out,
	int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const
{
	using namespace LDSMenuUI;
	if (!FSlateApplication::IsInitialized()) return LayerId;
	const FVector2D Area = FVector2D(Geo.GetLocalSize());
	ComputeLayout(Area);
	const float S = Layout.S;
	FPainter P{ Geo, Out, LayerId, S };
	const double Now = FSlateApplication::Get().GetCurrentTime();
	const float Open = Smooth(static_cast<float>(Now - OpenTime) / 0.6f);
	P.Fade = Open;

	const bool bMainHome = Page == EPage::Home && Mode == ELDSMenuMode::Main;

	// ---- Backdrop shading over the 3D scene
	if (bMainHome)
	{
		P.Gradient(FVector2D::ZeroVector, FVector2D(Area.X * 0.62f, Area.Y), FLinearColor(0.02f, 0.014f, 0.01f, 0.9f), FLinearColor(0.02f, 0.014f, 0.01f, 0.f), true);
		P.Gradient(FVector2D::ZeroVector, FVector2D(Area.X, Area.Y * 0.22f), FLinearColor(0.f, 0.f, 0.f, 0.5f), FLinearColor(0.f, 0.f, 0.f, 0.f), false);
		P.Gradient(FVector2D(0.f, Area.Y * 0.8f), FVector2D(Area.X, Area.Y * 0.2f), FLinearColor(0.f, 0.f, 0.f, 0.f), FLinearColor(0.f, 0.f, 0.f, 0.6f), false);
	}
	else
	{
		P.Box(FVector2D::ZeroVector, Area, FLinearColor(0.012f, 0.008f, 0.005f, Mode == ELDSMenuMode::Pause ? 0.5f : 0.55f));
	}

	auto Reveal = [&](int32 I) -> float { return Smooth(static_cast<float>(Now - PageTime - 0.05 * I - 0.1) / 0.35f); };

	// ---- A plate with a double brass edge on dark wood, with a faint grain
	auto DrawPanel = [&](const FBox2D& B)
	{
		P.Next();
		P.Rect(B, WithA(Wood, 0.95f));
		const FVector2D Sz = B.GetSize();
		for (float Y = 6.f * S; Y < Sz.Y; Y += 7.f * S)
		{
			const float H = FMath::Frac(FMath::Sin(Y * 12.9898f) * 43758.5453f);
			P.Box(B.Min + FVector2D(0.f, Y), FVector2D(Sz.X, FMath::Max(1.f, S)), FLinearColor(0.12f, 0.07f, 0.035f, 0.05f + 0.08f * H));
		}
		P.Frame(B.Min, Sz, Brass, 2.f * S);
		P.Frame(B.Min + FVector2D(7.f * S, 7.f * S), Sz - FVector2D(14.f * S, 14.f * S), WithA(Brass, 0.35f), S);
	};
	auto DrawHeader = [&](const FBox2D& B, const FText& Title)
	{
		P.Next();
		const FVector2D Pos = B.Min + FVector2D(14.f * S, 14.f * S), Sz = B.GetSize() - FVector2D(28.f * S, 28.f * S);
		P.Box(Pos, Sz, Parchment);
		P.Gradient(Pos, FVector2D(Sz.X, Sz.Y * 0.5f), FLinearColor(1.f, 0.95f, 0.8f, 0.28f), FLinearColor(1.f, 0.95f, 0.8f, 0.f), false);
		P.Frame(Pos + FVector2D(5.f * S, 5.f * S), Sz - FVector2D(10.f * S, 10.f * S), WithA(Ink, 0.45f), S);
		P.TextC(Pos + Sz * 0.5f, 0.5f, Title, MakeFont(EFace::Rye, 44.f * S), Ink, 0.f);
	};

	// ---- The title block
	if (bMainHome)
	{
		P.Next();
		const float X = 120.f * S;
		const FText T1 = LOCTEXT("TitleA", "Latter day"), T2 = LOCTEXT("TitleB", "saints");
		const FSlateFontInfo TF = MakeFont(EFace::Rye, 94.f * S);
		const float Rise = (1.f - Smooth(static_cast<float>(Now - OpenTime) / 0.9f)) * 18.f * S;
		P.Text(FVector2D(X - 4.f * S, 42.f * S + Rise), T1, TF, Bone, 0.9f);
		P.Text(FVector2D(X - 4.f * S, 42.f * S + 90.f * S + Rise), T2, TF, Bone, 0.9f);
		// subtitle on a parchment ribbon
		const FText Sub = LOCTEXT("Subtitle", "Chapmanville 1863");
		const FSlateFontInfo SF = MakeFont(EFace::FellSC, 34.f * S);
		const FVector2D SS = P.Size(Sub, SF);
		const FVector2D RP(X, 286.f * S + Rise), RS(SS.X + 64.f * S, SS.Y + 14.f * S);
		P.Box(RP, RS, WithA(Brass, 0.97f));
		P.Gradient(RP, FVector2D(RS.X, RS.Y * 0.5f), FLinearColor(1.f, 0.93f, 0.7f, 0.3f), FLinearColor(1.f, 0.93f, 0.7f, 0.f), false);
		P.Frame(RP + FVector2D(4.f * S, 4.f * S), RS - FVector2D(8.f * S, 8.f * S), WithA(Ink, 0.55f), S);
		P.Box(RP + FVector2D(-10.f * S, 0.f), FVector2D(10.f * S, RS.Y), Oxide);
		P.Text(RP + FVector2D(32.f * S, 7.f * S), Sub, SF, Ink, 0.f);
	}
	else
	{
		DrawPanel(Layout.Panel);
		DrawHeader(Layout.Header, Page == EPage::Settings ? LOCTEXT("SettingsTitle", "Settings") : LOCTEXT("PausedTitle", "Paused"));
	}

	// ---- Items
	P.Next();
	for (int32 I = 0; I < Items.Num(); ++I)
	{
		const FItem& It = Items[I];
		const float R = Reveal(I);
		FPainter Q = P;
		Q.Fade = Open * R;
		const FVector2D Shift((R - 1.f) * 26.f * S, 0.f);
		const FBox2D B(Layout.Rects[I].Min + Shift, Layout.Rects[I].Max + Shift);
		const FVector2D Sz = B.GetSize();
		const bool bSel = (I == Selected);
		const bool bRow = (Page == EPage::Settings && !It.bBack);

		if (bRow)
		{
			if (bSel)
			{
				Q.Rect(B, FLinearColor(Brass.R, Brass.G, Brass.B, 0.16f));
				Q.Box(B.Min, FVector2D(4.f * S, Sz.Y), Brass);
			}
			Q.Box(FVector2D(B.Min.X, B.Max.Y - S), FVector2D(Sz.X, S), FLinearColor(Brass.R, Brass.G, Brass.B, 0.14f));
			Q.TextC(FVector2D(B.Min.X + 24.f * S, B.GetCenter().Y), 0.f, It.Label, MakeFont(EFace::Fell, 29.f * S), bSel ? FLinearColor(1.f, 0.96f, 0.85f) : Bone);

			const FBox2D Z(Layout.Controls[I].Min + Shift, Layout.Controls[I].Max + Shift);
			const FLinearColor Val = bSel ? BrassBright : Bone;
			if (It.Kind == FItem::EKind::Choice)
			{
				const int32 Cur = FMath::Clamp(It.GetIndex(), 0, It.Options.Num() - 1);
				Q.TextC(Z.GetCenter(), 0.5f, It.Options[Cur], MakeFont(EFace::Fell, 29.f * S), Val);
				const int32 Real = It.Options.Num() - (It.Options.Num() == 5 ? 1 : 0);
				for (int32 Side = -1; Side <= 1; Side += 2)
				{
					const bool bOk = Side < 0 ? Cur > 0 : Cur < Real - 1;
					const FVector2D C(Side < 0 ? Z.Min.X + 14.f * S : Z.Max.X - 14.f * S, Z.GetCenter().Y);
					const FLinearColor Col = bOk ? (bSel ? BrassBright : Brass) : WithA(Brass, 0.2f);
					const float A = FMath::DegreesToRadians(40.f);
					Q.Bar(C + FVector2D(Side * 3.f * S, -6.f * S), FVector2D(14.f * S, 3.f * S), Side < 0 ? -A : A, Col);
					Q.Bar(C + FVector2D(Side * 3.f * S, 6.f * S), FVector2D(14.f * S, 3.f * S), Side < 0 ? A : -A, Col);
				}
			}
			else if (It.Kind == FItem::EKind::Slider)
			{
				const float V = It.GetValue();
				const float T = (V - It.Min) / FMath::Max(KINDA_SMALL_NUMBER, It.Max - It.Min);
				const float TrackW = Z.GetSize().X - 110.f * S;
				const FVector2D TP(Z.Min.X, Z.GetCenter().Y - 3.f * S);
				Q.Box(TP, FVector2D(TrackW, 6.f * S), FLinearColor(0.f, 0.f, 0.f, 0.55f));
				Q.Box(TP, FVector2D(TrackW * T, 6.f * S), bSel ? BrassBright : Brass);
				Q.Frame(TP - FVector2D(S, S), FVector2D(TrackW + 2.f * S, 8.f * S), WithA(Brass, 0.4f), S);
				const FVector2D KP(Z.Min.X + TrackW * T - 6.f * S, Z.GetCenter().Y - 13.f * S);
				Q.Box(KP, FVector2D(12.f * S, 26.f * S), ParchmentLight);
				Q.Frame(KP, FVector2D(12.f * S, 26.f * S), Ink, S);
				Q.TextC(FVector2D(Z.Max.X, Z.GetCenter().Y), 1.f, It.Format ? It.Format(V) : FText::GetEmpty(), MakeFont(EFace::Fell, 29.f * S), Val);
			}
		}
		else
		{
			const bool bOn = bSel && It.bEnabled;
			if (!It.bEnabled)
			{
				Q.Rect(B, FLinearColor(0.03f, 0.022f, 0.015f, 0.55f));
				Q.Frame(B.Min, Sz, WithA(Brass, 0.22f), S);
				Q.TextC(FVector2D(B.Min.X + 16.f * S, B.GetCenter().Y), 0.f, It.Label, MakeFont(EFace::FellSC, 24.f * S), FLinearColor(Bone.R, Bone.G, Bone.B, 0.55f), 0.5f);
				if (!It.Note.IsEmpty())
				{
					Q.TextC(FVector2D(B.Max.X - 14.f * S, B.GetCenter().Y), 1.f, It.Note, MakeFont(EFace::FellItalic, 18.f * S), FLinearColor(Brass.R, Brass.G, Brass.B, 0.6f), 0.5f);
				}
			}
			else
			{
				Q.Rect(B, bOn ? Parchment : WithA(Plate, 0.88f));
				if (bOn) Q.Gradient(B.Min, FVector2D(Sz.X, Sz.Y * 0.55f), FLinearColor(1.f, 0.95f, 0.8f, 0.3f), FLinearColor(1.f, 0.95f, 0.8f, 0.f), false);
				Q.Frame(B.Min, Sz, bOn ? BrassBright : WithA(Brass, 0.55f), 2.f * S);
				Q.Frame(B.Min + FVector2D(5.f * S, 5.f * S), Sz - FVector2D(10.f * S, 10.f * S), bOn ? WithA(Ink, 0.4f) : WithA(Brass, 0.2f), S);
				const float FS = It.bBack ? 30.f : (It.bSmall ? 21.f : 33.f);   // the small grid cells are half width
				if (It.bBack)
				{
					Q.TextC(B.GetCenter(), 0.5f, It.Label, MakeFont(EFace::Fell, FS * S), bOn ? Ink : Bone, bOn ? 0.f : 0.8f);
				}
				else
				{
					Q.TextC(FVector2D(B.Min.X + (It.bSmall ? 14.f : 28.f) * S, B.GetCenter().Y), 0.f, It.Label, MakeFont(EFace::Fell, FS * S), bOn ? Ink : Bone, bOn ? 0.f : 0.8f);
					if (bOn && !It.bSmall) Q.Bar(FVector2D(B.Max.X - 28.f * S, B.GetCenter().Y), FVector2D(11.f * S, 11.f * S), FMath::DegreesToRadians(45.f), Oxide);
				}
			}
		}
	}

	// ---- Heading over the disabled modes, and the hint line
	if (bMainHome)
	{
		P.Next();
		FPainter Q = P;
		Q.Fade = Open * Reveal(4);
		const FVector2D H = Layout.HeadingPos;
		const FText T = LOCTEXT("MoreModes", "More ways to play");
		const FSlateFontInfo F = MakeFont(EFace::FellSC, 24.f * S);
		const FVector2D TS = Q.Size(T, F);
		Q.Text(H + FVector2D(0.f, 2.f * S), T, F, BoneDim);
		Q.Box(H + FVector2D(TS.X + 16.f * S, TS.Y * 0.6f), FVector2D(FMath::Max(0.f, 520.f * S - TS.X - 16.f * S), S), WithA(Brass, 0.4f));
	}
	{
		P.Next();
		const FText Hint = Page == EPage::Settings
			? LOCTEXT("HintS", "Up and Down choose     Left and Right change     Esc back")
			: LOCTEXT("HintH", "Up and Down choose     Enter confirm");
		const FVector2D At = bMainHome ? FVector2D(120.f * S, Area.Y - 52.f * S) : FVector2D(Area.X * 0.5f, Area.Y - 52.f * S);
		P.TextC(At, bMainHome ? 0.f : 0.5f, Hint, MakeFont(EFace::FellItalic, 22.f * S), BoneDim);
	}
	return P.Layer + 1;
}

#undef LOCTEXT_NAMESPACE
