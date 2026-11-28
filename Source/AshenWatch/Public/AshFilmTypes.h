#pragma once

#include "CoreMinimal.h"
#include "AshAtmosphereTypes.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "AshFilmTypes.generated.h"

/** Source quality tiers from src/render/view.ts. */
UENUM(BlueprintType)
enum class EAshFilmQualityTier : uint8
{
	Cinematic = 0 UMETA(DisplayName = "Cinematic"),
	High = 1 UMETA(DisplayName = "High"),
	Low = 2 UMETA(DisplayName = "Low"),
};

/**
 * Display-space grade inputs. For the Four-rig parity path these come from
 * FAshAtmosphereSkyKey::Saturation/Contrast/ShadowTint/HighlightTint, which are
 * the same authored values used by the Three.js LUT.
 */
USTRUCT(BlueprintType)
struct ASHENWATCH_API FAshFilmGradeParams
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film|Grade")
	float Saturation = 0.92f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film|Grade")
	float Contrast = 1.06f;

	/** Display-space sRGB intent, matching grade.ts tintS. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film|Grade")
	FLinearColor ShadowTint = FLinearColor(0.078431f, 0.125490f, 0.172549f, 1.0f);

	/** Display-space sRGB intent, matching grade.ts tintH. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film|Grade")
	FLinearColor HighlightTint = FLinearColor(1.0f, 0.909804f, 0.784314f, 1.0f);
};

/** HDR high-light rolloff inputs used by the Web light-glow pass. */
USTRUCT(BlueprintType)
struct ASHENWATCH_API FAshFilmHighlightParams
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film|Highlight")
	float Threshold = 3.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film|Highlight")
	float KneeCool = 0.82f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film|Highlight")
	float KneeWarm = 0.45f;
};

/** One source rig's film values. Bloom intensity/vignette/grain are exact RIGS data. */
USTRUCT(BlueprintType)
struct ASHENWATCH_API FAshFilmPreset
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film")
	FAshFilmGradeParams Grade;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film")
	float BloomIntensity = 0.12f;

	/** FilmBloomPass constructor threshold in pipeline.ts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film")
	float BloomThreshold = 1.10f;

	/** FilmBloomPass radius; exposed for audit, not directly mapped by UE stock bloom. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film")
	float BloomRadius = 0.30f;

	/** Source five-level UnrealBloomPass pyramid. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film")
	int32 BloomMipLevels = 5;

	/** Warm-emitter mask thresholds in the source high-pass shader (red minus blue). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film")
	float BloomWarmMaskStart = 0.10f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film")
	float BloomWarmMaskEnd = 0.43f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film")
	float VignetteIntensity = 0.50f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film")
	float GrainIntensity = 0.020f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film")
	FAshFilmHighlightParams Highlight;
};

/**
 * Exact Web quality budgets. These are metadata/audit values unless a field has
 * a safe stock UE post-process mapping in UAshFilmComponent. In particular the
 * custom wet-mask SSR and shadow-volume passes are NOT recreated by this budget.
 */
USTRUCT(BlueprintType)
struct ASHENWATCH_API FAshFilmQualityProfile
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	EAshFilmQualityTier Tier = EAshFilmQualityTier::Cinematic;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	bool bPostProcessChain = true;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	bool bScreenSpaceReflections = true;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	float SsrResolutionScale = 0.5f;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	int32 SsrGlossySteps = 44;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	int32 SsrRoughSteps = 24;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	int32 SsrMaxStride = 12;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	int32 SsrRefineSteps = 6;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	float SsrMaxDistanceMetres = 8.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	float SsrThicknessMetres = 0.08f;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	float SsrOpacityDay = 0.12f;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	float SsrOpacityNight = 0.32f;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	bool bSsrFresnel = true;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	bool bSsrDistanceAttenuation = true;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	bool bSsrBlur = true;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	int32 GtaoMainSamples = 16;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	int32 GtaoDenoiseSamples = 8;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	float GtaoBlendIntensity = 0.82f;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	float GtaoRadiusMetres = 0.36f;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	float GtaoScale = 1.25f;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	int32 VolumeRaySteps = 32;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	int32 VolumeResolutionDivisor = 2;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	bool bVolumeMomentShadowTaps = true;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	int32 KeyShadowMapResolution = 2048;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	bool bKeyShadowMoments = true;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	float BloomResolutionScale = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	int32 BloomMipLevels = 5;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	int32 DisplayLongEdgeLimit = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	int32 DisplayShortEdgeLimit = 0;

	/** 0 = native device-pixel-ratio; 1.5 = high cap; 1.0 = low cap. */
	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	float DisplayPixelRatioLimit = 0.0f;

	/** 0 = every frame; 5 = the low tier's settled directional-shadow budget. */
	UPROPERTY(BlueprintReadOnly, Category = "Ash Film|Quality")
	int32 SettledShadowRefreshHz = 0;
};

