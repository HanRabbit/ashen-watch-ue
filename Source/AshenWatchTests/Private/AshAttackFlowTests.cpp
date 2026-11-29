#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "AshGhost.h"
#include "AshTripoShade.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Tests/AutomationEditorCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshRecoveryMotion,"Ashen.Art.FullAttackRecovery",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAshRecoveryMotion::RunTest(const FString&)
{
    auto* World=FAutomationEditorCommonUtils::CreateNewMap(); if (!World) return false;
    auto* Stage=World->SpawnActor<AActor>(); if (!Stage) return false;
    ON_SCOPE_EXIT { Stage->Destroy(); };
    using M=EAshGhostMode; constexpr float Dt=1.f/60;
    for (bool Dark:{false,true})
    {
        auto* Skin=NewObject<UAshTripoShade>(Stage);Stage->AddInstanceComponent(Skin);Skin->RegisterComponent();
        if (!TestTrue(TEXT("bind Tripo cast"),Skin->Bind(Dark,Dark?182:215))) return false;
        const auto& Config=Dark?Ashen::GetGhostConfig().Wraith:Ashen::GetGhostConfig().Grey;
        FAshGhostObservation G; G.Kind=Dark?EAshGhostKind::Wraith:EAshGhostKind::Grey;
        G.WarningSeconds=Config.Windup;G.RecoverySeconds=Config.Recover;
        auto Tick=[&](M Mode,float T){ G.Mode=Mode; G.ModeSeconds=T; Skin->Perform(&G,Dt); Skin->RefreshBoneTransforms();};
        for (int I=0;I<60;++I) Tick(M::Patrol,I*Dt);
        for (int I=0;I<=FMath::RoundToInt(Config.Windup/Dt);++I) Tick(M::Windup,I*Dt);
        FVector Previous[2]={}, Mid[2]={}; float Arc[2]={};
        // Keep the actor fixed. Check the entire latter half relative to its chest: neither
        // actual pursuit nor a bob on the root can pass this check with two inert arms.
        for (int I=0; I<=FMath::RoundToInt(Config.Recover/Dt); ++I){
            const float T=I*Dt; Tick(M::Recover,T);
            FVector Hand[2]; Skin->HandAnchors(Hand[0],Hand[1]); FVector Chest; Skin->ChestAnchor(Chest);
            for(int J=0;J<2;++J){Hand[J]-=Chest;
                if(T>=Config.Recover*.5 && I>0) Arc[J]+=FVector::Dist(Previous[J],Hand[J]);
                if(T<Config.Recover*.5) Mid[J]=Hand[J];
                Previous[J]=Hand[J];}
        }
        const TCHAR* Label=Dark?TEXT("black"):TEXT("grey");
        TestTrue(FString::Printf(TEXT("%s late recovery: left/right wrist travel %.1f/%.1f cm"),Label,Arc[0],Arc[1]),FMath::Min(Arc[0],Arc[1])>10.f);
        TestTrue(TEXT("recovery ends in a new guard, not a hand tremor"),FVector::Dist(Mid[0],Previous[0])+FVector::Dist(Mid[1],Previous[1])>12.);
    }
    return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshRecoveryFooting,"AshenSim.Ghost.RecoveryFooting",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAshRecoveryFooting::RunTest(const FString&)
{
    using namespace Ashen;
    for (auto Kind:{EGhostKind::Grey,EGhostKind::Wraith}) for (bool Retreat:{false,true})
    {
        const auto& C=Kind==EGhostKind::Grey?GetGhostConfig().Grey:GetGhostConfig().Wraith;
        FGhostWorld W; W.Ghosts.Add(CreateGhostState(Kind)); auto& G=W.Ghosts[0];
        G.Mode=EGhostMode::Recover; G.X=0.;G.Z=20.;G.Y=0.;G.Floor=EFloor::F1;G.Yaw=0.;
        FWalker P;P.Floor=EFloor::F1;P.Y=0.;P.X=Retreat?3.4:1.2;P.Z=20.;
        FDayState D;D.Phase=EDayPhase::Night; D.Health=100.;D.HasLantern=D.LanternOn=true;D.LanternOil=60.;
        constexpr double Dt=1./60; int Frames=0;
        while(G.Mode==EGhostMode::Recover && Frames<150){D.NightT+=Dt;UpdateGhosts(W,D,P,Dt);++Frames;}
        TestTrue(TEXT("still cannot reattack before actual recovery expires"),Frames*Dt>=C.Recover && Frames*Dt<C.Recover+.03 && !W.Attack.bHasHolder && D.Health==100.);
        TestTrue(TEXT("reacquires a visible target during recovery"),G.Yaw>1.3);
        TestTrue(FString::Printf(TEXT("recovery follows a retreat, not a target already in reach: %.2fm"),G.X),Retreat?(G.X>.40 && P.X-G.X>=C.AttackRange+.39):FMath::Abs(G.X)<.001);
    }
    return !HasAnyErrors();
}
#endif
