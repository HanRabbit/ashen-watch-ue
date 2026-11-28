#include "AshWardenSteering.h"
#include "AshTraversal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshPatrolResponseTest, "Ashen.Walk.WardenPatrolResponse",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshPatrolResponseTest::RunTest(const FString& Parameters)
{
    constexpr double Dt=Ashen::FixedDt;
    for (const bool Sprint : {false,true})
    {
        for (const bool Reverse : {false,true})
        {
            FAshWardenSteering S; S.Reset(0.);
            double F=0.,R=0.;
            for (int i=0;i<60;++i) S.Step(0.,1.,0.,Sprint,Dt,F,R);
            const double Goal=Reverse ? UE_PI : UE_HALF_PI;
            double FirstTurn=0., NearTime=1., WrongTravel=0., ResponseTime=1., LargestStep=0.;
            const double Pace=Sprint ? 3.1 : 1.8;
            for (int i=0;i<40;++i)
            {
                S.Step(0.,Reverse ? -1. : 0.,Reverse ? 0. : 1.,Sprint,Dt,F,R);
                const double Change=FMath::Abs(FMath::FindDeltaAngleRadians(S.PreviousHeading,S.Heading));
                if (!i) FirstTurn=Change;
                LargestStep=FMath::Max(LargestStep,Change);
                if (FMath::Abs(FMath::FindDeltaAngleRadians(S.Heading,Goal))<FMath::DegreesToRadians(10.)) NearTime=FMath::Min(NearTime,(i+1)*Dt);
                if (Reverse ? F<-.01 : R>.01) ResponseTime=FMath::Min(ResponseTime,(i+1)*Dt);
                WrongTravel+=FMath::Max(F,0.)*Pace*Dt;
            }
            TestTrue(TEXT("First fixed step visibly turns but does not snap"), FirstTurn>FMath::DegreesToRadians(2.) && LargestStep<FMath::DegreesToRadians(10.));
            TestTrue(TEXT("Body comes within 10 degrees promptly"),NearTime<=(Reverse ? .35 : .21));
            TestTrue(TEXT("Travel responds without waiting for the body to finish"),ResponseTime<=(Reverse ? .12 : Dt+.0001));
            TestTrue(TEXT("Residual travel on old forward axis stays below 15 cm"),WrongTravel<.15);
            TestTrue(TEXT("Full walk/run is recovered"),FMath::IsNearlyEqual(S.Speed,Pace,.001));
        }
    }
    FAshWardenSteering S; S.Reset(0.); double F=0.,R=0.;
    for (int i=0;i<4;++i) S.Step(0.,0.,1.,false,Dt,F,R);
    S.Step(0.,0.,-1.,false,Dt,F,R);
    TestTrue(TEXT("A fresh counter-steer reverses angular motion on its first tick"),S.Heading<S.PreviousHeading);
    const double Plant=S.Heading;
    for (int i=0;i<60;++i) S.Step(2.,0.,0.,false,Dt,F,R);
    TestTrue(TEXT("Releasing mid-pivot and orbiting leaves the body planted"),S.Heading==Plant && S.Speed<.001);
    for (int i=0;i<60;++i) S.Step(0.,1.,1.,true,Dt,F,R);
    TestTrue(TEXT("Diagonal sprint preserves its speed limit"),FMath::IsNearlyEqual(F*F+R*R,1.,.001) && FMath::IsNearlyEqual(F,R,.001));
    return true;
}
#endif
