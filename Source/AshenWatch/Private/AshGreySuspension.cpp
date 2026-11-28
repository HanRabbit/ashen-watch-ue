#include "AshTripoShade.h"
#include "Materials/MaterialInstanceDynamic.h"

// Suspended from the sternum: attention reaches the cowl first, mass turns through the
// ribs, then the hems and empty feet come round. Nothing here changes the sim root or hit timing.
void UAshTripoShade::PerformGrey(const FAshGhostObservation& G,float Dt,const FVector& At,bool Snap)
{
    using M=EAshGhostMode;
    auto Alpha=[&](float Hz){ return Snap ? 1.f : 1.f-FMath::Exp(-Hz*Dt); };
    auto Ease=[](float A,float B,float T){return FMath::SmoothStep(A,B,T);};
    const FVector Up=FVector::UpVector;
    const float WantYaw=AshCharactersYawToWorld(G.YawRadians).Yaw;
    const float Gap=Snap ? 0.f : FMath::FindDeltaAngleDegrees(Heading,WantYaw);
    const float TurnStep=FMath::Clamp(Gap*Alpha(5.3f),-188.f*Dt,188.f*Dt);
    Heading=Snap ? WantYaw : FRotator::NormalizeAxis(Heading+TurnStep);
    const FRotator BodyRotation(0,Heading-Forward.Rotation().Yaw,0);
    FVector Velocity=(!Snap && Dt>SMALL_NUMBER) ? (At-Last)/Dt : FVector::ZeroVector;
    Velocity.Z=0;
    // World-space filters keep momentum when the mesh turns in place or suddenly stops.
    // In reverse flight the legs trail the direction of travel, not the aim direction.
    GreyDrift=FMath::Lerp(GreyDrift,(Velocity/165.f).GetClampedToMaxSize(1.35),Alpha(7.4f));
    GreyTail=FMath::Lerp(GreyTail,GreyDrift,Alpha(3.6f));
    GreyTurn=FMath::Lerp(GreyTurn,Dt>SMALL_NUMBER ? FMath::Clamp(TurnStep/(Dt*155.f),-1.f,1.f) : 0.f,Alpha(4.f));
    const FVector Flow=BodyRotation.UnrotateVector(GreyDrift), Tail=BodyRotation.UnrotateVector(GreyTail);
    const float Along=FVector::DotProduct(Forward,Flow), Across=FVector::DotProduct(Right,Flow);
    const float Draw=G.Mode==M::Windup ? Ease(0,1,G.ModeSeconds/FMath::Max(.05f,G.WarningSeconds)) : 0.f;
    const bool Releasing=G.Mode==M::Recover;
    // Carry the last gathered silhouette across the state boundary before extending;
    // don't fall through a frame of neutral between windup and release.
    const float ReleaseKey=Releasing ? Ease(0,.11f,G.ModeSeconds)*(1.f-Ease(.16f,.60f,G.ModeSeconds)) : 0.f;
    const float GatherKey=Releasing ? 1.f-Ease(0,.11f,G.ModeSeconds) : Draw;
    // A lantern can interrupt the warning on any simulation tick. Carry the arm's existing
    // contraction into the flinch; only the strike permit and cue must change immediately.
    GreyGatherPose=(Snap || Releasing) ? GatherKey : FMath::Max(GatherKey, GreyGatherPose*FMath::Exp(-6.0f*Dt));
    GreyReleasePose=(Snap || Releasing) ? ReleaseKey : GreyReleasePose*FMath::Exp(-8.f*Dt);
    const float Gather=GreyGatherPose, Release=FMath::Min(GreyReleasePose,1.f-Gather);
    const float GuardWant=(G.Mode==M::Recoil || G.Mode==M::Flee) ? 1.f : 0.f;
    GreyGuard=FMath::Lerp(GreyGuard,GuardWant,Alpha(GuardWant>GreyGuard ? 8.2f : 4.f));
    const float Listen=G.Mode==M::Alert || G.Mode==M::Investigate ? 1.f : 0.f;
    const float Knock=G.Mode==M::Bang ? FMath::Pow(FMath::Max(0.f,FMath::Sin(G.ModeSeconds*5.2f)),3.f) : 0.f;
    GreyReach=FMath::Lerp(GreyReach,Listen*.65f+(G.Mode==M::Chase?.46f:0.f),Alpha(3.3f));
    const float Fade=1.f-G.Opacity;
    const float Swell=FMath::Sin(.86f*Clock), Eddy=FMath::Sin(.61f*Clock+1.35f);
    const float Look=FMath::Clamp(Gap,-43.f,43.f);
    auto V=[&](double F,double S,double Z){return Forward*F+Right*S+Up*Z;};
    auto Turn=[&](int32 I,float Pitch,float Yaw,float Roll){
        Additive[I]=FQuat(Up,FMath::DegreesToRadians(Yaw))*FQuat(Right,FMath::DegreesToRadians(Pitch))*
                    FQuat(Forward,FMath::DegreesToRadians(Roll));
    };
    Turn(GreyPelvis, -3*Along, -13*GreyTurn, 2.2f*Across);
    Turn(Spine, 3+5*Along-5*Gather+6*Release-6*GreyGuard, .13f*Look-7*Gather+8*Release, .9f*Eddy-3*Across);
    Turn(Chest, 2+1.5f*Swell-5*GreyGuard, .22f*Look-8*Gather+10*Release-13*GreyGuard, 2*GreyGuard-2.5f*GreyTurn);
    Turn(GreyNeckBase,-4-3*GreyReach,.26f*Look+4*GreyGuard,1.1f*Eddy);
    Turn(GreyNeckTip,-2-2*Gather,.16f*Look+3*GreyGuard,1.2f*GreyTurn);
    Turn(Head,-3-4*GreyGuard,.10f*Look+2.f*Eddy,2.f-2.2f*Gather);

    for (int J=0; J<2; ++J)
    {
        const auto& B=Sides[J];
        const bool Lead=J==1;
        const float S=Lead?1.f:-1.f;
        const float Tide=FMath::Sin(.78f*Clock+(Lead?.7f:2.20f));
        // A long, unweighted leg and a slightly more folded one. No gait phase,
        // alternating knee lift, planted toe, or root height derived from the lower ankle.
        Targets[B.Thigh]=(V(Lead?.03:.24,S*.035+.024*Tide,-1)-Tail*.24-Right*(GreyTurn*.08)).GetSafeNormal();
        Targets[B.Calf]=(V(Lead?-.33:-.74,S*.035+.025*Eddy,-1)-Tail*.41-Right*(GreyTurn*.13)).GetSafeNormal();
        Targets[B.Foot]=(V(Lead?.83:.74,S*.075,Lead?-.60:-.66)-Tail*.13).GetSafeNormal();
        Turn(GreyClavicle[J],Lead?-3*Gather-4*Release:2*GreyGuard,Lead?-5*Gather+5*Release:3*GreyGuard,
             S*(1.2f*Tide+(Lead ? 4*Gather : 0)));
        // Leave real clearance in front of the mesh, including where the hood drapes over the sternum.
        // The leading wrist draws a shallow crescent, not a straight line through the chest.
        FVector Wrist=V(Lead?.19:.09,S*(.16+.018*Tide),Lead?-.85:-.90)-Flow*.075;
        Wrist+=V((Lead?.13:.045)*GreyReach,0,.07*GreyReach+.016*Tide);
        const FVector Fold=Lead ? V(.43,-.45,-.29) : V(.16,-.17,-.81);
        const FVector Strike=Lead ? V(.95,.11,-.13) : V(.06,-.23,-.88);
        Wrist=Wrist*(1-Gather-Release)+Fold*Gather+Strike*Release;
        if (Lead) Wrist+=V(.10,.10,-.045)*(4*Gather*Release);
        if (Lead) Wrist=FMath::Lerp(Wrist,V(.74,.12,-.34),Knock);
        Wrist=FMath::Lerp(Wrist, Lead ? V(.51,-.34,-.20) : V(.19,-.14,-.78),GreyGuard);
        const float A=FVector::Dist(RestCS[B.Arm].GetLocation(),RestCS[B.Elbow].GetLocation());
        const float BLen=FVector::Dist(RestCS[B.Elbow].GetLocation(),RestCS[B.Hand].GetLocation());
        const float Distance=FMath::Clamp(float(Wrist.Length())*(A+BLen),FMath::Abs(A-BLen)+.001f,.955f*(A+BLen));
        const FVector Line=Wrist.GetSafeNormal();
        // The elbow stays lower than the wrist through the draw, easing out rather than folding behind the shoulder.
        const FVector Hint=V(-.38,S*(Lead?.44:.37),-.92);
        const FVector Pole=(Hint-Line*FVector::DotProduct(Hint,Line)).GetSafeNormal();
        const float H=(A*A+Distance*Distance-BLen*BLen)/(2*Distance);
        const FVector Elbow=Line*H+Pole*FMath::Sqrt(FMath::Max(0.f,A*A-H*H));
        Targets[B.Arm]=Elbow.GetSafeNormal(); Targets[B.Elbow]=(Line*Distance-Elbow).GetSafeNormal();
        const float Coil=Lead ? Gather : .13f*Gather, Open=Lead ? Release : .12f*Release;
        const float Shield=Lead ? GreyGuard : .15f*GreyGuard;
        // Steer the BACK of the hand. At rest the palm faces the seam; on the draw it faces
        // the robe; in the extension it turns down. Pronation belongs in the forearm, not the wrist.
        GreyDorsum[J]=FMath::Lerp(V(.25,.95*S,.08)*(1-Coil-Open)+V(.96,.22*S,.13)*Coil+
                                  V(.12,.25*S,.96)*Open,V(.98,.20*S,.16),Shield).GetSafeNormal();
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
    ComposePose(Alpha(Releasing?33.f:14.f),Alpha(Releasing?22.f:8.f));
    const float ReferenceGround=Sole-RestCS[Sides[0].Foot].GetTranslation().Z*UniformScale;
    // Suspend the reference root, not the soles. The small asymmetrical swell is time-driven
    // and does not accelerate into a bounce as the ghost travels faster.
    const float Lift=43.f+2.9f*Swell+1.45f*Eddy+4*Gather-2*Release+5*GreyGuard+24*Fade;
    SetWorldTransform(FTransform(BodyRotation,At+Up*(ReferenceGround+Lift),FVector(UniformScale)));
    Cloth->SetScalarParameterValue(TEXT("Warning"),Draw+.32f*Release);
    Cloth->SetScalarParameterValue(TEXT("Presence"),G.Opacity);
    const FVector Slip=BodyRotation.RotateVector(Right)*(.76f+.18f*GreyTurn)-GreyTail*1.55f;
    const FLinearColor FlowNow(Slip.X,Slip.Y,Clock,1.f);
    Cloth->SetVectorParameterValue(TEXT("LastHemFlow"),Snap ? FlowNow : LastHemFlow);
    Cloth->SetVectorParameterValue(TEXT("HemFlow"),FlowNow); LastHemFlow=FlowNow;
    MarkRefreshTransformDirty();
}
