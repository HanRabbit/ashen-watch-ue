#include "AshTraversal.h"
#include <cmath>

void Ashen::StepWalk(FWalker& P, const FDoors& Doors, double Forward, double Strafe, double Yaw, bool Sprint,
    const FCollisionBoxes* ExtraPlayerBoxes)
{
    const double Mag = std::hypot(Forward, Strafe);
    if (Mag <= 0.01) return;
    const double Scale = (Sprint ? 3.1 : 1.8) * FixedDt / FMath::Max(1.0, Mag);
    const double S = std::sin(Yaw), C = std::cos(Yaw);
    // Keep the optional dressing boxes local and on the player's current
    // elevation. Other callers and all existing map boxes remain unchanged.
    Ashen::FCollisionBoxes FilteredExtraBoxes;
    if (ExtraPlayerBoxes)
    {
        FilteredExtraBoxes.reserve(ExtraPlayerBoxes->size());
        for (const Ashen::FCollisionBox& Box : *ExtraPlayerBoxes)
        {
            if (std::abs(Box.Y0 - P.Y) <= 0.30)
            {
                FilteredExtraBoxes.push_back(Box);
            }
        }
    }
    MovePlayerCircle(P.X, P.Z, P.Y, (S * Forward + C * Strafe) * Scale,
        (C * Forward - S * Strafe) * Scale, 0.35, Doors,
        FilteredExtraBoxes.empty() ? nullptr : &FilteredExtraBoxes);
    if (const auto Support = SupportY(P.X, P.Z, P.Y); Support.IsSet())
    {
        P.Y = Support.GetValue().Y;
        P.Floor = Support.GetValue().Floor;
    }
}
