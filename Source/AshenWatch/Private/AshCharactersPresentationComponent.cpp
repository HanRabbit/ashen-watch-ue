#include "AshCharactersPresentationComponent.h"

#include "AshCharactersCameraComponent.h"
#include "AshWatchmanOutfitComponent.h"
#include "AshCollision.h"
#include "AshTripoShade.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/MeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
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

float SmoothWatchmanYaw(const float Current, const float Target, const float DeltaSeconds)
{
    const float Delta = FMath::FindDeltaAngleRadians(Current, Target);
    const float Error = FMath::Abs(Delta);
    constexpr float Rate = 14.0f;
    constexpr float Limit = 12.0f;
    const float CappedTime = FMath::Max(0.0f, (Error - Limit / Rate) / Limit);
    const float Travel = Limit * FMath::Min(DeltaSeconds, CappedTime)
        + FMath::Min(Error, Limit / Rate)
            * (1.0f - FMath::Exp(-Rate * FMath::Max(0.0f, DeltaSeconds - CappedTime)));
    return Current + FMath::Sign(Delta) * Travel;
}
}

UAshCharactersPresentationComponent::UAshCharactersPresentationComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
    bAutoActivate = true;

    const TCHAR* Root = TEXT("/Game/ThreePlayable/Characters");
    HunterMeshAsset = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(FString::Printf(
        TEXT("%s/Hunter/hunter/SkeletalMeshes/hunter.hunter"), Root)));
    HunterIdleAsset = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(FString::Printf(
        TEXT("%s/Hunter/hunter/SkeletalMeshes/hunter_Anim.hunter_Anim"), Root)));

    TripoWatchmanMeshAsset = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(FString::Printf(
        TEXT("%s/TripoWatchkeeper/tripo-watchkeeper/SkeletalMeshes/tripo-watchkeeper.tripo-watchkeeper"), Root)));
    TripoIdleAsset = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(FString::Printf(
        TEXT("%s/TripoWatchkeeper/tripo-watchkeeper/SkeletalMeshes/tripo-watchkeeperstanding_relax.tripo-watchkeeperstanding_relax"), Root)));
    TripoWalkAsset = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(FString::Printf(
        TEXT("%s/TripoWatchkeeper/tripo-watchkeeper/SkeletalMeshes/tripo-watchkeeperwalk.tripo-watchkeeperwalk"), Root)));
    TripoRunAsset = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(FString::Printf(
        TEXT("%s/TripoWatchkeeper/tripo-watchkeeper/SkeletalMeshes/tripo-watchkeeperrun.tripo-watchkeeperrun"), Root)));

    HunterGaitMeshAsset = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(FString::Printf(
        TEXT("%s/HunterGait/hunter_gait/SkeletalMeshes/hunter_gait.hunter_gait"), Root)));
    HunterGaitIdleAsset = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(FString::Printf(
        TEXT("%s/HunterGait/hunter_gait/SkeletalMeshes/hunter_gaitIdle.hunter_gaitIdle"), Root)));
    HunterWalkAsset = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(FString::Printf(
        TEXT("%s/HunterGait/hunter_gait/SkeletalMeshes/hunter_gaitAW_Watchman_Walk.hunter_gaitAW_Watchman_Walk"), Root)));
    HunterJogAsset = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(FString::Printf(
        TEXT("%s/HunterGait/hunter_gait/SkeletalMeshes/hunter_gaitAW_Watchman_Jog.hunter_gaitAW_Watchman_Jog"), Root)));
    HunterSprintAsset = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(FString::Printf(
        TEXT("%s/HunterGait/hunter_gait/SkeletalMeshes/hunter_gaitAW_Watchman_Sprint.hunter_gaitAW_Watchman_Sprint"), Root)));

    LanternAsset = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(
        TEXT("/Game/ThreePlayable/DayProps/StaticMeshes/SM_AW_Prop_pickLantern.SM_AW_Prop_pickLantern")));
}

void UAshCharactersPresentationComponent::OnRegister()
{
    Super::OnRegister();
    EnsureVisuals();
}

void UAshCharactersPresentationComponent::BeginPlay()
{
    Super::BeginPlay();
    EnsureVisuals();
    LoadPresentationAssets();
    if (WatchmanMesh)
        LanternBoneUpdateHandle = WatchmanMesh->RegisterOnBoneTransformsFinalizedDelegate(
            FOnBoneTransformsFinalizedMultiCast::FDelegate::CreateUObject(this, &UAshCharactersPresentationComponent::ApplyLanternAndLight));
}

void UAshCharactersPresentationComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (WatchmanMesh && LanternBoneUpdateHandle.IsValid())
        WatchmanMesh->UnregisterOnBoneTransformsFinalizedDelegate(LanternBoneUpdateHandle);
    LanternBoneUpdateHandle.Reset();
    GameplayLanternLight = nullptr;
    Super::EndPlay(Reason);
}

void UAshCharactersPresentationComponent::EnsureVisuals()
{
    if (bVisualsCreated)
    {
        return;
    }

    AActor* Owner = GetOwner();
    if (!Owner)
    {
        return;
    }

    WatchmanVisualRoot = CreateOwnedComponent<USceneComponent>(Owner, this, TEXT("WatchmanVisualRoot"));
    WatchmanMesh = CreateOwnedComponent<USkeletalMeshComponent>(Owner, WatchmanVisualRoot, TEXT("WatchmanMesh"));
    WatchmanOutfit = CreateOwnedComponent<UAshWatchmanOutfitComponent>(Owner, WatchmanVisualRoot, TEXT("WatchmanOutfit"));
    LanternMesh = CreateOwnedComponent<UStaticMeshComponent>(Owner, this, TEXT("WatchmanLantern"));
    LanternLight = CreateOwnedComponent<UPointLightComponent>(Owner, this, TEXT("WatchmanLanternLight"));

    GreyShade=CreateOwnedComponent<UAshTripoShade>(Owner,this,TEXT("TripoGrey"));
    DarkShade=CreateOwnedComponent<UAshTripoShade>(Owner,this,TEXT("TripoBlack"));
    OverShoulderCamera = CreateOwnedComponent<UAshCharactersCameraComponent>(Owner, this, TEXT("OverShoulderCamera"));
    if (OverShoulderCamera)
    {
        OverShoulderCamera->bAutoActivate = false;
        OverShoulderCamera->SetActive(false);
    }

    ConfigureSkeletalMesh(WatchmanMesh);
    ConfigureMesh(LanternMesh);
    if (LanternLight)
    {
        LanternLight->SetMobility(EComponentMobility::Movable);
        LanternLight->SetLightColor(FLinearColor(1.0f, 0.63f, 0.31f));
        LanternLight->SetIntensity(LanternLightIntensity);
        LanternLight->SetAttenuationRadius(LanternLightRadiusCm);
        LanternLight->SetCastShadows(false);
        LanternLight->SetVisibility(false);
    }
    HideAllVisuals();
    bVisualsCreated = true;
}

