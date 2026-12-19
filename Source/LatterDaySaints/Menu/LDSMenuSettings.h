#pragma once

#include "CoreMinimal.h"
#include "Audio/LDSSound.h"

class UObject;

/**
 * The player's saved options that are not in UGameUserSettings (graphics preset, resolution and window mode are): field of view,
 * mouse sensitivity, invert Y and the three volume sliders. They live in cvars (so any system can read them cheaply) and are saved to
 * GameUserSettings.ini under [LDSMenu].
 *
 *   lds.Fov               degrees, 70..110, default 90. The weapon component should use this as its base field of view.
 *   lds.input.Sensitivity multiplier, 0.2..3, default 1. The character's Look() should scale its axis by it.
 *   lds.input.InvertY     0 or 1. The character's Look() should flip pitch when set.
 *   lds.audio.Master/SFX/Music   0..1.5 volume, applied through ULDSSound::SetBusVolume.
 */
struct LATTERDAYSAINTS_API FLDSMenuSettings
{
	/** Read the saved values into the cvars. Idempotent: only the first call reads. */
	static void Load();
	/** Write the cvars to GameUserSettings.ini. */
	static void Save();
	/** Push the volumes to the sound mix of World's world. Call after every level change. */
	static void ApplyAudio(const UObject* World);

	static float GetFov();
	static float GetSensitivity();
	static bool GetInvertY();
	static float GetVolume(ELDSAudioBus Bus);

	static void SetFov(float Degrees);
	static void SetSensitivity(float Value);
	static void SetInvertY(bool bInvert);
	static void SetVolume(const UObject* World, ELDSAudioBus Bus, float Volume);

	// Graphics (thin wrappers over UGameUserSettings, so the widget stays free of engine detail).
	static const TArray<FText>& PresetNames();
	/** 0..3, or -1 for a custom mix. */
	static int32 GetPreset();
	static void SetPreset(int32 Level);
	static const TArray<FIntPoint>& Resolutions();
	static int32 GetResolutionIndex();
	static void SetResolutionIndex(int32 Index);
	static int32 GetWindowMode();      // 0 windowed, 1 borderless, 2 fullscreen
	static void SetWindowMode(int32 Mode);
	static float GetScreenPercent();   // 50..100
	static void SetScreenPercent(float Percent);
	/** UGameUserSettings::ApplySettings + SaveSettings (no resolution change inside the editor). */
	static void ApplyGraphics();
};
