#include "AshTripoShade.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

bool UAshTripoShade::Bind(bool Dark, float HeightCm)
{
    bDark = Dark;
    auto *Skin = LoadObject<USkeletalMesh>(
        nullptr, Dark ? TEXT("/Game/ThreePlayable/Characters/TripoAshWraith/tripo-ash-wraith.tripo-ash-wraith") :
                        TEXT("/Game/ThreePlayable/TwoShades/GreyHands/SK_TripoGreyHands.SK_TripoGreyHands"));
    // New finish is Grey-only. Keep Suspension as the fallback for uncooked/older content.
    auto *Weave = Dark ? nullptr : LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/ThreePlayable/TwoShades/M_TripoGreyGraphite.M_TripoGreyGraphite"), nullptr, LOAD_NoWarn);
    const bool bGraphite = Weave != nullptr;
    if (!Weave)
        Weave = LoadObject<UMaterialInterface>(nullptr,
            Dark ? TEXT("/Game/ThreePlayable/TwoShades/M_TripoVigil.M_TripoVigil") :
                   TEXT("/Game/ThreePlayable/TwoShades/M_TripoSuspension.M_TripoSuspension"));
    if (!Skin || !Weave)
    {
        UE_LOG(LogTemp, Error, TEXT("Missing Tripo shade skin or cloth"));
        return false;
    }
    SetSkinnedAssetAndUpdate(Skin);
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetGenerateOverlapEvents(false);
    SetCanEverAffectNavigation(false);
    SetReceivesDecals(false);
    SetCastShadow(true);
    Cloth = UMaterialInstanceDynamic::Create(Weave, this);
    if (!bGraphite)
        Cloth->SetScalarParameterValue(TEXT("Soot"), Dark ? 1.f : 0.f);
    SetMaterial(0, Cloth);
    const auto &Sk = Skin->GetRefSkeleton();
    const auto &Ref = Sk.GetRefBonePose();
    const int32 N = Ref.Num();
    RestCS.SetNum(N);
    Posed.SetNum(N);
    AimChild.Init(INDEX_NONE, N);
    Targets.Init(FVector::ZeroVector, N);
    Additive.Init(FQuat::Identity, N);
    SolvedCS.SetNum(N);
    bTracked = false;
    for (int32 I = 0; I < N; ++I)
    {
        int32 P = Sk.GetParentIndex(I);
        RestCS[I] = P < 0 ? Ref[I] : Ref[I] * RestCS[P];
    }
    auto Bone = [&](const TCHAR *Name) { return Sk.FindBoneIndex(Name); };
    Clavicle[0]=Bone(TEXT("L_Clavicle")); Clavicle[1]=Bone(TEXT("R_Clavicle"));
    Spine = Bone(TEXT("Spine01"));
    Chest = Bone(TEXT("Spine02"));
    Neck = Bone(TEXT("Neck"));
    Head = Bone(TEXT("Head"));
    for (int J = 0; J < 2; ++J)
    {
        auto B = [&](const TCHAR *Name) {
            return Sk.FindBoneIndex(FName(*FString::Printf(TEXT("%s_%s"), J ? TEXT("R") : TEXT("L"), Name)));
        };
        auto &V = Sides[J];
        V = {B(TEXT("Upperarm")), B(TEXT("Forearm")), B(TEXT("Hand")),   B(TEXT("Thigh")),
             B(TEXT("Calf")),     B(TEXT("Foot")),    B(TEXT("ToeBase"))};
        if (FMath::Min(FMath::Min3(V.Arm, V.Elbow, V.Hand),
                       FMath::Min(FMath::Min3(V.Thigh, V.Calf, V.Foot), V.Toe)) < 0)
        {
            UE_LOG(LogTemp, Error, TEXT("Tripo limb names changed"));
            RestCS.Reset();
            return false;
        }
        AimChild[V.Arm] = V.Elbow;
        AimChild[V.Elbow] = V.Hand;
        AimChild[V.Thigh] = V.Calf;
        AimChild[V.Calf] = V.Foot;
        AimChild[V.Foot] = V.Toe;
    }
    if (!Dark)
    {
        for(int J=0;J<2;++J) for(int K=0;K<2;++K){
            GreySleeve[J][K]=Sk.FindBoneIndex(FName(*FString::Printf(TEXT("%s_ForearmTwist0%d"), J?TEXT("R"):TEXT("L"),K+1)));
            if(GreySleeve[J][K]==INDEX_NONE){ UE_LOG(LogTemp,Error,TEXT("Missing Tripo forearm sleeve"));RestCS.Reset();return false; }
        }
        GreyPelvis = Bone(TEXT("Pelvis"));
        GreyNeckBase = Bone(TEXT("NeckTwist01")); GreyNeckTip = Bone(TEXT("NeckTwist02"));
        if (FMath::Min3(GreyPelvis,GreyNeckBase,GreyNeckTip)<0 || FMath::Min(Clavicle[0],Clavicle[1])<0)
        {
            UE_LOG(LogTemp,Error,TEXT("Missing Tripo suspension chain")); RestCS.Reset(); return false;
        }
    }
    Right = (RestCS[Sides[1].Arm].GetLocation() - RestCS[Sides[0].Arm].GetLocation()).GetSafeNormal2D();
    Forward = FVector::CrossProduct(Right, FVector::UpVector);
    if (FVector::DotProduct(Forward, RestCS[Sides[0].Toe].GetLocation() - RestCS[Sides[0].Foot].GetLocation()) <
        0)
        Forward *= -1;
    if (!Dark)
    {
        const TCHAR* Digits[]={TEXT("Thumb"),TEXT("Index"),TEXT("Middle"),TEXT("Ring"),TEXT("Little")};
        for(int J=0;J<2;++J) for(int D=0;D<5;++D){
            auto &F=GreyDigits[J][D];
            for(int K=0;K<2;++K){
                F.Bone[K]=Sk.FindBoneIndex(FName(*FString::Printf(TEXT("%s_%s0%d"),J?TEXT("R"):TEXT("L"),Digits[D],K+1)));
                if(F.Bone[K]==INDEX_NONE){UE_LOG(LogTemp,Error,TEXT("Incomplete grey hand bind"));RestCS.Reset();return false;}
            }
            const FVector Ray=(RestCS[F.Bone[1]].GetLocation()-RestCS[F.Bone[0]].GetLocation()).GetSafeNormal();
            F.Hinge=FVector::CrossProduct(Ray,-FVector::UpVector-(D==0 ? Forward*.53 : FVector::ZeroVector)).GetSafeNormal();
        }
    }
    UniformScale = HeightCm / FMath::Max(1., 2 * Skin->GetImportedBounds().BoxExtent.Z);
    Sole = (RestCS[Sides[0].Foot].GetLocation().Z - Skin->GetImportedBounds().GetBox().Min.Z) * UniformScale;
    if (!Dark) {
        UE_LOG(LogTemp, Display, TEXT("ASH_GREY_CLOTH %s"), *Weave->GetName());
        GreyAshScale = HeightCm / 215.f;
        Cloth->SetScalarParameterValue(TEXT("RestFloor"), Skin->GetImportedBounds().GetBox().Min.Z);
        Cloth->SetScalarParameterValue(TEXT("InvHeight"), 1.f/FMath::Max(1.,2.*Skin->GetImportedBounds().BoxExtent.Z));
    }
    SetBoundsScale(1.6f);
    SetVisibility(false);
    UE_LOG(LogTemp, Display, TEXT("ASH_TRIPO_SHADE %s %s bones=%d upper=%d chest=%d head=%d forward=%s"),
           Dark ? TEXT("black") : TEXT("grey"), *Skin->GetName(), N, Sides[0].Arm, Chest, Head,
           *Forward.ToCompactString());
    return true;
}

