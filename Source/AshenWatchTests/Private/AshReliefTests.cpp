#include "AshReliefReplay.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
using namespace Ashen;
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshReliefRecovery, "Ashen.FullRun.ReliefRecoveryAndMorningDelivery", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAshReliefRecovery::RunTest(const FString&)
{
    FDayState S=NewDayState(); S.Phase=EDayPhase::Night; S.Relief.Chapter=EReliefChapter::Relief;
    S.Installed=S.HasLantern=true;
    FWalker P{1.4,0.,1.5,EFloor::F1}; FGhostWorld G;
    auto Tick=[&](FRunInput I, int N=1) { for (int t=0;t<N;++t) { StepRun(S,P,G,I); I.Actions.Reset(); } };
    auto Use=[&](double X,double Z){FRunInput I; I.Yaw=FMath::Atan2(X-P.X,Z-P.Z); I.Actions.Add(ERunAction::Use); Tick(I);};
    Use(1.36,1.04); TestFalse(TEXT("installed bell is not a shortcut"),S.Rung);
    S.SafeT=30.; S.Hearth={true,999.}; TestFalse(TEXT("old hearth cannot skip both jobs"),TryFastForward(S));
    S.Clock=NightLength-FixedDt; Tick({}); TestTrue(TEXT("daybreak is safe recovery, not success"),S.Phase==EDayPhase::Dawn && !S.IsTerminal());
    P={-9.2,4,15.2,EFloor::F2}; S.LanternOil=0; Use(-9.2,14);
    TestTrue(TEXT("can acquire or replenish signal with no oil in bag"),S.Relief.Signal==1 && S.LanternOil>0 && S.Inv.Oil==0);
    P={SignalX,4,SignalZ,EFloor::F2}; S.LanternOil=0; Use(SignalX,SignalZ); TestTrue(TEXT("fixed station rescues empty wick"),S.LanternOil>0 && S.Inv.Oil==0);
    FRunInput Beam; Beam.Yaw=UE_PI; Beam.Raise=true; Tick(Beam,110);
    TestEqual(TEXT("wrong direction cannot signal"),S.Relief.Signal,1);
    Beam.Yaw=0.; S.BoardOpen=true; Tick(Beam,120); S.BoardOpen=false;
    TestEqual(TEXT("reading cannot auto-complete a bearing"),S.Relief.Signal,1);
    P.Floor=EFloor::F1; Tick(Beam,110); TestEqual(TEXT("floor below station is invalid"),S.Relief.Signal,1);
    P.Floor=EFloor::F2; Use(SignalX,SignalZ); Tick(Beam,105); Beam.Yaw=UE_PI/2.; Tick(Beam,105);
    TestTrue(TEXT("two distinct bearings acknowledged in morning"),S.Relief.Signal==3 && S.Relief.bBeaconFirst);
    P={5.9,-3,8.,EFloor::B1}; Use(5.9,6.85); S.LanternOn=true; Tick({},280); TestTrue(TEXT("lit hatch cannot reveal names"),S.Relief.Listen==0 && S.Relief.Ledger==1);
    FRunInput Off; Off.Actions.Add(ERunAction::Light); Tick(Off,280); TestEqual(TEXT("third knock awaits player response"),S.Relief.Ledger,1);
    Use(5.9,6.85); TestEqual(TEXT("correct reply takes ledger"),S.Relief.Ledger,2);
    FRunInput Run; Run.Sprint=true; Run.Strafe=1.; Tick(Run,50);
    TestTrue(TEXT("running frays the binding"),S.Relief.bLoose);
    P={1.9,0.,-1.6,EFloor::F1}; Use(2.95,-1.6); TestEqual(TEXT("loose folio cannot be filed"),S.Relief.Ledger,2);
    Tick({},123); Use(2.95,-1.6); TestEqual(TEXT("standing still recovers delivery"),S.Relief.Ledger,3);
    P={1.4,0.,1.5,EFloor::F1}; Use(1.36,1.04);
    TestTrue(TEXT("dawn bell records distinct outcome"),S.Phase==EDayPhase::Ended && S.Rung && !S.Relief.bNightFinish);
    return !HasAnyErrors();
}
#endif
