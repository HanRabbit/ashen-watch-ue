#pragma once
#include "GameFramework/Actor.h"
#include "AshReplyBell.generated.h"

// Small sentry bell on the north parapet. It does not replace the wind chain
// or dispatch sound/noise: the second-watch signal event already does both.
UCLASS()
class AAshReplyBell final : public AActor
{
    GENERATED_BODY()
public:
    AAshReplyBell();
    void Acknowledge();
    float SwingDegrees() const;
    void ResetToRest();
    virtual void Tick(float DeltaTime) override;
private:
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Shell;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Tongue;
    float Age = 0.f;
};
