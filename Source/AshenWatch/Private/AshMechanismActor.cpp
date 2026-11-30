#include "AshMechanismActor.h"

#include "AshDay.h"
#include "AshPlayPawn.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

AAshMechanismActor::AAshMechanismActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
}

void AAshMechanismActor::BeginPlay()
{
	Super::BeginPlay();
	if (bHideLegacyOnBeginPlay)
	{
		SetLegacyPropsHidden(true);
	}
}

void AAshMechanismActor::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bAutoSyncFromPlayPawn)
	{
		return;
	}

	if (const AAshPlayPawn* Pawn = FindPlayPawn())
	{
		SyncFromDayState(Pawn->DayState());
	}
}

void AAshMechanismActor::RefreshFromDayState()
{
	if (const AAshPlayPawn* Pawn = FindPlayPawn())
	{
		SyncFromDayState(Pawn->DayState());
	}
}

void AAshMechanismActor::SetAutoSyncFromPlayPawn(const bool bEnabled)
{
	bAutoSyncFromPlayPawn = bEnabled;
}

AAshPlayPawn* AAshMechanismActor::FindPlayPawn() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	if (const APlayerController* PC = World->GetFirstPlayerController())
	{
		if (AAshPlayPawn* Pawn = Cast<AAshPlayPawn>(PC->GetPawn()))
		{
			return Pawn;
		}
	}
	if (TActorIterator<AAshPlayPawn> It(World); It)
	{
		return *It;
	}
	return nullptr;
}

AActor* AAshMechanismActor::FindFirstTaggedActor(const FName Tag) const
{
	UWorld* World = GetWorld();
	if (!World || Tag.IsNone())
	{
		return nullptr;
	}
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (It->ActorHasTag(Tag))
		{
			return *It;
		}
	}
	return nullptr;
}

void AAshMechanismActor::SetLegacyPropsHidden(const bool bInHidden)
{
	HideTaggedActors(LegacyActorTags, bInHidden);
}

void AAshMechanismActor::HideTaggedActors(const TArray<FName>& InTags, const bool bHide)
{
	UWorld* World = GetWorld();
	if (!World || InTags.IsEmpty())
	{
		return;
	}

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		const bool bMatches = InTags.ContainsByPredicate([Actor](const FName& Tag)
		{
			return Actor->ActorHasTag(Tag);
		});
		if (!bMatches || Actor == this)
		{
			continue;
		}

		Actor->SetActorHiddenInGame(bHide);
		Actor->SetActorEnableCollision(!bHide);
		TInlineComponentArray<UPrimitiveComponent*> Primitives;
		Actor->GetComponents<UPrimitiveComponent>(Primitives);
		for (UPrimitiveComponent* Primitive : Primitives)
		{
			if (!Primitive)
			{
				continue;
			}
			if (bHide)
			{
				Primitive->SetVisibility(false, true);
				Primitive->SetCastShadow(false);
				Primitive->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			}
			else
			{
				Primitive->SetVisibility(true, true);
				Primitive->SetCastShadow(true);
			}
		}
	}
}
