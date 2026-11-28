#include "AshWindChain.h"
#include "AshDay.h"
#include <algorithm>
#include <cmath>
namespace Ashen
{
namespace
{
std::uint32_t Mix(std::uint32_t N)
{
    N = (N ^ (N >> 16)) * 0x7feb352du;
    N = (N ^ (N >> 15)) * 0x846ca68bu;
    return N ^ (N >> 16);
}
void Cue(FDayState &S, bool Hook = false, bool Rattle = false)
{
    const FString Id = Hook     ? TEXT("wind-chain-hook")
                       : Rattle ? TEXT("wind-chain-rattle")
                                : TEXT("wind-chain-gust");
    S.PendingEvents.Add({EDayEventKind::Sfx, Id, {}});
    if (!Hook)
        S.PendingEvents.Add({EDayEventKind::Subtitle, Id,
                             Rattle ? TEXT("【北拱】铁碰石，两下") : TEXT("【北拱】一阵风掠过，铁链没有敲响")});
}
} // namespace
FWindChain NewWindChain(std::uint32_t Seed, bool FirstWatch)
{
    FWindChain C;
    C.Active = FirstWatch || (Mix(Seed ^ 0x9e3779b9u) % 2) != 0;
    C.Seed = Seed;
    C.GustAt = 12. + 2.5 * Mix(Seed ^ 0x85ebca6bu) / 4294967296.;
    return C;
}
bool WindChainCanHear(const FDoors &D, double X, double Y, double Z, EFloor F, double Range)
{
    return F == EFloor::F1 && std::hypot(WindStandX - X, WindSourceZ - Z) <= Range &&
           HasLineOfSight(WindStandX, 1.45, WindSourceZ, X, Y + 1.5, Z, D);
}
void PickWindChainTarget(const FDayState &S, double X, double Y, double Z, EFloor F, double Yaw, double &Score,
                         FDayTarget &Best)
{
    if (!S.WindChain.Active || F != EFloor::F1)
        return;
    const bool Early = S.Phase == EDayPhase::Day || S.Phase == EDayPhase::Dusk;
    for (bool Hook : {false, true})
    {
        if (Hook ? (!Early && S.Phase != EDayPhase::Night) : (!Early || S.WindChain.Hooked))
            continue;
        const double Dx = WindStandX + (Hook ? .28 : -.26) - X, Dz = WindSourceZ - Z, D = std::hypot(Dx, Dz);
        if (D > 2.)
            continue;
        const double Angle =
            D > .5 ? std::acos(std::clamp((std::sin(Yaw) * Dx + std::cos(Yaw) * Dz) / D, -1., 1.)) : 0.;
        if (Angle > 80. * 3.141592653589793 / 180. || Angle + .05 * D >= Score)
            continue;
        const double K = D > .25 ? (D - .2) / D : 0.;
        if (!HasLineOfSight(X, Y + 1.5, Z, X + K * Dx, 1.45, Z + K * Dz, S.Doors))
            continue;
        Score = Angle + .05 * D;
        Best.Id = Hook ? EInteractId::WindChainHook : EInteractId::WindChainPull;
        Best.Reason = FString();
        Best.bEnabled = true;
        Best.Label =
            Hook ? (S.WindChain.Hooked ? TEXT("放下风链") : TEXT("把风链挂上铁钩")) : TEXT("拉一下风链试听");
    }
}
void UseWindChain(FDayState &S, EInteractId Id)
{
    if (Id == EInteractId::WindChainHook)
    {
        S.WindChain.Hooked = !S.WindChain.Hooked;
        Cue(S, true);
    }
    else if (Id == EInteractId::WindChainPull)
    {
        if (S.Phase == EDayPhase::Day)
            S.WindChain.Omen = true;
        Cue(S, false, true);
    }
}
bool TickWindChain(FDayState &S, double X, double Y, double Z, EFloor F, bool Hurt, bool Threat)
{
    auto &C = S.WindChain;
    if (!C.Active)
        return false;
    if (S.Phase == EDayPhase::Day && !S.IsUiPaused() && !C.Omen && WindChainCanHear(S.Doors, X, Y, Z, F, 6.))
    {
        C.Omen = true;
        Cue(S, false, !C.Hooked);
    }
    if (C.Night != EWindResult::Pending)
        return false;
    if (S.Phase == EDayPhase::Dawn)
    {
        C.Night = EWindResult::Skipped;
        return false;
    }
    if (S.Phase != EDayPhase::Night)
        return false;
    C.Hurt |= Hurt;
    if (S.Clock < C.GustAt)
        return false;
    if (S.Clock >= C.GustAt + 30. || C.Hurt || S.Health <= 0. || S.ChestTaken || S.BoardOpen ||
        S.OpenRepair != ERepairId::None)
    {
        C.Night = EWindResult::Skipped;
        return false;
    }
    if (!WindChainCanHear(S.Doors, X, Y, Z, F, 16.))
        return false;
    if (Threat)
    {
        C.Night = EWindResult::Skipped;
        return false;
    }
    C.Night = C.Hooked ? EWindResult::Muffled : EWindResult::Rattled;
    Cue(S, false, !C.Hooked);
    return !C.Hooked;
}
} // namespace Ashen
