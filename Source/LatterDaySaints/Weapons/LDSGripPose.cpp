#include "Weapons/LDSGripPose.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

FString FLDSGripTable::FilePath()
{
	return FPaths::Combine(FPaths::ProjectDir(), TEXT("Data/grip_poses.txt"));
}

TSharedRef<FLDSGripTable> FLDSGripTable::Load(FDateTime& OutTimestamp)
{
	TSharedRef<FLDSGripTable> Table = MakeShared<FLDSGripTable>();
	OutTimestamp = IFileManager::Get().GetTimeStamp(*FilePath());
	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines, *FilePath()))
	{
		UE_LOG(LogTemp, Warning, TEXT("LDSGrip: %s not found; the hands keep the clips' finger poses"), *FilePath());
		return Table;
	}
	for (const FString& Line : Lines)
	{
		FString Text = Line.TrimStartAndEnd();
		int32 Hash;
		if (Text.FindChar('#', Hash))
		{
			Text.LeftInline(Hash);
		}
		TArray<FString> W;
		Text.ParseIntoArrayWS(W);
		if (W.Num() < 3)
		{
			continue;
		}
		if (W[1] == TEXT("support"))
		{
			FLDSSupportPose& S = Table->Families.FindOrAdd(FName(*W[0])).Support;
			auto N = [&W](int32 I) { return W.IsValidIndex(I) ? FCString::Atof(*W[I]) : 0.f; };
			S.bActive = true;
			S.Pos = FVector(N(2), N(3), N(4));
			S.Rot = FVector(N(5), N(6), N(7));
			S.Weight = W.IsValidIndex(8) ? N(8) : 1.f;
			continue;
		}
		FLDSHandGrip& Grip = Table->Families.FindOrAdd(FName(*W[0])).Hand[W[1].StartsWith(TEXT("R"), ESearchCase::IgnoreCase) ? 1 : 0];
		Grip.bActive = true;
		const FString& Kind = W[2];
		auto Num = [&W](int32 I) { return W.IsValidIndex(I) ? FCString::Atof(*W[I]) : 0.f; };
		if (Kind == TEXT("weight"))
		{
			Grip.Weight = Num(3);
		}
		else if (Kind == TEXT("thumb"))
		{
			Grip.Thumb = { Num(3), Num(4), Num(5), Num(6) };
		}
		else
		{
			const int32 Finger = Kind == TEXT("index") ? 0 : Kind == TEXT("middle") ? 1 : Kind == TEXT("ring") ? 2 : Kind == TEXT("pinky") ? 3 : -1;
			if (Finger >= 0)
			{
				Grip.Fingers[Finger] = { Num(3), Num(4), Num(5), Num(6) };
			}
		}
	}
	UE_LOG(LogTemp, Log, TEXT("LDSGrip: loaded %d grip families from %s"), Table->Families.Num(), *FilePath());
	return Table;
}
