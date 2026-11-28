#pragma once

#include "CoreMinimal.h"
#include "AshMechanismActor.h"
#include "AshMechanismChest.generated.h"

class UPointLightComponent;
class UStaticMeshComponent;
namespace Ashen { struct FDayState; }

/**
 * Articulated replacement for the baked AW_Prop_altarChest merge.
 *
 * The lid uses the source chest's real back-edge hinge, idles ajar after night
 * unlock, and opens fully once ChestTaken is true. The old merged chest, lock
 * and clapper actors are suppressed in game by component visibility while the
 * original scene actors remain intact.
 */
UCLASS()
class ASHENWATCH_API AAshMechanismChest : public AAshMechanismActor
{
	GENERATED_BODY()

public:
	AAshMechanismChest();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintCallable, Category="Ash|Mechanism|Chest")
	void ApplyChestState(bool bInUnlocked, bool bInTaken);

	UFUNCTION(BlueprintCallable, Category="Ash|Mechanism|Chest")
	void SetChestUnlocked(bool bInUnlocked);

	UFUNCTION(BlueprintCallable, Category="Ash|Mechanism|Chest")
	void SetChestTaken(bool bInTaken);

	/** Convenience for an explicit interaction animation outside auto-sync. */
	UFUNCTION(BlueprintCallable, Category="Ash|Mechanism|Chest")
	void OpenChest();

	UFUNCTION(BlueprintCallable, Category="Ash|Mechanism|Chest")
	void CloseChest();

	UFUNCTION(BlueprintPure, Category="Ash|Mechanism|Chest")
	bool IsChestUnlocked() const { return bChestUnlocked; }

	UFUNCTION(BlueprintPure, Category="Ash|Mechanism|Chest")
	bool IsChestTaken() const { return bChestTaken; }

	UFUNCTION(BlueprintPure, Category="Ash|Mechanism|Chest")
	static FVector GetAuthoredWorldLocation();

	UFUNCTION(BlueprintPure, Category="Ash|Mechanism|Chest")
	static FRotator GetAuthoredWorldRotation();

protected:
	virtual void SyncFromDayState(const Ashen::FDayState& DayState) override;

private:
	void UpdateChestVisuals(float DeltaSeconds);

	UPROPERTY(VisibleAnywhere, Category="Ash|Mechanism|Chest")
	TObjectPtr<UStaticMeshComponent> ChestBase;

	UPROPERTY(VisibleAnywhere, Category="Ash|Mechanism|Chest")
	TObjectPtr<USceneComponent> LidPivot;

	UPROPERTY(VisibleAnywhere, Category="Ash|Mechanism|Chest")
	TObjectPtr<UStaticMeshComponent> ChestLid;

	UPROPERTY(VisibleAnywhere, Category="Ash|Mechanism|Chest")
	TObjectPtr<UStaticMeshComponent> ChestLock;

	UPROPERTY(VisibleAnywhere, Category="Ash|Mechanism|Chest")
	TObjectPtr<UStaticMeshComponent> ChestClapper;

	UPROPERTY(VisibleAnywhere, Category="Ash|Mechanism|Chest")
	TObjectPtr<UPointLightComponent> RelicGlow;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ash|Mechanism|Chest|State", meta=(AllowPrivateAccess="true"))
	bool bChestUnlocked = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ash|Mechanism|Chest|State", meta=(AllowPrivateAccess="true"))
	bool bChestTaken = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ash|Mechanism|Chest|Motion", meta=(AllowPrivateAccess="true"))
	float LidOpenAngleDegrees = 108.86f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ash|Mechanism|Chest|Motion", meta=(AllowPrivateAccess="true"))
	float LidAjarAngleDegrees = 9.17f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ash|Mechanism|Chest|Motion", meta=(AllowPrivateAccess="true"))
	float LidBlendRate = 5.0f;

	float CurrentLidAngleDegrees = 0.0f;
};
