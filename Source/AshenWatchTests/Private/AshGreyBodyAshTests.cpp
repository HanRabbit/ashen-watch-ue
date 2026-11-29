#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "AshAtmosphereVfxComponent.h"
#include "AshGhost.h"
#include "AshTripoShade.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/Material.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Tests/AutomationEditorCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshGreyBodyAshTest, "Ashen.Art.TripoGreyBodyAsh",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshGreyBodyAshTest::RunTest(const FString &)
{
    UWorld *World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!TestNotNull(TEXT("test world"), World))
        return false;
    AActor *Stage = World->SpawnActor<AActor>();
    if (!TestNotNull(TEXT("shade stage"), Stage))
        return false;
    ON_SCOPE_EXIT { Stage->Destroy(); };

    auto MakeShade = [&](bool bDark)
    {
        auto *Shade = NewObject<UAshTripoShade>(Stage);
        Stage->AddInstanceComponent(Shade);
        Shade->RegisterComponent();
        return Shade->Bind(bDark, bDark ? 182.f : 215.f) ? Shade : nullptr;
    };
    auto *Grey = MakeShade(false);
    auto *Black = MakeShade(true);
    if (!TestNotNull(TEXT("Grey binds existing Tripo Hands"), Grey) ||
        !TestNotNull(TEXT("Black binds its unmodified rig"), Black))
        return false;

    TestEqual(TEXT("Grey binds the generated graphite finish"), Grey->GetMaterial(0)->GetMaterial()->GetFName(),
              FName(TEXT("M_TripoGreyGraphite")));
    TestEqual(TEXT("Black still binds Vigil"), Black->GetMaterial(0)->GetMaterial()->GetFName(),
              FName(TEXT("M_TripoVigil")));

    auto *Vfx = NewObject<UAshAtmosphereVfxComponent>(Stage);
    Stage->AddInstanceComponent(Vfx);
    Vfx->RegisterComponent();
    Vfx->BuildGreyBodyAsh();
    if (!TestNotNull(TEXT("single fog volume for torso and wake"), Vfx->GreyAshBody.Get())) return false;
    TestFalse(TEXT("fog is hidden before a valid pose"), Vfx->GreyAshBody->IsVisible());
    constexpr float Dt = 1.f / 60.f;
    FAshGhostObservation Ghost;
    Ghost.LocationMeters = FVector(-4, 0, 10);
    Ghost.bVisible = true;
    FAshGreyAshPose Pose;
    TestFalse(TEXT("untracked Grey cannot emit"), Grey->SampleGreyAshPose(Pose));
    Black->Perform(&Ghost, Dt);
    TestFalse(TEXT("Black cannot emit Grey ash even if accidentally passed to this path"),
              Black->SampleGreyAshPose(Pose));
    Vfx->Ghosts[0].bValid = true;
    Vfx->Ghosts[0].Beat = int32(Ashen::EGhostMode::Patrol);
    Vfx->LiveSkins[0] = Grey;
    const auto Tick = [&]()
    {
        Grey->Perform(&Ghost, Dt);
        return Vfx->UpdateGreyBodyAsh(Dt);
    };
    TestTrue(TEXT("Grey selects new ambient ash path"), Tick());
    for (int32 Frame = 0; Frame < 72; ++Frame)
        Tick();
    if (!TestTrue(TEXT("Grey has a posed birth frame"), Grey->SampleGreyAshPose(Pose)))
        return false;
    TestTrue(TEXT("the birth frame covers the suspended rig"), Pose.Head.Z > Pose.Chest.Z &&
             Pose.Chest.Z > Pose.Pelvis.Z && Pose.Pelvis.Z > Pose.Feet.Z);
    TestTrue(TEXT("body air follows the rig"), Vfx->GreyAshBody->IsVisible() &&
             FVector::Dist(Vfx->GreyAshBody->GetComponentLocation(), FMath::Lerp(Pose.Pelvis, Pose.Chest, .52)) < 1.2);
    TestEqual(TEXT("ambient ash emits no individual particles"), Vfx->GetShadeParticleCount(), 0);
    const FVector Before = Vfx->GreyWakeCenter;
    Ghost.LocationMeters.X += .45;
    Tick();
    const double Distance = FVector::Distance(Vfx->GreyWakeCenter, Before);
    TestTrue(TEXT("wake drifts rather than sticking to the robe"), Distance > .1 && Distance < 15.);
    Ghost.LocationMeters.X += 5.;
    Tick();
    if (!Grey->SampleGreyAshPose(Pose)) return false;
    const FVector Reset = FMath::Lerp(Pose.Feet, Pose.Pelvis, .70) - Pose.Forward * (30. * Pose.Scale);
    TestTrue(TEXT("reposition never bridges two rooms"), Vfx->GreyWakeCenter.Equals(Reset, .1));
    Ghost.bVisible = false;
    TestFalse(TEXT("absent Grey carries no air"), Tick());
    TestFalse(TEXT("hidden body"), Vfx->GreyAshBody->IsVisible());
    TestFalse(TEXT("hidden wake clears pose history"), Vfx->bGreyAshHadPose);
    return true;
}
#endif