void UAshCharactersPresentationComponent::LoadPresentationAssets()
{
    if (bAssetsLoadAttempted)
    {
        return;
    }
    bAssetsLoadAttempted = true;

    const FString Rig=TEXT("/Game/ThreePlayable/Characters/VeiledWarden/AW_VeiledWarden/SkeletalMeshes/AW_VeiledWarden");
    WardenSkin=LoadObject<USkeletalMesh>(nullptr,*Rig);
    WardenIdle=LoadObject<UAnimSequence>(nullptr,TEXT("/Game/ThreePlayable/Characters/WardenLocomotion/AW_WardenVigil"));
    if (!WardenIdle)
    {
        UE_LOG(LogTemp, Warning, TEXT("Warden vigil missing; using single-pose fallback"));
        WardenIdle=LoadObject<UAnimSequence>(nullptr,*(Rig+TEXT("Idle")));
    }
    else
        UE_LOG(LogTemp, Display, TEXT("ASH_WARDEN_VIGIL %.2fs"), WardenIdle->GetPlayLength());
    const FString Patrol=TEXT("/Game/ThreePlayable/Characters/WardenLocomotion/AW_Patrol");
    WardenWalk=LoadObject<UAnimSequence>(nullptr,*(Patrol+TEXT("Walk")));
    WardenRun=LoadObject<UAnimSequence>(nullptr,TEXT("/Game/ThreePlayable/Characters/WardenLocomotion/AW_WardenFieldRun"));
    USkeletalMesh* OriginalHunter = HunterMeshAsset.LoadSynchronous();
    USkeletalMesh* GaitHunter = HunterGaitMeshAsset.LoadSynchronous();
    LoadedHunterMesh = GaitHunter ? GaitHunter : OriginalHunter;
    LoadedHunterIdle = GaitHunter ? HunterGaitIdleAsset.LoadSynchronous() : HunterIdleAsset.LoadSynchronous();
    if (!LoadedHunterIdle && GaitHunter)
    {
        LoadedHunterIdle = HunterIdleAsset.LoadSynchronous();
    }
    LoadedHunterWalk = HunterWalkAsset.LoadSynchronous();
    LoadedHunterJog = HunterJogAsset.LoadSynchronous();
    LoadedHunterSprint = HunterSprintAsset.LoadSynchronous();
    LoadedTripoWatchman = TripoWatchmanMeshAsset.LoadSynchronous();
    LoadedTripoIdle = TripoIdleAsset.LoadSynchronous();
    LoadedTripoWalk = TripoWalkAsset.LoadSynchronous();
    LoadedTripoRun = TripoRunAsset.LoadSynchronous();
    UStaticMesh* LoadedLantern = LanternAsset.LoadSynchronous();
    // Do not replace the world pickup: the authored cage is seated in the animated palm only.
    if (GetWorld() && GetWorld()->GetMapName().Contains(TEXT("ThreePlayable")) &&
        !FParse::Param(FCommandLine::Get(), TEXT("AshReviewLegacyHandLantern")))
    {
        auto* Cage = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/ThreePlayable/CinematicDressing/SM_WatchLantern.SM_WatchLantern"));
        auto* Flame = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/ThreePlayable/Atmosphere/Materials/M_AshAtmosphereFlame.M_AshAtmosphereFlame"));
        auto* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
        if (Cage && Cage->GetNumTriangles(0) >= 175000 && Cage->GetMaterial(0) && Flame && Plane && LanternMesh)
        {
            auto* Fire = UMaterialInstanceDynamic::Create(Flame, this);
            Fire->SetScalarParameterValue(TEXT("Intensity"), 2.75f);
            Fire->SetScalarParameterValue(TEXT("Opacity"), .92f);
            for (int32 Axis = 0; Axis < 2; ++Axis)
            {
                auto* Card = CreateOwnedComponent<UStaticMeshComponent>(GetOwner(), LanternMesh, TEXT("OilWickFlame"));
                if (!Card) continue;
                ConfigureMesh(Card, false);
                Card->SetStaticMesh(Plane);
                Card->SetMaterial(0, Fire);
                Card->bAffectDistanceFieldLighting = false;
                Card->bVisibleInRayTracing = false;
                LanternWickCards.Add(Card);
            }
            LoadedLantern = Cage;
            bAuthoredHandLantern = true;
            UE_LOG(LogTemp, Display, TEXT("ASH_HELD_LANTERN_MOUNTED triangles=%d wick_cards=%d height_cm=%.1f"), Cage->GetNumTriangles(0), LanternWickCards.Num(), LanternTargetHeightCm);
        }
    }


    if (GreyShade) GreyShade->Bind(false,GreyTargetHeightCm);
    if (DarkShade) DarkShade->Bind(true,182.f);
    if (LanternMesh && LoadedLantern)
    {
        LanternMesh->SetStaticMesh(LoadedLantern);
        NormalizeStaticMesh(LanternMesh, LanternTargetHeightCm, 0.0f);
        LanternMesh->AddLocalOffset(FVector(0.0f, 0.0f, -LanternTargetHeightCm));
    }

    ApplyWatchmanModel();

    CreateDynamicMaterials(WatchmanMesh);
    CreateDynamicMaterials(LanternMesh);
    bAssetsLoaded = true;
    HideAllVisuals();
}

