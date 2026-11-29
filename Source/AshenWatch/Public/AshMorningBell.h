#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AshMorningBell.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class USceneComponent;

UENUM(BlueprintType)
enum class EAshMorningBellCue : uint8
{
	Ring,
	RingSequence,
	ClapperInstalled,
	ClapperRemoved,
	Reset,
};

/**
 * Standalone courtyard morning bell.
 *
 * This actor combines the former AW_Prop_morningBell,
 * AW_Prop_bellClapper and AW_Prop_bellMount presentation into one authored
 * mechanism. The root is the hinge centre at UE world (136, -104, 300) cm.
 * The frame is fixed; the bell, clapper and pull rope are driven procedurally.
 *
 * It deliberately does not include or edit AshPlayPawn. Place it at the
 * authored pivot, then forward the existing "bell" event to RingBell() (or to
 * NotifyMorningBellEvent). By default it also removes the three legacy prop
 * meshes at runtime so the old and new bells cannot overlap.
 */
UCLASS(Blueprintable, BlueprintType)
class ASHENWATCH_API AAshMorningBell : public AActor
{
	GENERATED_BODY()

public:
	AAshMorningBell();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	/** Start one damped peal. Strength is clamped to 0..2. */
	UFUNCTION(BlueprintCallable, Category="Ash|Morning Bell|Animation")
	void RingBell(float Strength = 1.0f);

	/** Queue evenly spaced peals; defaults match the three-stroke dawn bell. */
	UFUNCTION(BlueprintCallable, Category="Ash|Morning Bell|Animation")
	void RingBellSequence(int32 Strikes = 3, float IntervalSeconds = 1.25f, float Strength = 1.0f);

	/** Install/remove the loose clapper as the dawn objective requires. */
	UFUNCTION(BlueprintCallable, Category="Ash|Morning Bell|State")
	void SetClapperInstalled(bool bInstalled);

	UFUNCTION(BlueprintCallable, Category="Ash|Morning Bell|State")
	void SetMorningBellCue(EAshMorningBellCue Cue, float Strength = 1.0f);

	/** Convenience bridge for an existing Pawn/atmosphere event id. */
	UFUNCTION(BlueprintCallable, Category="Ash|Morning Bell|State")
	void NotifyMorningBellEvent(FName EventId, float Strength = 1.0f);

	/** Return every articulated part to rest and cancel queued strikes. */
	UFUNCTION(BlueprintCallable, Category="Ash|Morning Bell|Animation")
	void ResetToRest();

	/** Disable the three legacy prop actors for the lifetime of this actor. */
	UFUNCTION(BlueprintCallable, Category="Ash|Morning Bell|Migration")
	void SuppressLegacyBellActors();

	/** Undo SuppressLegacyBellActors, primarily for comparison/debug sessions. */
	UFUNCTION(BlueprintCallable, Category="Ash|Morning Bell|Migration")
	void RestoreLegacyBellActors();

	UFUNCTION(BlueprintPure, Category="Ash|Morning Bell|State")
	bool IsClapperInstalled() const { return bClapperInstalled; }

	UFUNCTION(BlueprintPure, Category="Ash|Morning Bell|Animation")
	float GetSwingAngleDegrees() const { return LastBellAngleDegrees; }

	UFUNCTION(BlueprintPure, Category="Ash|Morning Bell|Migration")
	bool AreLegacyBellActorsSuppressed() const { return SuppressedLegacy.Num() > 0; }

	/** Authored hinge centre in UE world centimetres. */
	UFUNCTION(BlueprintPure, Category="Ash|Morning Bell|Migration")
	static FVector GetAuthoredPivotWorldCm();

	/** The original three actors this standalone actor replaces. */
	UFUNCTION(BlueprintPure, Category="Ash|Morning Bell|Migration")
	static TArray<FName> GetLegacyBellActorTags();

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ash|Morning Bell|Components")
	TObjectPtr<USceneComponent> Pivot;

	/** Turns the Blender-authored bracket toward +Y while the actor stays unrotated. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ash|Morning Bell|Components")
	TObjectPtr<USceneComponent> ModelRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ash|Morning Bell|Components")
	TObjectPtr<UStaticMeshComponent> Frame;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ash|Morning Bell|Components")
	TObjectPtr<USceneComponent> BellSwingRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ash|Morning Bell|Components")
	TObjectPtr<UStaticMeshComponent> BellBody;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ash|Morning Bell|Components")
	TObjectPtr<USceneComponent> ClapperRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ash|Morning Bell|Components")
	TObjectPtr<UStaticMeshComponent> Clapper;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ash|Morning Bell|Components")
	TObjectPtr<USceneComponent> RopeRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ash|Morning Bell|Components")
	TObjectPtr<UStaticMeshComponent> PullRope;

	/** Clears the old three prop meshes at BeginPlay so they cannot double-draw. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ash|Morning Bell|Migration")
	bool bSuppressLegacyActorsOnBeginPlay = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ash|Morning Bell|State")
	bool bStartWithClapperInstalled = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ash|Morning Bell|Animation", meta=(ClampMin="4.0", ClampMax="30.0"))
	float MaxSwingDegrees = 21.8f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ash|Morning Bell|Animation", meta=(ClampMin="0.1", ClampMax="3.0"))
	float SwingFrequencyHz = 0.668f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ash|Morning Bell|Animation", meta=(ClampMin="0.0", ClampMax="4.0"))
	float SwingDampingPerSecond = 0.55f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ash|Morning Bell|Animation", meta=(ClampMin="0.0", ClampMax="30.0"))
	float ClapperSwingDegrees = 18.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ash|Morning Bell|Animation", meta=(ClampMin="0.0", ClampMax="15.0"))
	float RopeLagDegrees = 2.8f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ash|Morning Bell|Animation", meta=(ClampMin="0.0", ClampMax="15.0"))
	float SwingSettleSeconds = 12.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ash|Morning Bell|State")
	float LastBellAngleDegrees = 0.0f;

private:
	struct FActiveStrike
	{
		double StartTimeSeconds = 0.0;
		float Strength = 0.0f;
	};

	struct FQueuedStrike
	{
		double StartTimeSeconds = 0.0;
		float Strength = 0.0f;
	};

	void ScheduleStrike(double StartTimeSeconds, float Strength);
	void UpdateAnimation(double NowSeconds);
	void UpdateClapperVisibility();
	void ConfigureMeshComponent(UStaticMeshComponent* Component, const TCHAR* AssetPath);

	TArray<FActiveStrike> ActiveStrikes;
	TArray<FQueuedStrike> QueuedStrikes;
	struct FLegacyVisibility { TWeakObjectPtr<AActor> Actor; bool bHidden; bool bCollision; };
	TArray<FLegacyVisibility> SuppressedLegacy;
	bool bClapperInstalled = false;
	bool bLegacyRestoreRequested = false;
};
