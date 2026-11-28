#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AshDistantSceneryWorldSubsystem.generated.h"

class AAshDistantSceneryOverlay;

/** Spawns the runtime-only distant-scenery correction layer on ThreePlayable. */
UCLASS()
class ASHENWATCH_API UAshDistantSceneryWorldSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	UFUNCTION(BlueprintPure, Category = "Ash Distant Scenery")
	AAshDistantSceneryOverlay* GetOverlay() const { return Overlay.Get(); }

private:
	TWeakObjectPtr<AAshDistantSceneryOverlay> Overlay;
};
