#pragma once
// Test itinerary shared by the fixed-step replay and the opt-in packaged controller driver.
// This produces player inputs only: it cannot set position, inventory, time, or quest flags.
#include "AshRun.h"
#include <cmath>
namespace Ashen::ReliefReplay
{
enum class EBeat { Walk, Door, Hearth, Wick, North, East, Snuff, Hatch, Listen, File, Bell };
struct FMark { double X, Z; EBeat Beat = EBeat::Walk; };
inline constexpr FMark ReturnToDoor[] = {{0,1.4},{-.35,.25,EBeat::Door},{-.35,-1.0},{-.7,-3.4},{-2.2,-4.4,EBeat::Hearth},{-.35,-1.0},{-.35,.25,EBeat::Door},{0,1.4}};
inline constexpr FMark SignalRound[] = {
    {3.4,1.4},{9.45,1.4},{9.45,3},{9.2,24},{9.2,27.7},{-9.2,27.7},{-9.2,15.2},
    {-9.2,14,EBeat::Wick},{-9.2,27.7},{0,27.7},{0,27.7,EBeat::North},{0,27.7,EBeat::East},{0,27.7,EBeat::Snuff},
    {9.2,27.7},{9.45,3},{9.45,1.4},{3.4,1.4},{0,1.4}};
inline constexpr FMark LedgerRound[] = {{0,6},{1,9.9},{4,9.9},{10.18,9.9},{10.1,8.48},{5.9,8.48},{5.9,6.85,EBeat::Hatch},
    {5.9,6.85,EBeat::Listen},{10.1,8.48},{10.18,9.9},{4,9.9},{1,9.9},{0,6},{0,1.4},
    {-.35,.25,EBeat::Door},{-.35,-1.0},{1.7,-1.6},{2.95,-1.6,EBeat::File},{-.35,-1.0},{-.35,.25,EBeat::Door},{0,1.4}};
inline constexpr FMark Final[] = {{1.18,1.49},{1.36,1.04,EBeat::Bell}};
inline TArray<FMark> Marks(bool BeaconFirst)
{
    TArray<FMark> M;
    const auto Add = [&](const auto& List) { for(auto B : List) M.Add(B); };
    Add(ReturnToDoor);
    if (BeaconFirst) { Add(SignalRound); Add(LedgerRound); }
    else { Add(LedgerRound); Add(SignalRound); }
    Add(Final); return M;
}
struct FDriver
{
    int32 Index = 0;
    double Retry = 0.;
    TArray<FMark> Trail;
    explicit FDriver(bool BeaconFirst) : Trail(Marks(BeaconFirst)) {}
    FRunInput Input(const FDayState& S, const FWalker& P, double Dt)
    {
        FRunInput I;
        if (Index >= Trail.Num()) return I;
        const auto& M = Trail[Index];
        const double DX = M.X - P.X, DZ = M.Z - P.Z;
        I.Yaw = std::atan2(DX,DZ);
        bool Done = false;
        Retry -= Dt;
        switch (M.Beat)
        {
        case EBeat::Walk:
            Done = std::hypot(DX,DZ) < .18;
            I.Forward = Done ? 0. : 1.;
            if (S.Phase == EDayPhase::Night && !Done && P.Floor == EFloor::B1 && S.Relief.Ledger == 0) I.Raise = true;
            break;
        case EBeat::North: case EBeat::East:
            I.Yaw = M.Beat == EBeat::North ? 0. : 1.5707963267948966;
            Done = S.Relief.Signal >= (M.Beat == EBeat::North ? 2 : 3);
            I.Raise = !Done;
            break;
        case EBeat::Snuff:
            Done = !S.LanternOn;
            if (!Done && Retry <= 0.) { I.Actions.Add(ERunAction::Light); Retry = .35; }
            break;
        case EBeat::Listen:
            Done = S.Relief.Ledger >= 2;
            if (!Done && Retry <= 0. && (S.LanternOn || S.Relief.Listen >= ListenSeconds)) { I.Actions.Add(S.LanternOn ? ERunAction::Light : ERunAction::Use); Retry = .35; }
            break;
        default:
            switch (M.Beat)
            {
            case EBeat::Door: Done = S.Doors.Gatehouse; break;
            case EBeat::Hearth: Done = S.Phase != EDayPhase::Dusk; break;
            case EBeat::Wick: Done = S.Relief.Signal >= 1; break;
            case EBeat::Hatch: Done = S.Relief.Ledger >= 1; break;
            case EBeat::File: Done = S.Relief.Ledger == 3; break;
            case EBeat::Bell: Done = S.Rung; break;
            default: break;
            }
            if (!Done && Retry <= 0.) { I.Actions.Add(ERunAction::Use); Retry = .35; }
            break;
        }
        if (Done) { ++Index; Retry = 0.; }
        return I;
    }
};
}
