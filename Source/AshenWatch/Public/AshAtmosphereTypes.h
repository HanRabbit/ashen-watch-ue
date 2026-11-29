#pragma once

#include "CoreMinimal.h"
#include "AshAtmosphereTypes.generated.h"

/** Presentation phase used by the atmosphere rig. Mirrors the full AshDay phase order. */
UENUM(BlueprintType)
enum class EAshAtmospherePhase : uint8
{
	Dawn = 0 UMETA(DisplayName = "Dawn"),
	Morning = 1 UMETA(DisplayName = "Morning"),
	Day = 2 UMETA(DisplayName = "Day"),
	Dusk = 3 UMETA(DisplayName = "Dusk"),
	Night = 4 UMETA(DisplayName = "Night"),
	Failed = 5 UMETA(DisplayName = "Failed"),
	Ended = 6 UMETA(DisplayName = "Ended"),
};

UENUM(BlueprintType)
enum class EAshAtmosphereZone : uint8
{
	None = 0,
	Gatehouse = 1,
	Courtyard = 2,
	Chapel = 3,
	Cellar = 4,
};

/** The three positional wind-chain transients authored against the north-arch site. */
UENUM(BlueprintType)
enum class EAshWindChainCue : uint8
{
	Rattle = 0,
	Gust = 1,
	Hook = 2,
};

/**
 * One authored sky/light key. Directions and distances use UE world space
 * (X east, Y south, Z up; centimetres). Values are adapted from the
 * source Three.js skyLightingRig and view rigs.
 */
USTRUCT(BlueprintType)
struct ASHENWATCH_API FAshAtmosphereSkyKey
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky") FLinearColor ZenithColor = FLinearColor(0.66f, 0.71f, 0.76f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky") FLinearColor HorizonColor = FLinearColor(0.84f, 0.86f, 0.89f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky") FLinearColor GroundColor = FLinearColor(0.29f, 0.27f, 0.25f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky") FLinearColor CloudLitColor = FLinearColor(0.78f, 0.82f, 0.86f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky") FLinearColor CloudDarkColor = FLinearColor(0.42f, 0.46f, 0.51f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky") FLinearColor SunColor = FLinearColor(1.0f, 0.89f, 0.76f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky") FLinearColor FogColor = FLinearColor(0.58f, 0.61f, 0.64f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky") FLinearColor MistColor = FLinearColor(0.42f, 0.47f, 0.51f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky") FLinearColor HazeColor = FLinearColor(0.58f, 0.62f, 0.65f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky") FLinearColor HemisphereSkyColor = FLinearColor(0.80f, 0.84f, 0.86f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky") FLinearColor HemisphereGroundColor = FLinearColor(0.45f, 0.43f, 0.39f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky") FLinearColor ShadowTint = FLinearColor(0.08f, 0.13f, 0.18f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky") FLinearColor HighlightTint = FLinearColor(1.0f, 0.91f, 0.78f);

	/** Direction from the scene toward the visible sun/moon, in UE world space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Celestial") FVector SunDirection = FVector(-0.75f, -0.35f, 0.50f);
	/** Stylized directional-light intensity, matching the existing Three_Sun scale rather than physical lux. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Celestial") float SunIntensity = 8.8f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Celestial") float SkyLightIntensity = 1.65f;
	/** Web angular disc radius (rad), energy and aureole. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Celestial") FVector Disc = FVector(0,0,.20);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Celestial") float KeyPresence = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Celestial") float LightSourceAngle = 0.53f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Celestial") float VolumetricScattering = 1.0f;

	/** Fog and height mist are in UE centimetres / inverse centimetres. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog") float FogDensity = 0.024f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog") float FogHeightFalloff = 0.18f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog") float FogMaxOpacity = 0.88f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog") float FogStartDistance = 600.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog") float FogEndDistance = 16000.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog") float GroundMist = 0.028f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog") float FreeHaze = 0.0094f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog") float AirForwardScatter = 0.24f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere") float RayleighScale = 0.0331f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere") float MieScale = 0.0040f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere") float MieAnisotropy = 0.80f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere") float AerialPerspectiveScale = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere") float SkyLuminanceScale = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Night") float StarIntensity = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Night") float CloudCover = 0.75f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Night") float CloudRim = 0.22f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera") float ExposureBias = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera") float BloomIntensity = 0.12f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera") float VignetteIntensity = 0.50f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera") float Saturation = 0.92f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera") float Contrast = 1.06f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera") float WindowEmissive = 0.90f;

	/**
	 * UE look layer, applied only where the director converts the key into engine
	 * lights. The source fields above stay normalized for every other consumer
	 * (window spots, portals, distant air), so these never feed back into them.
	 * KeyGain/FillGain set the sun:sky ratio that shapes form; the Web values were
	 * fill-dominated (about 1:6 on open paving), which flattened every exterior.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float KeyGain = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float FillGain = 1.0f;
	/** Second, ground-hugging fog layer (UE height-fog UI units). Uses MistColor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float MistHeightFalloff = 1.6f;
	/** Henyey-Greenstein g of the volumetric air: how strongly it lights up toward the key. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float ShaftForward = 0.30f;
	/** Screen-space key-light shaft bloom, 0 disables. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float ShaftBloom = 0.0f;
	/** Airborne ash per cubic metre around the eye (0 = none). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float AshFall = 0.0f;
	/** Ground dampness 0..1: dew after the night darkens and glosses the low stone and earth. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look") float Damp = 0.0f;
};

/** Small deterministic output of the authored torch/hearth flicker. */
USTRUCT(BlueprintType)
struct ASHENWATCH_API FAshAtmosphereFireSample
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Fire") float IntensityScale = 1.0f;
	UPROPERTY(BlueprintReadOnly, Category = "Fire") float RadiusScale = 1.0f;
	UPROPERTY(BlueprintReadOnly, Category = "Fire") FLinearColor Color = FLinearColor(1.0f, 0.54f, 0.24f);
	/** UE centimetres; deliberately sub-centimetre-to-centimetre only. */
	UPROPERTY(BlueprintReadOnly, Category = "Fire") FVector LocationOffset = FVector::ZeroVector;
};

namespace AshAtmosphere
{
	ASHENWATCH_API float SmoothStep01(float X);
	/** Eye-space metering in room coordinates, linear luminance (not EV). */
	ASHENWATCH_API float ShelterMeterTarget(const FVector& EyeCm, float Night);
	ASHENWATCH_API float GatehouseExteriorView(const FVector& Eye, const FVector& Forward, float OpenLeaf);
	ASHENWATCH_API float ApproachMeter(float Current, float Target, float DeltaSeconds);
	ASHENWATCH_API FAshAtmosphereSkyKey BlendSkyKeys(
		const FAshAtmosphereSkyKey& A,
		const FAshAtmosphereSkyKey& B,
		float Alpha,
		bool bCelestialHandoff = false);

	/** Source-clock evaluate. Day uses [0,360], Dusk [0,90], Dawn uses elapsed seconds [0,5]. */
	ASHENWATCH_API FAshAtmosphereSkyKey EvaluateSky(
		EAshAtmospherePhase Phase,
		double PhaseClock,
		double DawnAge = 0.0);

	ASHENWATCH_API FAshAtmosphereFireSample EvaluateFire(float Time, int32 Seed);
	ASHENWATCH_API FName WindChainCueId(EAshWindChainCue Cue);
	ASHENWATCH_API FVector WindChainSourceUe();
	ASHENWATCH_API bool ShouldEmitCue(bool bAudible, FName CueId);
}
