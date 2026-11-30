#include "AshMorningBell.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include "EngineUtils.h"

namespace
{
constexpr float AuthoredPivotX = 136.0f;
constexpr float AuthoredPivotY = -104.0f;
constexpr float AuthoredPivotZ = 300.0f;
constexpr float ClapperPivotZ = -26.0f;
const FVector LeverEyeCm(-21.2, 28.2, -7.9);
constexpr float TwoPi = 6.28318530718f;

FName LegacyTag(const TCHAR* Name)
{
	return FName(Name);
}
}

AAshMorningBell::AAshMorningBell()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;

	Pivot = CreateDefaultSubobject<USceneComponent>(TEXT("BellPivot"));
	SetRootComponent(Pivot);

	// Blender/glTF maps +Y to UE -Y.  Keep the actor transform at the authored
	// identity pose and rotate the authored local frame so its brackets point
	// toward +Y, matching the original bell mount.
	ModelRoot = CreateDefaultSubobject<USceneComponent>(TEXT("ModelRoot"));
	ModelRoot->SetupAttachment(Pivot);
	ModelRoot->SetRelativeRotation(FQuat(FVector::UpVector, FMath::DegreesToRadians(180.0)));

	Frame = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Frame"));
	Frame->SetupAttachment(ModelRoot);
	ConfigureMeshComponent(Frame, TEXT("/Game/ThreePlayable/WatchFittings/Geometry/SM_AW_SextonCorbels.SM_AW_SextonCorbels"));

	BellSwingRoot = CreateDefaultSubobject<USceneComponent>(TEXT("BellSwingRoot"));
	BellSwingRoot->SetupAttachment(ModelRoot);

	BellBody = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BellBody"));
	BellBody->SetupAttachment(BellSwingRoot);
	ConfigureMeshComponent(BellBody, TEXT("/Game/ThreePlayable/WatchFittings/Geometry/SM_AW_SextonCasting.SM_AW_SextonCasting"));

	auto* Saddle = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Bound oak headstock"));
	Saddle->SetupAttachment(BellSwingRoot);
	ConfigureMeshComponent(Saddle, TEXT("/Game/ThreePlayable/WatchFittings/Geometry/SM_AW_SextonSaddle.SM_AW_SextonSaddle"));

	ClapperRoot = CreateDefaultSubobject<USceneComponent>(TEXT("ClapperRoot"));
	ClapperRoot->SetupAttachment(BellSwingRoot);
	ClapperRoot->SetRelativeLocation(FVector(0.0f, 0.0f, ClapperPivotZ));

	Clapper = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Clapper"));
	Clapper->SetupAttachment(ClapperRoot);
	ConfigureMeshComponent(Clapper, TEXT("/Game/ThreePlayable/MorningBell/StaticMeshes/SM_AshMorningBell_Clapper.SM_AshMorningBell_Clapper"));

	RopeRoot = CreateDefaultSubobject<USceneComponent>(TEXT("RopeRoot"));
	RopeRoot->SetupAttachment(BellSwingRoot);
	RopeRoot->SetRelativeLocation(LeverEyeCm);

	PullRope = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PullRope"));
	PullRope->SetupAttachment(RopeRoot);
	ConfigureMeshComponent(PullRope, TEXT("/Game/ThreePlayable/WatchFittings/Geometry/SM_AW_SextonLine.SM_AW_SextonLine"));

	SetCanBeDamaged(false);
	SetActorEnableCollision(false);
	Tags.AddUnique(FName(TEXT("AW_MorningBell")));
}

void AAshMorningBell::ConfigureMeshComponent(UStaticMeshComponent* Component, const TCHAR* AssetPath)
{
	if (!Component)
	{
		return;
	}
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCollisionResponseToAllChannels(ECR_Ignore);
	Component->SetGenerateOverlapEvents(false);
	Component->SetCanEverAffectNavigation(false);
	Component->SetCastShadow(true);
	Component->bCastDynamicShadow = true;
	Component->bCastStaticShadow = false;
	Component->SetReceivesDecals(true);

	ConstructorHelpers::FObjectFinder<UStaticMesh> MeshFinder(AssetPath);
	if (MeshFinder.Succeeded())
	{
		Component->SetStaticMesh(MeshFinder.Object);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("ASH_MORNING_BELL missing mesh %s; run Tools/morning_bell/import_morning_bell.py"), AssetPath);
	}
}

void AAshMorningBell::BeginPlay()
{
	Super::BeginPlay();

	bClapperInstalled = bStartWithClapperInstalled;
	UpdateClapperVisibility();
	ResetToRest();

	if (bSuppressLegacyActorsOnBeginPlay && !bLegacyRestoreRequested)
	{
		SuppressLegacyBellActors();
	}
}

