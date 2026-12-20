#include "UI/LDSGunsmithWidget.h"

#include "Audio/LDSSound.h"
#include "Engine/World.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "InputCoreTypes.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Weapons/Attachments/LDSAttachmentSubsystem.h"
#include "Weapons/LDSWeaponComponent.h"
#include "World/LDSShopComponent.h"

TWeakPtr<SLDSGunsmithWidget> SLDSGunsmithWidget::Active;

namespace
{
	// The menu's palette (the browser's :root).
	const FLinearColor Bone(0.925f, 0.886f, 0.800f);
	const FLinearColor BoneDim(0.925f, 0.886f, 0.800f, 0.62f);
	const FLinearColor Brass(0.839f, 0.651f, 0.290f);
	const FLinearColor BrassBright(0.96f, 0.78f, 0.38f);
	const FLinearColor Oxide(0.64f, 0.20f, 0.14f);
	const FLinearColor Good(0.42f, 0.70f, 0.34f);
	const FLinearColor Plate(0.045f, 0.032f, 0.022f, 0.90f);
	const FLinearColor PlateHot(0.13f, 0.090f, 0.045f, 0.94f);

	enum class EFace { Rye, Fell, FellItalic };

	FSlateFontInfo MakeFont(EFace Face, float Size)
	{
		static TSharedPtr<FCompositeFont> Faces[3];
		static bool bInit = false;
		if (!bInit)
		{
			bInit = true;
			const TCHAR* Files[3] = { TEXT("rye"), TEXT("fell"), TEXT("fell-italic") };
			for (int32 I = 0; I < 3; ++I)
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

	struct FPainter
	{
		const FGeometry& G;
		FSlateWindowElementList& Out;
		int32 Layer;
		float S;
		const FSlateBrush* White = FCoreStyle::Get().GetBrush("GenericWhiteBox");
		TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();

		// All positions are in 1080p units.
		void Box(FVector2D P, FVector2D Sz, const FLinearColor& C) const
		{
			if (C.A <= 0.003f) return;
			FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(Sz * S), FSlateLayoutTransform(FVector2f(P * S))), White, ESlateDrawEffect::None, C);
		}
		void Frame(FVector2D P, FVector2D Sz, const FLinearColor& C, float T) const
		{
			Box(P, FVector2D(Sz.X, T), C); Box(FVector2D(P.X, P.Y + Sz.Y - T), FVector2D(Sz.X, T), C);
			Box(P, FVector2D(T, Sz.Y), C); Box(FVector2D(P.X + Sz.X - T, P.Y), FVector2D(T, Sz.Y), C);
		}
		FVector2D TextSize(const FText& T, const FSlateFontInfo& F) const { return FVector2D(Measure->Measure(T, F)) / S; }
		void Text(FVector2D P, const FText& T, const FSlateFontInfo& F, const FLinearColor& C, float Anchor = 0.f) const
		{
			if (T.IsEmpty() || C.A <= 0.003f) return;
			const FVector2D Sz = TextSize(T, F);
			const FVector2D At = (FVector2D(P.X - Sz.X * Anchor, P.Y)) * S;
			FSlateDrawElement::MakeText(Out, Layer, G.ToPaintGeometry(FVector2f(1.f, 1.f), FSlateLayoutTransform(FVector2f(At + FVector2D(1.5f, 1.5f)))), T, F, ESlateDrawEffect::None, FLinearColor(0.f, 0.f, 0.f, C.A * 0.8f));
			FSlateDrawElement::MakeText(Out, Layer, G.ToPaintGeometry(FVector2f(1.f, 1.f), FSlateLayoutTransform(FVector2f(At))), T, F, ESlateDrawEffect::None, C);
		}
		void Next() { ++Layer; }
	};

	FText T(const FString& S) { return FText::FromString(S); }
	FText T(const TCHAR* S) { return FText::FromString(S); }