void UAshCharactersPresentationComponent::ApplyWatchmanModel()
{
    if (!WatchmanMesh)
    {
        return;
    }

    bool bHunter = WatchmanModel == EAshCharactersWatchmanModel::OriginalHunter;
    if (bHunter && !LoadedHunterMesh && LoadedTripoWatchman)
    {
        bHunter = false;
    }
    else if (!bHunter && !LoadedTripoWatchman && LoadedHunterMesh)
    {
        bHunter = true;
    }
    USkeletalMesh* Mesh = bHunter ? LoadedHunterMesh.Get() : LoadedTripoWatchman.Get();
    if (!Mesh)
    {
        Mesh = LoadedHunterMesh ? LoadedHunterMesh.Get() : LoadedTripoWatchman.Get();
    }
    bWarden=WatchmanModel==EAshCharactersWatchmanModel::HyperWarden && WardenSkin && WardenIdle && WardenWalk && WardenRun;
    if (bWarden) Mesh=WardenSkin;
    if (!Mesh)
    {
        WatchmanMesh->SetVisibility(false, true);
        return;
    }

    WatchmanMesh->SetSkeletalMeshAsset(Mesh);
    WatchmanMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
    // Imported/rest bounds are not dependable for this Mixamo glTF. Start at identity
    // and calibrate from the live component bounds once the first pose is applied.
    WatchmanMesh->SetRelativeScale3D(FVector::OneVector);
    WatchmanMesh->SetRelativeLocation(FVector::ZeroVector);
    WatchmanMesh->SetRelativeRotation(FRotator(0.0f, bHunter ? HunterVisualYawOffsetDegrees : TripoVisualYawOffsetDegrees, 0.0f));
    ActiveWatchmanAnim = nullptr;
    bWatchmanNeedsCalibration = true;
    bWatchmanScaleCalibrated = false;
    WatchmanCalibrationStableSeconds = 0.0f;
    bHasWatchmanYaw = false;
    bHasPreviousGaitPlants = false;
    GaitSolver.Reset();
    LastGaitOutput = FAshWatchmanGaitOutput();
    // Do not substring-match "handR": the Hunter hierarchy visits LEFT HandRing1
    // before RightHand. A finger on the opposite arm is not a valid wrist effector.
    auto ExactJoint = [this](std::initializer_list<const TCHAR*> Names) -> FName
    {
        for (int32 I=0; I<WatchmanMesh->GetNumBones(); ++I)
        {
            const FName Name = WatchmanMesh->GetBoneName(I);
            FString Token = Name.ToString();
            Token.RemoveFromStart(TEXT("mixamorig_")); Token.RemoveFromStart(TEXT("mixamorig:"));
            int32 Cut;
            if (Token.FindLastChar(TEXT('_'),Cut) && Token.Mid(Cut+1).IsNumeric()) Token.LeftInline(Cut);
            for (const TCHAR* Candidate : Names) if (Token.Equals(Candidate,ESearchCase::IgnoreCase)) return Name;
        }
        return NAME_None;
    };
    WatchmanRightHandBone = ExactJoint({TEXT("RightHand"), TEXT("handR"), TEXT("R_Hand"), TEXT("hand_r")});
    WatchmanLeftFootBone = FindBoneContaining(TArray<FString>{TEXT("LeftFoot"), TEXT("L_Foot"), TEXT("footL")});
    WatchmanRightFootBone = FindBoneContaining(TArray<FString>{TEXT("RightFoot"), TEXT("R_Foot"), TEXT("footR")});

    WatchmanGaitBones = FAshWatchmanGaitBoneSet();
    WatchmanGaitBones.CarryArm = ExactJoint({TEXT("RightArm"), TEXT("UpperArm_R")});
    WatchmanGaitBones.CarryForearm = ExactJoint({TEXT("RightForeArm"), TEXT("LowerArm_R")});
    WatchmanGaitBones.CarryHand = WatchmanMesh->GetParentBone(WatchmanRightHandBone) == WatchmanGaitBones.CarryForearm &&
        WatchmanMesh->GetParentBone(WatchmanGaitBones.CarryForearm) == WatchmanGaitBones.CarryArm ? WatchmanRightHandBone : NAME_None;
    WatchmanPalmBone = ExactJoint({TEXT("RightHandMiddle1"), TEXT("Middle_01_R")});
    WatchmanGaitBones.CarryPalm = WatchmanPalmBone;
    UE_LOG(LogTemp, Display, TEXT("ASH_WATCHMAN_CARRY_BONES upper=%s fore=%s wrist=%s palm=%s"), *WatchmanGaitBones.CarryArm.ToString(), *WatchmanGaitBones.CarryForearm.ToString(), *WatchmanRightHandBone.ToString(), *WatchmanPalmBone.ToString());
    WatchmanGaitBones.Hips = FindBoneContaining(TArray<FString>{TEXT("Hips"), TEXT("Hip")});
    WatchmanGaitBones.UpLeg[0] = FindBoneContaining(TArray<FString>{TEXT("LeftUpLeg"), TEXT("L_Thigh")});
    WatchmanGaitBones.UpLeg[1] = FindBoneContaining(TArray<FString>{TEXT("RightUpLeg"), TEXT("R_Thigh")});
    WatchmanGaitBones.Leg[0] = FindBoneContaining(TArray<FString>{TEXT("LeftLeg"), TEXT("L_Calf")});
    WatchmanGaitBones.Leg[1] = FindBoneContaining(TArray<FString>{TEXT("RightLeg"), TEXT("R_Calf")});
    WatchmanGaitBones.Foot[0] = WatchmanLeftFootBone;
    WatchmanGaitBones.Foot[1] = WatchmanRightFootBone;
    WatchmanGaitBones.Toe[0] = FindBoneContaining(TArray<FString>{TEXT("LeftToeBase"), TEXT("LeftToe"), TEXT("L_ToeBase")});
    WatchmanGaitBones.Toe[1] = FindBoneContaining(TArray<FString>{TEXT("RightToeBase"), TEXT("RightToe"), TEXT("R_ToeBase")});

    if (bWarden)
    {
        const auto& Ref=Mesh->GetRefSkeleton();
        auto Rest=[&](FName Name){ const int32 I=Ref.FindBoneIndex(Name); return I==INDEX_NONE ? FVector::ZeroVector : Ref.GetBoneAbsoluteTransform(I).GetTranslation(); };
        const FVector Toes=Rest(WatchmanGaitBones.Toe[0])+Rest(WatchmanGaitBones.Toe[1])-Rest(WatchmanLeftFootBone)-Rest(WatchmanRightFootBone);
        WardenForwardOffset=-Toes.Rotation().Yaw;
        const FBox Box=Mesh->GetImportedBounds().GetBox();
        WardenScale=180.f/FMath::Max(1.,Box.GetSize().Z);
        WatchmanMesh->SetRelativeTransform(FTransform(FRotator(0,WardenForwardOffset,0),FVector(0,0,-Box.Min.Z*WardenScale),FVector(WardenScale)));
        bWatchmanNeedsCalibration=false; bWatchmanScaleCalibrated=true; bWardenHasPose=false;
        UE_LOG(LogTemp,Display,TEXT("ASH_WARDEN_SURFACE %s"),*GetNameSafe(WatchmanMesh->GetMaterial(0)));
        UE_LOG(LogTemp,Display,TEXT("ASH_WARDEN_MOUNTED skin=%s joints=%d height=%.1fcm scale=%.3f ground=%.2f forward_offset=%.2f walk=%.3fs run=%.3fs clips=%s/%s"),*Mesh->GetName(),Ref.GetNum(),Box.GetSize().Z*WardenScale,WardenScale,-Box.Min.Z*WardenScale,WardenForwardOffset,WardenWalk->GetPlayLength(),WardenRun->GetPlayLength(),*WardenWalk->GetName(),*WardenRun->GetName());
    }
    ConfigureWatchmanGaitAnimInstance();

    bOutfitBound = false;
    if (WatchmanOutfit) WatchmanOutfit->SetOutfitVisible(false);
}

