#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "AshCharactersGait.generated.h"

class UAnimSequence;
class USkeletalMeshComponent;
struct FAnimInstanceProxy;
struct FPoseContext;

/** Sole contact in the original simulation frame: X east, Y up, Z north, metres. */
struct FAshGaitFootContact
{
    FVector Position = FVector::ZeroVector;
    float YawRadians = 0.0f;
    float PitchRadians = 0.0f;
    bool bPlanted = true;
    int32 PlantId = 0;
};

/** Output of the presentation-only footfall planner. It never moves the Pawn. */
struct FAshWatchmanGaitOutput
{
    FAshGaitFootContact Feet[2];
    float SpeedMps = 0.0f;
    float ForwardSpeedMps = 0.0f;
    float LateralSpeedMps = 0.0f;
    float TurnRateRadians = 0.0f;
    float Phase = 0.0f;
    float StrideMeters = 0.34f;
    float CadenceHz = 0.0f;
    float PelvisOffsetCm = 0.0f;
    float PivotWeight = 0.0f;
    /** Body-local acceleration and transition loads used by presentation only. */
    float AccelerationForwardMps2 = 0.0f;
    float AccelerationLateralMps2 = 0.0f;
    float Compression = 0.0f;
    float Brace = 0.0f;
    float FlightBlend = 0.0f;
    float SupportBlend = 0.0f;
    float SwingBlend = 0.0f;
    float TurnRecovery = 0.0f;
    /** Per-foot landing load, 0 at plant and 1 just before contact. */
    float LandingWeight[2] = {0.0f, 0.0f};
    /** One-frame/transition diagnostics; never feed these back into control. */
    bool bStarting = false;
    bool bStopping = false;
    bool bReversing = false;
    bool bDirectionChanged = false;
    bool bPivot = false;
    bool bResetThisFrame = false;
    /** Animation blend weights: idle, walk, jog, sprint. Sum is one. */
    float Weights[4] = {1.0f, 0.0f, 0.0f, 0.0f};
};

/**
 * Mirrors the Web WatchmanPace contract at the presentation layer:
 * planted soles do not move with the root, stance/swing are driven by actual
 * travel, and stopping/turning finish on a contact instead of freezing a clip.
 */
class ASHENWATCH_API FAshWatchmanGaitSolver
{
public:
    FAshWatchmanGaitSolver();

    void Reset();
    void Update(const FVector& LocationMeters, float YawRadians, float DeltaSeconds);
    const FAshWatchmanGaitOutput& GetOutput() const { return Output; }

private:
    struct FSwing
    {
        bool bActive = false;
        bool bPivot = false;
        bool bStopping = false;
        bool bRedirected = false;
        bool bLaunchStep = false;
        FVector From = FVector::ZeroVector;
        FVector Target = FVector::ZeroVector;
        float FromYaw = 0.0f;
        float TargetYaw = 0.0f;
        float FromPitch = 0.0f;
        float TargetPitch = 0.0f;
        float Alpha = 0.0f;
        float StopDuration = 0.18f;
        float Duration = 0.24f;
    };

    void Initialize(const FVector& LocationMeters, float YawRadians);
    void AimSwing(int32 FootIndex, const FVector& LocationMeters, const FVector& Velocity,
        float YawRadians, float StrideMeters, float SwingFraction, float TravelToContact,
        FVector& OutTarget, float& OutTargetYaw) const;
    void BeginSwing(int32 FootIndex, const FVector& LocationMeters, const FVector& Velocity,
        float YawRadians, float StrideMeters, float SwingFraction, float TravelToContact);
    void RedirectActiveSwings(const FVector& LocationMeters, const FVector& Velocity,
        float YawRadians, float StrideMeters);
    void StanceTarget(int32 FootIndex, const FVector& LocationMeters, float YawRadians,
        FVector& OutTarget, float& OutTargetYaw) const;
    void BeginSettleStep(int32 FootIndex, const FVector& LocationMeters, float YawRadians);
    void BeginPivot(int32 FootIndex, const FVector& LocationMeters, float YawRadians);
    void PlantFoot(int32 FootIndex);
    void UpdateWeights(float DeltaSeconds, bool bMoving);
    static float Damp(float Current, float Target, float Rate, float DeltaSeconds);
    static float Wrap01(float Value);
    static float ToContact(float Phase, float ContactPhase);
    static bool CrossedContact(float PreviousPhase, float CurrentPhase, float ContactPhase);

