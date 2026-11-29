#include "AshAtmosphereTypes.h"

#include "AshWindChain.h"

namespace
{
// Web hex swatches are display sRGB. Decode before interpolating or driving radiance.
FLinearColor Swatch(uint32 Rgb)
{
	return FLinearColor(FColor(uint8(Rgb >> 16), uint8(Rgb >> 8), uint8(Rgb), 255));
}
// These are Three *render-space* directions, unlike the sim coordinates used by the pawn.
FVector FromRenderDirection(double X, double Y, double Z) { return FVector(X,Z,Y).GetSafeNormal(); }

const FAshAtmosphereSkyKey MorningKey = []()
{
	FAshAtmosphereSkyKey K;
	// A break in the weather: cool indirect sky in the arcades, warm light on
	// the faces turned toward the key. This is an illuminant, not a final-frame tint.
	K.ZenithColor = Swatch(0x939fad);
	K.HorizonColor = Swatch(0xc6c8c5);
	K.GroundColor = Swatch(0x4a4640);
	K.CloudLitColor = Swatch(0xd6cebf);
	K.CloudDarkColor = Swatch(0x506174);
	K.SunColor = Swatch(0xffdfb8);
	K.FogColor = Swatch(0x939ba3);
	K.MistColor = Swatch(0x6a7882);
	K.HazeColor = Swatch(0x939da6);
	K.HemisphereSkyColor = Swatch(0xa9bac8);
	K.HemisphereGroundColor = Swatch(0x625f58);
	K.ShadowTint = Swatch(0x14202c);
	K.HighlightTint = Swatch(0xffe8c8);
	K.SunDirection = FromRenderDirection(-.75,.50,-.35);
	K.SunIntensity = 9.8f;
	K.SkyLightIntensity = 1.65f;
	K.LightSourceAngle = 0.85f;
	K.FogDensity = 0.028f;
	K.GroundMist = 0.028f;
	K.FreeHaze = 0.0094f;
	K.AirForwardScatter = 0.24f;
	K.RayleighScale = 0.031f;
	K.MieScale = 0.006f;
	K.MieAnisotropy = 0.78f;
	K.StarIntensity = 0.0f;
	K.CloudCover = 0.75f;
	K.CloudRim = 0.22f;
	K.Disc = FVector(0,0,.20);
	K.ExposureBias = 0.0f;
	K.BloomIntensity = 0.12f;
	K.VignetteIntensity = 0.50f;
	K.Saturation = 0.92f;
	K.Contrast = 1.06f;
	K.WindowEmissive = 0.90f;
	// A raking key over a cool fill: sunlit walls about 1.7 EV up, open shade only a third
	// of an EV down, so shadow detail survives while lit planes carry the form.
	K.KeyGain = 3.3f;
	K.FillGain = 0.78f;
	K.LightSourceAngle = 0.62f;
	K.GroundMist = 0.055f;
	K.MistHeightFalloff = 1.5f;
	K.ShaftForward = 0.62f;
	K.ShaftBloom = 0.07f;
	K.AshFall = 0.55f;
	K.Damp = 1.0f;
	return K;
}();

const FAshAtmosphereSkyKey DayKey = []()
{
	FAshAtmosphereSkyKey K = MorningKey;
	K.ZenithColor = Swatch(0x9cabb9);
	K.HorizonColor = Swatch(0xbec5c7);
	K.GroundColor = Swatch(0x504c46);
	K.CloudLitColor = Swatch(0xcbd0cc);
	K.CloudDarkColor = Swatch(0x576a7c);
	K.SunColor = Swatch(0xf1e8d8);
	K.FogColor = Swatch(0x818e9c);
	K.MistColor = Swatch(0x5b666f);
	K.HazeColor = Swatch(0x8996a2);
	K.HemisphereSkyColor = Swatch(0xacbdca);
	K.HemisphereGroundColor = Swatch(0x6a6761);
	K.ShadowTint = Swatch(0x2a3640);
	K.HighlightTint = Swatch(0xfff0d8);
	K.SunDirection = FromRenderDirection(-.58,.68,-.42);
	K.SunIntensity = 7.9f;
	K.SkyLightIntensity = 2.34f;
	K.LightSourceAngle = 0.98f;
	K.FogDensity = 0.0275f;
	K.GroundMist = 0.0275f;
	K.FreeHaze = 0.0092f;
	K.AirForwardScatter = 0.27f;
	K.RayleighScale = 0.0331f;
	K.MieScale = 0.004f;
	K.MieAnisotropy = 0.80f;
	K.StarIntensity = 0.0f;
	K.CloudCover = 0.85f;
	K.CloudRim = 0.15f;
	K.Disc = FVector(0,0,.25);
	K.BloomIntensity = 0.10f;
	K.VignetteIntensity = 0.46f;
	K.Saturation = 0.83f;
	K.Contrast = 1.09f;
	K.WindowEmissive = 1.0f;
	// High overcast with breaks: softer than morning, but the moving cloud shadows read.
	K.KeyGain = 2.8f;
	K.FillGain = 0.82f;
	K.GroundMist = 0.030f;
	K.MistHeightFalloff = 1.9f;
	K.ShaftForward = 0.45f;
	K.ShaftBloom = 0.04f;
	K.AshFall = 0.40f;
	K.Damp = 0.45f;
	return K;
}();

const FAshAtmosphereSkyKey DuskKey = []()
{
	FAshAtmosphereSkyKey K = DayKey;
	K.ZenithColor = Swatch(0x39445a);
	K.HorizonColor = Swatch(0x9a7260);
	K.GroundColor = Swatch(0x332c28);
	K.CloudLitColor = Swatch(0xb08a78);
	K.CloudDarkColor = Swatch(0x4a4452);
	K.SunColor = Swatch(0xe09a62);
	K.FogColor = Swatch(0x54505c);
	K.MistColor = Swatch(0x484c5a);
	K.HazeColor = Swatch(0x626a78);
	K.HemisphereSkyColor = Swatch(0x8a92a6);
	K.HemisphereGroundColor = Swatch(0x3b332d);
	K.ShadowTint = Swatch(0x182030);
	K.HighlightTint = Swatch(0xffb070);
	K.SunDirection = FromRenderDirection(.8,.2,.3);
	K.SunIntensity = 16.0f;
	K.SkyLightIntensity = 1.10f;
	K.LightSourceAngle = FMath::RadiansToDegrees(0.035f * 2.0f);
	K.FogDensity = 0.027f;
	K.GroundMist = 0.027f;
	K.FreeHaze = 0.0086f;
	K.AirForwardScatter = 0.34f;
	K.RayleighScale = 0.045f;
	K.MieScale = 0.011f;
	K.MieAnisotropy = 0.82f;
	K.StarIntensity = 0.18f;
	K.CloudCover = 0.70f;
	K.CloudRim = 0.50f;
	K.Disc = FVector(.035,2.6,.70);
	K.BloomIntensity = 0.25f;
	K.VignetteIntensity = 0.62f;
	K.Saturation = 0.90f;
	K.Contrast = 1.08f;
	K.WindowEmissive = 0.45f;
	// Low ember sun through the haze; cool shadow side. The mist starts to pool.
	K.KeyGain = 2.4f;
	K.FillGain = 0.84f;
	K.GroundMist = 0.070f;
	K.MistHeightFalloff = 1.4f;
	K.ShaftForward = 0.70f;
	K.ShaftBloom = 0.10f;
	K.AshFall = 0.85f;
	K.Damp = 0.70f;
	return K;
}();

const FAshAtmosphereSkyKey NightKey = []()
{
	FAshAtmosphereSkyKey K = DuskKey;
	K.ZenithColor = Swatch(0x111b29);
	K.HorizonColor = Swatch(0x202f44);
	K.GroundColor = Swatch(0x0a0e15);
	K.CloudLitColor = Swatch(0x657791);
	K.CloudDarkColor = Swatch(0x162133);
	K.SunColor = Swatch(0x7f9ccf);
	K.FogColor = Swatch(0x202d40);
	K.MistColor = Swatch(0x202b39);
	K.HazeColor = Swatch(0x324359);
	K.HemisphereSkyColor = Swatch(0x7d90b4);
	K.HemisphereGroundColor = Swatch(0x3c414b);
	K.ShadowTint = Swatch(0x24364c);
	K.HighlightTint = Swatch(0xffb25e);
	K.SunDirection = FromRenderDirection(.72,.42,-.35);
	K.SunIntensity = 12.0f;
	K.SkyLightIntensity = 2.45f;
	K.LightSourceAngle = FMath::RadiansToDegrees(0.017f * 2.0f);
	K.FogDensity = 0.025f;
	K.GroundMist = 0.025f;
	K.FreeHaze = 0.0078f;
	K.AirForwardScatter = 0.52f;
	K.RayleighScale = 0.012f;
	K.MieScale = 0.002f;
	K.MieAnisotropy = 0.65f;
	K.StarIntensity = 1.0f;
	K.CloudCover = 0.84f;
	K.CloudRim = 0.60f;
	K.Disc = FVector(.017,4.2,.34);
	K.ExposureBias = 0.15f;
	K.BloomIntensity = 0.19f;
	K.VignetteIntensity = 0.55f;
	K.Saturation = 0.89f;
	K.Contrast = 1.05f;
	K.WindowEmissive = 0.07f;
	// Moonlight shapes stone planes in silver; the fill keeps the shade side legible.
	K.KeyGain = 3.6f;
	K.FillGain = 0.88f;
	K.LightSourceAngle = FMath::RadiansToDegrees(0.012f * 2.0f);
	K.GroundMist = 0.060f;
	K.MistHeightFalloff = 1.3f;
	K.ShaftForward = 0.55f;
	K.ShaftBloom = 0.03f;
	K.AshFall = 1.0f;
	K.Damp = 0.90f;
	return K;
}();

FLinearColor MixColor(const FLinearColor& A, const FLinearColor& B, float T)
{
	return A + (B - A) * T;
}

FVector MixDirection(const FVector& A, const FVector& B, float T)
{
	return FMath::Lerp(A.GetSafeNormal(), B.GetSafeNormal(), T).GetSafeNormal();
}
}

