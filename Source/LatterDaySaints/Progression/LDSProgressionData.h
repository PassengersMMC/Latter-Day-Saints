#pragma once

#include "CoreMinimal.h"

/** The browser's 33 degrees and 14 achievements, ported verbatim (src/main.js DEGREES, BODIES, ACH). */
namespace LDSProgressionData
{
	struct FDegreeRow { const TCHAR* Name; const TCHAR* Motto; int32 Body; };
	struct FAchievementRow { const TCHAR* Id; const TCHAR* Name; const TCHAR* Description; };

	extern const FDegreeRow Degrees[33];
	extern const TCHAR* const BodyNames[6];
	extern const FAchievementRow Achievements[14];

	/** Points earned, all told, to stand at degree Level (1..33). The browser's rankNeed. */
	inline int64 RankNeed(int32 Level) { return (int64)FMath::FloorToDouble(350.0 * FMath::Pow((double)(Level - 1), 1.75) + 0.5); }
	inline int32 RankOf(int64 Xp) { int32 Lv = 1; while (Lv < 33 && Xp >= RankNeed(Lv + 1)) { ++Lv; } return Lv; }
}
