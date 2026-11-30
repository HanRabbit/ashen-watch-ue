#pragma once
#include "CoreMinimal.h"
struct FMeshDescription;
namespace AshSurfaceRepair
{
// Byte-for-byte signature shared with the external planar arrangement planner.
TArray<uint8> FaceBytes(const FMeshDescription &Desc);
int32 ApplyPortalPlans(const FString &Directory);
} // namespace AshSurfaceRepair
