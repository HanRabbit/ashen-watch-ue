#pragma once
#include "Components/PoseableMeshComponent.h"
#include "AshCharactersTypes.h"
#include "AshTripoShade.generated.h"
struct FAshGreyAshPose;
/** Drives the original weighted Tripo FBX. One instance per sim ghost; no root motion, collisions or AI timers.
 */
UCLASS()
class ASHENWATCH_API UAshTripoShade : public UPoseableMeshComponent
{
    GENERATED_BODY()
  public:
    bool Bind(bool Dark, float HeightCm);
    bool IsDarkShade() const
    {
        return bDark;
    }
    bool HandAnchors(FVector &Left, FVector &RightHand) const;
    bool ChestAnchor(FVector &World) const;
    bool SampleGreyAshPose(FAshGreyAshPose &Out) const;
    void Perform(const FAshGhostObservation *Ghost, float Dt);

  private:
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Cloth;
    TArray<FTransform> RestCS, Posed;
    FVector BodyShiftCS=FVector::ZeroVector; // skinned translation only; never move the observation anchor
    TArray<int32> AimChild;
    TArray<FVector> Targets;
    TArray<FQuat> Additive, SolvedCS;
    int32 Spine = -1, Chest = -1, Neck = -1, Head = -1;
    struct FSide
    {
        int32 Arm, Elbow, Hand, Thigh, Calf, Foot, Toe;
    };
    FSide Sides[2];
    FVector Forward = FVector::ForwardVector, Right = FVector::RightVector, Last = FVector::ZeroVector;
    bool bDark = false, bTracked = false;
    void PerformGrey(const FAshGhostObservation& G,float Dt,const FVector& At,bool Snap);
    void ComposePose(float MainAlpha,float DistalAlpha);
    void UpdateTurn(float WantYaw, float Dt, bool Snap);
    void UpdateAttackPose(const FAshGhostObservation& G, float Dt, bool Snap);
    float YawRate = 0.f, LookYaw = 0.f;
    // Presentation weights only. Recover comes from the observation, never from a local timer.
    bool bWasRecovering = false;
    float DrawPose = 0.f, StrikePose = 0.f, CarryPose = 0.f, RecoverDraw = 0.f;
    // Different parts arrive at different times: torso starts the delivery, then the
    // striking hand, counterweight, recovery step and attentive guard take over.
    float Delivery=0, SetFoot=0, CatchWeight=0, Regather=0, Measure=0;
    // Floor contacts live in world XY, not in the rotating mesh. Only one foot may swing at once.
    FVector FootPlant[2]={}, SwingFrom={}, SwingTo={};
    int32 SwingFoot=INDEX_NONE, LastSwing=1;
    float SwingT=0.f, SwingDuration=.3f, DarkLoad=0.f, RibsSwing=0.f, CuffSwing=0.f;
    float SoleYaw[2]={}, SwingYawFrom=0.f, SwingYawTo=0.f;
    void PerformBlack(const FAshGhostObservation& G,float Dt,const FVector& At,bool Snap);
    FVector DarkDrift = FVector::ZeroVector;
    float DarkPivot = 0.f, DarkFlinch = 0.f, DarkBrace = 0.f, DarkListen = 0.f, DarkChase = 0.f, KnockPose = 0.f;
    int32 GreyPelvis=INDEX_NONE, GreyNeckBase=INDEX_NONE, GreyNeckTip=INDEX_NONE;
    int32 Clavicle[2]={INDEX_NONE,INDEX_NONE};
    FVector GreyDrift=FVector::ZeroVector, GreyTail=FVector::ZeroVector;
    float GreyAshPresence = 0.f, GreyAshScale = 1.f;
    uint32 GreyAshPoseEpoch = 0;
    FLinearColor LastHemFlow=FLinearColor::Black;
    // The Tripo cloth is weighted to twist branches (they are NOT wrist ancestors).
    int32 GreySleeve[2][2]={{INDEX_NONE,INDEX_NONE},{INDEX_NONE,INDEX_NONE}};
    FVector GreyDorsum[2]={FVector::UpVector,FVector::UpVector};
    float GreyRoll[2]={0,0};
    struct FDigit { int32 Bone[2]={INDEX_NONE,INDEX_NONE}; FVector Hinge=FVector::ZeroVector; float Flex[2]={0,0}; };
    FDigit GreyDigits[2][5];
    float GreyTurn=0, GreyGuard=0, GreyReach=0;
    float RepelOpen = 0, RepelTime = 0, Heading = 0, Sole = 0, UniformScale = 1, Loco = 0, Clock = 0;
};

// World-space birth frame for the Grey ambient ash; never used to move live flecks.
struct FAshGreyAshPose
{
    FVector Chest, Pelvis, Feet, Head, Forward, Right;
    float Presence = 0.f;
    float Scale = 1.f;
    uint32 Epoch = 0;
};
