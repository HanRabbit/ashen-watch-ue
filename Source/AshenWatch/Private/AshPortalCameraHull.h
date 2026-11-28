#pragma once
#include "CoreMinimal.h"

class UStaticMeshComponent;

/** Camera-only doorway solids in UE cm. Built once per update; no Chaos channel or player collision changes. */
struct FAshPortalCameraHull
{
    FAshPortalCameraHull(const FVector& Pivot, double Reach, double Radius,
                         TConstArrayView<TWeakObjectPtr<UStaticMeshComponent>> Leaves);
    double ClearFraction(const FVector& From, const FVector& To) const;
    FVector Limit(const FVector& From, const FVector& To) const;
    FVector ClearStart(FVector Point) const;
    bool IsEmpty() const { return Solids.IsEmpty(); }
private:
    struct FSolid { FTransform LocalToWorld; FBox Box; };
    TArray<FSolid,TInlineAllocator<48>> Solids;
};
