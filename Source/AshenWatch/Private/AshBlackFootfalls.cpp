#include "AshTripoShade.h"
#include "AshShadeChoreography.h"
#include "Materials/MaterialInstanceDynamic.h"

void UAshTripoShade::PerformBlack(const FAshGhostObservation& G,float Dt,const FVector& At,bool Snap)
{
    using M=EAshGhostMode;
    const auto Alpha=[&](float Rate){return Snap ? 1.f : 1.f-FMath::Exp(-Rate*Dt);};
    const FVector Up=FVector::UpVector;
    const FRotator R(0,Heading-Forward.Rotation().Yaw,0);
    const auto V=[&](float F,float S,float Z){ return Forward*F+Right*S+Up*Z; };
    const auto Turn=[&](int I,float Pitch,float Yaw,float Roll){if (I>=0) Additive[I]=
        FQuat(Up,FMath::DegreesToRadians(Yaw))*FQuat(Right,FMath::DegreesToRadians(Pitch))*FQuat(Forward,FMath::DegreesToRadians(Roll));};
    const bool Walking=G.Mode==M::Patrol || G.Mode==M::Investigate || G.Mode==M::Chase || G.Mode==M::Flee || G.Mode==M::Recoil || G.Mode==M::Recover;
    FVector Speed=!Snap && Dt>SMALL_NUMBER ? (At-Last)/Dt : FVector::ZeroVector;
    Speed.Z=0;
    DarkDrift=FMath::Lerp(DarkDrift,Speed.GetClampedToMaxSize(330.),Alpha(12));
    const float Pace=Walking ? FMath::Clamp(float(DarkDrift.Size())/130.f,0.f,1.f) : 0.f;
    Loco=FMath::Lerp(Loco,Pace,Alpha(6));
    DarkPivot=FMath::Lerp(DarkPivot,FMath::Clamp(YawRate/230.f,-1.f,1.f),Alpha(9));
    DarkChase=FMath::Lerp(DarkChase,G.Mode==M::Chase?1.f:0.f,Alpha(6));
    DarkListen=FMath::Lerp(DarkListen,(G.Mode==M::Alert || G.Mode==M::Investigate)?1.f:0.f,Alpha(6));
    const bool Repelled=G.Mode==M::Recoil || G.Mode==M::Flee;
    DarkFlinch=FMath::Lerp(DarkFlinch,Repelled?1.f:0.f,Alpha(Repelled?12:6));
    // The back foot takes the load while the eyes remain on the lamp. Once clear of
    // the flash, release the near forearm and let the opposite cuff balance each step.
    const float ClearGoal = Repelled ? FMath::SmoothStep(.18f,1.36f,RepelTime) : 0.f;
    RepelOpen=FMath::Lerp(RepelOpen,ClearGoal,Alpha(7.f));
    const float Clear=RepelOpen;
    const float Reverse=FMath::Clamp(-float(FVector::DotProduct(R.UnrotateVector(DarkDrift),Forward))/96.f,0.f,1.f);
    DarkBrace=FMath::Lerp(DarkBrace,Repelled?FMath::Exp(-RepelTime*4.8f):0.f,Alpha(14));
    KnockPose=FMath::Lerp(KnockPose,G.Mode==M::Bang?FMath::Pow(FMath::Max(0.f,FMath::Sin(G.ModeSeconds*9)),3.f):0.f,Alpha(18));
    const float W=DrawPose,H=StrikePose,C=CarryPose,F=DarkFlinch;
    const float Breath=FMath::Sin(Clock*1.81f)+.22f*FMath::Sin(Clock*3.62f+.7f);
    // Quietly mark the opponent while waiting for the shared permit; never sub in
    // another strike. Lead foot sets into the draw, back foot follows the weight.
    const float Watch=Measure*FMath::Sin(1.67f*Clock+.31f*FMath::Sin(.82f*Clock));
    FVector Neutral[2]; float Thigh[2],Shin[2];
    for (int J=0;J<2;++J)
    {
        const auto& B=Sides[J];
        const FVector Hip=RestCS[B.Thigh].GetLocation(),Knee=RestCS[B.Calf].GetLocation(),Ankle=RestCS[B.Foot].GetLocation();
        Thigh[J]=FVector::Dist(Hip,Knee); Shin[J]=FVector::Dist(Knee,Ankle);
        const float S=J?1.f:-1.f;
        const float Placement=J==0?23.f*SetFoot+7.f*CatchWeight:16.f*CatchWeight-5.f*SetFoot;
        Neutral[J]=At+R.RotateVector(Hip*UniformScale+V(-S*5+Placement,S*(2.5f+4.f*SetFoot)+3.f*Watch,0));
        Neutral[J].Z=At.Z+Sole;
    }
    if (Snap)
    {
        SwingFoot=INDEX_NONE; LastSwing=1; SwingT=DarkLoad=0.f;
        for(int J=0;J<2;++J){ FootPlant[J]=Neutral[J]; SoleYaw[J]=Heading; }
    }
    // If the floor elevation changes (stairs), preserve the contact in XY, not in mid-air.
    for (FVector& P:FootPlant) P.Z=At.Z+Sole;
    if (SwingFoot==INDEX_NONE)
    {
        // A sole is a contact patch, not just an ankle point. Request a short pivot
        // step when the body outruns a planted toe, even with zero translation.
        const auto Error=[&](int J){return FMath::Max(float(FVector::Dist2D(Neutral[J],FootPlant[J])),
            .41f*FMath::Abs(FMath::FindDeltaAngleDegrees(SoleYaw[J],Heading)));};
        const float E0=Error(0),E1=Error(1);
        const float Limit=Walking?9.f+5.f*Loco:15.f;
        if (FMath::Max(E0,E1)>Limit)
        {
            const int Next=1-LastSwing;
            SwingFoot=(Next?E1:E0)>.65f*Limit ? Next : (E1>E0?1:0);
            SwingT=0; SwingDuration=FMath::Clamp(.36f-float(DarkDrift.Size())*.00085f,.17f,.36f);
            SwingYawFrom=SoleYaw[SwingFoot]; SwingYawTo=Heading;
            SwingFrom=FootPlant[SwingFoot]; SwingTo=Neutral[SwingFoot]+(DarkDrift*SwingDuration*.98f).GetClampedToMaxSize(38.);
        }
    }
    float SwingHeight=0;
    if (SwingFoot!=INDEX_NONE)
    {
        SwingT=FMath::Min(1.f,SwingT+Dt/SwingDuration);
        const FVector Next=Neutral[SwingFoot]+(DarkDrift*SwingDuration*(.98f-SwingT)).GetClampedToMaxSize(38.);
        SwingTo=FMath::Lerp(SwingTo,Next,Alpha(13)*(1.f-FMath::SmoothStep(.40f,.84f,SwingT)));
        const float U=FMath::SmoothStep(0.f,1.f,SwingT);
        SwingYawTo+=FMath::FindDeltaAngleDegrees(SwingYawTo,Heading)*Alpha(15)*(1.f-FMath::SmoothStep(.53f,.88f,SwingT));
        SoleYaw[SwingFoot]=SwingYawFrom+FMath::FindDeltaAngleDegrees(SwingYawFrom,SwingYawTo)*U;
        FootPlant[SwingFoot]=FMath::Lerp(SwingFrom,SwingTo,U);
        SwingHeight=FMath::Square(FMath::Sin(PI*SwingT))*FMath::Clamp(float(FVector::Dist2D(SwingFrom,SwingTo))*.19f,3.f,11.f);
        if (SwingT>=1.f){LastSwing=SwingFoot; SwingFoot=INDEX_NONE;}
    }
    DarkLoad=FMath::Lerp(DarkLoad,SwingFoot==INDEX_NONE?0.f:(SwingFoot==0?1.f:-1.f)*FMath::Sin(PI*SwingT),Alpha(14));
    const float Swing=FMath::Clamp(float(FVector::DotProduct(R.UnrotateVector(FootPlant[1]-FootPlant[0]),Forward))/48.f,-1.f,1.f);
    // Ground contact drives the counter-swing. The ribcage reacts to a new support
    // before the sleeve reverses; neither is an independent clock that keeps marching at rest.
    RibsSwing=FMath::Lerp(RibsSwing,Swing,Alpha(11.f));
    CuffSwing=FMath::Lerp(CuffSwing,RibsSwing,Alpha(7.f));
    const float WeightTransfer=RibsSwing-CuffSwing;
    const float Height=(Thigh[0]+Shin[0])*.906f*UniformScale;
    FVector Root=At+R.RotateVector(V(-5.f*W+7.f*Delivery+10.f*H+7.f*CatchWeight-2.f*Regather,3.2f*DarkLoad+5.f*W-6.f*H-4.f*CatchWeight+2.5f*Regather+1.5f*Watch,0));
    Root.Z+=Sole+Height-RestCS[Sides[0].Thigh].GetLocation().Z*UniformScale +.60f*Breath
            +1.6f*FMath::Abs(DarkLoad)-3.4f*W-3.f*F-2.f*H-4.f*CatchWeight+1.1f*Regather+(1.f-G.Opacity)*24.f;
    Turn(Spine,8+4*DarkChase+4*W+5*Delivery+7*H+4*CatchWeight-4*Regather-8*F+.95f*Breath,-8*W+7*Delivery+11*H+9*CatchWeight-6*Regather+3*Watch+.13f*LookYaw+4.f*RibsSwing,-2.6f*DarkLoad-4*W+3*H);
    Turn(Chest,5+3*W+3*H+3*CatchWeight-4*Regather-7*DarkBrace, -14*W+9*Delivery+17*H+7*C-10*Regather+4*Watch+.30f*LookYaw+8*RibsSwing-4*DarkPivot, -2-3.2f*W+3*F);
    Turn(Neck,-4-3*DarkListen-2*W,.32f*LookYaw+5*W-7*H-5*RibsSwing,1.5f*DarkLoad);
    Turn(Head,-4-5*F+3*Clear,.18f*LookYaw-12.f*DarkBrace+8.f*Clear+2*FMath::Sin(.72f*Clock),-1.2f*Breath);
    for (int J=0;J<2;++J)
    {
        const FSide& B=Sides[J]; const float S=J?1.f:-1.f; const bool Lead=J==0;
        FVector Foot=FootPlant[J]; Foot.Z=At.Z+Sole+(SwingFoot==J?SwingHeight:0.f)+(1.f-G.Opacity)*24.f;
        const FVector Aim=R.UnrotateVector(Foot-Root)/UniformScale-RestCS[B.Thigh].GetLocation();
        AshShadeMotion::TwoLink(Aim,V(1,S*.14f,0),Thigh[J],Shin[J],.994f,Targets[B.Thigh],Targets[B.Calf]);
        const FVector Toe=RestCS[B.Toe].GetLocation()-RestCS[B.Foot].GetLocation();
        const FQuat FootRoll(Right,FMath::DegreesToRadians(SwingFoot==J?(15.f-25.f*Reverse)*FMath::Sin(2.f*PI*SwingT):0.f));
        const FQuat PlantedYaw(Up,FMath::DegreesToRadians(FMath::FindDeltaAngleDegrees(Heading,SoleYaw[J])));
        Targets[B.Foot]=(PlantedYaw*FootRoll).RotateVector(Toe).GetSafeNormal();
        Turn(Clavicle[J],S*(2.5f*DarkLoad-3.5f*WeightTransfer)-(Lead?4.f*Delivery:2.f*CatchWeight),
             -S*5.5f*RibsSwing+(Lead?(-6.f*W+8.f*H):3.f*Regather), S*(1.8f*Breath+2.5f*DarkLoad));
        const FVector Rest=V((Lead?.24f:.14f)-S*.24f*CuffSwing+.08f*DarkListen,
            S*(.13f+.025f*DarkLoad)-.055f*DarkPivot,-.87f+.017f*Breath+.09f*FMath::Max(0.f,-S*CuffSwing));
        FVector Wrist=AshShadeMotion::WristArc(Rest,Lead?V(-.23,-.52,-.27):V(.29,-.10,-.58),
            Lead?V(.85,.23,-.38):V(-.16,.23,-.82), Lead?V(.47,.09,-.66):Rest,
            Lead?V(-.09,-.12,.10):V(.02,.02,0), Lead?V(.19,-.27,.18):V(-.04,.04,.03),W,H,C);
        // The left hand describes a low returning hook, not the reverse of its
        // outgoing line. The right hand catches under the chin *after* the left passes.
        Wrist+=Lead ? V(.32,.10,.18)*Delivery+V(-.04,.23,-.15)*CatchWeight+V(.20,-.04,.22)*Regather
                    : V(-.09,.13,.06)*Delivery+V(.28,-.21,.32)*CatchWeight+V(.11,-.07,.15)*Regather;
        Wrist+=Lead ? V(.15*Measure+.051*Watch,-.06*Measure,.12*Measure+.032*Watch)
                    : V(.09*Measure-.034*Watch,-.035*Watch,.07*Measure);
        const FVector Guard=Lead ? V(.52+.08*DarkBrace,.07,-.13+.12*DarkBrace) : V(.32,.12,-.66);
        const FVector Withdraw=Lead ? V(.40-.12*CuffSwing,-.25+.12*DarkPivot,-.49+.075*DarkLoad)
                                   : V(.24+.17*CuffSwing,.30-.07*DarkPivot,-.58-.12*DarkLoad);
        Wrist=FMath::Lerp(Wrist,FMath::Lerp(Guard,Withdraw,Clear),F*(1.f-.22f*Clear));
        if (Lead) Wrist=FMath::Lerp(Wrist,V(.83,-.06,-.28),KnockPose);
        const float A=FVector::Dist(RestCS[B.Arm].GetLocation(),RestCS[B.Elbow].GetLocation());
        const float L=FVector::Dist(RestCS[B.Elbow].GetLocation(),RestCS[B.Hand].GetLocation());
        AshShadeMotion::TwoLink(Wrist*(A+L),V(-.62,S*.45,-.73),A,L,.96f,Targets[B.Arm],Targets[B.Elbow]);
        Turn(B.Hand,(Lead?-11*W+6*H:2*W)-8*F,S*(Lead?7*W-4*H:2*W),S*(4+5*W));
    }
    BodyShiftCS=R.UnrotateVector(FVector(Root.X-At.X,Root.Y-At.Y,0))/UniformScale;
    ComposePose(Alpha(16+24*H),Alpha(13+17*H));
    SetWorldTransform(FTransform(R,FVector(At.X,At.Y,Root.Z),FVector(UniformScale)));
    Cloth->SetScalarParameterValue(TEXT("Warning"),G.Mode==M::Windup?W:G.Mode==M::Recover?.32f*H:0.f);
    Cloth->SetScalarParameterValue(TEXT("Presence"),G.Opacity);
    MarkRefreshTransformDirty();
}
