#pragma once
#include "CoreMinimal.h"

namespace Ashen
{
struct FDayState;
struct FDayTarget;
struct FWalker;
enum class EInteractId : uint8;

// Untagged Three.js checkpoints still end at the first morning bell.
enum class EReliefChapter : uint8 { Legacy, FirstBell, Relief };
enum class EWatchHold : uint8 { None, North, East, Hatch, Bind, Hearth };
struct FReliefWatch
{
    EReliefChapter Chapter = EReliefChapter::Legacy;
    int32 Signal = 0; // unissued, north bearing, east bearing, received
    int32 Ledger = 0; // at the hatch, listening, in transit, registered
    // Transient input/presentation, never restored from checkpoints.
    EWatchHold Hold = EWatchHold::None;
    bool bAwaitRelease = false;
    double HearthHold = 0.;
    double Beam = 0., Listen = 0., Strain = 0., Binding = 0.;
    int32 BearingError = 0; // signed degrees from camera to next signal
    bool bAtPost = false, bLoose = false, bBeaconFirst = false, bNightFinish = false;
};
inline constexpr double SignalX = 0., SignalZ = 27.7;
inline constexpr double BeamSeconds = 1.65, ListenSeconds = 4.5, BindSeconds = 2.;
bool ReliefOnDuty(const FDayState& S);
bool ReliefReady(const FDayState& S);
bool DescribeRelief(const FDayState& S, EInteractId Id, FDayTarget& Target);
bool UseRelief(FDayState& S, EInteractId Id);
inline constexpr double HearthHoldSeconds = 2.5;
ASHENSIM_API EWatchHold WatchHoldAt(const FDayState& S, const FWalker& P, double Yaw);
void ClearWatchHold(FDayState& S);
void TickRelief(FDayState& S, const FWalker& P, double Yaw, bool Moving, bool Sprint, bool Held, bool Hit, double Dt);
FString ReliefObjective(const FDayState& S);
}
