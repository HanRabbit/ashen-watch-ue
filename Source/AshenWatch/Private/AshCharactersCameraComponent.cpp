#include "AshCharactersCameraComponent.h"

#include "AshCollision.h"
#include "AshCourtDressing.h"
#include "AshPortalCameraHull.h"
#include "Components/StaticMeshComponent.h"
#include "EngineGlobals.h"
#include "AshLevel.h"
#include "CollisionQueryParams.h"
#include "Engine/World.h"

namespace
{
float DampValue(const float From, const float To, const float Rate, const float DeltaSeconds)
{
    const float Alpha = 1.0f - FMath::Exp(-Rate * FMath::Max(0.0f, DeltaSeconds));
    return FMath::Lerp(From, To, Alpha);
}

float CameraClamp01(const float Value)
{
    return FMath::Clamp(Value, 0.0f, 1.0f);
}

// A short clear sample at a jamb must not start the boom back out only to
// collapse it again on the next look update. A final clip also resets this
// timer, so its safe length can feed back before release resumes.
constexpr float BoomReleaseDeadbandM = 0.025f;
constexpr float BoomReleaseHoldSeconds = 0.14f;
}

UAshCharactersCameraComponent::UAshCharactersCameraComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
    bAutoActivate = false;
    bUsePawnControlRotation = false;
    // Gameplay lens only: retain a short shutter on moving limbs but avoid the
    // full-screen smear that hid obstacles on quick turns in the lantern-lit nave.
    PostProcessSettings.bOverride_MotionBlurAmount = true;
    PostProcessSettings.MotionBlurAmount = .18f;
    PostProcessSettings.bOverride_MotionBlurMax = true;
    PostProcessSettings.MotionBlurMax = 2.f;
    PostProcessSettings.bOverride_MotionBlurTargetFPS = true;
    PostProcessSettings.MotionBlurTargetFPS = 60;
    FieldOfView = FMath::RadiansToDegrees(
        2.0f * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(Settings.VerticalFieldOfViewDeg * 0.5f))
            * Settings.ReferenceAspectRatio));
}

void UAshCharactersCameraComponent::RegisterDoorLeaf(UStaticMeshComponent* Leaf)
{
    if (Leaf) DoorLeaves.AddUnique(Leaf);
}

float UAshCharactersCameraComponent::SweepClearT(
    const float AX,
    const float AZ,
    const float AY,
    const float Dir,
    const float Len,
    const float BY,
    const Ashen::FDoors& Doors, const Ashen::FCollisionBoxes* Dressing) const
{
    if (!Settings.bUseSimulationCollision) return 1.f;
    const float BX = AX + FMath::Sin(Dir) * Len;
    const float BZ = AZ + FMath::Cos(Dir) * Len;
    return static_cast<float>(Ashen::ShoulderCameraClearT(AX, AZ, AY, BX, BZ, BY, Doors, Dressing));
}

TPair<float, float> UAshCharactersCameraComponent::SweepFan(
    const float AX,
    const float AZ,
    const float AY,
    const float Dir,
    const float Len,
    const float BY,
    const Ashen::FDoors& Doors, const Ashen::FCollisionBoxes* Dressing) const
{
    const auto Cast = [&](const float Offset)
    {
        return SweepClearT(AX, AZ, AY, Dir + Offset, Len, BY, Doors, Dressing);
    };

    const int32 FanCount = FMath::Max(1, Settings.FanRaysPerSide);
    const float Step = FMath::DegreesToRadians(FMath::Max(0.0f, Settings.FanStepDegrees));
    const float Span = FanCount * Step;
    const float Hard = Cast(0.0f);
    float Soft = Hard;

    for (const float Side : {-1.0f, 1.0f})
    {
        float TPrev = Hard;
        float OPrev = 0.0f;
        for (int32 K = 1; K <= FanCount; ++K)
        {
            const float O = K * Step;
            const float T = Cast(O * Side);
            if (FMath::Abs(T - TPrev) > 0.06f)
            {
                float Lo = OPrev;
                float Hi = O;
                float TLo = TPrev;
                float THi = T;
                for (int32 I = 0; I < 5; ++I)
                {
                    const float Mid = (Lo + Hi) * 0.5f;
                    const float TMid = Cast(Mid * Side);
                    if (FMath::Abs(TMid - TLo) < FMath::Abs(TMid - THi))
                    {
                        Lo = Mid;
                        TLo = TMid;
                    }
                    else
                    {
                        Hi = Mid;
                        THi = TMid;
                    }
                }
                Soft = FMath::Min(Soft, TLo + Lo / Span);
                Soft = FMath::Min(Soft, THi + Hi / Span);
            }
            Soft = FMath::Min(Soft, T + O / Span);
            TPrev = T;
            OPrev = O;
        }
    }

    return TPair<float, float>(Hard, Soft);
}

