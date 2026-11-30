#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AshMechanismActor.generated.h"

class AAshPlayPawn;
namespace Ashen { struct FDayState; }

/**
 * Shared, read-only bridge between the simulation-ready day state and the
 * replacement mechanism visuals. It never writes to or owns Day state.
 *
 * Tick polls the local AAshPlayPawn and invokes SyncFromDayState(). Explicit
 * Blueprint calls remain available; when auto-sync is enabled, the next tick
 * will overwrite those calls with the authoritative Day snapshot.
 */
UCLASS(Abstract)
class ASHENWATCH_API AAshMechanismActor : public AActor
{
	GENERATED_BODY()

public:
	AAshMechanismActor();

	virtual void Tick(float DeltaSeconds) override;

	/** Pull the authoritative Day snapshot once and refresh this actor. */
	UFUNCTION(BlueprintCallable, Category="Ash|Mechanism")
	void RefreshFromDayState();

	/** Enable/disable the per-tick DayState bridge. */
	UFUNCTION(BlueprintCallable, Category="Ash|Mechanism")
	void SetAutoSyncFromPlayPawn(bool bEnabled);

	UFUNCTION(BlueprintPure, Category="Ash|Mechanism")
	bool IsAutoSyncingFromPlayPawn() const { return bAutoSyncFromPlayPawn; }

	/**
	 * Hides the listed baked actors and their primitive components in game.
	 * Component visibility is used as well as actor hidden-in-game because the
	 * Pawn currently reasserts hidden-in-game on AW_Prop_chestLock/Clapper.
	 */
	UFUNCTION(BlueprintCallable, Category="Ash|Mechanism")
	void SetLegacyPropsHidden(bool bInHidden);

protected:
	virtual void BeginPlay() override;

	/** Implemented by each concrete visual. Read-only by contract. */
	virtual void SyncFromDayState(const Ashen::FDayState& DayState) {}

	AAshPlayPawn* FindPlayPawn() const;
	AActor* FindFirstTaggedActor(FName Tag) const;
	void HideTaggedActors(const TArray<FName>& InTags, bool bHide);

	/** Polled every tick when true. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ash|Mechanism|State")
	bool bAutoSyncFromPlayPawn = true;

	/** Baked/merged scene actors this replacement should suppress at runtime. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ash|Mechanism|Legacy")
	TArray<FName> LegacyActorTags;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ash|Mechanism|Legacy")
	bool bHideLegacyOnBeginPlay = true;

};
