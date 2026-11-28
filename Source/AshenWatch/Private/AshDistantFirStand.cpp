#include "AshDistantFirStand.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"

UInstancedStaticMeshComponent* AshMountStormFirStand(AActor& Owner, USceneComponent& Parent,
    UStaticMesh* Mesh, const TArray<FTransform>& WorldTrees, TBitArray<>& Mask)
{
    Mask.Empty();
    if (!Mesh || Mesh->GetStaticMaterials().IsEmpty() || !Mesh->GetMaterial(0)) return nullptr;
    const FBox B = Mesh->GetBoundingBox();
    if (!B.IsValid || B.GetSize().Z < 1.0) return nullptr;
    // The legacy scene uses a unit-height glTF spruce, with the planted trunk at local zero
    // and its apex at +100 cm. Keep its pitch, individual yaw, XY breadth and ground point.
    const FVector Base(B.GetCenter().X, B.GetCenter().Y, B.Min.Z);
    TArray<FTransform> Instances;
    TBitArray<> Picked(false, WorldTrees.Num());
    for (int32 I=0; I<WorldTrees.Num(); ++I)
    {
        const FTransform& Source = WorldTrees[I];
        const FVector P = Source.GetLocation();
        const double R2 = FVector2D(P.X,P.Y).SizeSquared();
        if (R2 > FMath::Square(10000.) || Source.GetScale3D().Z < 5.0) continue;
        const FVector S = Source.GetScale3D() * (100.0 / B.GetSize().Z);
        const FQuat Q = Source.GetRotation();
        // A little root overlap avoids a visible gap on the sloping imported terrain.
        const double SeatCm = FMath::Clamp(100.0 * Source.GetScale3D().Z * .042, 16.0, 42.0);
        Instances.Emplace(Q, P - Q.RotateVector(S * Base) - FVector(0,0,SeatCm), S);
        Picked[I] = true;
    }
    if (Instances.IsEmpty()) return nullptr;
    auto* C = NewObject<UInstancedStaticMeshComponent>(&Owner, NAME_None, RF_Transient);
    if (!C) return nullptr;
    C->SetupAttachment(&Parent);
    C->ComponentTags.Add(TEXT("AshStormFirStand"));
    C->SetMobility(EComponentMobility::Movable);
    C->SetStaticMesh(Mesh);               // Preserve the authored PBR, not the flat far-forest shader.
    C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    C->SetGenerateOverlapEvents(false);
    C->SetCanEverAffectNavigation(false);
    C->SetCastShadow(true);
    C->SetVisibleInRayTracing(false);     // Background trees are well outside the only RT light.
    C->RegisterComponent();
    if (C->IsRegistered()) C->AddInstances(Instances, false, true, false);
    if (C->GetInstanceCount() != Instances.Num()) { C->DestroyComponent(); return nullptr; }
    Mask = MoveTemp(Picked);
    return C;
}
