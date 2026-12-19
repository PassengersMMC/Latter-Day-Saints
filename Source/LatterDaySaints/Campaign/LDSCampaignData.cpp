#include "Campaign/LDSCampaignData.h"

namespace
{
	FLDSCaptionLine CampL(const TCHAR* Title, const TCHAR* Sub, float Secs)
	{
		FLDSCaptionLine C;
		C.Title = Title;
		C.Sub = Sub;
		C.Secs = Secs;
		return C;
	}
}

namespace LDSCampaignData
{
	const TArray<FLDSChapterDef>& Chapters()
	{
		static TArray<FLDSChapterDef> List;
		if (List.Num() == 0)
		{
			// Text is the browser's, word for word (main.js 7501-7516).
			{
				FLDSChapterDef C;
				C.Name = TEXT("Chapmanville"); C.From = 1; C.To = 5; C.Time = 18.6f; C.Weather = TEXT("clear"); C.AtmosPreset = "Golden";
				C.bHasBoss = true; C.Boss = ELDSEnemyType::Captain;
				C.Intro = {
					CampL(TEXT("Chapter one  ·  Chapmanville, 1863"), TEXT("Six thousand dollars in gold coin, twenty-two pounds of it, has come up the Guyandotte for Bentley Lodge."), 6.5f),
					CampL(TEXT("The gold goes down into the cellar"), TEXT("Hold the square while the brothers carry it into the Chapman house. Every door in town is barred: buy your way in."), 6.5f),
					CampL(TEXT("Ned Chapman’s tunnel"), TEXT("It runs from his cellar to the river. The wounded lie above it, and the dead will find it."), 6.f) };
				C.BossSay = CampL(TEXT("The Zouave captain is at the bridge"), TEXT("He has been sent for the gold. Put him down."), 5.5f);
				C.Won = CampL(TEXT("Chapmanville holds"), TEXT("The captain carried the lodge’s own orders, taken off a courier. Read them."), 5.5f);
				List.Add(C);
			}
			{
				FLDSChapterDef C;
				C.Name = TEXT("The Landing"); C.From = 6; C.To = 10; C.Time = 15.5f; C.Weather = TEXT("rain"); C.AtmosPreset = "Storm";   // TODO: a lighter rain preset from the atmosphere agent
				C.Intro = { CampL(TEXT("Chapter two  ·  The Landing"), TEXT("At low twelve the gold goes out through the tunnel to the quay. Hold the landing till it is away."), 6.5f) };
				C.Won = CampL(TEXT("The landing is held"), TEXT("The gold went up Bentley Branch by night, to be buried by the square and compass. Go between the pillars and find it."), 5.5f);
				List.Add(C);
			}
			{
				FLDSChapterDef C;
				C.Name = TEXT("Bentley Branch"); C.From = 11; C.To = 15; C.Time = 23.4f; C.Weather = TEXT("clear"); C.AtmosPreset = "Night";
				C.Intro = {
					CampL(TEXT("Chapter three  ·  Bentley Branch"), TEXT("Three oaks at 3, 6 and 9 feet. A second node across 15. A sprig of acacia. The brothers left a survey, not a map."), 7.f),
					CampL(TEXT("The survey"), TEXT("Start at the oak node, sight the baseline west-south-west, and dig where the feet fall. Most of it is decoy."), 6.5f) };
				C.Won = CampL(TEXT("The serpent stone points past itself"), TEXT("Twenty-seven, thirty-six, forty-five: the forty-seventh problem of Euclid. One of them is a trap."), 5.5f);
				List.Add(C);
			}
			{
				FLDSChapterDef C;
				C.Name = TEXT("The Vault"); C.From = 16; C.To = 20; C.Time = 21.6f; C.Weather = TEXT("storm"); C.AtmosPreset = "Storm";
				C.bHasBoss = true; C.Boss = ELDSEnemyType::Colonel;
				C.Intro = { CampL(TEXT("Chapter four  ·  The Vault"), TEXT("The capstones, the empty pocket, the false wall with its chisel. Whoever reads the stones wrongly digs his own grave."), 7.f) };
				C.BossSay = CampL(TEXT("The Zouave colonel stands at the false wall"), TEXT("He means to have the gold himself."), 5.5f);
				C.Won = CampL(TEXT("The colonel is down"), TEXT("Six feet south of the serpent stone, the cross says it plainly: straight down."), 5.5f);
				List.Add(C);
			}
		}
		return List;
	}

	int32 ChapterIndexFor(int32 Wave)
	{
		const TArray<FLDSChapterDef>& C = Chapters();
		for (int32 i = 0; i < C.Num(); ++i)
		{
			if (Wave >= C[i].From && Wave <= C[i].To)
			{
				return i;
			}
		}
		return C.Num() - 1;
	}

	const FLDSChapterDef& ChapterFor(int32 Wave)
	{
		return Chapters()[ChapterIndexFor(Wave)];
	}

	const FLDSClueDef* ClueFor(int32 Wave)
	{
		static TMap<int32, FLDSClueDef> Clues;
		if (Clues.Num() == 0)
		{
			Clues.Add(5, { 9, TEXT("The lodge’s orders, off the captain"), TEXT("Three oaks set at 3, 6 and 9 feet: the primary node.") });
			Clues.Add(10, { 15, TEXT("A surveyor’s book on the quay"), TEXT("A second node of three oaks, fifteen feet across from the first.") });
		}
		return Clues.Find(Wave);
	}

