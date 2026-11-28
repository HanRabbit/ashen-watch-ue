#include "AshMechanismGateJam.h"

#include "AshDay.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

AAshMechanismGateJam::AAshMechanismGateJam()
{
	Tags.Add(TEXT("AW_Mechanism_GateJam"));

	USceneComponent* SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SceneRoot->SetMobility(EComponentMobility::Movable);
	SetRootComponent(SceneRoot);

	DoorRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Gate Follow Root"));
	DoorRoot->SetupAttachment(SceneRoot);
	DoorRoot->SetMobility(EComponentMobility::Movable);

	TimberWedge = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Leaning Timber Wedge"));
	TimberWedge->SetupAttachment(DoorRoot);
	TimberWedge->SetMobility(EComponentMobility::Movable);
	TimberWedge->SetRelativeLocation(FVector(84.44f, 16.0f, 69.16f));
	TimberWedge->SetRelativeRotation(FRotator(28.65f, 0.0f, 0.0f));
	TimberWedge->SetRelativeScale3D(FVector(0.888889f, 1.0f, 0.813559f));
	TimberWedge->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TimberWedge->SetGenerateOverlapEvents(false);
	TimberWedge->SetCanEverAffectNavigation(false);

	IronRing = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Gate Jam Chain Ring"));
	IronRing->SetupAttachment(DoorRoot);
	IronRing->SetMobility(EComponentMobility::Movable);
	IronRing->SetRelativeLocation(FVector(152.89f, 2.0f, 89.49f));
	IronRing->SetRelativeScale3D(FVector(0.888889f, 1.0f, 0.813559f));
	IronRing->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	IronRing->SetGenerateOverlapEvents(false);
	IronRing->SetCanEverAffectNavigation(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> WedgeMesh(
		TEXT("/Game/ThreePlayable/Mechanisms/StaticMeshes/SM_AW_Mechanism_GateJamWedge.SM_AW_Mechanism_GateJamWedge"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> RingMesh(
		TEXT("/Game/ThreePlayable/Mechanisms/StaticMeshes/SM_AW_Mechanism_GateJamChain.SM_AW_Mechanism_GateJamChain"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> TimberMaterial(
		TEXT("/Game/ThreePlayable/Doors/Materials/AW_Door_Gatehouse_Oak.AW_Door_Gatehouse_Oak"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> IronMaterial(
		TEXT("/Game/ThreePlayable/Doors/Materials/AW_Door_Gate_Iron.AW_Door_Gate_Iron"));

	if (WedgeMesh.Succeeded())
	{
		TimberWedge->SetStaticMesh(WedgeMesh.Object);
	}
	if (RingMesh.Succeeded())
	{
		IronRing->SetStaticMesh(RingMesh.Object);
	}
	if (TimberMaterial.Succeeded())
	{
		TimberWedge->SetMaterial(0, TimberMaterial.Object);
	}
	if (IronMaterial.Succeeded())
	{
		IronRing->SetMaterial(0, IronMaterial.Object);
	}
}

void AAshMechanismGateJam::BeginPlay()
{
	Super::BeginPlay();
	ResolveDoorActor();
	UpdateDoorFollow();
	TimberWedge->SetVisibility(!bGateRepaired, true);
	IronRing->SetVisibility(!bGateRepaired, true);
}

void AAshMechanismGateJam::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateDoorFollow();
	TimberWedge->SetVisibility(!bGateRepaired, true);
	IronRing->SetVisibility(!bGateRepaired, true);
}

void AAshMechanismGateJam::ApplyGateState(const bool bInRepaired)
{
	bGateRepaired = bInRepaired;
}

void AAshMechanismGateJam::SetGateRepaired(const bool bInRepaired)
{
	bGateRepaired = bInRepaired;
}

void AAshMechanismGateJam::SetDoorActorTag(const FName InDoorActorTag)
{
	DoorActorTag = InDoorActorTag;
	DoorActor.Reset();
	ResolveDoorActor();
}

void AAshMechanismGateJam::SyncFromDayState(const Ashen::FDayState& DayState)
{
	bGateRepaired = DayState.Repairs.Gate;
}

AActor* AAshMechanismGateJam::ResolveDoorActor()
{
	if (DoorActor.IsValid())
	{
		return DoorActor.Get();
	}
	DoorActor = FindFirstTaggedActor(DoorActorTag);
	return DoorActor.Get();
}

void AAshMechanismGateJam::UpdateDoorFollow()
{
	if (!DoorRoot)
	{
		return;
	}
	if (!bFollowDoorActor)
	{
		DoorRoot->SetRelativeTransform(FTransform::Identity);
		return;
	}
	if (const AActor* Door = ResolveDoorActor())
	{
		DoorRoot->SetWorldTransform(Door->GetActorTransform());
	}
}
