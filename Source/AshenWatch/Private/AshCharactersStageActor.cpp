#include "AshCharactersStageActor.h"

#include "AshCharactersCameraComponent.h"
#include "AshCharactersPresentationComponent.h"
#include "Camera/CameraTypes.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

AAshCharactersStageActor::AAshCharactersStageActor()
{
    PrimaryActorTick.bCanEverTick = false;

    Presentation = CreateDefaultSubobject<UAshCharactersPresentationComponent>(TEXT("CharactersPresentation"));
    SetRootComponent(Presentation);
}

void AAshCharactersStageActor::BeginPlay()
{
    Super::BeginPlay();

    if (!bAutoActivateViewTargetOnLocalPlayer)
    {
        return;
    }

    if (const UWorld* World = GetWorld())
    {
        if (APlayerController* PC = World->GetFirstPlayerController())
        {
            if (PC->IsLocalController())
            {
                PC->SetViewTarget(this);
            }
        }
    }
}

void AAshCharactersStageActor::CalcCamera(const float DeltaTime, FMinimalViewInfo& OutResult)
{
    if (bUseCameraForCalcCamera)
    {
        if (UAshCharactersCameraComponent* Camera = GetOverShoulderCamera())
        {
            Camera->GetCameraView(DeltaTime, OutResult);
            return;
        }
    }
    Super::CalcCamera(DeltaTime, OutResult);
}

UAshCharactersCameraComponent* AAshCharactersStageActor::GetOverShoulderCamera() const
{
    return Presentation ? Presentation->GetOverShoulderCamera() : nullptr;
}

void AAshCharactersStageActor::TickPerformance(
    const FAshCharactersWalkState& Walk,
    const FAshCharactersDayObservation& Day,
    const TArray<FAshGhostObservation>& Ghosts,
    const float DeltaSeconds)
{
    if (Presentation)
    {
        Presentation->TickPerformance(Walk, Day, Ghosts, DeltaSeconds);
    }
}

void AAshCharactersStageActor::TickPerformance(
    const Ashen::FWalker& Walker,
    const Ashen::FDayState& Day,
    const TArray<FAshGhostObservation>& Ghosts,
    const float ViewYawRadians,
    const float ViewPitchRadians,
    const float ForwardInput,
    const float StrafeInput,
    const bool bSprint,
    const float DeltaSeconds)
{
    if (Presentation)
    {
        Presentation->TickPerformance(
            Walker, Day, Ghosts, ViewYawRadians, ViewPitchRadians,
            ForwardInput, StrafeInput, bSprint, DeltaSeconds);
    }
}
