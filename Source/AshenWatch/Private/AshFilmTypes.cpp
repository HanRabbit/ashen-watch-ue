#include "AshFilmTypes.h"

#include "Kismet/BlueprintFunctionLibrary.h"

#include <algorithm>

namespace
{
constexpr float SourceBloomThreshold = 1.10f;
constexpr float SourceBloomRadius = 0.30f;

float SrgbToLinear(const float Value)
{
	return Value <= 0.04045f
		? Value / 12.92f
		: FMath::Pow((Value + 0.055f) / 1.055f, 2.4f);
}

float LinearToSrgb(const float Value)
{
	const float Clamped = FMath::Clamp(Value, 0.0f, 1.0f);
	return Clamped <= 0.0031308f
		? Clamped * 12.92f
		: 1.055f * FMath::Pow(Clamped, 1.0f / 2.4f) - 0.055f;
}

FLinearColor BlendDisplayTint(const FLinearColor& A, const FLinearColor& B, const float Alpha)
{
	const float T = FMath::Clamp(Alpha, 0.0f, 1.0f);
	const auto MixChannel = [T](const float From, const float To)
	{
		return LinearToSrgb(FMath::Lerp(SrgbToLinear(From), SrgbToLinear(To), T));
	};
	return FLinearColor(
		MixChannel(A.R, B.R),
		MixChannel(A.G, B.G),
		MixChannel(A.B, B.B),
		1.0f);
}

const FAshFilmPreset MorningPreset = []()
{
	FAshFilmPreset P;
	P.Grade.Saturation = 0.92f;
	P.Grade.Contrast = 1.06f;
	P.Grade.ShadowTint = FLinearColor(20.0f / 255.0f, 32.0f / 255.0f, 44.0f / 255.0f, 1.0f);
	P.Grade.HighlightTint = FLinearColor(255.0f / 255.0f, 232.0f / 255.0f, 200.0f / 255.0f, 1.0f);
	P.BloomIntensity = 0.12f;
	P.VignetteIntensity = 0.50f;
	P.GrainIntensity = 0.020f;
	P.Highlight = AshFilm::HighlightFromNightAmount(0.0f);
	return P;
}();

const FAshFilmPreset DayPreset = []()
{
	FAshFilmPreset P;
	P.Grade.Saturation = 0.83f;
	P.Grade.Contrast = 1.09f;
	P.Grade.ShadowTint = FLinearColor(42.0f / 255.0f, 54.0f / 255.0f, 64.0f / 255.0f, 1.0f);
	P.Grade.HighlightTint = FLinearColor(255.0f / 255.0f, 240.0f / 255.0f, 216.0f / 255.0f, 1.0f);
	P.BloomIntensity = 0.10f;
	P.VignetteIntensity = 0.46f;
	P.GrainIntensity = 0.014f;
	P.Highlight = AshFilm::HighlightFromNightAmount(0.0f);
	return P;
}();

const FAshFilmPreset DuskPreset = []()
{
	FAshFilmPreset P;
	P.Grade.Saturation = 0.90f;
	P.Grade.Contrast = 1.08f;
	P.Grade.ShadowTint = FLinearColor(24.0f / 255.0f, 32.0f / 255.0f, 48.0f / 255.0f, 1.0f);
	P.Grade.HighlightTint = FLinearColor(255.0f / 255.0f, 176.0f / 255.0f, 112.0f / 255.0f, 1.0f);
	P.BloomIntensity = 0.25f;
	P.VignetteIntensity = 0.62f;
	P.GrainIntensity = 0.022f;
	P.Highlight = AshFilm::HighlightFromNightAmount(0.18f);
	return P;
}();

const FAshFilmPreset NightPreset = []()
{
	FAshFilmPreset P;
	P.Grade.Saturation = 0.89f;
	P.Grade.Contrast = 1.05f;
	P.Grade.ShadowTint = FLinearColor(36.0f / 255.0f, 54.0f / 255.0f, 76.0f / 255.0f, 1.0f);
	P.Grade.HighlightTint = FLinearColor(255.0f / 255.0f, 178.0f / 255.0f, 94.0f / 255.0f, 1.0f);
	P.BloomIntensity = 0.19f;
	P.VignetteIntensity = 0.55f;
	P.GrainIntensity = 0.019f;
	P.Highlight = AshFilm::HighlightFromNightAmount(1.0f);
	return P;
}();

const FAshFilmQualityProfile CinematicQuality = []()
{
	FAshFilmQualityProfile Q;
	Q.Tier = EAshFilmQualityTier::Cinematic;
	Q.bPostProcessChain = true;
	Q.bScreenSpaceReflections = true;
	Q.SsrResolutionScale = 0.5f;
	Q.SsrGlossySteps = 44;
	Q.SsrRoughSteps = 24;
	Q.SsrMaxStride = 12;
	Q.SsrRefineSteps = 6;
	Q.SsrMaxDistanceMetres = 8.0f;
	Q.SsrThicknessMetres = 0.08f;
	Q.SsrOpacityDay = 0.12f;
	Q.SsrOpacityNight = 0.32f;
	Q.bSsrFresnel = true;
	Q.bSsrDistanceAttenuation = true;
	Q.bSsrBlur = true;
	Q.GtaoMainSamples = 16;
	Q.GtaoDenoiseSamples = 8;
	Q.GtaoBlendIntensity = 0.82f;
	Q.GtaoRadiusMetres = 0.36f;
	Q.GtaoScale = 1.25f;
	Q.VolumeRaySteps = 32;
	Q.VolumeResolutionDivisor = 2;
	Q.bVolumeMomentShadowTaps = true;
	Q.KeyShadowMapResolution = 2048;
	Q.bKeyShadowMoments = true;
	Q.BloomResolutionScale = 1.0f;
	Q.BloomMipLevels = 5;
	Q.DisplayPixelRatioLimit = 0.0f;
	Q.SettledShadowRefreshHz = 0;
	return Q;
}();

const FAshFilmQualityProfile HighQuality = []()
{
	FAshFilmQualityProfile Q;
	Q.Tier = EAshFilmQualityTier::High;
	Q.bPostProcessChain = true;
	Q.bScreenSpaceReflections = false;
	Q.SsrResolutionScale = 0.0f;
	Q.SsrGlossySteps = 0;
	Q.SsrRoughSteps = 0;
	Q.SsrMaxStride = 0;
	Q.SsrRefineSteps = 0;
	Q.SsrMaxDistanceMetres = 0.0f;
	Q.SsrThicknessMetres = 0.0f;
	Q.SsrOpacityDay = 0.0f;
	Q.SsrOpacityNight = 0.0f;
	Q.bSsrFresnel = false;
	Q.bSsrDistanceAttenuation = false;
	Q.bSsrBlur = false;
	Q.GtaoMainSamples = 12;
	Q.GtaoDenoiseSamples = 6;
	Q.GtaoBlendIntensity = 0.82f;
	Q.GtaoRadiusMetres = 0.36f;
	Q.GtaoScale = 1.25f;
	Q.VolumeRaySteps = 18;
	Q.VolumeResolutionDivisor = 3;
	Q.bVolumeMomentShadowTaps = false;
	Q.KeyShadowMapResolution = 2048;
	Q.bKeyShadowMoments = false;
	Q.BloomResolutionScale = 0.64f;
	Q.BloomMipLevels = 5;
	Q.DisplayPixelRatioLimit = 1.5f;
	Q.SettledShadowRefreshHz = 0;
	return Q;
}();

const FAshFilmQualityProfile LowQuality = []()
{
	FAshFilmQualityProfile Q;
	Q.Tier = EAshFilmQualityTier::Low;
	Q.bPostProcessChain = false;
	Q.KeyShadowMapResolution = 1024;
	Q.bKeyShadowMoments = false;
	Q.DisplayLongEdgeLimit = 960;
	Q.DisplayShortEdgeLimit = 540;
	Q.DisplayPixelRatioLimit = 1.0f;
	Q.SettledShadowRefreshHz = 5;
	return Q;
}();
}

