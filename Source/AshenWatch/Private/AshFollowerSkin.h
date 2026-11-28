#pragma once
#include "Components/SkeletalMeshComponent.h"
#include "AshFollowerSkin.generated.h"

// Draw the cropped skin from the original animated pose. The two GLBs have very different
// import/reference units, so neither the follower's reference box nor the hidden leader's
// render bounds are an acceptable frustum-culling volume for this garment.
UCLASS(Transient)
class UAshFollowerSkin final : public USkeletalMeshComponent
{
    GENERATED_BODY()
public:
    virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;
};
