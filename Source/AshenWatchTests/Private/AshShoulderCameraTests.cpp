#include "AshCharactersCameraComponent.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
// No scene or renderer: exercise the actual shoulder component (transform, lens and spring),
// not a second implementation of the camera. A small lateral correction is below its cut threshold.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshShoulderStepResponse, "Ashen.Presentation.Camera.StepAndBlockedSprint",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAshShoulderStepResponse::RunTest(const FString&)
{
    for (int32 Hz : {30, 60, 120})
    {
        auto* Camera = NewObject<UAshCharactersCameraComponent>();
        Camera->Settings.bUseSimulationCollision = false;
        FAshCharactersWalkState Walk;
        FAshCharactersDayObservation Day;
        Walk.LocationMeters = FVector(-4, 0, 16);
        const float Dt = 1.f / Hz;
        Camera->UpdateOverShoulderCamera(Walk, Day, Dt);
        const double X0 = Camera->GetComponentLocation().X;
        Walk.LocationMeters.X += 0.8;
        for (int32 I = 0; I < Hz / 10; ++I)
            Camera->UpdateOverShoulderCamera(Walk, Day, Dt);
        // At precisely 100 ms: a critically damped step from rest, in UE centimetres.
        const double OmegaT = Camera->Settings.SpringOmega * .1;
        const double Expected = 80. * (1. - (1. + OmegaT) * FMath::Exp(-OmegaT));
        const double Measured = Camera->GetComponentLocation().X - X0;
        TestTrue(FString::Printf(TEXT("%d Hz step follows critically damped response"), Hz), FMath::Abs(Measured - Expected) < .05);
        const float LensAtRest = Camera->FieldOfView;
        Walk.bSprint = Walk.bMoving = true;
        Walk.ForwardInput = 1.f;
        Walk.SpeedMetersPerSecond = 0.f; // Push into solid geometry without travelling.
        for (int32 I = 0; I < Hz * 2; ++I)
            Camera->UpdateOverShoulderCamera(Walk, Day, Dt);
        const float BlockedLens = Camera->FieldOfView - LensAtRest;
        TestTrue(TEXT("Held input cannot widen lens with zero ground speed"), FMath::Abs(BlockedLens) < .02f);
        Walk.SpeedMetersPerSecond = Camera->Settings.SprintSpeedMps;
        for (int32 I = 0; I < Hz; ++I)
        {
            Walk.LocationMeters.Z += Walk.SpeedMetersPerSecond * Dt;
            Camera->UpdateOverShoulderCamera(Walk, Day, Dt);
        }
        TestTrue(TEXT("Actual sprint still opens the lens"), Camera->FieldOfView > LensAtRest + 2.f);
        AddInfo(FString::Printf(TEXT("ASH_CAMERA_SAMPLE hz=%d step_cm=%.4f expected_cm=%.4f blocked_fov_delta_deg=%.4f sprint_fov_delta_deg=%.4f"),
            Hz, Measured, Expected, BlockedLens, Camera->FieldOfView - LensAtRest));
    }
    return true;
}

