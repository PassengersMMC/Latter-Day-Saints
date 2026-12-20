#pragma once

#include "CoreMinimal.h"

struct FLDSWeaponRow;

/**
 * The browser game's attachment table (src/main.js ATT, mirrored in Data/attachments.csv), compiled in.
 * 7 gun slots (muzzle, barrel, under, optic, mag, stock, ammo) and 3 blade slots (edge, hilt, metal).
 * An attachment is chosen per weapon in the gunsmith and is fitted the moment the weapon's forge level reaches its level.
 */
enum class ELDSAttStat : uint8
{
	Damage, Spread, Hip, Ads, Kick, Rate, Mag, Reload, Range, Reach, Zoom, Count
};

struct FLDSAttachmentDef
{
	FName Id;
	FName Slot;
	int32 ForgeLevel = 1;
	FText Name;
	FText CellName;   // energy weapons call the ammo slot something else
	FText Line;
	float Fx[static_cast<int32>(ELDSAttStat::Count)];

	FLDSAttachmentDef() { for (float& F : Fx) { F = 1.f; } }
};

namespace LDSAttachments
{
	const TArray<FLDSAttachmentDef>& All();
	const FLDSAttachmentDef* Find(FName Id);

	/** Slot ids for a weapon: seven for a gun, three for a blade. */
	const TArray<FName>& GunSlots();
	const TArray<FName>& BladeSlots();
	TArray<FName> SlotsFor(const FLDSWeaponRow& Row);
	FText SlotLabel(FName Slot);

	/** Attachment ids this weapon can take in a slot (from its Att_* column in the weapons table). */
	TArray<FName> OptionsFor(const FLDSWeaponRow& Row, FName Slot);

	/** The attachment's name for this weapon (the energy "cell" wording on energy weapons). */
	FText DisplayName(const FLDSWeaponRow& Row, const FLDSAttachmentDef& Def);

	FString RomanNumeral(int32 N);
}
