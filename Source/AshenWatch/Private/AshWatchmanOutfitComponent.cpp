#include "AshWatchmanOutfitComponent.h"
#include "AshFollowerSkin.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/Skeleton.h"
#include "Engine/StaticMesh.h"
#include "Misc/CommandLine.h"
#include "GameFramework/Actor.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"

namespace
{
constexpr float BoneScaleEpsilon = 1.e-5f;

template <typename T>
T* CreateOwnedComponent(AActor* Owner, USceneComponent* Parent, const TCHAR* BaseName)
{
    if (!Owner)
    {
        return nullptr;
    }

    const FName Name = MakeUniqueObjectName(Owner, T::StaticClass(), FName(BaseName));
    T* Component = NewObject<T>(Owner, Name);
    if (!Component)
    {
        return nullptr;
    }

    Component->CreationMethod = EComponentCreationMethod::Instance;
    Owner->AddInstanceComponent(Component);
    if (Parent)
    {
        Component->SetupAttachment(Parent);
    }
    Component->RegisterComponent();
    return Component;
}

FVector SafeDivideScale(const FVector& Desired, const FVector& Bone)
{
    return FVector(
        FMath::Abs(Bone.X) > BoneScaleEpsilon ? Desired.X / Bone.X : Desired.X,
        FMath::Abs(Bone.Y) > BoneScaleEpsilon ? Desired.Y / Bone.Y : Desired.Y,
        FMath::Abs(Bone.Z) > BoneScaleEpsilon ? Desired.Z / Bone.Z : Desired.Z);
}

void ConfigureOutfitMesh(UStaticMeshComponent* Mesh)
{
    if (!Mesh)
    {
        return;
    }
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->SetCanEverAffectNavigation(false);
    Mesh->SetReceivesDecals(false);
    Mesh->SetCastShadow(true);
    Mesh->SetVisibility(false, true);
}

void ConfigureSkeletalOutfitMesh(USkeletalMeshComponent* Mesh)
{
    if (!Mesh)
    {
        return;
    }
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->SetCanEverAffectNavigation(false);
    Mesh->SetReceivesDecals(false);
    Mesh->SetCastShadow(true);
    Mesh->SetVisibility(false, true);
}
}

UAshWatchmanOutfitComponent::UAshWatchmanOutfitComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
    bAutoActivate = true;

    HeadBoneName = FName(TEXT("mixamorig_Head_06"));
    ChestBoneName = FName(TEXT("mixamorig_Spine2_04"));
    CloakTimeParameterName = FName(TEXT("CloakTime"));
    CloakSwayParameterName = FName(TEXT("CloakSway"));

    const TCHAR* Root = TEXT("/Game/ThreePlayable/Characters/WatchmanOutfit");
    HoodMeshAsset = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(FString::Printf(
        TEXT("%s/StaticMeshes/SM_AW_WatchmanHoodRuntime.SM_AW_WatchmanHoodRuntime"), Root)));
    MantleMeshAsset = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(FString::Printf(
        TEXT("%s/StaticMeshes/SM_AW_WatchmanMantleRuntime.SM_AW_WatchmanMantleRuntime"), Root)));
    CloakMeshAsset = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(FString::Printf(
        TEXT("%s/StaticMeshes/SM_AW_WatchmanCloakRuntime.SM_AW_WatchmanCloakRuntime"), Root)));

    const TCHAR* CinematicRoot = TEXT("/Game/ThreePlayable/CinematicDressing");
    HoodShellMeshAsset = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(FString::Printf(
        TEXT("%s/SM_WatchHoodShell.SM_WatchHoodShell"), CinematicRoot)));
    HoodBodyMeshAsset = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(FString::Printf(
        TEXT("%s/SM_WatchmanHoodBody.SM_WatchmanHoodBody"), CinematicRoot)));
}

void UAshWatchmanOutfitComponent::OnRegister()
{
    Super::OnRegister();
    EnsureVisuals();
    EnsureOwnedComponentsRegistered();
}

