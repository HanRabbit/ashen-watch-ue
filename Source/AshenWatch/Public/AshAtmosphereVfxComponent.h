#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "AshAtmosphereVfxComponent.generated.h"

class UInstancedStaticMeshComponent;
class UAshTripoShade;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

namespace Ashen
{
struct FDayState;
struct FGhostWorld;
struct FWalker;
}

/**
 * Visible, state-driven atmosphere effects authored from props/vfx.ts:
 * cross-card fire tongues, ember columns, chimney smoke, meal steam,
 * carried-lantern halo, ghost repel smoke/aura and dawn dissolve smoke.
 *
 * Everything is presentation-only. It reads AAshPlayPawn state directly and
 * creates no gameplay state. Inactive effects are hidden and their particle
 * updates are skipped; the component itself stays alive only to detect state.
 */
UCLASS(ClassGroup = (AshenWatch), meta = (BlueprintSpawnableComponent))
class ASHENWATCH_API UAshAtmosphereVfxComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UAshAtmosphereVfxComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere|VFX")
	bool bAutoFollowAshPlayPawn = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere|VFX")
	bool bEnableFireCards = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere|VFX")
	bool bEnableEmbers = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere|VFX")
	bool bEnableSmoke = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere|VFX")
	bool bEnableMealSteam = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere|VFX")
	bool bEnableLanternHalo = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere|VFX")
	bool bEnableGhostRepel = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere|VFX")
	bool bEnableGhostDissolve = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere|VFX", meta = (ClampMin = "0.0", ClampMax = "4.0"))
	float EffectIntensity = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere|VFX", meta = (ClampMin = "0.0", ClampMax = "4.0"))
	float EmberRateScale = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere|VFX", meta = (ClampMin = "0.0", ClampMax = "4.0"))
	float LanternHaloScale = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ash Atmosphere|VFX", meta = (ClampMin = "0.0", ClampMax = "4.0"))
	float GhostRepelScale = 1.0f;

	/** Manual path: disable auto-follow, then drive normalized 0..1 fire levels. */
	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere|VFX")
	void SetFireIntensities(float Hearth, float WallLamp, float ChapelBrazier, float SideBrazier);

	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere|VFX")
	void SetMealSteamVisible(bool bShowSteam);

	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere|VFX")
	void SetLanternHaloState(bool bShowHalo, FVector WorldLocation, bool bRaised);

	/** Index 0..1. Strength 0 hides the slot; bDissolve selects grey dissolving smoke. */
	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere|VFX")
	void SetGhostReaction(int32 Index, FVector WorldLocation, bool bRepel, bool bDissolve, float Strength = 1.0f);

	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere|VFX")
	void ClearGhostReactions();

	UFUNCTION(BlueprintPure, Category = "Ash Atmosphere|VFX")
	int32 GetActiveParticleCount() const;
    int32 GetShadeParticleCount() const; // Legacy cue-pool count, also used by review/export.

