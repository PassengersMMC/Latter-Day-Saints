// LDSPsoTour: a scripted tour that touches every shader permutation the game draws, so a packaged Development build run with
// `-logPSO` records a complete PSO list (see docs/packaging.md, "PSO cache"). Not used in normal play.
//   LDSPsoTour [quit]   starts a match, then every ~1.5 s runs one step: teleport to a place, change the atmosphere, hold each
//                       weapon and fire it, spawn each enemy type, drop each pickup. With `quit` the game exits at the end.
#include "Game/LDSPsoTour.h"
#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Containers/Ticker.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/Parse.h"
#include "HAL/PlatformTime.h"

namespace
{
	struct FPsoStep
	{
		FString Cmd;       // console command, run through the player controller
		FVector Teleport = FVector::ZeroVector;
		bool bTeleport = false;
		float Wait = 1.5f;
	};

	TArray<FPsoStep> BuildSteps()
	{
		TArray<FPsoStep> S;
		auto C = [&S](const TCHAR* Cmd, float Wait = 1.5f) { FPsoStep P; P.Cmd = Cmd; P.Wait = Wait; S.Add(P); };
		auto T = [&S](float X, float Y, float Z, float Wait = 3.f) { FPsoStep P; P.bTeleport = true; P.Teleport = FVector(X, Y, Z); P.Wait = Wait; S.Add(P); };
		C(TEXT("LDSWaves start"), 4.f);
		// weapons (rows of DT_Weapons): give, then fire a few bursts
		const TCHAR* Weapons[] = { TEXT("pistol"), TEXT("revolver"), TEXT("mpistol"), TEXT("sawn"), TEXT("ray"), TEXT("flint"), TEXT("smg"), TEXT("carbine"), TEXT("battle"),
			TEXT("lever"), TEXT("bolt"), TEXT("pump"), TEXT("autoshot"), TEXT("lmg"), TEXT("minigun"), TEXT("rocket"), TEXT("nade"), TEXT("plasma"), TEXT("rail"),
			TEXT("crossbow"), TEXT("flame"), TEXT("claw"), TEXT("sword"), TEXT("maul"), TEXT("trowel") };
		for (const TCHAR* W : Weapons)
		{
			C(*FString::Printf(TEXT("LDSWeapon give %s"), W), 1.2f);
			C(TEXT("LDSWeapon fire"), 0.4f); C(TEXT("LDSWeapon fire"), 0.4f); C(TEXT("LDSWeapon fire"), 0.4f);
			C(TEXT("LDSWeapon aim"), 0.6f); C(TEXT("LDSWeapon fire"), 0.5f); C(TEXT("LDSWeapon unaim"), 0.3f);
			C(TEXT("LDSWeapon reload"), 1.0f);
		}
		// every enemy type, close to the player, so their materials, FX and attacks draw
		const TCHAR* Enemies[] = { TEXT("shambler"), TEXT("hound"), TEXT("brute"), TEXT("ruffian"), TEXT("captain"), TEXT("colonel"), TEXT("wisp"), TEXT("bee"), TEXT("rig") };
		for (const TCHAR* E : Enemies)
		{
			C(*FString::Printf(TEXT("LDSSpawn %s 2 8"), E), 2.f);
			C(TEXT("LDSWeapon fire"), 0.4f); C(TEXT("LDSWeapon fire"), 2.f);
			C(TEXT("LDSSpawn clear"), 0.5f);
		}
		C(TEXT("LDSDrop honey"), 1.f); C(TEXT("LDSDrop double"), 1.f); C(TEXT("LDSDrop nuke"), 2.f);
		for (int32 R = 1; R <= 9; ++R) { C(*FString::Printf(TEXT("LDSDrop relic %d"), R), 0.7f); }
		// atmosphere: every preset at the woods spawn, then the meadow, the town, the east hills and the fort
		const TCHAR* Atmos[] = { TEXT("Afternoon"), TEXT("Golden"), TEXT("Dusk"), TEXT("Night"), TEXT("Dawn"), TEXT("Storm"), TEXT("RedMist"), TEXT("RedMistNight"), TEXT("Day"), TEXT("RedSun") };
		for (const TCHAR* A : Atmos) { C(*FString::Printf(TEXT("LDSAtmos %s 0"), A), 2.5f); }
		C(TEXT("LDSAtmos Storm 0"), 1.f); C(TEXT("LDSAtmos flash"), 3.f);
		C(TEXT("LDSAtmos Afternoon 0"), 1.f);
		T(8000, 1500, 3000); T(37800, 1200, -2830, 5.f); C(TEXT("LDSSpawn shambler 3 6"), 3.f); C(TEXT("LDSSpawn clear"), 0.5f);
		T(30000, -5000, 3000); T(0, -7500, 3000); T(0, -6200, 3000);
		C(TEXT("LDSBreach tear all"), 3.f); C(TEXT("LDSBreach board all"), 3.f); C(TEXT("LDSBreach reset all"), 1.f);
		C(TEXT("LDSUse"), 1.f); C(TEXT("LDSUseNow"), 1.f);
		T(260, -1350, 300, 3.f);
		return S;
	}

