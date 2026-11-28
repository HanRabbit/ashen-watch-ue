#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AshChapelDaylight.generated.h"

class AAshAtmosphereDirector;
class USceneComponent;
class USpotLightComponent;
class UWorld;

/**
 * Camera-independent chapel daylight transmission for ThreePlayable.
 *
 * Two authored west-wall glass openings are selected from landmarks.glb. A
 * movable shadowed spot is placed on the nave-side face of each real aperture
 * and aimed inward. This helper is a disabled-by-default comparison aid, not
 * final lighting; no light function asset, no volumetric shaft and no global
 * exposure/skylight change is introduced. The existing AAshAtmosphereDirector
 * is read-only input for sun direction, color, day/night state and phase.
 *
 * Mount explicitly from the owning caller:
 *   AAshChapelDaylight::EnsureForWorld(World);
 * The actor is spawned transient; it does not save or modify a map.
 */
UCLASS()
class ASHENWATCH_API AAshChapelDaylight : public AActor
{
	GENERATED_BODY()

public:
	AAshChapelDaylight();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Find-or-spawn one disabled transient comparison helper in ThreePlayable. */
	static AAshChapelDaylight* EnsureForWorld(UWorld* World);

	/** Opt-in only for the spot/translucent A-B. Never the final default. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chapel Daylight")
	bool bEnable = false;

	/** Unitless local-light intensities, deliberately below the fire practicals. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chapel Daylight")
	float WestGreatIntensity = 360.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chapel Daylight")
	float WestLancetIntensity = 100.0f;

private:
	void UpdateDaylight();
	AAshAtmosphereDirector* FindAtmosphere();

	UPROPERTY()
	TObjectPtr<USceneComponent> Root;

	UPROPERTY()
	TObjectPtr<USpotLightComponent> WestGreatLight;

	UPROPERTY()
	TObjectPtr<USpotLightComponent> WestLancetLight;

	TWeakObjectPtr<AAshAtmosphereDirector> Atmosphere;
	bool bLoggedFirstUpdate = false;
};
