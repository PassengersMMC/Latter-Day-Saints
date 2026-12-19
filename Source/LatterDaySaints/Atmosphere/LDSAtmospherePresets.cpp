// The preset table. Every value here is a tuning knob; intensities are multiples of the level's own, so "Afternoon" (all defaults,
// sun direction taken from the level) is the look the map was built with.
#include "Atmosphere/LDSAtmosphereDirector.h"

static FLinearColor C(float R, float G, float B) { return FLinearColor(R, G, B, 1.f); }

void ALDSAtmosphereDirector::BuildPresets()
{
	Presets.Reset();
	FLDSAtmoState Aft;                                   // the level as built
	Aft.SunPitch = BaseSunRot.Pitch; Aft.SunYaw = BaseSunRot.Yaw;
	Aft.ExposureMinEV = BaseExposureMin;
	Presets.Add("Afternoon", Aft);

	// ---- Golden hour: the browser's default look. Low warm sun ahead of the player, long shadows, warm haze.
	{
		FLDSAtmoState S = Aft;
		S.SunPitch = -9.f; S.SunYaw = 200.f; S.SunMul = 0.8f; S.SunColor = C(1.f, 0.62f, 0.34f);
		S.SunVolScatter = 2.2f; S.LightShafts = 1.f;
		S.SkyMul = 1.4f; S.SkyTint = C(1.f, 0.82f, 0.7f); S.ExposureMinEV = -2.5f;
		S.FogDensityMul = 1.4f; S.FogColor = C(1.f, 0.78f, 0.58f);
		S.VolAlbedoMix = 1.f; S.VolAlbedo = C(1.f, 0.82f, 0.62f); S.VolScatterDist = 0.5f;
		S.Saturation = 1.08f; S.Contrast = 1.04f; S.Gain = C(1.04f, 0.98f, 0.9f);
		S.LampMul = 1.3f;
		Presets.Add("Golden", S);
	}
	// ---- Dawn: cooler, hazier, the sun just up on the other side of the valley.
	{
		FLDSAtmoState S = Aft;
		S.SunPitch = -7.f; S.SunYaw = 20.f; S.SunMul = 0.62f; S.SunColor = C(1.f, 0.72f, 0.58f);
		S.SunVolScatter = 2.f; S.LightShafts = 1.f;
		S.SkyMul = 1.5f; S.SkyTint = C(0.82f, 0.88f, 1.f); S.ExposureMinEV = -2.5f;
		S.FogDensityMul = 2.2f; S.FogColor = C(0.78f, 0.84f, 1.f);
		S.VolAlbedoMix = 1.f; S.VolAlbedo = C(0.85f, 0.9f, 1.f); S.VolScatterDist = 0.4f;
		S.Saturation = 0.95f; S.Gain = C(0.96f, 0.99f, 1.06f);
		S.LampMul = 1.8f;
		Presets.Add("Dawn", S);
	}
	// ---- Dusk: the sun gone, the moon coming up, a deep blue sky; lamps start to read.
	{
		FLDSAtmoState S = Aft;
		S.SunPitch = -1.5f; S.SunYaw = 200.f; S.SunMul = 0.05f; S.SunColor = C(1.f, 0.32f, 0.12f); S.SunDisk = 0.5f;
		S.MoonPitch = -28.f; S.MoonYaw = 35.f; S.MoonMul = 0.04f;
		S.SkyMul = 2.f; S.SkyTint = C(0.6f, 0.68f, 1.f); S.CloudDensityMul = 0.8f;
		S.FogDensityMul = 1.6f; S.FogColor = C(0.34f, 0.4f, 0.65f);
		S.VolAlbedoMix = 1.f; S.VolAlbedo = C(0.5f, 0.58f, 0.9f); S.VolScatterDist = 0.3f;
		S.Saturation = 0.95f; S.Gain = C(0.95f, 0.98f, 1.1f);
		S.ExposureMinEV = -4.f; S.Stars = 0.35f; S.LampMul = 2.5f;
		Presets.Add("Dusk", S);
	}
	// ---- Night: moon, stars, strong lamps. Still bright enough to see what is coming.
	{
		FLDSAtmoState S = Aft;
		S.SunPitch = 12.f; S.SunYaw = 200.f; S.SunMul = 0.f;
		S.MoonPitch = -48.f; S.MoonYaw = 40.f; S.MoonMul = 0.05f;
		S.SkyMul = 1.8f; S.CloudCoverAdd = -0.1f; S.CloudDensityMul = 0.7f; S.SkyTint = C(0.55f, 0.66f, 1.f);
		S.FogDensityMul = 1.3f; S.FogColor = C(0.12f, 0.16f, 0.34f);
		S.VolAlbedoMix = 1.f; S.VolAlbedo = C(0.45f, 0.55f, 0.9f); S.VolScatterDist = 0.3f; S.VolEmissive = C(0.001f, 0.0015f, 0.004f);
		S.Saturation = 0.85f; S.Gain = C(0.9f, 0.96f, 1.12f); S.Contrast = 1.05f;
		S.ExposureMinEV = -4.5f; S.Stars = 1.f; S.LampMul = 3.5f; S.Bloom = 1.3f;
		Presets.Add("Night", S);
	}
	// ---- Storm: dark heavy sky, wind, rain, lightning.
	{
		FLDSAtmoState S = Aft;
		S.SunPitch = -35.f; S.SunMul = 0.06f; S.SunColor = C(0.75f, 0.82f, 1.f); S.SunDisk = 0.f;
		S.SkyMul = 2.2f; S.SkyTint = C(0.72f, 0.78f, 0.9f); S.CloudCoverAdd = 0.8f; S.CloudDensityMul = 3.f;
		S.FogDensityMul = 2.4f; S.FogColor = C(0.32f, 0.36f, 0.42f);
		S.VolAlbedoMix = 1.f; S.VolAlbedo = C(0.65f, 0.7f, 0.78f); S.VolScatterDist = 0.1f;
		S.Saturation = 0.65f; S.Contrast = 1.08f; S.Gain = C(0.92f, 0.97f, 1.04f);
		S.ExposureMinEV = -2.5f; S.Rain = 1.f; S.Wind = 1.f; S.Storm = 1.f; S.CloudDark = 1.f; S.LampMul = 2.f; S.RainBright = 1.f;
		Presets.Add("Storm", S);
	}
	// ---- Red mist: the signature look. A dimmed blood-orange sun through red haze, red mist lying on the ground, a desaturated reddened grade.
	{
		FLDSAtmoState S = Aft;
		S.SunPitch = -17.f; S.SunYaw = 200.f; S.SunMul = 0.35f; S.SunColor = C(1.f, 0.38f, 0.2f); S.SunDisk = 0.25f;
		S.SunVolScatter = 1.6f; S.LightShafts = 1.f;
		S.SkyMul = 1.0f; S.SkyTint = C(1.f, 0.5f, 0.42f);
		S.FogDensityMul = 1.1f; S.FogColor = C(0.8f, 0.07f, 0.05f);
		S.VolAlbedoMix = 1.f; S.VolAlbedo = C(0.8f, 0.06f, 0.05f); S.VolExtinction = 1.5f; S.VolScatterDist = 0.35f; S.VolEmissive = C(0.01f, 0.f, 0.f);
		S.Fog2Density = 0.07f; S.Fog2Falloff = 0.18f; S.Fog2Height = 0.f; S.MistFollow = 1.f;
		S.Saturation = 0.72f; S.Contrast = 1.1f; S.Gain = C(1.1f, 0.8f, 0.78f); S.Tint = C(1.f, 0.82f, 0.78f); S.Vignette = 0.55f;
		S.ExposureMinEV = -2.2f; S.LampMul = 1.6f;
		Presets.Add("RedMist", S);
	}
	// ---- Red mist after dark: the night with the mist on it.
	{
		FLDSAtmoState S = Presets["Night"];
		S.MoonMul = 0.06f; S.MoonColor = C(1.f, 0.6f, 0.55f);
		S.SkyTint = C(0.8f, 0.45f, 0.5f);
		S.FogDensityMul = 1.7f; S.FogColor = C(0.45f, 0.03f, 0.03f);
		S.VolAlbedoMix = 1.f; S.VolAlbedo = C(0.8f, 0.05f, 0.04f); S.VolExtinction = 2.2f; S.VolEmissive = C(0.006f, 0.f, 0.f);
		S.Fog2Density = 0.07f; S.Fog2Falloff = 0.18f; S.MistFollow = 1.f;
		S.Saturation = 0.72f; S.Gain = C(1.12f, 0.82f, 0.85f); S.Tint = C(1.f, 0.85f, 0.85f); S.Vignette = 0.55f;
		S.Stars = 0.6f; S.LampMul = 3.f;
		Presets.Add("RedMistNight", S);
	}
}

TArray<FName> ALDSAtmosphereDirector::PresetNames()
{
	return { "Afternoon", "Golden", "Dusk", "Night", "Dawn", "Storm", "RedMist", "RedMistNight" };
}
