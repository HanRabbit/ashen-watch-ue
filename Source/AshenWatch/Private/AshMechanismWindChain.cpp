#include "AshMechanismWindChain.h"

#include "AshDay.h"
#include "AshWindChain.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
constexpr int32 AuthoredLinkCount = 15;
constexpr float AuthoredPitchCm = 7.3f;
const FVector StartPointCm(-26.0f, 11.5f, 237.0f);
const FVector HookPointCm(28.0f, 13.0f, 162.0f);
const FVector ControlPointXZCm(-26.0f, 16.0f, 0.0f);

FVector QuadraticBezier(const FVector& A, const FVector& B, const FVector& C, const float T)
{
	const float U = 1.0f - T;
	return A * (U * U) + B * (2.0f * U * T) + C * (T * T);
}

float PolylineLength(const TArray<FVector>& Points)
{
	float Length = 0.0f;
	for (int32 Index = 1; Index < Points.Num(); ++Index)
	{
		Length += FVector::Dist(Points[Index - 1], Points[Index]);
	}
	return Length;
}
}

AAshMechanismWindChain::AAshMechanismWindChain()
{
	Tags.Add(TEXT("AW_Mechanism_WindChain"));

	USceneComponent* SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SceneRoot->SetMobility(EComponentMobility::Movable);
	SetRootComponent(SceneRoot);

	LinkInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("15 Iron Links"));
	LinkInstances->SetupAttachment(SceneRoot);
	LinkInstances->SetMobility(EComponentMobility::Movable);
	LinkInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LinkInstances->SetGenerateOverlapEvents(false);
	LinkInstances->SetCanEverAffectNavigation(false);
	LinkInstances->SetCastShadow(true);
	LinkInstances->bCastDynamicShadow = true;

	Fittings = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Wall Fittings"));
	Fittings->SetupAttachment(SceneRoot);
	Fittings->SetMobility(EComponentMobility::Movable);
	Fittings->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Fittings->SetGenerateOverlapEvents(false);
	Fittings->SetCanEverAffectNavigation(false);
	Fittings->SetCastShadow(true);

	ImpactScars = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Stone Impact Scars"));
	ImpactScars->SetupAttachment(SceneRoot);
	ImpactScars->SetMobility(EComponentMobility::Movable);
	ImpactScars->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ImpactScars->SetGenerateOverlapEvents(false);
	ImpactScars->SetCanEverAffectNavigation(false);
	ImpactScars->SetCastShadow(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> LinkMesh(
		TEXT("/Game/ThreePlayable/Mechanisms/StaticMeshes/SM_AW_Mechanism_WindChainLink.SM_AW_Mechanism_WindChainLink"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> FittingsMesh(
		TEXT("/Game/ThreePlayable/Mechanisms/StaticMeshes/SM_AW_Mechanism_WindChainFittings.SM_AW_Mechanism_WindChainFittings"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ScarsMesh(
		TEXT("/Game/ThreePlayable/Mechanisms/StaticMeshes/SM_AW_Mechanism_WindChainScars.SM_AW_Mechanism_WindChainScars"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> IronMaterial(
		TEXT("/Game/ThreePlayable/Mechanisms/Materials/M_AW_Mechanism_ChainIron.M_AW_Mechanism_ChainIron"));

	if (LinkMesh.Succeeded())
	{
		LinkInstances->SetStaticMesh(LinkMesh.Object);
	}
	if (FittingsMesh.Succeeded())
	{
		Fittings->SetStaticMesh(FittingsMesh.Object);
	}
	if (ScarsMesh.Succeeded())
	{
		ImpactScars->SetStaticMesh(ScarsMesh.Object);
	}
	if (IronMaterial.Succeeded())
	{
		LinkInstances->SetMaterial(0, IronMaterial.Object);
		Fittings->SetMaterial(0, IronMaterial.Object);
	}

	LinkCount = AuthoredLinkCount;
	LinkPitchCm = AuthoredPitchCm;
	SetActorHiddenInGame(true);
}

void AAshMechanismWindChain::BeginPlay()
{
	Super::BeginPlay();

	if (LinkInstances)
	{
		LinkInstances->ClearInstances();
		for (int32 Index = 0; Index < LinkCount; ++Index)
		{
			LinkInstances->AddInstance(FTransform::Identity, false);
		}
	}
	RebuildChainPoints();
	SetChainVisible(bWindActive);
	UpdateChainPose(0.0f);
}

void AAshMechanismWindChain::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateChainPose(DeltaSeconds);
}

FVector AAshMechanismWindChain::GetAuthoredWallOrigin()
{
	const double WallZ = Ashen::WindSourceZ + 0.18;
	return FVector(Ashen::WindStandX * 100.0, -WallZ * 100.0, 0.0);
}

void AAshMechanismWindChain::ApplyWindChainState(const bool bInActive, const bool bInHooked)
{
	bWindActive = bInActive;
	bWindHooked = bInHooked;
	SetChainVisible(bWindActive);
}

void AAshMechanismWindChain::SetWindChainActive(const bool bInActive)
{
	bWindActive = bInActive;
	SetChainVisible(bWindActive);
}

void AAshMechanismWindChain::SetWindChainHooked(const bool bInHooked)
{
	bWindHooked = bInHooked;
}

void AAshMechanismWindChain::StrikeWindChain(const float Strength)
{
	if (!bWindActive || !GetWorld())
	{
		return;
	}
	const float EffectiveStrength = FMath::Clamp(Strength, 0.0f, 1.0f) * (bWindHooked ? 0.16f : 1.0f);
	StrikeStartTime = GetWorld()->GetTimeSeconds();
	StrikeStrength = FMath::Max(StrikeStrength * 0.25f, EffectiveStrength);
}

void AAshMechanismWindChain::PlayWindChainCue(const EAshMechanismWindCue Cue, const float Strength)
{
	switch (Cue)
	{
	case EAshMechanismWindCue::Gust:
		StrikeWindChain(FMath::Clamp(Strength, 0.0f, 1.0f) * 0.28f);
		break;
	case EAshMechanismWindCue::Rattle:
		StrikeWindChain(FMath::Clamp(Strength, 0.0f, 1.0f));
		break;
	case EAshMechanismWindCue::Hook:
		StrikeWindChain(FMath::Clamp(Strength, 0.0f, 1.0f) * 0.12f);
		break;
	}
}

void AAshMechanismWindChain::NotifyWindChainEvent(const FName EventId, const float Strength)
{
	// Event drain can precede the first visual tick. Hydrate Active/Hooked once
	// so a same-frame rattle is not dropped while the chain is still hidden.
	if (!bHasObservedDay)
	{
		RefreshFromDayState();
	}

	if (EventId == FName(TEXT("wind-chain-rattle")))
	{
		PlayWindChainCue(EAshMechanismWindCue::Rattle, Strength);
	}
	else if (EventId == FName(TEXT("wind-chain-gust")))
	{
		PlayWindChainCue(EAshMechanismWindCue::Gust, Strength);
	}
	else if (EventId == FName(TEXT("wind-chain-hook")))
	{
		PlayWindChainCue(EAshMechanismWindCue::Hook, Strength);
	}
}

void AAshMechanismWindChain::SetAutoPlayStateCues(const bool bInEnabled)
{
	bAutoPlayStateCues = bInEnabled;
}

void AAshMechanismWindChain::SyncFromDayState(const Ashen::FDayState& DayState)
{
	const bool bNextActive = DayState.WindChain.Active;
	const bool bNextHooked = DayState.WindChain.Hooked;
	const bool bOmen = DayState.WindChain.Omen;
	const uint8 NextNight = static_cast<uint8>(DayState.WindChain.Night);

	bWindActive = bNextActive;
	bWindHooked = bNextHooked;

	if (!bHasObservedDay)
	{
		HookBlend = bWindHooked ? 1.0f : 0.0f;
		bHasObservedDay = true;
	}
	else if (bAutoPlayStateCues)
	{
		if (bOmen && !bLastOmen)
		{
			PlayWindChainCue(bWindHooked ? EAshMechanismWindCue::Gust : EAshMechanismWindCue::Rattle, 0.7f);
		}
		if (NextNight != LastNight)
		{
			if (NextNight == static_cast<uint8>(Ashen::EWindResult::Rattled))
			{
				PlayWindChainCue(EAshMechanismWindCue::Rattle, 1.0f);
			}
			else if (NextNight == static_cast<uint8>(Ashen::EWindResult::Muffled))
			{
				PlayWindChainCue(EAshMechanismWindCue::Gust, 0.40f);
			}
		}
	}

	bLastOmen = bOmen;
	LastNight = NextNight;
	SetChainVisible(bWindActive);
}

void AAshMechanismWindChain::RebuildChainPoints()
{
	const int32 SafeLinkCount = FMath::Max(1, LinkCount);
	const float TargetLength = SafeLinkCount * LinkPitchCm;

	FreePoints.SetNum(SafeLinkCount + 1);
	for (int32 Index = 0; Index <= SafeLinkCount; ++Index)
	{
		const float T = static_cast<float>(Index) / static_cast<float>(SafeLinkCount);
		FreePoints[Index] = FVector(
			StartPointCm.X,
			StartPointCm.Y - 5.6f * T,
			StartPointCm.Z - TargetLength * T);
	}

	// Match the original authoring solve: search the Bezier control height until
	// the gathered curve length exactly consumes the 15-link iron length.
	auto SampleCurve = [](const float ControlZ, TArray<FVector>& OutSamples)
	{
		OutSamples.Reset(513);
		const FVector Control = FVector(ControlPointXZCm.X, ControlPointXZCm.Y, ControlZ);
		for (int32 Index = 0; Index <= 512; ++Index)
		{
			const float T = static_cast<float>(Index) / 512.0f;
			OutSamples.Add(QuadraticBezier(StartPointCm, Control, HookPointCm, T));
		}
	};

	TArray<FVector> Samples;
	float Low = 80.0f;
	float High = HookPointCm.Z;
	for (int32 Iteration = 0; Iteration < 20; ++Iteration)
	{
		const float Mid = (Low + High) * 0.5f;
		SampleCurve(Mid, Samples);
		if (PolylineLength(Samples) > TargetLength)
		{
			Low = Mid;
		}
		else
		{
			High = Mid;
		}
	}

	SampleCurve((Low + High) * 0.5f, Samples);
	TArray<float> Cumulative;
	Cumulative.SetNumUninitialized(Samples.Num());
	Cumulative[0] = 0.0f;
	for (int32 Index = 1; Index < Samples.Num(); ++Index)
	{
		Cumulative[Index] = Cumulative[Index - 1] + FVector::Dist(Samples[Index - 1], Samples[Index]);
	}

	HangingPoints.SetNum(SafeLinkCount + 1);
	int32 Segment = 0;
	for (int32 Index = 0; Index <= SafeLinkCount; ++Index)
	{
		const float Distance = TargetLength * static_cast<float>(Index) / static_cast<float>(SafeLinkCount);
		while (Segment + 1 < Cumulative.Num() - 1 && Cumulative[Segment + 1] < Distance)
		{
			++Segment;
		}
		const float SegmentLength = FMath::Max(Cumulative[Segment + 1] - Cumulative[Segment], KINDA_SMALL_NUMBER);
		const float Alpha = FMath::Clamp((Distance - Cumulative[Segment]) / SegmentLength, 0.0f, 1.0f);
		HangingPoints[Index] = FMath::Lerp(Samples[Segment], Samples[Segment + 1], Alpha);
	}
}

void AAshMechanismWindChain::UpdateChainPose(const float DeltaSeconds)
{
	if (!bWindActive)
	{
		SetChainVisible(false);
		return;
	}

	SetChainVisible(true);
	if (FreePoints.Num() != LinkCount + 1 || HangingPoints.Num() != LinkCount + 1)
	{
		RebuildChainPoints();
	}

	HookBlend = FMath::FInterpTo(HookBlend, bWindHooked ? 1.0f : 0.0f, DeltaSeconds, HookBlendRate);
	if (FMath::Abs(HookBlend - (bWindHooked ? 1.0f : 0.0f)) < 0.001f)
	{
		HookBlend = bWindHooked ? 1.0f : 0.0f;
	}

	float Swing = 0.0f;
	if (GetWorld() && !bWindHooked)
	{
		const double Age = GetWorld()->GetTimeSeconds() - StrikeStartTime;
		if (Age >= 0.0 && Age < StrikeDurationSeconds)
		{
			const float Envelope = FMath::Exp(-2.5f * static_cast<float>(Age));
			Swing = FMath::Sin(static_cast<float>(Age) * 11.5f) * Envelope * StrikeStrength;
		}
	}

	TArray<FVector> PosedPoints;
	PosedPoints.SetNumUninitialized(LinkCount + 1);
	for (int32 Index = 0; Index <= LinkCount; ++Index)
	{
		const float T = static_cast<float>(Index) / static_cast<float>(FMath::Max(1, LinkCount));
		FVector Point = FMath::Lerp(FreePoints[Index], HangingPoints[Index], HookBlend);
		Point.X += 14.5f * T * Swing;
		Point.Y += 8.5f * T * FMath::Abs(Swing);
		Point.Z += 1.2f * T * Swing * Swing;
		PosedPoints[Index] = Point;
	}

	for (int32 Index = 0; Index < LinkCount; ++Index)
	{
		const FVector A = PosedPoints[Index];
		const FVector B = PosedPoints[Index + 1];
		const FVector Tangent = (B - A).GetSafeNormal();
		const FQuat Align = FQuat::FindBetweenNormals(FVector::YAxisVector, Tangent.IsNearlyZero() ? -FVector::UpVector : Tangent);
		const float TwistAngle = 0.2f + (Index % 2) * 1.52f + 0.13f * FMath::Sin(Index * 1.9f);
		const FQuat Twist(Tangent.IsNearlyZero() ? FVector::YAxisVector : Tangent, TwistAngle);
		const FTransform LinkTransform(Twist * Align, (A + B) * 0.5f, FVector::OneVector);
		LinkInstances->UpdateInstanceTransform(Index, LinkTransform, false, true, false);
	}

	LinkInstances->MarkRenderStateDirty();
}

void AAshMechanismWindChain::SetChainVisible(const bool bVisible)
{
	if (LinkInstances)
	{
		LinkInstances->SetVisibility(bVisible, true);
	}
	if (Fittings)
	{
		Fittings->SetVisibility(bVisible, true);
	}
	if (ImpactScars)
	{
		ImpactScars->SetVisibility(bVisible, true);
	}
	SetActorHiddenInGame(!bVisible);
}
