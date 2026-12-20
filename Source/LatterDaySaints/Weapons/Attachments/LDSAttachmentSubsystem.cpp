#include "Weapons/Attachments/LDSAttachmentSubsystem.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Weapons/LDSWeaponTypes.h"

void ULDSAttachmentSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Load();
}

ULDSAttachmentSubsystem* ULDSAttachmentSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<ULDSAttachmentSubsystem>() : nullptr;
}

FString ULDSAttachmentSubsystem::SavePath()
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("LDS/Attachments.txt"));
}

void ULDSAttachmentSubsystem::Load()
{
	Picks.Reset();
	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines, *SavePath())) { return; }
	for (const FString& Line : Lines)
	{
		TArray<FString> P;
		Line.ParseIntoArray(P, TEXT(" "), true);
		if (P.Num() == 3 && LDSAttachments::Find(FName(*P[2])))
		{
			Picks.FindOrAdd(FName(*P[0])).Add(FName(*P[1]), FName(*P[2]));
		}
	}
}

void ULDSAttachmentSubsystem::Save() const
{
	TArray<FString> Lines;
	for (const TPair<FName, TMap<FName, FName>>& W : Picks)
	{
		for (const TPair<FName, FName>& S : W.Value)
		{
			if (!S.Value.IsNone()) { Lines.Add(FString::Printf(TEXT("%s %s %s"), *W.Key.ToString(), *S.Key.ToString(), *S.Value.ToString())); }
		}
	}
	Lines.Sort();
	const FString Path = SavePath();
	IPlatformFile& Files = FPlatformFileManager::Get().GetPlatformFile();
	Files.CreateDirectoryTree(*FPaths::GetPath(Path));
	FFileHelper::SaveStringArrayToFile(Lines, *Path);
}

FName ULDSAttachmentSubsystem::GetPick(FName Weapon, FName Slot) const
{
	const TMap<FName, FName>* M = Picks.Find(Weapon);
	const FName* Id = M ? M->Find(Slot) : nullptr;
	return Id ? *Id : NAME_None;
}

bool ULDSAttachmentSubsystem::SetPick(const FLDSWeaponRow& Row, FName Weapon, FName Slot, FName Id)
{
	if (!Id.IsNone() && !LDSAttachments::OptionsFor(Row, Slot).Contains(Id)) { return false; }
	TMap<FName, FName>& M = Picks.FindOrAdd(Weapon);
	if (Id.IsNone()) { M.Remove(Slot); } else { M.Add(Slot, Id); }
	++Revision;
	Save();
	OnChanged.Broadcast();
	return true;
}

TArray<FName> ULDSAttachmentSubsystem::GetChosen(const FLDSWeaponRow& Row, FName Weapon) const
{
	TArray<FName> Out;
	for (const FName& Slot : LDSAttachments::SlotsFor(Row))
	{
		const FName Id = GetPick(Weapon, Slot);
		if (!Id.IsNone() && LDSAttachments::OptionsFor(Row, Slot).Contains(Id)) { Out.Add(Id); }
	}
	return Out;
}

TArray<FName> ULDSAttachmentSubsystem::GetFitted(const FLDSWeaponRow& Row, FName Weapon, int32 ForgeLevel) const
{
	TArray<FName> Out;
	for (const FName& Id : GetChosen(Row, Weapon))
	{
		const FLDSAttachmentDef* D = LDSAttachments::Find(Id);
		if (D && ForgeLevel >= D->ForgeLevel) { Out.Add(Id); }
	}
	return Out;
}

float ULDSAttachmentSubsystem::Product(const TArray<FName>& Ids, ELDSAttStat Stat)
{
	float K = 1.f;
	for (const FName& Id : Ids)
	{
		if (const FLDSAttachmentDef* D = LDSAttachments::Find(Id)) { K *= D->Fx[static_cast<int32>(Stat)]; }
	}
	return K;
}

float ULDSAttachmentSubsystem::Multiplier(const FLDSWeaponRow& Row, FName Weapon, int32 ForgeLevel, ELDSAttStat Stat) const
{
	return Product(GetFitted(Row, Weapon, ForgeLevel), Stat);
}

void ULDSAttachmentSubsystem::SetPreview(bool bOn, FName InHoverSlot, FName InHoverId, bool bInHoverActive)
{
	if (bPreview == bOn && HoverSlot == InHoverSlot && HoverId == InHoverId && bHoverActive == bInHoverActive) { return; }
	bPreview = bOn;
	HoverSlot = InHoverSlot;
	HoverId = InHoverId;
	bHoverActive = bOn && bInHoverActive;
	++Revision;
	OnChanged.Broadcast();
}

TArray<FName> ULDSAttachmentSubsystem::GetDisplayed(const FLDSWeaponRow& Row, FName Weapon, int32 ForgeLevel) const
{
	if (!bPreview) { return GetFitted(Row, Weapon, ForgeLevel); }
	TArray<FName> Out;
	for (const FName& Slot : LDSAttachments::SlotsFor(Row))
	{
		FName Id = (bHoverActive && Slot == HoverSlot) ? HoverId : GetPick(Weapon, Slot);
		if (!Id.IsNone() && LDSAttachments::OptionsFor(Row, Slot).Contains(Id)) { Out.Add(Id); }
	}
	return Out;
}
