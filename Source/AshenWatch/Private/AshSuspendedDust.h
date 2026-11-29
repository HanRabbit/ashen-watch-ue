#pragma once
#include "CoreMinimal.h"
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class AActor;
// A non-emissive volume in the volumetric-fog grid, never a camera-facing quad.
namespace AshSuspendedDust
{
UStaticMeshComponent* Create(AActor* Owner, FName Name, UMaterialInstanceDynamic*& Material);
void SetDensity(UStaticMeshComponent* Volume, UMaterialInstanceDynamic* Material, float Density);
}