void AAshMorningBell::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Never re-register scene primitives while the world or renderer is tearing down.
	if (EndPlayReason==EEndPlayReason::Destroyed && GetWorld() && !GetWorld()->bIsTearingDown)
		RestoreLegacyBellActors();
	SuppressedLegacy.Reset();
	Super::EndPlay(EndPlayReason);
}

void AAshMorningBell::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const double Now = World->GetTimeSeconds();
	for (int32 Index = QueuedStrikes.Num() - 1; Index >= 0; --Index)
	{
		if (QueuedStrikes[Index].StartTimeSeconds <= Now)
		{
			FActiveStrike Active;
			Active.StartTimeSeconds = QueuedStrikes[Index].StartTimeSeconds;
			Active.Strength = QueuedStrikes[Index].Strength;
			ActiveStrikes.Add(Active);
			QueuedStrikes.RemoveAtSwap(Index, 1, EAllowShrinking::No);
		}
	}
	UpdateAnimation(Now);
	if (ActiveStrikes.IsEmpty() && QueuedStrikes.IsEmpty()) SetActorTickEnabled(false);
}

void AAshMorningBell::RingBell(float Strength)
{
	ScheduleStrike(GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0, Strength);
}

void AAshMorningBell::RingBellSequence(int32 Strikes, float IntervalSeconds, float Strength)
{
	QueuedStrikes.Reset();
	const UWorld* World = GetWorld();
	if (!World || Strikes <= 0)
	{
		return;
	}

	const double Now = World->GetTimeSeconds();
	const double Interval = FMath::Max(0.05, static_cast<double>(IntervalSeconds));
	for (int32 Index = 0; Index < FMath::Min(Strikes, 12); ++Index)
	{
		ScheduleStrike(Now + Interval * Index, Strength);
	}
}

