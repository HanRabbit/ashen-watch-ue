#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "AshWatchmanOutfitComponent.generated.h"

class USkeletalMesh;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * Motion inputs for the Web-authored watchman cloak. These are the render-space
 * equivalents of WatchmanPace fields used by src/render/characters.ts:
 *   forward, lateral, accelForward, accelLateral, turn, run, activity.
 */
USTRUCT(BlueprintType)
struct ASHENWATCH_API FAshWatchmanOutfitMotion
{
    GENERATED_BODY()

    /** Signed planar speed along the actor's visual forward (+X after import). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash|Watchman|Outfit")
    float ForwardSpeedMps = 0.0f;

    /** Signed planar speed along the actor's right (+Y after import). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash|Watchman|Outfit")
    float LateralSpeedMps = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash|Watchman|Outfit")
    float ForwardAccelerationMps2 = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash|Watchman|Outfit")
    float LateralAccelerationMps2 = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash|Watchman|Outfit")
    float TurnRateRadPerSec = 0.0f;

    /** 0 = walk, 1 = sprint; the Web renderer's WatchmanPace.run. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash|Watchman|Outfit", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float RunBlend = 0.0f;

    /** Web WatchmanPace.activity, 0..1. Drives the material-space hem flutter. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash|Watchman|Outfit", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float Activity01 = 0.0f;
};

/**
 * Independent watchman outfit driver for the live-exported Web garments.
 *
 * It intentionally does not live in, or modify, AshCharactersPresentationComponent.
 * Integration:
 *   1. Attach this component beneath WatchmanVisualRoot.
 *   2. After the Hunter skeletal mesh has its first stable animated pose, call
 *      InitializeForWatchman(WatchmanMesh, WatchmanVisualRoot).
 *   3. Call TickOutfit(DeltaSeconds, Motion) from the owner's performance tick.
 *
 * The three static meshes are the exact hood/mantle/cloak groups exported from
 * Web commit a7de377. Hood follows the Head bone; mantle and cloak follow Spine2.
 * The cloak pivot is at actor-local (-2.1, 0, 2.5) cm relative to Spine2.
 */
UCLASS(ClassGroup = (Ashen), meta = (BlueprintSpawnableComponent))
class ASHENWATCH_API UAshWatchmanOutfitComponent : public USceneComponent
{
    GENERATED_BODY()

public:
    UAshWatchmanOutfitComponent();

    virtual void OnRegister() override;
    virtual void OnUnregister() override;
    virtual void BeginPlay() override;

    /** Re-bind to a Hunter mesh. Pass the visual root (not the rotated mesh) as AnchorSpace. */
    UFUNCTION(BlueprintCallable, Category = "Ash|Watchman|Outfit")
    void InitializeForWatchman(USkeletalMeshComponent* InWatchmanMesh, USceneComponent* InAnchorSpace = nullptr);

    /** Recompute the fixed bone-relative anchor transforms from the current pose. */
    UFUNCTION(BlueprintCallable, Category = "Ash|Watchman|Outfit")
    void ResetAnchors();

    /** Immediate, caller-driven update; this component has no autonomous tick. */
    UFUNCTION(BlueprintCallable, Category = "Ash|Watchman|Outfit")
    void TickOutfit(float DeltaSeconds, const FAshWatchmanOutfitMotion& Motion);

    UFUNCTION(BlueprintCallable, Category = "Ash|Watchman|Outfit")
    void SetOutfitVisible(bool bNewVisible);

    UFUNCTION(BlueprintPure, Category = "Ash|Watchman|Outfit")
    bool IsOutfitInitialized() const { return bHeadAnchorReady && bChestAnchorReady; }

    UFUNCTION(BlueprintPure, Category = "Ash|Watchman|Outfit")
    FName GetResolvedHeadBoneName() const { return ResolvedHeadBoneName; }

    UFUNCTION(BlueprintPure, Category = "Ash|Watchman|Outfit")
    FName GetResolvedChestBoneName() const { return ResolvedChestBoneName; }

    /** True only when both the optional hood shell and its compatible masked Hunter body loaded. */
    UFUNCTION(BlueprintPure, Category = "Ash|Watchman|Outfit")
    bool IsCinematicHoodActive() const { return bCinematicHoodActive; }

    /** The visible skin, if the cropped follower has replaced the animation leader. */
    USkeletalMeshComponent* GetVisibleHoodBody() const;

    /** Exact Web targets: pitch around Web +X/UE +Y, roll around Web +Z/UE -X. */
    static void ComputeCloakSwingTargets(const FAshWatchmanOutfitMotion& Motion, float& OutPitchRadians, float& OutRollRadians);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash|Watchman|Outfit|Anchors")
    FName HeadBoneName;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash|Watchman|Outfit|Anchors")
    FName ChestBoneName;