void UAshCharactersPresentationComponent::TickPerformance(
    const FAshCharactersWalkState& Walk,
    const FAshCharactersDayObservation& Day,
    const TArray<FAshGhostObservation>& Ghosts,
    const float DeltaSeconds)
{
    EnsureVisuals();
    LoadPresentationAssets();

    float EffectiveSpeed = Walk.SpeedMetersPerSecond;
    if (bHasPreviousPresentationLocation && DeltaSeconds > 1.e-4f)
    {
        const float Travel = FMath::Sqrt(FMath::Square(Walk.LocationMeters.X - PreviousPresentationLocation.X) + FMath::Square(Walk.LocationMeters.Z - PreviousPresentationLocation.Z));
        EffectiveSpeed = (Travel > 0.002f) ? FMath::Clamp(Travel / DeltaSeconds, 0.0f, 5.0f) : 0.0f;
    }
    PreviousPresentationLocation = Walk.LocationMeters;
    bHasPreviousPresentationLocation = true;

    MeasuredSpeedMps = EffectiveSpeed;
    CachedWalk = Walk;
    CachedWalk.SpeedMetersPerSecond = EffectiveSpeed;
    CachedDay = Day;
    CachedGhosts = Ghosts;

    if (!bPresentationEnabled)
    {
        HideAllVisuals();
        return;
    }

    ApplyQueuedPresentation(FMath::Clamp(DeltaSeconds, 0.0f, 0.1f));
}

void UAshCharactersPresentationComponent::TickPerformance(
    const Ashen::FWalker& Walker,
    const Ashen::FDayState& Day,
    const TArray<FAshGhostObservation>& Ghosts,
    const float ViewYawRadians,
    const float ViewPitchRadians,
    const float ForwardInput,
    const float StrafeInput,
    const bool bSprint,
    const float DeltaSeconds)
{
    const float InputMagnitude = FMath::Min(
        1.0f, FMath::Sqrt(ForwardInput * ForwardInput + StrafeInput * StrafeInput));
    const float Speed = InputMagnitude * (bSprint ? 3.1f : 1.8f);

    FAshCharactersWalkState Walk;
    Walk.LocationMeters = FVector(Walker.X, Walker.Y, Walker.Z);
    Walk.FacingYawRadians = ViewYawRadians;
    Walk.ViewYawRadians = ViewYawRadians;
    Walk.ViewPitchRadians = ViewPitchRadians;
    Walk.ForwardInput = ForwardInput;
    Walk.StrafeInput = StrafeInput;
    Walk.SpeedMetersPerSecond = Speed;
    Walk.bSprint = bSprint;
    Walk.bMoving = InputMagnitude > 0.01f;
    Walk.Floor = AshCharactersFloorFromSim(Walker.Floor);

    TickPerformance(Walk, AshCharactersDayFromState(Day), Ghosts, DeltaSeconds);
}

void UAshCharactersPresentationComponent::UpdatePresentation(
    const FAshCharactersWalkState& Walk,
    const FAshCharactersDayObservation& Day,
    const TArray<FAshGhostObservation>& Ghosts,
    const float DeltaSeconds)
{
    TickPerformance(Walk, Day, Ghosts, DeltaSeconds);
}

void UAshCharactersPresentationComponent::UpdateFromWalker(
    const Ashen::FWalker& Walker,
    const Ashen::FDayState& Day,
    const float ViewYawRadians,
    const float ViewPitchRadians,
    const float ForwardInput,
    const float StrafeInput,
    const bool bSprint,
    const TArray<FAshGhostObservation>& Ghosts,
    const float DeltaSeconds)
{
    TickPerformance(
        Walker, Day, Ghosts, ViewYawRadians, ViewPitchRadians,
        ForwardInput, StrafeInput, bSprint, DeltaSeconds);
}

void UAshCharactersPresentationComponent::SetWalkState(const FAshCharactersWalkState& Walk)
{
    CachedWalk = Walk;
}

void UAshCharactersPresentationComponent::SetDayObservation(const FAshCharactersDayObservation& Day)
{
    CachedDay = Day;
}

void UAshCharactersPresentationComponent::SetGhostObservations(const TArray<FAshGhostObservation>& Ghosts)
{
    CachedGhosts = Ghosts;
}

void UAshCharactersPresentationComponent::ClearGhosts()
{
    CachedGhosts.Reset();
}

void UAshCharactersPresentationComponent::SetPresentationEnabled(const bool bEnabled)
{
    bPresentationEnabled = bEnabled;
    if (!bEnabled)
    {
        HideAllVisuals();
    }
}

void UAshCharactersPresentationComponent::SetWatchmanModel(const EAshCharactersWatchmanModel Model)
{
    if (WatchmanModel == Model)
    {
        return;
    }
    WatchmanModel = Model;
    EnsureVisuals();
    LoadPresentationAssets();
    ApplyWatchmanModel();
}

void UAshCharactersPresentationComponent::ApplyQueuedPresentation(const float DeltaSeconds)
{
    PresentationTime += DeltaSeconds;

    if (!bPresentationEnabled)
    {
        HideAllVisuals();
        return;
    }

    if (OverShoulderCamera)
    {
        OverShoulderCamera->UpdateOverShoulderCamera(CachedWalk, CachedDay, DeltaSeconds);
    }

    const float TargetRaise = CachedDay.bHasLantern && CachedDay.bLanternRaised ? 1.f : 0.f;
    LanternRaiseAlpha = FMath::Lerp(LanternRaiseAlpha, TargetRaise, 1.f - FMath::Exp(-9.f * FMath::Max(0.f, DeltaSeconds)));
    ApplyWatchman(DeltaSeconds);
    if (GreyShade) GreyShade->Perform(bShowGreyGhost?FindGhost(EAshGhostKind::Grey):nullptr,DeltaSeconds);
    if (DarkShade) DarkShade->Perform(bShowWraith?FindGhost(EAshGhostKind::Wraith):nullptr,DeltaSeconds);
    ApplyLanternAndLight();
}

void UAshCharactersPresentationComponent::ConfigureWatchmanGaitAnimInstance()
{
    bUsingWatchmanGaitInstance = false;
    if (!WatchmanMesh)
    {
        return;
    }

    const bool bHunterMesh = WatchmanMesh->GetSkeletalMeshAsset() == LoadedHunterMesh.Get();
    const bool bCanUseGait = bHunterMesh
        && LoadedHunterWalk
        && LoadedHunterJog
        && LoadedHunterSprint
        && WatchmanGaitBones.IsValid();
    if (bCanUseGait || (bWarden && WatchmanGaitBones.IsValid()))
    {
        WatchmanMesh->SetAnimInstanceClass(UAshWatchmanGaitAnimInstance::StaticClass());
        if (UAshWatchmanGaitAnimInstance* Instance = Cast<UAshWatchmanGaitAnimInstance>(WatchmanMesh->GetAnimInstance()))
        {
            if (bWarden) Instance->ConfigureSequences(WardenIdle,WardenWalk,nullptr,WardenRun);
            else Instance->ConfigureSequences(LoadedHunterIdle, LoadedHunterWalk, LoadedHunterJog, LoadedHunterSprint);
            Instance->ConfigureBones(WatchmanGaitBones);
            bUsingWatchmanGaitInstance = true;
            ActiveWatchmanAnim = nullptr;
            return;
        }
    }

    // Tripo fallback and any native-anim-instance failure retain the old
    // single-node path, but its playback is still driven by the new cadence.
    WatchmanMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
    ActiveWatchmanAnim = nullptr;
}