	const TCHAR* SlotTitle(const FLDSWeaponRow& R)
	{
		return R.IsMelee() ? TEXT("Blade or tool") : R.Slot == TEXT("s") ? TEXT("Side arm") : TEXT("Main weapon");
	}

	FString ClassOf(const FLDSWeaponRow& R)
	{
		if (R.IsMelee()) return TEXT("Blade or tool");
		if (R.Kind == TEXT("energy")) return TEXT("Energy weapon");
		if (R.Kind == TEXT("rocket") || R.Kind == TEXT("nade")) return TEXT("Launcher");
		if (R.Kind == TEXT("flame")) return TEXT("Flame");
		if (R.Pellets > 1) return TEXT("Shotgun");
		if (R.Slot == TEXT("s")) return TEXT("Side arm");
		if (R.HeadMultiplier > 3.f || R.ScopedByDefault) return TEXT("Sniper rifle");
		if (R.Automatic && R.Rate < 0.08f) return TEXT("Sub-machine gun");
		return R.Automatic ? TEXT("Assault rifle") : TEXT("Rifle");
	}

	struct FStat { FString Name; float Bar; FString Text; };

	// The browser's gsStats: each number from 0 to 1 for its bar, with the figure written beside it
	TArray<FStat> Stats(const FLDSWeaponRow& R, const TArray<FName>& Ids, int32 Forge)
	{
		auto Fx = [&](ELDSAttStat S) { return ULDSAttachmentSubsystem::Product(Ids, S); };
		TArray<FStat> Out;
		if (R.IsMelee())
		{
			const float Dmg = R.Damage * Fx(ELDSAttStat::Damage), Rate = R.Rate * Fx(ELDSAttStat::Rate), Reach = R.MeleeReach * Fx(ELDSAttStat::Reach);
			Out.Add({ TEXT("Damage"), Dmg / 130.f, FString::Printf(TEXT("%d"), FMath::RoundToInt(Dmg)) });
			Out.Add({ TEXT("Speed"), FMath::Clamp(0.35f / Rate, 0.f, 1.f), FString::Printf(TEXT("%d a minute"), FMath::RoundToInt(60.f / Rate)) });
			Out.Add({ TEXT("Reach"), Reach / 3.2f, FString::Printf(TEXT("%.1f m"), Reach) });
			return Out;
		}
		const float Pellets = FMath::Max(1, R.Pellets);
		const float Dmg = R.Damage * Pellets * Fx(ELDSAttStat::Damage), Rate = R.Rate * Fx(ELDSAttStat::Rate), Range = (R.Range > 0.f ? R.Range : 130.f) * Fx(ELDSAttStat::Range);
		const float Spread = R.Spread * Fx(ELDSAttStat::Spread), Kick = (0.006f + R.Damage * Pellets * 0.00022f) * Fx(ELDSAttStat::Kick);
		const int32 Mag = FMath::RoundToInt(R.Magazine * (1.f + FMath::Min(1.f, 0.1f * Forge)) * Fx(ELDSAttStat::Mag));
		const float Rel = R.Reload * Fx(ELDSAttStat::Reload);
		const float Acc = FMath::Clamp(1.f - FMath::Sqrt(Spread / 0.12f), 0.f, 1.f), Ctl = FMath::Clamp(1.f - Kick / 0.035f, 0.f, 1.f);
		Out.Add({ TEXT("Damage"), FMath::Min(1.f, Dmg / 110.f), FString::Printf(TEXT("%d"), FMath::RoundToInt(Dmg)) });
		Out.Add({ TEXT("Fire rate"), FMath::Clamp(0.06f / Rate, 0.f, 1.f), FString::Printf(TEXT("%d rpm"), FMath::RoundToInt(60.f / Rate)) });
		Out.Add({ TEXT("Range"), FMath::Min(1.f, Range / 130.f), FString::Printf(TEXT("%d m"), FMath::RoundToInt(Range)) });
		Out.Add({ TEXT("Accuracy"), Acc, FString::Printf(TEXT("%d"), FMath::RoundToInt(Acc * 100.f)) });
		Out.Add({ TEXT("Control"), Ctl, FString::Printf(TEXT("%d"), FMath::RoundToInt(Ctl * 100.f)) });
		Out.Add({ TEXT("Magazine"), FMath::Min(1.f, Mag / 60.f), FString::Printf(TEXT("%d"), Mag) });
		Out.Add({ TEXT("Reload"), FMath::Clamp(1.f - Rel / 3.2f, 0.f, 1.f), FString::Printf(TEXT("%.1f s"), Rel) });
		return Out;
	}
}

