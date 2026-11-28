#pragma once

#include "AshCollision.h"
#include "AshLevel.h"

namespace Ashen
{
// Metres, +Z north, independent of Unreal's handedness/centimetres.
struct FWalker
{
    double X = 0, Y = 0, Z = -5.5;
    EFloor Floor = EFloor::F1;
};
inline constexpr double FixedDt = 1.0 / 60.0;
ASHENSIM_API void StepWalk(FWalker& P, const FDoors& Doors, double Forward, double Strafe, double Yaw, bool Sprint,
    const FCollisionBoxes* ExtraPlayerBoxes = nullptr);
}