void UAshCharactersPresentationComponent::BuildWatchmanGaitAnimInput(FAshWatchmanGaitAnimInput& OutInput) const
{
    OutInput = FAshWatchmanGaitAnimInput();
    OutInput.Bones = WatchmanGaitBones;
    OutInput.WorldForward = AshCharactersYawToWorld(LastWatchmanYawRadians).Vector();
    OutInput.WorldRight = FRotator(0.0f, FMath::RadiansToDegrees(LastWatchmanYawRadians) - 90.0f, 0.0f)
        .RotateVector(FVector(0.0f, 1.0f, 0.0f));
    OutInput.LanternRaiseAlpha = LanternRaiseAlpha;
    if (LanternRaiseAlpha > .001f && WatchmanMesh && !WatchmanGaitBones.CarryArm.IsNone())
    {
        const FVector Shoulder = WatchmanMesh->GetBoneLocation(WatchmanGaitBones.CarryArm);
        const FVector Target = Shoulder + OutInput.WorldForward * 43. + OutInput.WorldRight * 10. + FVector::UpVector * 16.;
        const Ashen::FDoors Doors{CachedDay.bGatehouseDoorOpen,CachedDay.bGateDoorOpen,CachedDay.bChapelFrontDoorOpen};
        const double T = Ashen::ShoulderCameraClearT(Shoulder.X*.01,-Shoulder.Y*.01,Shoulder.Z*.01,
            Target.X*.01,-Target.Y*.01,Target.Z*.01,Doors);
        OutInput.LanternReachFraction = T >= 1. ? 1.f : FMath::Clamp(float(T - .10), .2f, 1.f);
    }
    OutInput.Phase = LastGaitOutput.Phase;
    OutInput.IdlePositionSeconds = PresentationTime;
    OutInput.PelvisOffsetCm = LastGaitOutput.PelvisOffsetCm;
    OutInput.ActorYawRadians = LastWatchmanYawRadians;
    for (int32 Side = 0; Side < 2; ++Side)
    {
        OutInput.WorldSoleCm[Side] = AshCharactersSimToWorld(LastGaitOutput.Feet[Side].Position);
        OutInput.FootYawRadians[Side] = LastGaitOutput.Feet[Side].YawRadians;
        OutInput.FootPitchRadians[Side] = LastGaitOutput.Feet[Side].PitchRadians;
        OutInput.bFootPlanted[Side] = LastGaitOutput.Feet[Side].bPlanted;
        const bool bTransitioningFoot = LastGaitOutput.bStopping
            || LastGaitOutput.bDirectionChanged
            || LastGaitOutput.TurnRecovery > 0.01f;
        OutInput.FootAlignWeight[Side] = LastGaitOutput.Feet[Side].bPlanted
            ? 1.0f
            : (bTransitioningFoot
                ? FMath::Lerp(0.25f, 1.0f, LastGaitOutput.LandingWeight[Side])
                : 0.0f);
    }
    for (int32 Index = 0; Index < 4; ++Index)
    {
        OutInput.Weights[Index] = LastGaitOutput.Weights[Index];
    }
    // These are the measured Hunter boot offsets from characters.ts: the sole
    // marker sits 11.65 cm below and 9.5 cm ahead of the ankle.
    OutInput.AnkleHeightCm = 11.65f;
    OutInput.SoleForwardCm = 9.5f;
    OutInput.bUseFootIK = true;
}

void UAshCharactersPresentationComponent::EmitGaitPlantEvents(const FAshWatchmanGaitOutput& Gait, const bool bReset)
{
    if (!bHasPreviousGaitPlants || bReset)
    {
        for (int32 Side = 0; Side < 2; ++Side)
        {
            PreviousGaitPlantIds[Side] = Gait.Feet[Side].PlantId;
        }
        bHasPreviousGaitPlants = true;
        return;
    }

    for (int32 Side = 0; Side < 2; ++Side)
    {
        if (Gait.Feet[Side].bPlanted && Gait.Feet[Side].PlantId != PreviousGaitPlantIds[Side])
        {
            ++FootPlantCounts[Side];
            OnFootPlant.Broadcast(
                Side == 0 ? EAshCharactersFoot::Left : EAshCharactersFoot::Right,
                Gait.Phase);
        }
        PreviousGaitPlantIds[Side] = Gait.Feet[Side].PlantId;
    }
}

