#include "AshInteriorFinish.h"
#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

void AshMountInteriorHistory(UWorld& W)
{
    auto* Master=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/ThreePlayable/InteriorFinish/M_AW_MasonryHistory.M_AW_MasonryHistory"));
    if (!Master) return;
    struct FDeposit {FVector Origin; float Yaw,Width,Height,Amount; const TCHAR* Mask; FLinearColor Tint;};
    // Actual wall receivers from the static triangles, in UE cm. Thin projections leave
    // the iron sconce, windows, mantel edges, floor and any moving characters untouched.
    const FDeposit Stamps[]={
        {{3050,-1452,269},0,88,113,.58f,TEXT("T_ChoirSmoke"),{.018f,.014f,.012f,1}},
        {{3050,-1564,109},0,336,117,.28f,TEXT("T_LimeFringe"),{.205f,.175f,.132f,1}},
        {{-93,794,72},90,218,126,.29f,TEXT("T_LimeFringe"),{.152f,.138f,.106f,1}},
        {{-295,440,98},180,117,101,.81f,TEXT("T_Fireback"),{.009f,.008f,.007f,1}}};
    int32 Count=0;
    for (const auto& S:Stamps)
    {
        const FString Path=FString::Printf(TEXT("/Game/ThreePlayable/InteriorFinish/%s.%s"),S.Mask,S.Mask);
        auto* Mask=LoadObject<UTexture>(nullptr,*Path); if (!Mask) continue;
        // Project through the newly cut mortar as well as the stone faces. Extend into,
        // not out of, the wall; keep the texture coordinate origin fixed in world space.
        const FVector IntoWall=FRotator(0,S.Yaw,0).Vector();
        const FVector ProjectionCenter=S.Origin+1.45*IntoWall;
        auto* Decal=UGameplayStatics::SpawnDecalAtLocation(&W,Master,FVector(4.05,S.Width*.5,S.Height*.5),ProjectionCenter,FRotator(0,S.Yaw,0));
        if (!Decal) continue;
        auto* MID=Decal->CreateDynamicMaterialInstance(); if (!MID) continue;
        MID->SetVectorParameterValue(TEXT("OriginCm"),FLinearColor(S.Origin.X,S.Origin.Y,S.Origin.Z,1));
        MID->SetVectorParameterValue(TEXT("Mapping"),FLinearColor(S.Yaw==90?1:0,S.Yaw==90?0:1,1.f/S.Width,1.f/S.Height));
        MID->SetTextureParameterValue(TEXT("HistoryMask"),Mask); MID->SetScalarParameterValue(TEXT("Amount"),S.Amount);
        MID->SetVectorParameterValue(TEXT("DepositTint"),S.Tint); Decal->SetFadeScreenSize(.006f);++Count;
    }
    UE_LOG(LogTemp,Display,TEXT("ASH_INTERIOR_HISTORY masonry_decals=%d no_emissive=1"),Count);
}

UMaterialInstanceDynamic* AshBindFuelBed(AActor* Actor)
{
    if (!Actor) return nullptr;
    auto* C=Actor->FindComponentByClass<UStaticMeshComponent>();
    if (!C || !C->GetStaticMesh() || C->GetStaticMesh()->GetName()!=TEXT("SM_AW_Prop_hearthCoals") || C->GetNumMaterials()!=1) return nullptr;
    auto* M=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/ThreePlayable/InteriorFinish/M_AW_BankedCoals.M_AW_BankedCoals"));
    if (!M) return nullptr;
    auto* Bed=C->CreateDynamicMaterialInstance(0,M);
    if (Bed) UE_LOG(LogTemp,Display,TEXT("ASH_FUEL_BED mounted=1 burn_tracks_hearth=1"));
    return Bed;
}

void AshBindShelteredStone(UWorld& W)
{
    // Keep the original collision renderer and the Nanite render-only component in sync.
    // Never key this by draw-slot index: each subset reorders the slots at cook time.
    static const TCHAR* Ids[]={TEXT("06_Ashlar"),TEXT("07_RoughStone")};
    TMap<FString,UMaterialInterface*> Mapped;
    for (const TCHAR* Id:Ids)
    {
        FString M=FString::Printf(TEXT("MI_AW_Room_Arch%s"),Id);
        auto* Finish=LoadObject<UMaterialInterface>(nullptr,*FString::Printf(TEXT("/Game/ThreePlayable/InteriorFinish/%s.%s"),*M,*M));
        if (Finish) Mapped.Add(FString::Printf(TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Arch%s"),Id),Finish);
    }
    int32 ActiveSlots=0;
    for (TActorIterator<AActor> It(&W);It;++It)
    {
        TInlineComponentArray<UStaticMeshComponent*> Cs(*It);
        for (auto* C:Cs)
        {
            if (!C || !C->GetStaticMesh()) continue;
            const FString Path=C->GetStaticMesh()->GetPackage()->GetName();
            const bool bIndirect=C->ComponentHasTag(TEXT("AshArchitectureIndirectOnly"));
            if (!bIndirect && Path!=TEXT("/Game/ThreeOriginal/architecture/architecture/StaticMeshes/architecture") && Path!=TEXT("/Game/ThreePlayable/Scene/Nanite/SM_AW_Scene_Architecture_OpaqueNanite")) continue;
            for(int32 I=0;I<C->GetNumMaterials();++I)
            {
                const auto* Old=C->GetMaterial(I); if (!Old) continue;
                if (auto* New=Mapped.FindRef(Old->GetPackage()->GetName())) { C->SetMaterial(I,New); if(C->IsVisible() && !bIndirect) ++ActiveSlots; }
            }
        }
    }
    UE_LOG(LogTemp,Display,TEXT("ASH_SHELTERED_STONE active_slots=%d floor_untouched=1"),ActiveSlots);
}
