#include "AshFollowerSkin.h"
FBoxSphereBounds UAshFollowerSkin::CalcBounds(const FTransform& LocalToWorld) const
{
    if (const auto* Driver=LeaderPoseComponent.Get())
    {
        const auto& Pose = Driver->GetComponentSpaceTransforms();
        FBox Local(ForceInit);
        for (const FTransform& Bone : Pose)
        {
            const FVector P = Bone.GetTranslation();
            if (!P.ContainsNaN()) Local += P;
        }
        if (Local.IsValid && Local.GetSize().Z>70. && Local.GetSize().Z<250.)
        {
            // Skin extends beyond joint centres at the toes, shoulders and crown. Components
            // for the actual hood, cloak and lantern calculate their own independent bounds.
            return FBoxSphereBounds(Local.ExpandBy(FVector(12,12,9))).TransformBy(LocalToWorld);
        }
    }
    return Super::CalcBounds(LocalToWorld); // Only before the animated mesh / pose pair exists.
}
