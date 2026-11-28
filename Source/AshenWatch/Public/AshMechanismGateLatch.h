#pragma once

#include "CoreMinimal.h"
#include "AshMechanismActor.h"
#include "AshMechanismGateLatch.generated.h"

class UStaticMeshComponent;
namespace Ashen { struct FDayState; }

/**
 * Gatehouse sliding bolt, brackets and ring.
 *
 * The assembly follows AW_Door_gatehouse at runtime, so no map edit or Pawn
 * edit is required. Day.Repairs.Bolt exposes the hardware; Day.Bolted slides
 * the bar through the keeper. The baked door leaf remains untouched.
 */
UCLASS()
class ASHENWATCH_API AAshMechanismGateLatch : public AAshMechanismActor
{
	GENERATED_BODY()

public:
	AAshMechanismGateLatch();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintCallable, Category="Ash|Mechanism|GateLatch")
	void ApplyBoltState(bool bInRepaired, bool bInBolted);

	UFUNCTION(BlueprintCallable, Category="Ash|Mechanism|GateLatch")
	void SetBoltRepaired(bool bInRepaired);

	UFUNCTION(BlueprintCallable, Category="Ash|Mechanism|GateLatch")
	void SetBolted(bool bInBolted);

	UFUNCTION(BlueprintCallable, Category="Ash|Mechanism|GateLatch")
	void SetDoorActorTag(FName InDoorActorTag);

	UFUNCTION(BlueprintPure, Category="Ash|Mechanism|GateLatch")
	AActor* GetDoorActor() const { return DoorActor.Get(); }

	UFUNCTION(BlueprintPure, Category="Ash|Mechanism|GateLatch")
	bool IsBoltRepaired() const { return bBoltRepaired; }

	UFUNCTION(BlueprintPure, Category="Ash|Mechanism|GateLatch")
	bool IsBolted() const { return bBolted; }

protected:
	virtual void SyncFromDayState(const Ashen::FDayState& DayState) override;

private:
	void UpdateDoorFollow();
	void UpdateBolt(float DeltaSeconds);
	AActor* ResolveDoorActor();

	UPROPERTY(VisibleAnywhere, Category="Ash|Mechanism|GateLatch")
	TObjectPtr<USceneComponent> DoorRoot;

	UPROPERTY(VisibleAnywhere, Category="Ash|Mechanism|GateLatch")
	TObjectPtr<UStaticMeshComponent> BoltBar;

	UPROPERTY(VisibleAnywhere, Category="Ash|Mechanism|GateLatch")
	TObjectPtr<UStaticMeshComponent> FixedBracket;

	UPROPERTY(VisibleAnywhere, Category="Ash|Mechanism|GateLatch")
	TObjectPtr<UStaticMeshComponent> MovingBracket;

	UPROPERTY(VisibleAnywhere, Category="Ash|Mechanism|GateLatch")
	TObjectPtr<UStaticMeshComponent> BoltKnob;

	UPROPERTY(VisibleAnywhere, Category="Ash|Mechanism|GateLatch")
	TObjectPtr<UStaticMeshComponent> Keeper;

	UPROPERTY(VisibleAnywhere, Category="Ash|Mechanism|GateLatch")
	TObjectPtr<UStaticMeshComponent> DoorRing;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ash|Mechanism|GateLatch", meta=(AllowPrivateAccess="true"))
	FName DoorActorTag = TEXT("AW_Door_gatehouse");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ash|Mechanism|GateLatch", meta=(AllowPrivateAccess="true"))
	bool bFollowDoorActor = true;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ash|Mechanism|GateLatch|State", meta=(AllowPrivateAccess="true"))
	bool bBoltRepaired = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ash|Mechanism|GateLatch|State", meta=(AllowPrivateAccess="true"))
	bool bBolted = false;

	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> DoorActor;

	float BoltBlend = 0.0f;
};