    /** Web cloakPivot.position (0, 0.025, 0.021) m after the +X-forward basis conversion. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash|Watchman|Outfit|Anchors")
    FVector CloakPivotOffsetCm = FVector(-2.1f, 0.0f, 2.5f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash|Watchman|Outfit|Motion")
    float HangingOmega = 10.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash|Watchman|Outfit|Motion")
    float HangingDecay = 6.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash|Watchman|Outfit|Motion")
    FName CloakTimeParameterName;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash|Watchman|Outfit|Motion")
    FName CloakSwayParameterName;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash|Watchman|Outfit|Assets")
    TSoftObjectPtr<UStaticMesh> HoodMeshAsset;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash|Watchman|Outfit|Assets")
    TSoftObjectPtr<UStaticMesh> MantleMeshAsset;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash|Watchman|Outfit|Assets")
    TSoftObjectPtr<UStaticMesh> CloakMeshAsset;

    /**
     * Optional cinematic replacement. It is gated on both assets and a
     * compatible skeleton. Missing/invalid assets leave the original outfit
     * completely in place.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash|Watchman|Outfit|CinematicHood")
    TSoftObjectPtr<UStaticMesh> HoodShellMeshAsset;

    /** Optional index-only Hunter render mesh with the tall hat/hair removed. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash|Watchman|Outfit|CinematicHood")
    TSoftObjectPtr<USkeletalMesh> HoodBodyMeshAsset;

    /** Per-component opt-in; the default is safe when either imported asset is absent. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash|Watchman|Outfit|CinematicHood")
    bool bEnableCinematicHoodShell = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash|Watchman|Outfit|Visibility")
    bool bOutfitVisible = true;

private:
    void EnsureVisuals();
    void EnsureOwnedComponentsRegistered();
    void EnsureMeshesLoaded();
    void EnsureCinematicHoodLoaded();
    void EnsureAnchors();
    void ApplyMotionToMaterials() const;
    FName ResolveBoneName(const FName& Preferred, const TCHAR* FallbackNeedle) const;
    FVector ComputeAnchorRelativeScale(const FTransform& BoneWorldTransform, const FVector& DesiredWorldScale) const;
    static float UpdateHangingAngle(float& Value, float& Velocity, float Target, float DeltaSeconds, float Omega, float Decay);

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ash|Watchman|Outfit|Components", meta = (AllowPrivateAccess = "true"))
    TObjectPtr<USceneComponent> HeadAnchor;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ash|Watchman|Outfit|Components", meta = (AllowPrivateAccess = "true"))
    TObjectPtr<USceneComponent> ChestAnchor;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ash|Watchman|Outfit|Components", meta = (AllowPrivateAccess = "true"))
    TObjectPtr<USceneComponent> CloakPivot;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ash|Watchman|Outfit|Components", meta = (AllowPrivateAccess = "true"))
    TObjectPtr<UStaticMeshComponent> HoodMesh;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ash|Watchman|Outfit|Components", meta = (AllowPrivateAccess = "true"))
    TObjectPtr<UStaticMeshComponent> MantleMesh;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ash|Watchman|Outfit|Components", meta = (AllowPrivateAccess = "true"))
    TObjectPtr<UStaticMeshComponent> CloakMesh;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ash|Watchman|Outfit|Components", meta = (AllowPrivateAccess = "true"))
    TObjectPtr<UStaticMeshComponent> HoodShellMesh;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ash|Watchman|Outfit|Components", meta = (AllowPrivateAccess = "true"))
    TObjectPtr<USkeletalMeshComponent> HoodBodyMesh;

    TWeakObjectPtr<USkeletalMeshComponent> WatchmanMesh;
    TWeakObjectPtr<USceneComponent> AnchorSpace;

    FName ResolvedHeadBoneName;
    FName ResolvedChestBoneName;

    float ElapsedSeconds = 0.0f;
    float CloakPitchRadians = 0.0f;
    float CloakPitchVelocity = 0.0f;
    float CloakRollRadians = 0.0f;
    float CloakRollVelocity = 0.0f;
    float CloakSway = 0.0f;

    bool bVisualsCreated = false;
    bool bMeshesLoaded = false;
    bool bHeadAnchorReady = false;
    bool bChestAnchorReady = false;
    bool bLoggedMissingMeshes = false;
    bool bCinematicAssetsAttempted = false;
    bool bCinematicHoodActive = false;
    bool bBareHoodReview = false;
    bool bLoggedCinematicHoodUnavailable = false;
    bool bOriginalWatchmanVisibilityCaptured = false;
    bool bOriginalWatchmanMeshVisible = true;
};
