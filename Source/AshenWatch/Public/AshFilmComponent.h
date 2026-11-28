#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AshFilmTypes.h"
#include "AshFilmComponent.generated.h"

class AAshAtmosphereDirector;
class UCameraComponent;
class UPostProcessComponent;
class UTexture;
class UTexture2D;
struct FPostProcessSettings;

/**
 * Self-contained high-priority film layer for ThreePlayable.
 *
 * It reads the existing AAshAtmosphereDirector's current sky key and writes only
 * its own film post-process fields on one UCameraComponent or one dedicated
 * UPostProcessComponent. It never edits the director, map, sky, fog, exposure or
 * lights. The LUT is UE's built-in display-space ColorGradingLUT (after the single
 * UE tonemap), not a replacement tonemapper or a second ACES pass.
 *
 * All settings this component writes are snapshotted first and restored when the
 * target changes, the component is disabled/unregistered, or PIE ends.
 */
UCLASS(ClassGroup = (Ashen), meta = (BlueprintSpawnableComponent))
class ASHENWATCH_API UAshFilmComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAshFilmComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnUnregister() override;

	/** Bind a camera. Its PostProcessSettings and blend weight are the owned target. */
	UFUNCTION(BlueprintCallable, Category = "Ash Film|Binding")
	bool SetCameraTarget(UCameraComponent* NewTarget);

	/** Bind a dedicated post-process component. Preferred when an explicit priority is needed. */
	UFUNCTION(BlueprintCallable, Category = "Ash Film|Binding")
	bool SetPostProcessTarget(UPostProcessComponent* NewTarget);

	UFUNCTION(BlueprintCallable, Category = "Ash Film|Binding")
	void ClearTarget();

	/** Exact source-clock evaluation for manual integration outside the atmosphere director. */
	UFUNCTION(BlueprintCallable, Category = "Ash Film")
	void SetPhaseState(EAshAtmospherePhase Phase, float PhaseClock = 0.0f, float DawnAge = 0.0f);

	/** Feed a blended frame directly. Grain is an explicit input because it is not in the sky key. */
	UFUNCTION(BlueprintCallable, Category = "Ash Film")
	void SetFilmFrame(const FAshFilmFrame& Frame);

	/**
	 * Read the existing atmosphere director without owning it. Grade/bloom/vignette
	 * come from GetCurrentSkyKey(); grain uses the active phase's source preset.
	 */
	UFUNCTION(BlueprintCallable, Category = "Ash Film")
	bool SyncFromAtmosphere(AAshAtmosphereDirector* Atmosphere);

	UFUNCTION(BlueprintCallable, Category = "Ash Film")
	void SetQualityTier(EAshFilmQualityTier NewTier);

	UFUNCTION(BlueprintCallable, Category = "Ash Film")
	void SetFilmEnabled(bool bEnable);

	/** Re-snapshot owned fields and force a LUT rebuild. Call after changing config flags directly. */
	UFUNCTION(BlueprintCallable, Category = "Ash Film")
	void RefreshOwnedSettings();

	/** Use a caller-supplied ColorGradingLUT; pass nullptr to resume the generated source LUT. */
	UFUNCTION(BlueprintCallable, Category = "Ash Film")
	void SetLUTOverride(UTexture* NewLUT);

	UFUNCTION(BlueprintPure, Category = "Ash Film")
	FAshFilmFrame GetCurrentFilmFrame() const { return CurrentFrame; }

	UFUNCTION(BlueprintPure, Category = "Ash Film")
	FAshFilmQualityProfile GetCurrentQualityProfile() const;

	UFUNCTION(BlueprintPure, Category = "Ash Film")
	UTexture* GetActiveLUT() const;

	UFUNCTION(BlueprintPure, Category = "Ash Film")
	bool IsFilmEnabled() const { return bFilmEnabled; }

	UFUNCTION(BlueprintPure, Category = "Ash Film")
	UObject* GetBoundTarget() const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film|Binding")
	TObjectPtr<UCameraComponent> CameraTarget = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film|Binding")
	TObjectPtr<UPostProcessComponent> PostProcessTarget = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film|Binding")
	bool bAutoFindCameraOnOwner = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film|Binding")
	bool bAutoFollowAtmosphereDirector = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film|Binding", meta = (ClampMin = "0.0"))
	float AutoSyncHz = 30.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film|Quality")
	EAshFilmQualityTier QualityTier = EAshFilmQualityTier::Cinematic;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film|Quality")
	bool bFilmEnabled = true;

	/** Override the director's 0.9 threshold with the source FilmBloomPass 1.10 value. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film|Ownership")
	bool bApplySourceBloomThreshold = true;

	/**
	 * The director already applies the simple saturation/contrast approximations.
	 * This component's LUT contains the full source grade, so neutralize those two
	 * scalar fields while the LUT is active to avoid applying the grade twice.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film|Ownership")
	bool bNeutralizeAtmosphereSaturationAndContrast = true;

	/** Leave false on ThreePlayable: AAshAtmosphereDirector owns phase bloom intensity. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film|Ownership")
	bool bOwnBloomIntensity = false;

	/** Leave false on ThreePlayable: AAshAtmosphereDirector owns phase vignette. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film|Ownership")
	bool bOwnVignetteIntensity = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film|Ownership")
	bool bApplyFilmGrain = true;

	/** Source low tier bypasses the Web composer. Suppress director post fields at low quality. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film|Quality")
	bool bSuppressPostProcessOnLow = true;

	/**
	 * OPT-IN and explicitly approximate: stock UE SSR is not the source's wet-mask
	 * half-resolution trace. Off by default so this component never changes the
	 * map's chosen reflection/lighting path.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film|Quality")
	bool bApplyStockSsrApproximation = false;

	/** Higher than AAshAtmosphereDirector's unbound PostProcess priority (100). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film|Binding", meta = (ClampMin = "0.0"))
	float PostProcessPriority = 150.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film|Assets")
	TSoftObjectPtr<UTexture2D> FilmGrainTexture;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Film|Assets")
	TObjectPtr<UTexture> LUTOverride = nullptr;

private:
	enum class EAppliedMode : uint8
	{
		None,
		Disabled,
		LowSuppressed,
		Film,
	};

	struct FOwnedSettingsCache
	{
		bool bValid = false;
		uint32 Touched = 0;

		bool bOverride_ColorSaturation = false;
		FVector4 ColorSaturation = FVector4(1.0f, 1.0f, 1.0f, 1.0f);
		bool bOverride_ColorContrast = false;
		FVector4 ColorContrast = FVector4(1.0f, 1.0f, 1.0f, 1.0f);
		bool bOverride_ColorGradingIntensity = false;
		float ColorGradingIntensity = 0.0f;
		bool bOverride_ColorGradingLUT = false;
		bool bOverride_BloomIntensity = false;
		float BloomIntensity = 0.0f;
		bool bOverride_BloomThreshold = false;
		float BloomThreshold = 0.0f;
		bool bOverride_VignetteIntensity = false;
		float VignetteIntensity = 0.0f;
		bool bOverride_FilmGrainIntensity = false;
		float FilmGrainIntensity = 0.0f;
		bool bOverride_FilmGrainIntensityShadows = false;
		float FilmGrainIntensityShadows = 0.0f;
		bool bOverride_FilmGrainIntensityMidtones = false;
		float FilmGrainIntensityMidtones = 0.0f;
		bool bOverride_FilmGrainIntensityHighlights = false;
		float FilmGrainIntensityHighlights = 0.0f;
		bool bOverride_FilmGrainShadowsMax = false;
		float FilmGrainShadowsMax = 0.0f;
		bool bOverride_FilmGrainHighlightsMin = false;
		float FilmGrainHighlightsMin = 0.0f;
		bool bOverride_FilmGrainHighlightsMax = false;
		float FilmGrainHighlightsMax = 0.0f;
		bool bOverride_FilmGrainScale = false;
		FVector2f FilmGrainScale = FVector2f(1.0f, 1.0f);
		bool bOverride_FilmGrainTexture = false;
		bool bOverride_ReflectionMethod = false;
		uint8 ReflectionMethod = 0;
		bool bOverride_ScreenSpaceReflectionIntensity = false;
		float ScreenSpaceReflectionIntensity = 0.0f;
		bool bOverride_ScreenSpaceReflectionQuality = false;
		float ScreenSpaceReflectionQuality = 0.0f;
		bool bOverride_ScreenSpaceReflectionMaxRoughness = false;
		float ScreenSpaceReflectionMaxRoughness = 1.0f;

		float CameraBlendWeight = 1.0f;
		bool bPostProcessEnabled = true;
		float PostProcessBlendWeight = 1.0f;
		float PostProcessPriority = 0.0f;
	};

	bool ResolveBinding();
	bool ResolveAtmosphereDirector();
	FPostProcessSettings* GetBoundSettings() const;
	void SnapshotOwnedSettings();
	void RestoreOwnedSettings();
	void ApplyCurrentFrame(bool bForceLUT);
	bool EnsureRuntimeLUT();
	bool UpdateRuntimeLUT(bool bForce);
	bool EnsureGrainTexture();
	EAppliedMode GetDesiredMode() const;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> RuntimeLUT = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> LoadedGrainTexture = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTexture> SavedColorGradingLUT = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> SavedFilmGrainTexture = nullptr;

	FAshFilmFrame CurrentFrame;
	FOwnedSettingsCache Owned;
	TWeakObjectPtr<UCameraComponent> BoundCamera;
	TWeakObjectPtr<UPostProcessComponent> BoundPostProcess;
	TWeakObjectPtr<AAshAtmosphereDirector> AtmosphereDirector;
	EAppliedMode AppliedMode = EAppliedMode::None;
	FString LastLUTKey;
	double NextAutoSyncTime = 0.0;
	bool bGrainWarningIssued = false;
};