    FAshWatchmanGaitOutput Output;
    FSwing Swings[2];
    FVector PreviousLocation = FVector::ZeroVector;
    float PreviousYaw = 0.0f;
    float SmoothedSpeed = 0.0f;
    float SmoothedForward = 0.0f;
    float SmoothedLateral = 0.0f;
    float SmoothedTurn = 0.0f;
    float SmoothedSideGait = 0.0f;
    float SmoothedReverseGait = 0.0f;
    float PreviousSmoothedForward = 0.0f;
    float PreviousSmoothedLateral = 0.0f;
    FVector PreviousTravelDirection = FVector::ZeroVector;
    float AccelForward = 0.0f;
    float AccelLateral = 0.0f;
    float Compression = 0.0f;
    float Brace = 0.0f;
    float FlightBlend = 0.0f;
    float SupportBlend = 0.0f;
    float SwingBlend = 0.0f;
    float JogBlend = 0.0f;
    float RunBlend = 0.0f;
    float SprintBlend = 0.0f;
    float Activity = 0.0f;
    float PivotWeight = 0.0f;
    float StopTimer = 0.0f;
    float TurnRecovery = 0.0f;
    float PivotCooldown = 0.0f;
    float LandingCompression = 0.50f;
    float SettleCooldown = 0.0f;
    int32 SettleSteps = 0;
    int32 NextPivotFoot = 1;
    bool bInitialized = false;
    bool bWasMoving = false;
};

/** Bone references resolved from the active mesh, not hard-coded by imported asset path. */
struct FAshWatchmanGaitBoneSet
{
    FName Hips;
    FName CarryArm, CarryForearm, CarryHand, CarryPalm;
    FName UpLeg[2];
    FName Leg[2];
    FName Foot[2];
    FName Toe[2];

    bool IsValid() const
    {
        return !Hips.IsNone() && !UpLeg[0].IsNone() && !Leg[0].IsNone() && !Foot[0].IsNone()
            && !UpLeg[1].IsNone() && !Leg[1].IsNone() && !Foot[1].IsNone();
    }
};

/** World-centimetre targets copied from the component to the animation proxy. */
struct FAshWatchmanGaitAnimInput
{
    FAshWatchmanGaitBoneSet Bones;
    FVector WorldSoleCm[2] = {FVector::ZeroVector, FVector::ZeroVector};
    FVector WorldForward = FVector::ForwardVector;
    FVector WorldRight = FVector::RightVector;
    float FootYawRadians[2] = {0.0f, 0.0f};
    float FootPitchRadians[2] = {0.0f, 0.0f};
    bool bFootPlanted[2] = {true, true};
    /** 0 preserves the sampled source foot roll; 1 aligns fully to the target. */
    float FootAlignWeight[2] = {1.0f, 1.0f};
    float Weights[4] = {1.0f, 0.0f, 0.0f, 0.0f};
    float Phase = 0.0f;
    float IdlePositionSeconds = 0.0f;
    float PelvisOffsetCm = 0.0f;
    float ActorYawRadians = 0.0f;
    float AnkleHeightCm = 11.65f;
    float SoleForwardCm = 9.5f;
    bool bUseFootIK = true;
    bool bNativeCycle=false;
    float ContactLockWeight[2]={0,0};
    float LanternRaiseAlpha = 0.f;
    float LanternReachFraction = 1.f;
};

/**
 * Samples the three HunterGait performances at one shared contact phase and
 * solves each ankle onto the planner's sole target after the pose is blended.
 * This is the UE equivalent of Web characters.ts + locomotion.ts, rather than
 * playing a source clip at an approximate rate and accepting foot skate.
 */
UCLASS(transient, NotBlueprintable)
class ASHENWATCH_API UAshWatchmanGaitAnimInstance : public UAnimInstance
{
    GENERATED_BODY()

public:
    UAshWatchmanGaitAnimInstance(const FObjectInitializer& ObjectInitializer);

    void ConfigureSequences(UAnimSequence* InIdle, UAnimSequence* InWalk, UAnimSequence* InJog, UAnimSequence* InSprint);
    void ConfigureBones(const FAshWatchmanGaitBoneSet& InBones);
    void SetGaitInput(const FAshWatchmanGaitAnimInput& InInput);

    virtual void NativeUpdateAnimation(float DeltaSeconds) override;

protected:
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;

private:
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> IdleSequence;
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> WalkSequence;
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> JogSequence;
    UPROPERTY(Transient) TObjectPtr<UAnimSequence> SprintSequence;

    FAshWatchmanGaitBoneSet Bones;
    FAshWatchmanGaitAnimInput PendingInput;
};
