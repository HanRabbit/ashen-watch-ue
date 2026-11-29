#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "AshTripoShade.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Tests/AutomationEditorCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshNightPatrolTest,"Ashen.Art.NightPatrolContacts",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAshNightPatrolTest::RunTest(const FString&)
{
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap(); if (!World) return false;
    auto* Actor=World->SpawnActor<AActor>(); if (!Actor) return false;
    ON_SCOPE_EXIT { Actor->Destroy(); };
    for (bool Dark:{false,true})
    {
        auto* Shade=NewObject<UAshTripoShade>(Actor);Actor->AddInstanceComponent(Shade);Shade->RegisterComponent();
        if (!TestTrue(TEXT("real skin mounted"),Shade->Bind(Dark,Dark?182:215))) return false;
        FAshGhostObservation G; G.Mode=EAshGhostMode::Patrol; G.Kind=Dark?EAshGhostKind::Wraith:EAshGhostKind::Grey;
        FVector Prev[2]={},FirstWrist{}; int32 Planted[2]={},Best[2]={},SupportFrames=0; double GreyArc=0,MaxLift[2]={};
        constexpr float Dt=1.f/60;
        for (int32 I=0;I<300;++I)
        {
            G.LocationMeters.Z+=.92f*Dt; Shade->Perform(&G,Dt); Shade->RefreshBoneTransforms();
            FVector Foot[2]={Shade->GetSocketLocation(TEXT("L_Foot")),Shade->GetSocketLocation(TEXT("R_Foot"))};
            const FVector Wrist=Shade->GetSocketLocation(TEXT("R_Hand"))-Shade->GetSocketLocation(TEXT("Spine02"));
            if (I==24) FirstWrist=Wrist;
            if (I>24)
            {
                GreyArc=FMath::Max(GreyArc,FVector::Dist(FirstWrist,Wrist));
                bool Support=false;
                for(int J=0;J<2;++J){
                    MaxLift[J]=FMath::Max(MaxLift[J],Foot[J].Z-Foot[1-J].Z);
                    const bool Pin=FVector::Dist(Foot[J],Prev[J])<.20;
                    Planted[J]=Pin?Planted[J]+1:0; Best[J]=FMath::Max(Best[J],Planted[J]); Support|=Pin;
                }
                SupportFrames+=Support;
            }
            Prev[0]=Foot[0];Prev[1]=Foot[1];
        }
        if (Dark)
        {
            TestTrue(FString::Printf(TEXT("world-space support in %d/275 patrol samples"),SupportFrames),SupportFrames>249);
            for (int J=0;J<2;++J)
                TestTrue(FString::Printf(TEXT("foot %d: held %d frames and rose %.2f cm"),J,Best[J],MaxLift[J]),Best[J]>=10 && MaxLift[J]>4.);
            // A yaw change at a standstill must not spin both toes on the ground together.
            G.YawRadians+=FMath::DegreesToRadians(115.f);
            FVector OldToe[2]={}; int Stable=0; bool Landed=false;
            for(int I=0;I<100;++I){
                Shade->Perform(&G,Dt); Shade->RefreshBoneTransforms();
                const FVector Toe[]={Shade->GetSocketLocation(TEXT("L_ToeBase")),Shade->GetSocketLocation(TEXT("R_ToeBase"))};
                if(I) Stable+=FMath::Min(FVector::Dist(Toe[0],OldToe[0]),FVector::Dist(Toe[1],OldToe[1]))<.3;
                OldToe[0]=Toe[0]; OldToe[1]=Toe[1];
                if(I>90) Landed|=FMath::Abs(Toe[0].Z-Toe[1].Z)<2.;
            }
            TestTrue(FString::Printf(TEXT("pivot retains a planted toe %d/99 frames and resettles"),Stable),Stable>=94 && Landed);
        }
        else TestTrue(FString::Printf(TEXT("sailing wrist changes %.2f cm relative to sternum at constant speed"),GreyArc),GreyArc>6.);
    }
    return !HasAnyErrors();
}
#endif
