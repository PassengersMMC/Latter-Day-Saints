#include "Menu/LDSMenuSettings.h"

#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/ConfigCacheIni.h"

#define LOCTEXT_NAMESPACE "LDSMenu"

static TAutoConsoleVariable<float> CVarFov(TEXT("lds.Fov"), 90.f, TEXT("Player field of view in degrees (70..110)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSens(TEXT("lds.input.Sensitivity"), 1.f, TEXT("Mouse and stick look sensitivity multiplier (0.2..3)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarInvert(TEXT("lds.input.InvertY"), 0, TEXT("1 inverts vertical look."), ECVF_Default);
static TAutoConsoleVariable<float> CVarMaster(TEXT("lds.audio.Master"), 1.f, TEXT("Master volume."), ECVF_Default);
static TAutoConsoleVariable<float> CVarSfx(TEXT("lds.audio.SFX"), 1.f, TEXT("Effects volume."), ECVF_Default);
static TAutoConsoleVariable<float> CVarMusic(TEXT("lds.audio.Music"), 1.f, TEXT("Music volume."), ECVF_Default);

namespace
{
	const TCHAR* Section = TEXT("LDSMenu");
	bool bLoaded = false;

	TAutoConsoleVariable<float>& BusVar(ELDSAudioBus Bus)
	{
		switch (Bus)
		{
		case ELDSAudioBus::SFX: return CVarSfx;
		case ELDSAudioBus::Music: return CVarMusic;
		default: return CVarMaster;
		}
	}
	UGameUserSettings* GUS() { return GEngine ? GEngine->GetGameUserSettings() : nullptr; }
}

void FLDSMenuSettings::Load()
{
	if (bLoaded || !GConfig) return;
	bLoaded = true;
	float F = 0.f;
	int32 I = 0;
	if (GConfig->GetFloat(Section, TEXT("Fov"), F, GGameUserSettingsIni)) CVarFov->Set(FMath::Clamp(F, 70.f, 110.f), ECVF_SetByGameSetting);
	if (GConfig->GetFloat(Section, TEXT("Sensitivity"), F, GGameUserSettingsIni)) CVarSens->Set(FMath::Clamp(F, 0.2f, 3.f), ECVF_SetByGameSetting);
	if (GConfig->GetInt(Section, TEXT("InvertY"), I, GGameUserSettingsIni)) CVarInvert->Set(I ? 1 : 0, ECVF_SetByGameSetting);
	if (GConfig->GetFloat(Section, TEXT("Master"), F, GGameUserSettingsIni)) CVarMaster->Set(FMath::Clamp(F, 0.f, 1.5f), ECVF_SetByGameSetting);
	if (GConfig->GetFloat(Section, TEXT("SFX"), F, GGameUserSettingsIni)) CVarSfx->Set(FMath::Clamp(F, 0.f, 1.5f), ECVF_SetByGameSetting);
	if (GConfig->GetFloat(Section, TEXT("Music"), F, GGameUserSettingsIni)) CVarMusic->Set(FMath::Clamp(F, 0.f, 1.5f), ECVF_SetByGameSetting);
}

void FLDSMenuSettings::Save()
{
	if (!GConfig) return;
	GConfig->SetFloat(Section, TEXT("Fov"), GetFov(), GGameUserSettingsIni);
	GConfig->SetFloat(Section, TEXT("Sensitivity"), GetSensitivity(), GGameUserSettingsIni);
	GConfig->SetInt(Section, TEXT("InvertY"), GetInvertY() ? 1 : 0, GGameUserSettingsIni);
	GConfig->SetFloat(Section, TEXT("Master"), GetVolume(ELDSAudioBus::Master), GGameUserSettingsIni);
	GConfig->SetFloat(Section, TEXT("SFX"), GetVolume(ELDSAudioBus::SFX), GGameUserSettingsIni);
	GConfig->SetFloat(Section, TEXT("Music"), GetVolume(ELDSAudioBus::Music), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void FLDSMenuSettings::ApplyAudio(const UObject* World)
{
	ULDSSound::SetBusVolume(World, ELDSAudioBus::Master, GetVolume(ELDSAudioBus::Master), 0.f);
	ULDSSound::SetBusVolume(World, ELDSAudioBus::SFX, GetVolume(ELDSAudioBus::SFX), 0.f);
	ULDSSound::SetBusVolume(World, ELDSAudioBus::Music, GetVolume(ELDSAudioBus::Music), 0.f);
}

float FLDSMenuSettings::GetFov() { return CVarFov.GetValueOnGameThread(); }
float FLDSMenuSettings::GetSensitivity() { return CVarSens.GetValueOnGameThread(); }
bool FLDSMenuSettings::GetInvertY() { return CVarInvert.GetValueOnGameThread() != 0; }
float FLDSMenuSettings::GetVolume(ELDSAudioBus Bus) { return BusVar(Bus).GetValueOnGameThread(); }

void FLDSMenuSettings::SetFov(float D) { CVarFov->Set(FMath::Clamp(D, 70.f, 110.f), ECVF_SetByGameSetting); Save(); }
void FLDSMenuSettings::SetSensitivity(float V) { CVarSens->Set(FMath::Clamp(V, 0.2f, 3.f), ECVF_SetByGameSetting); Save(); }
void FLDSMenuSettings::SetInvertY(bool b) { CVarInvert->Set(b ? 1 : 0, ECVF_SetByGameSetting); Save(); }
void FLDSMenuSettings::SetVolume(const UObject* World, ELDSAudioBus Bus, float V)
{
	BusVar(Bus)->Set(FMath::Clamp(V, 0.f, 1.5f), ECVF_SetByGameSetting);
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
	UGameUserSettings* S = GUS();
	return S ? S->GetOverallScalabilityLevel() : -1;
}

void FLDSMenuSettings::SetPreset(int32 Level)
{
	if (UGameUserSettings* S = GUS())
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
		if (UGameUserSettings* S = GUS())
		{
			List.AddUnique(S->GetScreenResolution());
		}
		List.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
	}
	return List;
}

int32 FLDSMenuSettings::GetResolutionIndex()
{
	UGameUserSettings* S = GUS();
	const TArray<FIntPoint>& L = Resolutions();
	const int32 Found = S ? L.IndexOfByKey(S->GetScreenResolution()) : INDEX_NONE;
	return Found == INDEX_NONE ? FMath::Max(0, L.Num() - 1) : Found;
}

void FLDSMenuSettings::SetResolutionIndex(int32 Index)
{
	const TArray<FIntPoint>& L = Resolutions();
	if (UGameUserSettings* S = GUS(); S && L.IsValidIndex(Index))
	{
		S->SetScreenResolution(L[Index]);
		ApplyGraphics();
	}
}

int32 FLDSMenuSettings::GetWindowMode()
{
	UGameUserSettings* S = GUS();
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
	if (UGameUserSettings* S = GUS())
	{
		S->SetFullscreenMode(Mode == 0 ? EWindowMode::Windowed : Mode == 2 ? EWindowMode::Fullscreen : EWindowMode::WindowedFullscreen);
		ApplyGraphics();
	}
}

float FLDSMenuSettings::GetScreenPercent()
{
	UGameUserSettings* S = GUS();
	if (!S) return 100.f;
	float Norm, Val, Min, Max;
	S->GetResolutionScaleInformationEx(Norm, Val, Min, Max);
	return FMath::Clamp(Val, 50.f, 100.f);
}

void FLDSMenuSettings::SetScreenPercent(float Percent)
{
	if (UGameUserSettings* S = GUS())
	{
		S->SetResolutionScaleValueEx(FMath::Clamp(Percent, 50.f, 100.f));
		ApplyGraphics();
	}
}

void FLDSMenuSettings::ApplyGraphics()
{
	UGameUserSettings* S = GUS();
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