namespace AshFilm
{
const FAshFilmPreset& GetPhasePreset(const EAshAtmospherePhase Phase)
{
	switch (Phase)
	{
	case EAshAtmospherePhase::Morning:
	case EAshAtmospherePhase::Ended:
		return MorningPreset;
	case EAshAtmospherePhase::Day:
		return DayPreset;
	case EAshAtmospherePhase::Dusk:
		return DuskPreset;
	case EAshAtmospherePhase::Night:
	case EAshAtmospherePhase::Failed:
		return NightPreset;
	case EAshAtmospherePhase::Dawn:
	default:
		return NightPreset;
	}
}

FAshFilmPreset BlendPresets(const FAshFilmPreset& A, const FAshFilmPreset& B, const float Alpha)
{
	const float T = FMath::Clamp(Alpha, 0.0f, 1.0f);
	FAshFilmPreset R;
	R.Grade.Saturation = FMath::Lerp(A.Grade.Saturation, B.Grade.Saturation, T);
	R.Grade.Contrast = FMath::Lerp(A.Grade.Contrast, B.Grade.Contrast, T);
	R.Grade.ShadowTint = BlendDisplayTint(A.Grade.ShadowTint, B.Grade.ShadowTint, T);
	R.Grade.HighlightTint = BlendDisplayTint(A.Grade.HighlightTint, B.Grade.HighlightTint, T);
	R.BloomIntensity = FMath::Lerp(A.BloomIntensity, B.BloomIntensity, T);
	R.BloomThreshold = FMath::Lerp(A.BloomThreshold, B.BloomThreshold, T);
	R.BloomRadius = FMath::Lerp(A.BloomRadius, B.BloomRadius, T);
	R.BloomMipLevels = FMath::RoundToInt(FMath::Lerp(static_cast<float>(A.BloomMipLevels), static_cast<float>(B.BloomMipLevels), T));
	R.BloomWarmMaskStart = FMath::Lerp(A.BloomWarmMaskStart, B.BloomWarmMaskStart, T);
	R.BloomWarmMaskEnd = FMath::Lerp(A.BloomWarmMaskEnd, B.BloomWarmMaskEnd, T);
	R.VignetteIntensity = FMath::Lerp(A.VignetteIntensity, B.VignetteIntensity, T);
	R.GrainIntensity = FMath::Lerp(A.GrainIntensity, B.GrainIntensity, T);
	R.Highlight.Threshold = FMath::Lerp(A.Highlight.Threshold, B.Highlight.Threshold, T);
	R.Highlight.KneeCool = FMath::Lerp(A.Highlight.KneeCool, B.Highlight.KneeCool, T);
	R.Highlight.KneeWarm = FMath::Lerp(A.Highlight.KneeWarm, B.Highlight.KneeWarm, T);
	return R;
}

FAshFilmPreset EvaluatePhasePreset(const EAshAtmospherePhase Phase, const float PhaseClock, const float DawnAge)
{
	switch (Phase)
	{
	case EAshAtmospherePhase::Dawn:
	case EAshAtmospherePhase::Ended:
		return BlendPresets(NightPreset, MorningPreset, AshAtmosphere::SmoothStep01(DawnAge / 5.0f));
	case EAshAtmospherePhase::Morning:
		return MorningPreset;
	case EAshAtmospherePhase::Day:
	{
		constexpr float DayEnd = 270.0f;
		if (PhaseClock <= DayEnd)
		{
			return BlendPresets(MorningPreset, DayPreset, AshAtmosphere::SmoothStep01(PhaseClock / 60.0f));
		}
		return BlendPresets(DayPreset, DuskPreset, AshAtmosphere::SmoothStep01((PhaseClock - DayEnd) / 90.0f));
	}
	case EAshAtmospherePhase::Dusk:
		return BlendPresets(DuskPreset, NightPreset, AshAtmosphere::SmoothStep01(PhaseClock / 90.0f));
	case EAshAtmospherePhase::Night:
	case EAshAtmospherePhase::Failed:
	default:
		return NightPreset;
	}
}

FAshFilmGradeParams GradeFromSkyKey(const FAshAtmosphereSkyKey& Key)
{
	FAshFilmGradeParams Grade;
	Grade.Saturation = Key.Saturation;
	Grade.Contrast = Key.Contrast;
	Grade.ShadowTint = FLinearColor(Key.ShadowTint.R, Key.ShadowTint.G, Key.ShadowTint.B, 1.0f);
	Grade.HighlightTint = FLinearColor(Key.HighlightTint.R, Key.HighlightTint.G, Key.HighlightTint.B, 1.0f);
	return Grade;
}

FAshFilmHighlightParams HighlightFromNightAmount(const float NightAmount)
{
	const float N = FMath::Clamp(NightAmount, 0.0f, 1.0f);
	FAshFilmHighlightParams H;
	H.Threshold = FMath::Lerp(3.0f, 0.92f, N);
	H.KneeCool = FMath::Lerp(0.82f, 3.7f, N);
	H.KneeWarm = FMath::Lerp(0.45f, 0.82f, N);
	return H;
}

const FAshFilmQualityProfile& GetQualityProfile(const EAshFilmQualityTier Tier)
{
	switch (Tier)
	{
	case EAshFilmQualityTier::High:
		return HighQuality;
	case EAshFilmQualityTier::Low:
		return LowQuality;
	case EAshFilmQualityTier::Cinematic:
	default:
		return CinematicQuality;
	}
}

FLinearColor EvaluateLUT(const FAshFilmGradeParams& Params, const FLinearColor& Input)
{
	using F64 = double;
	const F64 R = FMath::Clamp(static_cast<F64>(Input.R), 0.0, 1.0);
	const F64 G = FMath::Clamp(static_cast<F64>(Input.G), 0.0, 1.0);
	const F64 B = FMath::Clamp(static_cast<F64>(Input.B), 0.0, 1.0);
	const F64 L = 0.299 * R + 0.587 * G + 0.114 * B;
	const F64 Contrast = static_cast<F64>(Params.Contrast);
	const F64 Saturation = static_cast<F64>(Params.Saturation);
	const F64 Mid = L + (Contrast - 1.0) * (2.0 * L - 1.0) * L * (1.0 - L) * 2.0;

	const F64 SR = FMath::Clamp(static_cast<F64>(Params.ShadowTint.R), 0.0, 1.0);
	const F64 SG = FMath::Clamp(static_cast<F64>(Params.ShadowTint.G), 0.0, 1.0);
	const F64 SB = FMath::Clamp(static_cast<F64>(Params.ShadowTint.B), 0.0, 1.0);
	const F64 HR = FMath::Clamp(static_cast<F64>(Params.HighlightTint.R), 0.0, 1.0);
	const F64 HG = FMath::Clamp(static_cast<F64>(Params.HighlightTint.G), 0.0, 1.0);
	const F64 HB = FMath::Clamp(static_cast<F64>(Params.HighlightTint.B), 0.0, 1.0);
	const F64 SGray = 0.299 * SR + 0.587 * SG + 0.114 * SB;
	const F64 HGray = 0.299 * HR + 0.587 * HG + 0.114 * HB;

	const F64 Chroma = (std::max)({R, G, B}) - (std::min)({R, G, B});
	const F64 TintWeight = 1.0 - 0.75 * (std::min)(1.0, Chroma * 3.0);
	const F64 ShadowWeight = L * (1.0 - L) * (1.0 - L) * 0.34 * TintWeight;
	const F64 HighlightWeight = L * L * (1.0 - L) * (0.12 + 0.12 * L) * TintWeight;
	const F64 SaturationWeight = Saturation + (1.0 - Saturation) * 0.38 * (std::min)(1.0, Chroma * 2.0);

	const F64 OutR = Mid + (R - L) * SaturationWeight + (SR - SGray) * ShadowWeight + (HR - HGray) * HighlightWeight;
	const F64 OutG = Mid + (G - L) * SaturationWeight + (SG - SGray) * ShadowWeight + (HG - HGray) * HighlightWeight;
	const F64 OutB = Mid + (B - L) * SaturationWeight + (SB - SGray) * ShadowWeight + (HB - HGray) * HighlightWeight;
	return FLinearColor(
		static_cast<float>(FMath::Clamp(OutR, 0.0, 1.0)),
		static_cast<float>(FMath::Clamp(OutG, 0.0, 1.0)),
		static_cast<float>(FMath::Clamp(OutB, 0.0, 1.0)),
		1.0f);
}

void GenerateLUTBGRA(const FAshFilmGradeParams& Params, TArray<uint8>& OutBytes)
{
	const int32 Width = AshFilm::LutWidth;
	const int32 Height = AshFilm::LutHeight;
	OutBytes.SetNumUninitialized(Width * Height * 4);
	const double Inv = 1.0 / static_cast<double>(AshFilm::LutSize - 1);
	int32 Index = 0;
	// UE's unwrapped atlas is Y=green, X=blue-slice*16+red. The sequential
	// writer must therefore be Green -> Blue -> Red, not the source Data3DTexture
	// loop order (Blue -> Green -> Red).
	for (int32 Green = 0; Green < AshFilm::LutSize; ++Green)
	{
		for (int32 Blue = 0; Blue < AshFilm::LutSize; ++Blue)
		{
			for (int32 Red = 0; Red < AshFilm::LutSize; ++Red)
			{
				const FLinearColor C = EvaluateLUT(Params, FLinearColor(
					static_cast<float>(Red * Inv),
					static_cast<float>(Green * Inv),
					static_cast<float>(Blue * Inv),
					1.0f));
				OutBytes[Index++] = static_cast<uint8>(FMath::Clamp(FMath::FloorToInt(C.B * 255.0f + 0.5f), 0, 255));
				OutBytes[Index++] = static_cast<uint8>(FMath::Clamp(FMath::FloorToInt(C.G * 255.0f + 0.5f), 0, 255));
				OutBytes[Index++] = static_cast<uint8>(FMath::Clamp(FMath::FloorToInt(C.R * 255.0f + 0.5f), 0, 255));
				OutBytes[Index++] = 255;
			}
		}
	}
}

FString MakeLUTCacheKey(const FAshFilmGradeParams& Params)
{
	return FString::Printf(
		TEXT("%.3f|%.3f|%.3f,%.3f,%.3f|%.3f,%.3f,%.3f"),
		Params.Saturation,
		Params.Contrast,
		Params.ShadowTint.R, Params.ShadowTint.G, Params.ShadowTint.B,
		Params.HighlightTint.R, Params.HighlightTint.G, Params.HighlightTint.B);
}
}