bool UAshTripoShade::HandAnchors(FVector &L, FVector &R) const
{
    if (!bTracked || RestCS.IsEmpty())
        return false;
    L = GetComponentTransform().TransformPosition(Posed[Sides[0].Hand].GetLocation());
    R = GetComponentTransform().TransformPosition(Posed[Sides[1].Hand].GetLocation());
    return true;
}

bool UAshTripoShade::ChestAnchor(FVector& World) const
{
    if (!bTracked || !Posed.IsValidIndex(Chest)) return false;
    World=GetComponentTransform().TransformPosition(Posed[Chest].GetLocation());
    return true;
}

void UAshTripoShade::UpdateTurn(float WantYaw, float Dt, bool Snap)
{
    if (Snap)
    {
        Heading = WantYaw;
        YawRate = LookYaw = 0.f;
        return;
    }
    const float Gap = FMath::FindDeltaAngleDegrees(Heading, WantYaw);
    const float MaxRate = bDark ? 300.f : 215.f;
    const float Rate = bDark ? 22.f : 17.f;
    const float Goal = FMath::Clamp(Gap * (bDark ? 8.f : 6.4f), -MaxRate, MaxRate);
    const float Blend = 1.f - FMath::Exp(-Rate * Dt);
    // Integrate the eased angular speed; no instantaneous stop or reversal when aim changes.
    Heading = FRotator::NormalizeAxis(Heading + Goal * Dt + (YawRate - Goal) * (Blend / Rate));
    YawRate = FMath::Lerp(YawRate, Goal, Blend);
    const float LookGoal = FMath::Clamp(FMath::FindDeltaAngleDegrees(Heading, WantYaw), -43.f, 43.f);
    LookYaw = FMath::Lerp(LookYaw, LookGoal, 1.f - FMath::Exp(-19.f * Dt));
}

