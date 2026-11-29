#include "AshTripoShade.h"
#include "AshShadeChoreography.h"
#include "Materials/MaterialInstanceDynamic.h"

// Suspended from the sternum: attention reaches the cowl first, mass turns through the
// ribs, then the hems and empty feet come round. Nothing here changes the sim root or hit timing.
void UAshTripoShade::PerformGrey(const FAshGhostObservation& G,float Dt,const FVector& At,bool Snap)
{
    using M=EAshGhostMode;
    auto Alpha=[&](float Hz){ return Snap ? 1.f : 1.f-FMath::Exp(-Hz*Dt); };
    auto Ease=[](float A,float B,float T){return FMath::SmoothStep(A,B,T);};
    const FVector Up=FVector::UpVector;
    const FRotator BodyRotation(0,Heading-Forward.Rotation().Yaw,0);
    FVector Velocity=(!Snap && Dt>SMALL_NUMBER) ? (At-Last)/Dt : FVector::ZeroVector;
    Velocity.Z=0;
    // World-space filters keep momentum when the mesh turns in place or suddenly stops.
    // In reverse flight the legs trail the direction of travel, not the aim direction.
    GreyDrift=FMath::Lerp(GreyDrift,(Velocity/165.f).GetClampedToMaxSize(1.35),Alpha(7.4f));
    GreyTail=FMath::Lerp(GreyTail,GreyDrift,Alpha(3.6f));
    GreyTurn=FMath::Lerp(GreyTurn,FMath::Clamp(YawRate/155.f,-1.f,1.f),Alpha(4.f));
    const FVector Flow=BodyRotation.UnrotateVector(GreyDrift), Tail=BodyRotation.UnrotateVector(GreyTail);
    const float Along=FVector::DotProduct(Forward,Flow), Across=FVector::DotProduct(Right,Flow);
    // Because both velocities are filtered in world space, braking or reversing makes
    // the hood settle first and the fabric/legs continue along the *old* travel vector.
    const FVector SlipVelocity=(Tail-Flow).GetClampedToMaxSize(.80);
    const float Overrun=FVector::DotProduct(Forward,SlipVelocity);
    const float Bank=FVector::DotProduct(Right,SlipVelocity);
    const float Draw=G.Mode==M::Windup ? Ease(0,1,G.ModeSeconds/FMath::Max(.05f,G.WarningSeconds)) : 0.f;
    const float Gather=DrawPose, Release=StrikePose;
    const float GuardWant=(G.Mode==M::Recoil || G.Mode==M::Flee) ? 1.f : 0.f;
    GreyGuard=FMath::Lerp(GreyGuard,GuardWant,Alpha(GuardWant>GreyGuard ? 8.2f : 4.f));
    // The palm catches the glare, then the hood turns behind the near shoulder.
    // The outer sleeve unfurls on a wider arc; neither arm is pinned to the face.
    const float ClearGoal=GuardWant*Ease(.16f,1.62f,RepelTime);
    RepelOpen=FMath::Lerp(RepelOpen,ClearGoal,Alpha(5.8f));
    const float Fan=RepelOpen;
    const float Listen=G.Mode==M::Alert || G.Mode==M::Investigate ? 1.f : 0.f;
    const float KnockKey=G.Mode==M::Bang ? FMath::Pow(FMath::Max(0.f,FMath::Sin(G.ModeSeconds*5.2f)),3.f) : 0.f;
    KnockPose=FMath::Lerp(KnockPose,KnockKey,Alpha(12.f));
    GreyReach=FMath::Lerp(GreyReach,Listen*.65f+(G.Mode==M::Chase?.46f:0.f),Alpha(3.3f));
    const float Fade=1.f-G.Opacity;
    const float Swell=FMath::Sin(.86f*Clock), Eddy=FMath::Sin(.61f*Clock+1.35f);
    // Slow, overlapping reaches rather than an arm pendulum or an airborne walk cycle.
    // The chest arrives before the cloth; both feet trail the same current.
    const float Sail=FMath::Sin(.91f*Clock+.46f*FMath::Sin(.43f*Clock));
    const float WristLag=FMath::Sin(.91f*Clock-.42f+.46f*FMath::Sin(.43f*Clock-.18f));
    const float Speed=FMath::Clamp(float(GreyDrift.Size()),0.f,1.f);
    const float Watch=Measure*FMath::Sin(.94f*Clock+.55f);
    // Airborne counterweight: the hips and empty feet trail the ribcage through
    // contact. They are still settling when the far sleeve starts to come forward.
    const float SailBack=CatchWeight-.67f*Regather;
    const float Look=LookYaw;
    auto V=[&](double F,double S,double Z){return Forward*F+Right*S+Up*Z;};
    auto Turn=[&](int32 I,float Pitch,float Yaw,float Roll){
        Additive[I]=FQuat(Up,FMath::DegreesToRadians(Yaw))*FQuat(Right,FMath::DegreesToRadians(Pitch))*
                    FQuat(Forward,FMath::DegreesToRadians(Roll));
    };
    Turn(GreyPelvis,-5*Along-2*Swell,-15*GreyTurn-3.6f*Sail-8.f*SailBack+8.f*Bank,3.3f*Across+2.6f*Eddy);
    Turn(Spine,3+7*Along+9*Overrun-6*Gather+10*Release+6*Delivery+4*SailBack-6*GreyGuard,.10f*Look-9*Gather+13*Release+6*Delivery+8*SailBack+3*Watch+6*Sail,
         2.7f*Eddy-5*Across+3.2f*GreyTurn+6*Bank);
    Turn(Chest,2+2.f*Swell-6*GreyGuard,.20f*Look-12*Gather+14*Release+11*Delivery+8*CatchWeight-8*Regather-12*GreyGuard+19*Fan+4*Sail,
         -3.3f*GreyTurn+2.2f*Sail-3*Gather+3*Release);
    Turn(GreyNeckBase,-4-3*GreyReach,.32f*Look-2.7f*Sail+4*GreyGuard+9*Fan,1.1f*Eddy);
    Turn(GreyNeckTip,-2-2*Gather,.18f*Look+3*GreyGuard,1.2f*GreyTurn);
    Turn(Head,-3-4*GreyGuard,.12f*Look+2.f*Eddy-2*Sail,2.f-2.2f*Gather);

    for (int J=0; J<2; ++J)
    {
        const auto& B=Sides[J];
        const bool Lead=J==1;
        const float S=Lead?1.f:-1.f;
        const float Tide=FMath::Sin(.78f*Clock+(Lead?.7f:2.20f));
        // A long, unweighted leg and a slightly more folded one. No gait phase,
        // alternating knee lift, planted toe, or root height derived from the lower ankle.
        Targets[B.Thigh]=(V(Lead?.03:.24,S*.035+.024*Tide,-1)-Tail*.24-V(.17*CatchWeight,S*.03*Regather,0)-Right*(GreyTurn*.08)).GetSafeNormal();
        Targets[B.Calf]=(V(Lead?-.33:-.74,S*.035+.025*Eddy,-1)-Tail*.41-SlipVelocity*.23-V(.19*CatchWeight,-.08*SailBack,0)-Right*(GreyTurn*.13)).GetSafeNormal();
        Targets[B.Foot]=(V(Lead?.83:.74,S*.075,Lead?-.60:-.66)-Tail*.13).GetSafeNormal();
        Turn(Clavicle[J],Lead?-3*Gather-5*Release-2*WristLag:2*GreyGuard,
             Lead?-6*Gather+8*Release+3.5f*Sail:-2*Sail+3*GreyGuard,S*(2.7f*Tide+(Lead?4*Gather:0)));
        // Right sleeve feels into the current; the other stays behind the hip. Draw the
        // hand *around* the mantle, then open on a high outside arc and let it sink across the body.
        FVector Rest=Lead ? V(.30+.095*WristLag+.095*Speed,.17+.045*Tide,-.77+.081*WristLag)
                          : V(.095-.053*Tide,-.15-.034*Eddy,-.88+.027*Swell);
        Rest-=Flow*(Lead?.06:.13)+SlipVelocity*(Lead?.17:.23);
        Rest+=V((Lead?.17:.045)*GreyReach,.055*GreyTurn,.07*GreyReach);
        FVector Wrist=AshShadeMotion::WristArc(Rest,Lead?V(.47,-.48,-.17):V(.20,-.17,-.73),
            Lead?V(.87,.32,.16):V(-.11,-.30,-.86),Lead?V(.49,.32,-.43):Rest,
            Lead?V(.065,.14,.10):V(.025,-.02,0),Lead?V(.15,.16,.16):V(-.035,-.02,.01),Gather,Release,CarryPose);
        // Shoulder sweeps out of the draw while the fingers still hold the spell.
        // On exit the casting hand sinks outside the hem. Its partner circles in later,
        // so even the last half of a missed attack reads as a choice rather than a reset.
        Wrist+=Lead ? V(.22,.22,.11)*Delivery+V(-.12,.19,-.12)*CatchWeight+V(.06,.22,.26)*Regather
                    : V(-.07,-.06,.03)*Delivery+V(.21,.22,.30)*CatchWeight+V(.28,.07,.24)*Regather;
        Wrist+=Lead ? V(.13*Measure+.07*Watch,.05*Watch,.15*Measure+.045*Watch)
                    : V(.10*Measure-.03*Watch,-.06*Measure,.06*Measure);
        Wrist+=V(.010*Eddy,S*.013*Tide,.02*Swell)*Gather;
        if (Lead) Wrist=FMath::Lerp(Wrist,V(.74,.12,-.34),KnockPose);
        const FVector ShieldWrist=Lead ? V(.54,-.31,-.14) : V(.17,-.20,-.79);
        const FVector Veil=Lead ? V(.48+.065*WristLag,.27+.08*Tide,-.42+.075*WristLag)
                                : V(.07-.06*Tide,-.37-.038*Swell,-.65+.06*Tide);
        Wrist=FMath::Lerp(Wrist,FMath::Lerp(ShieldWrist,Veil,Fan)-Tail*(.13f*Fan),GreyGuard);
        const float A=FVector::Dist(RestCS[B.Arm].GetLocation(),RestCS[B.Elbow].GetLocation());
        const float BLen=FVector::Dist(RestCS[B.Elbow].GetLocation(),RestCS[B.Hand].GetLocation());
        AshShadeMotion::TwoLink(Wrist*(A+BLen),V(-.38,S*(Lead?.44:.37),-.92),A,BLen,.955f,Targets[B.Arm],Targets[B.Elbow]);
        const float Coil=Lead ? Gather : .13f*Gather, Open=Lead ? Release : .12f*Release;
        const float Shield=Lead ? GreyGuard : .15f*GreyGuard;
        // Steer the BACK of the hand. At rest the palm faces the seam; on the draw it faces
        // the robe; in the extension it turns down. Pronation belongs in the forearm, not the wrist.
        GreyDorsum[J]=FMath::Lerp(V(.25,.95*S,.08)*(1-Coil-Open)+V(.96,.22*S,.13)*Coil+
                                  V(.12,.25*S,.96)*Open,V(.98-.71*Fan,(.20+.63*Fan)*S,.16+.27*Fan),Shield).GetSafeNormal();
        Targets[B.Hand]=(Targets[B.Elbow]+V(.12,-.05*S,-.26)*(1-Open)+V(.04,.015*S,-.035)*Open).GetSafeNormal();
        if(Snap) GreyRoll[J]=0;
        // Each phalanx has its own weighted vertices on the actual Tripo hand. The ulnar
        // fingers close first and linger on release; the thumb opposes rather than making a fist.
        constexpr float Relax[5]={14,12,19,25,30}, Drawn[5]={30,33,43,50,53};
        for(int D=0;D<5;++D){
            auto &F=GreyDigits[J][D];
            const float Anticipate=Lead ? Ease(.14f-(D*.027f),.98f-(D*.045f),Gather) : Gather*.19f;
            const float Unfurl=Lead ? Ease(.01f+(.035f*D),.89f+.024f*D,Release) : Release*.13f;
            const float Palm=FMath::Lerp(FMath::Lerp(Relax[D]+(Lead?0.f:2.f),Drawn[D],Anticipate),
                                         (D==0 ? 15.f : 3.f+2.6f*D),Unfurl);
            for(int K=0;K<2;++K){
                const float Want=FMath::Lerp(Palm,(D==0 ? 24.f : 17.f+3.4f*D),Shield)*(K==0 ? 1.f : D==0 ? .74f : .81f);
                F.Flex[K]=FMath::Lerp(F.Flex[K],Want,Alpha((K==0?21.f:14.f)-.9f*D));
                Additive[F.Bone[K]]=FQuat(F.Hinge,FMath::DegreesToRadians(F.Flex[K]));
            }
        }

    }
    BodyShiftCS=V(.9f*Swell-3.7f*Gather+4.f*Delivery+8.f*Release+5.f*CatchWeight-2.f*Regather,2.1f*Eddy+3.2f*GreyTurn+6.f*SailBack+1.7f*Watch,0)/UniformScale;
    BodyShiftCS+=SlipVelocity*(5.5f/UniformScale);
    ComposePose(Alpha(14.f+24.f*Release),Alpha(8.f+14.f*Release));
    const float ReferenceGround=Sole-RestCS[Sides[0].Foot].GetTranslation().Z*UniformScale;
    // Suspend the reference root, not the soles. The small asymmetrical swell is time-driven
    // and does not accelerate into a bounce as the ghost travels faster.
    const float Lift=43.f+2.9f*Swell+1.45f*Eddy+4*Gather-2*Release-5*CatchWeight+3*Regather+5*GreyGuard+24*Fade;
    SetWorldTransform(FTransform(BodyRotation,At+Up*(ReferenceGround+Lift),FVector(UniformScale)));
    Cloth->SetScalarParameterValue(TEXT("Warning"),Draw+(G.Mode==M::Recover ? .32f*Release : 0.f));
    Cloth->SetScalarParameterValue(TEXT("Presence"),G.Opacity);
    GreyAshPresence = FMath::Clamp(G.Opacity, 0.f, 1.f);
    if (Snap)
        ++GreyAshPoseEpoch;
    const FVector Slip=BodyRotation.RotateVector(Right)*(.76f+.18f*GreyTurn)-GreyTail*1.55f;
    const FLinearColor FlowNow(Slip.X,Slip.Y,Clock,1.f);
    Cloth->SetVectorParameterValue(TEXT("LastHemFlow"),Snap ? FlowNow : LastHemFlow);
    Cloth->SetVectorParameterValue(TEXT("HemFlow"),FlowNow); LastHemFlow=FlowNow;
    MarkRefreshTransformDirty();
}

// Read the just-composed pose, not rendered socket transforms that can lag RefreshBoneTransforms.
bool UAshTripoShade::SampleGreyAshPose(FAshGreyAshPose &Out) const
{
    if (bDark || !IsVisible() || !bTracked || RestCS.IsEmpty() ||
        !Posed.IsValidIndex(Chest) || !Posed.IsValidIndex(Head) || !Posed.IsValidIndex(GreyPelvis))
        return false;

    const FTransform &Body = GetComponentTransform();
    const auto WorldBone = [&](int32 Bone) { return Body.TransformPosition(Posed[Bone].GetLocation()); };
    Out.Chest = WorldBone(Chest);
    Out.Pelvis = WorldBone(GreyPelvis);
    Out.Feet = (WorldBone(Sides[0].Foot) + WorldBone(Sides[1].Foot)) * .5;
    Out.Head = WorldBone(Head);
    Out.Forward = Body.TransformVectorNoScale(Forward);
    Out.Right = Body.TransformVectorNoScale(Right);
    Out.Presence = GreyAshPresence;
    Out.Scale = GreyAshScale;
    Out.Epoch = GreyAshPoseEpoch;
    return true;
}
