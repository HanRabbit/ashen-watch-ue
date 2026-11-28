#pragma once

#include "CoreMinimal.h"
#include "AshMechanismActor.h"
#include "AshMechanismWindChain.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
namespace Ashen { struct FDayState; }

UENUM(BlueprintType)
enum class EAshMechanismWindCue : uint8
{
	Gust,
	Rattle,
	Hook,
};

/**
 * 15-ring north-arch wind chain port of the original Three prop.
 *
 * The 15 links are instanced and posed from the same 7.3 cm pitch, free drop,
 * gathered hook curve and 2 s damped strike as src/render/windChainProp.ts.
 * When auto-sync is enabled it follows AAshPlayPawn::DayState().WindChain every
 * tick. Explicit event calls are also available for the Pawn's pending-event
 * drain so visual timing can match the audible cue exactly.
 */
UCLASS()
class ASHENWATCH_API AAshMechanismWindChain : public AAshMechanismActor
{
	GENERATED_BODY()

public:
	AAshMechanismWindChain();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Explicit state override for non-pawn setups. */
	UFUNCTION(BlueprintCallable, Category="Ash|Mechanism|WindChain")
	void ApplyWindChainState(bool bInActive, bool bInHooked);

	UFUNCTION(BlueprintCallable, Category="Ash|Mechanism|WindChain")
	void SetWindChainActive(bool bInActive);

	UFUNCTION(BlueprintCallable, Category="Ash|Mechanism|WindChain")
	void SetWindChainHooked(bool bInHooked);

	/** Start the authored damped swing. Hooked chain uses a muffled amplitude. */
	UFUNCTION(BlueprintCallable, Category="Ash|Mechanism|WindChain")
	void StrikeWindChain(float Strength = 1.0f);

	UFUNCTION(BlueprintCallable, Category="Ash|Mechanism|WindChain")
	void PlayWindChainCue(EAshMechanismWindCue Cue, float Strength = 1.0f);

	/** Map the existing wind-chain-* cue ids directly to the visual response. */
	UFUNCTION(BlueprintCallable, Category="Ash|Mechanism|WindChain")
	void NotifyWindChainEvent(FName EventId, float Strength = 1.0f);

	/** Disable automatic Omen/Night cue detection when the Pawn forwards events. */
	UFUNCTION(BlueprintCallable, Category="Ash|Mechanism|WindChain")
	void SetAutoPlayStateCues(bool bInEnabled);

	UFUNCTION(BlueprintPure, Category="Ash|Mechanism|WindChain")
	float GetHookedBlend() const { return HookBlend; }

	UFUNCTION(BlueprintPure, Category="Ash|Mechanism|WindChain")
	int32 GetLinkCount() const { return LinkCount; }

	/** Authored north-arch wall attachment origin in UE world centimetres. */
	UFUNCTION(BlueprintPure, Category="Ash|Mechanism|WindChain")
	static FVector GetAuthoredWallOrigin();

protected:
	virtual void SyncFromDayState(const Ashen::FDayState& DayState) override;

private:
	void RebuildChainPoints();
	void UpdateChainPose(float DeltaSeconds);
	void SetChainVisible(bool bVisible);

	UPROPERTY(VisibleAnywhere, Category="Ash|Mechanism|WindChain")
	TObjectPtr<UInstancedStaticMeshComponent> LinkInstances;

	UPROPERTY(VisibleAnywhere, Category="Ash|Mechanism|WindChain")
	TObjectPtr<UStaticMeshComponent> Fittings;

	UPROPERTY(VisibleAnywhere, Category="Ash|Mechanism|WindChain")
	TObjectPtr<UStaticMeshComponent> ImpactScars;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ash|Mechanism|WindChain|State", meta=(AllowPrivateAccess="true"))
	bool bWindActive = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ash|Mechanism|WindChain|State", meta=(AllowPrivateAccess="true"))
	bool bWindHooked = false;

	/** Off by default so Pawn event forwarding is the single timing authority. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ash|Mechanism|WindChain|State", meta=(AllowPrivateAccess="true"))
	bool bAutoPlayStateCues = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ash|Mechanism|WindChain", meta=(AllowPrivateAccess="true"))
	int32 LinkCount = 15;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ash|Mechanism|WindChain|Motion", meta=(AllowPrivateAccess="true"))
	float LinkPitchCm = 7.3f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ash|Mechanism|WindChain|Motion", meta=(AllowPrivateAccess="true"))
	float HookBlendRate = 12.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ash|Mechanism|WindChain|Motion", meta=(AllowPrivateAccess="true"))
	float StrikeDurationSeconds = 2.0f;

	TArray<FVector> FreePoints;
	TArray<FVector> HangingPoints;
	float HookBlend = 0.0f;
	double StrikeStartTime = -1000.0;
	float StrikeStrength = 0.0f;
	bool bHasObservedDay = false;
	bool bLastOmen = false;
	uint8 LastNight = 0;
};
