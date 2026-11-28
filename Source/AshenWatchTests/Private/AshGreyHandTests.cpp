#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "AshTripoShade.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Tests/AutomationEditorCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshGreyHandTest,"Ashen.Art.TripoGreyHandArticulation",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAshGreyHandTest::RunTest(const FString&)
{
    UWorld* W=FAutomationEditorCommonUtils::CreateNewMap();
    if(!TestNotNull(TEXT("test world"),W)) return false;
    AActor* Actor=W->SpawnActor<AActor>(); if(!Actor) return false;
    ON_SCOPE_EXIT {Actor->Destroy();};
    auto* S=NewObject<UAshTripoShade>(Actor); Actor->AddInstanceComponent(S); S->RegisterComponent();
    if(!TestTrue(TEXT("weighted Tripo variant binds"),S->Bind(false,215))) return false;
    const auto& Sk=S->GetSkinnedAsset()->GetRefSkeleton();
    auto Flex=[&](FName Bone){
        const int I=Sk.FindBoneIndex(Bone); if(I<0) return -1000.;
        const FQuat Child=S->GetSocketTransform(Bone,RTS_Component).GetRotation();
        const FQuat Parent=S->GetSocketTransform(Sk.GetBoneName(Sk.GetParentIndex(I)),RTS_Component).GetRotation();
        return FMath::RadiansToDegrees((Parent.Inverse()*Child).AngularDistance(Sk.GetRefBonePose()[I].GetRotation()));
    };
    using M=EAshGhostMode;FAshGhostObservation G;G.Kind=EAshGhostKind::Grey;G.WarningSeconds=1.2f;
    double PeakWrist=0.;
    auto Sample=[&](M Mode,int Count){G.Mode=Mode; for(int I=0;I<Count;++I){G.ModeSeconds=I/60.f;
        S->Perform(&G,1.f/60);S->RefreshBoneTransforms();PeakWrist=FMath::Max3(PeakWrist,Flex(TEXT("L_Hand")),Flex(TEXT("R_Hand")));}};
    Sample(M::Patrol,72);
    const double Idle=Flex(TEXT("R_Index01")),Little=Flex(TEXT("R_Little01"));
    TestTrue(TEXT("ulnar side rests curled rather than a flat mitten"),Idle>5. && Little>Idle+8.);
    Sample(M::Windup,75);const double Draw=Flex(TEXT("R_Index01")),Tip=Flex(TEXT("R_Ring02"));
    TestTrue(TEXT("leading knuckles and distal joints close on the draw"),Draw>Idle+13. && Tip>30.);
    TestTrue(TEXT("other hand is not a mirror cast"),Draw>Flex(TEXT("L_Index01"))+11.);
    const FVector R=S->GetSocketLocation(TEXT("R_Hand")), Chest=S->GetSocketLocation(TEXT("Spine02"));
    TestTrue(FString::Printf(TEXT("draw stays ahead of chest; wrist clearance %.1f cm"),Chest.Y-R.Y), Chest.Y-R.Y>14.);
    Sample(M::Recover,13);
    TestTrue(TEXT("lead index unfurls by release; not frozen in the grip"),Flex(TEXT("R_Index01"))<Draw-9.);
    Sample(M::Recoil,25);Sample(M::Flee,30);Sample(M::Patrol,90);
    TestTrue(TEXT("hand relaxes after threat"),FMath::Abs(Flex(TEXT("R_Index01"))-Idle)<2.);
    // Windup may be interrupted at any frame by a real raised lantern. Check the actual
    // local pose and the striking wrist position across the boundary, not just its target.
    Sample(M::Windup,49);const FVector Before=S->GetSocketLocation(TEXT("R_Hand"));
    const double BeforeFlex=Flex(TEXT("R_Middle02"));Sample(M::Recoil,1);
    const double WristStep=FVector::Dist(Before,S->GetSocketLocation(TEXT("R_Hand"))),FingerStep=FMath::Abs(BeforeFlex-Flex(TEXT("R_Middle02")));
    TestTrue(FString::Printf(TEXT("early recoil has no one-frame wrist or fingertip pop: %.2f cm / %.2f deg"),WristStep,FingerStep),WristStep<9. && FingerStep<5.);
    TestTrue(FString::Printf(TEXT("flexion stays at the wrist, twist in the sleeve: %.1f deg"),PeakWrist),PeakWrist<18.);
    return !HasAnyErrors();
}
#endif
