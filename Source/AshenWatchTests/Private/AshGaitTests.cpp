#include "AshCharactersGait.h"

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
constexpr float GaitTestDt = 1.0f / 60.0f;

struct FGaitDrive
{
    FAshWatchmanGaitSolver Solver;
    FVector At = FVector::ZeroVector;
    float Yaw = 0.0f;
    int32 PlantIds[2] = {-1, -1};
    int32 PlantCounts[2] = {0, 0};
    float MaxSlipMeters = 0.0f;
    bool bHasPrevious = false;

    void Step(const float ForwardMetersPerFrame, const float YawRadians)
    {
        At += FVector(0.0f, 0.0f, ForwardMetersPerFrame);
        Yaw = YawRadians;
        Solver.Update(At, Yaw, GaitTestDt);

        const FAshWatchmanGaitOutput& Gait = Solver.GetOutput();
        if (bHasPrevious)
        {
            for (int32 Side = 0; Side < 2; ++Side)
            {
                if (Gait.Feet[Side].bPlanted)
                {
                    if (Gait.Feet[Side].PlantId != PlantIds[Side])
                    {
                        ++PlantCounts[Side];
                    }
                    else
                    {
                        // The previous sample has the same contact id. This is
                        // only safe to compare when it was also planted.
                        const FAshGaitFootContact& Previous = PreviousFeet[Side];
                        if (Previous.bPlanted && Previous.PlantId == Gait.Feet[Side].PlantId)
                        {
                            MaxSlipMeters = FMath::Max(MaxSlipMeters,
                                FVector::Dist(Previous.Position, Gait.Feet[Side].Position));
                        }
                    }
                }
                PlantIds[Side] = Gait.Feet[Side].PlantId;
            }
        }
        else
        {
            for (int32 Side = 0; Side < 2; ++Side)
            {
                PlantIds[Side] = Gait.Feet[Side].PlantId;
            }
            bHasPrevious = true;
        }

        for (int32 Side = 0; Side < 2; ++Side)
        {
            PreviousFeet[Side] = Gait.Feet[Side];
        }
    }

    FAshGaitFootContact PreviousFeet[2];
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FAshWatchmanGaitWalkTest,
    "Ashen.Presentation.Gait.WalkContact",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshWatchmanGaitWalkTest::RunTest(const FString& Parameters)
{
    (void)Parameters;
    FGaitDrive Drive;
    for (int32 Frame = 0; Frame < 240; ++Frame)
    {
        Drive.Step(1.8f * GaitTestDt, 0.0f);
    }

    const FAshWatchmanGaitOutput& Gait = Drive.Solver.GetOutput();
    TestTrue(TEXT("walk is distance-driven"),
        FMath::IsNearlyEqual(Gait.CadenceHz, 1.45f, 0.16f));
    TestTrue(TEXT("walk stride follows the Web 62 cm neutral step"),
        FMath::IsNearlyEqual(Gait.StrideMeters, 0.62f, 0.06f));
    TestTrue(TEXT("walk clip dominates at 1.8 m/s"), Gait.Weights[1] > 0.75f);
    TestTrue(TEXT("left foot advances through contact"), Drive.PlantCounts[0] >= 2);
    TestTrue(TEXT("right foot alternates through contact"), Drive.PlantCounts[1] >= 2);
    TestTrue(TEXT("planted soles remain world-locked"), Drive.MaxSlipMeters < 1.0e-4f);
    const float WeightSum = Gait.Weights[0] + Gait.Weights[1] + Gait.Weights[2] + Gait.Weights[3];
    TestTrue(TEXT("animation weights are normalized"), FMath::IsNearlyEqual(WeightSum, 1.0f, 1.0e-4f));
    return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FAshWatchmanGaitSprintTest,
    "Ashen.Presentation.Gait.SprintContact",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshWatchmanGaitSprintTest::RunTest(const FString& Parameters)
{
    (void)Parameters;
    FGaitDrive Drive;
    for (int32 Frame = 0; Frame < 180; ++Frame)
    {
        Drive.Step(3.1f * GaitTestDt, 0.0f);
    }

    const FAshWatchmanGaitOutput& Gait = Drive.Solver.GetOutput();
    TestTrue(TEXT("sprint cadence is faster than the old one-cycle-per-clip rate"),
        Gait.CadenceHz > 1.7f);
    TestTrue(TEXT("sprint cadence matches the 82 cm Web step"),
        FMath::IsNearlyEqual(Gait.CadenceHz, 1.89f, 0.22f));
    TestTrue(TEXT("sprint clip dominates at 3.1 m/s"), Gait.Weights[3] > 0.70f);
    TestTrue(TEXT("left foot plants repeatedly"), Drive.PlantCounts[0] >= 2);
    TestTrue(TEXT("right foot plants repeatedly"), Drive.PlantCounts[1] >= 2);
    TestTrue(TEXT("sprint contact does not skate"), Drive.MaxSlipMeters < 1.0e-4f);
    return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FAshWatchmanGaitStopTurnTest,
    "Ashen.Presentation.Gait.StopAndPivot",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshWatchmanGaitStopTurnTest::RunTest(const FString& Parameters)
{
    (void)Parameters;
    FGaitDrive Drive;
    for (int32 Frame = 0; Frame < 150; ++Frame)
    {
        Drive.Step(1.8f * GaitTestDt, 0.0f);
    }

    for (int32 Frame = 0; Frame < 75; ++Frame)
    {
        Drive.Step(0.0f, 0.0f);
    }

    const FAshWatchmanGaitOutput& Stopped = Drive.Solver.GetOutput();
    TestTrue(TEXT("stop settles both feet"), Stopped.Feet[0].bPlanted && Stopped.Feet[1].bPlanted);
    TestTrue(TEXT("stop releases to idle"), Stopped.Weights[0] > 0.65f && Stopped.SpeedMps < 0.05f);
    const float StoppedPhase = Stopped.Phase;
    const int32 LeftBeforeTurn = Drive.PlantCounts[0];
    const int32 RightBeforeTurn = Drive.PlantCounts[1];

    for (int32 Frame = 0; Frame < 90; ++Frame)
    {
        Drive.Step(0.0f, PI * 0.5f);
    }

    const FAshWatchmanGaitOutput& Turned = Drive.Solver.GetOutput();
    TestTrue(TEXT("stationary turn replants at least one boot"),
        Drive.PlantCounts[0] > LeftBeforeTurn || Drive.PlantCounts[1] > RightBeforeTurn);
    TestTrue(TEXT("stationary turn returns to a two-foot plant"),
        Turned.Feet[0].bPlanted && Turned.Feet[1].bPlanted);
    TestTrue(TEXT("stationary turn advances the contact phase only through steps"),
        FMath::Abs(Turned.Phase - StoppedPhase) < 1.0f);
    const float YawError = FMath::Abs(FMath::FindDeltaAngleRadians(PI * 0.5f, 0.5f * (
        Turned.Feet[0].YawRadians + Turned.Feet[1].YawRadians)));
    TestTrue(TEXT("boots finish within a small angle of the new facing"), YawError < 0.22f);
    TestTrue(TEXT("pivot never slides a planted boot"), Drive.MaxSlipMeters < 1.0e-4f);
    return !HasAnyErrors();
}

#endif // WITH_DEV_AUTOMATION_TESTS