void UAshWatchmanOutfitComponent::OnUnregister()
{
    // These are owner-owned instance components, not nested default subobjects.
    // Keep their registration state in sync if the outfit driver is re-registered.
    for (USceneComponent* Component : {
             static_cast<USceneComponent*>(CloakMesh.Get()),
             static_cast<USceneComponent*>(MantleMesh.Get()),
             static_cast<USceneComponent*>(HoodShellMesh.Get()),
             static_cast<USceneComponent*>(HoodBodyMesh.Get()),
             static_cast<USceneComponent*>(HoodMesh.Get()),
             CloakPivot.Get(),
             ChestAnchor.Get(),
             HeadAnchor.Get()})
    {
        if (Component && Component->IsRegistered())
        {
            Component->UnregisterComponent();
        }
    }
    bHeadAnchorReady = false;
    bChestAnchorReady = false;
    Super::OnUnregister();
}

void UAshWatchmanOutfitComponent::BeginPlay()
{
    Super::BeginPlay();
    EnsureVisuals();
    EnsureOwnedComponentsRegistered();
    EnsureMeshesLoaded();
}

void UAshWatchmanOutfitComponent::EnsureVisuals()
{
    if (bVisualsCreated || !IsRegistered())
    {
        return;
    }

    AActor* Owner = GetOwner();
    if (!Owner)
    {
        return;
    }

    if (!HeadAnchor)
    {
        HeadAnchor = CreateOwnedComponent<USceneComponent>(Owner, this, TEXT("WatchmanHeadAnchor"));
    }
    if (!ChestAnchor)
    {
        ChestAnchor = CreateOwnedComponent<USceneComponent>(Owner, this, TEXT("WatchmanChestAnchor"));
    }
    if (!CloakPivot && ChestAnchor)
    {
        CloakPivot = CreateOwnedComponent<USceneComponent>(Owner, ChestAnchor, TEXT("WatchmanCloakPivot"));
        if (CloakPivot)
        {
            CloakPivot->SetRelativeLocation(CloakPivotOffsetCm);
            CloakPivot->SetRelativeRotation(FQuat::Identity);
        }
    }
    if (!HoodMesh && HeadAnchor)
    {
        HoodMesh = CreateOwnedComponent<UStaticMeshComponent>(Owner, HeadAnchor, TEXT("WatchmanHoodRuntime"));
        ConfigureOutfitMesh(HoodMesh);
    }
    if (!MantleMesh && ChestAnchor)
    {
        MantleMesh = CreateOwnedComponent<UStaticMeshComponent>(Owner, ChestAnchor, TEXT("WatchmanMantleRuntime"));
        ConfigureOutfitMesh(MantleMesh);
    }
    if (!CloakMesh && CloakPivot)
    {
        CloakMesh = CreateOwnedComponent<UStaticMeshComponent>(Owner, CloakPivot, TEXT("WatchmanCloakRuntime"));
        ConfigureOutfitMesh(CloakMesh);
    }
    if (!HoodShellMesh && HeadAnchor)
    {
        HoodShellMesh = CreateOwnedComponent<UStaticMeshComponent>(Owner, HeadAnchor, TEXT("WatchmanHoodShellRuntime"));
        ConfigureOutfitMesh(HoodShellMesh);
        HoodShellMesh->SetRelativeTransform(FTransform::Identity);
    }
    if (!HoodBodyMesh)
    {
        HoodBodyMesh = CreateOwnedComponent<UAshFollowerSkin>(Owner, this, TEXT("WatchmanHoodBodyRuntime"));
        ConfigureSkeletalOutfitMesh(HoodBodyMesh);
        HoodBodyMesh->SetRelativeTransform(FTransform::Identity);
    }

    bVisualsCreated = HeadAnchor && ChestAnchor && CloakPivot && HoodMesh && MantleMesh && CloakMesh;
    if (!bVisualsCreated)
    {
        UE_LOG(LogTemp, Warning, TEXT("AshWatchmanOutfit could not create its owned component hierarchy"));
    }
}

void UAshWatchmanOutfitComponent::EnsureOwnedComponentsRegistered()
{
    UWorld* World = GetWorld();
    if (!World || !IsRegistered())
    {
        return;
    }

    // OnRegister must explicitly cover runtime-created owner-owned children. The
    // engine only auto-registers construction-script component children.
    for (USceneComponent* Component : {
             HeadAnchor.Get(),
             ChestAnchor.Get(),
             CloakPivot.Get(),
             static_cast<USceneComponent*>(HoodShellMesh.Get()),
             static_cast<USceneComponent*>(HoodBodyMesh.Get()),
             static_cast<USceneComponent*>(HoodMesh.Get()),
             static_cast<USceneComponent*>(MantleMesh.Get()),
             static_cast<USceneComponent*>(CloakMesh.Get())})
    {
        if (Component && !Component->IsRegistered())
        {
            Component->RegisterComponentWithWorld(World);
        }
    }
}