void UAshTripoShade::UpdateAttackPose(const FAshGhostObservation& G, float Dt, bool Snap)
{
    using M = EAshGhostMode;
    const bool bRecovering = G.Mode == M::Recover;
    const bool Windup=G.Mode==M::Windup;
    const float U=Windup?FMath::Clamp(G.ModeSeconds/FMath::Max(.05f,G.WarningSeconds),0.f,1.f):0.f;
    const float R=bRecovering?FMath::Clamp(G.ModeSeconds/FMath::Max(.05f,G.RecoverySeconds),0.f,1.f):0.f;
    const auto Smooth=[](float A,float B,float T){return FMath::SmoothStep(A,B,T);};
    const auto Follow=[&](float& Value,float Target,float Rate){
        Value=Snap?Target:FMath::Lerp(Value,Target,1.f-FMath::Exp(-Dt*Rate));
    };
    // Never send a hit pose during a warning. This is the shoulder winding *through*
    // the commitment: its weight peaks before the wrist is allowed to release.
    Follow(Delivery,Windup?Smooth(.59f,1.f,U):0.f,bRecovering?17.f:12.f);
    Follow(SetFoot,Windup?Smooth(.23f,.89f,U):bRecovering?1.f-Smooth(.22f,.80f,R):0.f,10.f);
    Follow(CatchWeight,bRecovering?Smooth(.035f,.24f,R)*(1.f-Smooth(.38f,.89f,R)):0.f,13.f);
    Follow(Regather,bRecovering?Smooth(.24f,.65f,R)*(1.f-Smooth(.71f,1.f,R)):0.f,11.f);
    const bool Waiting=G.Mode==M::Chase && G.bWaitingForAttack;
    Follow(Measure,Waiting?1.f:bRecovering?Smooth(.70f,1.f,R):0.f,Waiting?5.f:8.f);
    if (bRecovering && (!bWasRecovering || Snap))
        RecoverDraw = Snap ? 0.f : DrawPose;
    bWasRecovering = bRecovering;
    if (bRecovering)
    {
        // Transfer the actual draw into extension, including a Recover observed mid-beat.
        // The first recovery sample inherits exactly the observed draw. After that the
        // hand passes the contact point instead of being clamped there for a hold.
        const float Extend = FMath::SmoothStep(0.f, bDark ? .10f : .12f, G.ModeSeconds);
        DrawPose = RecoverDraw * (1.f - Extend);
        CarryPose = Smooth(.07f,.26f,G.ModeSeconds) * (1.f-Smooth(.29f,.74f,R));
        StrikePose = Extend * (1.f - Smooth(bDark?.075f:.09f,bDark?.42f:.53f,G.ModeSeconds));
    }
    else
    {
        CarryPose = Snap ? 0.f : CarryPose * FMath::Exp(-9.f*Dt);
        const float Draw = G.Mode == M::Windup
            ? FMath::SmoothStep(0.f, 1.f, G.ModeSeconds / FMath::Max(.05f, G.WarningSeconds)) : 0.f;
        DrawPose = Snap ? Draw : FMath::Max(Draw, DrawPose * FMath::Exp(-6.f * Dt));
        StrikePose = Snap ? 0.f : StrikePose * FMath::Exp(-10.f * Dt);
        StrikePose = FMath::Min(StrikePose, 1.f - DrawPose);
    }
}

