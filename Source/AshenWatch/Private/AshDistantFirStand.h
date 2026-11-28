#pragma once

#include "CoreMinimal.h"

class UInstancedStaticMeshComponent;
class USceneComponent;
class UStaticMesh;

// Select mature trees in the first two sightlines beyond the curtain wall. On any failure
// Mask stays empty; the caller then draws every original tree in its normal forest batch.
UInstancedStaticMeshComponent* AshMountStormFirStand(AActor& Owner, USceneComponent& Parent,
    UStaticMesh* Mesh, const TArray<FTransform>& WorldTrees, TBitArray<>& Mask);
