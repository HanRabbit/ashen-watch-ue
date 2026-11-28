#include "AshYardDetails.h"

#include "AshYardFootprintComponent.h"
#include "AshYardSurfaceComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	void ConfigureYardMesh(UStaticMeshComponent* Component, UStaticMesh* Mesh, const bool bCastShadow)
	{
		Component->SetMobility(EComponentMobility::Movable);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetGenerateOverlapEvents(false);
		Component->SetCanEverAffectNavigation(false);
		Component->SetCastShadow(bCastShadow);
		Component->bCastDynamicShadow = bCastShadow;
		Component->bCastStaticShadow = false;
		if (Mesh)
		{
			Component->SetStaticMesh(Mesh);
		}
	}
}

AAshYardDetails::AAshYardDetails()
{
	PrimaryActorTick.bCanEverTick = false;
	SetCanBeDamaged(false);

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	SurfaceQuery = CreateDefaultSubobject<UAshYardSurfaceComponent>(TEXT("SurfaceQuery"));
	SurfaceQuery->SetupAttachment(SceneRoot);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> MudFinder(
		TEXT("/Game/ThreePlayable/Yard/StaticMeshes/SM_AshYardMud.SM_AshYardMud"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> IronFinder(
		TEXT("/Game/ThreePlayable/Yard/StaticMeshes/SM_AshYardDrainIron.SM_AshYardDrainIron"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> StoneFinder(
		TEXT("/Game/ThreePlayable/Yard/StaticMeshes/SM_AshYardDrainStone.SM_AshYardDrainStone"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> BedFinder(
		TEXT("/Game/ThreePlayable/Yard/StaticMeshes/SM_AshYardDrainBed.SM_AshYardDrainBed"));

	MudMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("YardMud"));
	MudMesh->SetupAttachment(SceneRoot);
	ConfigureYardMesh(MudMesh, MudFinder.Succeeded() ? MudFinder.Object : nullptr, false);

	DrainIronMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DrainIron"));
	DrainIronMesh->SetupAttachment(SceneRoot);
	ConfigureYardMesh(DrainIronMesh, IronFinder.Succeeded() ? IronFinder.Object : nullptr, true);

	DrainStoneMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DrainStone"));
	DrainStoneMesh->SetupAttachment(SceneRoot);
	ConfigureYardMesh(DrainStoneMesh, StoneFinder.Succeeded() ? StoneFinder.Object : nullptr, true);

	DrainBedMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DrainBed"));
	DrainBedMesh->SetupAttachment(SceneRoot);
	ConfigureYardMesh(DrainBedMesh, BedFinder.Succeeded() ? BedFinder.Object : nullptr, false);

	Footprints = CreateDefaultSubobject<UAshYardFootprintComponent>(TEXT("Footprints"));
	Footprints->SetupAttachment(SceneRoot);
}

bool AAshYardDetails::IsMud(const FVector& WorldLocation) const
{
	return SurfaceQuery && SurfaceQuery->IsMud(WorldLocation);
}
