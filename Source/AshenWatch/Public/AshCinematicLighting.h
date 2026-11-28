#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AshAtmosphereTypes.h"
#include "AshCinematicLighting.generated.h"

class AAshPlayPawn;
class UPointLightComponent;
class UPostProcessComponent;
class USceneComponent;
class USpotLightComponent;

/**
 * Quality budget for the runtime-only practical lighting layer.
 *
 * Auto deliberately caps at High. Cinematic is an explicit authoring choice and
 * still never changes project ray tracing settings or enables path tracing.
 */
UENUM(BlueprintType)
enum class EAshCinematicLightingQuality : uint8
{
	Auto = 0 UMETA(DisplayName = "Auto (cap at High)"),
	Off = 1 UMETA(DisplayName = "Off"),
	Low = 2 UMETA(DisplayName = "Low"),
	Medium = 3 UMETA(DisplayName = "Medium"),
	High = 4 UMETA(DisplayName = "High"),
	Cinematic = 5 UMETA(DisplayName = "Cinematic")
};

/**
 * Runtime-only cinematic lighting layer for ThreePlayable.
 *
 * The rig owns only spot cones, never a free-standing point-light "lamp":
 *   - a cone co-located with the authored chapel brazier, aimed through the
 *     chapel front door when that door is open,
 *   - a cone co-located with the authored wall lamp,
 *   - a cone co-located with the authored side brazier,
 *   - a cone tracking the authored held lantern.
 *
 * It does not add a full-courtyard fill light, does not save the map, and does
 * not create meshes or materials. Each beam is driven by the authored point
 * light/flame that is already present. New spot cones avoid VSM shadow casting
 * by default; the chapel brazier-to-door cone may use a distance-field shadow
 * when the project already supports it. Hardware ray-traced shadows are opt-in
 * and only applied if ray tracing is already active in the current process.
 */
UCLASS(BlueprintType, Blueprintable)
class ASHENWATCH_API AAshCinematicLightingRig : public AActor
{
	GENERATED_BODY()

public:
	AAshCinematicLightingRig();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Cinematic Lighting|Quality")
	EAshCinematicLightingQuality Quality = EAshCinematicLightingQuality::Auto;

	/** Read the Pawn's DayState so practical beams cannot remain lit after their source is extinguished. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Cinematic Lighting|Gameplay")
	bool bAutoFollowGameplay = true;

	/** Multiplier applied to all optional local practicals. Kept small to avoid courtyard-wide spill. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Cinematic Lighting|Art Direction", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float PracticalIntensityScale = 1.0f;

	/** Allows the chapel brazier-to-door beam to use distance-field shadows when supported. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Cinematic Lighting|Shadows")
	bool bAllowDistanceFieldChapelShadow = true;

	/** Avoids showing a chapel beam through a closed door. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Cinematic Lighting|Gameplay")
	bool bRequireChapelDoorOpen = true;

	/**
	 * Optional, explicit hardware ray-traced shadow opt-in. This remains inactive
	 * when r.RayTracing is disabled or the Metal device cannot use RT. It applies
	 * to at most the chapel brazier-to-door beam.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Cinematic Lighting|Shadows")
	bool bAllowOptionalHardwareRayTracedShadows = false;

	/** Applies Lumen reflection quality overrides only when Lumen reflections are already active. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Cinematic Lighting|Reflections")
	bool bAllowReflectionGrade = true;

	/** Optional on-screen capability snapshot. Useful for one-off renders; off by default. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Cinematic Lighting|Diagnostics")
	bool bShowDiagnostics = false;

	UFUNCTION(BlueprintCallable, Category = "Ash Cinematic Lighting|Quality")
	void SetQuality(EAshCinematicLightingQuality NewQuality);

	UFUNCTION(BlueprintCallable, Category = "Ash Cinematic Lighting|Shadows")
	void SetOptionalHardwareRayTracedShadows(bool bEnable);

	UFUNCTION(BlueprintCallable, Category = "Ash Cinematic Lighting|Diagnostics")
	void SetDiagnosticsEnabled(bool bEnable);

	UFUNCTION(BlueprintCallable, Category = "Ash Cinematic Lighting|Lifecycle")
	void SetRigEnabled(bool bEnable);

	UFUNCTION(BlueprintPure, Category = "Ash Cinematic Lighting|Lifecycle")
	bool IsRigEnabled() const { return bRigEnabled; }

	UFUNCTION(BlueprintPure, Category = "Ash Cinematic Lighting|Quality")
	EAshCinematicLightingQuality GetEffectiveQuality() const { return EffectiveQuality; }

	/** Returns the currently bound source/quality/capability state as a single loggable line. */
	UFUNCTION(BlueprintPure, Category = "Ash Cinematic Lighting|Diagnostics")
	FString GetCapabilityReport() const;

