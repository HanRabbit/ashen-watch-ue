#include "AshYardWorldSubsystem.h"

#include "AshYardDetails.h"
#include "Engine/World.h"
#include "EngineUtils.h"

void UAshYardWorldSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	if (!InWorld.GetMapName().Contains(TEXT("ThreePlayable")))
	{
		return;
	}

	if (TActorIterator<AAshYardDetails> Existing(&InWorld); Existing)
	{
		YardDetails = *Existing;
		return;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;
	YardDetails = InWorld.SpawnActor<AAshYardDetails>(
		AAshYardDetails::StaticClass(), FTransform::Identity, Params);
}

AAshYardDetails* UAshYardFunctionLibrary::GetAshYardDetails(const UObject* WorldContextObject)
{
	UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (!World)
	{
		return nullptr;
	}
	UAshYardWorldSubsystem* Subsystem = World->GetSubsystem<UAshYardWorldSubsystem>();
	return Subsystem ? Subsystem->GetYardDetails() : nullptr;
}

bool UAshYardFunctionLibrary::IsAshYardMud(
	const UObject* WorldContextObject,
	const FVector WorldLocation)
{
	const AAshYardDetails* Yard = GetAshYardDetails(WorldContextObject);
	return Yard && Yard->IsMud(WorldLocation);
}