void UAshTripoShade::Perform(const FAshGhostObservation *G, float Dt)
{
    using M = EAshGhostMode;
    const bool Visible = G && G->bVisible && G->Opacity > .01f && G->Mode != M::Gone && !RestCS.IsEmpty();
    if (IsVisible() != Visible)
        SetVisibility(Visible);
    if (!Visible)
    {
        bTracked = false;
        Loco = 0;
        RepelTime = 0;
        return;
    }
    Dt = FMath::Clamp(Dt, 0.f, .12f);
    Clock += Dt;
    const FVector At = AshCharactersSimToWorld(G->LocationMeters);
    const float Step = bTracked ? FVector::Dist2D(Last, At) : 0;
    const bool Snap = !bTracked || Step > 150.f || FMath::Abs(Last.Z - At.Z) > 120.f;
    UpdateTurn(AshCharactersYawToWorld(G->YawRadians).Yaw, Dt, Snap);
    UpdateAttackPose(*G, Dt, Snap);
    // Simulation deliberately pins ModeSeconds to zero while the lantern is held.
    // Keep a presentation clock across Recoil -> Flee, but never restart a jolt on exit.
    const bool bLit = G->Mode == EAshGhostMode::Recoil || G->Mode == EAshGhostMode::Flee;
    RepelTime = bLit ? (Snap ? 0.f : RepelTime + Dt) : 0.f;
    if (bDark) PerformBlack(*G, Dt, At, Snap);
    else PerformGrey(*G, Dt, At, Snap);
    Last=At;
    bTracked=true;
}

