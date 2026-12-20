#include "Weapons/Attachments/LDSAttachmentTypes.h"

#include "Weapons/LDSWeaponTypes.h"

#define LOCTEXT_NAMESPACE "LDSAttachments"

namespace
{
	using S = ELDSAttStat;

	struct FFx { S Stat; float Value; };

	FLDSAttachmentDef Make(const TCHAR* Id, const TCHAR* Slot, int32 Level, const TCHAR* Name, const TCHAR* Line, std::initializer_list<FFx> Fx, const TCHAR* Cell = nullptr)
	{
		FLDSAttachmentDef D;
		D.Id = Id;
		D.Slot = Slot;
		D.ForgeLevel = Level;
		D.Name = FText::FromString(Name);
		D.CellName = Cell ? FText::FromString(Cell) : D.Name;
		D.Line = FText::FromString(Line);
		for (const FFx& F : Fx) { D.Fx[static_cast<int32>(F.Stat)] = F.Value; }
		return D;
	}
}

namespace LDSAttachments
{
	const TArray<FLDSAttachmentDef>& All()
	{
		static const TArray<FLDSAttachmentDef> Table = {
			Make(TEXT("comp"), TEXT("muzzle"), 1, TEXT("Compensator"), TEXT("Less climb, tighter groups"), { {S::Spread, 0.85f}, {S::Kick, 0.7f} }),
			Make(TEXT("choke"), TEXT("muzzle"), 1, TEXT("Full choke"), TEXT("Pellets held together, reach farther"), { {S::Spread, 0.65f}, {S::Range, 1.3f} }),
			Make(TEXT("brake"), TEXT("muzzle"), 4, TEXT("Muzzle brake"), TEXT("Barely climbs, hits a little harder"), { {S::Kick, 0.45f}, {S::Damage, 1.05f} }),
			Make(TEXT("long"), TEXT("barrel"), 2, TEXT("Long barrel"), TEXT("More reach and punch"), { {S::Range, 1.35f}, {S::Damage, 1.08f}, {S::Spread, 0.9f} }),
			Make(TEXT("heavy"), TEXT("barrel"), 6, TEXT("Heavy barrel"), TEXT("Hits much harder, a touch slower"), { {S::Damage, 1.2f}, {S::Spread, 0.85f}, {S::Rate, 1.06f} }),
			Make(TEXT("ext"), TEXT("mag"), 2, TEXT("Extended magazine"), TEXT("Four in ten more rounds"), { {S::Mag, 1.4f} }),
			Make(TEXT("pair"), TEXT("mag"), 3, TEXT("Coupled magazines"), TEXT("Reloads in two thirds the time"), { {S::Reload, 0.66f} }),
			Make(TEXT("drum"), TEXT("mag"), 7, TEXT("Drum"), TEXT("Twice the rounds, slower to change"), { {S::Mag, 2.f}, {S::Reload, 1.2f} }),
			Make(TEXT("fore"), TEXT("under"), 3, TEXT("Foregrip"), TEXT("Steadier from the hip"), { {S::Hip, 0.7f}, {S::Kick, 0.85f} }),
			Make(TEXT("laser"), TEXT("under"), 4, TEXT("Laser sight"), TEXT("Shots from the hip land close"), { {S::Hip, 0.55f} }),
			Make(TEXT("bipod"), TEXT("under"), 7, TEXT("Folding bipod"), TEXT("Hardly climbs at all"), { {S::Kick, 0.5f}, {S::Spread, 0.9f} }),
			Make(TEXT("reflex"), TEXT("optic"), 2, TEXT("Reflex sight"), TEXT("Quicker on target down the sights"), { {S::Ads, 0.7f} }),
			Make(TEXT("match"), TEXT("optic"), 5, TEXT("Match sights"), TEXT("Dead on down the sights"), { {S::Ads, 0.5f} }),
			Make(TEXT("scope"), TEXT("optic"), 6, TEXT("Telescopic sight"), TEXT("Twice the magnification, steadier"), { {S::Zoom, 0.6f}, {S::Ads, 0.6f} }),
			Make(TEXT("pad"), TEXT("stock"), 3, TEXT("Padded stock"), TEXT("Soaks up the kick"), { {S::Kick, 0.75f} }),
			Make(TEXT("mark"), TEXT("stock"), 6, TEXT("Marksman stock"), TEXT("Tighter in every stance"), { {S::Spread, 0.85f}, {S::Ads, 0.85f} }),
			Make(TEXT("brace"), TEXT("stock"), 4, TEXT("Pistol brace"), TEXT("Steadier one-handed shooting"), { {S::Hip, 0.8f}, {S::Kick, 0.85f} }),
			Make(TEXT("hollow"), TEXT("ammo"), 5, TEXT("Hollow points"), TEXT("More damage"), { {S::Damage, 1.15f} }, TEXT("Overcharged cell")),
			Make(TEXT("silver"), TEXT("ammo"), 8, TEXT("Silver rounds"), TEXT("Bane of the dead"), { {S::Damage, 1.3f} }, TEXT("Ghost-light cell")),
			Make(TEXT("gold"), TEXT("ammo"), 10, TEXT("Bentley gold rounds"), TEXT("The cursed gold, turned on them"), { {S::Damage, 1.45f} }, TEXT("Bentley gold core")),
			Make(TEXT("honed"), TEXT("edge"), 1, TEXT("Honed edge"), TEXT("Cuts deeper"), { {S::Damage, 1.15f} }),
			Make(TEXT("serr"), TEXT("edge"), 5, TEXT("Serrated back"), TEXT("Tears as it comes out"), { {S::Damage, 1.3f} }),
			Make(TEXT("wrap"), TEXT("hilt"), 2, TEXT("Wrapped grip"), TEXT("Quicker swings"), { {S::Rate, 0.85f} }),
			Make(TEXT("weight"), TEXT("hilt"), 6, TEXT("Weighted pommel"), TEXT("Longer reach, heavier blows"), { {S::Reach, 1.25f}, {S::Damage, 1.1f} }),
			Make(TEXT("silvm"), TEXT("metal"), 8, TEXT("Silvered"), TEXT("Bane of the dead"), { {S::Damage, 1.3f} }),
			Make(TEXT("goldm"), TEXT("metal"), 10, TEXT("Bentley gold"), TEXT("The cursed gold, turned on them"), { {S::Damage, 1.5f} }),
		};
		return Table;
	}

