#include "AshThresholdCraft.h"

#include "AshMechanismGateLatch.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "TimerManager.h"
#include "UObject/Package.h"

namespace
{
constexpr TCHAR DoorMeshes[] = TEXT("/Game/ThreePlayable/Doors/StaticMeshes/");
constexpr TCHAR DoorMaterials[] = TEXT("/Game/ThreePlayable/Doors/Materials/");
constexpr TCHAR CraftMeshes[] = TEXT("/Game/ThreePlayable/ThresholdCraft/Geometry/");
constexpr TCHAR CraftMaterials[] = TEXT("/Game/ThreePlayable/ThresholdCraft/Materials/");

struct FDoor
{
    const TCHAR* Tag;
    const TCHAR* Mesh;
};
constexpr FDoor Gatehouse{TEXT("AW_Door_gatehouse"), TEXT("SM_AW_Door_gatehouse")};
constexpr FDoor ChapelL{TEXT("AW_Door_chapelFrontL"), TEXT("SM_AW_Door_chapelFrontL")};
constexpr FDoor ChapelR{TEXT("AW_Door_chapelFrontR"), TEXT("SM_AW_Door_chapelFrontR")};

struct FIron
{
    const TCHAR* Original;
    const TCHAR* Finish;
};
constexpr FIron GatehouseIron{TEXT("AW_Door_Gatehouse_Iron"), TEXT("MI_AW_Craft_GatehouseIron")};
constexpr FIron ChapelStrap{TEXT("AW_Door_Chapel_StrapIron"), TEXT("MI_AW_Craft_ChapelStrap")};
constexpr FIron ChapelHandle{TEXT("AW_Door_Chapel_HandleIron"), TEXT("MI_AW_Craft_ChapelHandle")};

template <typename T>
T* LoadLocal(const TCHAR* Folder, const TCHAR* Name)
{
    const FString Path = FString::Printf(TEXT("%s%s.%s"), Folder, Name, Name);
    return LoadObject<T>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
}

UStaticMeshComponent* FindLeaf(UWorld& World, const FDoor& Door)
{
    const FString Package = FString(DoorMeshes) + Door.Mesh;
    UStaticMeshComponent* Match = nullptr;
    for (TActorIterator<AActor> It(&World); It; ++It)
    {
        if (!It->ActorHasTag(FName(Door.Tag))) continue;
        TInlineComponentArray<UStaticMeshComponent*> Components(*It);
        for (UStaticMeshComponent* Component : Components)
        {
            const UStaticMesh* Mesh = Component->GetStaticMesh();
            if (!Mesh || Mesh->GetPackage()->GetName() != Package) continue;
            if (Match) return nullptr;  // Refuse ambiguous anchors.
            Match = Component;
        }
    }
    return Match && Match->IsVisible() ? Match : nullptr;
}

struct FDoorFit
{
    FVector AuthoredHinge;
    double ClosedYaw;
    const TCHAR* AuthoredSwing;
    FVector Hinge;
    FVector Scale;
    const TCHAR* FittedSwing;
};

// The closed oak and its hardware sit *between* the masonry faces. The recessed
// hinge needs a shorter travel than the old face-mounted gate to clear the stone.
const FDoorFit GatehouseFit{{-80, -25, 0}, 0, TEXT("AW_OpenYaw=-94.5"),
    AshThreshold::GatehouseHinge, {.83, .76, .93}, TEXT("AW_OpenYaw=-82")};
const FDoorFit ChapelLFit{{1325, -1560, 45}, -90, TEXT("AW_OpenYaw=85.5"),
    {1340, -1569, 45}, {.90, .76, .97}, TEXT("AW_OpenYaw=78")};
const FDoorFit ChapelRFit{{1325, -1740, 45}, 90, TEXT("AW_OpenYaw=-85.5"),
    {1340, -1731, 45}, {.90, .76, .97}, TEXT("AW_OpenYaw=-78")};
const FVector ChapelArrisOrigin(1280, -1650, 45);

bool CanFit(const UStaticMeshComponent* Leaf, const FDoorFit& Fit)
{
    if (!Leaf) return false;
    const AActor* Actor = Leaf->GetOwner();
    return Actor->GetRootComponent() == Leaf && Leaf->Mobility == EComponentMobility::Movable
        && Actor->GetActorLocation().Equals(Fit.AuthoredHinge, .25)
        && Actor->GetActorRotation().Equals(FRotator(0, Fit.ClosedYaw, 0), .1)
        && Actor->GetActorScale3D().Equals(FVector::OneVector, .001)
        && Actor->ActorHasTag(FName(Fit.AuthoredSwing));
}

void ApplyFit(UStaticMeshComponent& Leaf, const FDoorFit& Fit)
{
    AActor& Actor = *Leaf.GetOwner();
    Actor.SetActorLocation(Fit.Hinge, false, nullptr, ETeleportType::TeleportPhysics);
    Actor.SetActorScale3D(Fit.Scale);
    const FName AuthoredSwing(Fit.AuthoredSwing);
    const FName FittedSwing(Fit.FittedSwing);
    if (AuthoredSwing != FittedSwing)
    {
        Actor.Tags.Remove(AuthoredSwing);
        Actor.Tags.AddUnique(FittedSwing);
    }
}

void FitPlayableDoors(UWorld& World)
{
    UStaticMeshComponent* Gate = FindLeaf(World, Gatehouse);
    UStaticMeshComponent* Left = FindLeaf(World, ChapelL);
    UStaticMeshComponent* Right = FindLeaf(World, ChapelR);
    const bool bGateFit = CanFit(Gate, GatehouseFit);
    const bool bChapelFit = CanFit(Left, ChapelLFit) && CanFit(Right, ChapelRFit);
    if (bGateFit) ApplyFit(*Gate, GatehouseFit);
    if (bChapelFit)
    {
        ApplyFit(*Left, ChapelLFit);
        ApplyFit(*Right, ChapelRFit);
    }
    UE_LOG(LogTemp, Display, TEXT("ASH_THRESHOLD_FIT gatehouse=%d chapel_pair=%d"), bGateFit, bChapelFit);
    if (!bGateFit || !bChapelFit)
        UE_LOG(LogTemp, Warning, TEXT("ASH_THRESHOLD_FIT skipped a doorway because the expected movable leaves or authored transforms differ"));
}

bool AtDoorway(const UStaticMeshComponent* Leaf, const FDoorFit& Fit)
{
    return Leaf && (Leaf->GetComponentLocation().Equals(Fit.AuthoredHinge, .25)
        || Leaf->GetComponentLocation().Equals(Fit.Hinge, .25));
}

int32 BindIron(UStaticMeshComponent* Component, const FIron& Recipe, UMaterialInterface* Finish)
{
    if (!Component || !Finish) return 0;
    const FString Package = FString(DoorMaterials) + Recipe.Original;
    int32 Slots = 0;
    for (int32 I = 0; I < Component->GetNumMaterials(); ++I)
    {
        const UMaterialInterface* Material = Component->GetMaterial(I);
        if (Material && Material->GetPackage()->GetName() == Package)
        {
            Component->SetMaterial(I, Finish);
            ++Slots;
        }
    }
    return Slots;
}

UStaticMeshComponent* AddCraft(AActor& Owner, UStaticMesh* Mesh, FName Name, USceneComponent* Parent = nullptr,
                                    const FVector& Offset = FVector::ZeroVector, float Yaw = 0)
{
    if (!Mesh || !Mesh->GetMaterial(0) || Mesh->GetStaticMaterials().Num() != 1) return nullptr;
    UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(&Owner, Name, RF_Transient);
    Component->SetMobility(Parent ? Parent->Mobility.GetValue() : EComponentMobility::Static);
    Component->SetCollisionProfileName(TEXT("NoCollision"));
    Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Component->SetGenerateOverlapEvents(false);
    Component->SetCanEverAffectNavigation(false);
    Component->SetReceivesDecals(false);
    Component->SetStaticMesh(Mesh);
    if (Parent) Component->SetupAttachment(Parent);
    else Owner.SetRootComponent(Component);
    Component->SetRelativeLocationAndRotation(Offset, FRotator(0,Yaw,0));
    Owner.AddInstanceComponent(Component);
    Component->RegisterComponent();
    return Component;
}
}

