#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "AshYardSurfaceComponent.generated.h"

/**
 * Read-only yard surface query. It mirrors the Web yardMud.ts contact survey,
 * including the fitted-stone holes and drain curb occlusions, from a generated
 * 512 x 704 CPU bit mask. No collision or terrain layer is modified.
 *
 * Footstep/audio integration:
 *   bool bMud = Yard->GetSurfaceComponent()->IsMud(WorldLocation);
 */
UCLASS(ClassGroup = (AshenWatch), meta = (BlueprintSpawnableComponent))
class ASHENWATCH_API UAshYardSurfaceComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UAshYardSurfaceComponent();

	/** Exact gameplay query in Unreal centimetres. The default height guard keeps
	 *  B1/2F and airborne feet from reporting yard mud. */
	UFUNCTION(BlueprintPure, Category = "Ash Yard|Surface")
	bool IsMud(const FVector& WorldLocation) const;

	/** Pure plan query in Web simulation metres. Exposed for automated tests and tools. */
	UFUNCTION(BlueprintPure, Category = "Ash Yard|Surface")
	static bool IsMudAtSimulation(float SimX, float SimZ);

	/** Default one-floor guard variant of the Unreal-space query. */
	UFUNCTION(BlueprintPure, Category = "Ash Yard|Surface")
	static bool IsMudAtWorld(const FVector& WorldLocation);

	/** The authored analytic coverage, before fitted-stone/contact occlusion. */
	UFUNCTION(BlueprintPure, Category = "Ash Yard|Surface")
	static float GetMudCoverageAtSimulation(float SimX, float SimZ);

	UFUNCTION(BlueprintPure, Category = "Ash Yard|Conversion")
	static FVector SimulationToWorld(float SimX, float SimZ, float SimHeightMetres = 0.0f);

	UFUNCTION(BlueprintPure, Category = "Ash Yard|Conversion")
	static FVector WorldToSimulation(const FVector& WorldLocation);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Yard|Surface")
	bool bConstrainToOneFloor = true;

	/** Expected 1F contact band in UE Z centimetres. Mud overlay itself starts at +0.1 cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Yard|Surface")
	FVector2D OneFloorHeightRangeCm = FVector2D(-15.0, 35.0);

private:
	static bool SampleContactMask(double SimX, double SimZ);
};
