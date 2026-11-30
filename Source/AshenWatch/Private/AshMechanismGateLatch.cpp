#include "AshMechanismGateLatch.h"

#include "AshDay.h"
#include "AshThresholdCraft.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

AAshMechanismGateLatch::AAshMechanismGateLatch()
{
	Tags.Add(TEXT("AW_Mechanism_GatehouseBolt"));

	USceneComponent* SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SceneRoot->SetMobility(EComponentMobility::Movable);
	SetRootComponent(SceneRoot);

	DoorRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Door Follow Root"));
	DoorRoot->SetupAttachment(SceneRoot);
	DoorRoot->SetMobility(EComponentMobility::Movable);

	BoltBar = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Sliding Bolt"));
	BoltBar->SetupAttachment(DoorRoot);
	BoltBar->SetMobility(EComponentMobility::Movable);
	BoltBar->SetRelativeLocation(FVector(105.0f, 7.5f, 125.0f));
	BoltBar->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BoltBar->SetGenerateOverlapEvents(false);
	BoltBar->SetCanEverAffectNavigation(false);

	FixedBracket = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Fixed Bracket"));
	FixedBracket->SetupAttachment(DoorRoot);
	FixedBracket->SetMobility(EComponentMobility::Movable);
	FixedBracket->SetRelativeLocation(FVector(85.0f, 7.5f, 125.0f));
	FixedBracket->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FixedBracket->SetGenerateOverlapEvents(false);
	FixedBracket->SetCanEverAffectNavigation(false);

	MovingBracket = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Repair Bracket"));
	MovingBracket->SetupAttachment(DoorRoot);
	MovingBracket->SetMobility(EComponentMobility::Movable);
	MovingBracket->SetRelativeLocation(FVector(140.0f, 7.5f, 117.0f));
	MovingBracket->SetRelativeRotation(FRotator(28.65f, 0.0f, 0.0f));
	MovingBracket->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MovingBracket->SetGenerateOverlapEvents(false);
	MovingBracket->SetCanEverAffectNavigation(false);

	BoltKnob = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Bolt Pull Knob"));
	BoltKnob->SetupAttachment(DoorRoot);
	BoltKnob->SetMobility(EComponentMobility::Movable);
	BoltKnob->SetRelativeLocation(FVector(70.0f, 12.0f, 125.0f));
	BoltKnob->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BoltKnob->SetGenerateOverlapEvents(false);
	BoltKnob->SetCanEverAffectNavigation(false);

	Keeper = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Jamb Keeper"));
	Keeper->SetupAttachment(SceneRoot);
	Keeper->SetMobility(EComponentMobility::Movable);
	Keeper->SetRelativeLocation(FVector(168.0f, -18.0f, 125.0f));
	Keeper->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Keeper->SetGenerateOverlapEvents(false);
	Keeper->SetCanEverAffectNavigation(false);

	DoorRing = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Door Pull Ring"));
	DoorRing->SetupAttachment(DoorRoot);
	DoorRing->SetMobility(EComponentMobility::Movable);
	DoorRing->SetRelativeLocation(FVector(135.0f, -6.0f, 110.0f));
	DoorRing->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DoorRing->SetGenerateOverlapEvents(false);
	DoorRing->SetCanEverAffectNavigation(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> BarMesh(
		TEXT("/Game/ThreePlayable/Mechanisms/StaticMeshes/SM_AW_Mechanism_GatehouseBoltBar.SM_AW_Mechanism_GatehouseBoltBar"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> BracketMesh(
		TEXT("/Game/ThreePlayable/Mechanisms/StaticMeshes/SM_AW_Mechanism_GatehouseBoltBracket.SM_AW_Mechanism_GatehouseBoltBracket"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> KnobMesh(
		TEXT("/Game/ThreePlayable/Mechanisms/StaticMeshes/SM_AW_Mechanism_GatehouseBoltKnob.SM_AW_Mechanism_GatehouseBoltKnob"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> KeeperMesh(
		TEXT("/Game/ThreePlayable/Mechanisms/StaticMeshes/SM_AW_Mechanism_GatehouseBoltKeeper.SM_AW_Mechanism_GatehouseBoltKeeper"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> RingMesh(
		TEXT("/Game/ThreePlayable/Mechanisms/StaticMeshes/SM_AW_Mechanism_DoorRing.SM_AW_Mechanism_DoorRing"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> IronMaterial(
		TEXT("/Game/ThreePlayable/Doors/Materials/AW_Door_Gatehouse_Iron.AW_Door_Gatehouse_Iron"));

	if (BarMesh.Succeeded())
	{
		BoltBar->SetStaticMesh(BarMesh.Object);
	}
	if (BracketMesh.Succeeded())
	{
		FixedBracket->SetStaticMesh(BracketMesh.Object);
		MovingBracket->SetStaticMesh(BracketMesh.Object);
	}
	if (KnobMesh.Succeeded())
	{
		BoltKnob->SetStaticMesh(KnobMesh.Object);
	}
	if (KeeperMesh.Succeeded())
	{
		Keeper->SetStaticMesh(KeeperMesh.Object);
	}
	if (RingMesh.Succeeded())
	{
		DoorRing->SetStaticMesh(RingMesh.Object);
	}
	if (IronMaterial.Succeeded())
	{
		for (UStaticMeshComponent* Component : {BoltBar.Get(), FixedBracket.Get(), MovingBracket.Get(), BoltKnob.Get(), Keeper.Get(), DoorRing.Get()})
		{
			Component->SetMaterial(0, IronMaterial.Object);
		}
	}
}

void AAshMechanismGateLatch::BeginPlay()
{
	Super::BeginPlay();
	UpdateDoorFollow();
	if (const AActor* Door = ResolveDoorActor(); bFollowDoorActor && Door && Keeper->GetStaticMesh()
		&& Door->GetActorLocation().Equals(AshThreshold::GatehouseHinge, .25))
	{
		// The strike plate seats on the inner reveal, level with the refitted sliding bolt.
		Keeper->SetWorldLocationAndRotation(FVector(79, -17.5, 119.25), FRotator::ZeroRotator);
		if (bHideLegacyOnBeginPlay)
		{
			HideTaggedActors({FName(TEXT("AW_Prop_gatehouseKeeper"))}, true);
		}
	}
	UpdateBolt(0.0f);
}

void AAshMechanismGateLatch::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateDoorFollow();
	UpdateBolt(DeltaSeconds);
}

void AAshMechanismGateLatch::ApplyBoltState(const bool bInRepaired, const bool bInBolted)
{
	bBoltRepaired = bInRepaired;
	bBolted = bInBolted;
}

void AAshMechanismGateLatch::SetBoltRepaired(const bool bInRepaired)
{
	bBoltRepaired = bInRepaired;
}

void AAshMechanismGateLatch::SetBolted(const bool bInBolted)
{
	bBolted = bInBolted;
}

void AAshMechanismGateLatch::SetDoorActorTag(const FName InDoorActorTag)
{
	DoorActorTag = InDoorActorTag;
	DoorActor.Reset();
	ResolveDoorActor();
}

void AAshMechanismGateLatch::SyncFromDayState(const Ashen::FDayState& DayState)
{
	bBoltRepaired = DayState.Repairs.Bolt;
	bBolted = DayState.Bolted;
}

AActor* AAshMechanismGateLatch::ResolveDoorActor()
{
	if (DoorActor.IsValid())
	{
		return DoorActor.Get();
	}
	DoorActor = FindFirstTaggedActor(DoorActorTag);
	return DoorActor.Get();
}

void AAshMechanismGateLatch::UpdateDoorFollow()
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

void AAshMechanismGateLatch::UpdateBolt(const float DeltaSeconds)
{
	const float Target = bBoltRepaired && bBolted ? 1.0f : 0.0f;
	BoltBlend = FMath::FInterpTo(BoltBlend, Target, DeltaSeconds, 8.0f);
	if (FMath::Abs(BoltBlend - Target) < 0.001f)
	{
		BoltBlend = Target;
	}

	BoltBar->SetVisibility(bBoltRepaired, true);
	BoltKnob->SetVisibility(bBoltRepaired, true);
	BoltBar->SetRelativeLocation(FVector(105.0f + 40.0f * BoltBlend, 7.5f, 125.0f));
	BoltKnob->SetRelativeLocation(FVector(70.0f + 40.0f * BoltBlend, 12.0f, 125.0f));

	MovingBracket->SetRelativeLocation(FVector(140.0f, 7.5f, bBoltRepaired ? 125.0f : 117.0f));
	MovingBracket->SetRelativeRotation(bBoltRepaired ? FRotator::ZeroRotator : FRotator(28.65f, 0.0f, 0.0f));
}
