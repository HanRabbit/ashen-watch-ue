#pragma once
#include "AshGhost.h"
#include "AshCollision.h"
namespace Ashen
{
// One release fixed step. All callers (Pawn, offline replay and tests) use this same coordinator.
enum class ERunAction : uint8
{
    Use,
    Light,
    Cancel,
    Eat
};
struct FRunInput
{
    double Forward = 0, Strafe = 0, Yaw = 0;
    bool Sprint = false, Raise = false, UseHeld = false;
    TArray<ERunAction> Actions;
    /** Optional map-scoped boxes; null keeps every existing caller unchanged. */
    const FCollisionBoxes* ExtraPlayerBoxes = nullptr;
};
ASHENSIM_API void StepRun(FDayState &, FWalker &, FGhostWorld &, const FRunInput &);
} // namespace Ashen
