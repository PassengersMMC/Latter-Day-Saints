#include "Menu/LDSMenuSettings.h"

#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/ConfigCacheIni.h"

#define LOCTEXT_NAMESPACE "LDSMenu"

namespace
{
static TAutoConsoleVariable<float> LDSMenuCVarFov(TEXT("lds.Fov"), 90.f, TEXT("Player field of view in degrees (70..110)."), ECVF_Default);
static TAutoConsoleVariable<float> LDSMenuCVarSens(TEXT("lds.input.Sensitivity"), 1.f, TEXT("Mouse and stick look sensitivity multiplier (0.2..3)."), ECVF_Default);
static TAutoConsoleVariable<int32> LDSMenuCVarInvert(TEXT("lds.input.InvertY"), 0, TEXT("1 inverts vertical look."), ECVF_Default);
static TAutoConsoleVariable<float> LDSMenuCVarMaster(TEXT("lds.audio.Master"), 1.f, TEXT("Master volume."), ECVF_Default);
static TAutoConsoleVariable<float> LDSMenuCVarSfx(TEXT("lds.audio.SFX"), 1.f, TEXT("Effects volume."), ECVF_Default);
static TAutoConsoleVariable<float> LDSMenuCVarMusic(TEXT("lds.audio.Music"), 1.f, TEXT("Music volume."), ECVF_Default);

	const TCHAR* LDSMenuSection = TEXT("LDSMenu");
	bool bLDSMenuLoaded = false;

	TAutoConsoleVariable<float>& LDSMenuBusVar(ELDSAudioBus Bus)
	{
		switch (Bus)
		{
		case ELDSAudioBus::SFX: return LDSMenuCVarSfx;
		case ELDSAudioBus::Music: return LDSMenuCVarMusic;
		default: return LDSMenuCVarMaster;
		}
	}
	UGameUserSettings* LDSMenuGUS() { return GEngine ? GEngine->GetGameUserSettings() : nullptr; }
}

void FLDSMenuSettings::Load()
{
	if (bLDSMenuLoaded || !GConfig) return;
	bLDSMenuLoaded = true;
	float F = 0.f;
	int32 I = 0;
	if (GConfig->GetFloat(LDSMenuSection, TEXT("Fov"), F, GGameUserSettingsIni)) LDSMenuCVarFov->Set(FMath::Clamp(F, 70.f, 110.f), ECVF_SetByGameSetting);
	if (GConfig->GetFloat(LDSMenuSection, TEXT("Sensitivity"), F, GGameUserSettingsIni)) LDSMenuCVarSens->Set(FMath::Clamp(F, 0.2f, 3.f), ECVF_SetByGameSetting);
	if (GConfig->GetInt(LDSMenuSection, TEXT("InvertY"), I, GGameUserSettingsIni)) LDSMenuCVarInvert->Set(I ? 1 : 0, ECVF_SetByGameSetting);
	if (GConfig->GetFloat(LDSMenuSection, TEXT("Master"), F, GGameUserSettingsIni)) LDSMenuCVarMaster->Set(FMath::Clamp(F, 0.f, 1.5f), ECVF_SetByGameSetting);
	if (GConfig->GetFloat(LDSMenuSection, TEXT("SFX"), F, GGameUserSettingsIni)) LDSMenuCVarSfx->Set(FMath::Clamp(F, 0.f, 1.5f), ECVF_SetByGameSetting);
	if (GConfig->GetFloat(LDSMenuSection, TEXT("Music"), F, GGameUserSettingsIni)) LDSMenuCVarMusic->Set(FMath::Clamp(F, 0.f, 1.5f), ECVF_SetByGameSetting);
}

