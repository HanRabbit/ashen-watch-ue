#include "AshVigilFurnishings.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"

void AshSeatVigilFurnishings(UWorld& World, Ashen::FCollisionBoxes& Boxes)
{
    // Front of each authored GLB is local +Y in UE. Anchor its actual back/bottom edge,
    // not its centered import pivot. The wall/floor ray samples live in Tools/vigil_interiors.
    struct FSeat { const TCHAR* Name; FVector BackBottom; float Yaw, Height; };
    const FSeat Seats[] = {
        {TEXT("CellarStillage"), {655,-1544,-300}, 0, 146},
        {TEXT("LinenAumbry"), {2396,-1995,-300}, 90, 196},
        {TEXT("OssuaryBay"), {1920,-2189.5,-300}, 0, 257},
        {TEXT("QuireStalls"), {2640,-1100.3,45}, 180, 211},
        {TEXT("ChoirTriptych"), {3050.3,-1330,245}, 90, 307},
    };
    // floors_11 occupies only the cellar and connecting passage. Preserve the F1 gate flags
    // and F2 deck; identify material packages rather than indices after the Nanite split.
    auto* Earth=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Arch10_Earth.MI_AW_Scene_Arch10_Earth"));
    int VisibleSoil=0;
    if (Earth) for (TActorIterator<AActor> It(&World);It;++It) {
        TInlineComponentArray<UStaticMeshComponent*> Cs(*It);
        for (auto* C:Cs) {
            if (!C->GetStaticMesh()) continue;
            const FName Name=C->GetStaticMesh()->GetFName();
            if (Name!=TEXT("floors") && Name!=TEXT("SM_AW_Scene_Floors_OpaqueNanite")) continue;
            for (int32 I=0; I<C->GetNumMaterials(); ++I) {
                auto* Old=C->GetMaterial(I);
                if (!Old) continue;
                const FString Package=Old->GetPackage()->GetName();
                if (Package!=TEXT("/Game/ThreeOriginal/floors/floors/Materials/floors_11") &&
                    Package!=TEXT("/Game/ThreePlayable/NaniteBindings/ThreeOriginal/floors/floors/Materials/floors_11")) continue;
                if (auto* M=C->CreateDynamicMaterialInstance(I,Earth)) {
                    M->SetScalarParameterValue(TEXT("Desaturation"),.84f);
                    M->SetScalarParameterValue(TEXT("UVScale"),1.31f); // source UV repeat: two metres
                    M->SetScalarParameterValue(TEXT("RoughnessMin"),.71f);
                    M->SetScalarParameterValue(TEXT("NormalStrength"),.83f);
                    M->SetScalarParameterValue(TEXT("WetRoughness"),.06f);
                    if(C->IsVisible()) ++VisibleSoil;
                }
            }
        }
    }
    UE_LOG(LogTemp,Display,TEXT("ASH_CELLAR_EARTH visible_slots=%d"),VisibleSoil);
    for (const auto& S : Seats)
    {
        const FString Path=FString::Printf(TEXT("/Game/ThreePlayable/CinematicDressing/SM_%s.SM_%s"), S.Name,S.Name);
        UStaticMesh* Mesh=LoadObject<UStaticMesh>(nullptr,*Path);
        if (!Mesh || !Mesh->GetMaterial(0)) { UE_LOG(LogTemp,Error,TEXT("Missing vigil furnishing: %s"),*Path); continue; }
        const FBox B=Mesh->GetBoundingBox();
        if (!B.IsValid || B.GetSize().Z<1.) continue;
        const double K=S.Height/B.GetSize().Z;
        const FRotator R(0,S.Yaw,0);
        const FVector Pivot=FVector(B.GetCenter().X,B.Min.Y,B.Min.Z);
        const FTransform T(R,S.BackBottom-R.RotateVector(Pivot*K),FVector(K));
        FActorSpawnParameters P; P.ObjectFlags|=RF_Transient; P.bDeferConstruction=true;
        P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Actor=World.SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(),T,P);
        if (!Actor) continue;
        auto* C=Actor->GetStaticMeshComponent();
        // This timer fires after BeginPlay: a registered Static component silently refuses
        // SetStaticMesh in the packaged game even if the deferred actor was just spawned.
        C->SetMobility(EComponentMobility::Movable);
        if (!C->SetStaticMesh(Mesh)) { Actor->Destroy(); continue; }
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetCanEverAffectNavigation(false);
        C->SetGenerateOverlapEvents(false); C->SetReceivesDecals(false); C->SetCastShadow(true);
        Actor->Tags.Add(FName(S.Name)); Actor->FinishSpawning(T);
        C->UpdateBounds();
        const FBox W=C->Bounds.GetBox(); Ashen::FCollisionBox Box{};
        Box.Kind=Ashen::EBoxKind::Prop;
        Box.X0=W.Min.X*.01; Box.X1=W.Max.X*.01; Box.Z0=-W.Max.Y*.01; Box.Z1=-W.Min.Y*.01;
        Box.Y0=W.Min.Z*.01; Box.H=W.Max.Z*.01; Boxes.push_back(Box);
        UE_LOG(LogTemp,Display,TEXT("ASH_VIGIL_SEAT %s tris=%d min=%s max=%s"),S.Name,Mesh->GetNumTriangles(0),*W.Min.ToString(),*W.Max.ToString());
    }
}
