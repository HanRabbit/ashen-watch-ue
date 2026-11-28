#include "AshYardFootprintComponent.h"

#include "AshYardSurfaceComponent.h"
#include "Components/DecalComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

UAshYardFootprintComponent::UAshYardFootprintComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> FootprintFinder(
		TEXT("/Game/ThreePlayable/Yard/Materials/M_AshYardFootprint.M_AshYardFootprint"));
	if (FootprintFinder.Succeeded())
	{
		FootprintMaterial = FootprintFinder.Object;
	}
}

void UAshYardFootprintComponent::BeginPlay()
{
	Super::BeginPlay();
	CacheSurfaceQuery();
	EnsurePool();
}

void UAshYardFootprintComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearFootprints();
	Super::EndPlay(EndPlayReason);
}

void UAshYardFootprintComponent::CacheSurfaceQuery()
{
	if (AActor* Owner = GetOwner())
	{
		SurfaceQuery = Owner->FindComponentByClass<UAshYardSurfaceComponent>();
	}
}

bool UAshYardFootprintComponent::IsMud(const FVector& WorldLocation) const
{
	if (SurfaceQuery)
	{
		return SurfaceQuery->IsMud(WorldLocation);
	}
	return UAshYardSurfaceComponent::IsMudAtWorld(WorldLocation);
}

void UAshYardFootprintComponent::EnsurePool()
{
	if (bPoolReady)
	{
		return;
	}
	bPoolReady = true;
	if (!FootprintMaterial)
	{
		UE_LOG(LogTemp, Warning, TEXT("AshYardFootprint: missing /Game/ThreePlayable/Yard/Materials/M_AshYardFootprint."));
		return;
	}

	const int32 Count = FMath::Clamp(PoolSize, 0, 96);
	Decals.Reserve(Count);
	DecalMaterials.Reserve(Count);
	Ages.SetNumZeroed(Count);
	Lifetimes.SetNumZeroed(Count);
	Active.SetNumZeroed(Count);

	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World)
	{
		return;
	}

	for (int32 Index = 0; Index < Count; ++Index)
	{
		UDecalComponent* Decal = NewObject<UDecalComponent>(this, NAME_None, RF_Transient);
		if (!Decal)
		{
			continue;
		}
		Owner->AddInstanceComponent(Decal);
		Decal->SetupAttachment(this);
		Decal->RegisterComponent();
		Decal->SetMobility(EComponentMobility::Movable);
		Decal->SetCanEverAffectNavigation(false);
		Decal->SetVisibility(false, true);
		Decal->SetHiddenInGame(true);
		Decal->DecalSize = DecalSizeCm;
		Decal->SetFadeScreenSize(0.0005f);
		Decal->SetSortOrder(Index % 8);

		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(FootprintMaterial, Decal);
		if (!Material)
		{
			continue;
		}
		Decal->SetDecalMaterial(Material);
		Decals.Add(Decal);
		DecalMaterials.Add(Material);
	}
}

int32 UAshYardFootprintComponent::AllocateSlot()
{
	if (Decals.IsEmpty())
	{
		return INDEX_NONE;
	}
	for (int32 Offset = 0; Offset < Decals.Num(); ++Offset)
	{
		const int32 Index = (Cursor + Offset) % Decals.Num();
		if (!Active[Index])
		{
			Cursor = (Index + 1) % Decals.Num();
			return Index;
		}
	}
	const int32 Index = Cursor;
	Cursor = (Cursor + 1) % Decals.Num();
	return Index;
}

void UAshYardFootprintComponent::ApplyOpacity(const int32 Slot, const float Opacity)
{
	if (DecalMaterials.IsValidIndex(Slot) && DecalMaterials[Slot])
	{
		DecalMaterials[Slot]->SetScalarParameterValue(TEXT("FootprintOpacity"), FMath::Clamp(Opacity, 0.0f, 1.0f));
	}
}

