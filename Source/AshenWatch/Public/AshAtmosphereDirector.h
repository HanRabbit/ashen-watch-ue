#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AshAtmosphereTypes.h"
#include "AshAtmosphereVfxComponent.h"
#include "AshAtmosphereDirector.generated.h"

class UAshAtmosphereAudioComponent;
class UAshAshFallComponent;
class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class ULocalFogVolumeComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UPostProcessComponent;
class USceneComponent;
class UTextureCube;
class USkyAtmosphereComponent;
class USkyLightComponent;
class UStaticMeshComponent;
class AAshCinematicLightingRig;

namespace Ashen
{
struct FDayEvent;
struct FDayState;
struct FGhostEvent;
struct FWalker;
}

/**
 * One drop-in, package-safe atmosphere rig for ThreePlayable.
 *
 * It auto-binds the existing Three_Sun / Three_Atmosphere / Three_SkyLight actors,
 * but also owns hidden fallback components. It never saves or mutates the map.
 * The world subsystem spawns it at runtime on ThreePlayable, so the current map
 * package does not need editing.
 *
 * Authoritative time comes from AAshPlayPawn::DayState() when auto-follow is on.
 * Integrators may instead call SetManualPhase() or drive SetManualPhase per frame.
 * Day/night sky, fog dissipation, post grading, star field, fire-light flicker
 * and the visible fire/smoke/steam/halo/repel VFX remain presentation-only.
 */
UCLASS(BlueprintType, Blueprintable)
class ASHENWATCH_API AAshAtmosphereDirector : public AActor
{
	GENERATED_BODY()

public:
	AAshAtmosphereDirector();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere")
	bool bAutoFollowAshDayPawn = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere")
	bool bAutoBindScene = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere")
	bool bAutoBindFireLights = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere")
	bool bAllowOwnedLightingFallbacks = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere")
	bool bEnableRuntimeFog = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere")
	bool bEnablePostProcess = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere")
	bool bEnableStarDome = true;

	/** Runtime-only practical/volume/reflection layer. It never edits the map. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere|Cinematic")
	bool bEnableCinematicLightingRig = true;

	/** Additional dusk-only sky-diffuse gain at High, in EV. Does not touch the sun or exposure. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere|Dusk Fill", meta = (ClampMin = "0.0", ClampMax = "1.5"))
	float DuskSkyFillEV = 0.85f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere|Dusk Fill")
	bool bEnableDuskSkyFill = true;

	/** Global multiplier applied to every registered fire/held-lantern light. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere|Fire", meta = (ClampMin = "0.0", ClampMax = "3.0"))
	float FireBoost = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere|Fire", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FireFlickerStrength = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere")
	float SceneRefreshInterval = 0.75f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ash Atmosphere|Manual")
	EAshAtmospherePhase ManualPhase = EAshAtmospherePhase::Morning;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ash Atmosphere|Manual")
	float ManualPhaseClock = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ash Atmosphere|Manual")
	float ManualDawnAge = 0.0f;

	/** Disables auto-follow so the manual phase/clock takes over. */
	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere")
	void SetManualPhase(EAshAtmospherePhase NewPhase, float NewPhaseClock = 0.0f, float NewDawnAge = 0.0f);

	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere")
	void SetAutoFollowAshDay(bool bEnable);

	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere")
	void RefreshSceneBindings();

	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere|Fire")
	void RegisterFireLight(UPointLightComponent* Light);

	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere|Fire")
	void UnregisterFireLight(UPointLightComponent* Light);

	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere|Fire")
	void SetFireBoost(float NewFireBoost);

	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere|Audio")
	bool PlaySfx2D(FName CueId, bool bAudible = true, float VolumeScale = 1.0f);

	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere|Audio")
	bool PlaySfxAt(FName CueId, FVector Location, bool bAudible = true, float VolumeScale = 1.0f);

	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere|Audio")
	bool PlayWindChainCue(EAshWindChainCue Cue, bool bAudible = true);

	/** Ghost proximity/threat are gameplay-owned; feed 0..1 values once per frame. */
	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere|Audio")
	void SetDanger(float NewThreat, float NewGreyNear, float NewWraithNear);

	/** Required only when auto-follow is disabled; the audio component can also be driven directly. */
	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere|Audio")
	void SetAudioContext(EAshAtmosphereZone NewZone, bool bNewHearthLit);

	UFUNCTION(BlueprintPure, Category = "Ash Atmosphere")
	FAshAtmosphereSkyKey GetTargetSkyKey() const;

	UFUNCTION(BlueprintPure, Category = "Ash Atmosphere")
	FAshAtmosphereSkyKey GetCurrentSkyKey() const { return CurrentSky; }
    float GetSuspendedDustStrength() const;
	float SceneExposureBias() const;

	UFUNCTION(BlueprintPure, Category = "Ash Atmosphere|Dusk Fill")
	float GetAppliedDuskSkyFillEV() const { return AppliedDuskSkyFillEV; }

	UFUNCTION(BlueprintPure, Category = "Ash Atmosphere")
	UAshAtmosphereAudioComponent* GetAudioComponent() const { return Audio; }

	UFUNCTION(BlueprintPure, Category = "Ash Atmosphere")
	UAshAtmosphereVfxComponent* GetVfxComponent() const { return Vfx; }

