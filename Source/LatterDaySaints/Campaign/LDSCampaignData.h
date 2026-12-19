#pragma once

#include "CoreMinimal.h"
#include "Enemies/LDSEnemyTypes.h"

/** One timed caption: a title, an italic line under it, and how long it stays (the browser's caption(a, b, secs)). */
struct FLDSCaptionLine
{
	FString Title;
	FString Sub;
	float Secs = 4.f;
};

/** A chapter of "The gold of Bentley Branch" (the browser's STORY.chapters, main.js ~7501). */
struct FLDSChapterDef
{
	FString Name;
	int32 From = 1, To = 5;
	float Time = 18.f;          // the browser's hour of day
	FString Weather;            // clear | rain | storm
	FName AtmosPreset;          // the nearest of the atmosphere director's presets (see LDSAtmosphereDirector)
	ELDSEnemyType Boss = ELDSEnemyType::Shambler;   // meaningful only if bHasBoss
	bool bHasBoss = false;
	TArray<FLDSCaptionLine> Intro;
	FLDSCaptionLine BossSay;
	FLDSCaptionLine Won;
};

/** A clue the town gives up when a wave is cleared (STORY.clues). */
struct FLDSClueDef
{
	int32 Value = 0;
	FString Title, Text;
};

/** A place on the survey line (SITE.spots, main.js ~7344). Positions are in true feet from the datum along the line. */
struct FLDSSpotDef
{
	FName Key;
	float Feet = 0.f;
	float SouthFeet = 0.f;
	const TCHAR* Name = TEXT("");
	const TCHAR* Verb = TEXT("Dig");
	float Secs = 3.f;
};

namespace LDSCampaignData
{
	/** The 4 chapters. */
	const TArray<FLDSChapterDef>& Chapters();
	/** The chapter a wave belongs to (waves past 20 map to the last). */
	const FLDSChapterDef& ChapterFor(int32 Wave);
	int32 ChapterIndexFor(int32 Wave);
	/** The clue won on clearing this wave (waves 5 and 10), or null. */
	const FLDSClueDef* ClueFor(int32 Wave);
	/** The numbers that open the real cache, in the order the trestle board shows them. */
	const TArray<int32>& AllNumbers();   // 9, 15, 27, 36, 45
	const TArray<FLDSSpotDef>& Spots();

	/** The browser's survey: datum (metres, x and z of the woods) and the unit direction of the line, in browser axes. */
	constexpr float DatumX = 7.1f, DatumZ = -5.9f, DirX = -0.772f, DirZ = 0.635f, FootM = 0.3048f;
	/** World position (cm) of a point `Feet` along the line and `SouthFeet` south of it. The browser's (x, y-up, z) m is UE (x*100, z*100, y*100). */
	FVector2D SurveyPointCm(float Feet, float SouthFeet = 0.f);

	/** The browser's storyList(n): who comes in wave n, drawn from the back. Types with no class yet are replaced or dropped. */
	TArray<ELDSEnemyType> BuildWaveList(int32 Wave);

	/** "I", "IV", "XII": the stamp numeral. */
	FString Roman(int32 N);
}