FAshFilmPreset UAshFilmFunctionLibrary::GetAshFilmPhasePreset(const EAshAtmospherePhase Phase)
{
	return AshFilm::GetPhasePreset(Phase);
}

FAshFilmPreset UAshFilmFunctionLibrary::EvaluateAshFilmPreset(
	const EAshAtmospherePhase Phase,
	const float PhaseClock,
	const float DawnAge)
{
	return AshFilm::EvaluatePhasePreset(Phase, PhaseClock, DawnAge);
}

FAshFilmFrame UAshFilmFunctionLibrary::MakeAshFilmFrameFromSkyKey(
	const FAshAtmosphereSkyKey& SkyKey,
	const float GrainIntensity)
{
	FAshFilmFrame Frame;
	Frame.Grade = AshFilm::GradeFromSkyKey(SkyKey);
	Frame.BloomIntensity = SkyKey.BloomIntensity;
	Frame.BloomThreshold = SourceBloomThreshold;
	Frame.BloomRadius = SourceBloomRadius;
	Frame.VignetteIntensity = SkyKey.VignetteIntensity;
	Frame.GrainIntensity = FMath::Max(0.0f, GrainIntensity);
	Frame.Highlight = AshFilm::HighlightFromNightAmount(SkyKey.StarIntensity);
	Frame.NightAmount = FMath::Clamp(SkyKey.StarIntensity, 0.0f, 1.0f);
	return Frame;
}

FAshFilmQualityProfile UAshFilmFunctionLibrary::GetAshFilmQualityProfile(const EAshFilmQualityTier Tier)
{
	return AshFilm::GetQualityProfile(Tier);
}
