#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "AshCharactersTypes.h"
#include "AshCharactersGait.h"
#include "AshCharactersPresentationComponent.generated.h"

class UAnimSequence;
class UAshTripoShade;
class UAshWatchmanOutfitComponent;
class UAshCharactersCameraComponent;
class UPointLightComponent;
class UMeshComponent;
class UPrimitiveComponent;
class USkeletalMesh;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
    FAshCharactersFootPlantSignature, EAshCharactersFoot, Foot, float, GaitPhase);

/**
 * Additive character/camera presentation for a Pawn.
 *
 * Integration contract:
 *   - Pawn creates/attaches this component (usually to its root).
 *   - Each frame, after simulation advancement, call TickPerformance(...), passing walk/camera state, day observation and
 *     up to one FAshGhostObservation per ghost.
 *   - The component owns no input, collision, navigation or control rotation. All
 *     meshes are NoCollision. The camera is not activated for the viewport here.
 *
 * This component does not tick by default; the caller remains authoritative and can
 * keep existing PIE/input tests deterministic. Call SetPresentationEnabled(false) to
 * remove all character visuals without touching the Pawn or simulation.
 */
UCLASS(ClassGroup = (Ashen), meta = (BlueprintSpawnableComponent))
class ASHENWATCH_API UAshCharactersPresentationComponent : public USceneComponent
{
    GENERATED_BODY()

public:
    UAshCharactersPresentationComponent();

    virtual void OnRegister() override;
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

    /** Generic immediate performance tick (preassembled walk/day observations). */
    UFUNCTION(BlueprintCallable, Category = "Ash|Characters")
    void TickPerformance(
        const FAshCharactersWalkState& Walk,
        const FAshCharactersDayObservation& Day,
        const TArray<FAshGhostObservation>& Ghosts,
        float DeltaSeconds);

    /**
     * Canonical Pawn integration tick. Uses the existing Ashen::FWalker/FDayState
     * directly. ViewPitch is positive up. The Day state is only read/projected and is
     * never modified. This overload applies immediately and does not require component
     * tick to be enabled.
     */
    void TickPerformance(
        const Ashen::FWalker& Walker,
        const Ashen::FDayState& Day,
        const TArray<FAshGhostObservation>& Ghosts,
        float ViewYawRadians,
        float ViewPitchRadians,
        float ForwardInput,
        float StrafeInput,
        bool bSprint,
        float DeltaSeconds);

    /** Backward-compatible alias for the same generic immediate tick. */
    UFUNCTION(BlueprintCallable, Category = "Ash|Characters")
    void UpdatePresentation(
        const FAshCharactersWalkState& Walk,
        const FAshCharactersDayObservation& Day,
        const TArray<FAshGhostObservation>& Ghosts,
        float DeltaSeconds);

    /** Compatibility adapter; forwards to the canonical TickPerformance overload. */
    void UpdateFromWalker(
        const Ashen::FWalker& Walker,
        const Ashen::FDayState& Day,
        float ViewYawRadians,
        float ViewPitchRadians,
        float ForwardInput,
        float StrafeInput,
        bool bSprint,
        const TArray<FAshGhostObservation>& Ghosts,
        float DeltaSeconds);

    /** Cache-only helpers if a caller prefers to drive ApplyQueuedPresentation itself. */
    UFUNCTION(BlueprintCallable, Category = "Ash|Characters")
    void SetWalkState(const FAshCharactersWalkState& Walk);

    UFUNCTION(BlueprintCallable, Category = "Ash|Characters")
    void SetDayObservation(const FAshCharactersDayObservation& Day);

    UFUNCTION(BlueprintCallable, Category = "Ash|Characters")
    void SetGhostObservations(const TArray<FAshGhostObservation>& Ghosts);

    UFUNCTION(BlueprintCallable, Category = "Ash|Characters")
    void ClearGhosts();

    UFUNCTION(BlueprintCallable, Category = "Ash|Characters")
    void SetPresentationEnabled(bool bEnabled);

