#pragma once

#include "CoreMinimal.h"
#include "AshMechanismActor.h"
#include "AshMechanismGateJam.generated.h"

class UStaticMeshComponent;
namespace Ashen { struct FDayState; }

/**
 * Original stair-gate jam: leaning timber wedge plus the large iron ring.
 * Both follow AW_Door_gate and disappear when Day.Repairs.Gate is true.
 */
UCLASS()
class ASHENWATCH_API AAshMechanismGateJam : public AAshMechanismActor
{
	GENERATED_BODY()

public:
	AAshMechanismGateJam();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintCallable, Category="Ash|Mechanism|GateJam")
	void ApplyGateState(bool bInRepaired);

	UFUNCTION(BlueprintCallable, Category="Ash|Mechanism|GateJam")
	void SetGateRepaired(bool bInRepaired);

	UFUNCTION(BlueprintCallable, Category="Ash|Mechanism|GateJam")
	void SetDoorActorTag(FName InDoorActorTag);

	UFUNCTION(BlueprintPure, Category="Ash|Mechanism|GateJam")
	bool IsGateRepaired() const { return bGateRepaired; }

	UFUNCTION(BlueprintPure, Category="Ash|Mechanism|GateJam")
	AActor* GetDoorActor() const { return DoorActor.Get(); }

protected:
	virtual void SyncFromDayState(const Ashen::FDayState& DayState) override;

private:
	void UpdateDoorFollow();
	AActor* ResolveDoorActor();

	UPROPERTY(VisibleAnywhere, Category="Ash|Mechanism|GateJam")
	TObjectPtr<USceneComponent> DoorRoot;

	UPROPERTY(VisibleAnywhere, Category="Ash|Mechanism|GateJam")
	TObjectPtr<UStaticMeshComponent> TimberWedge;

	UPROPERTY(VisibleAnywhere, Category="Ash|Mechanism|GateJam")
	TObjectPtr<UStaticMeshComponent> IronRing;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ash|Mechanism|GateJam", meta=(AllowPrivateAccess="true"))
	FName DoorActorTag = TEXT("AW_Door_gate");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ash|Mechanism|GateJam", meta=(AllowPrivateAccess="true"))
	bool bFollowDoorActor = true;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ash|Mechanism|GateJam|State", meta=(AllowPrivateAccess="true"))
	bool bGateRepaired = false;

	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> DoorActor;
};