bool UAshCharactersCameraComponent::TryWorldSweep(
    const FVector& FromWorld,
    const FVector& ToWorld,
    FVector& OutWorld) const
{
    const UWorld* World = GetWorld();
    if (!World || Settings.WorldSweepRadiusCm <= 0.0f)
    {
        return false;
    }

    FHitResult Hit;
    FCollisionQueryParams Params(TEXT("AshCharactersCameraAvoid"), false, GetOwner());
    Params.AddIgnoredActor(GetOwner());
    const FCollisionShape Shape = FCollisionShape::MakeSphere(Settings.WorldSweepRadiusCm);
    if (!World->SweepSingleByChannel(Hit, FromWorld, ToWorld, FQuat::Identity, ECC_Camera, Shape, Params))
    {
        return false;
    }

    const FVector Direction = (ToWorld - FromWorld).GetSafeNormal();
    OutWorld = Hit.Location - Direction * Settings.WorldSweepRadiusCm;
    return true;
}

float UAshCharactersCameraComponent::UpdateOverShoulderCamera(
    const FAshCharactersWalkState& Walk,
    const FAshCharactersDayObservation& Day,
    const float DeltaSeconds)
{
    if (!bCameraUpdateEnabled)
    {
        return LastBoomDistanceM;
    }

    const float Dt = FMath::Clamp(DeltaSeconds, 0.0f, 0.1f);
    LastFinalClipCorrectionM = 0.0f;
    LastPreFeedbackBoomTargetM = 0.0f;
    const FVector Foot = Walk.LocationMeters;
    const Ashen::FDoors Doors{Day.bGatehouseDoorOpen, Day.bGateDoorOpen, Day.bChapelFrontDoorOpen};

    // Presentation supplies collision-resolved ground speed. Zero is a valid
    // measurement, not a request to substitute held movement/sprint keys.
    const float TravelSpeed = FMath::Clamp(Walk.SpeedMetersPerSecond, 0.f, Settings.SprintSpeedMps);

    const bool bTeleport = !bHasPreviousFoot || FMath::Square(Foot.X - PreviousFoot.X) + FMath::Square(Foot.Z - PreviousFoot.Z) > FMath::Square(1.25);
    if (bTeleport || !bSprung)
    {
        bConstrainClippedSpring = false;
        ShoulderHold = BoomReleaseElapsed = 0.f;
        CameraDistance = Settings.DistanceM;
        CameraShoulder = Settings.ShoulderOffsetM;
        SmoothedYaw = Walk.ViewYawRadians;
        SmoothedPitch = Walk.ViewPitchRadians;
        SmoothedSpeed = 0.0f;
        KickTime = 0.0f;
        bSprung = false;
    }
    else if (Dt > 0.0f)
    {
        SmoothedSpeed = DampValue(SmoothedSpeed, TravelSpeed, 7.0f, Dt);
    }
    PreviousFoot = Foot;
    bHasPreviousFoot = true;

    const float DeltaYaw = FMath::FindDeltaAngleRadians(SmoothedYaw, Walk.ViewYawRadians);
    // Small continuous looks and a deliberate 150-degree mouse flick are different
    // requests. Keep the ordinary angular cap but let large errors catch up; the boom
    // still follows the critically damped collision-safe translation path below.
    const float CatchUp = FMath::SmoothStep(15.f, 82.f, FMath::RadiansToDegrees(FMath::Abs(DeltaYaw)));
    const float MaxRate = FMath::Lerp(Settings.MaxYawRateRadiansPerSecond,
        FMath::Max(Settings.MaxYawRateRadiansPerSecond, Settings.QuickTurnMaxRate), CatchUp);
    const float YawStep = DampValue(0.0f, DeltaYaw, Settings.LookTrackingRate, Dt);
    SmoothedYaw += FMath::Clamp(
        YawStep,
        -MaxRate * Dt,
        MaxRate * Dt);
    SmoothedPitch = DampValue(SmoothedPitch, Walk.ViewPitchRadians, 14.0f, Dt);

    const float Stride = CameraClamp01(SmoothedSpeed / FMath::Max(0.01f, Settings.WalkSpeedMps));
    const float Sprint = CameraClamp01(
        (SmoothedSpeed - Settings.WalkSpeedMps)
        / FMath::Max(0.01f, Settings.SprintSpeedMps - Settings.WalkSpeedMps));
    const float Dist = Settings.DistanceM + Sprint * Settings.SprintDistanceM;

    const float Sy = FMath::Sin(SmoothedYaw);
    const float Cy = FMath::Cos(SmoothedYaw);
    const float Cp = FMath::Cos(SmoothedPitch);
    // Original camera math treats positive pitch as looking down. UE/API pitch is up.
    const float Sp = -FMath::Sin(SmoothedPitch);
    const float PivotY = static_cast<float>(Foot.Y) + Settings.PivotHeightM;

    const float Reach = Settings.ShoulderOffsetM + 0.3f;
    const auto* Dressing = AshCourtDressingPlayerBoxes(this);
    const TPair<float, float> Side = SweepFan(
        static_cast<float>(Foot.X),
        static_cast<float>(Foot.Z),
        PivotY,
        SmoothedYaw + PI * 0.5f,
        Reach,
        PivotY,
        Doors, Dressing);
    const float ShoulderHard = FMath::Max(0.0f, FMath::Min(Settings.ShoulderOffsetM, Side.Key * Reach - 0.3f));
    const float ShoulderWant = FMath::Max(0.0f, FMath::Min(Settings.ShoulderOffsetM, Side.Value * Reach - 0.3f));
    const float Room = FMath::Min(ShoulderHard,ShoulderWant);
    if (Room < CameraShoulder)
    {
        CameraShoulder = Room;
        ShoulderHold = BoomReleaseHoldSeconds;
    }
    else if (ShoulderHold > 0.f)
        ShoulderHold = FMath::Max(0.f,ShoulderHold-Dt);
    else CameraShoulder = DampValue(CameraShoulder,Room,6.f,Dt);

    // The near plane has area. A clear ray through the original traversal rectangle does not
    // guarantee that its corners fit between a jamb, a tilted arch and a swinging door.
    const double TanV=FMath::Tan(FMath::DegreesToRadians((Settings.VerticalFieldOfViewDeg+3.f)*.5f));
    const double Radius=FMath::Max(15.,double(GNearClippingPlane)*FMath::Sqrt(1.+TanV*TanV*(1.+FMath::Square(Settings.ReferenceAspectRatio))))+2.;
    const FAshPortalCameraHull Portal(AshCharactersSimToWorld(FVector(Foot.X,PivotY,Foot.Z)),Dist*100.+130.,Radius,DoorLeaves);
    const bool AtPortal=Settings.bUseSimulationCollision && !Portal.IsEmpty();
    auto ToSim=[](const FVector& W){ return FVector(W.X,W.Z,-W.Y)*.01; };
    const FVector Center=AshCharactersSimToWorld(FVector(Foot.X,PivotY,Foot.Z));
    const FVector Start=AtPortal ? Portal.ClearStart(Center) : Center;
    const FVector Right(Cy*100.,Sy*100.,0.);
    if (AtPortal)
    {
        const FVector BackDir(-Sy*Cp*Dist*100.,Cy*Cp*Dist*100.,Sp*Dist*100.);
        auto CanFrame=[&](double U){ const FVector A=Start+Right*U;
            return Portal.ClearFraction(Start,A)>=1. && Portal.ClearFraction(A,A+BackDir)>=1.; };
        if (!CanFrame(CameraShoulder) && CanFrame(0.))
        {
            double Lo=0.,Hi=CameraShoulder;
            for(int I=0;I<7;++I){ const double Mid=(Lo+Hi)*.5; if(CanFrame(Mid)) Lo=Mid; else Hi=Mid; }
            ShoulderHold=BoomReleaseHoldSeconds;
            CameraShoulder=Lo; // Prefer moving off the shoulder over losing the character in the doorway.
        }
    }
    const FVector DesiredAnchor=Start+Right*CameraShoulder;
    const FVector SafeAnchor=ToSim(AtPortal ? Portal.Limit(Start,DesiredAnchor) : DesiredAnchor);
    const float AnchorX=SafeAnchor.X, AnchorZ=SafeAnchor.Z, AnchorY=SafeAnchor.Y;
    // Keep the camera on the sightline above a waist-high gallery guard while looking up.
    // Pitch still follows input exactly: lift the boom, don't blunt or auto-aim the player's look.
    const float DesiredEyeY = AnchorY + Sp * Dist;
    const double RailFloor = Settings.bUseSimulationCollision && Sp < 0.f
        ? Ashen::ShoulderRailEyeFloor(Foot.X, Foot.Z, AnchorY, AnchorX-Sy*Cp*Dist, AnchorZ-Cy*Cp*Dist)
        : -TNumericLimits<double>::Max();
    const float BoomRise = float(FMath::Max(double(DesiredEyeY), RailFloor) - AnchorY) / Dist;
    const TPair<float, float> Back = SweepFan(
        AnchorX,
        AnchorZ,
        AnchorY,
        SmoothedYaw + PI,
        Cp * Dist,
        AnchorY + BoomRise * Dist,
        Doors, Dressing);

    float Hard = FMath::Max(0.0f, Back.Key * Dist - Settings.CollisionMarginM);
    const double Top = Ashen::CeilingY(Foot.X, Foot.Z, AshCharactersFloorToSim(Walk.Floor));
    if (Sp > 0.01f)
    {
        Hard = FMath::Min(Hard, FMath::Max(
            0.0f,
            (static_cast<float>(Top) - Settings.CollisionMarginM - AnchorY) / Sp));
    }
    if (Sp < -0.01f)
    {
        Hard = FMath::Min(Hard, (Settings.PivotHeightM - Settings.CollisionMarginM) / -Sp);
    }

    const float Want = FMath::Min(Hard, FMath::Max(0.0f, Back.Value * Dist - Settings.CollisionMarginM));
    if (Want < CameraDistance)
    {
        CameraDistance = Want;
        BoomReleaseElapsed = 0.0f;
    }
    else if (Want > CameraDistance + BoomReleaseDeadbandM)
    {
        BoomReleaseElapsed += Dt;
        if (BoomReleaseElapsed >= BoomReleaseHoldSeconds)
        {
            bConstrainClippedSpring = false;
            CameraDistance = DampValue(CameraDistance, Want, 4.5f, Dt);
        }
    }
    else
    {
        BoomReleaseElapsed = 0.0f;
    }
    const float D = CameraDistance;

    const FVector Target(
        AnchorX - Sy * Cp * D,
        AnchorY + BoomRise * D,
        AnchorZ - Cy * Cp * D);
    const FVector Anchor(AnchorX, AnchorY, AnchorZ);

    if (!bSprung)
    {
        FocusPosition = Anchor;
        SpringPosition = Target;
        SpringVelocity = FVector::ZeroVector;
        bSprung = true;
    }
    else
    {
        FocusPosition = FMath::Lerp(FocusPosition, Anchor, 1.0f - FMath::Exp(-Settings.FocusRate * Dt));
        FocusOffset = FocusPosition - Anchor;
        FocusOffset = FocusOffset.GetClampedToMaxSize(Settings.MaxFocusLagM);
        FocusPosition = Anchor + FocusOffset;

        const float Omega = Settings.SpringOmega;
        const float Decay = FMath::Exp(-Omega * Dt);
        SpringOffset = SpringPosition - Target;
        const FVector Impulse = SpringVelocity + SpringOffset * Omega;
        SpringPosition = Target + SpringOffset * Decay + Impulse * (Dt * Decay);
        // Derivative of (offset + impulse*t)*exp(-omega*t). The previous
        // offset-only term was missing omega*dt and overshot more at high FPS.
        SpringVelocity = (SpringVelocity - Impulse * (Omega * Dt)) * Decay;
    }

    const float PreFinalClipBoomDistanceM = FVector::Dist(Anchor, SpringPosition);
    bool bFinalClipped = false;
    // The shoulder anchor itself moves on a turn. Constraining the target alone does not
    // constrain the old, world-space spring: at 30 Hz it could rebound 27 cm on the next frame.
    // Apply the latch BEFORE the mandatory near-plane sweeps, so safety always has the last word.
    if (bConstrainClippedSpring && FVector::DistSquared(Anchor,SpringPosition)>FMath::Square(double(D)))
    {
        SpringPosition=Anchor+(SpringPosition-Anchor).GetClampedToMaxSize(D);
        SpringVelocity=FVector::ZeroVector;
    }
    const float ClearT = Settings.bUseSimulationCollision
        ? static_cast<float>(Ashen::ShoulderCameraClearT(Anchor.X, Anchor.Z, Anchor.Y, SpringPosition.X, SpringPosition.Z, SpringPosition.Y, Doors, Dressing))
        : 1.f;
    if (ClearT < 1.0f)
    {
        const float Length = FVector::Dist(Anchor, SpringPosition);
        const float PullBack = FMath::Max(0.0f, ClearT - 0.18f / FMath::Max(0.18f, Length));
        SpringPosition = FMath::Lerp(Anchor, SpringPosition, PullBack);
        SpringVelocity = FVector::ZeroVector;
        bFinalClipped = true;
    }

    FVector CameraWorld = AshCharactersSimToWorld(SpringPosition);
    const FVector PivotWorld = AshCharactersSimToWorld(Anchor);
    if (Settings.bUseWorldSweep)
    {
        FVector SweptWorld;
        if (TryWorldSweep(PivotWorld, CameraWorld, SweptWorld))
        {
            CameraWorld = SweptWorld;
            SpringVelocity = FVector::ZeroVector;
            bFinalClipped = true;
        }
    }

    if (AtPortal)
    {
        // Clip the actual spring, not just its target. Also keep the head-to-eye sightline on
        // the near side when orbiting around a reveal. Remove momentum into the obstruction.
        const FVector Safe=Portal.Limit(Start,Portal.Limit(PivotWorld,CameraWorld));
        if (!Safe.Equals(CameraWorld,.001))
        {
            SpringVelocity=FVector::ZeroVector;
            bFinalClipped = true;
        }
        CameraWorld=Safe;
    }
    SpringPosition=ToSim(CameraWorld);
    const float FinalBoomDistanceM = FVector::Dist(Anchor, SpringPosition);
    LastFinalClipCorrectionM = bFinalClipped
        ? FMath::Max(0.0f, PreFinalClipBoomDistanceM - FinalBoomDistanceM)
        : 0.0f;
    if (bFinalClipped)
    {
        // The target must know about post-spring clamps. Otherwise the spring
        // keeps accelerating beyond the safe point and clips again next frame.
        LastPreFeedbackBoomTargetM = CameraDistance;
        CameraDistance = FMath::Min(CameraDistance, FinalBoomDistanceM);
        bConstrainClippedSpring = true;
        BoomReleaseElapsed = 0.0f;
    }

    float KickX = 0.0f;
    float KickY = 0.0f;
    if (KickTime > 0.0f)
    {
        const float K = KickTime / 0.13f;
        KickX = FMath::Sin(KickSeed * 13.7f) * 0.06f * K;
        KickY = FMath::Cos(KickSeed * 7.3f) * 0.045f * K;
        KickTime = FMath::Max(0.0f, KickTime - Dt);
    }

    const float FollowAlpha = FMath::SmoothStep(0.4f, 1.3f, D);
    const FVector Follow = FMath::Lerp(Anchor, FocusPosition, FollowAlpha);
    const FVector LookSim(
        Follow.X + Sy * Cp * 6.0f + KickX,
        // A lifted rail shot must lift the aim point by the same amount as the camera;
        // otherwise a 21-degree input quietly becomes a 14.7-degree output over the guard.
        Follow.Y - Sp * 6.0f + (BoomRise - Sp) * D + KickY,
        // Simulation +Z is forward. Unlike the Three render frame, the look
        // target must continue forward from the camera, not mirror the boom.
        Follow.Z + Cy * Cp * 6.0f);
    const FVector LookWorld = AshCharactersSimToWorld(LookSim);

    SetWorldLocationAndRotation(CameraWorld, (LookWorld - CameraWorld).Rotation(), false, nullptr, ETeleportType::None);

    const float DesiredVerticalFov = Settings.VerticalFieldOfViewDeg + 3.0f * Stride;
    const float HorizontalHalf = FMath::Atan(
        FMath::Tan(FMath::DegreesToRadians(DesiredVerticalFov * 0.5f))
        * FMath::Max(0.1f, Settings.ReferenceAspectRatio));
    FieldOfView = DampValue(FieldOfView, FMath::RadiansToDegrees(2.0f * HorizontalHalf), 6.0f, Dt);
    LastBoomDistanceM = FinalBoomDistanceM;
    LastBoomTargetM = CameraDistance;
    return LastBoomDistanceM;
}

void UAshCharactersCameraComponent::ResetCamera()
{
    bSprung = false;
    bConstrainClippedSpring = false;
    bHasPreviousFoot = false;
    ShoulderHold = 0.f;
    CameraDistance = Settings.DistanceM;
    CameraShoulder = Settings.ShoulderOffsetM;
    BoomReleaseElapsed = 0.0f;
    SmoothedSpeed = 0.0f;
    KickTime = 0.0f;
    LastBoomDistanceM = Settings.DistanceM;
    LastFinalClipCorrectionM = 0.0f;
    LastBoomTargetM = Settings.DistanceM;
    LastPreFeedbackBoomTargetM = 0.0f;
    SpringVelocity = FVector::ZeroVector;
}

void UAshCharactersCameraComponent::SetCameraUpdateEnabled(const bool bEnabled)
{
    bCameraUpdateEnabled = bEnabled;
}

void UAshCharactersCameraComponent::AddHitKick(const float Strength)
{
    KickTime = 0.13f * FMath::Clamp(Strength, 0.0f, 2.0f);
    KickSeed = FMath::FRand() * 100.0f;
}