void SLDSGunsmithWidget::Construct(const FArguments& Args)
{
	Weapons = Args._Weapons;
	OnClose = Args._OnClose;
	SetCanTick(false);
	ForceVolatile(true);
	SetVisibility(EVisibility::Visible);
	OpenTime = FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetCurrentTime() : 0.0;
	Active = SharedThis(this);
	if (const ULDSWeaponComponent* W = Weapons.Get()) { KitIndex = FMath::Max(0, W->GetCurrentIndex()); }
	RefreshPreview();
}

SLDSGunsmithWidget::~SLDSGunsmithWidget()
{
	if (Active.Pin().Get() == this) { Active.Reset(); }
}

void SLDSGunsmithWidget::Sound(FName Name, float Volume) const
{
	if (const ULDSWeaponComponent* W = Weapons.Get()) { if (UWorld* World = W->GetWorld()) ULDSSound::PlayUI(World, Name, Volume); }
}

const FLDSWeaponRow* SLDSGunsmithWidget::CurrentRow(FName& OutKey) const
{
	const ULDSWeaponComponent* W = Weapons.Get();
	if (!W || !W->GetKit().IsValidIndex(KitIndex)) { return nullptr; }
	OutKey = W->GetKit()[KitIndex].Key;
	return W->GetRow(OutKey);
}

int32 SLDSGunsmithWidget::ForgeLevel(FName Key) const
{
	const ULDSWeaponComponent* W = Weapons.Get();
	const ULDSShopComponent* Shop = W ? ULDSShopComponent::Get(Cast<APawn>(W->GetOwner())) : nullptr;
	return Shop ? Shop->GetForgeLevel(Key) : 0;
}

void SLDSGunsmithWidget::Close()
{
	Sound(TEXT("click"), 0.4f);
	OnClose.ExecuteIfBound();
}

void SLDSGunsmithWidget::SelectKit(int32 Index)
{
	const ULDSWeaponComponent* W = Weapons.Get();
	if (!W || !W->GetKit().IsValidIndex(Index)) { return; }
	KitIndex = Index;
	OpenSlotName = NAME_None;
	Hover = INDEX_NONE;
	RefreshPreview();
}

void SLDSGunsmithWidget::OpenSlot(FName Slot) { OpenSlotName = Slot; Hover = INDEX_NONE; RefreshPreview(); }
void SLDSGunsmithWidget::Back() { OpenSlotName = NAME_None; Hover = INDEX_NONE; RefreshPreview(); }

void SLDSGunsmithWidget::Choose(FName Id)
{
	FName Key;
	const FLDSWeaponRow* Row = CurrentRow(Key);
	ULDSAttachmentSubsystem* Sub = Row ? ULDSAttachmentSubsystem::Get(Weapons.Get()) : nullptr;
	if (Sub && !OpenSlotName.IsNone()) { Sub->SetPick(*Row, Key, OpenSlotName, Id); }
}

