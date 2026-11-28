#include "AshHorizonCrest.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"

namespace
{
	constexpr TCHAR CrestAsset[] =
		TEXT("/Game/ThreePlayable/CinematicDressing/SM_GreywackeCrest.SM_GreywackeCrest");
	constexpr TCHAR CrestMarker[] = TEXT("AshHorizonCrest_Greywacke");

	// Offline authority: Tools/cinematic_horizon/generated/greywacke_crest_placement.json
	const FVector CrestLocationCm(42018.48034336, 10003.47880893, 6582.84130510);
	const FRotator CrestRotation(0.0, -70.0, 0.0);
	constexpr double CrestUniformScale = 84.0;

	bool HasCrestMarker(const AActor& Actor)
	{
		return Actor.ActorHasTag(FName(CrestMarker));
	}
}

bool AshAssembleHorizonCrest(UWorld& World)
{
	if (!World.GetMapName().Contains(TEXT("ThreePlayable")))
	{
		return false;
	}

	for (TActorIterator<AActor> It(&World); It; ++It)
	{
		if (HasCrestMarker(**It))
		{
			return true;
		}
	}

	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, CrestAsset, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Mesh)
	{
		UE_LOG(LogTemp, Warning, TEXT("ASH_HORIZON_CREST_SKIPPED missing %s"), CrestAsset);
		return false;
	}

	const FBox Bounds = Mesh->GetBoundingBox();
	if (!Bounds.IsValid || Bounds.GetSize().Z < 90.0 || Mesh->GetStaticMaterials().Num() != 1)
	{
		UE_LOG(LogTemp, Warning, TEXT("ASH_HORIZON_CREST_SKIPPED invalid bounds/material for %s"), CrestAsset);
		return false;
	}

	const FTransform Placement(CrestRotation, CrestLocationCm, FVector(CrestUniformScale));
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.bDeferConstruction = true;

	AStaticMeshActor* Actor = World.SpawnActor<AStaticMeshActor>(
		AStaticMeshActor::StaticClass(), Placement, Params);
	if (!Actor)
	{
		UE_LOG(LogTemp, Warning, TEXT("ASH_HORIZON_CREST_SKIPPED spawn failed"));
		return false;
	}

	Actor->Tags.Add(FName(CrestMarker));
	UStaticMeshComponent* Component = Actor->GetStaticMeshComponent();
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetStaticMesh(Mesh);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetGenerateOverlapEvents(false);
	Component->SetCanEverAffectNavigation(false);
	Component->SetCastShadow(false);
	Component->SetReceivesDecals(false);
	Component->ComponentTags.Add(FName(CrestMarker));
	Actor->FinishSpawning(Placement);

#if WITH_EDITOR
	Actor->SetActorLabel(CrestMarker, false);
#endif

	UE_LOG(LogTemp, Display,
		TEXT("ASH_HORIZON_CREST_MOUNTED marker=%s mesh=%s location=%s scale=%.3f"),
		CrestMarker, CrestAsset, *CrestLocationCm.ToString(), CrestUniformScale);
	return true;
}
