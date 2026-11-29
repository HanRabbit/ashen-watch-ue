#include "AshAshFall.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace {
TAutoConsoleVariable<float> DustScale(TEXT("ash.AshFall.Scale"),1.f,
    TEXT("Strength of the existing aperture and arcade air media. Zero retains the ordinary atmospheric fog without the extra dust."));
TAutoConsoleVariable<float> DustFallbackScale(TEXT("ash.AshFall.FallbackScale"),.78f,
    TEXT("Cheap fixed-volume dust retained at normal quality; no particles or per-frame draws are added."));
}
UAshAshFallComponent::UAshAshFallComponent()
{
    PrimaryComponentTick.bCanEverTick=false;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> AirVeil(
        TEXT("/Game/ThreePlayable/Atmosphere/Materials/M_AW_AirVeil.M_AW_AirVeil"));
    if (AirVeil.Succeeded()) FallbackMaterial = AirVeil.Object;
}
void UAshAshFallComponent::BeginPlay()
{
    Super::BeginPlay();
    UE_LOG(LogTemp,Display,TEXT("ASH_SUSPENDED_DUST static_media=0 flake_quads=0 reuse=apertures_and_arcade fallback=fixed_volumes"));
}
void UAshAshFallComponent::SetAmount(const float Amount, const bool bDetailed)
{
    const float SafeAmount = Amount > 0.f ? Amount : 0.f;
    const float QualityScale = bDetailed
        ? 1.f
        : FMath::Clamp(DustFallbackScale.GetValueOnGameThread(), .25f, 1.f);
    Strength = FMath::Clamp(SafeAmount * QualityScale * DustScale.GetValueOnGameThread(), 0.f, 1.25f);
}
