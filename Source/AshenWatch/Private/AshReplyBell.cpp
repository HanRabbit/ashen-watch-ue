#include "AshReplyBell.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

AAshReplyBell::AAshReplyBell()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    SetActorEnableCollision(false);
    auto* Fork = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Parapet fork"));
    SetRootComponent(Fork);
    Shell = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Folded watch bell"));
    Shell->SetupAttachment(Fork);
    Tongue = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Free iron tongue"));
    Tongue->SetupAttachment(Shell); Tongue->SetRelativeLocation(FVector(0,0,-5.1));
    for (auto* Part : {Fork, Shell.Get(), Tongue.Get()})
    {
        Part->SetMobility(EComponentMobility::Movable);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
    }
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Frame(TEXT("/Game/ThreePlayable/WatchFittings/Geometry/SM_AW_ReplyFork"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Bell(TEXT("/Game/ThreePlayable/WatchFittings/Geometry/SM_AW_ReplyShell"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Striker(TEXT("/Game/ThreePlayable/WatchFittings/Geometry/SM_AW_ReplyTongue"));
    Tongue->SetStaticMesh(Striker.Object);
    Fork->SetStaticMesh(Frame.Object); Shell->SetStaticMesh(Bell.Object);
    Shell->SetRelativeLocation(FVector(0,0,32.6));
}
float AAshReplyBell::SwingDegrees() const { return Shell->GetRelativeRotation().Roll; }
void AAshReplyBell::Acknowledge()
{
    Age = 0.f;
    SetActorTickEnabled(true);
}
void AAshReplyBell::ResetToRest()
{
    Age = 0.f; Tongue->SetRelativeRotation(FQuat::Identity); Shell->SetRelativeRotation(FQuat::Identity); SetActorTickEnabled(false);
}
void AAshReplyBell::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    Age += DeltaTime;
    if (Age >= 2.1f) { ResetToRest(); return; }
    const float Swing = .29f * FMath::Exp(-2.8f*Age) * FMath::Sin(12.f*Age);
    Shell->SetRelativeRotation(FQuat(FVector::ForwardVector, Swing));
    const float Lag = -.36f * FMath::Exp(-3.2f*Age) * FMath::Sin(15.f*Age);
    Tongue->SetRelativeRotation(FQuat(FVector::ForwardVector, Lag));
}