	UFUNCTION(BlueprintCallable, Category = "Ash Cinematic Lighting|Diagnostics")
	void LogCapabilityReport();

	/** Rebuilds the links to the Pawn's real lights; safe to call after pawn respawn. */
	UFUNCTION(BlueprintCallable, Category = "Ash Cinematic Lighting|Gameplay")
	void RefreshPracticalBindings();

	/**
	 * Called by AAshAtmosphereDirector after its sky key has been evaluated.
	 * Kept as a plain C++ bridge because the simulation structs are not UObjects.
	 */
	void SetAtmosphereState(EAshAtmospherePhase NewPhase, const FAshAtmosphereSkyKey& NewSky);

	/** Quality-dependent global height-fog modifiers consumed by the director. */
	float GetVolumetricFogScale() const;
	float GetVolumetricFogDistance() const;
	float GetVolumetricFogStartDistance() const;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ash Cinematic Lighting|Components")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ash Cinematic Lighting|Components")
	TObjectPtr<USpotLightComponent> ChapelBrazierBeam;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ash Cinematic Lighting|Components")
	TObjectPtr<USpotLightComponent> WallLampBeam;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ash Cinematic Lighting|Components")
	TObjectPtr<USpotLightComponent> SideBrazierBeam;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ash Cinematic Lighting|Components")
	TObjectPtr<USpotLightComponent> HeldLanternBeam;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ash Cinematic Lighting|Components")
	TObjectPtr<UPostProcessComponent> ReflectionGrade;

private:
	FAshAtmosphereSkyKey AtmosphereSky;
	EAshAtmospherePhase AtmospherePhase = EAshAtmospherePhase::Morning;
	EAshCinematicLightingQuality EffectiveQuality = EAshCinematicLightingQuality::Medium;

	double Elapsed = 0.0;
	double NextBindingRefresh = 0.0;
	double NextDiagnostics = 0.0;
	bool bHasAtmosphereState = false;
	bool bRigEnabled = true;
	bool bChapelShadowActive = false;
	bool bHardwareRayTracingActive = false;
	bool bLumenReflectionActive = false;
	bool bDistanceFieldChapelShadowActive = false;

	TWeakObjectPtr<AAshPlayPawn> BoundPawn;
	TWeakObjectPtr<UPointLightComponent> WallLampSource;
	TWeakObjectPtr<UPointLightComponent> ChapelBrazierSource;
	TWeakObjectPtr<UPointLightComponent> SideBrazierSource;
	TWeakObjectPtr<UPointLightComponent> HeldLanternSource;

	void RefreshCapabilities();
	void ResolveEffectiveQuality();
	void ApplyQuality();
	void UpdateLighting();
	void UpdateBeam(
		USpotLightComponent* Beam,
		UPointLightComponent* Source,
		bool bSourceVisible,
		float BudgetIntensity,
		float BudgetRadius,
		float BudgetVolumetric,
		float PracticalAmount,
		const FVector& FixedLocation,
		const FVector& FixedTarget);
	void UpdateHeldLanternBeam(float BudgetIntensity, float BudgetRadius, float BudgetVolumetric, float PracticalAmount);
	void ApplyShadowMode(bool bWantChapelShadow);
	void ApplyReflectionGrade();
	void UpdateDiagnostics();
	float GetPracticalAmount() const;
	FString QualityName(EAshCinematicLightingQuality InQuality) const;
};
