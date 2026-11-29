#pragma once
#include "CoreMinimal.h"

namespace AshShadeMotion
{
// Wrist-space blocking, measured from the moving shoulder in arm lengths. In a full cast
// the hand takes three *different* routes: around the ribs, out over the elbow, back down.
// Carry never borrows weight from a partial draw that the lantern interrupted.
inline FVector WristArc(const FVector& Rest, const FVector& Coil, const FVector& Contact, const FVector& Carry,
                        const FVector& GatherBow, const FVector& StrikeBow, float Draw, float Hit, float Tail)
{
    const float Free = FMath::Max(0.f, 1.f - Draw - Hit);
    return Rest*Free + Coil*Draw + Contact*Hit + (Carry-Rest)*FMath::Min(Free,Tail)
        + GatherBow*(4.f*Draw*Free) + StrikeBow*(4.f*Draw*Hit);
}

// Solve in the actual FBX's component space; no assumption about limb lengths or bone rolls.
inline void TwoLink(const FVector& Target, const FVector& Hint, float A, float B, float Extension,
                    FVector& Upper, FVector& Lower)
{
    const FVector Line = Target.GetSafeNormal(UE_SMALL_NUMBER,FVector::DownVector);
    const float D = FMath::Clamp(float(Target.Size()), FMath::Abs(A-B)+.001f, (A+B)*Extension);
    FVector Pole = FVector::VectorPlaneProject(Hint,Line).GetSafeNormal();
    if (Pole.IsNearlyZero()) { FVector Unused; Line.FindBestAxisVectors(Pole,Unused); }
    const float Along=(A*A+D*D-B*B)/(2*D);
    const FVector Joint=Line*Along+Pole*FMath::Sqrt(FMath::Max(0.f,A*A-Along*Along));
    Upper=Joint.GetSafeNormal(); Lower=(Line*D-Joint).GetSafeNormal();
}
}