void SLDSGunsmithWidget::RefreshPreview()
{
	// The in-hand gun shows the chosen fittings, and the one under the cursor, but only for the weapon that is in hand.
	ULDSAttachmentSubsystem* Sub = ULDSAttachmentSubsystem::Get(Weapons.Get());
	if (!Sub) { return; }
	const ULDSWeaponComponent* W = Weapons.Get();
	const bool bInHand = W && KitIndex == W->GetCurrentIndex();
	FName HoverSlot, HoverId;
	bool bHover = false;
	if (bInHand && Hits.IsValidIndex(Hover) && Hits[Hover].Kind == EHit::Option && !OpenSlotName.IsNone())
	{
		HoverSlot = OpenSlotName; HoverId = Hits[Hover].Name; bHover = true;
	}
	Sub->SetPreview(true, HoverSlot, HoverId, bHover);
}

FString SLDSGunsmithWidget::Describe() const
{
	FName Key;
	const FLDSWeaponRow* Row = CurrentRow(Key);
	if (!Row) { return TEXT("gunsmith: no weapon"); }
	const ULDSAttachmentSubsystem* Sub = ULDSAttachmentSubsystem::Get(Weapons.Get());
	FString S = FString::Printf(TEXT("gunsmith: %s (forge %d), slot %s, chosen:"), *Key.ToString(), ForgeLevel(Key), *OpenSlotName.ToString());
	if (Sub) { for (const FName& Id : Sub->GetChosen(*Row, Key)) { S += TEXT(" ") + Id.ToString(); } }
	return S;
}

void SLDSGunsmithWidget::SetHover(int32 HitIndex)
{
	if (Hover == HitIndex) { return; }
	Hover = HitIndex;
	RefreshPreview();
}

int32 SLDSGunsmithWidget::HitAt(const FVector2D& Local) const
{
	const FVector2D P = Local / FMath::Max(0.01f, Scale);
	for (int32 i = Hits.Num() - 1; i >= 0; --i)
	{
		if (Hits[i].Box.IsInside(P)) { return i; }
	}
	return INDEX_NONE;
}

void SLDSGunsmithWidget::Activate(const FHit& Hit)
{
	Sound(TEXT("click"), 0.5f);
	switch (Hit.Kind)
	{
	case EHit::Kit: SelectKit(Hit.Index); if (ULDSWeaponComponent* W = Weapons.Get()) { W->SelectSlot(Hit.Index); } break;
	case EHit::Slot: OpenSlot(Hit.Name); break;
	case EHit::Back: Back(); break;
	case EHit::Option: Choose(Hit.Name); break;
	case EHit::Close: OnClose.ExecuteIfBound(); break;
	}
}

void SLDSGunsmithWidget::Move(int32 Dir)
{
	TArray<int32> Rows;
	for (int32 i = 0; i < Hits.Num(); ++i) { if (Hits[i].Kind == EHit::Slot || Hits[i].Kind == EHit::Option || Hits[i].Kind == EHit::Back) { Rows.Add(i); } }
	if (Rows.Num() == 0) { return; }
	const int32 At = Rows.IndexOfByKey(Hover);
	const int32 Next = At == INDEX_NONE ? (Dir > 0 ? 0 : Rows.Num() - 1) : (At + Dir + Rows.Num()) % Rows.Num();
	SetHover(Rows[Next]);
}

FReply SLDSGunsmithWidget::OnKeyDown(const FGeometry&, const FKeyEvent& E)
{
	const FKey K = E.GetKey();
	if (FSlateApplication::Get().GetCurrentTime() - OpenTime < 0.25) { return FReply::Handled(); }   // the key that opened it
	if (K == EKeys::Escape || K == EKeys::B || K == EKeys::Gamepad_Special_Right || K == EKeys::Gamepad_FaceButton_Right)
	{
		if (!OpenSlotName.IsNone()) { Back(); Sound(TEXT("click"), 0.3f); } else { Close(); }
		return FReply::Handled();
	}
	if (K == EKeys::Up || K == EKeys::W || K == EKeys::Gamepad_DPad_Up) { Move(-1); return FReply::Handled(); }
	if (K == EKeys::Down || K == EKeys::S || K == EKeys::Gamepad_DPad_Down) { Move(1); return FReply::Handled(); }
	if (K == EKeys::Left || K == EKeys::Gamepad_DPad_Left || K == EKeys::Right || K == EKeys::Gamepad_DPad_Right)
	{
		const ULDSWeaponComponent* W = Weapons.Get();
		const int32 N = W ? W->GetKit().Num() : 0;
		if (N > 0) { const int32 D = (K == EKeys::Left || K == EKeys::Gamepad_DPad_Left) ? -1 : 1; SelectKit((KitIndex + D + N) % N); if (ULDSWeaponComponent* WW = Weapons.Get()) { WW->SelectSlot(KitIndex); } }
		return FReply::Handled();
	}
	if (K == EKeys::Enter || K == EKeys::SpaceBar || K == EKeys::Gamepad_FaceButton_Bottom)
	{
		if (Hits.IsValidIndex(Hover)) { const FHit H = Hits[Hover]; Activate(H); }
		return FReply::Handled();
	}
	return FReply::Handled();
}

