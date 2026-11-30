#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "AshThresholdCraft.generated.h"

namespace AshThreshold
{
inline const FVector GatehouseHinge(-66.4, -26, 3);
}

// Fits the playable leaves before pawn BeginPlay, then optionally mounts visual dressing.
UCLASS()
class UAshThresholdCraft final : public UWorldSubsystem
{
    GENERATED_BODY()

public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;

private:
    void Mount();
};
