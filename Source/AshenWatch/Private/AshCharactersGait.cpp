#include "AshCharactersGait.h"
#include "TwoBoneIK.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AttributesRuntime.h"
#include "AnimationRuntime.h"
#include "BonePose.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/Skeleton.h"

namespace
{
constexpr float TwoPi = 2.0f * PI;
constexpr float FootHalfWidthM = 0.105f;
constexpr float ToeOutRadians = 0.085f;
constexpr float ContactEpsilon = 1.0e-4f;
constexpr int32 WeightIdle = 0;
constexpr int32 WeightWalk = 1;
constexpr int32 WeightJog = 2;
constexpr int32 WeightSprint = 3;

float Ease(float Value)
{
    const float T = FMath::Clamp(Value, 0.0f, 1.0f);
    return T * T * (3.0f - 2.0f * T);
}

FVector SimForward(float YawRadians)
{
    return FVector(FMath::Sin(YawRadians), 0.0f, FMath::Cos(YawRadians));
}

FVector SimRight(float YawRadians)
{
    return FVector(FMath::Cos(YawRadians), 0.0f, -FMath::Sin(YawRadians));
}

FCompactPoseBoneIndex FindCompactBone(const FBoneContainer& BoneContainer, const FName BoneName)
{
    if (BoneName.IsNone() || !BoneContainer.GetSkeletonAsset())
    {
        return FCompactPoseBoneIndex(INDEX_NONE);
    }

    const int32 SkeletonIndex = BoneContainer.GetSkeletonAsset()->GetReferenceSkeleton().FindBoneIndex(BoneName);
    if (SkeletonIndex == INDEX_NONE)
    {
        return FCompactPoseBoneIndex(INDEX_NONE);
    }
    return BoneContainer.GetCompactPoseIndexFromSkeletonIndex(SkeletonIndex);
}

bool IsValidBone(const FCompactPoseBoneIndex Index)
{
    return Index.GetInt() != INDEX_NONE;
}

bool IsZeroVector(const FVector& Value)
{
    return Value.SizeSquared() < 1.0e-8;
}

/**
 * Two-segment solve in component space. The Web build uses LimbSolver for the
 * same reason: shortest-arc endpoint correction alone leaves the knee twisted.
 */
void SolveLegIK(
    FCSPose<FCompactPose>& Pose,
    const FCompactPoseBoneIndex UpperIndex,
    const FCompactPoseBoneIndex LowerIndex,
    const FCompactPoseBoneIndex EndIndex,
    const FCompactPoseBoneIndex ToeIndex,
    const FVector& Effector,
    const FVector& JointTarget,
    const FVector& TargetFootForward,
    const float FootYawDelta,
    const FVector& ComponentUp,
    const float FootAlignWeight)
{
    if (!IsValidBone(UpperIndex) || !IsValidBone(LowerIndex) || !IsValidBone(EndIndex))
    {
        return;
    }

    FTransform Upper = Pose.GetComponentSpaceTransform(UpperIndex);
    FTransform Lower = Pose.GetComponentSpaceTransform(LowerIndex);
    FTransform End = Pose.GetComponentSpaceTransform(EndIndex);

    const FVector Root = Upper.GetLocation();
    const FVector Knee = Lower.GetLocation();
    const FVector Ankle = End.GetLocation();
    const float L1 = (Knee - Root).Size();
    const float L2 = (Ankle - Knee).Size();
    if (L1 < 1.0f || L2 < 1.0f)
    {
        return;
    }

    FVector Desired = Effector;
    FVector Direction = Desired - Root;
    float Distance = Direction.Size();
    if (Distance < 1.0f)
    {
        return;
    }
    Direction /= Distance;

    const float MinReach = FMath::Abs(L1 - L2) + 0.5f;
    const float MaxReach = L1 + L2 - 0.5f;
    const float SolvedDistance = FMath::Clamp(Distance, MinReach, MaxReach);
    Desired = Root + Direction * SolvedDistance;

    FVector Bend = JointTarget - Root;
    Bend -= Direction * Bend.Dot(Direction);
    if (IsZeroVector(Bend))
    {
        Bend = Knee - Root;
        Bend -= Direction * Bend.Dot(Direction);
    }
    if (IsZeroVector(Bend))
    {
        Bend = FVector(1.0f, 0.0f, 0.0f);
        Bend -= Direction * Bend.Dot(Direction);
    }
    Bend.Normalize();

    const float Adjacent = (SolvedDistance * SolvedDistance + L1 * L1 - L2 * L2)
        / FMath::Max(2.0f * SolvedDistance, KINDA_SMALL_NUMBER);
    const float Height = FMath::Sqrt(FMath::Max(0.0f, L1 * L1 - Adjacent * Adjacent));
    const FVector SolvedKnee = Root + Direction * Adjacent + Bend * Height;

    const FVector OldUpperDirection = (Knee - Root).GetSafeNormal();
    const FVector NewUpperDirection = (SolvedKnee - Root).GetSafeNormal();
    const FQuat UpperDelta = FQuat::FindBetweenNormals(OldUpperDirection, NewUpperDirection);
    const FVector OldLowerDirection = (Ankle - Knee).GetSafeNormal();
    const FVector NewLowerDirection = (Desired - SolvedKnee).GetSafeNormal();
    const FQuat LowerDelta = FQuat::FindBetweenNormals(OldLowerDirection, NewLowerDirection);

    Upper.SetRotation((UpperDelta * Upper.GetRotation()).GetNormalized());
    Upper.SetTranslation(Root);
    Lower.SetRotation((LowerDelta * Lower.GetRotation()).GetNormalized());
    Lower.SetTranslation(SolvedKnee);
    End.SetTranslation(Desired);
    const float AlignWeight = FMath::Clamp(FootAlignWeight, 0.0f, 1.0f);
    const bool bCanAlign =
        IsValidBone(ToeIndex) && !IsZeroVector(TargetFootForward);
    if (AlignWeight >= 0.999f && bCanAlign)
    {
        // Preserve the previous planted solve exactly: a full shortest-arc
        // target alignment, with no separate yaw pass.
        const FVector Toe = Pose.GetComponentSpaceTransform(ToeIndex).GetLocation();
        const FVector CurrentFootForward = (Toe - Ankle).GetSafeNormal();
        if (!IsZeroVector(CurrentFootForward))
        {
            const FQuat ForwardDelta = FQuat::FindBetweenNormals(
                CurrentFootForward, TargetFootForward.GetSafeNormal());
            End.SetRotation((ForwardDelta * End.GetRotation()).GetNormalized());
        }
    }
    else
    {
        // Normal swing keeps the authored source roll and applies yaw only,
        // exactly matching the previous stable-walk path.
        const FQuat YawDelta(ComponentUp, FootYawDelta);
        if (FMath::Abs(FootYawDelta) > 1.0e-5f)
        {
            End.SetRotation((YawDelta * End.GetRotation()).GetNormalized());
        }
        if (AlignWeight > 1.0e-4f && bCanAlign)
        {
            const FVector Toe = Pose.GetComponentSpaceTransform(ToeIndex).GetLocation();
            const FVector CurrentFootForward = (Toe - Ankle).GetSafeNormal();
            if (!IsZeroVector(CurrentFootForward))
            {
                // Transition-only foot roll: full yaw, weighted target pitch.
                const FVector YawedCurrent = YawDelta.RotateVector(CurrentFootForward);
                const FQuat ForwardDelta = FQuat::FindBetweenNormals(
                    YawedCurrent, TargetFootForward.GetSafeNormal());
                const FQuat WeightedDelta = FQuat::Slerp(FQuat::Identity, ForwardDelta, AlignWeight);
                End.SetRotation((WeightedDelta * End.GetRotation()).GetNormalized());
            }
        }
    }

    Pose.SetComponentSpaceTransform(UpperIndex, Upper);
    Pose.SetComponentSpaceTransform(LowerIndex, Lower);
    Pose.SetComponentSpaceTransform(EndIndex, End);
}
}