void UAshCharactersPresentationComponent::ApplyWatchman(const float DeltaSeconds)
{
    if (!WatchmanVisualRoot || !WatchmanMesh || !bAssetsLoaded)
    {
        return;
    }

    if (bDrivenHeading) { LastWatchmanYawRadians=DrivenHeading; bHasWatchmanYaw=true; }
    else if (!bHasWatchmanYaw)
    {
        LastWatchmanYawRadians = CachedWalk.FacingYawRadians;
        bHasWatchmanYaw = true;
    }
    else
    {
        LastWatchmanYawRadians = SmoothWatchmanYaw(
            LastWatchmanYawRadians, CachedWalk.FacingYawRadians, DeltaSeconds);
    }

    if (bWarden) { ApplyWardenPerformance(DeltaSeconds); return; }

    // Match characters.ts: smooth the visible facing first, then plan the feet
    // in that display frame so root and contact orientation cannot fight.
    GaitSolver.Update(CachedWalk.LocationMeters, LastWatchmanYawRadians, DeltaSeconds);
    LastGaitOutput = GaitSolver.GetOutput();
    WatchmanGaitPhase = LastGaitOutput.Phase;
    EmitGaitPlantEvents(LastGaitOutput, LastGaitOutput.bResetThisFrame);

    const float Speed = LastGaitOutput.SpeedMps;
    if (LastGaitOutput.Weights[3] > 0.25f)
    {
        WatchmanGaitState = EAshCharactersGaitState::Sprint;
    }
    else if (LastGaitOutput.Weights[2] > 0.25f)
    {
        WatchmanGaitState = EAshCharactersGaitState::Jog;
    }
    else if (LastGaitOutput.Weights[1] > 0.04f || LastGaitOutput.PivotWeight > 0.04f)
    {
        WatchmanGaitState = EAshCharactersGaitState::Walk;
    }
    else
    {
        WatchmanGaitState = EAshCharactersGaitState::Idle;
    }

    const float PhaseAngle = LastGaitOutput.Phase * 2.0f * PI;
    const float TransitionWeight = FMath::Clamp(LastGaitOutput.TurnRecovery / 0.32f, 0.0f, 1.0f);
    const float GaitLeanWeight = 0.35f * LastGaitOutput.Weights[2]
        + 0.50f * LastGaitOutput.Weights[3];
    const float AccelLeanWeight = FMath::Clamp(
        FMath::Max(TransitionWeight, GaitLeanWeight), 0.0f, 1.0f);
    const float AccelLean = FMath::Clamp(
        LastGaitOutput.AccelerationForwardMps2 * 0.065f, -1.2f, 1.2f) * AccelLeanWeight;
    const float BrakeLean = LastGaitOutput.Brace * 1.6f;
    const float LeanDegrees = FMath::Clamp(
        FMath::Min(3.0f, Speed * 1.0f) + AccelLean + BrakeLean, -1.5f, 6.0f);
    // Keep the authored/stable walk sway unchanged. Support roll is only a
    // transition aid; applying it during straight walking pushed the planted
    // leg toward its reach clamp and increased rendered ankle drift.
    const float TransitionSupport = LastGaitOutput.SupportBlend * 0.20f
        * FMath::Clamp(LastGaitOutput.Brace * 4.0f, 0.0f, 1.0f);
    const float SwayDegrees = FMath::Sin(PhaseAngle) * FMath::Min(1.4f, Speed * 0.4f)
        - TransitionSupport
        + FMath::Clamp(LastGaitOutput.AccelerationLateralMps2 * 0.045f, -0.8f, 0.8f)
            * AccelLeanWeight;
    const FVector BaseWorld = AshCharactersSimToWorld(CachedWalk.LocationMeters);
    const FRotator WorldRotation(
        -LeanDegrees,
        FMath::RadiansToDegrees(LastWatchmanYawRadians) - 90.0f,
        SwayDegrees);
    WatchmanVisualRoot->SetWorldLocationAndRotation(BaseWorld, WorldRotation);

    const bool bCameraCanOcclude = OverShoulderCamera && OverShoulderCamera->IsCameraUpdateEnabled();
    const bool bWatchmanVisible = !bCameraCanOcclude || OverShoulderCamera->GetLastBoomDistanceM() > 0.85f;
    const bool bShowAux = bWatchmanVisible
        && bShowWatchmanOutfit
        && WatchmanModel == EAshCharactersWatchmanModel::OriginalHunter;
    // The original skeleton still animates as leader. Do not unhide its render
    // proxy every tick only to re-hide it when the fitted body takes over.
    WatchmanVisualRoot->SetVisibility(bWatchmanVisible, false);
    const bool bMaskedLeader = bShowAux && bOutfitBound && WatchmanOutfit && WatchmanOutfit->IsCinematicHoodActive();
    WatchmanMesh->SetVisibility(bWatchmanVisible && !bMaskedLeader, false);

    if (bUsingWatchmanGaitInstance)
    {
        if (UAshWatchmanGaitAnimInstance* Instance = Cast<UAshWatchmanGaitAnimInstance>(WatchmanMesh->GetAnimInstance()))
        {
            FAshWatchmanGaitAnimInput Input;
            BuildWatchmanGaitAnimInput(Input);
            Instance->SetGaitInput(Input);
        }
        else
        {
            bUsingWatchmanGaitInstance = false;
            ActiveWatchmanAnim = nullptr;
        }
    }

    if (!bUsingWatchmanGaitInstance)
    {
        UAnimSequence* Sequence = nullptr;
        float Rate = 1.0f;
        const bool bTripoMesh = LoadedTripoWatchman
            && WatchmanMesh->GetSkeletalMeshAsset() == LoadedTripoWatchman.Get();
        if (!bTripoMesh)
        {
            Sequence = LoadedHunterIdle.Get();
            if (WatchmanGaitState == EAshCharactersGaitState::Walk && LoadedHunterWalk)
            {
                Sequence = LoadedHunterWalk.Get();
            }
            else if (WatchmanGaitState == EAshCharactersGaitState::Jog && LoadedHunterJog)
            {
                Sequence = LoadedHunterJog.Get();
            }
            else if (WatchmanGaitState == EAshCharactersGaitState::Sprint && LoadedHunterSprint)
            {
                Sequence = LoadedHunterSprint.Get();
            }
        }
        else
        {
            Sequence = LoadedTripoIdle.Get();
            if (WatchmanGaitState == EAshCharactersGaitState::Sprint && LoadedTripoRun)
            {
                Sequence = LoadedTripoRun.Get();
            }
            else if (WatchmanGaitState != EAshCharactersGaitState::Idle && LoadedTripoWalk)
            {
                Sequence = LoadedTripoWalk.Get();
            }
        }

        if (Sequence && WatchmanGaitState != EAshCharactersGaitState::Idle && LastGaitOutput.CadenceHz > 0.01f)
        {
            Rate = FMath::Clamp(LastGaitOutput.CadenceHz * Sequence->GetPlayLength(), 0.15f, 4.0f);
        }
        SetWatchmanSequence(Sequence, Rate, true);
    }

    if (bWatchmanNeedsCalibration && (ActiveWatchmanAnim || bUsingWatchmanGaitInstance))
    {
        WatchmanCalibrationStableSeconds += FMath::Max(0.0f, DeltaSeconds);
    }
    CalibrateWatchmanMesh();
    if (WatchmanOutfit)
    {
        // Binding on the import ref pose would attach to a ~21cm character instead of the evaluated Hunter.
        if (bShowAux && !bOutfitBound && !bWatchmanNeedsCalibration)
        {
            WatchmanOutfit->InitializeForWatchman(WatchmanMesh, WatchmanVisualRoot);
            bOutfitBound = WatchmanOutfit->IsOutfitInitialized();
        }
        if (bShowAux && bOutfitBound)
        {
            FAshWatchmanOutfitMotion Motion;
            Motion.ForwardSpeedMps = LastGaitOutput.ForwardSpeedMps;
            Motion.LateralSpeedMps = LastGaitOutput.LateralSpeedMps;
            Motion.ForwardAccelerationMps2 = FMath::Clamp(LastGaitOutput.AccelerationForwardMps2, -16.0f, 16.0f);
            Motion.LateralAccelerationMps2 = FMath::Clamp(LastGaitOutput.AccelerationLateralMps2, -16.0f, 16.0f);
            Motion.TurnRateRadPerSec = LastGaitOutput.TurnRateRadians;
            Motion.RunBlend = LastGaitOutput.Weights[2] + LastGaitOutput.Weights[3];
            Motion.Activity01 = 1.0f - LastGaitOutput.Weights[0];
            WatchmanOutfit->TickOutfit(DeltaSeconds, Motion);
        }
        WatchmanOutfit->SetOutfitVisible(bShowAux && bOutfitBound);
    }
}

USkeletalMeshComponent* UAshCharactersPresentationComponent::GetRenderedWatchmanMesh() const
{
    if (WatchmanOutfit)
        if (auto* Follower = WatchmanOutfit->GetVisibleHoodBody()) return Follower;
    return WatchmanMesh && WatchmanMesh->IsVisible() ? WatchmanMesh.Get() : nullptr;
}

