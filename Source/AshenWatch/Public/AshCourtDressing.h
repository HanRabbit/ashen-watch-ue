#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AshCollision.h"
#include "AshCourtDressing.generated.h"

class UStaticMesh;
class UWorld;

/**
 * Runtime-only presentation of the two authored Hyper3D dressing props.
 *
 * The subsystem never edits or saves ThreePlayable. It loads the two imported
 * mesh packages once, seats them from their actual bounds, and builds a small
 * map-scoped collision set that the pawn passes into the normal fixed-step
 * movement solver. Existing level collision, routes and map packages remain
 * unchanged.
 */
UCLASS()
class ASHENWATCH_API UAshCourtDressingWorldSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	static UAshCourtDressingWorldSubsystem* Get(const UObject* WorldContextObject);
	const Ashen::FCollisionBoxes* GetPlayerCollisionBoxes() const
	{
		return PlayerBoxes.empty() ? nullptr : &PlayerBoxes;
	}

private:
	void MountDressing();

	TWeakObjectPtr<UWorld> PlayableWorld;
	Ashen::FCollisionBoxes PlayerBoxes;
	FTimerHandle MountTimerHandle;
	bool bMountAttempted = false;
};

/** Null on non-ThreePlayable worlds or before the runtime mount completes. */
ASHENWATCH_API const Ashen::FCollisionBoxes* AshCourtDressingPlayerBoxes(
	const UObject* WorldContextObject);