    UFUNCTION(BlueprintPure, Category = "Ash|Characters")
    bool IsPresentationEnabled() const { return bPresentationEnabled; }

    UFUNCTION(BlueprintCallable, Category = "Ash|Characters")
    void SetWatchmanModel(EAshCharactersWatchmanModel Model);

    UFUNCTION(BlueprintPure, Category = "Ash|Characters")
    EAshCharactersWatchmanModel GetWatchmanModel() const { return WatchmanModel; }

    UFUNCTION(BlueprintPure, Category = "Ash|Characters")
    UAshCharactersCameraComponent* GetOverShoulderCamera() const { return OverShoulderCamera; }

    UFUNCTION(BlueprintPure, Category = "Ash|Characters")
    USkeletalMeshComponent* GetWatchmanMeshComponent() const { return WatchmanMesh; }

    /** Unlike the animation leader this returns the actual render proxy after an outfit swap. */
    USkeletalMeshComponent* GetRenderedWatchmanMesh() const;

    /** Actual displacement-derived speed used by the gait (m/s). */
    UFUNCTION(BlueprintPure, Category = "Ash|Characters|Gait")
    float GetWatchmanMeasuredSpeed() const { return MeasuredSpeedMps; }

    UFUNCTION(BlueprintPure, Category = "Ash|Characters|Gait")
    float GetWatchmanGaitPhase() const { return WatchmanGaitPhase; }

    UFUNCTION(BlueprintPure, Category = "Ash|Characters|Gait")
    EAshCharactersGaitState GetWatchmanGaitState() const { return WatchmanGaitState; }

    /** Presentation stride from the footfall planner, metres per step. */
    UFUNCTION(BlueprintPure, Category = "Ash|Characters|Gait")
    float GetWatchmanStrideMeters() const { return LastGaitOutput.StrideMeters; }

    /** Distance-driven source cycle rate, cycles per second. */
    UFUNCTION(BlueprintPure, Category = "Ash|Characters|Gait")
    float GetWatchmanCadenceHz() const { return LastGaitOutput.CadenceHz; }

    UFUNCTION(BlueprintPure, Category = "Ash|Characters|Gait")
    bool IsWatchmanFootPlanted(EAshCharactersFoot Foot) const;

    /** True only when the baked gait proxy and its two-bone foot solve are active. */
    UFUNCTION(BlueprintPure, Category = "Ash|Characters|Gait")
    bool IsWatchmanGaitIKActive() const { return bUsingWatchmanGaitInstance; }

    /** Baked source contact markers are Left=0.0, Right=0.5. */
    UFUNCTION(BlueprintPure, Category = "Ash|Characters|Gait")
    float GetFootPlantPhase(EAshCharactersFoot Foot) const { return Foot == EAshCharactersFoot::Left ? 0.0f : 0.5f; }

    UFUNCTION(BlueprintPure, Category = "Ash|Characters|Gait")
    int32 GetFootPlantCount(EAshCharactersFoot Foot) const;

    void SetLocomotionHeading(float Radians) { DrivenHeading=Radians; bDrivenHeading=true; }
    float GetLocomotionHeading() const { return LastWatchmanYawRadians; }
    bool UsesWarden() const { return bWarden; }
    float GetMeshForwardOffset() const { return bWarden ? WardenForwardOffset : HunterVisualYawOffsetDegrees; }
    void BindGameplayLantern(UPointLightComponent* Light) { GameplayLanternLight = Light; }
    FVector GetLanternEmitterWorld() const { return LanternEmitterWorld; }

    /** World-space foot/ankle bone location for a caller-side footstep fallback. */
    UFUNCTION(BlueprintPure, Category = "Ash|Characters|Gait")
    bool GetWatchmanFootWorldLocation(EAshCharactersFoot Foot, FVector& OutWorldLocation) const;

