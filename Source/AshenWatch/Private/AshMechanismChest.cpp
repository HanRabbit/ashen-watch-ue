#include "AshMechanismChest.h"

#include "AshDay.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

AAshMechanismChest::AAshMechanismChest()
{
	Tags.Add(TEXT("AW_Mechanism_Chest"));
	LegacyActorTags.Add(TEXT("AW_Prop_altarChest"));
	LegacyActorTags.Add(TEXT("AW_Prop_chestLock"));
	LegacyActorTags.Add(TEXT("AW_Prop_chestClapper"));

	USceneComponent* SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SceneRoot->SetMobility(EComponentMobility::Movable);
	SetRootComponent(SceneRoot);

	ChestBase = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Chest Base"));
	ChestBase->SetupAttachment(SceneRoot);
	ChestBase->SetMobility(EComponentMobility::Movable);
	ChestBase->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ChestBase->SetGenerateOverlapEvents(false);
	ChestBase->SetCanEverAffectNavigation(false);
	ChestBase->SetCastShadow(true);

	LidPivot = CreateDefaultSubobject<USceneComponent>(TEXT("Lid Hinge"));
	LidPivot->SetupAttachment(SceneRoot);
	LidPivot->SetMobility(EComponentMobility::Movable);
	// Source chest back-edge hinge after the 0.75 loadProp fit.
	LidPivot->SetRelativeLocation(FVector(0.0f, -19.283f, 31.538f));

	ChestLid = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Chest Lid"));
	ChestLid->SetupAttachment(LidPivot);
	ChestLid->SetMobility(EComponentMobility::Movable);
	ChestLid->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ChestLid->SetGenerateOverlapEvents(false);
	ChestLid->SetCanEverAffectNavigation(false);
	ChestLid->SetCastShadow(true);

	ChestLock = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Chest Lock"));
	ChestLock->SetupAttachment(SceneRoot);
	ChestLock->SetMobility(EComponentMobility::Movable);
	ChestLock->SetRelativeLocation(FVector(0.0f, 20.0f, 24.0f));
	ChestLock->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ChestLock->SetGenerateOverlapEvents(false);
	ChestLock->SetCanEverAffectNavigation(false);

	ChestClapper = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Chest Relic Clapper Preview"));
	ChestClapper->SetupAttachment(SceneRoot);
	ChestClapper->SetMobility(EComponentMobility::Movable);
	ChestClapper->SetRelativeLocation(FVector(4.0f, 4.0f, 34.0f));
	ChestClapper->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ChestClapper->SetGenerateOverlapEvents(false);
	ChestClapper->SetCanEverAffectNavigation(false);

	RelicGlow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Unlocked Relic Glow"));
	RelicGlow->SetupAttachment(SceneRoot);
	RelicGlow->SetMobility(EComponentMobility::Movable);
	RelicGlow->SetRelativeLocation(FVector(0.0f, 8.0f, 34.0f));
	RelicGlow->SetLightColor(FLinearColor(0.48f, 0.60f, 0.78f));
	RelicGlow->SetAttenuationRadius(135.0f);
	RelicGlow->SetIntensity(3.5f);
	RelicGlow->SetCastShadows(false);
	RelicGlow->SetVisibility(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> BaseMesh(
		TEXT("/Game/ThreePlayable/Mechanisms/StaticMeshes/SM_AW_Mechanism_ChestBase.SM_AW_Mechanism_ChestBase"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> LidMesh(
		TEXT("/Game/ThreePlayable/Mechanisms/StaticMeshes/SM_AW_Mechanism_ChestLid.SM_AW_Mechanism_ChestLid"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> LockMesh(
		TEXT("/Game/ThreePlayable/Mechanisms/StaticMeshes/SM_AW_Mechanism_ChestLock.SM_AW_Mechanism_ChestLock"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ClapperMesh(
		TEXT("/Game/ThreePlayable/Mechanisms/StaticMeshes/SM_AW_Mechanism_ChestClapper.SM_AW_Mechanism_ChestClapper"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ChestMaterial(
		TEXT("/Game/ThreePlayable/DayProps/Materials/AW_Prop_altarChest_0.AW_Prop_altarChest_0"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> LockMaterial(
		TEXT("/Game/ThreePlayable/DayProps/Materials/AW_Prop_chestLock_0.AW_Prop_chestLock_0"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ClapperMaterial(
		TEXT("/Game/ThreePlayable/DayProps/Materials/AW_Prop_chestClapper_0.AW_Prop_chestClapper_0"));

	if (BaseMesh.Succeeded())
	{
		ChestBase->SetStaticMesh(BaseMesh.Object);
	}
	if (LidMesh.Succeeded())
	{
		ChestLid->SetStaticMesh(LidMesh.Object);
	}
	if (LockMesh.Succeeded())
	{
		ChestLock->SetStaticMesh(LockMesh.Object);
	}
	if (ClapperMesh.Succeeded())
	{
		ChestClapper->SetStaticMesh(ClapperMesh.Object);
	}
	if (ChestMaterial.Succeeded())
	{
		ChestBase->SetMaterial(0, ChestMaterial.Object);
		ChestLid->SetMaterial(0, ChestMaterial.Object);
	}
	if (LockMaterial.Succeeded())
	{
		ChestLock->SetMaterial(0, LockMaterial.Object);
	}
	if (ClapperMaterial.Succeeded())
	{
		ChestClapper->SetMaterial(0, ClapperMaterial.Object);
	}
}

void AAshMechanismChest::BeginPlay()
{
	Super::BeginPlay();
	UpdateChestVisuals(0.0f);
}

void AAshMechanismChest::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateChestVisuals(DeltaSeconds);
}

FVector AAshMechanismChest::GetAuthoredWorldLocation()
{
	return FVector(2910.0f, -1650.0f, 155.0f);
}

FRotator AAshMechanismChest::GetAuthoredWorldRotation()
{
	return FRotator(0.0f, 90.0f, 0.0f);
}

void AAshMechanismChest::ApplyChestState(const bool bInUnlocked, const bool bInTaken)
{
	bChestUnlocked = bInUnlocked;
	bChestTaken = bInTaken;
}

void AAshMechanismChest::SetChestUnlocked(const bool bInUnlocked)
{
	bChestUnlocked = bInUnlocked;
}

void AAshMechanismChest::SetChestTaken(const bool bInTaken)
{
	bChestTaken = bInTaken;
}

void AAshMechanismChest::OpenChest()
{
	bChestTaken = true;
}

void AAshMechanismChest::CloseChest()
{
	bChestTaken = false;
}

void AAshMechanismChest::SyncFromDayState(const Ashen::FDayState& DayState)
{
	bChestUnlocked = DayState.Phase == Ashen::EDayPhase::Night || DayState.Phase == Ashen::EDayPhase::Dawn;
	bChestTaken = DayState.ChestTaken;
}

void AAshMechanismChest::UpdateChestVisuals(const float DeltaSeconds)
{
	const float TargetAngle = bChestTaken ? LidOpenAngleDegrees : (bChestUnlocked ? LidAjarAngleDegrees : 0.0f);
	CurrentLidAngleDegrees = FMath::FInterpTo(CurrentLidAngleDegrees, TargetAngle, DeltaSeconds, LidBlendRate);
	if (FMath::Abs(CurrentLidAngleDegrees - TargetAngle) < 0.01f)
	{
		CurrentLidAngleDegrees = TargetAngle;
	}
	if (LidPivot)
	{
		LidPivot->SetRelativeRotation(FRotator(0.0f, 0.0f, CurrentLidAngleDegrees));
	}

	const bool bShowLock = !bChestUnlocked && !bChestTaken;
	const bool bShowRelic = bChestUnlocked && !bChestTaken;
	if (ChestLock)
	{
		ChestLock->SetVisibility(bShowLock, true);
	}
	if (ChestClapper)
	{
		ChestClapper->SetVisibility(bShowRelic, true);
	}
	if (RelicGlow)
	{
		RelicGlow->SetVisibility(bShowRelic, true);
		if (bShowRelic && GetWorld())
		{
			const float Pulse = 3.2f + 0.7f * FMath::Sin(GetWorld()->GetTimeSeconds() * 2.0f);
			RelicGlow->SetIntensity(Pulse);
		}
	}
}