// Recreate a legal player stance just south of the well and of the nave column. Look
// away from the obstruction: the camera must stay on the character's side, not orbit
// behind the stone. Read the real component transform after smoothing settles.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshShoulderRoundProps, "Ashen.Presentation.Camera.CircularObstructions",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAshShoulderRoundProps::RunTest(const FString&)
{
    struct FProp { const TCHAR* Name; double X,Z,Ground,Radius,Gap; };
    for (const FProp& Prop : {FProp{TEXT("well"),3.,13.,0.,1.05,2.1}, FProp{TEXT("column"),22.7,13.8,.45,.40,1.7}})
    {
        auto* Cam=NewObject<UAshCharactersCameraComponent>();
        FAshCharactersWalkState Walk; FAshCharactersDayObservation Day;
        // For yaw pi the right shoulder is -X. Offset the player so the camera line
        // passes through the centre rather than accidentally grazing the narrow column.
        Walk.LocationMeters=FVector(Prop.X+Cam->Settings.ShoulderOffsetM,Prop.Ground,Prop.Z-Prop.Gap);
        Walk.ViewYawRadians=PI;
        for(int32 I=0;I<120;++I) Cam->UpdateOverShoulderCamera(Walk,Day,1.f/60.f);
        const double CameraZ=-Cam->GetComponentLocation().Y/100.;
        const double NearClearance=Prop.Z-Prop.Radius-CameraZ;
        AddInfo(FString::Printf(TEXT("ASH_CAMERA_OCCLUSION prop=%s near_side_clearance_m=%.4f boom_m=%.4f"),Prop.Name,NearClearance,Cam->GetLastBoomDistanceM()));
        TestTrue(FString::Printf(TEXT("eye stays in front of %s"),Prop.Name),NearClearance>=.10 && NearClearance<Prop.Gap);
    }
    return true;
}
// Same legal stance and controller angle as the packaged ridge-player view.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshRampartGuardCamera, "Ashen.Presentation.Camera.RampartSightline",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAshRampartGuardCamera::RunTest(const FString&)
{
    auto* Camera = NewObject<UAshCharactersCameraComponent>();
    FAshCharactersWalkState Walk; FAshCharactersDayObservation Day;
    Walk.LocationMeters = FVector(9.24859, 4., 8.91130);
    Walk.ViewYawRadians = FMath::DegreesToRadians(127.8f);
    Walk.ViewPitchRadians = FMath::DegreesToRadians(21.f);
    for (int I=0; I<120; ++I) Camera->UpdateOverShoulderCamera(Walk, Day, 1.f/60);
    const FVector Eye=Camera->GetComponentLocation();
    AddInfo(FString::Printf(TEXT("ASH_RAMPART_SIGHTLINE eye_z_cm=%.2f rail_top_cm=505 boom_m=%.2f"), Eye.Z, Camera->GetLastBoomDistanceM()));
    TestTrue(TEXT("Eye clears the foreground rail without collapsing into the hood"), Eye.Z>=545. && Camera->GetLastBoomDistanceM()>2.);
    TestTrue(TEXT("Input pitch was preserved"), FMath::Abs(Camera->GetComponentRotation().Pitch-21.f)<.15f);
    return true;
}
// Read the final camera rotation, not the requested controller yaw. A player turning
// at a steady rate should see the change promptly; a deliberate flick may catch up
// faster without snapping the position spring or taking the long way across ±180.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshShoulderLookTracking, "Ashen.Presentation.Camera.LookTracking",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAshShoulderLookTracking::RunTest(const FString&)
{
    for (int32 Hz : {30, 60, 120})
    {
        auto* Camera = NewObject<UAshCharactersCameraComponent>();
        Camera->Settings.bUseSimulationCollision = false;
        FAshCharactersWalkState Walk;
        FAshCharactersDayObservation Day;
        Walk.LocationMeters = FVector(-4, 0, 16);
        const float Dt = 1.f / Hz;
        auto Step = [&](float YawDegrees) {
            Walk.ViewYawRadians = FMath::DegreesToRadians(FMath::UnwindDegrees(YawDegrees));
            Camera->UpdateOverShoulderCamera(Walk, Day, Dt);
            return FMath::FindDeltaAngleDegrees(Camera->GetComponentRotation().Yaw, YawDegrees - 90.f);
        };
        for (int I = 0; I < Hz; ++I) Step(135.f);
        double Track = 0.;
        for (int I = 1; I <= Hz; ++I)
        {
            const auto Error = FMath::Abs(Step(135.f + I * Dt * 120.f)); // intentional ±180 crossing
            if (I > Hz / 2) Track += Error / (Hz - Hz/2);
        }
        for (int I = 0; I < Hz; ++I) Step(255.f);
        double Time90 = -1., Overshoot = 0., ErrorAt200 = 0.;
        for (int I = 1; I <= Hz*2; ++I)
        {
            const double Error = Step(105.f); // 150-degree flick in the reverse direction
            if (Time90 < 0. && FMath::Abs(Error) <= 15.) Time90 = I * Dt;
            if (I == Hz/5) ErrorAt200 = FMath::Abs(Error);
            Overshoot = FMath::Max(Overshoot, Error);
        }
        TestTrue(TEXT("Steady pan angular lag below 10 degrees"), Track < 10.);
        TestTrue(TEXT("150 degree turn reaches 90% within 420ms, without an instant snap"), Time90 > .15 && Time90 <= .4201);
        TestTrue(TEXT("No significant over-rotation"), Overshoot < 1.);
        AddInfo(FString::Printf(TEXT("ASH_LOOK_TRACKING hz=%d pan_deg_s=120 mean_lag_deg=%.3f flick_deg=150 at200ms_error_deg=%.3f t90_ms=%.2f overshoot_deg=%.3f"),
            Hz, Track, ErrorAt200, 1000.*Time90, Overshoot));
    }
    return true;
}
#endif
