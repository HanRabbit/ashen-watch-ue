#include "AshRun.h"
#include "AshReliefReplay.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
using namespace Ashen;
namespace
{
struct FReplayResult
{
    FDayState Day=NewDayState(); FWalker P; bool TwoGhosts=false, Raised=false, WasSafe=false;
    int Snapshots=0; double PeakCold=0., FirstClapperOil=-1.;
};
void ReplayWatch(EWatchDifficulty Tier,FReplayResult& R)
{
    struct FSpan
    {
        int Forward, Sprint, Raise;
        double Yaw;
        int Action, Ticks;
    };
    static constexpr FSpan Route[] = {
#include "AshNightReplay.inl"
    };
    auto& Day=R.Day; auto& P=R.P;
    Day.Difficulty=Tier; FGhostWorld G;
    Day.SnapshotUser=&R.Snapshots;
    Day.OnDuskSnapshot = [](void *U, const FDayState &) { ++*static_cast<int *>(U); };
    for (const auto &Span : Route)
    {
        FRunInput I;
        I.Forward = Span.Forward;
        I.Sprint = Span.Sprint != 0;
        I.Raise = Span.Raise != 0;
        I.Yaw = Span.Yaw;
        switch (Span.Action)
        {
        case 1:
            if (Day.UsesHearthHold() && WatchHoldAt(Day,P,I.Yaw)==EWatchHold::Hearth)
            {
                // Adapt the single historical hearth press to the new explicit input, at the same pose.
                I.UseHeld=true;
                for (int T=0;T<FMath::CeilToInt(HearthHoldSeconds/FixedDt)+1; ++T) StepRun(Day,P,G,I);
                I.UseHeld=false;
            }
            else I.Actions.Add(ERunAction::Use);
            break;
        case 2:
            I.Actions.Add(ERunAction::Light);
            break;
        // Browser closes the overlay before enqueuing boardClosed on its next active frame.
        case 3:
        {
            FRunInput Close;
            Close.Actions.Add(ERunAction::Use);
            StepRun(Day, P, G, Close);
            break;
        }
        case 4:
            I.Actions.Add(ERunAction::Eat);
            break;
        }
        for (int T = 0; T < Span.Ticks; ++T)
        {
            StepRun(Day, P, G, I);
            I.Actions.Reset();
            R.PeakCold=FMath::Max(R.PeakCold,Day.Cold);
            if (Day.HasClapper && R.FirstClapperOil<0.) R.FirstClapperOil=Day.LanternOil;
            R.TwoGhosts |= Day.Phase == EDayPhase::Night && G.Ghosts.Num() == 2;
            R.Raised |= Day.Phase == EDayPhase::Night && Day.LanternRaised;
            R.WasSafe |= Day.SafeT >= 10;
            G.Events.Reset();
            Day.PendingEvents.Reset();
        }
    }
    Day.OnDuskSnapshot=nullptr;
    Day.SnapshotUser=nullptr;
}
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshRecordedNight, "Ashen.FullRun.OriginalInputToMorningBell",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAshRecordedNight::RunTest(const FString &)
{
    FReplayResult R; ReplayWatch(EWatchDifficulty::Watchman,R);
    const auto& Day=R.Day; const auto& P=R.P;
    TestTrue(TEXT("source input completed the night quest"), Day.Phase == EDayPhase::Ended && Day.Rung &&
                                                                 Day.Installed && Day.ReturnedBeforeDawn &&
                                                                 Day.ClapperAt == EDayClapperAt::Night);
    TestTrue(TEXT("both ghosts spawned, warding lantern and safe hearth used"), R.TwoGhosts && R.Raised && R.WasSafe);
    TestEqual(TEXT("exactly one automatic checkpoint"), R.Snapshots, 1);
    TestTrue(TEXT("fixed-step played and night clocks match the recorded Web run"),
             FMath::IsNearlyEqual(Day.Played, 521.6333333331876, 1e-6) &&
                 FMath::IsNearlyEqual(Day.NightT, 360.01666666666665, 1e-6));
    TestTrue(TEXT("source final pose within 1mm"),
             FMath::IsNearlyEqual(P.X, 1.1995850192, .001) && FMath::IsNearlyEqual(P.Z, 1.3766109619, .001));
    TestTrue(TEXT("source survival, inventory and oil"),
             Day.Health == 100 && Day.LanternOil == 0 && Day.Inv.Wood == 3 && Day.Inv.Iron == 4);
    AddInfo(FString::Printf(
        TEXT("Source route ended at (%.5f, %.5f); phase=%d hp=%.3f oil=%.3f played=%.4f night=%.4f"), P.X, P.Z,
        int(Day.Phase), Day.Health, Day.LanternOil, Day.Played, Day.NightT));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshAllWatchBells, "Ashen.FullRun.ThreeWatchesToMorningBell",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAshAllWatchBells::RunTest(const FString&)
{
    double PrevOil=DBL_MAX, PrevCold=-1.;
    for (const auto Tier : {EWatchDifficulty::Keeper,EWatchDifficulty::Watchman,EWatchDifficulty::LongNight})
    {
        FReplayResult R; ReplayWatch(Tier,R);
        TestTrue(TEXT("same route can win without grants or skipping night objectives"), R.Day.Phase==EDayPhase::Ended
            && R.Day.Rung && R.Day.ReturnedBeforeDawn && R.Day.ClapperAt==EDayClapperAt::Night && R.Snapshots==1);
        TestTrue(TEXT("tiers change the cost of the same trip"), R.FirstClapperOil<PrevOil && R.PeakCold>PrevCold);
        AddInfo(FString::Printf(TEXT("WATCH_REPLAY tier=%d bell=%d clapper_oil=%.2f peak_cold=%.2f final_hp=%.2f"),
            int(Tier),int(R.Day.Rung),R.FirstClapperOil,R.PeakCold,R.Day.Health));
        PrevOil=R.FirstClapperOil; PrevCold=R.PeakCold;
    }
    return !HasAnyErrors();
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshWindWatch, "Ashen.FullRun.NorthArchWindWindow",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAshWindWatch::RunTest(const FString &)
{
    FDayState S = NewDayState();
    S.Phase = EDayPhase::Day;
    S.WindChain = NewWindChain(0, true);
    FWalker P{WindStandX, 0, WindStandZ, EFloor::F1};
    FGhostWorld G;
    StepRun(S, P, G, {});
    TestTrue(TEXT("audible daytime omen"), S.WindChain.Omen);
    FRunInput Hook;
    Hook.Yaw = FMath::Atan2(.28, WindSourceZ - P.Z);
    Hook.Actions.Add(ERunAction::Use);
    StepRun(S, P, G, Hook);
    TestTrue(TEXT("hooked at real interaction"), S.WindChain.Hooked);
    S.Phase = EDayPhase::Night;
    S.Clock = S.WindChain.GustAt;
    StepRun(S, P, G, {});
    TestTrue(TEXT("muffled only once"), S.WindChain.Night == EWindResult::Muffled);
    S.WindChain = NewWindChain(0, true);
    P.Floor = EFloor::F2;
    S.Clock = S.WindChain.GustAt;
    TickWindChain(S, P.X, P.Y, P.Z, P.Floor, false, false);
    TestTrue(TEXT("blocked by floor"), S.WindChain.Night == EWindResult::Pending);
    TickWindChain(S, P.X, 0, P.Z, EFloor::F1, false, true);
    TestTrue(TEXT("no distraction during pursuit"), S.WindChain.Night == EWindResult::Skipped);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshTwoWatchCampaign, "Ashen.FullRun.TwoWatchesBothOrdersAllTiers",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAshTwoWatchCampaign::RunTest(const FString&)
{
    for (auto Tier : {EWatchDifficulty::Keeper,EWatchDifficulty::Watchman,EWatchDifficulty::LongNight})
    {
        FReplayResult First; First.Day.Relief.Chapter=EReliefChapter::FirstBell;
        ReplayWatch(Tier,First);
        if (!TestTrue(TEXT("first bell starts a second checkpoint rather than ending the campaign"),
            First.Day.Phase==EDayPhase::Dusk && First.Day.Relief.Chapter==EReliefChapter::Relief && First.Snapshots==2 && First.Day.Installed && !First.Day.Rung)) return false;
        for (bool BeaconFirst : {false,true})
        {
            FDayState D=First.Day; FWalker P=First.P; FGhostWorld G;
            ReliefReplay::FDriver Driver(BeaconFirst);
            bool TwoGhosts=false;
            for(int32 T=0; T<60*240 && !D.IsTerminal(); ++T)
            {
                StepRun(D,P,G,Driver.Input(D,P,FixedDt));
                D.PendingEvents.Reset(); G.Events.Reset();
                TwoGhosts |= D.Phase==EDayPhase::Night && G.Ghosts.Num()==2;
            }
            AddInfo(FString::Printf(TEXT("RELIEF_RUN tier=%d beacon_first=%d mark=%d xyz=%.2f,%.2f,%.2f first_s=%.2f second_s=%.2f hp=%.1f"),int(Tier),int(BeaconFirst),Driver.Index,P.X,P.Y,P.Z,First.Day.Played,D.Played-First.Day.Played,D.Health));
            TestTrue(TEXT("unmodified player inputs can file both reports and ring at night"),D.Phase==EDayPhase::Ended && TwoGhosts && D.Rung && D.Relief.bNightFinish && D.Relief.bBeaconFirst==BeaconFirst && D.Relief.Signal==3 && D.Relief.Ledger==3);
            TestEqual(TEXT("only one first-delivery reward"), (D.Inv.Oil-First.Day.Inv.Oil)+(D.Inv.Meal-First.Day.Inv.Meal),1);
        }
    }
    return !HasAnyErrors();
}
#endif