	struct FTourState : TSharedFromThis<FTourState>
	{
		TWeakObjectPtr<UWorld> World;
		TArray<FPsoStep> Steps;
		int32 Index = 0;
		float Acc = 0.f;
		bool bQuit = false;
		int32 Frames = 0, Over33 = 0, Over100 = 0;
		float Worst = 0.f;
		FTSTicker::FDelegateHandle Handle;
	};

	void StartTour(const TArray<FString>& Args, UWorld* World)
	{
		if (!World) { return; }
		TSharedRef<FTourState> St = MakeShared<FTourState>();
		St->World = World;
		St->Steps = BuildSteps();
		St->bQuit = Args.Contains(TEXT("quit"));
		UE_LOG(LogTemp, Display, TEXT("LDSPsoTour: %d steps"), St->Steps.Num());
		St->Handle = FTSTicker::GetCoreTicker().AddTicker(TEXT("LDSPsoTour"), 0.f, [St](float Dt)
		{
			UWorld* W = St->World.Get();
			if (!W) { return false; }
			St->Acc -= Dt;
			// hitch statistics over the whole tour (the first-time-shader stutter this exists to remove)
			++St->Frames; St->Worst = FMath::Max(St->Worst, Dt); St->Over33 += Dt > 0.033f; St->Over100 += Dt > 0.1f;
			if (St->Acc > 0.f) { return true; }
			if (St->Index >= St->Steps.Num())
			{
				UE_LOG(LogTemp, Display, TEXT("LDSPsoTour: done. frames %d, over 33 ms %d, over 100 ms %d, worst %.0f ms"), St->Frames, St->Over33, St->Over100, St->Worst * 1000.f);
				if (St->bQuit)
				{
					// let the PSO log flush through a couple of frames
					if (APlayerController* PC = UGameplayStatics::GetPlayerController(W, 0)) { PC->ConsoleCommand(TEXT("quit")); }
				}
				return false;
			}
			const FPsoStep& P = St->Steps[St->Index++];
			APlayerController* PC = UGameplayStatics::GetPlayerController(W, 0);
			if (PC)
			{
				if (P.bTeleport && PC->GetPawn())
				{
					PC->GetPawn()->SetActorLocation(P.Teleport, false, nullptr, ETeleportType::TeleportPhysics);
					PC->SetControlRotation(FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(-P.Teleport.Y, -P.Teleport.X)), 0.f));
				}
				if (!P.Cmd.IsEmpty()) { PC->ConsoleCommand(P.Cmd); }
			}
			UE_LOG(LogTemp, Display, TEXT("LDSPsoTour: step %d/%d %s"), St->Index, St->Steps.Num(), P.bTeleport ? TEXT("teleport") : *P.Cmd);
			St->Acc = P.Wait;
			return true;
		});
	}

	FAutoConsoleCommandWithWorldAndArgs GLDSPsoTour(
		TEXT("LDSPsoTour"),
		TEXT("LDSPsoTour [quit]: scripted tour of weapons, enemies, drops, weather and places so `-logPSO` records every PSO (docs/packaging.md)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&StartTour));

}

void ULDSPsoTourSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	// `LatterDaySaints.exe -PsoTour [-PsoTourQuit] -logPSO`: waits in the menu, opens L_Valley, waits for a pawn, then runs the tour.
	if (!FParse::Param(FCommandLine::Get(), TEXT("PsoTour"))) { return; }
	const double Start = FPlatformTime::Seconds();
	TSharedRef<int32> Phase = MakeShared<int32>(0);
	TSharedRef<double> T0 = MakeShared<double>(Start);
	TWeakObjectPtr<UGameInstance> GI = GetGameInstance();
	Handle = FTSTicker::GetCoreTicker().AddTicker(TEXT("LDSPsoTourAuto"), 1.f, [Phase, T0, GI](float)
	{
		UWorld* W = GI.IsValid() ? GI->GetWorld() : nullptr;
		if (!W) { return true; }
		const double Now = FPlatformTime::Seconds() - *T0;
		APlayerController* PC = UGameplayStatics::GetPlayerController(W, 0);
		if (*Phase == 0 && Now > 25.0)
		{
			GEngine->Exec(W, TEXT("open L_Valley"));
			*Phase = 1; *T0 = FPlatformTime::Seconds();
		}
		else if (*Phase == 1 && Now > 90.0 && W->GetName().Contains(TEXT("L_Valley")) && PC && PC->GetPawn())
		{
			TArray<FString> A;
			if (FParse::Param(FCommandLine::Get(), TEXT("PsoTourQuit"))) { A.Add(TEXT("quit")); }
			StartTour(A, W);
			return false;
		}
		return true;
	});
}

void ULDSPsoTourSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(Handle);
	Super::Deinitialize();
}