FAshWatchmanGaitSolver::FAshWatchmanGaitSolver()
{
    Reset();
}

void FAshWatchmanGaitSolver::Reset()
{
    Output = FAshWatchmanGaitOutput();
    Swings[0] = FSwing();
    Swings[1] = FSwing();
    PreviousLocation = FVector::ZeroVector;
    PreviousYaw = 0.0f;
    SmoothedSpeed = 0.0f;
    SmoothedForward = 0.0f;
    SmoothedLateral = 0.0f;
    SmoothedTurn = 0.0f;
    SmoothedSideGait = 0.0f;
    SmoothedReverseGait = 0.0f;
    PreviousSmoothedForward = 0.0f;
    PreviousSmoothedLateral = 0.0f;
    PreviousTravelDirection = FVector::ZeroVector;
    AccelForward = 0.0f;
    AccelLateral = 0.0f;
    Compression = 0.0f;
    Brace = 0.0f;
    FlightBlend = 0.0f;
    SupportBlend = 0.0f;
    SwingBlend = 0.0f;
    JogBlend = 0.0f;
    RunBlend = 0.0f;
    SprintBlend = 0.0f;
    Activity = 0.0f;
    PivotWeight = 0.0f;
    StopTimer = 0.0f;
    TurnRecovery = 0.0f;
    PivotCooldown = 0.0f;
    LandingCompression = 0.50f;
    SettleCooldown = 0.0f;
    SettleSteps = 0;
    NextPivotFoot = 1;
    bInitialized = false;
    bWasMoving = false;
}

float FAshWatchmanGaitSolver::Damp(const float Current, const float Target, const float Rate, const float DeltaSeconds)
{
    return FMath::Lerp(Current, Target, 1.0f - FMath::Exp(-Rate * FMath::Max(0.0f, DeltaSeconds)));
}

float FAshWatchmanGaitSolver::Wrap01(float Value)
{
    Value = FMath::Fmod(Value, 1.0f);
    return Value < 0.0f ? Value + 1.0f : Value;
}

float FAshWatchmanGaitSolver::ToContact(const float Phase, const float ContactPhase)
{
    float Distance = Wrap01(ContactPhase - Phase);
    if (Distance < ContactEpsilon)
    {
        Distance += 1.0f;
    }
    return Distance;
}

bool FAshWatchmanGaitSolver::CrossedContact(const float PreviousPhase, const float CurrentPhase, const float ContactPhase)
{
    if (CurrentPhase >= PreviousPhase)
    {
        return ContactPhase > PreviousPhase + ContactEpsilon && ContactPhase <= CurrentPhase + ContactEpsilon;
    }
    return ContactPhase > PreviousPhase + ContactEpsilon || ContactPhase <= CurrentPhase + ContactEpsilon;
}

void FAshWatchmanGaitSolver::Initialize(const FVector& LocationMeters, const float YawRadians)
{
    Reset();
    const FVector Forward = SimForward(YawRadians);
    const FVector Right = SimRight(YawRadians);
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const float Sign = Side == 0 ? -1.0f : 1.0f;
        FAshGaitFootContact& Foot = Output.Feet[Side];
        Foot.Position = LocationMeters + Right * (FootHalfWidthM * Sign) + Forward * 0.015f;
        Foot.YawRadians = YawRadians + ToeOutRadians * Sign;
        Foot.PitchRadians = 0.0f;
        Foot.bPlanted = true;
        Foot.PlantId = Side;
    }
    PreviousLocation = LocationMeters;
    PreviousYaw = YawRadians;
    Output.Phase = 0.0f;
    Output.bResetThisFrame = true;
    bInitialized = true;
}

void FAshWatchmanGaitSolver::PlantFoot(const int32 FootIndex)
{
    FAshGaitFootContact& Foot = Output.Feet[FootIndex];
    Foot.bPlanted = true;
    Foot.PitchRadians = 0.0f;
    Output.LandingWeight[FootIndex] = 0.0f;
    ++Foot.PlantId;
    Swings[FootIndex] = FSwing();
    Compression = FMath::Max(Compression, LandingCompression);
    SettleCooldown = 0.06f;
}

void FAshWatchmanGaitSolver::AimSwing(
    const int32 FootIndex,
    const FVector& LocationMeters,
    const FVector& Velocity,
    const float YawRadians,
    const float StrideMeters,
    const float SwingFraction,
    const float TravelToContact,
    FVector& OutTarget,
    float& OutTargetYaw) const
{
    (void)SwingFraction;
    const int32 Side = FootIndex;
    const float Sign = Side == 0 ? -1.0f : 1.0f;
    const float Speed = Velocity.Size();
    const FVector Direction = Speed > 0.05f ? Velocity / Speed : SimForward(YawRadians);
    const FVector Right = SimRight(YawRadians);
    const float CycleSeconds = 2.0f * StrideMeters / FMath::Max(Speed, 0.25f);
    const float RemainingSeconds = FMath::Clamp(TravelToContact, 0.0f, 1.0f) * CycleSeconds;
    const FVector PredictedRoot = LocationMeters + Velocity * RemainingSeconds;
    const float Ahead = Speed > KINDA_SMALL_NUMBER
        ? Velocity.Dot(SimForward(YawRadians)) / Speed
        : 1.0f;
    const float SideGait = SmoothedSideGait;
    const float ReverseBlend = SmoothedReverseGait;
    const float Span = FMath::Lerp(FMath::Lerp(0.80f, 1.12f, RunBlend), 0.78f, SideGait);
    const float ForwardLead = 1.0f - Span * 0.5f;
    const float LeadFraction = FMath::Lerp(
        FMath::Lerp(ForwardLead, 0.51f, ReverseBlend), 0.36f, SideGait);
    const float Lead = StrideMeters * LeadFraction;
    OutTarget = PredictedRoot + Direction * Lead + Right * (FootHalfWidthM * Sign);
    OutTarget.Y = PredictedRoot.Y;
    OutTargetYaw = YawRadians + ToeOutRadians * Sign;
}

void FAshWatchmanGaitSolver::BeginSwing(
    const int32 FootIndex,
    const FVector& LocationMeters,
    const FVector& Velocity,
    const float YawRadians,
    const float StrideMeters,
    const float SwingFraction,
    const float TravelToContact)
{
    FSwing& Swing = Swings[FootIndex];
    FAshGaitFootContact& Foot = Output.Feet[FootIndex];

    Swing = FSwing();
    Swing.bActive = true;
    Swing.bStopping = false;
    Swing.bRedirected = false;
    Swing.bLaunchStep = false;
    Swing.From = Foot.Position;
    AimSwing(FootIndex, LocationMeters, Velocity, YawRadians, StrideMeters,
        SwingFraction, TravelToContact, Swing.Target, Swing.TargetYaw);
    Swing.FromYaw = Foot.YawRadians;
    Swing.FromPitch = Foot.PitchRadians;
    Swing.TargetPitch = 0.0f;
    Swing.Alpha = 0.0f;
    Foot.bPlanted = false;
    Output.LandingWeight[FootIndex] = 0.0f;
}