void UAshCharactersPresentationComponent::CalibrateWatchmanMesh()
{
    if (!bWatchmanNeedsCalibration || !WatchmanMesh || !WatchmanVisualRoot || !WatchmanMesh->GetSkeletalMeshAsset())
    {
        return;
    }

    // Never measure the imported reference pose. Mixamo's glTF ref bounds are
    // ~21 cm here while the evaluated animated skeleton is normal human scale.
    // Requiring a stable clip for 150 ms also avoids reading a half-swapped pose.
    if (WatchmanCalibrationStableSeconds < 0.15f)
    {
        return;
    }

    WatchmanMesh->UpdateBounds();
    FBoxSphereBounds MeshBounds = WatchmanMesh->GetBounds();
    const float CurrentHeight = MeshBounds.BoxExtent.Z * 2.0f;
    if (!bWatchmanScaleCalibrated)
    {
        // Sanity gate: retry on later frames rather than amplifying a stale or
        // half-evaluated pose. Normal imported scale here is roughly 0.95..1.05.
        if (CurrentHeight < 50.0f || CurrentHeight > 400.0f)
        {
            return;
        }
        const float Correction = WatchmanTargetHeightCm / CurrentHeight;
        if (!FMath::IsFinite(Correction) || Correction < 0.6f || Correction > 1.6f)
        {
            return;
        }
        if (FMath::Abs(Correction - 1.0f) > 0.005f)
        {
            WatchmanMesh->SetRelativeScale3D(WatchmanMesh->GetRelativeScale3D() * Correction);
            WatchmanMesh->UpdateBounds();
            MeshBounds = WatchmanMesh->GetBounds();
        }
        bWatchmanScaleCalibrated = true;
        UE_LOG(LogTemp, Log,
            TEXT("AshCharacters watchman scale calibrated: animated=%.1fcm correction=%.4f final=%.1fcm"),
            CurrentHeight,
            Correction,
            MeshBounds.BoxExtent.Z * 2.0f);
    }

    // Center X/Y and seat the animated lowest point at the visual root. This
    // compensates both the odd Mixamo import bounds and the additive cloak origin.
    const FVector RootWorld = WatchmanVisualRoot->GetComponentLocation();
    const FVector BottomCenter(
        MeshBounds.Origin.X,
        MeshBounds.Origin.Y,
        MeshBounds.Origin.Z - MeshBounds.BoxExtent.Z);
    const FVector DeltaWorld = RootWorld - BottomCenter;
    const FVector LocalDelta = WatchmanVisualRoot->GetComponentTransform().InverseTransformVector(DeltaWorld);
    WatchmanMesh->AddRelativeLocation(LocalDelta);
    WatchmanMesh->UpdateBounds();
    UE_LOG(LogTemp, Log,
        TEXT("AshCharacters watchman grounded: localOffset=(%.1f,%.1f,%.1f)cm"),
        LocalDelta.X,
        LocalDelta.Y,
        LocalDelta.Z);
    bWatchmanNeedsCalibration = false;
}

void UAshCharactersPresentationComponent::ApplyLanternAndLight()
{
    if (!LanternMesh || !WatchmanMesh || !bAssetsLoaded)
    {
        return;
    }

    const bool bCameraCanOcclude = OverShoulderCamera && OverShoulderCamera->IsCameraUpdateEnabled();
    const bool bBodyVisible = !bCameraCanOcclude || OverShoulderCamera->GetLastBoomDistanceM() > 0.85f;
    const bool bLanternVisible = bPresentationEnabled && CachedDay.bHasLantern && bBodyVisible;

    FVector LanternWorld = FVector::ZeroVector;
    if (!WatchmanRightHandBone.IsNone())
    {
        LanternWorld = WatchmanMesh->GetBoneLocation(WatchmanRightHandBone);
        if (!WatchmanPalmBone.IsNone())
            LanternWorld = FMath::Lerp(LanternWorld, WatchmanMesh->GetBoneLocation(WatchmanPalmBone), .75);
    }
    else
    {
        const FRotator RootRotation = AshCharactersYawToWorld(LastWatchmanYawRadians);
        const FRotationMatrix Basis(RootRotation);
        LanternWorld = AshCharactersSimToWorld(CachedWalk.LocationMeters)
            + Basis.GetUnitAxis(EAxis::X) * 20.0f
            + Basis.GetUnitAxis(EAxis::Y) * 32.0f
            + FVector(0.0f, 0.0f, 92.0f);
    }
    LanternWorld.Z -= WatchmanPalmBone.IsNone() ? 3.f : 1.f;

    const FRotator LampFacing = AshCharactersYawToWorld(LastWatchmanYawRadians);
    // Only the legacy pickup has its vertices baked in gatehouse coordinates. The
    // new asset has a measured bail grip and exposed wick (its source PBR is opaque).
    const FVector GripLocal(-.233876, 1.160058, 94.484298);
    const FVector WickLocal(-4.624820, -2.470016, -35.053819);
    const bool bLit = bLanternVisible && CachedDay.bLanternOn && CachedDay.LanternOil > 0.f;
    LanternEmitterWorld = LanternWorld - FVector(0, 0, 16);
    if (const UStaticMesh* Lamp = LanternMesh->GetStaticMesh())
    {
        const FBox LampBounds = Lamp->GetBoundingBox();
        const FVector Handle = bAuthoredHandLantern ? GripLocal : FVector(LampBounds.GetCenter().X, LampBounds.GetCenter().Y, LampBounds.Max.Z);
        // Rebuild an absolute transform: ignore any previous component scale/attachment motion.
        const double S = LanternTargetHeightCm / FMath::Max(LampBounds.GetSize().Z, 1.);
        const FTransform Xf(LampFacing, LanternWorld - LampFacing.RotateVector(Handle * S), FVector(S));
        // An opaque proxy for a frosted chimney must not project its cage from the wick inside it.
        // Only the emitting prop is exempt; when extinguished its silhouette casts normally again.
        if (bool(LanternMesh->CastShadow) == bLit) LanternMesh->SetCastShadow(!bLit);
        LanternMesh->SetWorldTransform(Xf);
        LanternMesh->SetVisibility(bLanternVisible, false);
        if (bAuthoredHandLantern)
        {
            const FVector Tip = Xf.TransformPosition(WickLocal);
            LanternEmitterWorld = Tip + FVector(0, 0, 1.6);
            for (int32 I=0; I<LanternWickCards.Num(); ++I)
            {
                UStaticMeshComponent* Card = LanternWickCards[I];
                Card->SetVisibility(bLit);
                // Card extends 2.4cm from the top of the actual wick, not from the cage centre.
                const FRotator Facing = FRotationMatrix::MakeFromXY(LampFacing.RotateVector(I ? FVector::ForwardVector : FVector::RightVector), -FVector::UpVector).Rotator();
                Card->SetWorldTransform(FTransform(Facing, Tip + FVector(0,0,1.15), FVector(.014,.024,1.)));
            }
        }
    }
    if (GameplayLanternLight) GameplayLanternLight->SetWorldLocation(LanternEmitterWorld);

    if (LanternLight)
    {
        LanternLight->SetVisibility(bLanternVisible && bEnableLanternLight && bLit);
        LanternLight->SetWorldLocation(LanternWorld + FVector(0.0f, 0.0f, -10.0f));
        if (bLit)
        {
            const float Flicker = 0.9f + 0.07f * FMath::Sin(PresentationTime * 12.7f)
                + 0.05f * FMath::Sin(PresentationTime * 27.1f + 2.0f);
            const float LowOil = CachedDay.LanternOil < 20.0f
                ? 0.55f + 0.45f * FMath::Abs(FMath::Sin(PresentationTime * 5.0f))
                : 1.0f;
            LanternLight->SetIntensity(LanternLightIntensity * Flicker * LowOil);
            LanternLight->SetAttenuationRadius(CachedDay.bLanternRaised ? LanternLightRadiusCm * 1.3f : LanternLightRadiusCm);
        }
    }
}

