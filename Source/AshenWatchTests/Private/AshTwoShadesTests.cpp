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
#endif
