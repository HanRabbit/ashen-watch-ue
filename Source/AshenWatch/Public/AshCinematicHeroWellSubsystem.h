#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AshCinematicHeroWellSubsystem.generated.h"

/**
 * Runtime-only visual replacement for the legacy courtyard well on
 * /Game/Maps/ThreePlayable.
 *
 * The subsystem never edits or saves a map. It locates the unique legacy well
 * by its StaticMesh package, validates the generated /Game/ThreePlayable/
 * CinematicHero asset, adds one transient visual-only child component, hides
 * only the old visible mesh, and leaves the old component's collision and all
 * gameplay state untouched. Any missing or invalid input keeps the legacy well
 * visible.
 */
UCLASS()
class ASHENWATCH_API UAshCinematicHeroWellSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

private:
	void TryMountWell();

	TWeakObjectPtr<UWorld> PlayableWorld;
	FTimerHandle MountTimerHandle;
	bool bMountAttempted = false;
};