void FLDSMenuSettings::Save()
{
	if (!GConfig) return;
	GConfig->SetFloat(LDSMenuSection, TEXT("Fov"), GetFov(), GGameUserSettingsIni);
	GConfig->SetFloat(LDSMenuSection, TEXT("Sensitivity"), GetSensitivity(), GGameUserSettingsIni);
	GConfig->SetInt(LDSMenuSection, TEXT("InvertY"), GetInvertY() ? 1 : 0, GGameUserSettingsIni);
	GConfig->SetFloat(LDSMenuSection, TEXT("Master"), GetVolume(ELDSAudioBus::Master), GGameUserSettingsIni);
	GConfig->SetFloat(LDSMenuSection, TEXT("SFX"), GetVolume(ELDSAudioBus::SFX), GGameUserSettingsIni);
	GConfig->SetFloat(LDSMenuSection, TEXT("Music"), GetVolume(ELDSAudioBus::Music), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void FLDSMenuSettings::ApplyAudio(const UObject* World)
{
	ULDSSound::SetBusVolume(World, ELDSAudioBus::Master, GetVolume(ELDSAudioBus::Master), 0.f);
	ULDSSound::SetBusVolume(World, ELDSAudioBus::SFX, GetVolume(ELDSAudioBus::SFX), 0.f);
	ULDSSound::SetBusVolume(World, ELDSAudioBus::Music, GetVolume(ELDSAudioBus::Music), 0.f);
}

float FLDSMenuSettings::GetFov() { return LDSMenuCVarFov.GetValueOnGameThread(); }
float FLDSMenuSettings::GetSensitivity() { return LDSMenuCVarSens.GetValueOnGameThread(); }
bool FLDSMenuSettings::GetInvertY() { return LDSMenuCVarInvert.GetValueOnGameThread() != 0; }
float FLDSMenuSettings::GetVolume(ELDSAudioBus Bus) { return LDSMenuBusVar(Bus).GetValueOnGameThread(); }

void FLDSMenuSettings::SetFov(float D) { LDSMenuCVarFov->Set(FMath::Clamp(D, 70.f, 110.f), ECVF_SetByGameSetting); Save(); }
void FLDSMenuSettings::SetSensitivity(float V) { LDSMenuCVarSens->Set(FMath::Clamp(V, 0.2f, 3.f), ECVF_SetByGameSetting); Save(); }
void FLDSMenuSettings::SetInvertY(bool b) { LDSMenuCVarInvert->Set(b ? 1 : 0, ECVF_SetByGameSetting); Save(); }
void FLDSMenuSettings::SetVolume(const UObject* World, ELDSAudioBus Bus, float V)
{
	LDSMenuBusVar(Bus)->Set(FMath::Clamp(V, 0.f, 1.5f), ECVF_SetByGameSetting);
	ULDSSound::SetBusVolume(World, Bus, GetVolume(Bus), 0.05f);
	Save();
}

const TArray<FText>& FLDSMenuSettings::PresetNames()
{
	static const TArray<FText> Names = { LOCTEXT("Low", "Low"), LOCTEXT("Medium", "Medium"), LOCTEXT("High", "High"), LOCTEXT("Epic", "Epic") };
	return Names;
}

int32 FLDSMenuSettings::GetPreset()
{
	UGameUserSettings* S = LDSMenuGUS();
	return S ? S->GetOverallScalabilityLevel() : -1;
}

void FLDSMenuSettings::SetPreset(int32 Level)
{
	if (UGameUserSettings* S = LDSMenuGUS())
	{
		S->SetOverallScalabilityLevel(FMath::Clamp(Level, 0, 3));
		ApplyGraphics();
	}
}

const TArray<FIntPoint>& FLDSMenuSettings::Resolutions()
{
	static TArray<FIntPoint> List;
	if (List.Num() == 0)
	{
		TArray<FIntPoint> All;
		UKismetSystemLibrary::GetSupportedFullscreenResolutions(All);
		for (const FIntPoint& R : All)
		{
			if (R.X >= 1024 && R.Y >= 576 && R.X * 9 >= R.Y * 14)   // 16:9-ish and wider; skip tall oddities
			{
				List.AddUnique(R);
			}
		}
		if (UGameUserSettings* S = LDSMenuGUS())
		{
			List.AddUnique(S->GetScreenResolution());
		}
		List.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
	}
	return List;
}

int32 FLDSMenuSettings::GetResolutionIndex()
{
	UGameUserSettings* S = LDSMenuGUS();
	const TArray<FIntPoint>& L = Resolutions();
	const int32 Found = S ? L.IndexOfByKey(S->GetScreenResolution()) : INDEX_NONE;
	return Found == INDEX_NONE ? FMath::Max(0, L.Num() - 1) : Found;
}

void FLDSMenuSettings::SetResolutionIndex(int32 Index)
{
	const TArray<FIntPoint>& L = Resolutions();
	if (UGameUserSettings* S = LDSMenuGUS(); S && L.IsValidIndex(Index))
	{
		S->SetScreenResolution(L[Index]);
		ApplyGraphics();
	}
}

int32 FLDSMenuSettings::GetWindowMode()
{
	UGameUserSettings* S = LDSMenuGUS();
	if (!S) return 1;
	switch (S->GetFullscreenMode())
	{
	case EWindowMode::Windowed: return 0;
	case EWindowMode::Fullscreen: return 2;
	default: return 1;
	}
}

void FLDSMenuSettings::SetWindowMode(int32 Mode)
{
	if (UGameUserSettings* S = LDSMenuGUS())
	{
		S->SetFullscreenMode(Mode == 0 ? EWindowMode::Windowed : Mode == 2 ? EWindowMode::Fullscreen : EWindowMode::WindowedFullscreen);
		ApplyGraphics();
	}
}

float FLDSMenuSettings::GetScreenPercent()
{
	UGameUserSettings* S = LDSMenuGUS();
	if (!S) return 100.f;
	float Norm, Val, Min, Max;
	S->GetResolutionScaleInformationEx(Norm, Val, Min, Max);
	return FMath::Clamp(Val, 50.f, 100.f);
}

void FLDSMenuSettings::SetScreenPercent(float Percent)
{
	if (UGameUserSettings* S = LDSMenuGUS())
	{
		S->SetResolutionScaleValueEx(FMath::Clamp(Percent, 50.f, 100.f));
		ApplyGraphics();
	}
}

void FLDSMenuSettings::ApplyGraphics()
{
	UGameUserSettings* S = LDSMenuGUS();
	if (!S) return;
	if (GIsEditor)
	{
		// Inside the editor the window is not ours: apply the scalability groups only.
		S->ApplyNonResolutionSettings();
		S->SaveSettings();
		return;
	}
	S->ApplySettings(false);
	S->SaveSettings();
}

#undef LOCTEXT_NAMESPACE
