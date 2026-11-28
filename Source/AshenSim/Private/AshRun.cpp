#include "AshRun.h"
#include "AshNight.h"
namespace Ashen
{
void StepRun(FDayState &S, FWalker &P, FGhostWorld &G, const FRunInput &I)
{
    const bool WasHurt = S.HurtFlash > 0;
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
            Interact(S, P.X, P.Y, P.Z, P.Floor, I.Yaw);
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
    SetLanternRaised(S, I.Raise);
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
        UpdateGhosts(G, S, P, FixedDt);
    if (TickWindChain(S, P.X, P.Y, P.Z, P.Floor, WasHurt || S.HurtFlash > 0 || S.Health < HpBefore,
                      Engaged || (WindWindow && WindChainUnderThreat(G, S, P))))
        InvestigateWindChain(G, S);
    TickRelief(S, P, I.Yaw, FMath::Square(I.Forward) + FMath::Square(I.Strafe) > .0001, I.Sprint,
               S.HurtFlash > 0, FixedDt); // frost drains health, but does not physically jar the dispatch
    EndDayStep(S, FixedDt);
}
} // namespace Ashen