void UAshTripoShade::ComposePose(float MainAlpha, float DistalAlpha)
{
    const auto &Sk = GetSkinnedAsset()->GetRefSkeleton();
    const auto &Ref = Sk.GetRefBonePose();
    if (BoneSpaceTransforms.Num() != Ref.Num())
        return;
    for (int32 I = 0; I < Ref.Num(); ++I)
    {
        const int P = Sk.GetParentIndex(I), C = AimChild[I];
        // Aimed children must see the intended parent, not undo the parent's partial blend.
        const FQuat Parent = P < 0 ? FQuat::Identity : SolvedCS[P];
        const FQuat RestParent = P < 0 ? FQuat::Identity : RestCS[P].GetRotation();
        FQuat Desired = Ref[I].GetRotation();
        if (C >= 0)
        {
            const FVector RestDir = (RestCS[C].GetLocation() - RestCS[I].GetLocation()).GetSafeNormal();
            const FVector Now = (Parent * RestParent.Inverse()).RotateVector(RestDir);
            Desired = Parent.Inverse() * FQuat::FindBetweenNormals(Now, Targets[I]) * Parent * Desired;
            if (!bDark && (I==Sides[0].Elbow || I==Sides[1].Elbow))
            {
                const int J=(I==Sides[1].Elbow);
                const FQuat Aim=Parent*Desired*RestCS[I].GetRotation().Inverse();
                const FVector Axis=Targets[I];
                const FVector From=FVector::VectorPlaneProject(Aim.RotateVector(FVector::UpVector),Axis).GetSafeNormal();
                const FVector To=FVector::VectorPlaneProject(GreyDorsum[J],Axis).GetSafeNormal();
                if(!From.IsNearlyZero() && !To.IsNearlyZero()){
                    const float Angle=FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(Axis,FVector::CrossProduct(From,To)),FVector::DotProduct(From,To)));
                    const float Continuous=GreyRoll[J]+FMath::FindDeltaAngleDegrees(GreyRoll[J],Angle);
                    GreyRoll[J]=FMath::Lerp(GreyRoll[J],FMath::Clamp(Continuous,-78.f,78.f),MainAlpha);
                }
                Desired=Parent.Inverse()*FQuat(Axis,FMath::DegreesToRadians(GreyRoll[J]))*Parent*Desired;
            }
        }
        else if (!bDark && (I==Sides[0].Hand || I==Sides[1].Hand))
        {
            const int J=I==Sides[1].Hand;
            const FVector RestAxis=(RestCS[I].GetLocation()-RestCS[Sides[J].Elbow].GetLocation()).GetSafeNormal();
            const FVector Current=(Parent*RestParent.Inverse()).RotateVector(RestAxis);
            const float Angle=FMath::Acos(FMath::Clamp(FVector::DotProduct(Current,Targets[I]),-1.,1.));
            const FQuat Swing=FQuat::Slerp(FQuat::Identity,FQuat::FindBetweenNormals(Current,Targets[I]),
                                           FMath::Min(1.f,FMath::DegreesToRadians(17.f)/FMath::Max(.001f,Angle)));
            Desired=Parent.Inverse()*Swing*Parent*Desired;
        }
        else if (!bDark && (I==GreySleeve[0][0] || I==GreySleeve[0][1] || I==GreySleeve[1][0] || I==GreySleeve[1][1]))
        {
            const int J=(I==GreySleeve[1][0] || I==GreySleeve[1][1]);
            const FVector Axis=(RestCS[Sides[J].Hand].GetLocation()-RestCS[Sides[J].Elbow].GetLocation()).GetSafeNormal();
            // Proximal skin carries 25%, distal 75%, hand 100% of the forearm roll. The
            // two helper bones form a separate branch, so the distal correction is incremental.
            const float Share=I==GreySleeve[J][0] ? -.75f : .50f;
            Desired=RestParent.Inverse()*FQuat(Axis,FMath::DegreesToRadians(Share*GreyRoll[J]))*RestParent*Desired;
        }
        else if (!Additive[I].IsIdentity())
            Desired = RestParent.Inverse() * Additive[I] * RestParent * Desired;
        Desired.Normalize();
        SolvedCS[I] = Parent * Desired;
        const bool Distal = I==Sides[0].Hand || I==Sides[1].Hand || I==Sides[0].Foot || I==Sides[1].Foot;
        // The ground planner already eases lift and touchdown in world space. A second
        // low-pass here would drag the planted sole along behind the character.
        const bool PlantedChain = bDark && (I==Sides[0].Thigh || I==Sides[1].Thigh || I==Sides[0].Calf ||
                                            I==Sides[1].Calf || I==Sides[0].Foot || I==Sides[1].Foot);
        const float Response = PlantedChain ? 1.f : Distal ? DistalAlpha : MainAlpha;
        FTransform T = Ref[I];
        if (P<0) T.AddToTranslation(BodyShiftCS);
        T.SetRotation(FQuat::Slerp(BoneSpaceTransforms[I].GetRotation(), Desired, Response)
                          .GetNormalized());
        BoneSpaceTransforms[I] = T;
        Posed[I] = P < 0 ? T : T * Posed[P];
    }
}
