#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraComponent.h"
#include "AshCharactersTypes.h"
#include "AshCharactersCameraComponent.generated.h"

class UStaticMeshComponent;

USTRUCT(BlueprintType)
struct ASHENWATCH_API FAshCharactersCameraSettings
{
    GENERATED_BODY()

    /** Metres, matching src/render/camera.ts. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
    float DistanceM = 3.4f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
    float ShoulderOffsetM = 0.78f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
    float PivotHeightM = 1.62f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
    float VerticalFieldOfViewDeg = 55.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
    float CollisionMarginM = 0.25f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
    float SprintDistanceM = 0.42f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
    float WalkSpeedMps = 1.8f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
    float SprintSpeedMps = 3.1f;

    /** Original lens uses a 16:9 horizontal FOV. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
    float ReferenceAspectRatio = 16.0f / 9.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
    float MaxYawRateRadiansPerSecond = 4.7f;

    /** Small mouse motions should track promptly without moving the body or position spring faster. */
    UPROPERTY(EditAnywhere, Category = "Camera|Tracking", meta = (ClampMin = "1"))
    float LookTrackingRate = 21.0f;

    /** Only large deliberate turns use the faster catch-up cap, rad/s. */
    UPROPERTY(EditAnywhere, Category = "Camera|Tracking", meta = (ClampMin = "1"))
    float QuickTurnMaxRate = 11.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
    float FocusRate = 21.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
    float MaxFocusLagM = 0.12f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
    float SpringOmega = 22.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
    int32 FanRaysPerSide = 12;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
    float FanStepDegrees = 3.0f;

    /**
     * The analytic AshenSim query is the original collision source. The optional UE
     * sphere sweep catches runtime-only geometry without changing controls or input.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
    bool bUseSimulationCollision = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
    bool bUseWorldSweep = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
    float WorldSweepRadiusCm = 12.0f;
};

/**
 * Over-the-shoulder camera with the original fan sweep, shoulder shortening, ceiling
 * clamp, critically damped boom and final re-clip. This component only updates its own
 * transform/FOV. It never changes ControlRotation, input bindings or the view target.
 */
UCLASS(ClassGroup = (Ashen), meta = (BlueprintSpawnableComponent))
class ASHENWATCH_API UAshCharactersCameraComponent : public UCameraComponent
{
    GENERATED_BODY()

public:
    UAshCharactersCameraComponent();

    /** Returns the collision-limited boom length in metres. */
    UFUNCTION(BlueprintCallable, Category = "Ash|Characters|Camera")
    float UpdateOverShoulderCamera(
        const FAshCharactersWalkState& Walk,
        const FAshCharactersDayObservation& Day,
        float DeltaSeconds);

    UFUNCTION(BlueprintCallable, Category = "Ash|Characters|Camera")
    void ResetCamera();

    UFUNCTION(BlueprintCallable, Category = "Ash|Characters|Camera")
    void SetCameraUpdateEnabled(bool bEnabled);

    UFUNCTION(BlueprintPure, Category = "Ash|Characters|Camera")
    bool IsCameraUpdateEnabled() const { return bCameraUpdateEnabled; }

    UFUNCTION(BlueprintPure, Category = "Ash|Characters|Camera")
    float GetLastBoomDistanceM() const { return LastBoomDistanceM; }

    /** Last post-spring collision correction, in metres. */
    float GetLastFinalClipCorrectionM() const { return LastFinalClipCorrectionM; }

    /** Collision-filtered boom target used by the current frame, in metres. */
    float GetLastBoomTargetM() const { return LastBoomTargetM; }

    /** Boom target before final-clip feedback was applied, in metres. */
    float GetLastPreFeedbackBoomTargetM() const { return LastPreFeedbackBoomTargetM; }

    UFUNCTION(BlueprintCallable, Category = "Ash|Characters|Camera")
    void AddHitKick(float Strength = 1.0f);

    void RegisterDoorLeaf(UStaticMeshComponent* Leaf);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
    FAshCharactersCameraSettings Settings;

    UPROPERTY(BlueprintReadOnly, Category = "Camera")
    float LastBoomDistanceM = 3.4f;

    float LastFinalClipCorrectionM = 0.0f;
    float LastBoomTargetM = 3.4f;
    float LastPreFeedbackBoomTargetM = 0.0f;

private:
    float SweepClearT(
        float AX,
        float AZ,
        float AY,
        float Dir,
        float Len,
        float BY,
        const Ashen::FDoors& Doors, const Ashen::FCollisionBoxes* Dressing) const;

    TPair<float, float> SweepFan(
        float AX,
        float AZ,
        float AY,
        float Dir,
        float Len,
        float BY,
        const Ashen::FDoors& Doors, const Ashen::FCollisionBoxes* Dressing) const;

    bool TryWorldSweep(const FVector& FromWorld, const FVector& ToWorld, FVector& OutWorld) const;

    TArray<TWeakObjectPtr<UStaticMeshComponent>> DoorLeaves;
    FVector SpringPosition = FVector::ZeroVector;
    FVector SpringVelocity = FVector::ZeroVector;
    FVector SpringOffset = FVector::ZeroVector;
    FVector FocusPosition = FVector::ZeroVector;
    FVector FocusOffset = FVector::ZeroVector;
    FVector PreviousFoot = FVector::ZeroVector;

    float SmoothedYaw = 0.0f;
    float SmoothedPitch = 0.0f;
    float SmoothedSpeed = 0.0f;
    float CameraDistance = 3.4f;
    float CameraShoulder = 0.78f;
    float BoomReleaseElapsed = 0.0f, ShoulderHold = 0.f;
    float KickTime = 0.0f;
    float KickSeed = 0.0f;
    bool bSprung = false;
    bool bConstrainClippedSpring = false;
    bool bHasPreviousFoot = false;
    bool bCameraUpdateEnabled = true;
};
