#include "AshAtmosphereWorldSubsystem.h"

#include "AshAtmosphereDirector.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"

void UAshAtmosphereWorldSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	const FString MapName = InWorld.GetMapName();
	if (!MapName.Contains(TEXT("ThreePlayable")))
	{
		return;
	}

	TActorIterator<AAshAtmosphereDirector> Existing(&InWorld);
	if (Existing)
	{
		Director = *Existing;
		return;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;
	Director = InWorld.SpawnActor<AAshAtmosphereDirector>(
		AAshAtmosphereDirector::StaticClass(),
		FTransform::Identity,
		Params);
}

AAshAtmosphereDirector* UAshAtmosphereFunctionLibrary::GetAshAtmosphereDirector(const UObject* WorldContextObject)
{
	UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (!World)
	{
		return nullptr;
	}
	UAshAtmosphereWorldSubsystem* Subsystem = World->GetSubsystem<UAshAtmosphereWorldSubsystem>();
	return Subsystem ? Subsystem->GetDirector() : nullptr;
}

bool UAshAtmosphereFunctionLibrary::PlayAshAtmosphereCue(
	const UObject* WorldContextObject,
	const FName CueId,
	const bool bPositional,
	const FVector Location,
	const bool bAudible,
	const float VolumeScale)
{
	AAshAtmosphereDirector* Director = GetAshAtmosphereDirector(WorldContextObject);
	if (!Director)
	{
		return false;
	}
	return bPositional
		? Director->PlaySfxAt(CueId, Location, bAudible, VolumeScale)
		: Director->PlaySfx2D(CueId, bAudible, VolumeScale);
}

bool UAshAtmosphereFunctionLibrary::PlayAshWindChainCue(
	const UObject* WorldContextObject,
	const EAshWindChainCue Cue,
	const bool bAudible)
{
	AAshAtmosphereDirector* Director = GetAshAtmosphereDirector(WorldContextObject);
	return Director && Director->PlayWindChainCue(Cue, bAudible);
}

void UAshAtmosphereFunctionLibrary::RegisterAshFireLight(
	const UObject* WorldContextObject,
	UPointLightComponent* Light)
{
	if (AAshAtmosphereDirector* Director = GetAshAtmosphereDirector(WorldContextObject))
	{
		Director->RegisterFireLight(Light);
	}
}
