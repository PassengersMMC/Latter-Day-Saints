#include "UI/LDSHUDWidget.h"

#include "UI/LDSHUDSubsystem.h"
#include "Engine/Texture2D.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Misc/Paths.h"

namespace
{
	// The browser's palette (index.html :root).
	const FLinearColor Bone(0.925f, 0.886f, 0.800f);       // #ece2cc
	const FLinearColor BoneDim(0.925f, 0.886f, 0.800f, 0.66f);
	const FLinearColor Brass(0.839f, 0.651f, 0.290f);      // #d6a64a
	const FLinearColor Oxide(0.64f, 0.20f, 0.14f);         // #a23222, a touch brighter on screen
	const FLinearColor OxideBright(0.93f, 0.26f, 0.18f);
	const FLinearColor Soot(0.03f, 0.024f, 0.016f, 0.62f); // rgba(8,6,4,.62)
	const FLinearColor Ink(0.f, 0.f, 0.f, 0.78f);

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
		if (Comp.IsValid())
		{
			return FSlateFontInfo(Comp, Px);
		}
		return FCoreStyle::GetDefaultFontStyle("Bold", Px);
	}

	/** Paints in 1080p-ish units scaled by S. */
	struct FPainter
	{
		const FGeometry& G;
		FSlateWindowElementList& Out;
		int32 Layer;
		float S;
		const FSlateBrush* White = FCoreStyle::Get().GetBrush("GenericWhiteBox");
		TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();

		void Box(FVector2D Pos, FVector2D Size, const FLinearColor& C) const
		{
			if (C.A <= 0.003f) return;
			FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(Size), FSlateLayoutTransform(FVector2f(Pos))), White, ESlateDrawEffect::None, C);
		}
		void Frame(FVector2D Pos, FVector2D Size, const FLinearColor& C, float T = 1.f) const
		{
			Box(Pos, FVector2D(Size.X, T), C);
			Box(FVector2D(Pos.X, Pos.Y + Size.Y - T), FVector2D(Size.X, T), C);
			Box(Pos, FVector2D(T, Size.Y), C);
			Box(FVector2D(Pos.X + Size.X - T, Pos.Y), FVector2D(T, Size.Y), C);
		}
		// A rotated bar of Size centred on Centre.
		void Bar(FVector2D Centre, FVector2D Size, float Radians, const FLinearColor& C) const
		{
			if (C.A <= 0.003f) return;
			FSlateDrawElement::MakeRotatedBox(Out, Layer,
				G.ToPaintGeometry(FVector2f(Size), FSlateLayoutTransform(FVector2f(Centre - Size * 0.5f))), White,
				ESlateDrawEffect::None, Radians, TOptional<FVector2D>(Size * 0.5f), FSlateDrawElement::RelativeToElement, C);
		}
		FVector2D Size(const FText& T, const FSlateFontInfo& F) const { return FVector2D(Measure->Measure(T, F)); }
		void Text(FVector2D Pos, const FText& T, const FSlateFontInfo& F, const FLinearColor& C, bool bShadow = true) const
		{
			if (T.IsEmpty() || C.A <= 0.003f) return;
			if (bShadow)
			{
				const float O = FMath::Max(1.f, S * 1.5f);
				FSlateDrawElement::MakeText(Out, Layer, G.ToPaintGeometry(FVector2f(1.f, 1.f), FSlateLayoutTransform(FVector2f(Pos + FVector2D(O, O)))),
					T, F, ESlateDrawEffect::None, FLinearColor(0.f, 0.f, 0.f, C.A * 0.8f));
			}
			FSlateDrawElement::MakeText(Out, Layer, G.ToPaintGeometry(FVector2f(1.f, 1.f), FSlateLayoutTransform(FVector2f(Pos))), T, F, ESlateDrawEffect::None, C);
		}
		// Anchor: 0 left, 0.5 centre, 1 right of Pos.X.
		void TextAt(FVector2D Pos, float Anchor, const FText& T, const FSlateFontInfo& F, const FLinearColor& C, bool bShadow = true) const
		{
			Pos.X -= Size(T, F).X * Anchor;
			Text(Pos, T, F, C, bShadow);
		}
		void Plate(FVector2D Pos, FVector2D Sz, bool bRuleLeft = true) const
		{
			Box(Pos, Sz, Soot);
			Frame(Pos, Sz, FLinearColor(Brass.R, Brass.G, Brass.B, 0.22f), 1.f);
			if (bRuleLeft) Box(Pos, FVector2D(3.f * S, Sz.Y), FLinearColor(Brass.R, Brass.G, Brass.B, 0.9f));
		}
		int32 Next() { return ++Layer; }
	};

	float Smooth(float T) { T = FMath::Clamp(T, 0.f, 1.f); return T * T * (3.f - 2.f * T); }
	FText Num(int32 N) { return FText::AsNumber(N); }
	FLinearColor WithA(const FLinearColor& C, float A) { return FLinearColor(C.R, C.G, C.B, C.A * A); }
}

