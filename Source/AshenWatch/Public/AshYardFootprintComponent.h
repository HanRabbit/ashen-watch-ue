#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "AshYardFootprintComponent.generated.h"

class UAshYardSurfaceComponent;
class UDecalComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;

/**
 * Small, bounded runtime footprint pool for the ThreePlayable yard mud.
 *
 * The Web source supplies the mud contact location; persistent footprints are a
 * new UE detail. Decals are created lazily on BeginPlay, never alter collision,
 * and fade by material opacity. The pool is intentionally short so the yard does
 * not accumulate an unbounded decal carpet.
 */
UCLASS(ClassGroup = (AshenWatch), meta = (BlueprintSpawnableComponent))
class ASHENWATCH_API UAshYardFootprintComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UAshYardFootprintComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Returns true only when the location is exposed mud. Safe for the audio hook. */
	UFUNCTION(BlueprintPure, Category = "Ash Yard|Footprint")
	bool IsMud(const FVector& WorldLocation) const;

	/** Spawn one sole-facing decal. Returns false on stone/wood/B1/2F or when the pool is full. */
	UFUNCTION(BlueprintCallable, Category = "Ash Yard|Footprint")
	bool SpawnFootprint(const FVector& WorldLocation, float ForwardYawDegrees, float Strength = 1.0f, bool bLeftFoot = false);

	UFUNCTION(BlueprintCallable, Category = "Ash Yard|Footprint")
	bool SpawnFootprintFromDirection(const FVector& WorldLocation, const FVector& ForwardDirection, float Strength = 1.0f, bool bLeftFoot = false);

	/** One-call integration point: returns bMud and conditionally leaves a print. */
	UFUNCTION(BlueprintCallable, Category = "Ash Yard|Footprint")
	bool NotifyFootstep(const FVector& WorldLocation, const FVector& ForwardDirection, bool bLeftFoot, float Strength = 1.0f);

	UFUNCTION(BlueprintCallable, Category = "Ash Yard|Footprint")
	void ClearFootprints();

	UFUNCTION(BlueprintPure, Category = "Ash Yard|Footprint")
	int32 GetActiveFootprintCount() const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Yard|Footprint", meta = (ClampMin = "0", ClampMax = "96"))
	int32 PoolSize = 36;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Yard|Footprint", meta = (ClampMin = "0.1"))
	float LifetimeSeconds = 24.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Yard|Footprint", meta = (ClampMin = "0.0"))
	float FadeSeconds = 8.0f;

	/** Decal projection depth, half width, half length in centimetres. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Yard|Footprint")
	FVector DecalSizeCm = FVector(7.0, 11.5, 25.0);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Yard|Footprint")
	float FloorTraceAboveCm = 35.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Yard|Footprint")
	float FloorTraceBelowCm = 25.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Yard|Footprint")
	float SurfaceOffsetCm = 0.12f;

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UDecalComponent>> Decals;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> DecalMaterials;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> FootprintMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UAshYardSurfaceComponent> SurfaceQuery;

	TArray<float> Ages;
	TArray<float> Lifetimes;
	TArray<uint8> Active;
	int32 Cursor = 0;
	bool bPoolReady = false;

	void EnsurePool();
	void CacheSurfaceQuery();
	int32 AllocateSlot();
	void ApplyOpacity(int32 Slot, float Opacity);
};