    /** Fired once per source contact crossing while moving. */
    UPROPERTY(BlueprintAssignable, Category = "Ash|Characters|Gait")
    FAshCharactersFootPlantSignature OnFootPlant;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Characters")
    EAshCharactersWatchmanModel WatchmanModel = EAshCharactersWatchmanModel::HyperWarden;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Characters|Watchman")
    float WatchmanTargetHeightCm = 175.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Characters|Watchman")
    float HunterVisualYawOffsetDegrees = -90.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Characters|Watchman")
    float TripoVisualYawOffsetDegrees = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Characters|Watchman")
    float GreyTargetHeightCm = 215.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Characters|Watchman")
    float LanternTargetHeightCm = 32.0f;

    /**
     * Original silhouette: two-sided fabric hood, mantle and cloak, fitted over
     * the calibrated hunter. Disable to show only the underlying skeletal mesh.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Characters|Watchman")
    bool bShowWatchmanOutfit = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Characters|Ghosts")
    bool bShowGreyGhost = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Characters|Ghosts")
    bool bShowWraith = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Characters|Watchman")
    bool bEnableLanternLight = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Characters|Watchman")
    float LanternLightIntensity = 750.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Characters|Watchman")
    float LanternLightRadiusCm = 700.0f;

protected:
    // Configurable original assets. Paths are set in the constructor and can be
    // overridden per component in C++/Blueprints without changing the project module.
    UPROPERTY(EditAnywhere, Category = "Characters|Assets")
    TSoftObjectPtr<USkeletalMesh> HunterMeshAsset;

    UPROPERTY(EditAnywhere, Category = "Characters|Assets")
    TSoftObjectPtr<UAnimSequence> HunterIdleAsset;

    UPROPERTY(EditAnywhere, Category = "Characters|Assets")
    TSoftObjectPtr<USkeletalMesh> TripoWatchmanMeshAsset;

    UPROPERTY(EditAnywhere, Category = "Characters|Assets")
    TSoftObjectPtr<UAnimSequence> TripoIdleAsset;

    UPROPERTY(EditAnywhere, Category = "Characters|Assets")
    TSoftObjectPtr<UAnimSequence> TripoWalkAsset;

    UPROPERTY(EditAnywhere, Category = "Characters|Assets")
    TSoftObjectPtr<UAnimSequence> TripoRunAsset;

    UPROPERTY(EditAnywhere, Category = "Characters|Assets")
    TSoftObjectPtr<USkeletalMesh> HunterGaitMeshAsset;

    UPROPERTY(EditAnywhere, Category = "Characters|Assets")
    TSoftObjectPtr<UAnimSequence> HunterGaitIdleAsset;

    UPROPERTY(EditAnywhere, Category = "Characters|Assets")
    TSoftObjectPtr<UAnimSequence> HunterWalkAsset;

    UPROPERTY(EditAnywhere, Category = "Characters|Assets")
    TSoftObjectPtr<UAnimSequence> HunterJogAsset;

    UPROPERTY(EditAnywhere, Category = "Characters|Assets")
    TSoftObjectPtr<UAnimSequence> HunterSprintAsset;

    UPROPERTY(EditAnywhere, Category = "Characters|Assets")
    TSoftObjectPtr<UStaticMesh> LanternAsset;

private:
    void EnsureVisuals();
    void LoadPresentationAssets();
    void ApplyWatchmanModel();
    void CalibrateWatchmanMesh();
    void HideAllVisuals();
    void ApplyQueuedPresentation(float DeltaSeconds);
    void ApplyWatchman(float DeltaSeconds);
    void ConfigureWatchmanGaitAnimInstance();
    void BuildWatchmanGaitAnimInput(FAshWatchmanGaitAnimInput& OutInput) const;
    void EmitGaitPlantEvents(const FAshWatchmanGaitOutput& Gait, bool bReset);
    void ApplyLanternAndLight();
    void ConfigureMesh(UPrimitiveComponent* Mesh, bool bCastShadow = true) const;
    void ConfigureSkeletalMesh(USkeletalMeshComponent* Mesh) const;
    void CreateDynamicMaterials(UMeshComponent* Mesh);
    void SetWatchmanSequence(UAnimSequence* Sequence, float PlayRate, bool bLooping);
    FName FindBoneContaining(const TArray<FString>& Needles) const;
    void NormalizeStaticMesh(UStaticMeshComponent* Mesh, float TargetHeightCm, float YawOffsetDegrees) const;
    const FAshGhostObservation* FindGhost(EAshGhostKind Kind) const;

    // Scene roots. All are runtime-created children of this component.
    UPROPERTY(Transient) TObjectPtr<USceneComponent> WatchmanVisualRoot;
    UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> WatchmanMesh;
    UPROPERTY(Transient) TObjectPtr<UAshWatchmanOutfitComponent> WatchmanOutfit;
    bool bOutfitBound = false;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> LanternMesh;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> LanternWickCards;
    bool bAuthoredHandLantern = false;
    FVector LanternEmitterWorld = FVector::ZeroVector;
    UPROPERTY(Transient) TObjectPtr<UPointLightComponent> LanternLight;

    UPROPERTY(Transient) TObjectPtr<UAshTripoShade> GreyShade;
    UPROPERTY(Transient) TObjectPtr<UAshTripoShade> DarkShade;

    UPROPERTY(Transient) TObjectPtr<UAshCharactersCameraComponent> OverShoulderCamera;

    UPROPERTY(Transient) TObjectPtr<USkeletalMesh> LoadedHunterMesh;
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> LoadedHunterIdle;
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> LoadedHunterWalk;
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> LoadedHunterJog;
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> LoadedHunterSprint;
    UPROPERTY(Transient) TObjectPtr<USkeletalMesh> LoadedTripoWatchman;
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> LoadedTripoIdle;
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> LoadedTripoWalk;
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> LoadedTripoRun;
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> ActiveWatchmanAnim;
    FAshCharactersWalkState CachedWalk;
    FAshCharactersDayObservation CachedDay;
    TArray<FAshGhostObservation> CachedGhosts;

    FName WatchmanRightHandBone;
    FName WatchmanPalmBone;
    float LanternRaiseAlpha = 0.f;
    FDelegateHandle LanternBoneUpdateHandle;
    UPROPERTY(Transient) TObjectPtr<UPointLightComponent> GameplayLanternLight;
    FName WatchmanLeftFootBone;
    FName WatchmanRightFootBone;
    FAshWatchmanGaitBoneSet WatchmanGaitBones;
    FVector PreviousPresentationLocation = FVector::ZeroVector;
    float WatchmanGaitPhase = 0.0f;
    float MeasuredSpeedMps = 0.0f;
    EAshCharactersGaitState WatchmanGaitState = EAshCharactersGaitState::Idle;
    FAshWatchmanGaitSolver GaitSolver;
    FAshWatchmanGaitOutput LastGaitOutput;
    int32 PreviousGaitPlantIds[2] = {-1, -1};
    int32 FootPlantCounts[2] = {0, 0};
    bool bHasPreviousGaitPlants = false;
    bool bHasPreviousPresentationLocation = false;
    float PresentationTime = 0.0f;
    float LastWatchmanYawRadians = 0.0f;
    bool bHasWatchmanYaw = false;
    bool bWarden=false;
    bool bWardenHasPose=false;
    float WardenForwardOffset=0.f, WardenScale=1.f, WardenPhase=0.f, WardenActivity=0.f, WardenRunAlpha=0.f, PreviousWardenYaw=0.f;
    FVector PreviousWardenLocation=FVector::ZeroVector;
    UPROPERTY(Transient) TObjectPtr<USkeletalMesh> WardenSkin;
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> WardenIdle;
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> WardenWalk;
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> WardenRun;
    void ApplyWardenPerformance(float Dt);
    bool bDrivenHeading=false;
    float DrivenHeading=0.f;
    bool bWatchmanNeedsCalibration = false;
    bool bWatchmanScaleCalibrated = false;
    bool bUsingWatchmanGaitInstance = false;
    float WatchmanCalibrationStableSeconds = 0.0f;
    bool bVisualsCreated = false;
    bool bAssetsLoadAttempted = false;
    bool bAssetsLoaded = false;
    bool bPresentationEnabled = true;
};
