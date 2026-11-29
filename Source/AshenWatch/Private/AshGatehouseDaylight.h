#pragma once

#include "Components/ActorComponent.h"
#include "AshGatehouseDaylight.generated.h"

class URectLightComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class AAshPlayPawn;
class AAshAtmosphereDirector;

/** Local daylight transport for the merged ThreePlayable gatehouse; no camera or exposure edits. */
UCLASS()
class UAshGatehouseDaylight : public UActorComponent
{
    GENERATED_BODY()
  public:
    UAshGatehouseDaylight();
    virtual void BeginPlay() override;
    virtual void TickComponent(float Dt, ELevelTick Tick, FActorComponentTickFunction* Fn) override;

  private:
    UPROPERTY(Transient) TArray<TObjectPtr<URectLightComponent>> Portals;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> AirBounds;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> AirMaterials;
    UPROPERTY(Transient) TObjectPtr<URectLightComponent> NaveStoneReturn;
    float LastDay = -1.f, LastThreshold = -1.f, LastDust = -1.f, LastWestDensity = -1.f;
    TWeakObjectPtr<AAshPlayPawn> Pawn;
    TWeakObjectPtr<AAshAtmosphereDirector> Director;
};