	const TArray<int32>& AllNumbers()
	{
		static const TArray<int32> N = { 9, 15, 27, 36, 45 };
		return N;
	}

	const TArray<FLDSSpotDef>& Spots()
	{
		static TArray<FLDSSpotDef> S;
		if (S.Num() == 0)
		{
			S.Add({ "node", 0.f, 0.f, TEXT("the oak node"), TEXT("Sight the baseline"), 1.4f });
			S.Add({ "chain", 8.f, 0.f, TEXT("the iron line at 8 feet"), TEXT("Dig"), 2.2f });
			S.Add({ "ouro", 27.f, 0.f, TEXT("the acacia pit at 27 feet"), TEXT("Dig"), 3.f });
			S.Add({ "cap", 33.f, 0.f, TEXT("the capstones at 33 feet"), TEXT("Dig"), 2.4f });
			S.Add({ "pocket", 36.f, 0.f, TEXT("the pocket at 36 feet"), TEXT("Dig"), 3.f });
			S.Add({ "wall", 43.5f, 0.f, TEXT("the side of the stone stack at 45 feet"), TEXT("Dig into"), 3.f });
			S.Add({ "cross", 27.f, 6.f, TEXT("the loose ground 6 feet south of the serpent stone"), TEXT("Dig"), 3.2f });
			S.Add({ "gold", 27.f, 6.f, TEXT("straight down under the cross"), TEXT("Dig"), 4.f });
		}
		return S;
	}

	FVector2D SurveyPointCm(float Feet, float SouthFeet)
	{
		// at(f, south) = [D.x + u.x * f * ft, D.z + u.z * f * ft + south * ft]  (browser x, z in metres)
		const float X = DatumX + DirX * Feet * FootM;
		const float Z = DatumZ + DirZ * Feet * FootM + SouthFeet * FootM;
		return FVector2D(X * 100.f, Z * 100.f);
	}

	TArray<ELDSEnemyType> BuildWaveList(int32 N)
	{
		using E = ELDSEnemyType;
		const int32 C = ChapterIndexFor(N);
		struct FPick { E Type; float Upto; };
		static const TArray<TArray<FPick>> Picks = {
			{ { E::Shambler, 1.f } },
			{ { E::Shambler, 0.72f }, { E::Wisp, 1.f } },
			{ { E::Wisp, 0.3f }, { E::Shambler, 0.7f }, { E::Brute, 1.f } },
			{ { E::Shambler, 0.5f }, { E::Brute, 0.78f }, { E::Wisp, 1.f } },
		};
		TArray<E> List;
		auto InsertRandom = [&List](E T) { List.Insert(T, FMath::RandRange(0, List.Num())); };
		const int32 Count = FMath::RoundToInt(4.f + N * 1.05f);
		for (int32 i = 0; i < Count; ++i)
		{
			const float R = FMath::FRand();
			for (const FPick& P : Picks[C])
			{
				if (R < P.Upto) { List.Add(P.Type); break; }
			}
		}
		for (int32 i = 0; i < (C == 1 ? 3 : 1); ++i)
		{
			InsertRandom(E::Bee);
		}
		if (N == 10) { List.Add(E::Ruffian); List.Add(E::Ruffian); }
		if (N == 15) { List.Add(E::Brute); List.Add(E::Brute); List.Add(E::Ruffian); }
		if (N >= 18) { List.Add(E::Ruffian); }
		if (N % 5 == 0)
		{
			// The hounds run only every fifth wave, each at a random place in the order (the browser's story list, not the pack of survival).
			const int32 Hounds = FMath::Min(10, FMath::RoundToInt(3.f + N / 5.f * 2.f));
			for (int32 i = 0; i < Hounds; ++i) { InsertRandom(E::Hound); }
		}
		// The boss goes at the front: drawn from the back, he comes last, after his men.
		if (N == 5) { List.Insert(E::Captain, 0); }
		if (N == 20) { List.Insert(E::Colonel, 0); }

		// What can't be spawned yet: a wisp's place goes to a shambler so the wave keeps its size; the rest are left out.
		for (int32 i = List.Num() - 1; i >= 0; --i)
		{
			if (LDSEnemies::ClassForType(List[i])) { continue; }
			if (List[i] == E::Wisp) { List[i] = E::Shambler; }
			else { List.RemoveAt(i); }
		}
		return List;
	}

	FString Roman(int32 N)
	{
		static const TPair<int32, const TCHAR*> Map[] = { {1000, TEXT("M")}, {900, TEXT("CM")}, {500, TEXT("D")}, {400, TEXT("CD")}, {100, TEXT("C")}, {90, TEXT("XC")},
			{50, TEXT("L")}, {40, TEXT("XL")}, {10, TEXT("X")}, {9, TEXT("IX")}, {5, TEXT("V")}, {4, TEXT("IV")}, {1, TEXT("I")} };
		FString Out;
		for (const auto& P : Map)
		{
			while (N >= P.Key) { Out += P.Value; N -= P.Key; }
		}
		return Out;
	}
}