namespace AshAtmosphere
{
float SmoothStep01(const float X)
{
	const float T = FMath::Clamp(X, 0.0f, 1.0f);
	return T * T * (3.0f - 2.0f * T);
}

FAshAtmosphereSkyKey BlendSkyKeys(
	const FAshAtmosphereSkyKey& A,
	const FAshAtmosphereSkyKey& B,
	const float Alpha,
	const bool bCelestialHandoff)
{
	const float T = FMath::Clamp(Alpha, 0.0f, 1.0f);
	// The live key extinguishes around the midpoint, swaps direction while dark,
	// then brings the new celestial source up. This is the source rig's handoff.
	const float KeyT = bCelestialHandoff ? SmoothStep01((T - 0.49f) / 0.02f) : T;
	const float Presence = !bCelestialHandoff
		? 1.0f
		: (T < 0.5f
			? 1.0f - SmoothStep01((T - 0.18f) / 0.31f)
			: SmoothStep01((T - 0.51f) / 0.33f));

	FAshAtmosphereSkyKey R;
	R.ZenithColor = MixColor(A.ZenithColor, B.ZenithColor, T);
	R.HorizonColor = MixColor(A.HorizonColor, B.HorizonColor, T);
	R.GroundColor = MixColor(A.GroundColor, B.GroundColor, T);
	R.CloudLitColor = MixColor(A.CloudLitColor, B.CloudLitColor, T);
	R.CloudDarkColor = MixColor(A.CloudDarkColor, B.CloudDarkColor, T);
	R.SunColor = MixColor(A.SunColor, B.SunColor, KeyT);
	R.FogColor = MixColor(A.FogColor, B.FogColor, T);
	R.MistColor = MixColor(A.MistColor, B.MistColor, T);
	R.HazeColor = MixColor(A.HazeColor, B.HazeColor, T);
	R.HemisphereSkyColor = MixColor(A.HemisphereSkyColor, B.HemisphereSkyColor, T);
	R.HemisphereGroundColor = MixColor(A.HemisphereGroundColor, B.HemisphereGroundColor, T);
	R.ShadowTint = MixColor(A.ShadowTint, B.ShadowTint, T);
	R.HighlightTint = MixColor(A.HighlightTint, B.HighlightTint, T);

	R.SunDirection = MixDirection(A.SunDirection, B.SunDirection, KeyT);
	R.SunIntensity = FMath::Lerp(A.SunIntensity, B.SunIntensity, KeyT) * Presence;
	R.LightSourceAngle = FMath::Lerp(A.LightSourceAngle, B.LightSourceAngle, KeyT) * Presence;
	R.KeyPresence = Presence;
	R.Disc = FMath::Lerp(A.Disc, B.Disc, KeyT);
	R.Disc.Y *= Presence; R.Disc.Z *= Presence;
	R.VolumetricScattering = FMath::Lerp(A.VolumetricScattering, B.VolumetricScattering, T) * Presence;
	R.SkyLightIntensity = FMath::Lerp(A.SkyLightIntensity, B.SkyLightIntensity, T);

	R.FogDensity = FMath::Lerp(A.FogDensity, B.FogDensity, T);
	R.FogHeightFalloff = FMath::Lerp(A.FogHeightFalloff, B.FogHeightFalloff, T);
	R.FogMaxOpacity = FMath::Lerp(A.FogMaxOpacity, B.FogMaxOpacity, T);
	R.FogStartDistance = FMath::Lerp(A.FogStartDistance, B.FogStartDistance, T);
	R.FogEndDistance = FMath::Lerp(A.FogEndDistance, B.FogEndDistance, T);
	R.GroundMist = FMath::Lerp(A.GroundMist, B.GroundMist, T);
	R.FreeHaze = FMath::Lerp(A.FreeHaze, B.FreeHaze, T);
	R.AirForwardScatter = FMath::Lerp(A.AirForwardScatter, B.AirForwardScatter, T);
	R.RayleighScale = FMath::Lerp(A.RayleighScale, B.RayleighScale, T);
	R.MieScale = FMath::Lerp(A.MieScale, B.MieScale, T);
	R.MieAnisotropy = FMath::Lerp(A.MieAnisotropy, B.MieAnisotropy, T);
	R.AerialPerspectiveScale = FMath::Lerp(A.AerialPerspectiveScale, B.AerialPerspectiveScale, T);
	R.SkyLuminanceScale = FMath::Lerp(A.SkyLuminanceScale, B.SkyLuminanceScale, T);
	R.StarIntensity = FMath::Lerp(A.StarIntensity, B.StarIntensity, T);
	R.CloudCover = FMath::Lerp(A.CloudCover, B.CloudCover, T);
	R.CloudRim = FMath::Lerp(A.CloudRim, B.CloudRim, T);
	R.ExposureBias = FMath::Lerp(A.ExposureBias, B.ExposureBias, T);
	R.BloomIntensity = FMath::Lerp(A.BloomIntensity, B.BloomIntensity, T);
	R.VignetteIntensity = FMath::Lerp(A.VignetteIntensity, B.VignetteIntensity, T);
	R.Saturation = FMath::Lerp(A.Saturation, B.Saturation, T);
	R.Contrast = FMath::Lerp(A.Contrast, B.Contrast, T);
	R.WindowEmissive = FMath::Lerp(A.WindowEmissive, B.WindowEmissive, T);
	R.KeyGain = FMath::Lerp(A.KeyGain, B.KeyGain, KeyT);
	R.FillGain = FMath::Lerp(A.FillGain, B.FillGain, T);
	R.MistHeightFalloff = FMath::Lerp(A.MistHeightFalloff, B.MistHeightFalloff, T);
	R.ShaftForward = FMath::Lerp(A.ShaftForward, B.ShaftForward, T);
	R.ShaftBloom = FMath::Lerp(A.ShaftBloom, B.ShaftBloom, KeyT) * Presence;
	R.AshFall = FMath::Lerp(A.AshFall, B.AshFall, T);
	R.Damp = FMath::Lerp(A.Damp, B.Damp, T);
	return R;
}

FAshAtmosphereSkyKey EvaluateSky(
	const EAshAtmospherePhase Phase,
	const double PhaseClock,
	const double DawnAge)
{
	switch (Phase)
	{
	case EAshAtmospherePhase::Dawn:
	case EAshAtmospherePhase::Ended:
		return BlendSkyKeys(NightKey, MorningKey, SmoothStep01(static_cast<float>(DawnAge / 5.0)), true);
	case EAshAtmospherePhase::Morning:
		return MorningKey;
	case EAshAtmospherePhase::Day:
	{
		const double DayEnd = 270.0;
		if (PhaseClock <= DayEnd)
		{
			return BlendSkyKeys(MorningKey, DayKey, SmoothStep01(static_cast<float>(PhaseClock / 60.0)));
		}
		return BlendSkyKeys(DayKey, DuskKey, SmoothStep01(static_cast<float>((PhaseClock - DayEnd) / 90.0)));
	}
	case EAshAtmospherePhase::Dusk:
		return BlendSkyKeys(DuskKey, NightKey, SmoothStep01(static_cast<float>(PhaseClock / 90.0)), true);
	case EAshAtmospherePhase::Night:
		return NightKey;
	case EAshAtmospherePhase::Failed:
	{
		FAshAtmosphereSkyKey K = NightKey;
		K.StarIntensity = 0.35f;
		K.SkyLightIntensity *= 0.55f;
		K.Saturation = 0.55f;
		K.Contrast = 1.15f;
		K.AshFall = 1.6f;
		return K;
	}
	default:
		return MorningKey;
	}
}

FAshAtmosphereFireSample EvaluateFire(const float Time, const int32 Seed)
{
	const float S = static_cast<float>(Seed) * 0.61803398875f;
	const float Slow = FMath::Sin(Time * 2.37f + S * 1.7f) * 0.5f + 0.5f;
	const float Fast = FMath::Sin(Time * 11.73f + S * 3.1f) * 0.5f + 0.5f;
	const float Crackle = FMath::Sin(Time * 23.17f + S * 7.3f) * 0.5f + 0.5f;
	const float Gust = SmoothStep01(FMath::Sin(Time * 0.83f + S * 5.2f) * 0.5f + 0.5f);

	FAshAtmosphereFireSample R;
	R.IntensityScale = FMath::Clamp(0.78f + Slow * 0.11f + Fast * 0.075f + Crackle * 0.045f + Gust * 0.035f, 0.72f, 1.08f);
	R.RadiusScale = FMath::Clamp(0.96f + Slow * 0.035f + Fast * 0.015f, 0.94f, 1.04f);
	R.Color = MixColor(FLinearColor(1.0f, 0.40f, 0.13f), FLinearColor(1.0f, 0.72f, 0.32f), Fast * 0.55f + Slow * 0.25f);
	R.LocationOffset = FVector(
		FMath::Sin(Time * 7.1f + S) * 0.65f,
		FMath::Cos(Time * 6.3f + S * 1.4f) * 0.46f,
		FMath::Sin(Time * 9.7f + S * 2.7f) * 0.32f);
	return R;
}

FName WindChainCueId(const EAshWindChainCue Cue)
{
	switch (Cue)
	{
	case EAshWindChainCue::Rattle: return TEXT("wind-chain-rattle");
	case EAshWindChainCue::Gust: return TEXT("wind-chain-gust");
	case EAshWindChainCue::Hook: return TEXT("wind-chain-hook");
	default: return NAME_None;
	}
}

FVector WindChainSourceUe()
{
	// Ashen sim: X east, Y up, Z north, metres. UE: X east, Y south, Z up, cm.
	return FVector(Ashen::WindStandX * 100.0, -Ashen::WindSourceZ * 100.0, 1.45 * 100.0);
}

bool ShouldEmitCue(const bool bAudible, const FName CueId)
{
	// All authored cues follow the source rule. This is especially important for
	// the wind-chain trio, whose motion can still be animated when inaudible.
	return bAudible && !CueId.IsNone();
}
}