bool UAshThresholdCraft::ShouldCreateSubsystem(UObject* Outer) const
{
    const UWorld* World = Cast<UWorld>(Outer);
    return Super::ShouldCreateSubsystem(Outer) && World && World->IsGameWorld();
}

void UAshThresholdCraft::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    const FString Map = FPackageName::GetShortName(
        UWorld::StripPIEPrefixFromPackageName(InWorld.GetMapName(), InWorld.StreamingLevelsPrefix));
    if (Map != TEXT("ThreePlayable")) return;
    // The pawn caches the closed transform and swing tag in BeginPlay.
    FitPlayableDoors(InWorld);
    if (InWorld.GetNetMode() == NM_DedicatedServer || FParse::Param(FCommandLine::Get(), TEXT("AshNoThresholdCraft"))) return;
    // Articulation actors and ordinary material bindings are installed during BeginPlay.
    InWorld.GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &UAshThresholdCraft::Mount));
}

void UAshThresholdCraft::Mount()
{
    UWorld& World = *GetWorld();
    UStaticMeshComponent* Gate = FindLeaf(World, Gatehouse);
    UStaticMeshComponent* Left = FindLeaf(World, ChapelL);
    UStaticMeshComponent* Right = FindLeaf(World, ChapelR);
    UStaticMesh* Stone = LoadLocal<UStaticMesh>(CraftMeshes, TEXT("SM_AW_Craft_ChapelArris"));
    UStaticMesh* Oak = LoadLocal<UStaticMesh>(CraftMeshes, TEXT("SM_AW_Craft_GatehouseOak"));
    UStaticMesh* Pins = LoadLocal<UStaticMesh>(CraftMeshes, TEXT("SM_AW_Craft_GatehousePins"));
    UMaterialInterface* GateFinish = LoadLocal<UMaterialInterface>(CraftMaterials, GatehouseIron.Finish);
    UMaterialInterface* Strap = LoadLocal<UMaterialInterface>(CraftMaterials, ChapelStrap.Finish);
    UMaterialInterface* Handle = LoadLocal<UMaterialInterface>(CraftMaterials, ChapelHandle.Finish);

    // Fixed stops are seated behind the closed boards, not parented to a moving leaf.
    auto MountStop = [&](const TCHAR* MeshName, const FVector& Position, float Yaw)
    {
        auto* Mesh = LoadLocal<UStaticMesh>(TEXT("/Game/ThreePlayable/WatchFittings/Geometry/"), MeshName);
        if (!Mesh) return;
        FActorSpawnParameters Params; Params.ObjectFlags = RF_Transient;
        if (auto* Owner = World.SpawnActor<AActor>(Params))
        {
            if (!AddCraft(*Owner, Mesh, TEXT("Rebated oak liner"), nullptr, Position, Yaw)) Owner->Destroy();
        }
    };
    if (Gate && Gate->GetComponentLocation().Equals(GatehouseFit.Hinge,.25)) MountStop(TEXT("SM_AW_GateRebate"), FVector(0,-16,0), 0);
    if (Left && Right && Left->GetComponentLocation().Equals(ChapelLFit.Hinge,.25)) MountStop(TEXT("SM_AW_ChapelRebate"), FVector(1330,-1650,45), 90);
    int32 StoneCount = 0, OakCount = 0, PinsCount = 0;
    // The arris seats on the exterior masonry and keeps its original world anchor.
    if (Stone && AtDoorway(Left, ChapelLFit) && AtDoorway(Right, ChapelRFit))
    {
        FActorSpawnParameters Params;
        Params.ObjectFlags = RF_Transient;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        if (AActor* Anchor = World.SpawnActor<AActor>(Params))
        {
            Anchor->Tags.Add(TEXT("AshThresholdCraft"));
            if (AddCraft(*Anchor, Stone, TEXT("ChapelCraftArris"), nullptr, ChapelArrisOrigin))
            {
                ++StoneCount;
            }
            else Anchor->Destroy();
        }
    }
    if (Gate)
    {
        OakCount = AddCraft(*Gate->GetOwner(), Oak, TEXT("GatehouseCraftOak"), Gate) != nullptr;
        PinsCount = AddCraft(*Gate->GetOwner(), Pins, TEXT("GatehouseCraftPins"), Gate) != nullptr;
    }
    int32 IronSlots = BindIron(Gate, GatehouseIron, GateFinish) + BindIron(Left, ChapelStrap, Strap)
        + BindIron(Right, ChapelStrap, Strap) + BindIron(Left, ChapelHandle, Handle) + BindIron(Right, ChapelHandle, Handle);
    if (Gate && GateFinish)
    {
        for (TActorIterator<AAshMechanismGateLatch> It(&World); It; ++It)
        {
            TInlineComponentArray<UStaticMeshComponent*> Parts(*It);
            for (UStaticMeshComponent* Part : Parts) IronSlots += BindIron(Part, GatehouseIron, GateFinish);
        }
    }
    UE_LOG(LogTemp, Display, TEXT("ASH_THRESHOLD_CRAFT chapel_arris=%d gatehouse_oak=%d gatehouse_pins=%d iron_slots=%d missing_assets=%d"),
        StoneCount, OakCount, PinsCount, IronSlots, int(!Stone)+int(!Oak)+int(!Pins)+int(!GateFinish)+int(!Strap)+int(!Handle));
}
