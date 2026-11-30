#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AshAtmosphereTypes.h"
#include "AshAtmosphereAudioComponent.generated.h"

class UAudioComponent;
class USoundAttenuation;
class USoundBase;

/**
 * Package-safe source audio layer.
 *
 * - Real USoundWave assets are referenced from /Game/ThreePlayable/Atmosphere/Audio.
 * - Ambience is a small set of crossfaded field recordings with threat ducking.
 * - Cues are one-shots; positional cues use a runtime sphere attenuation object.
 * - Every cue can be vetoed with bAudible. The wind-chain trio uses this to keep
 *   inaudible wind motion out of the audio mixer.
 *
 * The component can be dropped on any actor, or left to AAshAtmosphereDirector.
 * With bAutoTrackAshDay it reads AAshPlayPawn::DayState()/Pose() without the Pawn
 * needing atmosphere-specific code.
 */
UCLASS(ClassGroup = (AshenWatch), meta = (BlueprintSpawnableComponent), HideCategories = (Variable, Tags, Activation, Cooking))
class ASHENWATCH_API UAshAtmosphereAudioComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAshAtmosphereAudioComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Reads zone/night/hearth from the current AAshPlayPawn when available. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere|Audio")
	bool bAutoTrackAshDay = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere|Audio", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float MasterVolume = 0.78f;
	/** Extra trim for the place beds (cellar, wind, fire, chapel); shade loops and one-shots ignore it. */
	float AmbienceVolume = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere|Audio", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ThreatDuck = 0.65f;

	/** Runtime smoothing speed for loop gains. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere|Audio", meta = (ClampMin = "0.01"))
	float GainInterpSpeed = 5.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere|Audio")
	bool bEnableAmbientLoops = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere|Audio")
	bool bEnableOneShots = true;

	/** Set per frame by the atmosphere director or an integrator. */
	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere|Audio")
	void SetAmbientState(EAshAtmosphereZone NewZone, bool bNewNight, bool bHearthLit);

	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere|Audio")
	void SetNightAmount(float NewNightAmount);

	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere|Audio")
	void SetThreat(float NewThreat);

	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere|Audio")
	void SetGhostProximity(float NewGreyNear, float NewWraithNear);

	/** Skips the mixer entirely when false; intended for the wind-chain audible event gate. */
	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere|Audio")
	bool PlaySfxAt(FName CueId, FVector Location, bool bAudible = true, float VolumeScale = 1.0f);

	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere|Audio")
	bool PlaySfx2D(FName CueId, bool bAudible = true, float VolumeScale = 1.0f);

	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere|Audio")
	bool PlayWindChain(EAshWindChainCue Cue, bool bAudible = true);

	/** Three separate walking and running takes per surface, with a quiet cloth layer. */
	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere|Audio")
	bool PlayFootstep(bool bWood, bool bSprint, bool bMud = false);

	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere|Audio")
	void SetPaused(bool bPaused);

	UFUNCTION(BlueprintPure, Category = "Ash Atmosphere|Audio")
	EAshAtmosphereZone GetZone() const { return Zone; }

	UFUNCTION(BlueprintPure, Category = "Ash Atmosphere|Audio")
	float GetCurrentThreat() const { return Threat; }

	/** Useful to verify that the authored bank was found before playing anything. */
	UFUNCTION(BlueprintPure, Category = "Ash Atmosphere|Audio")
	int32 GetLoadedCueCount() const;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ash Atmosphere|Audio")
	TMap<FName, TObjectPtr<USoundBase>> SfxCues;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ash Atmosphere|Audio")
	TMap<FName, TObjectPtr<USoundBase>> LoopCues;

private:
	UPROPERTY(Transient) TMap<FName, TObjectPtr<UAudioComponent>> LoopPlayers;
	TMap<FName, float> CurrentLoopVolumes;
	TMap<FName, float> TargetLoopVolumes;
	UPROPERTY(Transient) TObjectPtr<USoundAttenuation> SpatialAttenuation;

	EAshAtmosphereZone Zone = EAshAtmosphereZone::None;
	bool bNight = false;
	bool bHearthLit = false;
	bool bPaused = false;
	float NightAmount = 0.0f;
	float Threat = 0.0f;
	float GreyNear = 0.0f;
	float WraithNear = 0.0f;
	int32 LastFootTake[6] = {};
	uint32 ClothStep = 0;

	void EnsureLoopPlayers();
	void ApplyLoopTargets();
	void AutoSampleAshDay();
	UAudioComponent* CreateLoopPlayer(FName CueId, USoundBase* Sound);
	void CreateAttenuation();
};
