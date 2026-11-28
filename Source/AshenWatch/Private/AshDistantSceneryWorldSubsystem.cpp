#include "AshDistantSceneryWorldSubsystem.h"

#include "AshDistantSceneryOverlay.h"
#include "Engine/World.h"
#include "EngineUtils.h"

void UAshDistantSceneryWorldSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	if (!InWorld.GetMapName().Contains(TEXT("ThreePlayable")))
	{
		return;
	}

	if (TActorIterator<AAshDistantSceneryOverlay> Existing(&InWorld); Existing)
	{
		Overlay = *Existing;
		return;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;
	Overlay = InWorld.SpawnActor<AAshDistantSceneryOverlay>(
		AAshDistantSceneryOverlay::StaticClass(), FTransform::Identity, Params);
}
