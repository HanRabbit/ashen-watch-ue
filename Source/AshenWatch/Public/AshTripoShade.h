#pragma once
#include "Components/PoseableMeshComponent.h"
#include "AshCharactersTypes.h"
#include "AshTripoShade.generated.h"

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
    void Perform(const FAshGhostObservation *Ghost, float Dt);

  private:
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Cloth;
    TArray<FTransform> RestCS, Posed;
    TArray<int32> AimChild;
    TArray<FVector> Targets;
    TArray<FQuat> Additive;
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
    int32 GreyPelvis=INDEX_NONE, GreyNeckBase=INDEX_NONE, GreyNeckTip=INDEX_NONE;
    int32 GreyClavicle[2]={INDEX_NONE,INDEX_NONE};
    FVector GreyDrift=FVector::ZeroVector, GreyTail=FVector::ZeroVector;
    FLinearColor LastHemFlow=FLinearColor::Black;
    // The Tripo cloth is weighted to twist branches (they are NOT wrist ancestors).
    int32 GreySleeve[2][2]={{INDEX_NONE,INDEX_NONE},{INDEX_NONE,INDEX_NONE}};
    FVector GreyDorsum[2]={FVector::UpVector,FVector::UpVector};
    float GreyRoll[2]={0,0};
    struct FDigit { int32 Bone[2]={INDEX_NONE,INDEX_NONE}; FVector Hinge=FVector::ZeroVector; float Flex[2]={0,0}; };
    FDigit GreyDigits[2][5];
    float GreyTurn=0, GreyGuard=0, GreyReach=0, GreyGatherPose=0, GreyReleasePose=0;
    float RepelTime = 0, Heading = 0, Sole = 0, UniformScale = 1, Phase = 0, Loco = 0, Clock = 0, Drop = 0;
};
