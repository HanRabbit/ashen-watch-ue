#include "AshGhost.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshWatchRulesTest, "AshenSim.Difficulty.ThreeWatches",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshWatchRulesTest::RunTest(const FString&)
{
    using namespace Ashen;
    TestTrue(TEXT("new watches use original balance"), NewDayState().Difficulty == EWatchDifficulty::Watchman);
    const double Oil[] = {.70, 1., 1.30}, Cold[] = {.65, 1., 1.35}, Warning[] = {1.35, 1., .80};
    for (int32 I=0; I<3; ++I)
    {
        FDayState Day = NewDayState();
        Day.Difficulty = static_cast<EWatchDifficulty>(I);
        Day.Phase = EDayPhase::Night;
        Day.HasLantern = Day.LanternOn = true;
        Day.LanternOil = 100.;
        BurnLanternSeconds(Day, 10.);
        TestEqual(TEXT("HUD projects burn instead of displaying raw tank units"), WickSeconds(10.*Oil[I],Day.Difficulty),10.,1e-8);
        TestEqual(TEXT("raised HUD projection"), WickSeconds(6.*Oil[I],Day.Difficulty,true),2.,1e-8);
        TestEqual(TEXT("ten seconds of wick"), Day.LanternOil, 100.-10.*Oil[I], 1e-8);
        Day.LanternRaised = true;
        BurnLanternSeconds(Day, 2.);
        TestEqual(TEXT("raised wick"), Day.LanternOil, 100.-16.*Oil[I], 1e-8);
        Day.LanternOn = false;
        BurnLanternSeconds(Day, 32.);
        TestEqual(TEXT("unlit wick"), Day.LanternOil, 100.-16.*Oil[I], 1e-8);
        FWalker Walker; Walker.Floor = EFloor::F1; Walker.X=0.; Walker.Z=8.;
        TickNightSurvival(Day, Walker, 5., {});
        TestEqual(TEXT("exposure in courtyard"), Day.Cold, 5.*HearthColdRate*Cold[I], 1e-8);
        Day.Cold = 40.; Walker.Z=-4.;
        TickNightSurvival(Day, Walker, 1., {});
        TestEqual(TEXT("same lit-hearth recovery"), Day.Cold, 40.-HearthWarmRate, 1e-8);
        Day.Cold=0.; Day.Hearth.Lit=false;
        TickNightSurvival(Day, Walker, 1., {});
        TestEqual(TEXT("sheltered unlit building"), Day.Cold, HearthColdRate, 1e-8);

        for (int32 Kind=0; Kind<2; ++Kind)
        {
            FGhostWorld World; ResetGhosts(World);
            FGhostState G = World.Ghosts[Kind]; World.Ghosts.Reset();
            Walker.Z=20.; G.X=0.; G.Y=0.; G.Z=18.8; G.Floor=EFloor::F1;
            G.Mode=EGhostMode::Windup; G.bCanSee=true;
            const auto& Config = Kind ? GetGhostConfig().Wraith : GetGhostConfig().Grey;
            G.T=Config.Windup * Warning[I] - 1.5*FixedDt;
            World.Ghosts.Add(G); Day.Health=100.; Day.LanternOn=true; Day.LanternRaised=false;
            UpdateGhosts(World,Day,Walker,FixedDt);
            TestTrue(TEXT("warning not cut short"), World.Ghosts[0].Mode==EGhostMode::Windup && Day.Health==100.);
            UpdateGhosts(World,Day,Walker,FixedDt);
            TestTrue(TEXT("strike at chosen time; damage unchanged"), World.Ghosts[0].Mode==EGhostMode::Recover && Day.Health==100.-Config.Damage);
        }
    }
    return !HasAnyErrors();
}
#endif
