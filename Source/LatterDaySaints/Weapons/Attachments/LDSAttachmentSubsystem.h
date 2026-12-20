#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Weapons/Attachments/LDSAttachmentTypes.h"
#include "LDSAttachmentSubsystem.generated.h"

struct FLDSWeaponRow;

DECLARE_MULTICAST_DELEGATE(FLDSAttachmentsChanged);

/**
 * What the player has chosen on each weapon in the gunsmith, kept between sessions (the browser's localStorage "bb-att").
 * A choice only takes effect once the weapon's forge level reaches the attachment's level (the browser's attOn): the gunsmith
 * picks, the forge fits. Saved as plain text, one "weapon slot attachment" line each, in Saved/LDS/Attachments.txt.
 */
UCLASS()
class LATTERDAYSAINTS_API ULDSAttachmentSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	static ULDSAttachmentSubsystem* Get(const UObject* WorldContext);

	/** The chosen attachment id in a slot (NAME_None = empty), whether or not it is forged yet. */
	FName GetPick(FName Weapon, FName Slot) const;
	/** Only accepted if the weapon can take it (pass the weapon's table row). Empty Id clears the slot. Saves. */
	bool SetPick(const FLDSWeaponRow& Row, FName Weapon, FName Slot, FName Id);

	/** Every chosen id for a weapon, in slot order, valid for the weapon. */
	TArray<FName> GetChosen(const FLDSWeaponRow& Row, FName Weapon) const;
	/** The chosen ids that this forge level has fitted. Forge level < 0 means "not in a game": nothing is fitted. */
	TArray<FName> GetFitted(const FLDSWeaponRow& Row, FName Weapon, int32 ForgeLevel) const;

	/** The product of one stat over a set of ids (the browser's attFx). */
	static float Product(const TArray<FName>& Ids, ELDSAttStat Stat);
	/** Shorthand: the fitted attachments' multiplier for one stat. */
	float Multiplier(const FLDSWeaponRow& Row, FName Weapon, int32 ForgeLevel, ELDSAttStat Stat) const;

	/**
	 * While the gunsmith is open the first-person gun shows what is chosen (and what the cursor rests on), forged or not, as the
	 * browser's studio does. HoverId = NAME_None with a slot shown means "preview that slot empty".
	 */
	void SetPreview(bool bOn, FName HoverSlot = NAME_None, FName HoverId = NAME_None, bool bHoverActive = false);
	bool IsPreviewing() const { return bPreview; }
	/** The ids to draw on a weapon right now: the fitted ones, or in preview the chosen ones with the hover applied. */
	TArray<FName> GetDisplayed(const FLDSWeaponRow& Row, FName Weapon, int32 ForgeLevel) const;

	/** Bumped on every change; the view model's attachment meshes rebuild when it moves. */
	int32 GetRevision() const { return Revision; }
	FLDSAttachmentsChanged OnChanged;

private:
	void Load();
	void Save() const;
	static FString SavePath();

	TMap<FName, TMap<FName, FName>> Picks;   // weapon -> slot -> attachment
	int32 Revision = 0;
	bool bPreview = false;
	bool bHoverActive = false;
	FName HoverSlot, HoverId;
};