void FAshWatchmanGaitSolver::RedirectActiveSwings(
    const FVector& LocationMeters,
    const FVector& Velocity,
    const float YawRadians,
    const float StrideMeters)
{
    // Do not write the new target here. The swing loop applies a bounded
    // per-frame target correction; changing the target at this instant would
    // move the already-airborne sole by alpha * delta in one frame.
    (void)LocationMeters;
    (void)Velocity;
    (void)YawRadians;
    (void)StrideMeters;
    for (int32 Side = 0; Side < 2; ++Side)
    {
        FSwing& Swing = Swings[Side];
        if (Swing.bActive && !Swing.bPivot && !Swing.bStopping)
        {
            Swing.bRedirected = true;
        }
    }
}

void FAshWatchmanGaitSolver::StanceTarget(
    const int32 FootIndex,
    const FVector& LocationMeters,
    const float YawRadians,
    FVector& OutTarget,
    float& OutTargetYaw) const
{
    const float Sign = FootIndex == 0 ? -1.0f : 1.0f;
    OutTarget = LocationMeters
        + SimRight(YawRadians) * (FootHalfWidthM * Sign)
        + SimForward(YawRadians) * 0.015f;
    OutTarget.Y = LocationMeters.Y;
    OutTargetYaw = YawRadians + ToeOutRadians * Sign;
}

void FAshWatchmanGaitSolver::BeginSettleStep(
    const int32 FootIndex,
    const FVector& LocationMeters,
    const float YawRadians)
{
    FSwing& Swing = Swings[FootIndex];
    FAshGaitFootContact& Foot = Output.Feet[FootIndex];
    Swing = FSwing();
    Swing.bActive = true;
    Swing.bStopping = true;
    Swing.bRedirected = true;
    Swing.From = Foot.Position;
    Swing.FromYaw = Foot.YawRadians;
    Swing.FromPitch = Foot.PitchRadians;
    StanceTarget(FootIndex, LocationMeters, YawRadians, Swing.Target, Swing.TargetYaw);
    Swing.TargetPitch = 0.0f;
    Swing.Alpha = 0.0f;
    const float Distance = FVector::Dist2D(Swing.From, Swing.Target);
    Swing.StopDuration = FMath::Clamp(0.16f + 0.12f * Distance, 0.18f, 0.30f);
    Foot.bPlanted = false;
    Output.LandingWeight[FootIndex] = 0.0f;
    ++SettleSteps;
}

void FAshWatchmanGaitSolver::BeginPivot(const int32 FootIndex, const FVector& LocationMeters, const float YawRadians)
{
    FSwing& Swing = Swings[FootIndex];
    FAshGaitFootContact& Foot = Output.Feet[FootIndex];
    const float Sign = FootIndex == 0 ? -1.0f : 1.0f;
    const FVector Forward = SimForward(YawRadians);
    const FVector Right = SimRight(YawRadians);

    Swing = FSwing();
    Swing.bActive = true;
    Swing.bPivot = true;
    Swing.Duration = 0.24f;
    Swing.From = Foot.Position;
    Swing.Target = LocationMeters + Right * (FootHalfWidthM * Sign) + Forward * 0.01f;
    Swing.FromYaw = Foot.YawRadians;
    Swing.TargetYaw = YawRadians + ToeOutRadians * Sign;
    Swing.FromPitch = Foot.PitchRadians;
    Swing.TargetPitch = 0.0f;
    Swing.Alpha = 0.0f;
    Foot.bPlanted = false;
}

void FAshWatchmanGaitSolver::UpdateWeights(const float DeltaSeconds, const bool bMoving)
{
    const float Speed = Output.SpeedMps;
    const float Recovery = FMath::Clamp(TurnRecovery / 0.32f, 0.0f, 1.0f);
    const float JogTarget = FMath::Clamp((SmoothedForward - 1.8f) / 0.67f, 0.0f, 1.0f)
        * (1.0f - 0.35f * Recovery);
    const float RunTarget = FMath::Clamp((SmoothedForward - 1.85f) / (3.1f - 1.85f), 0.0f, 1.0f)
        * (1.0f - 0.45f * Recovery);
    const float SprintTarget = FMath::Clamp((SmoothedForward - 2.47f) / (3.1f - 2.47f), 0.0f, 1.0f)
        * (1.0f - 0.65f * Recovery);
    JogBlend = Damp(JogBlend, JogTarget, bMoving ? 9.0f : 20.0f, DeltaSeconds);
    RunBlend = Damp(RunBlend, RunTarget, bMoving ? 9.0f : 20.0f, DeltaSeconds);
    SprintBlend = Damp(SprintBlend, SprintTarget, bMoving ? 9.0f : 20.0f, DeltaSeconds);
    Activity = Damp(Activity, FMath::Clamp(Speed / 1.35f, 0.0f, 1.0f), 13.0f, DeltaSeconds);

    float GaitAmount = FMath::Clamp(Activity + PivotWeight * 0.68f, 0.0f, 1.0f);
    float Walk = (1.0f - JogBlend) * (1.0f - SprintBlend) * GaitAmount;
    float Jog = JogBlend * (1.0f - SprintBlend) * GaitAmount;
    float Sprint = SprintBlend * GaitAmount;
    if (PivotWeight > 0.01f)
    {
        Walk = FMath::Max(Walk, PivotWeight * 0.72f);
    }

    float Idle = FMath::Max(0.0f, 1.0f - Walk - Jog - Sprint);
    const float Sum = Idle + Walk + Jog + Sprint;
    if (Sum > KINDA_SMALL_NUMBER)
    {
        Idle /= Sum;
        Walk /= Sum;
        Jog /= Sum;
        Sprint /= Sum;
    }
    else
    {
        Idle = 1.0f;
        Walk = Jog = Sprint = 0.0f;
    }

    Output.Weights[WeightIdle] = Idle;
    Output.Weights[WeightWalk] = Walk;
    Output.Weights[WeightJog] = Jog;
    Output.Weights[WeightSprint] = Sprint;
    Output.PivotWeight = PivotWeight;
}

