#include "AshChapelCarving.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"

void AshMountChapelCarving(UWorld &World)
{
    UStaticMesh *Mesh = LoadObject<UStaticMesh>(
        nullptr, TEXT("/Game/ThreePlayable/CinematicRelief/SM_BellKeeper.SM_BellKeeper"));
    if (!Mesh || !Mesh->GetMaterial(0))
    {
        UE_LOG(LogTemp, Warning, TEXT("AshChapelCarving: missing relief mesh/material; wall unchanged"));
        return;
    }
    const FBox Box = Mesh->GetBoundingBox();
    if (!Box.IsValid || Box.GetSize().Z < 1.)
        return;
    // Source faces local +Y. After yaw +90 its planar back (minimum Y)
    // touches the west wall (court side X=1300) without coincident faces.
    constexpr double WallX = 1300., MidY = -1475., BottomZ = 155., Height = 110.;
    const double Scale = Height / Box.GetSize().Z;
    const FVector Location(WallX - .1 + Box.Min.Y * Scale, MidY - Box.GetCenter().X * Scale,
                           BottomZ - Box.Min.Z * Scale);
    const FTransform Placement(FRotator(0, 90, 0), Location, FVector(Scale));
    FActorSpawnParameters P;
    P.ObjectFlags |= RF_Transient;
    P.bDeferConstruction = true;
    P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AStaticMeshActor *Actor =
        World.SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Placement, P);
    if (!Actor)
        return;
    UStaticMeshComponent *C = Actor->GetStaticMeshComponent();
    C->SetStaticMesh(Mesh);
    C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    C->SetGenerateOverlapEvents(false);
    C->SetCanEverAffectNavigation(false);
    Actor->Tags.Add(TEXT("AshChapelBellKeeper"));
    Actor->FinishSpawning(Placement);
    UE_LOG(LogTemp, Display,
           TEXT("ASH_CHAPEL_RELIEF_MOUNTED lod0=%d height_cm=%.1f center=%s collision=none"),
           Mesh->GetNumTriangles(0), C->Bounds.BoxExtent.Z * 2., *C->Bounds.Origin.ToString());
}
