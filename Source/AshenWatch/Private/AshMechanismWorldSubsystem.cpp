#include "AshMechanismWorldSubsystem.h"

#include "AshMechanismChest.h"
#include "AshMechanismGateJam.h"
#include "AshMechanismGateLatch.h"
#include "AshMechanismWindChain.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"

namespace
{
TAutoConsoleVariable<int32> CVarAshMechanismAutoSpawn(
	TEXT("ash.Mechanisms.AutoSpawn"),
	1,
	TEXT("Spawn missing Ash mechanism actors when ThreePlayable begins play."),
	ECVF_Default);

TAutoConsoleVariable<int32> CVarAshMechanismHideLegacy(
	TEXT("ash.Mechanisms.HideLegacy"),
	1,
	TEXT("Hide the baked altar-chest merge while its articulated replacement is active."),
	ECVF_Default);

template <typename T>
T* FindExistingMechanism(UWorld& World)
{
	if (TActorIterator<T> It(&World); It)
	{
		return *It;
	}
	return nullptr;
}

template <typename T>
T* SpawnMechanism(UWorld& World, const FTransform& Transform)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;
	return World.SpawnActor<T>(T::StaticClass(), Transform, Params);
}

FTransform FindDoorTransform(UWorld& World, const FName Tag)
{
	for (TActorIterator<AActor> It(&World); It; ++It)
	{
		if (It->ActorHasTag(Tag))
		{
			return It->GetActorTransform();
		}
	}
	return FTransform::Identity;
}
}

bool UAshMechanismWorldSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	if (!World)
	{
		return false;
	}
	return World->WorldType == EWorldType::Game
		|| World->WorldType == EWorldType::PIE
		|| World->WorldType == EWorldType::GamePreview;
}

void UAshMechanismWorldSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (IsThreePlayableWorld() && CVarAshMechanismAutoSpawn.GetValueOnAnyThread() != 0)
	{
		EnsureMechanismsSpawned();
	}
}

void UAshMechanismWorldSubsystem::Deinitialize()
{
	WindChain.Reset();
	Chest.Reset();
	GateLatch.Reset();
	GateJam.Reset();
	Super::Deinitialize();
}

UAshMechanismWorldSubsystem* UAshMechanismWorldSubsystem::Get(const UObject* WorldContextObject)
{
	UWorld* World = GEngine
		? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull)
		: nullptr;
	return World ? World->GetSubsystem<UAshMechanismWorldSubsystem>() : nullptr;
}

bool UAshMechanismWorldSubsystem::IsThreePlayableWorld() const
{
	const UWorld* World = GetWorld();
	return World && World->GetMapName().Contains(TEXT("ThreePlayable"));
}

void UAshMechanismWorldSubsystem::EnsureMechanismsSpawned()
{
	UWorld* World = GetWorld();
	if (!World || !IsThreePlayableWorld())
	{
		return;
	}

	if (!WindChain.IsValid())
	{
		WindChain = FindExistingMechanism<AAshMechanismWindChain>(*World);
		if (!WindChain.IsValid())
		{
			const FTransform Transform(FRotator::ZeroRotator, AAshMechanismWindChain::GetAuthoredWallOrigin());
			WindChain = SpawnMechanism<AAshMechanismWindChain>(*World, Transform);
		}
	}

	if (!Chest.IsValid())
	{
		Chest = FindExistingMechanism<AAshMechanismChest>(*World);
		if (!Chest.IsValid())
		{
			const FTransform Transform(
				AAshMechanismChest::GetAuthoredWorldRotation(),
				AAshMechanismChest::GetAuthoredWorldLocation());
			Chest = SpawnMechanism<AAshMechanismChest>(*World, Transform);
			if (Chest.IsValid() && CVarAshMechanismHideLegacy.GetValueOnAnyThread() == 0)
			{
				Chest->SetLegacyPropsHidden(false);
			}
		}
	}

	const FTransform GatehouseDoorTransform = FindDoorTransform(*World, TEXT("AW_Door_gatehouse"));
	if (!GateLatch.IsValid())
	{
		GateLatch = FindExistingMechanism<AAshMechanismGateLatch>(*World);
		if (!GateLatch.IsValid())
		{
			GateLatch = SpawnMechanism<AAshMechanismGateLatch>(*World, GatehouseDoorTransform);
		}
	}

	const FTransform StairGateTransform = FindDoorTransform(*World, TEXT("AW_Door_gate"));
	if (!GateJam.IsValid())
	{
		GateJam = FindExistingMechanism<AAshMechanismGateJam>(*World);
		if (!GateJam.IsValid())
		{
			GateJam = SpawnMechanism<AAshMechanismGateJam>(*World, StairGateTransform);
		}
	}
}

bool UAshMechanismWorldSubsystem::NotifyWindChainEvent(const FName EventId, const float Strength)
{
	if (!WindChain.IsValid())
	{
		EnsureMechanismsSpawned();
	}
	if (AAshMechanismWindChain* Chain = WindChain.Get())
	{
		Chain->NotifyWindChainEvent(EventId, Strength);
		return true;
	}
	return false;
}
