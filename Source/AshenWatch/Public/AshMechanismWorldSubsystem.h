#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AshMechanismWorldSubsystem.generated.h"

class AAshMechanismChest;
class AAshMechanismGateJam;
class AAshMechanismGateLatch;
class AAshMechanismWindChain;

/**
 * Unified runtime registry for the replacement mechanisms.
 *
 * It only spawns actors when the current map name contains ThreePlayable
 * (including PIE prefixes). Spawned actors are RF_Transient, so the level
 * package is never dirtied or saved. Auto-spawn is controlled by:
 *
 *   ash.Mechanisms.AutoSpawn 1
 *   ash.Mechanisms.HideLegacy 1
 *
 * The existing baked AW_Prop_altarChest/Lock/Clapper actors remain in the
 * package; the chest actor merely suppresses their primitive visibility.
 */
UCLASS()
class ASHENWATCH_API UAshMechanismWorldSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** World-context registry lookup suitable for Pawn/Blueprint integration. */
	UFUNCTION(BlueprintPure, Category="Ash|Mechanism", meta=(WorldContext="WorldContextObject"))
	static UAshMechanismWorldSubsystem* Get(const UObject* WorldContextObject);

	/** Spawn only missing mechanisms. Safe to call repeatedly. */
	UFUNCTION(BlueprintCallable, Category="Ash|Mechanism")
	void EnsureMechanismsSpawned();

	/** Direct visual forwarding for the existing wind-chain-* day event ids. */
	UFUNCTION(BlueprintCallable, Category="Ash|Mechanism|WindChain")
	bool NotifyWindChainEvent(FName EventId, float Strength = 1.0f);

	UFUNCTION(BlueprintPure, Category="Ash|Mechanism")
	AAshMechanismWindChain* GetWindChain() const { return WindChain.Get(); }

	UFUNCTION(BlueprintPure, Category="Ash|Mechanism")
	AAshMechanismChest* GetChest() const { return Chest.Get(); }

	UFUNCTION(BlueprintPure, Category="Ash|Mechanism")
	AAshMechanismGateLatch* GetGateLatch() const { return GateLatch.Get(); }

	UFUNCTION(BlueprintPure, Category="Ash|Mechanism")
	AAshMechanismGateJam* GetGateJam() const { return GateJam.Get(); }

	UFUNCTION(BlueprintPure, Category="Ash|Mechanism")
	bool IsThreePlayableWorld() const;

private:
	TWeakObjectPtr<AAshMechanismWindChain> WindChain;
	TWeakObjectPtr<AAshMechanismChest> Chest;
	TWeakObjectPtr<AAshMechanismGateLatch> GateLatch;
	TWeakObjectPtr<AAshMechanismGateJam> GateJam;
};