	const FLDSAttachmentDef* Find(FName Id)
	{
		for (const FLDSAttachmentDef& D : All())
		{
			if (D.Id == Id) { return &D; }
		}
		return nullptr;
	}

	const TArray<FName>& GunSlots()
	{
		static const TArray<FName> Slots = { TEXT("muzzle"), TEXT("barrel"), TEXT("under"), TEXT("optic"), TEXT("mag"), TEXT("stock"), TEXT("ammo") };
		return Slots;
	}

	const TArray<FName>& BladeSlots()
	{
		static const TArray<FName> Slots = { TEXT("edge"), TEXT("hilt"), TEXT("metal") };
		return Slots;
	}

	TArray<FName> SlotsFor(const FLDSWeaponRow& Row)
	{
		return Row.IsMelee() ? BladeSlots() : GunSlots();
	}

	FText SlotLabel(FName Slot)
	{
		if (Slot == TEXT("muzzle")) return LOCTEXT("Muzzle", "Muzzle");
		if (Slot == TEXT("barrel")) return LOCTEXT("Barrel", "Barrel");
		if (Slot == TEXT("under")) return LOCTEXT("Under", "Underbarrel");
		if (Slot == TEXT("optic")) return LOCTEXT("Optic", "Optic");
		if (Slot == TEXT("mag")) return LOCTEXT("Mag", "Magazine");
		if (Slot == TEXT("stock")) return LOCTEXT("Stock", "Stock");
		if (Slot == TEXT("ammo")) return LOCTEXT("Ammo", "Rounds");
		if (Slot == TEXT("edge")) return LOCTEXT("Edge", "Edge");
		if (Slot == TEXT("hilt")) return LOCTEXT("Hilt", "Grip");
		if (Slot == TEXT("metal")) return LOCTEXT("Metal", "Metal");
		return FText::FromName(Slot);
	}

	TArray<FName> OptionsFor(const FLDSWeaponRow& Row, FName Slot)
	{
		const FString* List =
			Slot == TEXT("muzzle") ? &Row.Att_muzzle : Slot == TEXT("barrel") ? &Row.Att_barrel : Slot == TEXT("under") ? &Row.Att_under
			: Slot == TEXT("optic") ? &Row.Att_optic : Slot == TEXT("mag") ? &Row.Att_mag : Slot == TEXT("stock") ? &Row.Att_stock
			: Slot == TEXT("ammo") ? &Row.Att_ammo : Slot == TEXT("edge") ? &Row.Att_edge : Slot == TEXT("hilt") ? &Row.Att_hilt
			: Slot == TEXT("metal") ? &Row.Att_metal : nullptr;
		TArray<FName> Out;
		if (!List) { return Out; }
		TArray<FString> Parts;
		List->ParseIntoArray(Parts, TEXT(";"), true);
		for (FString& P : Parts)
		{
			P.TrimStartAndEndInline();
			const FName Id(*P);
			if (const FLDSAttachmentDef* D = Find(Id); D && D->Slot == Slot) { Out.Add(Id); }
		}
		return Out;
	}

	FText DisplayName(const FLDSWeaponRow& Row, const FLDSAttachmentDef& Def)
	{
		return !Row.Kind.IsNone() && Row.Kind != TEXT("bullet") ? Def.CellName : Def.Name;   // the browser: any weapon with a kind
	}

	FString RomanNumeral(int32 N)
	{
		static const TCHAR* R[] = { TEXT("0"), TEXT("I"), TEXT("II"), TEXT("III"), TEXT("IV"), TEXT("V"), TEXT("VI"), TEXT("VII"), TEXT("VIII"), TEXT("IX"), TEXT("X") };
		return R[FMath::Clamp(N, 0, 10)];
	}
}

#undef LOCTEXT_NAMESPACE
