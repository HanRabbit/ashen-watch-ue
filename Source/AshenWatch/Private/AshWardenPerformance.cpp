#include "AshCharactersPresentationComponent.h"
#include "AshCharactersCameraComponent.h"
#include "Components/SkeletalMeshComponent.h"

// The 52-joint Warden plays the fitted patrol cuts directly. The old Hunter's
// synthetic knee path, lean, lateral gait and cloak follower never run on this skin.
void UAshCharactersPresentationComponent::ApplyWardenPerformance(float Dt)
{
    const FVector P=AshCharactersSimToWorld(CachedWalk.LocationMeters);
    const double D=bWardenHasPose ? FVector::Dist2D(PreviousWardenLocation,P) : 0.;
    const bool Reset=!bWardenHasPose || D>100.;
    const float V=Dt>.0001f && !Reset ? FMath::Min(5.f,float(D*.01/Dt)) : 0.f;
    const float Angle=Reset ? 0.f : FMath::FindDeltaAngleRadians(PreviousWardenYaw,LastWatchmanYawRadians);
    const float TurnSpeed=Dt>.0001f ? FMath::Abs(Angle)/Dt : 0.f;
    PreviousWardenLocation=P;PreviousWardenYaw=LastWatchmanYawRadians;bWardenHasPose=true;
    const float Pivot=FMath::Clamp(TurnSpeed/4.f,0.f,1.f);
    const float Move=FMath::Max(FMath::SmoothStep(.04f,.95f,V),Pivot*.46f);
    auto Follow=[Dt](float Current,float Target,float Rate){return FMath::Lerp(Current,Target,1.f-FMath::Exp(-Dt*Rate));};
    if (Reset) { WardenPhase=0.f;WardenActivity=WardenRunAlpha=0.f; }
    WardenActivity=Follow(WardenActivity,Move,Move>WardenActivity ? 14.f : 12.f);
    WardenRunAlpha=Follow(WardenRunAlpha,FMath::SmoothStep(1.95f,2.9f,V),11.f);
    // Per-cycle ground travel measured on the unscaled clips; use the same phase for
    // both clips through the walk/run blend, without changing simulated movement speed.
    const float CycleM=WardenScale*FMath::Lerp(1.677f*.86f,2.22f,WardenRunAlpha);
    const float Hz=FMath::Max(V/CycleM,Pivot*.98f);
    const float Prev=WardenPhase;
    WardenPhase=FMath::Fmod(WardenPhase+Dt*Hz,1.f);
    WatchmanGaitPhase=WardenPhase;LastGaitOutput.Phase=WardenPhase;LastGaitOutput.SpeedMps=V;
    LastGaitOutput.CadenceHz=Hz;LastGaitOutput.StrideMeters=CycleM*.5f;
    LastGaitOutput.Weights[0]=1.f-WardenActivity;
    LastGaitOutput.Weights[1]=WardenActivity*(1.f-WardenRunAlpha);LastGaitOutput.Weights[2]=0.f;LastGaitOutput.Weights[3]=WardenActivity*WardenRunAlpha;
    WatchmanGaitState=WardenActivity<.05f ? EAshCharactersGaitState::Idle : WardenRunAlpha>.50f ? EAshCharactersGaitState::Sprint : EAshCharactersGaitState::Walk;
    WatchmanVisualRoot->SetWorldLocationAndRotation(P,AshCharactersYawToWorld(LastWatchmanYawRadians));
    const bool Visible=!OverShoulderCamera || !OverShoulderCamera->IsCameraUpdateEnabled() || OverShoulderCamera->GetLastBoomDistanceM()>.85f;
    WatchmanVisualRoot->SetVisibility(Visible,false);WatchmanMesh->SetVisibility(Visible,false);
    FAshWatchmanGaitAnimInput Input;BuildWatchmanGaitAnimInput(Input);
    Input.bNativeCycle=true;Input.bUseFootIK=false;
    for (int Side=0;Side<2;++Side)
    {
        const float Ph=FMath::Fmod(WardenPhase+(Side?.5f:0.f),1.f), End=FMath::Lerp(.53f,.32f,WardenRunAlpha);
        LastGaitOutput.Feet[Side].bPlanted=WardenActivity<.05f || Ph<End;
        const float Old=FMath::Fmod(Prev+(Side?.5f:0.f),1.f);
        if (!Reset && Ph<Old && V>.12f) { ++FootPlantCounts[Side];OnFootPlant.Broadcast(Side?EAshCharactersFoot::Right:EAshCharactersFoot::Left,WardenPhase); }
        Input.ContactLockWeight[Side]=Reset || Ph>=End || WardenActivity<.04f ? 0.f : WardenActivity*FMath::SmoothStep(0.f,.07f,Ph)*(1.f-FMath::SmoothStep(End-.13f,End,Ph));
    }
    // The field run rolls over the planted ball. Its baked support path already cancels
    // straight travel; locking the ankle as the heel rises would drag the boot backwards.
    for (float& Weight : Input.ContactLockWeight) Weight *= 1.f-WardenRunAlpha;
    if (auto* Anim=Cast<UAshWatchmanGaitAnimInstance>(WatchmanMesh->GetAnimInstance())) Anim->SetGaitInput(Input);
}
