#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AshCharactersTypes.h"
#include "AshCharactersStageActor.generated.h"

class UAshCharactersCameraComponent;
class UAshCharactersPresentationComponent;
struct FMinimalViewInfo;

/**
 * Optional standalone host for the same character/camera presentation.
 *
 * It exists so the presentation can be previewed or driven without changing a Pawn.
 * It does not auto-possess or auto-activate by default. If bUseCameraForCalcCamera is
 * enabled while this actor is the view target, CalcCamera uses the over-shoulder
 * component; otherwise it preserves AActor's normal behavior.
 */
UCLASS()
class ASHENWATCH_API AAshCharactersStageActor : public AActor
{
    GENERATED_BODY()

public:
    AAshCharactersStageActor();

    virtual void BeginPlay() override;
    virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;

    UAshCharactersPresentationComponent* GetPresentationComponent() const { return Presentation; }
    UAshCharactersCameraComponent* GetOverShoulderCamera() const;

    void TickPerformance(
        const FAshCharactersWalkState& Walk,
        const FAshCharactersDayObservation& Day,
        const TArray<FAshGhostObservation>& Ghosts,
        float DeltaSeconds);

    void TickPerformance(
        const Ashen::FWalker& Walker,
        const Ashen::FDayState& Day,
        const TArray<FAshGhostObservation>& Ghosts,
        float ViewYawRadians,
        float ViewPitchRadians,
        float ForwardInput,
        float StrafeInput,
        bool bSprint,
        float DeltaSeconds);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash|Characters")
    bool bUseCameraForCalcCamera = true;

    /** Explicit opt-in. Off by default so placing this actor cannot steal an existing PIE view. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash|Characters")
    bool bAutoActivateViewTargetOnLocalPlayer = false;

private:
    UPROPERTY(VisibleAnywhere, Category = "Ash|Characters")
    TObjectPtr<UAshCharactersPresentationComponent> Presentation;
};
