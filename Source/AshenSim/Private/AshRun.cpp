#include "AshRun.h"
#include "AshNight.h"
namespace Ashen
{
void StepRun(FDayState &S, FWalker &P, FGhostWorld &G, const FRunInput &I)
{
    const bool WasHurt = S.HurtFlash > 0;
    if (!I.UseHeld) S.Relief.bAwaitRelease=false;
    if (S.IsUiPaused() || S.IsTerminal()) { ClearWatchHold(S); S.Relief.bAwaitRelease=I.UseHeld; }
    if (S.IsTerminal() || S.bExternalPause)
        return;
    BeginDayStep(S, FixedDt);
    const bool Night = S.Phase == EDayPhase::Night;
    // EnterNight/EnterDawn can occur either on the clock or during an interaction.
    auto SyncGhostPhase = [&]()
    {
        if (S.bNightStartedThisStep)
        {
            ResetGhosts(G);
            S.bNightStartedThisStep = false;
        }
        if (S.bDawnStartedThisStep)
        {
            DissolveGhosts(G);
            S.bDawnStartedThisStep = false;
        }
    };
    SyncGhostPhase();
    SyncGhostDoorBlockMask(S, G);
    for (auto A : I.Actions)
    {
        if (S.BoardOpen && (A == ERunAction::Use || A == ERunAction::Cancel))
            CloseBoard(S);
        else if (S.OpenRepair != ERepairId::None && A == ERunAction::Use)
            ConfirmRepair(S, S.OpenRepair);
        else if (S.OpenRepair != ERepairId::None && A == ERunAction::Cancel)
            CancelRepair(S);
        else if (!S.bDayStepActive || S.IsUiPaused())
            continue;
        else if (A == ERunAction::Use)
        {
            // A held key also emits a pressed edge. Do not let that edge operate an unrelated prop.
            const auto TargetHold=WatchHoldAt(S,P,I.Yaw);
            if (TargetHold==EWatchHold::None) Interact(S, P.X, P.Y, P.Z, P.Floor, I.Yaw);
            else if (TargetHold==EWatchHold::Hatch && S.Relief.Ledger==0) UseRelief(S,EInteractId::Cellar);
        }
        else if (A == ERunAction::Light)
            ToggleLantern(S);
        else if (A == ERunAction::Eat)
            EatMeal(S);
        if (S.bNightStartedThisStep || S.bDawnStartedThisStep)
        {
            SyncGhostPhase();
            SyncGhostDoorBlockMask(S, G);
        }
        if (S.IsTerminal())
            break;
    }
    if (!S.bDayStepActive || S.IsTerminal())
    {
        EndDayStep(S, FixedDt);
        return;
    }
    const auto Hold=I.UseHeld && !S.Relief.bAwaitRelease ? WatchHoldAt(S,P,I.Yaw) : EWatchHold::None;
    SetLanternRaised(S, I.Raise || Hold==EWatchHold::North || Hold==EWatchHold::East);
    ApplyHeldLanternBurn(S, FixedDt);
    StepWalk(P, S.Doors, I.Forward, I.Strafe, I.Yaw, I.Sprint, I.ExtraPlayerBoxes);
    if (Night && I.Sprint && FMath::Square(I.Forward) + FMath::Square(I.Strafe) > .0001)
        EnqueueSprintNoise(S, P);
    const double HpBefore = S.Health;
    if (Night)
        TickNightSurvival(S, P, FixedDt, MakeNightGhostState(G));
    const bool WindWindow =
        Night && S.WindChain.Active && S.WindChain.Night == EWindResult::Pending && S.Clock >= S.WindChain.GustAt;
    const bool Engaged = WindWindow && WindChainEngaged(G);
    if (!G.Ghosts.IsEmpty())
        UpdateGhosts(G, S, P, FixedDt, I.ExtraPlayerBoxes);
    if (TickWindChain(S, P.X, P.Y, P.Z, P.Floor, WasHurt || S.HurtFlash > 0 || S.Health < HpBefore,
                      Engaged || (WindWindow && WindChainUnderThreat(G, S, P))))
        InvestigateWindChain(G, S);
    TickRelief(S, P, I.Yaw, FMath::Square(I.Forward) + FMath::Square(I.Strafe) > .0001, I.Sprint, I.UseHeld,
               S.HurtFlash > 0, FixedDt); // frost drains health, but does not physically jar the dispatch
    // The held hearth finishes after the ghost update; consume its dawn transition this step.
    if (S.bDawnStartedThisStep) { SyncGhostPhase(); SyncGhostDoorBlockMask(S,G); }
    EndDayStep(S, FixedDt);
}
} // namespace Ashen