void FAshWatchmanGaitSolver::Update(const FVector& LocationMeters, const float YawRadians, const float DeltaSeconds)
{
    if (!(DeltaSeconds > 0.0f))
    {
        return;
    }

    if (!bInitialized)
    {
        Initialize(LocationMeters, YawRadians);
        return;
    }

    Output.bResetThisFrame = false;
    const FVector Delta = LocationMeters - PreviousLocation;
    const float PlanarDistance = FMath::Sqrt(Delta.X * Delta.X + Delta.Z * Delta.Z);
    if (PlanarDistance > FMath::Max(0.65f, DeltaSeconds * 4.5f)
        || FMath::Abs(LocationMeters.Y - PreviousLocation.Y) > 0.55f)
    {
        Initialize(LocationMeters, YawRadians);
        return;
    }

    const float RawSpeed = PlanarDistance / DeltaSeconds;
    const float MeasuredSpeed = FMath::Clamp(RawSpeed, 0.0f, 4.0f);
    const FVector Velocity = PlanarDistance > KINDA_SMALL_NUMBER
        ? FVector(Delta.X, 0.0f, Delta.Z) / PlanarDistance * MeasuredSpeed
        : FVector::ZeroVector;
    const float DeltaYaw = FMath::FindDeltaAngleRadians(PreviousYaw, YawRadians);
    const bool bMoving = MeasuredSpeed > 0.035f;
    const FVector TravelDirection = bMoving ? Velocity / MeasuredSpeed : FVector::ZeroVector;
    const bool bHadDirection = PreviousTravelDirection.SizeSquared() > 1.0e-4f;
    const float DirectionDot = (bHadDirection && bMoving)
        ? FVector::DotProduct(PreviousTravelDirection, TravelDirection)
        : 1.0f;
    const bool bStarting = bMoving && !bWasMoving && SmoothedSpeed < 0.34f;
    const bool bStoppingFrame = !bMoving && bWasMoving;
    const bool bReversing = bMoving && bHadDirection && DirectionDot < -0.15f;
    const bool bDirectionChanged = bMoving && bHadDirection
        && DirectionDot < 0.72f && SmoothedSpeed > 0.33f;

    TurnRecovery = FMath::Max(0.0f, TurnRecovery - DeltaSeconds);
    if (bDirectionChanged)
    {
        TurnRecovery = 0.32f;
    }
    if (bMoving && FMath::Abs(DeltaYaw) / DeltaSeconds > 3.0f)
    {
        TurnRecovery = FMath::Max(TurnRecovery, 0.18f);
    }
    const float OldSmoothedForward = PreviousSmoothedForward;
    const float OldSmoothedLateral = PreviousSmoothedLateral;
    SmoothedSpeed = Damp(SmoothedSpeed, bMoving ? MeasuredSpeed : 0.0f, bMoving ? 14.0f : 23.0f, DeltaSeconds);
    const float RawForwardTarget = bMoving
        ? Velocity.X * FMath::Sin(YawRadians) + Velocity.Z * FMath::Cos(YawRadians)
        : 0.0f;
    const float RawLateralTarget = bMoving
        ? Velocity.X * FMath::Cos(YawRadians) - Velocity.Z * FMath::Sin(YawRadians)
        : 0.0f;
    SmoothedForward = Damp(SmoothedForward, RawForwardTarget, 10.0f, DeltaSeconds);
    SmoothedLateral = Damp(SmoothedLateral, RawLateralTarget, 10.0f, DeltaSeconds);
    SmoothedTurn = Damp(SmoothedTurn,
        FMath::Clamp(DeltaYaw / DeltaSeconds, -5.0f, 5.0f), 10.0f, DeltaSeconds);

    const float RawAccelForward = (SmoothedForward - OldSmoothedForward) / DeltaSeconds;
    const float RawAccelLateral = (SmoothedLateral - OldSmoothedLateral) / DeltaSeconds;
    AccelForward = Damp(AccelForward, FMath::Clamp(RawAccelForward, -12.0f, 12.0f), 9.0f, DeltaSeconds);
    AccelLateral = Damp(AccelLateral, FMath::Clamp(RawAccelLateral, -12.0f, 12.0f), 9.0f, DeltaSeconds);
    Compression *= FMath::Exp(-16.0f * DeltaSeconds);

    const float Ahead = bMoving
        ? (Velocity.X * FMath::Sin(YawRadians) + Velocity.Z * FMath::Cos(YawRadians))
            / FMath::Max(MeasuredSpeed, KINDA_SMALL_NUMBER)
        : 1.0f;
    const float TargetSideGait = 1.0f - Ease(FMath::Clamp((FMath::Abs(Ahead) - 0.43f) / 0.39f, 0.0f, 1.0f));
    const float TargetReverseGait = Ahead < 0.0f ? 1.0f - TargetSideGait : 0.0f;
    if (bStarting)
    {
        SmoothedSideGait = TargetSideGait;
        SmoothedReverseGait = TargetReverseGait;
    }
    else
    {
        SmoothedSideGait = Damp(SmoothedSideGait, TargetSideGait, 18.0f, DeltaSeconds);
        SmoothedReverseGait = Damp(SmoothedReverseGait, TargetReverseGait, 18.0f, DeltaSeconds);
    }
    const float SideGait = SmoothedSideGait;
    const float ReverseBlend = SmoothedReverseGait;
    const float SpeedForStride = SmoothedSpeed;
    const float RunStride = FMath::Lerp(
        FMath::Lerp(0.34f, 0.62f, FMath::Clamp(SpeedForStride / 1.8f, 0.0f, 1.0f)),
        0.82f, RunBlend);
    const float ReverseStride = FMath::Lerp(
        0.39f, 0.56f, FMath::Clamp(SpeedForStride - 1.75f, 0.0f, 1.0f));
    const float SideStride = FMath::Lerp(
        0.31f, 0.48f, FMath::Clamp(SpeedForStride - 1.75f, 0.0f, 1.0f));
    float Stride = FMath::Lerp(
        FMath::Lerp(RunStride, ReverseStride, ReverseBlend), SideStride, SideGait);
    Stride = FMath::Max(0.20f, Stride);

    if (bStoppingFrame)
    {
        StopTimer = 0.30f;
    }
    else if (bMoving)
    {
        StopTimer = 0.0f;
    }
    else
    {
        StopTimer = FMath::Max(0.0f, StopTimer - DeltaSeconds);
    }

    PivotCooldown = FMath::Max(0.0f, PivotCooldown - DeltaSeconds);
    SettleCooldown = FMath::Max(0.0f, SettleCooldown - DeltaSeconds);
    if (bMoving)
    {
        SettleSteps = 0;
    }

    const float PreviousPhase = Output.Phase;
    float NextPhase = PreviousPhase;
    if (bMoving && StopTimer <= 0.0f)
    {
        const float DeltaPhase = PlanarDistance / (2.0f * Stride);
        NextPhase = Wrap01(PreviousPhase + DeltaPhase);
    }
    Output.Phase = NextPhase;
    Output.SpeedMps = SmoothedSpeed;
    Output.ForwardSpeedMps = SmoothedForward;
    Output.LateralSpeedMps = SmoothedLateral;
    Output.TurnRateRadians = SmoothedTurn;
    Output.StrideMeters = Stride;
    Output.CadenceHz = (bMoving && StopTimer <= 0.0f) ? SmoothedSpeed / (2.0f * Stride) : 0.0f;
    Output.AccelerationForwardMps2 = AccelForward;
    Output.AccelerationLateralMps2 = AccelLateral;
    Output.bStarting = bStarting;
    Output.bStopping = StopTimer > 0.0f;
    Output.bReversing = bReversing;
    Output.bDirectionChanged = bDirectionChanged;
    Output.TurnRecovery = TurnRecovery;
    Output.LandingWeight[0] = 0.0f;
    Output.LandingWeight[1] = 0.0f;

    // Keep the legacy steady-forward foot phase. The transition launch path is
    // deliberately limited to stop and side/reverse/turn starts: forcing a
    // straight-walk launch on the first moving frame leaves the other boot as a
    // stance foot for too long at 1.8 m/s and the IK has to drag it with the root.
    const bool bTransitionGait = bMoving && (
        bDirectionChanged || bReversing || StopTimer > 0.0f || TurnRecovery > 0.01f
        || SideGait > 0.12f || ReverseBlend > 0.12f);
    const bool bUseTransitionLaunch = bTransitionGait && bStarting;

    // A heading change invalidates the old swing landing. Re-aim it now and
    // continue bounded steering below instead of letting the boot finish in
    // the previous direction and then snapping to a new stance.
    if (bDirectionChanged || bReversing)
    {
        RedirectActiveSwings(LocationMeters, Velocity, YawRadians, Stride);
    }

    // If travel stopped while a boot was airborne, turn one already-airborne
    // boot into an actual recovery step toward the neutral stance. Only one
    // foot is restarted; a second airborne foot gets a short finish at its
    // existing target so both feet never start a new slide together.
    if (!bMoving && StopTimer > 0.0f)
    {
        int32 RecoverySide = INDEX_NONE;
        const bool bLeftSwing = Swings[0].bActive && !Swings[0].bPivot;
        const bool bRightSwing = Swings[1].bActive && !Swings[1].bPivot;
        if (bLeftSwing && bRightSwing)
        {
            RecoverySide = Swings[0].Alpha >= Swings[1].Alpha ? 0 : 1;
        }
        else if (bLeftSwing)
        {
            RecoverySide = 0;
        }
        else if (bRightSwing)
        {
            RecoverySide = 1;
        }

        for (int32 Side = 0; Side < 2; ++Side)
        {
            FSwing& Swing = Swings[Side];
            if (!Swing.bActive || Swing.bPivot || Swing.bStopping)
            {
                continue;
            }
            if (Side == RecoverySide)
            {
                FAshGaitFootContact& Foot = Output.Feet[Side];
                Swing.From = Foot.Position;
                Swing.FromYaw = Foot.YawRadians;
                Swing.FromPitch = Foot.PitchRadians;
                StanceTarget(Side, LocationMeters, YawRadians, Swing.Target, Swing.TargetYaw);
                Swing.TargetPitch = 0.0f;
                Swing.Alpha = 0.0f;
                Swing.bStopping = true;
                Swing.bRedirected = true;
                const float Distance = FVector::Dist2D(Swing.From, Swing.Target);
                Swing.StopDuration = FMath::Clamp(0.16f + 0.12f * Distance, 0.18f, 0.32f);
                ++SettleSteps;
            }
            else
            {
                // Let an already-airborne second boot complete, but do not
                // restart it as a second simultaneous recovery step.
                Swing.bStopping = true;
                Swing.bRedirected = true;
                Swing.StopDuration = 0.13f + 0.05f * Side;
            }
        }
    }

    // A tap that resumes before the recovery/settle foot lands returns that
    // foot to the normal live-steer path. It remains airborne; no sole snaps.
    if (bMoving)
    {
        for (FSwing& Swing : Swings)
        {
            if (Swing.bActive && Swing.bStopping)
            {
                Swing.bStopping = false;
                Swing.bRedirected = true;
            }
        }
    }

    const bool bPivotRequested = !bMoving && StopTimer <= 0.0f && SmoothedSpeed < 0.08f
        && PivotCooldown <= 0.0f && !Swings[0].bActive && !Swings[1].bActive
        && Output.Feet[0].bPlanted && Output.Feet[1].bPlanted;
    const bool bNeedPivot = bPivotRequested && FMath::Abs(FMath::FindDeltaAngleRadians(
        YawRadians, Output.Feet[NextPivotFoot].YawRadians)) > 0.12f;
    if (bNeedPivot)
    {
        BeginPivot(NextPivotFoot, LocationMeters, YawRadians);
    }
    const bool bPivotActive = Swings[0].bPivot || Swings[1].bPivot;
    PivotWeight = Damp(PivotWeight, (bNeedPivot || bPivotActive) ? 1.0f : 0.0f,
        (bNeedPivot || bPivotActive) ? 24.0f : 10.0f, DeltaSeconds);

    UpdateWeights(DeltaSeconds, bMoving);
    LandingCompression = (!bMoving && SmoothedSpeed < 0.34f)
        ? 0.23f : FMath::Lerp(0.50f, 0.88f, SprintBlend);

    // Advance normal swings from the contact phase. A stopped swing uses a
    // short time-based tail so release does not leave the foot in the air.
    for (int32 Side = 0; Side < 2; ++Side)
    {
        FSwing& Swing = Swings[Side];
        FAshGaitFootContact& Foot = Output.Feet[Side];
        if (!Swing.bActive)
        {
            continue;
        }

        if (Swing.bPivot)
        {
            Swing.Alpha = FMath::Clamp(Swing.Alpha + DeltaSeconds / Swing.Duration, 0.0f, 1.0f);
            const float Alpha = Ease(Swing.Alpha);
            Foot.Position = FMath::Lerp(Swing.From, Swing.Target, Alpha);
            Foot.Position.Y = FMath::Lerp(Swing.From.Y, Swing.Target.Y, Alpha)
                + FMath::Sin(PI * Alpha) * 0.045f;
            Foot.YawRadians = Swing.FromYaw
                + FMath::FindDeltaAngleRadians(Swing.FromYaw, Swing.TargetYaw) * Alpha;
            Foot.PitchRadians = FMath::Sin(PI * Alpha) * 0.18f;
            if (Swing.Alpha >= 1.0f)
            {
                PlantFoot(Side);
                NextPivotFoot = 1 - Side;
                PivotCooldown = 0.06f;
            }
            continue;
        }

        const float ContactPhase = Side == 0 ? 0.0f : 0.5f;
        const bool bCrossed = CrossedContact(PreviousPhase, NextPhase, ContactPhase)
            && bMoving && StopTimer <= 0.0f;
        if (bCrossed)
        {
            Foot.Position = Swing.Target;
            Foot.YawRadians = Swing.TargetYaw;
            PlantFoot(Side);
            continue;
        }

        const float SwingFraction = FMath::Lerp(
            FMath::Lerp(0.40f, 0.48f, JogBlend), 0.56f, SprintBlend);
        const float TravelToContact = FMath::Clamp(
            ToContact(Output.Phase, ContactPhase) / FMath::Max(SwingFraction, 0.01f), 0.0f, 1.0f);

        // Only a mid-swing direction change needs live re-aiming. Steady walk,
        // sprint and diagonal strides latch their landing target at lift. The
        // old per-frame AimSwing accumulated forward target drift, planting the
        // foot beyond reach so the subsequent stance was clamped and slid with
        // the root. Stop/reverse/diagonal transitions still use bounded steering.
        if (bMoving && StopTimer <= 0.0f && !Swing.bStopping && Swing.bRedirected)
        {
            FVector DesiredTarget;
            float DesiredYaw = Swing.TargetYaw;
            AimSwing(Side, LocationMeters, Velocity, YawRadians, Stride,
                SwingFraction, TravelToContact, DesiredTarget, DesiredYaw);
            const float FadeStart = 0.70f;
            const float Fade = 1.0f - Ease(FMath::Clamp((Swing.Alpha - FadeStart) / 0.24f, 0.0f, 1.0f));
            const float Blend = (1.0f - FMath::Exp(-32.0f * DeltaSeconds)) * Fade;
            const float MaxStep = 0.06f;
            Swing.Target += (DesiredTarget - Swing.Target).GetClampedToMaxSize(MaxStep) * Blend;
            Swing.TargetYaw += FMath::FindDeltaAngleRadians(Swing.TargetYaw, DesiredYaw) * Blend;
        }

        if (Swing.bStopping)
        {
            Swing.Alpha = FMath::Clamp(Swing.Alpha + DeltaSeconds / Swing.StopDuration, 0.0f, 1.0f);
        }
        else
        {
            Swing.Alpha = FMath::Max(Swing.Alpha, FMath::Clamp(
                1.0f - ToContact(Output.Phase, ContactPhase) / SwingFraction, 0.0f, 1.0f));
        }

        Output.LandingWeight[Side] = Ease(FMath::Clamp((Swing.Alpha - 0.55f) / 0.45f, 0.0f, 1.0f));
        const float Alpha = Ease(Swing.Alpha);
        float Lift = FMath::Lerp(0.09f, 0.20f, SprintBlend);
        if (Swing.bStopping)
        {
            Lift = 0.075f;
        }
        else if (Swing.bRedirected)
        {
            Lift += 0.015f;
        }
        if (Swing.bLaunchStep)
        {
            Lift *= 0.85f;
        }
        const float PitchLift = Swing.bStopping
            ? 0.22f : FMath::Lerp(0.42f, 0.68f, SprintBlend);
        Foot.Position = FMath::Lerp(Swing.From, Swing.Target, Alpha);
        Foot.Position.Y = FMath::Lerp(Swing.From.Y, Swing.Target.Y, Alpha)
            + FMath::Sin(PI * Alpha) * Lift;
        Foot.YawRadians = Swing.FromYaw
            + FMath::FindDeltaAngleRadians(Swing.FromYaw, Swing.TargetYaw) * Alpha;
        Foot.PitchRadians = FMath::Lerp(Swing.FromPitch, 0.0f, Alpha)
            + FMath::Sin(PI * Alpha) * PitchLift;

        if (Swing.Alpha >= 1.0f)
        {
            PlantFoot(Side);
        }
    }

    // Post-stop stance closure. A single far planted foot must not remain
    // stranded after the airborne recovery step. Run at most two lifted steps
    // per stop, always with the other foot planted; never translate both soles
    // together and never snap a planted foot.
    const bool bTurnPending =
        FMath::Abs(FMath::FindDeltaAngleRadians(YawRadians, Output.Feet[0].YawRadians)) > 0.12f
        || FMath::Abs(FMath::FindDeltaAngleRadians(YawRadians, Output.Feet[1].YawRadians)) > 0.12f;
    if (!bMoving && SmoothedSpeed < 0.08f && SettleCooldown <= 0.0f && SettleSteps < 2
        && !Swings[0].bActive && !Swings[1].bActive
        && Output.Feet[0].bPlanted && Output.Feet[1].bPlanted
        && !bNeedPivot && !bPivotActive && !bTurnPending)
    {
        FVector Desired[2];
        float DesiredYaw[2] = {0.0f, 0.0f};
        StanceTarget(0, LocationMeters, YawRadians, Desired[0], DesiredYaw[0]);
        StanceTarget(1, LocationMeters, YawRadians, Desired[1], DesiredYaw[1]);
        const float Error0 = FVector::Dist2D(Output.Feet[0].Position, Desired[0]);
        const float Error1 = FVector::Dist2D(Output.Feet[1].Position, Desired[1]);
        const FVector Center = (Output.Feet[0].Position + Output.Feet[1].Position) * 0.5f;
        const FVector DesiredCenter = LocationMeters + SimForward(YawRadians) * 0.015f;
        const float CenterError = FVector::Dist2D(Center, DesiredCenter);
        if (FMath::Max(Error0, Error1) > 0.14f || CenterError > 0.10f)
        {
            const int32 StepSide = Error0 >= Error1 ? 0 : 1;
            BeginSettleStep(StepSide, LocationMeters, YawRadians);
        }
    }

    Output.bStopping = Output.bStopping
        || Swings[0].bStopping || Swings[1].bStopping;
    Output.bPivot = Swings[0].bPivot || Swings[1].bPivot;

    // Start a new swing when the next contact is inside the stance window.
    // The first moving frame chooses the trailing boot (forward/reverse) or
    // the outside boot (strafe) so a launch cannot begin with a crossed step.
    if (bMoving && StopTimer <= 0.0f)
    {
        const float SwingFraction = FMath::Lerp(
            FMath::Lerp(0.40f, 0.48f, JogBlend), 0.56f, SprintBlend);
        const float SwingStride = bUseTransitionLaunch
            ? FMath::Max(0.34f, Stride * 0.72f) : Stride;
        int32 FirstSide = 0;
        if (bUseTransitionLaunch)
        {
            if (SideGait > 0.5f)
            {
                FirstSide = SmoothedLateral >= 0.0f ? 1 : 0;
            }
            else
            {
                const float LeftAhead = (Output.Feet[0].Position - LocationMeters).Dot(TravelDirection);
                const float RightAhead = (Output.Feet[1].Position - LocationMeters).Dot(TravelDirection);
                FirstSide = LeftAhead <= RightAhead ? 0 : 1;
            }
        }
        for (int32 Offset = 0; Offset < 2; ++Offset)
        {
            const int32 Side = (FirstSide + Offset) % 2;
            if (!Output.Feet[Side].bPlanted)
            {
                continue;
            }
            const float ContactPhase = Side == 0 ? 0.0f : 0.5f;
            const float Distance = ToContact(Output.Phase, ContactPhase);
            const bool bMayOverlap = SmoothedSpeed > 2.35f;
            const bool bOtherPlanted = Output.Feet[1 - Side].bPlanted;
            const bool bStartPreferred = bUseTransitionLaunch && Side == FirstSide;
            if ((Distance <= SwingFraction || bStartPreferred) && (bOtherPlanted || bMayOverlap))
            {
                BeginSwing(Side, LocationMeters, Velocity, YawRadians, SwingStride, SwingFraction, Distance);
                Swings[Side].bLaunchStep = bUseTransitionLaunch;
                Swings[Side].bRedirected = bDirectionChanged || bReversing;
                break;
            }
        }
    }

    const FAshGaitFootContact& Left = Output.Feet[0];
    const FAshGaitFootContact& Right = Output.Feet[1];
    const float SupportTarget = Left.bPlanted == Right.bPlanted ? 0.0f : (Left.bPlanted ? -1.0f : 1.0f);
    SupportBlend = Damp(SupportBlend, SupportTarget, 16.0f, DeltaSeconds);
    const bool bAirborne = !Left.bPlanted && !Right.bPlanted;
    FlightBlend = Damp(FlightBlend, bAirborne ? SprintBlend : 0.0f, 26.0f, DeltaSeconds);
    const float Separation = (Left.Position.X - Right.Position.X) * FMath::Sin(YawRadians)
        + (Left.Position.Z - Right.Position.Z) * FMath::Cos(YawRadians);
    SwingBlend = Damp(SwingBlend,
        FMath::Clamp(Separation / FMath::Max(Stride * 0.92f, 0.01f), -1.0f, 1.0f) * Activity,
        21.0f, DeltaSeconds);

    const float TurnLoad = FMath::Max(
        TurnRecovery > 0.0f ? 1.0f : 0.0f,
        FMath::Clamp((FMath::Abs(SmoothedTurn) - 0.75f) / 3.5f, 0.0f, 1.0f));
    const float StopLoad = StopTimer > 0.0f ? 0.85f : 0.0f;
    const float BraceTarget = FMath::Max(TurnLoad, StopLoad)
        * FMath::Clamp(SmoothedSpeed / 1.8f, 0.0f, 1.0f);
    Brace = Damp(Brace, BraceTarget, BraceTarget > 0.01f ? 22.0f : 10.0f, DeltaSeconds);

    Output.Compression = Compression;
    Output.Brace = Brace;
    Output.FlightBlend = FlightBlend;
    Output.SupportBlend = SupportBlend;
    Output.SwingBlend = SwingBlend;
    const float SupportBob = FMath::Sin(Output.Phase * TwoPi * 2.0f) * 0.7f * Activity;
    Output.PelvisOffsetCm = -1.35f * Activity + SupportBob - 0.35f * PivotWeight
        - 2.4f * Compression - 5.2f * Brace + 2.2f * FlightBlend;

    PreviousLocation = LocationMeters;
    PreviousYaw = YawRadians;
    PreviousSmoothedForward = SmoothedForward;
    PreviousSmoothedLateral = SmoothedLateral;
    PreviousTravelDirection = TravelDirection;
    bWasMoving = bMoving;
}