private:
	enum EAshFireVfx : uint8
	{
		FireHearth = 0,
		FireWallLamp = 1,
		FireChapel = 2,
		FireSide = 3,
		FireCount = 4
	};

	struct FAshFlameCard
	{
		TObjectPtr<UStaticMeshComponent> Component;
		FVector Base = FVector::ZeroVector;
		FVector2D SizeCm = FVector2D(20.0f, 40.0f);
		float Phase = 0.0f;
	};

	struct FAshEmber
	{
		float Life = 0.0f;
		float Seed = 0.0f;
		FVector JitterCm = FVector::ZeroVector;
	};

    static constexpr int32 ShadeFilamentCapacity = 40;
    static constexpr int32 ShadeFleckCapacity = 72;
    static constexpr int32 WristTraceCapacity = 16;
    struct FShadeParticle
    {
        FVector Pos, Vel;
        float T = 0, Life = 1, Size = 1, Stretch = 1, FadeIn = .14f, Spin = 0, Angle = 0, Lift = 0;
        bool Active = false, bGather = false, bAlign = false;
    };
    TArray<FShadeParticle> ShadePools[4];
    float SpawnCredit[4] = {};
    FRandomStream ShadeRandom{0x5ADE};
    TWeakObjectPtr<UAshTripoShade> LiveSkins[2];
    UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> ShadeBatches;

    struct FShadeCue
    {
        FVector Root = FVector::ZeroVector, Wrist = FVector::ZeroVector;
        FVector Strike = FVector::ForwardVector;
        int32 Beat = -1;
        float Seconds = 0, Gather = 0, Release = 0, Recoil = 0, Knock = 0;
        bool bHasWrist = false, bReset = false, bReleaseAccent = false;
    };
    FShadeCue ShadeCues[2];
    struct FTraceSegment
    {
        FVector From, To;
        float Age = 0, Strength = 0, Life = 1;
        bool Live = false;
    };
    struct FTraceTrail
    {
        FTraceSegment Samples[WristTraceCapacity];
        int32 Cursor = 0, Beat = -1;
        FVector Last = FVector::ZeroVector;
    };
    FTraceTrail TraceHistory[2];
    UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> TraceBatches;
    void UpdateShadeCues(float Dt);
    void UpdateWristTraces(float Dt, const FRotator& Bill);
    void BuildShadeParticles();
    void UpdateShadeParticles(float Dt, const FRotator& Bill);

    // Only Grey carries suspended ash. These are bounded, light-scattering volumes,
    // not independent sprites; the gameplay cue pools above are counted separately.
    friend class FAshGreyBodyAshTest;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> GreyAshBody;
    FVector GreyWakeCenter = FVector::ZeroVector;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GreyBodyAir;
    FVector LastWakeInVolume = FVector(100.);
    TWeakObjectPtr<UAshTripoShade> GreyAshSource;
    uint32 GreyAshEpoch = 0;
    bool bGreyAshHadPose = false;
    void BuildGreyBodyAsh();
    bool UpdateGreyBodyAsh(float Dt);
    struct FGhostReaction
    {
        FVector Location = FVector::ZeroVector;
        float Repel = 0.0f;
        float Dissolve = 0.0f;
        bool bValid = false, bHands = false;
        int32 Beat = 0;
        FVector Hand[2] = {};
        FVector Forward = FVector::ForwardVector;
        FVector SimAnchor = FVector::ZeroVector;
        float ModeSeconds = 0.f, WarningSeconds = 1.f;
        bool bNewSkin = false;
    };

    UPROPERTY(Transient) TObjectPtr<UStaticMesh> PlaneMesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> FlameMaterialBase;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> SmokeMaterialBase;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> GlowMaterialBase;

	UPROPERTY(Transient) TMap<FName, TObjectPtr<UMaterialInstanceDynamic>> MaterialInstances;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> OwnedPlanes;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> HaloPlanes;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> EmberInstances;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> ChimneySmokeInstances;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> MealSteamInstances;

	TArray<FAshFlameCard> HearthCards;
	TArray<FAshFlameCard> LampCards;
	TArray<FAshFlameCard> ChapelCards;
	TArray<FAshFlameCard> SideCards;
	TArray<FAshEmber> Embers;

	FGhostReaction Ghosts[2];
	FVector HaloLocation = FVector::ZeroVector;
	bool bHaloVisible = false;
	bool bHaloRaised = false;
	bool bMealVisible = false;
	float FireTargets[FireCount] = { 0.0f, 0.0f, 0.0f, 0.0f };
	float FireCurrent[FireCount] = { 0.0f, 0.0f, 0.0f, 0.0f };
	float FireSeeds[FireCount] = { 1.7f, 3.1f, 5.9f, 8.3f };
	float VfxTime = 0.0f;
	FRandomStream Random;
	TWeakObjectPtr<UPointLightComponent> HeldLanternLight;

	bool bVisualsBuilt = false;
	bool bHasLoggedMissingAssets = false;

	void BuildVisuals();
	void AutoSampleAshPlayPawn(float DeltaSeconds);
	void UpdateFireVisuals(float DeltaSeconds, const FRotator& BillboardRotation);
	void UpdateEmbers(float DeltaSeconds, const FRotator& BillboardRotation);
	void UpdateChimneySmoke(float DeltaSeconds, const FRotator& BillboardRotation);
	void UpdateMealSteam(float DeltaSeconds, const FRotator& BillboardRotation);
	void UpdateLanternHalo(const FRotator& BillboardRotation);

	UStaticMeshComponent* CreatePlane(FName Name, UMaterialInterface* Material);
	UInstancedStaticMeshComponent* CreatePlaneInstances(FName Name, UMaterialInterface* Material, int32 Count, int32 CustomDataFloats = 0);
	UMaterialInstanceDynamic* MakeMaterial(FName Key, UMaterialInterface* Base);
	void AddFlameCards(
		TArray<FAshFlameCard>& Cards,
		FName MidKey,
		const TArray<FVector>& Bases,
		const TArray<FVector2D>& Sizes,
		float PhaseBase);
	FRotator GetCameraBillboardRotation() const;
	FVector GetFireBase(EAshFireVfx Fire) const;
	int32 CountActiveParticles() const;
};
