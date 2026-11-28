#include "AshTripoShade.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

bool UAshTripoShade::Bind(bool Dark, float HeightCm)
{
    bDark = Dark;
    auto *Skin = LoadObject<USkeletalMesh>(
        nullptr, Dark ? TEXT("/Game/ThreePlayable/Characters/TripoAshWraith/tripo-ash-wraith.tripo-ash-wraith") :
                        TEXT("/Game/ThreePlayable/TwoShades/GreyHands/SK_TripoGreyHands.SK_TripoGreyHands"));
    auto *Weave =
        LoadObject<UMaterialInterface>(nullptr, Dark ? TEXT("/Game/ThreePlayable/TwoShades/M_TripoVigil.M_TripoVigil") :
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
    for (int32 I = 0; I < N; ++I)
    {
        int32 P = Sk.GetParentIndex(I);
        RestCS[I] = P < 0 ? Ref[I] : Ref[I] * RestCS[P];
    }
    auto Bone = [&](const TCHAR *Name) { return Sk.FindBoneIndex(Name); };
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
        GreyClavicle[0] = Bone(TEXT("L_Clavicle")); GreyClavicle[1] = Bone(TEXT("R_Clavicle"));
        if (FMath::Min3(GreyPelvis,GreyNeckBase,GreyNeckTip)<0 || FMath::Min(GreyClavicle[0],GreyClavicle[1])<0)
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
        Cloth->SetScalarParameterValue(TEXT("RestFloor"), Skin->GetImportedBounds().GetBox().Min.Z);
        Cloth->SetScalarParameterValue(TEXT("InvHeight"), 1.f/FMath::Max(1.,2.*Skin->GetImportedBounds().BoxExtent.Z));
    }
    SetBoundsScale(1.6f);
    SetVisibility(false);
    Phase = Dark ? 2.1f : 0.f;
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
    const bool Snap = !bTracked || Step > 150;
    if (!bDark)
    {
        PerformGrey(*G, Dt, At, Snap || FMath::Abs(Last.Z-At.Z)>120.f);
        Last=At; bTracked=true;
        return;
    }
    const float Response = Snap ? 1 : 1 - FMath::Exp(-Dt * (G->Mode == M::Recover ? 32.f : 15.f));
    const bool Moving =
        G->Mode == M::Chase || G->Mode == M::Patrol || G->Mode == M::Flee || G->Mode == M::Investigate;
    Loco = FMath::Lerp(Loco, (Moving && !Snap && Dt > 0) ? FMath::Clamp(Step / (Dt * 110.f), 0.f, 1.f) : 0.f,
                       1 - FMath::Exp(-Dt * 8));
    if (!Snap && Moving)
        Phase = FMath::Fmod(Phase + Step / 112.f * 2 * PI, 2 * PI);
    const float WantYaw = AshCharactersYawToWorld(G->YawRadians).Yaw;
    const float Gap = Snap ? 0.f : FMath::FindDeltaAngleDegrees(Heading, WantYaw);
    const float Advance = FMath::Clamp(Gap * (1 - FMath::Exp(-Dt * 9.f)), -Dt * 320, Dt * 320);
    Heading = Snap ? WantYaw : FRotator::NormalizeAxis(Heading + Advance);
    const float LeadYaw = FMath::Clamp(Gap, -42.f, 42.f);
    // Entrained pivot steps keep the outside foot alive even when turning in place.
    if (Moving && Step < 2.f && FMath::Abs(Gap) > 18.f)
    {
        Phase += FMath::Abs(Advance) * .022f;
        Loco = FMath::Max(Loco, .35f);
    }
    Last = At;
    bTracked = true;
    const float Breath = FMath::Sin(Clock * 2.05f), Sway = FMath::Sin(Phase);
    const float W = G->Mode == M::Windup
                        ? FMath::SmoothStep(0.f, 1.f, G->ModeSeconds / FMath::Max(.05f, G->WarningSeconds))
                        : 0.f;
    const float Hit = G->Mode == M::Recover ? 1 - FMath::SmoothStep(.10f, .57f, G->ModeSeconds) : 0.f;
    const float Flinch = (G->Mode == M::Recoil || G->Mode == M::Flee) ? 1.f : 0.f;
    // The simulation holds G.T at zero in a sustained lantern block. Keep the initial
    // recoil, shielding breath and settling hands on a separate presentation clock.
    RepelTime = Flinch > 0 ? RepelTime + Dt : 0.f;
    const float Brace = Flinch * (FMath::Exp(-RepelTime * 5.5f) + .18f * FMath::Sin(RepelTime * 3.8f));
    const float Vanish = 1 - G->Opacity, Listen = G->Mode == M::Alert || G->Mode == M::Investigate ? 1.f : 0.f;
    const float Knock =
        G->Mode == M::Bang ? FMath::Pow(FMath::Max(0.f, FMath::Sin(G->ModeSeconds * 9)), 3.f) : 0.f;
    const float Chase = G->Mode == M::Chase ? 1.f : 0.f;
    auto Axis = [](FVector V, float Deg) { return FQuat(V, FMath::DegreesToRadians(Deg)); };
    // Work in the FBX's measured anatomical axes rather than assuming a Mixamo bone roll.
    auto Local = [&](float F, float R, float Z) {
        return (Forward * F + Right * R + FVector::UpVector * Z).GetSafeNormal();
    };
    auto Turn = [&](int32 B, float Pitch, float Yaw, float Roll) {
        if (B >= 0)
            Additive[B] = Axis(FVector::UpVector, Yaw) * Axis(Right, Pitch) * Axis(Forward, Roll);
    };
    Turn(Spine, 27.f + 6 * Chase + 10 * Hit - 13 * Flinch + 3 * Breath,
         5 * Sway * Loco - 13 * W + LeadYaw * .13f, 3 * Breath + 2 * Sway * Loco);
    Turn(Chest, 13.f + 9 * W + 8 * Hit - 12 * Flinch - 13 * Brace,
         LeadYaw * .28f + 8 * Listen + 10 * Sway * Loco - 17 * W + 26 * Hit, -8.f + 12 * Flinch);
    Turn(Neck, -8.f - 7 * Listen - 8 * W, LeadYaw * .39f - 9 * Listen - 5 * Sway * Loco, 4 * Breath);
    Turn(Head, -13.f - 11 * Flinch, 6 * FMath::Sin(Clock * .8f), -4 * Breath - 6 * W);
    for (int J = 0; J < 2; ++J)
    {
        const float Side = J ? 1.f : -1.f, Wave = (J ? 1.f : -1.f) * Sway * Loco;
        auto &V = Sides[J];
        const float Lead = J == 0 ? 1.f : .18f;
        {
            // During stance the foot travels backwards precisely as far as the root travels
            // forwards. Only the returning foot clears the flags. Solve in imported mesh space.
            float U = FMath::Frac(Phase / (2 * PI) + (J ? .5f : 0.f));
            float Stride = 112.f / UniformScale;
            float Travel = Stride * (.30f - U + FMath::SmoothStep(.60f, 1.f, U)) * Loco;
            float Rise = FMath::Square(FMath::Sin(PI * FMath::Clamp((U - .60f) / .40f, 0.f, 1.f))) *
                         (12.f + 4 * Chase) * Loco / UniformScale;
            FVector Hip = RestCS[V.Thigh].GetLocation(), Knee = RestCS[V.Calf].GetLocation(),
                    Ankle = RestCS[V.Foot].GetLocation();
            const float A = FVector::Dist(Hip, Knee), B = FVector::Dist(Knee, Ankle);
            FVector Aim = Forward * Travel + Right * (Side * 6 / UniformScale) -
                          FVector::UpVector *
                              ((A + B) * (.80f - .095f * W - .055f * Flinch) + 2 * Breath / UniformScale - Rise);
            const FVector Line = Aim.GetSafeNormal();
            float Reach = FMath::Clamp(float(Aim.Length()), FMath::Abs(A - B) + .01f, A + B - .01f);
            const float Along = (A * A - B * B + Reach * Reach) / (2 * Reach);
            FVector Pole = Local(1, Side * .21f, 0);
            Pole = (Pole - Line * FVector::DotProduct(Pole, Line)).GetSafeNormal();
            const FVector Bend = Line * Along + Pole * FMath::Sqrt(FMath::Max(0.f, A * A - Along * Along));
            Targets[V.Thigh] = Bend.GetSafeNormal();
            Targets[V.Calf] = (Line * Reach - Bend).GetSafeNormal();
        }
        Targets[V.Foot] = Local(1, Side * .08f, -.10f + .33f * Wave);
        // Black gathers both elbows wide and reaches below the victim's centre.
        Targets[V.Arm] = Local(.35f - .70f * Wave + .25f * Chase - W * Lead * .88f +
                                   Hit * Lead * 2.4f + Knock * Lead * 2,
                               Side * (.67f + .48f * W + .32f * Flinch),
                               -1 + W * Lead * 1.7f + Hit * Lead * 1.17f + Flinch * .72f);
        Targets[V.Elbow] =
            Local(.65f - Wave * .36f + Listen * .44f + Hit * 2.5f + Knock * 2,
                  Side * (.14f - .34f * W - .64f * Flinch - .32f * Brace),
                  -.94f + Lead * W * 2.55f + Flinch * 2.4f + Hit * .86f + .10f * Breath + Vanish * .92f);
        Turn(V.Hand, 5 * Breath - 19 * Flinch, Side * (12 * W + 9 * Listen), Side * (9 + 11 * Chase));
    }
    ComposePose(Response,Response);
    const float Lowest = FMath::Min(Posed[Sides[0].Foot].GetLocation().Z, Posed[Sides[1].Foot].GetLocation().Z);
    Drop = FMath::Lerp(Drop, Sole - Lowest * UniformScale, Response);
    const FRotator R(0, Heading - Forward.Rotation().Yaw, 0);
    SetWorldTransform(FTransform(R, At + FVector(0, 0, Drop + Vanish * 27),
                                 FVector(UniformScale)));
    Cloth->SetScalarParameterValue(TEXT("Warning"), W + .32f * Hit);
    Cloth->SetScalarParameterValue(TEXT("Presence"), G->Opacity);
    MarkRefreshTransformDirty();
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
        const FQuat Parent = P < 0 ? FQuat::Identity : Posed[P].GetRotation();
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
        const bool Distal = I==Sides[0].Hand || I==Sides[1].Hand || I==Sides[0].Foot || I==Sides[1].Foot;
        const float Response = Distal ? DistalAlpha : MainAlpha;
        FTransform T = Ref[I];
        T.SetRotation(FQuat::Slerp(BoneSpaceTransforms[I].GetRotation(), Desired.GetNormalized(), Response)
                          .GetNormalized());
        BoneSpaceTransforms[I] = T;
        Posed[I] = P < 0 ? T : T * Posed[P];
    }
}