namespace
{
void SampleSequence(const UAnimSequence* Sequence, const float Time, FCompactPose& Pose, FBlendedCurve& Curve,
    UE::Anim::FStackAttributeContainer& Attributes)
{
    if (!Sequence)
    {
        return;
    }
    FAnimationPoseData PoseData(Pose, Curve, Attributes);
    Sequence->GetAnimationPose(PoseData, FAnimExtractContext(Time, false, FDeltaTimeRecord(), true));
}
}

struct FAshWatchmanGaitInstanceProxy final : public FAnimInstanceProxy
{
    explicit FAshWatchmanGaitInstanceProxy(UAnimInstance* InAnimInstance)
        : FAnimInstanceProxy(InAnimInstance)
    {
    }

    void SetInput(const FAshWatchmanGaitAnimInput& InInput)
    {
        Input = InInput;
    }

    void SetSequences(const UAnimSequence* InIdle, const UAnimSequence* InWalk,
        const UAnimSequence* InJog, const UAnimSequence* InSprint)
    {
        Idle = InIdle;
        Walk = InWalk;
        Jog = InJog;
        Sprint = InSprint;
    }

    virtual void UpdateAnimationNode(const FAnimationUpdateContext& InContext) override
    {
        // There is no UAnimGraph node tree here. Keep the shared update counter
        // advancing so the skeletal mesh treats this as a live pose source.
        UpdateCounter.Increment();
    }