	UFUNCTION(BlueprintPure, Category = "Ash Atmosphere")
	EAshAtmospherePhase GetActivePhase() const { return ActivePhase; }

	UFUNCTION(BlueprintPure, Category = "Ash Atmosphere|Cinematic")
	AAshCinematicLightingRig* GetCinematicLightingRig() const;

	/**
	 * C++ bridge used without modifying AshDay/Pawn. Call for each queued Sfx:
	 * the wind-chain trio is positioned and audibility is checked against the
	 * source's 16 m/line-of-sight rule; other cues stay non-positional.
	 * Returns true only when an audio component accepted the cue.
	 */
	bool PlayDayEvent(const Ashen::FDayEvent& Event, const Ashen::FDayState& Day, const Ashen::FWalker& Walker);

	/** C++ bridge for Ashen::FGhostEvent, whose sim coordinates are authoritative. */
	bool PlayGhostEvent(const Ashen::FGhostEvent& Event);

	/** C++ bridge for integrators that already own a DayState. */
	void ApplyDayState(const Ashen::FDayState& Day, float DeltaSeconds);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ash Atmosphere")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ash Atmosphere")
	TObjectPtr<UAshAtmosphereAudioComponent> Audio;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ash Atmosphere")
	TObjectPtr<UAshAtmosphereVfxComponent> Vfx;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ash Atmosphere")
	TObjectPtr<UExponentialHeightFogComponent> HeightFog;

	/** Sky-driven suspended dust strength, shared by the existing lit apertures. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ash Atmosphere")
	TObjectPtr<UAshAshFallComponent> AshFall;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ash Atmosphere")
	TObjectPtr<UPostProcessComponent> PostProcess;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ash Atmosphere")
	TObjectPtr<UStaticMeshComponent> StarDome;

	/** Hidden unless no authored sky actor exists in the level. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ash Atmosphere")
	TObjectPtr<USkyAtmosphereComponent> OwnedSkyAtmosphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ash Atmosphere")
	TObjectPtr<UDirectionalLightComponent> OwnedSkyKeyLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ash Atmosphere")
	TObjectPtr<USkyLightComponent> OwnedSkyLight;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> StarDomeMaterial;

private:
	UPROPERTY(Transient)
	TObjectPtr<AAshCinematicLightingRig> CinematicLightingRig;

	UPROPERTY() TObjectPtr<UTextureCube> DayEnvironment;
	UPROPERTY(Transient) TArray<TObjectPtr<ULocalFogVolumeComponent>> ValeMist;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CloudPassage;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> ArcadeVolumes;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> ArcadeMedia;
	float LastArcadeStrength = -1.f;
	TWeakObjectPtr<UDirectionalLightComponent> CloudReceiver;
	float PreviousCloudFade = 0.f, PreviousDisabledBrightness = 0.f;
	int32 LastWeatherState = INDEX_NONE;
	void MountWeatherPassage();
	void UpdateWeatherPassage();
	void ReleaseCloudReceiver();
	float MeterFloor = .18f;
	float ExteriorViewWeight = 0.f;
	float AppliedDuskSkyFillEV = 0.0f;
	struct FFireBinding
	{
		TWeakObjectPtr<UPointLightComponent> Light;
		float BaseIntensity = 0.0f;
		float BaseRadius = 0.0f;
		FLinearColor BaseColor = FLinearColor::White;
		int32 Seed = 0;
		bool bGameplayLantern = false;
	};

	TWeakObjectPtr<UDirectionalLightComponent> BoundSkyKeyLight;
	TWeakObjectPtr<USkyAtmosphereComponent> BoundSkyAtmosphere;
	TWeakObjectPtr<USkyLightComponent> BoundSkyLight;
	TArray<FFireBinding> FireLights;

	EAshAtmospherePhase ActivePhase = EAshAtmospherePhase::Morning;
	float ActiveClock = 0.0f;
	float DawnAge = 0.0f;
	double Elapsed = 0.0;
	double NextSceneRefresh = 0.0;
	FAshAtmosphereSkyKey CurrentSky;
	bool bHasAppliedSky = false;

	float Threat = 0.0f;
	TWeakObjectPtr<UDirectionalLightComponent> DetailedKey;
	float GreyNear = 0.0f;
	float WraithNear = 0.0f;
	float SmoothedFireBoost = 1.0f;
	float LanternOutputScale = 1.0f;
    float LensPracticalAir = 0.f;
	bool bAudioHearthLit = true;
	EAshAtmosphereZone AudioZone = EAshAtmosphereZone::None;

	void BindAuthoredScene();
	void ActivateBindings();
	void EnsureCinematicLightingRig();
	void UpdateCinematicLighting(float DeltaSeconds);
	void UpdateSky(float DeltaSeconds);
	void UpdateFog(float DeltaSeconds);
	void UpdatePostProcess() const;
	void ApplyKeyDetail(UDirectionalLightComponent* Key);
	bool IsLensDetailed() const;
	float AdaptedShelter() const;
	void UpdateStarDome();
	void UpdateAshFall();
	void UpdateDampness();
	float LastDampness = -1.f;
	void UpdateFireLights(float DeltaSeconds);
	void AutoBindFireLights();
	void SyncAudioFromPawnOrFallback(float DeltaSeconds);
	EAshAtmosphereZone ResolvePlayerZone(const Ashen::FWalker& Walker) const;
};