void SLDSHUDWidget::Construct(const FArguments& Args)
{
	Owner = Args._Owner;
	SetCanTick(false);
	ForceVolatile(true);
	SetVisibility(EVisibility::HitTestInvisible);
}

int32 SLDSHUDWidget::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
	FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const ULDSHUDSubsystem* Sub = Owner.Get();
	if (!Sub || !FSlateApplication::IsInitialized())
	{
		return LayerId;
	}
	const FLDSHUDModel& M = Sub->GetModel();
	const FVector2D Area = FVector2D(Geometry.GetLocalSize());
	const float S = FMath::Clamp(Area.Y / 1080.f, 0.55f, 2.f);
	FPainter P{ Geometry, Out, LayerId, S };
	const FVector2D C = Area * 0.5;
	const float Margin = 40.f * S;

	// ---- Vignettes: damage flash and the slow low-health throb
	{
		UTexture2D* Tex = Sub->GetVignetteTexture();
		const float A = FMath::Clamp(M.HurtVignette * 0.85f + M.LowPulse * 0.45f, 0.f, 1.f);
		if (Tex && A > 0.01f)
		{
			const_cast<SLDSHUDWidget*>(this)->VignetteBrush.SetResourceObject(Tex);
			const_cast<SLDSHUDWidget*>(this)->VignetteBrush.ImageSize = FVector2f(256.f, 256.f);
			const_cast<SLDSHUDWidget*>(this)->VignetteBrush.DrawAs = ESlateBrushDrawType::Image;
			FSlateDrawElement::MakeBox(Out, P.Next(), Geometry.ToPaintGeometry(FVector2f(Area), FSlateLayoutTransform()),
				&VignetteBrush, ESlateDrawEffect::None, FLinearColor(0.72f, 0.04f, 0.03f, A));
		}
	}

	// ---- Damage direction: a short arc on a ring round the crosshair, pointing at whatever hurt you
	P.Next();
	for (const FLDSHUDModel::FDirHit& H : M.Hurt)
	{
		const float Life = 2.4f;
		const float Fade = FMath::Clamp(1.f - H.Age / Life, 0.f, 1.f) * Smooth(H.Age / 0.05f);
		// The subsystem stores the bearing relative to the camera; recomputed every frame there.
		const float Rel = FMath::DegreesToRadians(H.Pos.X);
		const float Radius = Area.Y * 0.205f;
		const int32 Segs = 9;
		for (int32 I = 0; I < Segs; ++I)
		{
			const float T = (static_cast<float>(I) / (Segs - 1)) * 2.f - 1.f;              // -1..1 along the arc
			const float Ang = Rel + T * FMath::DegreesToRadians(17.f);
			const float Taper = 1.f - FMath::Abs(T) * 0.8f;
			const FVector2D Pos = C + FVector2D(FMath::Sin(Ang), -FMath::Cos(Ang)) * Radius;
			P.Bar(Pos, FVector2D(8.f * S, (22.f * Taper + 4.f) * S), Ang, FLinearColor(OxideBright.R, OxideBright.G, OxideBright.B, Fade * Taper * 0.95f * H.Strength));
		}
	}

	// ---- Crosshair
	if (M.bShowCrosshair && !M.bCombatHidden)
	{
		P.Next();
		const float Gap = M.Gap * S;
		const float Len = 11.f * S, Th = 2.f * S;
		const FLinearColor Col(Bone.R, Bone.G, Bone.B, 0.95f);
		const FLinearColor Edge(0.f, 0.f, 0.f, 0.55f);
		auto Tick = [&](float Dx, float Dy)
		{
			const bool bHoriz = Dx != 0.f;
			const FVector2D Sz = bHoriz ? FVector2D(Len, Th) : FVector2D(Th, Len);
			const FVector2D Centre = C + FVector2D(Dx, Dy) * (Gap + Len * 0.5f);
			P.Box(Centre - Sz * 0.5 - FVector2D(S, S), Sz + FVector2D(2.f * S, 2.f * S), Edge);
			P.Box(Centre - Sz * 0.5, Sz, Col);
		};
		if (!M.bMeleeDot)
		{
			Tick(-1, 0); Tick(1, 0); Tick(0, 1);
			Tick(0, -1);
		}
		const float Dot = 3.f * S;
		P.Box(C - FVector2D(Dot * 0.5 + S, Dot * 0.5 + S), FVector2D(Dot + 2.f * S, Dot + 2.f * S), Edge);
		P.Box(C - FVector2D(Dot * 0.5, Dot * 0.5), FVector2D(Dot, Dot), Col);
	}

	// ---- Hit marker: four diagonal ticks that spring out and fade. Kills are red and larger; headshots are brass.
	{
		const float Life = M.bHitKill ? 0.55f : 0.22f;
		if (M.HitAge < Life && !M.bCombatHidden)
		{
			P.Next();
			const float T = M.HitAge / Life;
			const FLinearColor Col = M.bHitKill ? OxideBright : (M.bHitHead ? Brass : Bone);
			const float Out0 = (M.bHitKill ? 11.f : 8.f) * S + T * 7.f * S;
			const float Len = (M.bHitKill ? 15.f : 10.f) * S * (M.bHitHead ? 1.2f : 1.f);
			const float Th = (M.bHitKill ? 3.4f : 2.4f) * S;
			const float A = 1.f - Smooth((T - 0.35f) / 0.65f);
			for (int32 I = 0; I < 4; ++I)
			{
				const float Ang = FMath::DegreesToRadians(45.f + 90.f * I);
				const FVector2D Dir(FMath::Cos(Ang), FMath::Sin(Ang));
				const FVector2D Pos = C + Dir * (Out0 + Len * 0.5f);
				P.Bar(Pos + FVector2D(S, S), FVector2D(Len, Th), Ang, FLinearColor(0.f, 0.f, 0.f, 0.6f * A));
				P.Bar(Pos, FVector2D(Len, Th), Ang, FLinearColor(Col.R, Col.G, Col.B, A));
			}
			if (M.bHitHead && !M.bHitKill)
			{
				P.Box(C + FVector2D(-2.f * S, -Out0 - Len - 9.f * S), FVector2D(4.f * S, 4.f * S), WithA(Brass, A));
			}
		}
	}

	// ---- Round plate, top left
	if (M.bWaves && !M.bCombatHidden)
	{
		P.Next();
		const FVector2D Pos(Margin, Margin * 0.85f);
		const FVector2D Sz(300.f * S, 122.f * S);
		P.Plate(Pos, Sz);
		const bool bLull = M.bLull;
		const int32 ShownWave = bLull ? M.Wave + 1 : FMath::Max(1, M.Wave);
		P.Text(Pos + FVector2D(22.f, 8.f) * S, FText::FromString(TEXT("Wave")), MakeFont(EFace::FellSC, 19.f * S), BoneDim);
		P.Text(Pos + FVector2D(20.f, 24.f) * S, Num(ShownWave), MakeFont(EFace::Rye, 50.f * S), Bone);
		const float X2 = Pos.X + 130.f * S;
		if (bLull && !M.bWiped)
		{
			const int32 Sec = FMath::CeilToInt(M.LullLeft);
			P.Text(FVector2D(X2, Pos.Y + 12.f * S), FText::FromString(M.Wave == 0 ? TEXT("The first wave in") : TEXT("Next wave in")), MakeFont(EFace::FellSC, 18.f * S), BoneDim);
			P.Text(FVector2D(X2, Pos.Y + 34.f * S), FText::FromString(FString::Printf(TEXT("%d:%02d"), Sec / 60, Sec % 60)), MakeFont(EFace::Slab, 36.f * S), Brass);
		}
		else
		{
			P.Text(FVector2D(X2, Pos.Y + 12.f * S), FText::FromString(TEXT("Remaining")), MakeFont(EFace::FellSC, 18.f * S), BoneDim);
			P.Text(FVector2D(X2, Pos.Y + 34.f * S), Num(M.Remaining), MakeFont(EFace::Slab, 36.f * S), M.Remaining <= 3 && M.Remaining > 0 ? Brass : Bone);
		}
		P.Text(Pos + FVector2D(22.f, 94.f) * S, FText::Format(FText::FromString(TEXT("{0} slain")), Num(M.Slain)), MakeFont(EFace::FellItalic, 17.f * S), BoneDim);
	}

	// ---- Walk counter, top right (only while the combat HUD is hidden, where the points would be)
	if (M.bCombatHidden && !M.Counter.IsEmpty())
	{
		P.Next();
		const float Right = Area.X - Margin;
		const float Y = Margin * 0.85f;
		P.TextAt(FVector2D(Right, Y), 1.f, FText::FromString(TEXT("Degrees")), MakeFont(EFace::FellSC, 19.f * S), BoneDim);
		P.TextAt(FVector2D(Right, Y + 20.f * S), 1.f, M.Counter, MakeFont(EFace::Slab, 44.f * S), Brass);
	}

	// ---- Points, top right, with their floating pop-ups
	if (!M.bCombatHidden)
	{
		P.Next();
		const float Right = Area.X - Margin;
		const float Y = Margin * 0.85f;
		P.TextAt(FVector2D(Right, Y), 1.f, FText::FromString(TEXT("Points")), MakeFont(EFace::FellSC, 19.f * S), BoneDim);
		const float Bump = 1.f + 0.18f * FMath::Clamp(M.PointsBump, 0.f, 1.f);
		const FSlateFontInfo PF = MakeFont(EFace::Slab, 44.f * S * Bump);
		P.TextAt(FVector2D(Right, Y + 20.f * S - (Bump - 1.f) * 40.f * S), 1.f, Num(M.PointsShown), PF, Brass);
		for (const FLDSHUDModel::FPop& Pop : M.Pops)
		{
			const float T = Pop.Age / Pop.Life;
			const float A = 1.f - Smooth((T - 0.45f) / 0.55f);
			const float Rise = Smooth(T * 1.6f) * 30.f * S;
			const FSlateFontInfo Fn = MakeFont(EFace::FellItalic, (Pop.bKill ? 32.f : 25.f) * S);
			P.TextAt(FVector2D(Right - Pop.Drift * S, Y + 84.f * S - Rise), 1.f, Pop.Text, Fn, WithA(Pop.bKill ? Bone : Brass, A));
		}
	}

	// ---- Kill feed, under the points
	if (!M.bCombatHidden)
	{
		P.Next();
		const float Right = Area.X - Margin;
		float Y = Margin * 0.85f + 140.f * S;
		const FSlateFontInfo Fn = MakeFont(EFace::Fell, 21.f * S);
		const FSlateFontInfo Fi = MakeFont(EFace::FellItalic, 19.f * S);
		for (const FLDSHUDModel::FFeedRow& R : M.Feed)
		{
			const float A = Smooth((R.Age) / 0.12f) * (1.f - Smooth((R.Age - 5.4f) / 0.8f));
			const FVector2D W1 = P.Size(R.Who, Fn), W2 = P.Size(R.Verb, Fi), W3 = P.Size(R.Whom, Fn);
			const float Gap = 8.f * S;
			const float Total = W1.X + (R.Verb.IsEmpty() ? 0.f : W2.X + Gap) + W3.X + (R.Who.IsEmpty() ? 0.f : Gap);
			const float RowH = 30.f * S;
			P.Box(FVector2D(Right - Total - 12.f * S, Y - 3.f * S), FVector2D(Total + 20.f * S, RowH), WithA(Soot, A * 0.85f));
			P.Box(FVector2D(Right + 5.f * S, Y - 3.f * S), FVector2D(3.f * S, RowH), WithA(R.bMine ? Brass : BoneDim, A));
			float X = Right - Total;
			if (!R.Who.IsEmpty()) { P.Text(FVector2D(X, Y), R.Who, Fn, WithA(R.bMine ? Brass : Bone, A)); X += W1.X + Gap; }
			if (!R.Verb.IsEmpty()) { P.Text(FVector2D(X, Y + 1.f * S), R.Verb, Fi, WithA(BoneDim, A)); X += W2.X + Gap; }
			P.Text(FVector2D(X, Y), R.Whom, Fn, WithA(Bone, A));
			Y += RowH + 4.f * S;
		}
	}

	// ---- Health, bottom left
	if ((M.bWaves || M.bHasWeapon) && !M.bCombatHidden)
	{
		P.Next();
		const FVector2D Sz(400.f * S, 66.f * S);
		const FVector2D Pos(Margin, Area.Y - Margin * 0.85f - Sz.Y);
		P.Plate(Pos, Sz);
		const float Frac = FMath::Clamp(M.Health / FMath::Max(1.f, M.MaxHealth), 0.f, 1.f);
		const float Ghost = FMath::Clamp(M.HealthGhost / FMath::Max(1.f, M.MaxHealth), 0.f, 1.f);
		const bool bLow = Frac < 0.35f;
		const float Pulse = bLow ? 0.5f + 0.5f * FMath::Sin(Sub->GetWorld()->GetTimeSeconds() * 6.f) : 0.f;
		const FLinearColor Fill = bLow ? FLinearColor::LerpUsingHSV(Oxide, OxideBright, Pulse) : (Frac < 0.6f ? Brass : Bone);
		P.Text(Pos + FVector2D(20.f, 7.f) * S, FText::FromString(TEXT("Health")), MakeFont(EFace::FellSC, 19.f * S), BoneDim);
		P.TextAt(Pos + FVector2D(Sz.X - 16.f * S, 3.f * S), 1.f, Num(M.bDead ? 0 : FMath::CeilToInt(M.Health)), MakeFont(EFace::Slab, 30.f * S), bLow ? OxideBright : Bone);
		const FVector2D BarPos = Pos + FVector2D(20.f * S, Sz.Y - 21.f * S);
		const FVector2D BarSz(Sz.X - 36.f * S, 9.f * S);
		P.Box(BarPos, BarSz, FLinearColor(0.f, 0.f, 0.f, 0.55f));
		P.Box(BarPos, FVector2D(BarSz.X * Ghost, BarSz.Y), FLinearColor(0.92f, 0.85f, 0.7f, 0.45f));
		P.Box(BarPos, FVector2D(BarSz.X * Frac, BarSz.Y), Fill);
		P.Frame(BarPos - FVector2D(S, S), BarSz + FVector2D(2.f * S, 2.f * S), WithA(Brass, 0.45f), S);
	}

	// ---- Weapon and ammunition, bottom right
	if (M.bHasWeapon && !M.bCombatHidden)
	{
		P.Next();
		const FVector2D Sz(330.f * S, 118.f * S);
		const FVector2D Pos(Area.X - Margin - Sz.X, Area.Y - Margin * 0.85f - Sz.Y);
		P.Plate(Pos, Sz, false);
		P.Box(FVector2D(Pos.X + Sz.X - 3.f * S, Pos.Y), FVector2D(3.f * S, Sz.Y), WithA(Brass, 0.9f));
		const float R = Pos.X + Sz.X - 22.f * S;
		P.TextAt(FVector2D(R, Pos.Y + 8.f * S), 1.f, M.WeaponName, MakeFont(EFace::FellSC, 26.f * S), Brass);
		if (!M.bMelee)
		{
			const bool bEmpty = M.Ammo <= 0;
			const bool bLow = !bEmpty && M.Magazine > 0 && M.Ammo * 4 <= M.Magazine;
			const FLinearColor AmmoCol = bEmpty ? OxideBright : (bLow ? Brass : Bone);
			const FText Mag = FText::FromString(FString::Printf(TEXT("/ %d"), M.Magazine));
			const FSlateFontInfo MagF = MakeFont(EFace::Slab, 30.f * S);
			const float MagW = P.Size(Mag, MagF).X;
			P.TextAt(FVector2D(R, Pos.Y + 52.f * S), 1.f, Mag, MagF, BoneDim);
			P.TextAt(FVector2D(R - MagW - 10.f * S, Pos.Y + 22.f * S), 1.f, Num(M.Ammo), MakeFont(EFace::Slab, 68.f * S), AmmoCol);
			// round pips for small magazines
			if (M.bReloading && M.ReloadLen > 0.f)
			{
				const float T = FMath::Clamp(M.ReloadAge / M.ReloadLen, 0.f, 1.f);
				const FVector2D BP(Pos.X + 22.f * S, Pos.Y + Sz.Y - 14.f * S);
				const FVector2D BS(Sz.X - 44.f * S, 4.f * S);
				P.Box(BP, BS, FLinearColor(0.f, 0.f, 0.f, 0.5f));
				P.Box(BP, FVector2D(BS.X * T, BS.Y), Brass);
				P.Text(Pos + FVector2D(22.f, 60.f) * S, FText::FromString(TEXT("Reloading")), MakeFont(EFace::FellItalic, 21.f * S), BoneDim);
			}
			else if (bEmpty)
			{
				P.Text(Pos + FVector2D(22.f, 60.f) * S, FText::FromString(TEXT("Empty. Reload")), MakeFont(EFace::FellItalic, 21.f * S), OxideBright);
			}
		}
		else
		{
			P.Text(Pos + FVector2D(22.f, 60.f) * S, FText::FromString(TEXT("Steel")), MakeFont(EFace::FellItalic, 21.f * S), BoneDim);
		}
	}

	// ---- Interaction prompt
	if (M.PromptFade > 0.01f && !M.Prompt.IsEmpty())
	{
		P.Next();
		const FSlateFontInfo F = MakeFont(EFace::Fell, 27.f * S);
		const FVector2D TS = P.Size(M.Prompt, F);
		const FVector2D Pad(26.f * S, 12.f * S);
		const FVector2D Pos(C.X - TS.X * 0.5f - Pad.X, Area.Y * 0.64f);
		const FVector2D Sz(TS.X + Pad.X * 2.f, TS.Y + Pad.Y * 2.f);
		P.Box(Pos, Sz, WithA(Soot, M.PromptFade));
		P.Frame(Pos, Sz, FLinearColor(Brass.R, Brass.G, Brass.B, 0.5f * M.PromptFade), S);
		P.Text(Pos + Pad, M.Prompt, F, WithA(Bone, M.PromptFade));
	}

	// ---- Boss bar
	if (M.BossFade > 0.01f)
	{
		P.Next();
		const float W = FMath::Min(760.f * S, Area.X * 0.5f);
		const FVector2D BarPos(C.X - W * 0.5f, Margin * 0.85f + 42.f * S);
		P.TextAt(FVector2D(C.X, Margin * 0.85f), 0.5f, M.BossName, MakeFont(EFace::Rye, 30.f * S), WithA(Bone, M.BossFade));
		P.Box(BarPos - FVector2D(0, 2.f * S), FVector2D(W, 14.f * S), WithA(Soot, M.BossFade));
		const float Shown = FMath::Clamp(M.BossShown, 0.f, 1.f), Real = FMath::Clamp(M.BossFrac, 0.f, 1.f);
		P.Box(BarPos + FVector2D(0, 1.f * S), FVector2D((W) * Shown, 8.f * S), FLinearColor(0.92f, 0.85f, 0.7f, 0.45f * M.BossFade));
		P.Box(BarPos + FVector2D(0, 1.f * S), FVector2D((W) * Real, 8.f * S), WithA(OxideBright, M.BossFade));
		P.Frame(BarPos - FVector2D(0, 2.f * S), FVector2D(W, 14.f * S), WithA(Brass, 0.7f * M.BossFade), S);
	}

	// ---- Caption / wave stamp
	if (M.CapAge < M.CapLife && !M.CapTitle.IsEmpty())
	{
		P.Next();
		const float A = Smooth(M.CapAge / 0.3f) * (1.f - Smooth((M.CapAge - (M.CapLife - 0.8f)) / 0.8f));
		if (M.bCapStamp)
		{
			// Stamp: lands slightly large and settles.
			const float Land = 1.f + 0.12f * (1.f - Smooth(M.CapAge / 0.22f));
			const FSlateFontInfo TF = MakeFont(EFace::Rye, 92.f * S * Land);
			const FVector2D TS = P.Size(M.CapTitle, TF);
			const float Y = Area.Y * 0.2f;
			const float RuleW = FMath::Max(TS.X + 160.f * S, 420.f * S);
			const FLinearColor RuleC = WithA(Brass, A * 0.85f);
			P.Box(FVector2D(C.X - RuleW * 0.5f, Y - 8.f * S), FVector2D(RuleW, 2.f * S), RuleC);
			P.TextAt(FVector2D(C.X, Y), 0.5f, M.CapTitle, TF, WithA(Bone, A));
			P.Box(FVector2D(C.X - RuleW * 0.5f, Y + TS.Y + 4.f * S), FVector2D(RuleW, 2.f * S), RuleC);
			P.TextAt(FVector2D(C.X, Y + TS.Y + 16.f * S), 0.5f, M.CapSub, MakeFont(EFace::FellItalic, 32.f * S), WithA(FLinearColor(0.90f, 0.83f, 0.64f), A));
		}
		else
		{
			const FSlateFontInfo TF = MakeFont(EFace::Rye, 46.f * S);
			const float Y = Area.Y * 0.2f;
			P.TextAt(FVector2D(C.X, Y), 0.5f, M.CapTitle, TF, WithA(Bone, A));
			P.TextAt(FVector2D(C.X, Y + P.Size(M.CapTitle, TF).Y + 6.f * S), 0.5f, M.CapSub, MakeFont(EFace::FellItalic, 28.f * S), WithA(FLinearColor(0.90f, 0.83f, 0.64f), A));
		}
	}

	return P.Layer;
}