    virtual bool Evaluate(FPoseContext& Output) override
    {
        const FBoneContainer& BoneContainer = Output.Pose.GetBoneContainer();
        const UAnimSequence* Sequences[4] = {Idle, Walk, Jog, Sprint};
        float Weights[4] = {Input.Weights[0], Input.Weights[1], Input.Weights[2], Input.Weights[3]};
        float Sum = 0.0f;
        for (int32 Index = 0; Index < 4; ++Index)
        {
            Weights[Index] = FMath::Max(0.0f, Weights[Index]);
            if (Sequences[Index] && Weights[Index] > 1.0e-4f)
            {
                Sum += Weights[Index];
            }
        }
        if (Sum <= KINDA_SMALL_NUMBER)
        {
            for (int32 Index = 0; Index < 4; ++Index)
            {
                if (Sequences[Index])
                {
                    Weights[Index] = 1.0f;
                    Sum = 1.0f;
                    break;
                }
            }
        }

        FCompactPose TempPose;
        TempPose.SetBoneContainer(&BoneContainer);
        TempPose.ResetToRefPose();
        FBlendedCurve TempCurve;
        TempCurve.InitFrom(BoneContainer);
        UE::Anim::FStackAttributeContainer TempAttributes;

        bool bSampled = false;
        float AccumulatedWeight = 0.0f;
        for (int32 Index = 0; Index < 4; ++Index)
        {
            if (!Sequences[Index] || Weights[Index] <= 1.0e-4f)
            {
                continue;
            }

            const float NormalizedWeight = Weights[Index] / Sum;
            const float Length = Sequences[Index]->GetPlayLength();
            const float PhaseTime = (Index == WeightIdle)
                ? Input.IdlePositionSeconds
                : Input.Phase * Length;
            const float Time = Length > KINDA_SMALL_NUMBER ? FMath::Fmod(PhaseTime, Length) : 0.0f;

            if (!bSampled)
            {
                FAnimationPoseData OutData(Output);
                Sequences[Index]->GetAnimationPose(OutData, FAnimExtractContext(Time, false, FDeltaTimeRecord(), true));
                bSampled = true;
                AccumulatedWeight = NormalizedWeight;
            }
            else
            {
                TempPose.ResetToRefPose();
                TempCurve.InitFrom(BoneContainer);
                SampleSequence(Sequences[Index], Time, TempPose, TempCurve, TempAttributes);
                FAnimationPoseData OutData(Output);
                FAnimationPoseData TempData(TempPose, TempCurve, TempAttributes);
                const float BlendWeight = AccumulatedWeight + NormalizedWeight;
                const float OutWeight = BlendWeight > KINDA_SMALL_NUMBER
                    ? AccumulatedWeight / BlendWeight
                    : 1.0f;
                FAnimationRuntime::BlendTwoPosesTogetherInPlace(OutData, TempData, OutWeight);
                AccumulatedWeight = BlendWeight;
            }
        }

        if (!bSampled)
        {
            Output.ResetToRefPose();
        }

        const FTransform ComponentTransform = GetComponentTransform();
        const FQuat ComponentRotation = ComponentTransform.GetRotation();
        const FVector ComponentUp = ComponentRotation.UnrotateVector(FVector(0.0f, 0.0f, 1.0f));
        const FVector ComponentForward = ComponentRotation.UnrotateVector(Input.WorldForward.GetSafeNormal());
        const FVector ComponentRight = ComponentRotation.UnrotateVector(Input.WorldRight.GetSafeNormal());

        FCSPose<FCompactPose> Pose;
        Pose.InitPose(Output.Pose);

        if (Input.bUseFootIK && FMath::Abs(Input.PelvisOffsetCm) > KINDA_SMALL_NUMBER)
        {
            const FCompactPoseBoneIndex HipsIndex = FindCompactBone(BoneContainer, Input.Bones.Hips);
            if (IsValidBone(HipsIndex))
            {
                FTransform Hips = Pose.GetComponentSpaceTransform(HipsIndex);
                Hips.AddToTranslation(ComponentUp * Input.PelvisOffsetCm);
                Pose.SetComponentSpaceTransform(HipsIndex, Hips);
            }
        }

        if (Input.bUseFootIK)
        {
            for (int32 Side = 0; Side < 2; ++Side)
            {
                const FCompactPoseBoneIndex UpperIndex = FindCompactBone(BoneContainer, Input.Bones.UpLeg[Side]);
                const FCompactPoseBoneIndex LowerIndex = FindCompactBone(BoneContainer, Input.Bones.Leg[Side]);
                const FCompactPoseBoneIndex FootIndex = FindCompactBone(BoneContainer, Input.Bones.Foot[Side]);
                const FCompactPoseBoneIndex ToeIndex = FindCompactBone(BoneContainer, Input.Bones.Toe[Side]);
                if (!IsValidBone(UpperIndex) || !IsValidBone(LowerIndex) || !IsValidBone(FootIndex))
                {
                    continue;
                }

                const float FootYaw = Input.FootYawRadians[Side];
                const float FootPitch = FMath::Clamp(Input.FootPitchRadians[Side], -0.65f, 0.75f);
                const float FootYawDegrees = FMath::RadiansToDegrees(FootYaw) - 90.0f;
                const FRotator FootYawRotation(0.0f, FootYawDegrees, 0.0f);
                const FRotator FootRotation(FMath::RadiansToDegrees(FootPitch), FootYawDegrees, 0.0f);
                const FVector FootForwardFlat = FootYawRotation.Vector();
                const FVector TargetFootForward = ComponentRotation.UnrotateVector(FootRotation.Vector()).GetSafeNormal();
                const FVector AnkleWorld = Input.WorldSoleCm[Side]
                    + FVector(0.0f, 0.0f, Input.AnkleHeightCm)
                    - FootForwardFlat * (Input.SoleForwardCm * FMath::Cos(FootPitch));
                const FVector Effector = ComponentTransform.InverseTransformPosition(AnkleWorld);
                const FVector Root = Pose.GetComponentSpaceTransform(UpperIndex).GetLocation();
                const FVector JointTarget = Root + ComponentForward * 200.0f
                    + ComponentRight * (Side == 0 ? -25.0f : 25.0f);
                const float FootYawDelta = FMath::FindDeltaAngleRadians(Input.ActorYawRadians, FootYaw);
                SolveLegIK(Pose, UpperIndex, LowerIndex, FootIndex, ToeIndex, Effector, JointTarget,
                    TargetFootForward, FootYawDelta, ComponentUp, Input.FootAlignWeight[Side]);
            }
        }

        // Small support-only correction to the evaluated performance: keep the natural
        // ankle height, toe roll and original knee pole. Never synthesize a swing leg.
        if (Input.bNativeCycle)
        {
            for (int Side=0;Side<2;++Side)
            {
                const auto U=FindCompactBone(BoneContainer,Input.Bones.UpLeg[Side]), L=FindCompactBone(BoneContainer,Input.Bones.Leg[Side]), F=FindCompactBone(BoneContainer,Input.Bones.Foot[Side]);
                const float Weight=Input.ContactLockWeight[Side];
                if (Weight<=.001f || !IsValidBone(U) || !IsValidBone(L) || !IsValidBone(F)) { HaveAnchor[Side]=false;continue; }
                auto A=Pose.GetComponentSpaceTransform(U),B=Pose.GetComponentSpaceTransform(L),C=Pose.GetComponentSpaceTransform(F);
                const FVector World=ComponentTransform.TransformPosition(C.GetLocation());
                if (!HaveAnchor[Side] || FVector::DistSquared2D(World,Anchor[Side])>35.*35.) { Anchor[Side]=World; HaveAnchor[Side]=true; }
                FVector Delta=Anchor[Side]-World;Delta.Z=0.;Delta=Delta.GetClampedToMaxSize(10.)*Weight;
                const FVector Eff=ComponentTransform.InverseTransformPosition(World+Delta);
                const FVector Pole=B.GetLocation()+ComponentForward*28.;
                AnimationCore::SolveTwoBoneIK(A,B,C,Pole,Eff,false,1.,1.);
                Pose.SetComponentSpaceTransform(U,A);Pose.SetComponentSpaceTransform(L,B);Pose.SetComponentSpaceTransform(F,C);
            }
        }

        // The lantern follows the palm. Move the real shoulder/elbow/wrist chain first,
        // instead of lifting a prop away from an unmodified hand. Component-space limb
        // lengths keep the solve valid for a recalibrated/import-scaled Hunter.
        if (Input.LanternRaiseAlpha > .001f)
        {
            const auto Upper = FindCompactBone(BoneContainer, Input.Bones.CarryArm);
            const auto Fore = FindCompactBone(BoneContainer, Input.Bones.CarryForearm);
            const auto Hand = FindCompactBone(BoneContainer, Input.Bones.CarryHand);
            if (IsValidBone(Upper) && IsValidBone(Fore) && IsValidBone(Hand))
            {
                auto A = Pose.GetComponentSpaceTransform(Upper);
                auto B = Pose.GetComponentSpaceTransform(Fore);
                auto C = Pose.GetComponentSpaceTransform(Hand);
                const FVector Origin = A.GetLocation();
                const double Reach = FVector::Distance(Origin, B.GetLocation()) + FVector::Distance(B.GetLocation(), C.GetLocation());
                // The patrol drops its shoulders when it moves. Carry the light a little
                // higher relative to that shoulder instead of dipping it with every step.
                const float CarryLift = Input.bNativeCycle ? .055f * (1.f - Input.Weights[WeightIdle]) : 0.f;
                const FVector High = Origin + (ComponentForward * .62 + ComponentRight * .145 + ComponentUp * (.23 + CarryLift)) * Reach * Input.LanternReachFraction;
                // Use the sampled elbow pole on entry; the raised elbow points out and down, not across the ribs.
                const FVector RaisedPole = Origin + (ComponentRight * .44 - ComponentUp * .72 - ComponentForward * .20) * Reach;
                const FVector Pole = FMath::Lerp(B.GetLocation(), RaisedPole, Input.LanternRaiseAlpha);
                const FVector Effector = FMath::Lerp(C.GetLocation(), High, Input.LanternRaiseAlpha);
                AnimationCore::SolveTwoBoneIK(A, B, C, Pole, Effector, false, 1., 1.);
                // A two-bone solve translates the wrist but retains its sampled
                // idle orientation. At chest height that folded the hand sharply
                // back over the vertical forearm. Aim the metacarpal with the
                // rising forearm, retaining the source twist and finger motion.
                const auto Palm = FindCompactBone(BoneContainer, Input.Bones.CarryPalm);
                if (IsValidBone(Palm) && BoneContainer.GetParentBoneIndex(Palm) == Hand)
                {
                    // Query the sampled LOCAL child, not the cached component
                    // pose: the latter would pin the knuckle prior to solving.
                    const FVector Current = C.TransformVector(Output.Pose[Palm].GetTranslation()).GetSafeNormal();
                    const FVector Arm = (C.GetLocation()-B.GetLocation()).GetSafeNormal();
                    const FVector Desired = (Arm*.72 + ComponentForward*.35 - ComponentUp*.10).GetSafeNormal();
                    if (!Current.IsNearlyZero() && !Desired.IsNearlyZero())
                    {
                        const FQuat Follow = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Current,Desired), Input.LanternRaiseAlpha);
                        C.SetRotation((Follow*C.GetRotation()).GetNormalized());
                    }
                }
                Pose.SetComponentSpaceTransform(Upper, A);
                Pose.SetComponentSpaceTransform(Fore, B);
                Pose.SetComponentSpaceTransform(Hand, C);
            }
        }

        FCSPose<FCompactPose>::ConvertComponentPosesToLocalPosesSafe(Pose, Output.Pose);
        return true;
    }