/** Runtime film state fed by the atmosphere rig or manually by an integrator. */
USTRUCT(BlueprintType)
struct ASHENWATCH_API FAshFilmFrame
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film")
	FAshFilmGradeParams Grade;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film")
	float BloomIntensity = 0.12f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film")
	float BloomThreshold = 1.10f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film")
	float BloomRadius = 0.30f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film")
	float VignetteIntensity = 0.50f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film")
	float GrainIntensity = 0.020f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film")
	FAshFilmHighlightParams Highlight;

	/** 0 = daylight, 1 = night; source uses this for the wet-SSR opacity mix. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film")
	float NightAmount = 0.0f;
};

namespace AshFilm
{
	/** UE 5.8 legacy LDR ColorGradingLUT width and height for a 16^3 atlas. */
	inline constexpr int32 LutSize = 16;
	inline constexpr int32 LutWidth = LutSize * LutSize;
	inline constexpr int32 LutHeight = LutSize;

	ASHENWATCH_API const FAshFilmPreset& GetPhasePreset(EAshAtmospherePhase Phase);
	ASHENWATCH_API FAshFilmPreset EvaluatePhasePreset(EAshAtmospherePhase Phase, float PhaseClock, float DawnAge);
	ASHENWATCH_API FAshFilmPreset BlendPresets(const FAshFilmPreset& A, const FAshFilmPreset& B, float Alpha);
	ASHENWATCH_API FAshFilmGradeParams GradeFromSkyKey(const FAshAtmosphereSkyKey& Key);
	ASHENWATCH_API FAshFilmHighlightParams HighlightFromNightAmount(float NightAmount);
	ASHENWATCH_API const FAshFilmQualityProfile& GetQualityProfile(EAshFilmQualityTier Tier);

	/** Exact display-space fillLUT() formula from grade.ts, evaluated at one input. */
	ASHENWATCH_API FLinearColor EvaluateLUT(const FAshFilmGradeParams& Params, const FLinearColor& Input);

	/**
	 * Generate UE's unwrapped 256x16 PF_B8G8R8A8-compatible atlas. Memory order is
	 * B,G,R,A with X=b*16+r and Y=g. This is the hardware format UE 5.8 samples.
	 */
	ASHENWATCH_API void GenerateLUTBGRA(const FAshFilmGradeParams& Params, TArray<uint8>& OutBytes);

	/** Stable key for caching runtime LUT refreshes. */
	ASHENWATCH_API FString MakeLUTCacheKey(const FAshFilmGradeParams& Params);
}

UCLASS()
class ASHENWATCH_API UAshFilmFunctionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category = "Ash Film")
	static FAshFilmPreset GetAshFilmPhasePreset(EAshAtmospherePhase Phase);

	UFUNCTION(BlueprintPure, Category = "Ash Film")
	static FAshFilmPreset EvaluateAshFilmPreset(EAshAtmospherePhase Phase, float PhaseClock, float DawnAge);

	UFUNCTION(BlueprintPure, Category = "Ash Film")
	static FAshFilmFrame MakeAshFilmFrameFromSkyKey(
		const FAshAtmosphereSkyKey& SkyKey,
		float GrainIntensity = 0.0f);

	UFUNCTION(BlueprintPure, Category = "Ash Film")
	static FAshFilmQualityProfile GetAshFilmQualityProfile(EAshFilmQualityTier Tier);
};
