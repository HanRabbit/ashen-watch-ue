#include "AshChoirBanner.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"

void AshMountChoirBanner(UWorld& World)
{
    if (FParse::Param(FCommandLine::Get(),TEXT("AshIsolatedTest")) &&
        FParse::Param(FCommandLine::Get(),TEXT("AshReviewWithoutBanner"))) return;
    auto* Cloth = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/ThreePlayable/CinematicDressing/SM_DawnBanner.SM_DawnBanner"));
    if (!Cloth || !Cloth->GetMaterial(0)) return;
    const FBox B = Cloth->GetBoundingBox();
    if (!B.IsValid || B.GetSize().Z < 1.) return;
    // The authored pole, hem, fibres and embroidery are one unique opaque PBR mesh.
    // The back of the upright touches the east wall. Measured ray hits across its
    // entire footprint are x=30.50 m on architecture_6, not a door/window opening.
    // GLB +Z is the embroidered face, i.e. UE +Y, rotated toward the nave (-X).
    constexpr double Wall = 3050., CentreY = -1620., Bottom = 172., Height = 228.;
    const double Scale = Height / B.GetSize().Z;
    const FTransform Xf(FRotator(0,90,0), FVector(Wall + .35 + B.Min.Y * Scale,
        CentreY - B.GetCenter().X * Scale, Bottom - B.Min.Z * Scale), FVector(Scale));
    FActorSpawnParameters P; P.ObjectFlags |= RF_Transient; P.bDeferConstruction = true;
    P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* A = World.SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Xf, P);
    if (!A) return;
    auto* C = A->GetStaticMeshComponent();
    if (!C->SetStaticMesh(Cloth)) { A->Destroy(); return; }
    C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetGenerateOverlapEvents(false);
    C->SetCanEverAffectNavigation(false); C->SetReceivesDecals(false); C->SetCastShadow(true);
    A->Tags.Add(TEXT("AshChoirDawnBanner")); A->FinishSpawning(Xf);
    UE_LOG(LogTemp, Display, TEXT("ASH_CHOIR_BANNER_MOUNTED lod0=%d height_cm=%.1f wall_x_cm=%.1f"), Cloth->GetNumTriangles(0), C->Bounds.BoxExtent.Z * 2., Wall);
}