bool UAshYardFootprintComponent::SpawnFootprint(
	const FVector& WorldLocation,
	const float ForwardYawDegrees,
	const float Strength,
	const bool bLeftFoot)
{
	EnsurePool();
	if (!IsMud(WorldLocation) || Decals.IsEmpty())
	{
		return false;
	}

	const int32 Slot = AllocateSlot();
	if (Slot == INDEX_NONE)
	{
		return false;
	}

	FVector SurfaceLocation = WorldLocation;
	if (UWorld* World = GetWorld())
	{
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(AshYardFootprint), false, GetOwner());
		const FVector Start = WorldLocation + FVector(0.0, 0.0, FloorTraceAboveCm);
		const FVector End = WorldLocation - FVector(0.0, 0.0, FloorTraceBelowCm);
		if (World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
		{
			SurfaceLocation = Hit.ImpactPoint;
		}
	}

	UDecalComponent* Decal = Decals[Slot];
	Decal->SetWorldLocation(SurfaceLocation + FVector(0.0, 0.0, SurfaceOffsetCm), false, nullptr, ETeleportType::TeleportPhysics);
	Decal->SetWorldRotation(FRotator(-90.0, ForwardYawDegrees + (bLeftFoot ? -2.0 : 2.0), 0.0));
	Decal->DecalSize = DecalSizeCm * FMath::Clamp(Strength, 0.65f, 1.0f);
	Decal->SetVisibility(true, true);
	Decal->SetHiddenInGame(false);

	Active[Slot] = 1;
	Ages[Slot] = 0.0f;
	Lifetimes[Slot] = FMath::Max(0.1f, LifetimeSeconds);
	ApplyOpacity(Slot, FMath::Clamp(Strength, 0.15f, 1.0f));
	return true;
}

bool UAshYardFootprintComponent::SpawnFootprintFromDirection(
	const FVector& WorldLocation,
	const FVector& ForwardDirection,
	const float Strength,
	const bool bLeftFoot)
{
	const FVector Flat = FVector(ForwardDirection.X, ForwardDirection.Y, 0.0).GetSafeNormal();
	const float Yaw = Flat.IsNearlyZero()
		? 0.0f
		: FMath::RadiansToDegrees(FMath::Atan2(Flat.Y, Flat.X));
	return SpawnFootprint(WorldLocation, Yaw, Strength, bLeftFoot);
}

bool UAshYardFootprintComponent::NotifyFootstep(
	const FVector& WorldLocation,
	const FVector& ForwardDirection,
	const bool bLeftFoot,
	const float Strength)
{
	if (!IsMud(WorldLocation))
	{
		return false;
	}
	SpawnFootprintFromDirection(WorldLocation, ForwardDirection, Strength, bLeftFoot);
	return true;
}

void UAshYardFootprintComponent::TickComponent(
	const float DeltaTime,
	const ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	for (int32 Index = 0; Index < Decals.Num(); ++Index)
	{
		if (!Active[Index])
		{
			continue;
		}
		Ages[Index] += DeltaTime;
		const float Life = Lifetimes[Index];
		const float Fade = FMath::Clamp(FadeSeconds, 0.01f, Life);
		const float Remaining = FMath::Clamp((Life - Ages[Index]) / Fade, 0.0f, 1.0f);
		const float Smooth = Remaining * Remaining * (3.0f - 2.0f * Remaining);
		ApplyOpacity(Index, Smooth);
		if (Ages[Index] >= Life)
		{
			Active[Index] = 0;
			Decals[Index]->SetVisibility(false, true);
			Decals[Index]->SetHiddenInGame(true);
		}
	}
}

void UAshYardFootprintComponent::ClearFootprints()
{
	for (int32 Index = 0; Index < Decals.Num(); ++Index)
	{
		Active[Index] = 0;
		Ages[Index] = 0.0f;
		if (Decals[Index])
		{
			Decals[Index]->SetVisibility(false, true);
			Decals[Index]->SetHiddenInGame(true);
		}
	}
}

int32 UAshYardFootprintComponent::GetActiveFootprintCount() const
{
	int32 Count = 0;
	for (const uint8 Value : Active)
	{
		Count += Value ? 1 : 0;
	}
	return Count;
}