void UAshCharactersPresentationComponent::HideAllVisuals()
{
    if (WatchmanVisualRoot) { WatchmanVisualRoot->SetVisibility(false, true); }
    if (LanternMesh) { LanternMesh->SetVisibility(false, true); }
    if(GreyShade) GreyShade->Perform(nullptr,0);
    if(DarkShade) DarkShade->Perform(nullptr,0);
    if (LanternLight) { LanternLight->SetVisibility(false); }
}

void UAshCharactersPresentationComponent::ConfigureMesh(UPrimitiveComponent* Mesh, const bool bCastShadow) const
{
    if (!Mesh)
    {
        return;
    }

    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->SetCanEverAffectNavigation(false);
    Mesh->SetCastShadow(bCastShadow);
    Mesh->SetReceivesDecals(false);
    Mesh->SetVisibility(false, true);
}

void UAshCharactersPresentationComponent::ConfigureSkeletalMesh(USkeletalMeshComponent* Mesh) const
{
    if (!Mesh)
    {
        return;
    }

    ConfigureMesh(Mesh, true);
    Mesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
    Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Mesh->SetBoundsScale(1.0f);
}

void UAshCharactersPresentationComponent::CreateDynamicMaterials(UMeshComponent* Mesh)
{
    if (!Mesh)
    {
        return;
    }

    const int32 MaterialCount = Mesh->GetNumMaterials();
    for (int32 Index = 0; Index < MaterialCount; ++Index)
    {
        Mesh->CreateAndSetMaterialInstanceDynamic(Index);
    }
}

void UAshCharactersPresentationComponent::SetWatchmanSequence(
    UAnimSequence* Sequence,
    const float PlayRate,
    const bool bLooping)
{
    if (!WatchmanMesh || !Sequence)
    {
        return;
    }

    if (WatchmanMesh->GetAnimationMode() != EAnimationMode::AnimationSingleNode)
    {
        WatchmanMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
    }

    if (ActiveWatchmanAnim != Sequence)
    {
        const float Phase = FMath::Fmod(WatchmanGaitPhase, 1.0f);
        WatchmanMesh->PlayAnimation(Sequence, bLooping);
        ActiveWatchmanAnim = Sequence;
        if (bWatchmanNeedsCalibration)
        {
            WatchmanCalibrationStableSeconds = 0.0f;
        }
        if (UAnimSingleNodeInstance* SingleNode = Cast<UAnimSingleNodeInstance>(WatchmanMesh->GetAnimInstance()))
        {
            SingleNode->SetPosition(Phase * Sequence->GetPlayLength());
        }
    }

    if (UAnimSingleNodeInstance* SingleNode = Cast<UAnimSingleNodeInstance>(WatchmanMesh->GetAnimInstance()))
    {
        SingleNode->SetPlayRate(PlayRate);
    }
}

FName UAshCharactersPresentationComponent::FindBoneContaining(const TArray<FString>& Needles) const
{
    if (!WatchmanMesh)
    {
        return NAME_None;
    }

    for (int32 BoneIndex = 0; BoneIndex < WatchmanMesh->GetNumBones(); ++BoneIndex)
    {
        const FName BoneName = WatchmanMesh->GetBoneName(BoneIndex);
        const FString Name = BoneName.ToString();
        for (const FString& Needle : Needles)
        {
            if (Name.Contains(Needle, ESearchCase::IgnoreCase))
            {
                return BoneName;
            }
        }
    }
    return NAME_None;
}

void UAshCharactersPresentationComponent::NormalizeStaticMesh(
    UStaticMeshComponent* Mesh,
    const float TargetHeightCm,
    const float YawOffsetDegrees) const
{
    if (!Mesh || !Mesh->GetStaticMesh() || TargetHeightCm <= 1.0f)
    {
        return;
    }

    const FBox MeshBounds = Mesh->GetStaticMesh()->GetBoundingBox();
    const float Height = MeshBounds.Max.Z - MeshBounds.Min.Z;
    const float Scale = Height > 0.01f ? TargetHeightCm / Height : 1.0f;
    const FVector Center = MeshBounds.GetCenter();
    Mesh->SetRelativeScale3D(FVector(Scale));
    Mesh->SetRelativeLocation(FVector(-Center.X * Scale, -Center.Y * Scale, -MeshBounds.Min.Z * Scale));
    Mesh->SetRelativeRotation(FRotator(0.0f, YawOffsetDegrees, 0.0f));
}

int32 UAshCharactersPresentationComponent::GetFootPlantCount(const EAshCharactersFoot Foot) const
{
    return FootPlantCounts[Foot == EAshCharactersFoot::Left ? 0 : 1];
}

bool UAshCharactersPresentationComponent::IsWatchmanFootPlanted(const EAshCharactersFoot Foot) const
{
    return LastGaitOutput.Feet[Foot == EAshCharactersFoot::Left ? 0 : 1].bPlanted;
}

bool UAshCharactersPresentationComponent::GetWatchmanFootWorldLocation(
    const EAshCharactersFoot Foot,
    FVector& OutWorldLocation) const
{
    if (!WatchmanMesh)
    {
        return false;
    }
    const FName Bone = Foot == EAshCharactersFoot::Left ? WatchmanLeftFootBone : WatchmanRightFootBone;
    if (Bone.IsNone())
    {
        return false;
    }
    OutWorldLocation = WatchmanMesh->GetBoneLocation(Bone);
    return true;
}

const FAshGhostObservation* UAshCharactersPresentationComponent::FindGhost(const EAshGhostKind Kind) const
{
    for (const FAshGhostObservation& Ghost : CachedGhosts)
    {
        if (Ghost.Kind == Kind)
        {
            return &Ghost;
        }
    }
    return nullptr;
}