private:
    FVector Anchor[2]={FVector::ZeroVector,FVector::ZeroVector};
    bool HaveAnchor[2]={false,false};
    const UAnimSequence* Idle = nullptr;
    const UAnimSequence* Walk = nullptr;
    const UAnimSequence* Jog = nullptr;
    const UAnimSequence* Sprint = nullptr;
    FAshWatchmanGaitAnimInput Input;
};

UAshWatchmanGaitAnimInstance::UAshWatchmanGaitAnimInstance(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    bUseMultiThreadedAnimationUpdate = false;
}

FAnimInstanceProxy* UAshWatchmanGaitAnimInstance::CreateAnimInstanceProxy()
{
    return new FAshWatchmanGaitInstanceProxy(this);
}

void UAshWatchmanGaitAnimInstance::ConfigureSequences(UAnimSequence* InIdle, UAnimSequence* InWalk,
    UAnimSequence* InJog, UAnimSequence* InSprint)
{
    IdleSequence = InIdle;
    WalkSequence = InWalk;
    JogSequence = InJog;
    SprintSequence = InSprint;
}

void UAshWatchmanGaitAnimInstance::ConfigureBones(const FAshWatchmanGaitBoneSet& InBones)
{
    Bones = InBones;
}

void UAshWatchmanGaitAnimInstance::SetGaitInput(const FAshWatchmanGaitAnimInput& InInput)
{
    PendingInput = InInput;
    PendingInput.Bones = Bones;
}

void UAshWatchmanGaitAnimInstance::NativeUpdateAnimation(const float DeltaSeconds)
{
    Super::NativeUpdateAnimation(DeltaSeconds);

    FAshWatchmanGaitInstanceProxy& Proxy = GetProxyOnGameThread<FAshWatchmanGaitInstanceProxy>();
    Proxy.SetSequences(IdleSequence, WalkSequence, JogSequence, SprintSequence);
    Proxy.SetInput(PendingInput);
}