FReply SLDSGunsmithWidget::OnMouseMove(const FGeometry& Geo, const FPointerEvent& E)
{
	SetHover(HitAt(Geo.AbsoluteToLocal(E.GetScreenSpacePosition())));
	return FReply::Handled();
}

FReply SLDSGunsmithWidget::OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E)
{
	if (E.GetEffectingButton() == EKeys::RightMouseButton)
	{
		if (!OpenSlotName.IsNone()) { Back(); } else { Close(); }
		return FReply::Handled();
	}
	const int32 I = HitAt(Geo.AbsoluteToLocal(E.GetScreenSpacePosition()));
	if (Hits.IsValidIndex(I)) { const FHit H = Hits[I]; Activate(H); }
	return FReply::Handled();
}

void SLDSGunsmithWidget::OnMouseLeave(const FPointerEvent&) { SetHover(INDEX_NONE); }

FCursorReply SLDSGunsmithWidget::OnCursorQuery(const FGeometry&, const FPointerEvent&) const
{
	return FCursorReply::Cursor(Hits.IsValidIndex(Hover) ? EMouseCursor::Hand : EMouseCursor::Default);
}

int32 SLDSGunsmithWidget::OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 LayerId,
	const FWidgetStyle&, bool) const
{
	const FVector2D Size = FVector2D(Geo.GetLocalSize());
	Scale = Size.Y / 1080.f;
	FPainter P{ Geo, Out, LayerId, Scale };
	Hits.Reset();
	const float Width = Size.X / Scale;   // the virtual width (16:9 is 1920)

	const ULDSWeaponComponent* W = Weapons.Get();
	FName Key;
	const FLDSWeaponRow* Row = CurrentRow(Key);
	const ULDSAttachmentSubsystem* Sub = W ? ULDSAttachmentSubsystem::Get(W) : nullptr;
	if (!W || !Row || !Sub) { return LayerId; }
	const int32 Forge = ForgeLevel(Key);
	const FSlateFontInfo Title = MakeFont(EFace::Rye, 40.f * Scale), Head = MakeFont(EFace::Rye, 24.f * Scale), Name = MakeFont(EFace::Fell, 26.f * Scale),
		Body = MakeFont(EFace::Fell, 21.f * Scale), Small = MakeFont(EFace::FellItalic, 18.f * Scale), Tiny = MakeFont(EFace::Fell, 17.f * Scale);

	// shade the sides, leave the middle clear for the gun in hand
	P.Box(FVector2D(0, 0), FVector2D(620, 1080), FLinearColor(0.f, 0.f, 0.f, 0.62f));
	P.Box(FVector2D(Width - 600, 0), FVector2D(600, 1080), FLinearColor(0.f, 0.f, 0.f, 0.62f));
	P.Box(FVector2D(0, 0), FVector2D(Width, 8), Brass);
	P.Next();

	const float LX = 56.f, LW = 508.f;
	P.Text(FVector2D(LX, 44), T(TEXT("Gunsmith")), Title, Bone);
	P.Text(FVector2D(LX, 100), T(TEXT("Choose fittings here. The forge fits them as it takes the weapon up a level.")), Small, BoneDim);

	// ---- the three carried weapons
	float Y = 152.f;
	for (int32 i = 0; i < W->GetKit().Num(); ++i)
	{
		const FName K = W->GetKit()[i].Key;
		const FLDSWeaponRow* R = W->GetRow(K);
		if (!R) { continue; }
		const bool bSel = i == KitIndex;
		const int32 HitI = Hits.Add({ FBox2D(FVector2D(LX, Y), FVector2D(LX + LW, Y + 92)), EHit::Kit, i, K });
		P.Box(FVector2D(LX, Y), FVector2D(LW, 92), (Hover == HitI || bSel) ? PlateHot : Plate);
		P.Frame(FVector2D(LX, Y), FVector2D(LW, 92), bSel ? Brass : FLinearColor(Brass.R, Brass.G, Brass.B, 0.28f), 2.f);
		P.Text(FVector2D(LX + 18, Y + 10), T(SlotTitle(*R)), Tiny, BoneDim);
		P.Text(FVector2D(LX + 18, Y + 30), R->DisplayName, Name, bSel ? BrassBright : Bone);
		const TArray<FName> Slots = LDSAttachments::SlotsFor(*R);
		const int32 FL = ForgeLevel(K);
		for (int32 s = 0; s < Slots.Num(); ++s)
		{
			const FName Id = Sub->GetPick(K, Slots[s]);
			const FLDSAttachmentDef* D = Id.IsNone() ? nullptr : LDSAttachments::Find(Id);
			const bool bFit = D && FL >= D->ForgeLevel;
			const FVector2D Pip(LX + 18 + s * 20.f, Y + 68.f);
			P.Box(Pip, FVector2D(12, 12), !D ? FLinearColor(1, 1, 1, 0.10f) : bFit ? BrassBright : FLinearColor(Brass.R, Brass.G, Brass.B, 0.45f));
		}
		const FString ForgeText = FL > 0 ? FString::Printf(TEXT("Forge %s"), *LDSAttachments::RomanNumeral(FL)) : FString(TEXT("Unforged"));
		P.Text(FVector2D(LX + LW - 16, Y + 62), T(ForgeText), Tiny, BoneDim, 1.f);
		Y += 104.f;
	}

	// ---- slots of the weapon, or the list of fittings for one slot
	Y += 18.f;
	const TArray<FName> Slots = LDSAttachments::SlotsFor(*Row);
	if (OpenSlotName.IsNone())
	{
		P.Text(FVector2D(LX, Y), Row->DisplayName, Head, Bone);
		P.Text(FVector2D(LX + LW, Y + 4), T(FString::Printf(TEXT("%d fitting points"), Slots.Num())), Tiny, BoneDim, 1.f);
		Y += 46.f;
		int32 Offered = 0;
		for (const FName& Slot : Slots)
		{
			const TArray<FName> Options = LDSAttachments::OptionsFor(*Row, Slot);
			if (Options.Num() == 0) { continue; }
			++Offered;
			const FName Id = Sub->GetPick(Key, Slot);
			const FLDSAttachmentDef* D = Id.IsNone() ? nullptr : LDSAttachments::Find(Id);
			const int32 HitI = Hits.Add({ FBox2D(FVector2D(LX, Y), FVector2D(LX + LW, Y + 58)), EHit::Slot, 0, Slot });
			P.Box(FVector2D(LX, Y), FVector2D(LW, 58), Hover == HitI ? PlateHot : Plate);
			P.Frame(FVector2D(LX, Y), FVector2D(LW, 58), FLinearColor(Brass.R, Brass.G, Brass.B, Hover == HitI ? 0.9f : 0.25f), 1.5f);
			P.Text(FVector2D(LX + 16, Y + 7), LDSAttachments::SlotLabel(Slot), Tiny, BoneDim);
			P.Text(FVector2D(LX + 16, Y + 26), D ? LDSAttachments::DisplayName(*Row, *D) : T(TEXT("Empty")), Body, D ? Bone : BoneDim);
			if (D)
			{
				const bool bFit = Forge >= D->ForgeLevel;
				P.Text(FVector2D(LX + LW - 16, Y + 18), T(bFit ? FString(TEXT("Fitted")) : FString::Printf(TEXT("Forge %s"), *LDSAttachments::RomanNumeral(D->ForgeLevel))), Body, bFit ? Good : Oxide, 1.f);
			}
			Y += 66.f;
		}
		if (Offered == 0) { P.Text(FVector2D(LX, Y), T(TEXT("Nothing fits this weapon.")), Body, BoneDim); }
	}
	else
	{
		const int32 BackI = Hits.Add({ FBox2D(FVector2D(LX, Y), FVector2D(LX + LW, Y + 40)), EHit::Back, 0, NAME_None });
		P.Text(FVector2D(LX, Y), T(FString(TEXT("<  ")) + Row->DisplayName.ToString()), Body, Hover == BackI ? BrassBright : BoneDim);
		Y += 40.f;
		P.Text(FVector2D(LX, Y), LDSAttachments::SlotLabel(OpenSlotName), Head, Bone);
		Y += 46.f;
		const FName Cur = Sub->GetPick(Key, OpenSlotName);
		TArray<FName> Opts = { NAME_None };
		Opts.Append(LDSAttachments::OptionsFor(*Row, OpenSlotName));
		for (const FName& Id : Opts)
		{
			const FLDSAttachmentDef* D = Id.IsNone() ? nullptr : LDSAttachments::Find(Id);
			const bool bCur = Cur == Id;
			const int32 HitI = Hits.Add({ FBox2D(FVector2D(LX, Y), FVector2D(LX + LW, Y + 70)), EHit::Option, 0, Id });
			P.Box(FVector2D(LX, Y), FVector2D(LW, 70), (Hover == HitI || bCur) ? PlateHot : Plate);
			P.Frame(FVector2D(LX, Y), FVector2D(LW, 70), bCur ? Brass : FLinearColor(Brass.R, Brass.G, Brass.B, Hover == HitI ? 0.9f : 0.25f), bCur ? 2.f : 1.5f);
			P.Text(FVector2D(LX + 16, Y + 8), D ? LDSAttachments::DisplayName(*Row, *D) : T(TEXT("None")), Body, bCur ? BrassBright : Bone);
			P.Text(FVector2D(LX + 16, Y + 38), D ? D->Line : T(TEXT("As it comes from the maker")), Small, BoneDim);
			if (D)
			{
				const bool bFit = Forge >= D->ForgeLevel;
				P.Text(FVector2D(LX + LW - 16, Y + 10), T(bFit ? (bCur ? FString(TEXT("Fitted")) : FString(TEXT("Ready"))) : FString::Printf(TEXT("Forge %s"), *LDSAttachments::RomanNumeral(D->ForgeLevel))), Body, bFit ? Good : Oxide, 1.f);
			}
			Y += 78.f;
		}
		P.Text(FVector2D(LX, Y + 4), T(Forge > 0 ? FString::Printf(TEXT("The %s is at forge %s. A choice is fitted the moment the forge reaches its level."), *Row->DisplayName.ToString(), *LDSAttachments::RomanNumeral(Forge))
			: FString::Printf(TEXT("The %s is not forged yet. A choice is fitted the moment the forge reaches its level."), *Row->DisplayName.ToString())), Small, BoneDim);
	}
	P.Next();

	// ---- the numbers, with the change a fitting under the cursor would make
	const float RX = Width - 600.f + 44.f, RW = 512.f;
	P.Text(FVector2D(RX, 52), T(ClassOf(*Row)), Tiny, BoneDim);
	P.Text(FVector2D(RX, 74), Row->DisplayName, Title, Bone);
	if (Forge > 0) { P.Text(FVector2D(RX, 128), T(FString::Printf(TEXT("Forge %s  -  %s"), *LDSAttachments::RomanNumeral(Forge), ULDSShopComponent::FinishName(Forge))), Body, BrassBright); }
	{
		const TArray<FName> Chosen = Sub->GetChosen(*Row, Key);
		TArray<FName> Alt = Chosen;
		if (Hits.IsValidIndex(Hover) && Hits[Hover].Kind == EHit::Option && !OpenSlotName.IsNone())
		{
			for (const FName& Id : Chosen) { const FLDSAttachmentDef* D = LDSAttachments::Find(Id); if (D && D->Slot == OpenSlotName) { Alt.Remove(Id); } }
			if (!Hits[Hover].Name.IsNone()) { Alt.Add(Hits[Hover].Name); }
		}
		const TArray<FStat> Now = Stats(*Row, Chosen, Forge), Then = Stats(*Row, Alt, Forge);
		float SY = 186.f;
		for (int32 i = 0; i < Now.Num(); ++i)
		{
			const float A = Now[i].Bar, B = Then[i].Bar;
			P.Text(FVector2D(RX, SY), T(Now[i].Name), Body, Bone);
			P.Box(FVector2D(RX, SY + 32), FVector2D(RW, 8), FLinearColor(1, 1, 1, 0.10f));
			P.Box(FVector2D(RX, SY + 32), FVector2D(RW * FMath::Clamp(FMath::Min(A, B), 0.f, 1.f), 8), Brass);
			if (!FMath::IsNearlyEqual(A, B, 1e-4f))
			{
				P.Box(FVector2D(RX + RW * FMath::Clamp(FMath::Min(A, B), 0.f, 1.f), SY + 32), FVector2D(RW * FMath::Abs(FMath::Clamp(B, 0.f, 1.f) - FMath::Clamp(A, 0.f, 1.f)), 8), B > A ? Good : Oxide);
			}
			const bool bChanged = !FMath::IsNearlyEqual(A, B, 1e-4f) || Now[i].Text != Then[i].Text;
			P.Text(FVector2D(RX + RW, SY), T(bChanged ? Then[i].Text : Now[i].Text), Body, !bChanged ? BoneDim : (B > A ? Good : B < A ? Oxide : Bone), 1.f);
			SY += 60.f;
		}
		P.Text(FVector2D(RX, SY + 10), T(Chosen.Num() > 0 ? FString::Printf(TEXT("%d of %d points chosen, %d fitted in this game"), Chosen.Num(), Slots.Num(), Sub->GetFitted(*Row, Key, Forge).Num())
			: FString(TEXT("Nothing chosen yet. Pick a point on the weapon to fit it out."))), Small, BoneDim);
		P.Text(FVector2D(RX, SY + 58), T(TEXT("with its fittings, before forge damage.")), Small, BoneDim);
		P.Text(FVector2D(RX, SY + 36), T(TEXT("Magazine includes the forge bonus. The rest is the weapon")), Small, BoneDim);
	}
	const int32 CloseI = Hits.Add({ FBox2D(FVector2D(Width - 600.f + 44.f, 980), FVector2D(Width - 600.f + 44.f + 200.f, 1030)), EHit::Close, 0, NAME_None });
	P.Box(FVector2D(RX, 980), FVector2D(200, 50), Hover == CloseI ? PlateHot : Plate);
	P.Frame(FVector2D(RX, 980), FVector2D(200, 50), Brass, 1.5f);
	P.Text(FVector2D(RX + 100, 991), T(TEXT("Done  (B)")), Body, Bone, 0.5f);
	P.Text(FVector2D(Width * 0.5f, 1022), T(TEXT("Click a point, pick a fitting. Esc or B to go back.")), Small, BoneDim, 0.5f);
	return P.Layer + 1;
}
