#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AshDistantSceneryOverlay.generated.h"

class AAshAtmosphereDirector;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * Runtime-only visual override for the ThreePlayable distant scenery.
 *
 * The original ThreeOriginal/SceneryLayer actors and assets are left untouched:
 *   - materials are replaced on the live world components only;
 *   - the sparse original fir ISMs are hidden and re-rendered as branched opaque
 *     prototype meshes from /Game/ThreePlayable/DistantScenery;
 *   - air/night parameters are refreshed from AAshAtmosphereDirector each tick.
 *
 * AAshDistantSceneryWorldSubsystem spawns this actor as RF_Transient. No map,
 * sky, fog or directional-light component is modified.
 */
UCLASS()
class ASHENWATCH_API AAshDistantSceneryOverlay : public AActor
{
	GENERATED_BODY()

public:
	AAshDistantSceneryOverlay();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	enum class ESceneryKind : uint8
	{
		Other,
		Land,
		FirNear,
		FirFar,
		Stone,
		Roof,
		Apertures,
	};

	void LoadAssets();
	void ApplyOverrides();
	int32 CreateTreeOverlay(UInstancedStaticMeshComponent* Source, ESceneryKind Kind);
	bool AttachRidgeKeep();
	bool TryApplyKeepCutTransaction(UStaticMeshComponent* StoneSource, UStaticMeshComponent* RoofSource, UStaticMeshComponent* AperturesSource);
	void DestroyKeepReplacement();
	void RefreshAtmosphere(bool bForce);
	AAshAtmosphereDirector* FindAtmosphere();
	UMaterialInstanceDynamic* CreateMID(UMaterialInterface* Base, float AerialDensity);
	static ESceneryKind ClassifyMesh(const UStaticMesh* Mesh);

	UPROPERTY()
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> LandMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> FirMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> StoneMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> RoofMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> LandMID;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> FirMID;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> StoneMID;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> RoofMID;

	UPROPERTY()
	TObjectPtr<UStaticMesh> FirNearMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> FirFarMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> StormFirMesh;

	int32 StormFirInstances = 0;

	UPROPERTY()
	TObjectPtr<UStaticMesh> StoneKeepCutMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> RoofKeepCutMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> AperturesKeepCutMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> RidgeKeepMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> RidgeKeepFoundationMesh;

	// Optional authored crag.  It is deliberately not part of bKeepCutReady:
	// a missing crag must leave the safe 84-triangle footing visible rather
	// than suppressing the keep transaction.
	UPROPERTY()
	TObjectPtr<UStaticMesh> RidgeCragMesh;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> RidgeKeepComponent;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> RidgeKeepFoundationComponent;

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> RidgeCragComponent;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> RidgeCragStoneMID;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> KeepCutRenderers;

	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> TreeOverlays;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> AperturesMID;

	TWeakObjectPtr<AAshAtmosphereDirector> Atmosphere;
	double NextAtmosphereRefresh = 0.0;
	bool bAssetsLoaded = false;
	bool bKeepCutReady = false;
	bool bOverridesApplied = false;
};
