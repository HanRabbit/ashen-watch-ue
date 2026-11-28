#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "AshGhost.h"
#include "AshLevel.h"
#include "AshTripoShade.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Tests/AutomationEditorCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshGreyHoverTest, "Ashen.Art.TripoGreyHover",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAshGreyHoverTest::RunTest(const FString &)
{
    using M = EAshGhostMode;
    constexpr float Dt = 1.f / 60.f;
    constexpr float HeightCm = 215.f;
    // About a tenth of this rig's height. Check the toes as well as the ankles:
    // ankle height alone can look like clearance even when a toe is on the floor.
    constexpr double MinClearanceCm = 22.0;
    const FName Bones[] = {FName(TEXT("L_Foot")), FName(TEXT("R_Foot")), FName(TEXT("L_ToeBase")),
                           FName(TEXT("R_ToeBase"))};

    UWorld *World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!TestNotNull(TEXT("test world"), World))
        return false;
    AActor *Stage = World->SpawnActor<AActor>();
    if (!TestNotNull(TEXT("shade stage"), Stage))
        return false;
    ON_SCOPE_EXIT { Stage->Destroy(); };

    auto *Shade = NewObject<UAshTripoShade>(Stage);
    Stage->AddInstanceComponent(Shade);
    Shade->RegisterComponent();
    if (!TestTrue(TEXT("grey Tripo cast binds at 215 cm"), Shade->Bind(false, HeightCm)))
        return false;
    for (const FName Bone : Bones)
    {
        if (!TestTrue(FString::Printf(TEXT("Tripo has bone %s"), *Bone.ToString()),
                      Shade->GetBoneIndex(Bone) != INDEX_NONE))
            return false;
    }

    const Ashen::FGhostConfig &Config = Ashen::GetGhostConfig();
    FAshGhostObservation Ghost;
    Ghost.Kind = EAshGhostKind::Grey;
    Ghost.LocationMeters = FVector(-4.0, 0.0, 10.0); // Flat courtyard, clear of stair runs.
    Ghost.WarningSeconds = Config.Grey.Windup;

    auto SamplePhase = [&](const TCHAR *Phase, M Mode, int32 Frames, double Speed = 0.0) {
        Ghost.Mode = Mode;
        const FVector Direction(FMath::Sin(Ghost.YawRadians), 0.0, FMath::Cos(Ghost.YawRadians));
        double LowestCm[UE_ARRAY_COUNT(Bones)] = {};
        int32 LowestFrame[UE_ARRAY_COUNT(Bones)] = {};
        int32 VisibleFrames = 0;
        for (int32 Frame = 0; Frame < Frames; ++Frame)
        {
            Ghost.ModeSeconds = Frame * Dt;
            Ghost.LocationMeters += Direction * (Speed * Dt);
            const auto Support = Ashen::SupportY(Ghost.LocationMeters.X, Ghost.LocationMeters.Z,
                                                  Ghost.LocationMeters.Y);
            if (!TestTrue(FString::Printf(TEXT("%s frame %d: sim has support"), Phase, Frame), Support.IsSet()))
                return;
            Ghost.LocationMeters.Y = Support.GetValue().Y;
            Ghost.Opacity = Mode == M::Dissolve ? FMath::Max(0.0, 1.0 - Ghost.ModeSeconds / Config.DissolveSecs)
                                               : 1.0;
            Shade->Perform(&Ghost, Dt);
            // The last, nearly transparent dissolve frames may be culled. All other
            // frames must render and must contribute to the clearance check.
            if (Ghost.Opacity <= .01f)
                continue;
            if (!TestTrue(FString::Printf(TEXT("%s frame %d: grey is visible"), Phase, Frame), Shade->IsVisible()))
                return;
            // Perform marks the pose dirty; publish it before reading bone sockets
            // since the automation drives frames without ticking the editor world.
            Shade->RefreshBoneTransforms();
            const double SupportCm = AshCharactersSimToWorld(Ghost.LocationMeters).Z;
            if (Frame == 0 && (Mode == M::Idle || Mode == M::Patrol))
            {
                TestTrue(FString::Printf(TEXT("%s: grey is over its sim position"), Phase),
                         FVector::Dist2D(Shade->GetComponentLocation(),
                                         AshCharactersSimToWorld(Ghost.LocationMeters)) < 1.0);
            }
            for (int32 I = 0; I < UE_ARRAY_COUNT(Bones); ++I)
            {
                const double ClearanceCm = Shade->GetSocketLocation(Bones[I]).Z - SupportCm;
                if (!TestTrue(FString::Printf(TEXT("%s frame %d: %s clearance is finite"), Phase, Frame,
                                              *Bones[I].ToString()), FMath::IsFinite(ClearanceCm)))
                    return;
                if (VisibleFrames == 0 || ClearanceCm < LowestCm[I])
                {
                    LowestCm[I] = ClearanceCm;
                    LowestFrame[I] = Frame;
                }
            }
            ++VisibleFrames;
        }
        if (!TestTrue(FString::Printf(TEXT("%s: sampled visible frames"), Phase), VisibleFrames > 0))
            return;
        for (int32 I = 0; I < UE_ARRAY_COUNT(Bones); ++I)
        {
            TestTrue(FString::Printf(TEXT("%s: %s minimum clearance %.2f cm at frame %d (must exceed %.0f cm)"),
                                     Phase, *Bones[I].ToString(), LowestCm[I], LowestFrame[I], MinClearanceCm),
                     LowestCm[I] > MinClearanceCm);
        }
    };
    auto FramesFor = [&](double Seconds) { return FMath::RoundToInt(Seconds / Dt); };

    SamplePhase(TEXT("stationary"), M::Idle, 120);
    SamplePhase(TEXT("constant-speed patrol"), M::Patrol, 180, Config.Grey.PatrolSpeed);
    Ghost.YawRadians += PI * .60f;
    SamplePhase(TEXT("turn in place"), M::Patrol, 60);
    SamplePhase(TEXT("patrol after turn"), M::Patrol, 90, Config.Grey.PatrolSpeed);
    SamplePhase(TEXT("abrupt stop in patrol"), M::Patrol, 60);
    SamplePhase(TEXT("Windup"), M::Windup, FramesFor(Config.Grey.Windup) + 1);
    SamplePhase(TEXT("Recover"), M::Recover, FramesFor(Config.Grey.Recover));
    SamplePhase(TEXT("Recoil"), M::Recoil, FramesFor(Config.RepelDuration));
    SamplePhase(TEXT("Flee"), M::Flee, 60, Config.Grey.ChaseSpeed);

    // Jump while visible to the raised F1 floor (+45 cm), beyond the snap distance.
    Ghost.LocationMeters = FVector(18.0, 0.45, 15.0);
    SamplePhase(TEXT("visible teleport"), M::Patrol, 60, Config.Grey.PatrolSpeed);
    SamplePhase(TEXT("Dissolve"), M::Dissolve, FramesFor(Config.DissolveSecs));
    Ghost.Opacity = 0.f;
    Ghost.ModeSeconds = Config.DissolveSecs;
    Shade->Perform(&Ghost, Dt);
    TestFalse(TEXT("zero-opacity dissolve hides grey"), Shade->IsVisible());
    Ghost.Mode = M::Gone;
    Ghost.bVisible = false;
    Shade->Perform(&Ghost, Dt);
    TestFalse(TEXT("Gone keeps grey hidden"), Shade->IsVisible());

    Ghost.bVisible = true;
    Ghost.LocationMeters = FVector(-4.0, 0.0, 10.0);
    Ghost.YawRadians = 0.f;
    SamplePhase(TEXT("reappearance"), M::Patrol, 60);
    // During a sustained glide the two ankles may drift together but must not
    // alternate fore/aft as in a walk cycle. Measure relative feet, not root travel.
    Ghost.Mode=M::Patrol;
    double Lo=TNumericLimits<double>::Max(), Hi=-Lo;
    for (int32 I=0; I<240; ++I) {
        Ghost.LocationMeters.Z+=1.35*Dt;
        Shade->Perform(&Ghost,Dt); Shade->RefreshBoneTransforms();
        if (I>=90) {
            const double Split=Shade->GetSocketLocation(Bones[0]).Y-Shade->GetSocketLocation(Bones[1]).Y;
            Lo=FMath::Min(Lo,Split); Hi=FMath::Max(Hi,Split);
        }
    }
    TestTrue(TEXT("constant speed is not an alternating stride"),Hi-Lo<10.);
    return !HasAnyErrors();
}
#endif
