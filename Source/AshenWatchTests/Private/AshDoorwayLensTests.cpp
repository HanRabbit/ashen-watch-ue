#include "AshCharactersCameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshDoorwayLens, "Ashen.Presentation.Camera.DoorwayLens", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAshDoorwayLens::RunTest(const FString&)
{
    auto* Asset=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/ThreePlayable/Doors/StaticMeshes/SM_AW_Door_gatehouse"));
    if (!TestNotNull(TEXT("Actual hinge-local oak and iron geometry"),Asset)) return false;
    auto* Leaf=NewObject<UStaticMeshComponent>(); Leaf->SetStaticMesh(Asset);
    const FBox LeafBounds=Asset->GetBoundingBox(); int Samples=0,Bad=0; double MaxFreeBoom=0., WorstClearance=1000.;
    for (const int Hz : {30,60,120}) for (const double X : {-.43,0.,.43}) for (const int Direction : {1,-1})
    {
        auto* Cam=NewObject<UAshCharactersCameraComponent>();Cam->RegisterDoorLeaf(Leaf);
        FAshCharactersWalkState Walk; FAshCharactersDayObservation Day; Day.bGatehouseDoorOpen=true;
        for (int I=0; I<Hz*3;++I)
        {
            const double T=double(I)/Hz;
            Walk.LocationMeters=FVector(X,0.,Direction>0 ? -2.+2.6*T : 3.8-2.3*T);
            Walk.ViewYawRadians=(Direction<0 ? PI : 0.)+.31*FMath::Sin(3.*T);
            Walk.ViewPitchRadians=.42*FMath::Sin(4.*T); Walk.SpeedMetersPerSecond=Direction>0 ? 2.6f : 2.3f;
            // The game bit is already open while the physical leaf is still swinging.
            Leaf->SetWorldLocationAndRotation(FVector(-80,-25,0),FRotator(0,-94.5*(1.-FMath::Exp(-3.2*T)),0));
            Cam->UpdateOverShoulderCamera(Walk,Day,1.f/Hz);
            const FVector Eye=Cam->GetComponentLocation(); const FRotator Aim=Cam->GetComponentRotation();
            const double Half=10.*FMath::Tan(FMath::DegreesToRadians(Cam->FieldOfView*.5));
            for (const FVector& F : {FVector::ZeroVector,FVector(10,Half,Half*9/16),FVector(10,-Half,Half*9/16),FVector(10,Half,-Half*9/16),FVector(10,-Half,-Half*9/16)})
            {
                const FVector P=Eye+Aim.RotateVector(F), Local=Leaf->GetComponentTransform().InverseTransformPosition(P);
                WorstClearance=FMath::Min(WorstClearance,FMath::Sqrt(LeafBounds.ComputeSquaredDistanceToPoint(Local)));
                const bool InJamb=FMath::Abs(P.Y+25)<25 && P.Z>10 && P.Z<395 && (FMath::Abs(P.X)>80 || P.Z>266);
                if (InJamb || LeafBounds.IsInside(Local)) ++Bad;
            }
            ++Samples;
            if (T>2.75 && Direction>0 && X==0.) MaxFreeBoom=FMath::Max(MaxFreeBoom,double(Cam->GetLastBoomDistanceM()));
        }
    }
    AddInfo(FString::Printf(TEXT("ASH_DOORWAY_LENS samples=%d volume_points=%d intrusions=%d minimum_leaf_clearance_cm=%.3f outside_boom_m=%.3f"),Samples,5*Samples,Bad,WorstClearance,MaxFreeBoom));
    TestEqual(TEXT("Eye and all four near corners clear the jamb and actual rotating leaf"),Bad,0);
    TestTrue(TEXT("Restore the shoulder shot outside, not permanent first person"),MaxFreeBoom>2.8);
    return true;
}
#endif
