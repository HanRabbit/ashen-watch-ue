#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "AshTripoShade.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Engine/World.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshTwoShadesPoseTest, "Ashen.Art.TripoShadePerformance",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAshTwoShadesPoseTest::RunTest(const FString &)
{
    UWorld *World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!TestNotNull(TEXT("test world"), World))
        return false;
    auto *Stage = World->SpawnActor<AActor>();
    FVector Wrists[2];
    for (int I = 0; I < 2; ++I)
    {
        auto *S = NewObject<UAshTripoShade>(Stage);
        Stage->AddInstanceComponent(S);
        S->RegisterComponent();
        if (!TestTrue(TEXT("Tripo cast binds"), S->Bind(I != 0, I ? 182 : 215)))
            return false;
        TestTrue(TEXT("actual displayed geometry is the Tripo skeletal export"),
                 S->GetSkinnedAsset()->GetPathName().Contains(I ? TEXT("TripoAshWraith/tripo-ash-wraith") : TEXT("TwoShades/GreyHands/SK_TripoGreyHands")));
        FAshGhostObservation G;
        G.Kind = I ? EAshGhostKind::Wraith : EAshGhostKind::Grey;
        G.Mode = EAshGhostMode::Patrol;
        G.WarningSeconds = 1.2;
        for (int J = 0; J < 36; ++J)
        {
            G.LocationMeters.Z += .024;
            S->Perform(&G, 1.f / 60);
        }
        FVector L, R;
        S->HandAnchors(L, R);
        auto ToLocal = [&](FVector V) { return S->GetComponentTransform().InverseTransformPositionNoScale(V); };
        const FVector AtRest = ToLocal(I ? L : R);
        const auto Before = S->GetComponentRotation();
        G.YawRadians += PI * .60f;
        S->Perform(&G, 1.f / 60);
        TestTrue(TEXT("108 degree turn does not snap on a frame"),
                 FMath::Abs(FRotator::NormalizeAxis(S->GetComponentRotation().Yaw - Before.Yaw)) < 8);
        G.Mode = EAshGhostMode::Windup;
        for (int J = 0; J <= 72; ++J)
        {
            G.ModeSeconds = J / 60.f;
            S->Perform(&G, 1.f / 60);
        }
        TestTrue(TEXT("root arrives at the new heading"),
                 FMath::Abs(FMath::Abs(FRotator::NormalizeAxis(S->GetComponentRotation().Yaw - Before.Yaw)) -
                            108) < 2);
        S->HandAnchors(L, R);
        Wrists[I] = ToLocal(I ? L : R);
        TestTrue(TEXT("warning moves the lead wrist relative to torso, not just world root"),
                 FVector::Dist(AtRest, Wrists[I]) > 24);
        G.Mode = EAshGhostMode::Recover;
        for (int J = 0; J < 8; ++J)
        {
            G.ModeSeconds = J / 60.f;
            S->Perform(&G, 1.f / 60);
        }
        S->HandAnchors(L, R);
        const double Excursion=FVector::Dist(ToLocal(I ? L : R),Wrists[I]);
        TestTrue(FString::Printf(TEXT("%s release moves wrist beyond held windup (%.2f cm)"),I?TEXT("black"):TEXT("grey"),Excursion),Excursion>30);
        G.Mode = EAshGhostMode::Gone;
        S->Perform(&G, 1.f / 60);
        TestFalse(TEXT("no visible leftover ghost or hand emitter"), S->IsVisible() || S->HandAnchors(L, R));
    }
    TestTrue(TEXT("separate posture silhouettes"), FVector::Dist(Wrists[0], Wrists[1]) > 30);
    Stage->Destroy();
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshTripoShadeContinuityTest, "Ashen.Art.TripoShadeContinuity",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAshTripoShadeContinuityTest::RunTest(const FString &)
{
    using M = EAshGhostMode;
    UWorld *World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!TestNotNull(TEXT("test world"), World))
        return false;
    auto *Stage = World->SpawnActor<AActor>();
    constexpr float Dt = 1.f / 60.f;
    for (const bool Dark : {false, true})
    {
        const auto SpawnShade = [&]() {
            auto *Shade = NewObject<UAshTripoShade>(Stage);
            Stage->AddInstanceComponent(Shade);
            Shade->RegisterComponent();
            return Shade;
        };
        UAshTripoShade *S = SpawnShade();
        UAshTripoShade *Fast = SpawnShade();
        if (!TestTrue(TEXT("Tripo cast binds for both frame rates"),
                      S->Bind(Dark, Dark ? 182.f : 215.f) && Fast->Bind(Dark, Dark ? 182.f : 215.f)))
            break;
        FAshGhostObservation G;
        G.Kind = Dark ? EAshGhostKind::Wraith : EAshGhostKind::Grey;
        S->Perform(&G, 0.f);
        Fast->Perform(&G, 0.f);
        const auto Yaw = [](const UAshTripoShade* Shade) { return float(Shade->GetComponentRotation().Yaw); };
        const auto Delta = [](float A, float B) { return FMath::FindDeltaAngleDegrees(A, B); };
        const float InitialYaw = Yaw(S);
        G.YawRadians = 1.8f;
        S->Perform(&G, Dt);
        const float FirstTurn = Delta(InitialYaw, Yaw(S));
        TestTrue(TEXT("turn starts with acceleration, not an immediate maximum angular speed"),
                 FMath::Abs(FirstTurn) > .1f && FMath::Abs(FirstTurn) < 1.5f);
        for (int32 I = 1; I < 12; ++I)
            S->Perform(&G, Dt);
        for (int32 I = 0; I < 24; ++I)
            Fast->Perform(&G, .5f * Dt);
        TestTrue(TEXT("heading is close at 60 and 120 fps"), FMath::Abs(Delta(Yaw(S), Yaw(Fast))) < 3.f);

        G.Mode = M::Windup;
        G.WarningSeconds = 1.2f;
        G.YawRadians = -1.3f;
        const float BeforeReverse = Yaw(S);
        S->Perform(&G, Dt);
        TestTrue(TEXT("retargeting during the draw does not reverse a moving body in one frame"),
                 Delta(BeforeReverse, Yaw(S)) * FirstTurn > 0.f);
        for (int32 I = 1; I <= 30; ++I)
        {
            G.ModeSeconds = I * Dt;
            S->Perform(&G, Dt);
        }
        const auto LeadWrist = [&]() {
            FVector L = FVector::ZeroVector, R = FVector::ZeroVector;
            TestTrue(TEXT("live pose publishes wrist anchors"), S->HandAnchors(L, R));
            return S->GetComponentTransform().InverseTransformPositionNoScale(Dark ? L : R);
        };
        const FVector PartialDraw = LeadWrist();
        G.Mode = M::Recover;
        G.ModeSeconds = 0.f;
        S->Perform(&G, Dt);
        TestTrue(TEXT("early Recover carries the partial draw into the strike without a pose jump"),
                 FVector::Dist(PartialDraw, LeadWrist()) < 6.f);
        for (int32 I = 1; I <= 10; ++I)
        {
            G.ModeSeconds = I * Dt;
            S->Perform(&G, Dt);
        }
        const FVector Extension = LeadWrist();
        TestTrue(TEXT("the leading wrist continues into a distinct strike"), FVector::Dist(PartialDraw, Extension) > 19.f);
        G.Mode = M::Recoil;
        G.ModeSeconds = 0.f;
        S->Perform(&G, Dt);
        TestTrue(TEXT("recoil can interrupt the strike without snapping the wrist"),
                 FVector::Dist(Extension, LeadWrist()) < 12.f);

        // Held RMB resets the sim timer every tick; the hand must still travel from
        // catching the flash into a second silhouette, with no second attack cue.
        for (int I=0; I<19; ++I) S->Perform(&G,Dt);
        const FVector Shield=LeadWrist(); double PeakStep=0.; FVector Prev=Shield;
        for (int I=0; I<85; ++I) {
            S->Perform(&G,Dt); const FVector Now=LeadWrist();
            PeakStep=FMath::Max(PeakStep,FVector::Dist(Prev,Now)); Prev=Now;
        }
        const double Unfold=FVector::Dist(Shield,Prev);
        TestTrue(FString::Printf(TEXT("held light %s: second silhouette %.2f cm, largest step %.2f"),
                 Dark?TEXT("grounded"):TEXT("airborne"),Unfold,PeakStep), Unfold>13. && PeakStep<6.);

        S->Perform(nullptr, 0.f);
        G.Mode = M::Idle;
        G.YawRadians = 0.f;
        S->Perform(&G, 0.f);
        TestTrue(TEXT("reappearing snaps to observed heading without residual turn"),
                 FMath::Abs(Delta(Yaw(S), InitialYaw)) < .1f);
        S->Perform(&G, Dt);
        TestTrue(TEXT("first tick after reappearing has no old angular velocity"),
                 FMath::Abs(Delta(Yaw(S), InitialYaw)) < .1f);

        // Teleport for setup, then cross +180/-180 in the observed world heading.
        G.LocationMeters.X += 2.f;
        G.YawRadians = FMath::DegreesToRadians(269.f);
        S->Perform(&G, Dt);
        const float WrapStart = Yaw(S);
        G.YawRadians = FMath::DegreesToRadians(-89.f);
        for (int32 I = 0; I < 36; ++I)
            S->Perform(&G, Dt);
        TestTrue(TEXT("heading takes the short path across the yaw seam"),
                 FMath::Abs(Delta(WrapStart, Yaw(S)) - 2.f) < .25f);
    }
    Stage->Destroy();
    return !HasAnyErrors();
}
#endif
