#include "AshSuspendedDust.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"

UStaticMeshComponent* AshSuspendedDust::Create(AActor* Owner, FName Name, UMaterialInstanceDynamic*& Material)
{
    Material = nullptr;
    auto* Base = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/ThreePlayable/Atmosphere/Materials/M_AW_SuspendedDust.M_AW_SuspendedDust"));
    auto* Cube = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (!Owner || !Base || !Cube) return nullptr;
    auto* C = NewObject<UStaticMeshComponent>(Owner, Name);
    Owner->AddInstanceComponent(C);
    C->SetMobility(EComponentMobility::Movable);
    C->SetStaticMesh(Cube);
    C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    C->SetCanEverAffectNavigation(false); C->SetGenerateOverlapEvents(false);
    C->SetCastShadow(false); C->SetReceivesDecals(false); C->SetVisibleInRayTracing(false);
    C->SetAffectDistanceFieldLighting(false); C->SetAffectDynamicIndirectLighting(false);
    Material = UMaterialInstanceDynamic::Create(Base,C);
    C->SetMaterial(0,Material); C->SetVisibility(false); C->RegisterComponent();
    return C;
}
void AshSuspendedDust::SetDensity(UStaticMeshComponent* Volume, UMaterialInstanceDynamic* Material, float Density)
{
    if (!Volume || !Material) return;
    const bool Show = Density > .0001f;
    if (Show) Material->SetScalarParameterValue(TEXT("AirDensity"),Density);
    if (Volume->IsVisible()!=Show) Volume->SetVisibility(Show);
}