void UAshWatchmanOutfitComponent::InitializeForWatchman(
    USkeletalMeshComponent* InWatchmanMesh,
    USceneComponent* InAnchorSpace)
{
    WatchmanMesh = InWatchmanMesh;
    AnchorSpace = InAnchorSpace;
    bHeadAnchorReady = false;
    bChestAnchorReady = false;
    ResolvedHeadBoneName = NAME_None;
    ResolvedChestBoneName = NAME_None;
    EnsureVisuals();
    EnsureOwnedComponentsRegistered();
    EnsureMeshesLoaded();
    EnsureAnchors();
}

void UAshWatchmanOutfitComponent::ResetAnchors()
{
    bHeadAnchorReady = false;
    bChestAnchorReady = false;
    EnsureAnchors();
}

void UAshWatchmanOutfitComponent::EnsureMeshesLoaded()
{
#if !UE_BUILD_SHIPPING
    bBareHoodReview = FParse::Param(FCommandLine::Get(), TEXT("AshIsolatedTest")) &&
        FParse::Param(FCommandLine::Get(), TEXT("AshBareHoodReview"));
#endif
    if (bMeshesLoaded)
    {
        EnsureCinematicHoodLoaded();
        return;
    }

    EnsureVisuals();
    EnsureOwnedComponentsRegistered();
    if (!HoodMesh || !MantleMesh || !CloakMesh)
    {
        return;
    }

    if (!HoodMesh->GetStaticMesh())
    {
        if (UStaticMesh* Mesh = HoodMeshAsset.LoadSynchronous())
        {
            HoodMesh->SetStaticMesh(Mesh);
#if !UE_BUILD_SHIPPING
            if (FParse::Param(FCommandLine::Get(), TEXT("AshIsolatedTest")) && FParse::Param(FCommandLine::Get(), TEXT("AshBareHoodReview")))
                HoodMesh->SetHiddenInGame(true);
#endif
        }
    }
    if (!MantleMesh->GetStaticMesh())
    {
        if (UStaticMesh* Mesh = MantleMeshAsset.LoadSynchronous())
        {
            MantleMesh->SetStaticMesh(Mesh);
        }
    }
    if (!CloakMesh->GetStaticMesh())
    {
        if (UStaticMesh* Mesh = CloakMeshAsset.LoadSynchronous())
        {
            CloakMesh->SetStaticMesh(Mesh);
        }
    }

    if (!HoodMesh->GetStaticMesh() || !MantleMesh->GetStaticMesh() || !CloakMesh->GetStaticMesh())
    {
        if (!bLoggedMissingMeshes)
        {
            bLoggedMissingMeshes = true;
            UE_LOG(LogTemp, Warning,
                TEXT("AshWatchmanOutfit is waiting for runtime outfit meshes under %s"),
                TEXT("/Game/ThreePlayable/Characters/WatchmanOutfit/StaticMeshes"));
        }
        return;
    }

    // Override only the old wool slot; preserve the mantle's existing leather and
    // every material on the imported high-resolution hood. Never save outfit packages.
    if (GetWorld() && GetWorld()->GetMapName().Contains(TEXT("ThreePlayable")) &&
        !(FParse::Param(FCommandLine::Get(),TEXT("AshIsolatedTest")) && FParse::Param(FCommandLine::Get(),TEXT("AshReviewLegacyWool"))))
    {
        UMaterialInterface* Wool = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/ThreePlayable/Characters/WatchmanOutfit/Candidates/M_AW_WatchmanWoolCandidate.M_AW_WatchmanWoolCandidate"));
        if (Wool)
        {
            int32 Slots = 0;
            for (UStaticMeshComponent* Part : {CloakMesh.Get(), MantleMesh.Get()})
                for (int32 I=0; I<Part->GetNumMaterials(); ++I)
                    if (UMaterialInterface* Old=Part->GetMaterial(I); Old && Old->GetPathName() == TEXT("/Game/ThreePlayable/Characters/WatchmanOutfit/Materials/M_AW_WatchmanClothRuntime.M_AW_WatchmanClothRuntime"))
                    { Part->SetMaterial(I,Wool); ++Slots; }
            UE_LOG(LogTemp, Display, TEXT("ASH_WATCHMAN_WOOL_BOUND slots=%d"), Slots);
        }
    }
    bMeshesLoaded = true;
    EnsureCinematicHoodLoaded();
    SetOutfitVisible(bOutfitVisible);
    ApplyMotionToMaterials();
}