void AAshMorningBell::ScheduleStrike(double StartTimeSeconds, float Strength)
{
	const float Clamped = FMath::Clamp(Strength, 0.0f, 2.0f);
	if (Clamped <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	FQueuedStrike Strike;
	Strike.StartTimeSeconds = StartTimeSeconds;
	Strike.Strength = Clamped;
	QueuedStrikes.Add(Strike);
	SetActorTickEnabled(true);

	if (QueuedStrikes.Num() > 16)
	{
		QueuedStrikes.RemoveAt(0, 1, EAllowShrinking::No);
	}
}

void AAshMorningBell::UpdateAnimation(double NowSeconds)
{
	const float Omega = TwoPi * FMath::Max(0.1f, SwingFrequencyHz);
	float BellDegrees = 0.0f;
	float ClapperDegrees = 0.0f;
	float RopeDegrees = 0.0f;

	for (int32 Index = ActiveStrikes.Num() - 1; Index >= 0; --Index)
	{
		const FActiveStrike& Strike = ActiveStrikes[Index];
		const double Age = NowSeconds - Strike.StartTimeSeconds;
		if (Age < 0.0)
		{
			continue;
		}
		if (Age >= SwingSettleSeconds)
		{
			ActiveStrikes.RemoveAtSwap(Index, 1, EAllowShrinking::No);
			continue;
		}

		const float AgeSeconds = static_cast<float>(Age);
		const float Envelope = FMath::Exp(-SwingDampingPerSecond * AgeSeconds);
		const float Primary = Envelope * Strike.Strength;
		const float TakeUp = FMath::SmoothStep(0.f,.13f,AgeSeconds);
		const float BellPhase = AgeSeconds * Omega;
		const float ClapperPhase = BellPhase - 1.15f;
		const float RopePhase = BellPhase - 0.38f;

		BellDegrees += MaxSwingDegrees * Primary * FMath::Sin(BellPhase);
		ClapperDegrees += ClapperSwingDegrees * Primary * TakeUp * FMath::Sin(ClapperPhase);
		RopeDegrees += RopeLagDegrees * Primary * TakeUp * FMath::Sin(RopePhase);
	}

	BellDegrees = FMath::Clamp(BellDegrees, -42.0f, 42.0f);
	ClapperDegrees = FMath::Clamp(ClapperDegrees, -30.0f, 30.0f);
	RopeDegrees = FMath::Clamp(RopeDegrees, -12.0f, 12.0f);
	LastBellAngleDegrees = BellDegrees;

	const FQuat BellRotation(FVector::ForwardVector, FMath::DegreesToRadians(BellDegrees));
	const FQuat ClapperRotation(FVector::ForwardVector, FMath::DegreesToRadians(ClapperDegrees));
	const FQuat RopeRotation(FVector::ForwardVector, FMath::DegreesToRadians(-BellDegrees - RopeDegrees));
	if (BellSwingRoot)
	{
		BellSwingRoot->SetRelativeRotation(BellRotation);
	}
	if (ClapperRoot)
	{
		ClapperRoot->SetRelativeRotation(ClapperRotation);
	}
	if (RopeRoot)
	{
		RopeRoot->SetRelativeRotation(RopeRotation);
	}
}

void AAshMorningBell::SetClapperInstalled(bool bInstalled)
{
	bClapperInstalled = bInstalled;
	UpdateClapperVisibility();
	if (!bClapperInstalled && ClapperRoot)
	{
		ClapperRoot->SetRelativeRotation(FQuat::Identity);
	}
}

void AAshMorningBell::UpdateClapperVisibility()
{
	if (Clapper)
	{
		Clapper->SetVisibility(bClapperInstalled, true);
	}
}

void AAshMorningBell::SetMorningBellCue(EAshMorningBellCue Cue, float Strength)
{
	switch (Cue)
	{
	case EAshMorningBellCue::Ring:
		RingBell(Strength);
		break;
	case EAshMorningBellCue::RingSequence:
		RingBellSequence(3, 1.25f, Strength);
		break;
	case EAshMorningBellCue::ClapperInstalled:
		SetClapperInstalled(true);
		break;
	case EAshMorningBellCue::ClapperRemoved:
		SetClapperInstalled(false);
		break;
	case EAshMorningBellCue::Reset:
		ResetToRest();
		break;
	default:
		break;
	}
}

void AAshMorningBell::NotifyMorningBellEvent(FName EventId, float Strength)
{
	const FString Id = EventId.ToString();
	if (Id == TEXT("bell") || Id == TEXT("morningBell") || Id == TEXT("morning-bell") || Id == TEXT("morning-bell-ring") || Id == TEXT("bell-ring"))
	{
		RingBell(Strength);
	}
	else if (Id == TEXT("ring") || Id == TEXT("morning-bell-sequence") || Id == TEXT("bell-sequence") || Id == TEXT("ended"))
	{
		RingBellSequence(3, 1.25f, Strength);
	}
	else if (Id == TEXT("installed") || Id == TEXT("clapper-installed") || Id == TEXT("morning-bell-installed"))
	{
		SetClapperInstalled(true);
	}
	else if (Id == TEXT("removed") || Id == TEXT("clapper-removed") || Id == TEXT("morning-bell-removed"))
	{
		SetClapperInstalled(false);
	}
	else if (Id == TEXT("reset") || Id == TEXT("morning-bell-reset"))
	{
		ResetToRest();
	}
}

void AAshMorningBell::ResetToRest()
{
	QueuedStrikes.Reset();
	ActiveStrikes.Reset();
	SetActorTickEnabled(false);
	LastBellAngleDegrees = 0.0f;
	if (BellSwingRoot)
	{
		BellSwingRoot->SetRelativeRotation(FQuat::Identity);
	}
	if (ClapperRoot)
	{
		ClapperRoot->SetRelativeRotation(FQuat::Identity);
	}
	if (RopeRoot)
	{
		RopeRoot->SetRelativeRotation(FQuat::Identity);
	}
}

void AAshMorningBell::SuppressLegacyBellActors()
{
	if (!GetWorld() || SuppressedLegacy.Num() > 0)
	{
		return;
	}

	bLegacyRestoreRequested = false;
	const TArray<FName> LegacyTags = GetLegacyBellActorTags();
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		AActor* Candidate = *It;
		if (!Candidate || Candidate == this)
		{
			continue;
		}

		bool bMatched = false;
		for (const FName& Tag : LegacyTags)
		{
			if (Candidate->ActorHasTag(Tag))
			{
				bMatched = true;
				break;
			}
		}
		if (!bMatched)
		{
			continue;
		}

		SuppressedLegacy.Add({Candidate,Candidate->IsHidden(),Candidate->GetActorEnableCollision()});
		Candidate->SetActorHiddenInGame(true);
		Candidate->SetActorEnableCollision(false);
	}

	if (SuppressedLegacy.Num() > 0)
	{
		UE_LOG(LogTemp, Display, TEXT("ASH_MORNING_BELL legacy_actors_suppressed=%d"), SuppressedLegacy.Num());
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("ASH_MORNING_BELL no legacy morning-bell actors found; check placement tags if they are still visible"));
	}
}

void AAshMorningBell::RestoreLegacyBellActors()
{
	for (const auto& Entry : SuppressedLegacy)
		if (AActor* Actor=Entry.Actor.Get(); Actor && !Actor->IsActorBeingDestroyed())
		{
			Actor->SetActorHiddenInGame(Entry.bHidden);
			Actor->SetActorEnableCollision(Entry.bCollision);
		}
	SuppressedLegacy.Reset();
	bLegacyRestoreRequested = true;
}

FVector AAshMorningBell::GetAuthoredPivotWorldCm()
{
	return FVector(AuthoredPivotX, AuthoredPivotY, AuthoredPivotZ);
}

TArray<FName> AAshMorningBell::GetLegacyBellActorTags()
{
	return {
		LegacyTag(TEXT("AW_Prop_morningBell")),
		LegacyTag(TEXT("AW_Prop_bellClapper")),
		LegacyTag(TEXT("AW_Prop_bellMount")),
	};
}