void UAshWatchmanOutfitComponent::EnsureCinematicHoodLoaded()
{
    if (bCinematicAssetsAttempted || !bEnableCinematicHoodShell || bBareHoodReview)
    {
        return;
    }
    if (!bMeshesLoaded || !WatchmanMesh.IsValid() || !HoodShellMesh || !HoodBodyMesh)
    {
        return;
    }

    bCinematicAssetsAttempted = true;
    const FString ShellPath = HoodShellMeshAsset.ToSoftObjectPath().ToString();
    const FString BodyPath = HoodBodyMeshAsset.ToSoftObjectPath().ToString();
    UStaticMesh* Shell = ShellPath.IsEmpty() ? nullptr :
        LoadObject<UStaticMesh>(nullptr, *ShellPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
    USkeletalMesh* Body = BodyPath.IsEmpty() ? nullptr :
        LoadObject<USkeletalMesh>(nullptr, *BodyPath, nullptr, LOAD_NoWarn | LOAD_Quiet);

    auto Fallback = [&](const TCHAR* Reason)
    {
        bCinematicHoodActive = false;
        if (!bLoggedCinematicHoodUnavailable)
        {
            bLoggedCinematicHoodUnavailable = true;
            UE_LOG(LogTemp, Warning,
                TEXT("ASH_CINEMATIC_HOOD status=fallback reason=%s shell=%s body=%s"),
                Reason, *ShellPath, *BodyPath);
        }
        SetOutfitVisible(bOutfitVisible);
    };

    if (!Shell)
    {
        Fallback(TEXT("missing_shell"));
        return;
    }
    // This specific retired art cut includes a second mannequin face inside the cowl. It may
    // remain in an incremental cook; never draw it over the playable actor's own face again.
    if (Shell->GetNumTriangles(0) == 92003)
    {
        Fallback(TEXT("retired_face_shell_using_original_outfit"));
        return;
    }
    if (!Body)
    {
        Fallback(TEXT("missing_masked_body"));
        return;
    }

    const FVector ShellSize = Shell->GetBounds().BoxExtent * 2.0f;
    if (ShellSize.X < 20.0f || ShellSize.Y < 20.0f || ShellSize.Z < 20.0f ||
        ShellSize.X > 90.0f || ShellSize.Y > 90.0f || ShellSize.Z > 90.0f)
    {
        Fallback(TEXT("shell_bounds_invalid"));
        return;
    }

    USkeletalMesh* CurrentBody = WatchmanMesh->GetSkeletalMeshAsset();
    USkeleton* CurrentSkeleton = CurrentBody ? CurrentBody->GetSkeleton() : nullptr;
    USkeleton* MaskedSkeleton = Body->GetSkeleton();
    // A leader-pose follower uses the actual deform hierarchy; never rely on
    // IsCompatibleForEditor (not present in cooked targets) or display names.
    bool bSkeletonCompatible = CurrentSkeleton && MaskedSkeleton;
    if (bSkeletonCompatible)
    {
        const FReferenceSkeleton& Leader = CurrentBody->GetRefSkeleton();
        const FReferenceSkeleton& Follower = Body->GetRefSkeleton();
        for (int32 I=0; I<Follower.GetNum() && bSkeletonCompatible; ++I)
        {
            const int32 L = Leader.FindBoneIndex(Follower.GetBoneName(I));
            const int32 Parent = Follower.GetParentIndex(I);
            bSkeletonCompatible = L != INDEX_NONE && (Parent == INDEX_NONE ? Leader.GetParentIndex(L) == INDEX_NONE :
                Leader.GetParentIndex(L) != INDEX_NONE && Leader.GetBoneName(Leader.GetParentIndex(L)) == Follower.GetBoneName(Parent));
        }
    }
    if (!bSkeletonCompatible)
    {
        Fallback(TEXT("skeleton_incompatible"));
        return;
    }

    HoodShellMesh->SetStaticMesh(Shell);
    HoodBodyMesh->SetSkeletalMeshAsset(Body);
    HoodBodyMesh->AttachToComponent(WatchmanMesh.Get(), FAttachmentTransformRules::SnapToTargetIncludingScale);
    HoodBodyMesh->SetRelativeTransform(FTransform::Identity);
    // An invisible leader deliberately uses tiny glTF reference bounds in CalcMeshBound.
    // The follower computes its own conservative box directly from the actually evaluated joints.
    HoodBodyMesh->bUseAttachParentBound = false;
    HoodBodyMesh->bUseBoundsFromLeaderPoseComponent = false;
    HoodBodyMesh->SetLeaderPoseComponent(WatchmanMesh.Get(), true, false);
    bCinematicHoodActive = true;
    UE_LOG(LogTemp, Display,
        TEXT("ASH_CINEMATIC_HOOD status=active shell=%s body=%s size_cm=(%.2f,%.2f,%.2f) skeleton=%s"),
        *ShellPath, *BodyPath, ShellSize.X, ShellSize.Y, ShellSize.Z,
        *MaskedSkeleton->GetPathName());
    SetOutfitVisible(bOutfitVisible);
}

void UAshWatchmanOutfitComponent::EnsureAnchors()
{
    EnsureVisuals();
    EnsureOwnedComponentsRegistered();

    USkeletalMeshComponent* Mesh = WatchmanMesh.Get();
    if (!Mesh || !Mesh->GetSkeletalMeshAsset() || !HeadAnchor || !ChestAnchor)
    {
        return;
    }

    if (bHeadAnchorReady && bChestAnchorReady
        && HeadAnchor->GetAttachParent() == Mesh
        && ChestAnchor->GetAttachParent() == Mesh)
    {
        return;
    }

    if (ResolvedHeadBoneName.IsNone())
    {
        ResolvedHeadBoneName = ResolveBoneName(HeadBoneName, TEXT("Head_"));
    }
    if (ResolvedChestBoneName.IsNone())
    {
        ResolvedChestBoneName = ResolveBoneName(ChestBoneName, TEXT("Spine2"));
    }
    if (ResolvedHeadBoneName.IsNone() || ResolvedChestBoneName.IsNone())
    {
        UE_LOG(LogTemp, Warning,
            TEXT("AshWatchmanOutfit could not resolve Head/Spine2 bones on %s"),
            *Mesh->GetName());
        return;
    }

    // The Web meterAnchor aligns the outfit anchor to the character wrap, not to
    // the skinned bone's local axes, then keeps that fixed offset relative to the
    // bone. Using WatchmanVisualRoot here reproduces that contract after import.
    USceneComponent* ReferenceSpace = AnchorSpace.Get();
    if (!ReferenceSpace)
    {
        ReferenceSpace = Mesh->GetAttachParent();
    }
    if (!ReferenceSpace)
    {
        ReferenceSpace = Mesh;
    }

    Mesh->UpdateComponentToWorld();
    const FVector DesiredWorldScale = ReferenceSpace->GetComponentScale();
    const FQuat DesiredWorldRotation = ReferenceSpace->GetComponentQuat();

    auto AttachAnchor = [&](const FName BoneName, USceneComponent* Anchor, bool& bReady)
    {
        if (!Anchor || BoneName.IsNone())
        {
            bReady = false;
            return;
        }

        if (bReady && Anchor->GetAttachParent() == Mesh && Anchor->GetAttachSocketName() == BoneName)
        {
            return;
        }

        const FTransform BoneWorld = Mesh->GetBoneTransform(BoneName, RTS_World);
        if (Anchor->GetAttachParent() != Mesh || Anchor->GetAttachSocketName() != BoneName)
        {
            Anchor->AttachToComponent(Mesh, FAttachmentTransformRules::KeepWorldTransform, BoneName);
        }

        // SetRelative* is evaluated against the bone parent. Compensate its scale
        // exactly once; passing this value to SetWorldScale3D would divide twice.
        const FQuat RelativeRotation = BoneWorld.GetRotation().Inverse() * DesiredWorldRotation;
        const FVector RelativeScale = ComputeAnchorRelativeScale(BoneWorld, DesiredWorldScale);
        Anchor->SetRelativeLocation(FVector::ZeroVector);
        Anchor->SetRelativeRotation(RelativeRotation);
        Anchor->SetRelativeScale3D(RelativeScale);
        Anchor->UpdateComponentToWorld();
        bReady = true;
    };

    AttachAnchor(ResolvedHeadBoneName, HeadAnchor, bHeadAnchorReady);
    AttachAnchor(ResolvedChestBoneName, ChestAnchor, bChestAnchorReady);

    if (CloakPivot)
    {
        CloakPivot->SetRelativeLocation(CloakPivotOffsetCm);
        CloakPivot->SetRelativeRotation(FQuat::Identity);
    }
}

void UAshWatchmanOutfitComponent::TickOutfit(
    const float DeltaSeconds,
    const FAshWatchmanOutfitMotion& Motion)
{
    EnsureMeshesLoaded();
    EnsureAnchors();

    const float Dt = FMath::Max(0.0f, DeltaSeconds);
    ElapsedSeconds += Dt;

    float PitchTarget = 0.0f;
    float RollTarget = 0.0f;
    ComputeCloakSwingTargets(Motion, PitchTarget, RollTarget);

    CloakPitchRadians = UpdateHangingAngle(
        CloakPitchRadians, CloakPitchVelocity, PitchTarget, Dt, HangingOmega, HangingDecay);
    CloakRollRadians = UpdateHangingAngle(
        CloakRollRadians, CloakRollVelocity, RollTarget, Dt, HangingOmega, HangingDecay);

    const float SwayTarget = Motion.Activity01 * 0.44f + FMath::Abs(Motion.TurnRateRadPerSec) * 0.055f;
    const float SwayAlpha = Dt > 0.0f ? 1.0f - FMath::Exp(-5.0f * Dt) : 0.0f;
    CloakSway = FMath::Lerp(CloakSway, SwayTarget, SwayAlpha);

    if (CloakPivot)
    {
        // Web Euler XYZ uses qx * qz. Under the +X-forward basis conversion,
        // Web +X becomes UE +Y and Web +Z becomes UE -X.
        const FQuat Pitch = FQuat(FVector::RightVector, CloakPitchRadians);
        const FQuat Roll = FQuat(FVector::ForwardVector, -CloakRollRadians);
        CloakPivot->SetRelativeRotation(Pitch * Roll);
    }

    // The time/sway parameters must change per presentation tick. Mesh loading
    // and visibility are not repeated here once EnsureMeshesLoaded has succeeded.
    ApplyMotionToMaterials();
}

void UAshWatchmanOutfitComponent::SetOutfitVisible(const bool bNewVisible)
{
    bOutfitVisible = bNewVisible;
    EnsureVisuals();

    const bool bUseMaskedBody = bNewVisible && bCinematicHoodActive && !bBareHoodReview;
    const bool bShowLegacyHood = !bCinematicHoodActive && !bBareHoodReview;
    for (UStaticMeshComponent* Mesh : {MantleMesh.Get(), CloakMesh.Get()})
    {
        if (Mesh)
        {
            Mesh->SetVisibility(bNewVisible && Mesh->GetStaticMesh() != nullptr, true);
        }
    }
    if (HoodMesh)
    {
        HoodMesh->SetVisibility(bNewVisible && bShowLegacyHood && HoodMesh->GetStaticMesh() != nullptr, true);
    }
    if (HoodShellMesh)
    {
        HoodShellMesh->SetVisibility(bNewVisible && bCinematicHoodActive && !bBareHoodReview &&
            HoodShellMesh->GetStaticMesh() != nullptr, true);
    }
    if (HoodBodyMesh)
    {
        HoodBodyMesh->SetVisibility(bUseMaskedBody && HoodBodyMesh->GetSkeletalMeshAsset() != nullptr, true);
    }

    if (USkeletalMeshComponent* Original = WatchmanMesh.Get())
    {
        if (bUseMaskedBody)
        {
            if (!bOriginalWatchmanVisibilityCaptured)
            {
                bOriginalWatchmanMeshVisible = Original->IsVisible();
                bOriginalWatchmanVisibilityCaptured = true;
            }
            Original->SetVisibility(false, false);
        }
        else if (bOriginalWatchmanVisibilityCaptured)
        {
            Original->SetVisibility(bOriginalWatchmanMeshVisible && (!Original->GetAttachParent() || Original->GetAttachParent()->IsVisible()), false);
            bOriginalWatchmanVisibilityCaptured = false;
        }
    }
}

USkeletalMeshComponent* UAshWatchmanOutfitComponent::GetVisibleHoodBody() const
{
    return HoodBodyMesh && bCinematicHoodActive && HoodBodyMesh->IsVisible() ? HoodBodyMesh.Get() : nullptr;
}

void UAshWatchmanOutfitComponent::ComputeCloakSwingTargets(
    const FAshWatchmanOutfitMotion& Motion,
    float& OutPitchRadians,
    float& OutRollRadians)
{
    OutPitchRadians = 0.02f
        - FMath::Max(0.0f, Motion.ForwardSpeedMps) * 0.063f
        - Motion.RunBlend * 0.12f
        - Motion.ForwardAccelerationMps2 * 0.009f;
    OutRollRadians = -Motion.LateralSpeedMps * 0.055f
        - Motion.LateralAccelerationMps2 * 0.009f
        + Motion.TurnRateRadPerSec * 0.023f;
}

void UAshWatchmanOutfitComponent::ApplyMotionToMaterials() const
{
    if (!bMeshesLoaded || CloakTimeParameterName.IsNone() || CloakSwayParameterName.IsNone())
    {
        return;
    }

    for (UStaticMeshComponent* Mesh : {HoodMesh.Get(), MantleMesh.Get(), CloakMesh.Get()})
    {
        if (!Mesh || !Mesh->IsRegistered() || !Mesh->GetStaticMesh())
        {
            continue;
        }
        Mesh->SetScalarParameterValueOnMaterials(CloakTimeParameterName, ElapsedSeconds);
        Mesh->SetScalarParameterValueOnMaterials(CloakSwayParameterName, CloakSway);
    }
}

FName UAshWatchmanOutfitComponent::ResolveBoneName(
    const FName& Preferred,
    const TCHAR* FallbackNeedle) const
{
    const USkeletalMeshComponent* Mesh = WatchmanMesh.Get();
    if (!Mesh)
    {
        return NAME_None;
    }
    if (!Preferred.IsNone() && Mesh->GetBoneIndex(Preferred) != INDEX_NONE)
    {
        return Preferred;
    }
    for (int32 Index = 0; Index < Mesh->GetNumBones(); ++Index)
    {
        const FName BoneName = Mesh->GetBoneName(Index);
        if (BoneName.ToString().Contains(FallbackNeedle, ESearchCase::IgnoreCase))
        {
            return BoneName;
        }
    }
    return NAME_None;
}

FVector UAshWatchmanOutfitComponent::ComputeAnchorRelativeScale(
    const FTransform& BoneWorldTransform,
    const FVector& DesiredWorldScale) const
{
    return SafeDivideScale(DesiredWorldScale, BoneWorldTransform.GetScale3D());
}

float UAshWatchmanOutfitComponent::UpdateHangingAngle(
    float& Value,
    float& Velocity,
    const float Target,
    const float DeltaSeconds,
    const float Omega,
    const float Decay)
{
    if (DeltaSeconds <= 0.0f || Omega <= Decay)
    {
        return Value;
    }

    // Exact analytic underdamped oscillator from src/render/locomotionRig.ts.
    const double W = FMath::Sqrt(static_cast<double>(Omega) * Omega - static_cast<double>(Decay) * Decay);
    const double X = static_cast<double>(Value) - Target;
    const double V = Velocity;
    const double C = FMath::Cos(W * DeltaSeconds);
    const double S = FMath::Sin(W * DeltaSeconds);
    const double E = FMath::Exp(-static_cast<double>(Decay) * DeltaSeconds);

    Value = static_cast<float>(Target + E * (X * C + (V + Decay * X) / W * S));
    Velocity = static_cast<float>(E * (V * C - (Omega * Omega * X + Decay * V) / W * S));
    return Value;
}
