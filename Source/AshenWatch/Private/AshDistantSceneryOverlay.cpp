#include "AshDistantSceneryOverlay.h"
#include "AshDistantFirStand.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#include "AshAtmosphereDirector.h"
#include "AshAtmosphereTypes.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace AshDistantScenery
{
	constexpr TCHAR MaterialRoot[] = TEXT("/Game/ThreePlayable/DistantScenery/Materials/");
	constexpr TCHAR MeshRoot[] = TEXT("/Game/ThreePlayable/DistantScenery/StaticMeshes/");
	constexpr TCHAR KeepCutRoot[] = TEXT("/Game/ThreePlayable/DistantScenery/KeepCut/");
	constexpr TCHAR OriginalSceneryRoot[] = TEXT("/ThreeOriginal/SceneryLayer/Scenery/StaticMeshes/");
	constexpr TCHAR RidgeKeepAsset[] = TEXT("/Game/ThreePlayable/CinematicDressing/SM_RidgeKeep.SM_RidgeKeep");
	constexpr TCHAR RidgeCragAsset[] = TEXT("/Game/ThreePlayable/CinematicDressing/SM_RidgeCrag.SM_RidgeCrag");
	constexpr float AirParameterRefreshSeconds = 0.10f;
	constexpr float RidgeKeepYawDegrees = 29.03107f;
	constexpr double RidgeKeepUniformScale = 20.5;

	// Offline authority: Tools/cinematic_crag/generated/ridge_crag_placement.json.
	// The real 340k-triangle crag is not in bKeepCutReady.  If this asset is
	// absent or fails to register, the authored keep transaction still commits
	// and the old 84-triangle foundation remains visible as the safe footing.
	// V2: four real-crag pieces form a low outcrop collar instead of one mesa.
	// Locations/scales are from Tools/cinematic_crag/generated/buttress/spec.json
	// (buttress-e).  The default is the imported PBR material; mode 1 is an
	// A/B-only MID derived from the existing distant stone material.
	struct FRidgeCragInstanceDef
	{
		FVector LocationCm;
		float YawDegrees;
		float UniformScale;
	};
	const FRidgeCragInstanceDef RidgeCragInstances[] =
	{
		{FVector(12312.146f, 8209.650f, 2735.612f), 150.0f, 38.0f},
		{FVector(13409.586f, 7181.404f, 2747.186f), 210.0f, 36.0f},
		{FVector(14874.763f, 7049.711f, 2808.760f), 270.0f, 34.0f},
		{FVector(15894.117f, 7638.270f, 2870.334f), 330.0f, 32.0f},
		{FVector(11828.296f, 7097.598f, 2967.233f), 60.0f, 20.0f},
		{FVector(15175.920f, 5953.107f, 996.272f), 240.0f, 18.0f},
		{FVector(17225.997f, 7301.336f, 1514.307f), 300.0f, 16.0f},
	};

	static TAutoConsoleVariable<int32> CVarAshRidgeCragMaterialMode(
		TEXT("ash.RidgeCragMaterialMode"),
		0,
		TEXT("RidgeCrag material A/B: 0=weathered source PBR (default), 1=distant stone MID"),
		ECVF_Cheat);

	// Fitted against the actual RidgeKeep bottom hull and Land edge samples.
	// The keep base is at 50.055 m; the generated foundation reaches 35.17 m
	// (about 2 m into the terrain) and the tower top remains at ~88.82 m.
	const FVector RidgeKeepAnchorCm(14400.0, 9500.0, 5005.52);

	const FLinearColor FallbackAir(0.21156555f, 0.25246403f, 0.30209858f, 1.0f);
}

AAshDistantSceneryOverlay::AAshDistantSceneryOverlay()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	PrimaryActorTick.TickInterval = 0.10f;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("AshDistantSceneryRoot"));
	SetRootComponent(SceneRoot);
	SceneRoot->SetMobility(EComponentMobility::Movable);
}

void AAshDistantSceneryOverlay::BeginPlay()
{
	Super::BeginPlay();

	LoadAssets();
	RefreshAtmosphere(true);
	if (bAssetsLoaded)
	{
		ApplyOverrides();
	}
}

void AAshDistantSceneryOverlay::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	(void)DeltaSeconds;

	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Materials can appear after PIE has started in an editor iteration. Retry
	// cheaply rather than requiring a second play session.
	if (!bAssetsLoaded && World->GetTimeSeconds() >= NextAtmosphereRefresh)
	{
		LoadAssets();
		if (bAssetsLoaded)
		{
			ApplyOverrides();
		}
		NextAtmosphereRefresh = World->GetTimeSeconds() + 2.0f;
	}

	if (bOverridesApplied && World->GetTimeSeconds() >= NextAtmosphereRefresh)
	{
		RefreshAtmosphere(false);
		NextAtmosphereRefresh = World->GetTimeSeconds() + AshDistantScenery::AirParameterRefreshSeconds;
	}
}

void AAshDistantSceneryOverlay::LoadAssets()
{
	if (bAssetsLoaded)
	{
		return;
	}

	const FString MaterialRoot = AshDistantScenery::MaterialRoot;
	const FString MeshRoot = AshDistantScenery::MeshRoot;

	LandMaterial = LoadObject<UMaterialInterface>(nullptr,
		*(MaterialRoot + TEXT("M_AshDistantSceneryLand.M_AshDistantSceneryLand")));
	FirMaterial = LoadObject<UMaterialInterface>(nullptr,
		*(MaterialRoot + TEXT("M_AshDistantSceneryFir.M_AshDistantSceneryFir")));
	StoneMaterial = LoadObject<UMaterialInterface>(nullptr,
		*(MaterialRoot + TEXT("M_AshDistantSceneryStone.M_AshDistantSceneryStone")));
	RoofMaterial = LoadObject<UMaterialInterface>(nullptr,
		*(MaterialRoot + TEXT("M_AshDistantSceneryRoof.M_AshDistantSceneryRoof")));

	FirNearMesh = LoadObject<UStaticMesh>(nullptr,
		*(MeshRoot + TEXT("SM_AshDistantFirNear.SM_AshDistantFirNear")));
	FirFarMesh = LoadObject<UStaticMesh>(nullptr,
		*(MeshRoot + TEXT("SM_AshDistantFirFar.SM_AshDistantFirFar")));

	if (!FParse::Param(FCommandLine::Get(), TEXT("AshReviewLegacyForest")))
	{
		StormFirMesh = LoadObject<UStaticMesh>(nullptr,
			TEXT("/Game/ThreePlayable/CinematicDressing/SM_StormFir.SM_StormFir"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	if (!LandMaterial || !FirMaterial || !StoneMaterial || !RoofMaterial)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("AshDistantScenery: new ThreePlayable/DistantScenery material assets are missing; original scenery remains active."));
		return;
	}

	LandMID = CreateMID(LandMaterial, 1.0f);
	FirMID = CreateMID(FirMaterial, 1.0f);
	StoneMID = CreateMID(StoneMaterial, 0.80f);
	RidgeCragStoneMID = CreateMID(StoneMaterial, 0.88f);
	if (RidgeCragStoneMID)
	{
		RidgeCragStoneMID->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.82f, 0.84f, 0.86f));
	}
	RoofMID = CreateMID(RoofMaterial, 0.80f);
	auto* Apertures = LoadObject<UMaterialInterface>(nullptr,
        *(MaterialRoot + TEXT("M_AshDistantSceneryApertures.M_AshDistantSceneryApertures")));
	AperturesMID = Apertures ? UMaterialInstanceDynamic::Create(Apertures, this) : nullptr;
	bAssetsLoaded = LandMID && FirMID && StoneMID && RoofMID && AperturesMID;
	if (!bAssetsLoaded)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("AshDistantScenery: could not create dynamic materials; original scenery remains active."));
		return;
	}

	const FString KeepCutRoot = AshDistantScenery::KeepCutRoot;
	StoneKeepCutMesh = LoadObject<UStaticMesh>(nullptr,
		*(KeepCutRoot + TEXT("SM_Stone_KeepCut.SM_Stone_KeepCut")), nullptr, LOAD_NoWarn | LOAD_Quiet);
	RoofKeepCutMesh = LoadObject<UStaticMesh>(nullptr,
		*(KeepCutRoot + TEXT("SM_Roof_KeepCut.SM_Roof_KeepCut")), nullptr, LOAD_NoWarn | LOAD_Quiet);
	AperturesKeepCutMesh = LoadObject<UStaticMesh>(nullptr,
		*(KeepCutRoot + TEXT("SM_Apertures_KeepCut.SM_Apertures_KeepCut")), nullptr, LOAD_NoWarn | LOAD_Quiet);
	RidgeKeepMesh = LoadObject<UStaticMesh>(nullptr,
		AshDistantScenery::RidgeKeepAsset, nullptr, LOAD_NoWarn | LOAD_Quiet);
	RidgeKeepFoundationMesh = LoadObject<UStaticMesh>(nullptr,
		*(KeepCutRoot + TEXT("SM_RidgeKeepFoundation.SM_RidgeKeepFoundation")), nullptr, LOAD_NoWarn | LOAD_Quiet);
	RidgeCragMesh = LoadObject<UStaticMesh>(nullptr,
		AshDistantScenery::RidgeCragAsset, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (RidgeCragMesh)
	{
		const FBox CragBounds = RidgeCragMesh->GetBoundingBox();
		const FVector CragSize = CragBounds.GetSize();
		if (!CragBounds.IsValid || FMath::Min3(CragSize.X, CragSize.Y, CragSize.Z) <= KINDA_SMALL_NUMBER)
		{
			UE_LOG(LogTemp, Warning,
				TEXT("AshDistantScenery: SM_RidgeCrag has invalid bounds; using the safe foundation fallback."));
			RidgeCragMesh = nullptr;
		}
	}
	bKeepCutReady = StoneKeepCutMesh && RoofKeepCutMesh && AperturesKeepCutMesh && RidgeKeepFoundationMesh && RidgeKeepMesh;
	if (!bKeepCutReady)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("AshDistantScenery: KeepCut, SM_RidgeKeepFoundation, or CinematicDressing/SM_RidgeKeep is missing; the original keep remains active."));
	}
	else if (!RidgeCragMesh)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("AshDistantScenery: SM_RidgeCrag is missing; the safe 84-triangle foundation remains visible and the keep transaction continues."));
	}

	if (!FirNearMesh || !FirFarMesh)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("AshDistantScenery: spruce LOD meshes are missing; color/exposure fix still applies to the original trees."));
	}
}

void AAshDistantSceneryOverlay::ApplyOverrides()
{
	if (bOverridesApplied || !GetWorld())
	{
		return;
	}

	int32 MaterialOverrides = 0;
	int32 KeepCutSwaps = 0;
	int32 TreeOverrides = 0;
	int32 TreeInstances = 0;
	UStaticMeshComponent* StoneSource = nullptr;
	UStaticMeshComponent* RoofSource = nullptr;
	UStaticMeshComponent* AperturesSource = nullptr;
	bool bDuplicateKeepSource = false;

	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		TInlineComponentArray<UStaticMeshComponent*> Components(*It);
		for (UStaticMeshComponent* Component : Components)
		{
			if (!Component || Component->ComponentHasTag(TEXT("AshKeepCutRenderer")))
			{
				continue;
			}

			const ESceneryKind Kind = ClassifyMesh(Component->GetStaticMesh());
			if (Kind == ESceneryKind::Other)
			{
				continue;
			}

			UMaterialInstanceDynamic* MID = nullptr;
			float AerialDensity = 1.0f;
			switch (Kind)
			{
			case ESceneryKind::Land:
				MID = LandMID;
				break;
			case ESceneryKind::FirNear:
			case ESceneryKind::FirFar:
				MID = FirMID;
				break;
			case ESceneryKind::Stone:
				MID = StoneMID;
				AerialDensity = 0.80f;
				break;
			case ESceneryKind::Apertures:
                MID = AperturesMID;
                break;
			case ESceneryKind::Roof:
				MID = RoofMID;
				AerialDensity = 0.80f;
				break;
			default:
				break;
			}

			if (!MID)
			{
				continue;
			}

			if (Kind != ESceneryKind::Apertures) MID->SetScalarParameterValue(TEXT("AerialDensity"), AerialDensity);
			Component->SetMaterial(0, MID);
			++MaterialOverrides;

			if (Kind == ESceneryKind::Stone)
			{
				if (StoneSource) bDuplicateKeepSource = true; else StoneSource = Component;
			}
			else if (Kind == ESceneryKind::Roof)
			{
				if (RoofSource) bDuplicateKeepSource = true; else RoofSource = Component;
			}
			else if (Kind == ESceneryKind::Apertures)
			{
				if (AperturesSource) bDuplicateKeepSource = true; else AperturesSource = Component;
			}

			if (Kind == ESceneryKind::FirNear || Kind == ESceneryKind::FirFar)
			{
				if (UInstancedStaticMeshComponent* ISM = Cast<UInstancedStaticMeshComponent>(Component))
				{
					const UStaticMesh* Replacement = Kind == ESceneryKind::FirNear ? FirNearMesh.Get() : FirFarMesh.Get();
					if (Replacement)
					{
						const int32 Added = CreateTreeOverlay(ISM, Kind);
						TreeInstances += Added;
						TreeOverrides += Added > 0 ? 1 : 0;
					}
				}
			}
		}
	}

	if (bKeepCutReady)
	{
		if (!bDuplicateKeepSource && StoneSource && RoofSource && AperturesSource)
		{
			// Atomic renderer transaction: commit only after all three KeepCut
			// renderers and the keep + safe-footing layers register.  The crag is
			// optional and cannot veto the transaction.
			KeepCutSwaps = TryApplyKeepCutTransaction(StoneSource, RoofSource, AperturesSource) ? 3 : 0;
		}
		else
		{
			UE_LOG(LogTemp, Warning,
				TEXT("AshDistantScenery: expected exactly one Stone/Roof/Apertures keep source; retaining original keep."));
		}
	}

	if (StormFirInstances > 0)
	{
		UE_LOG(LogTemp, Display, TEXT("ASH_STORM_FIR_MOUNTED mature_instances=%d total_forest=%d"), StormFirInstances, TreeInstances);
	}
	bOverridesApplied = true;
	RefreshAtmosphere(true);
	UE_LOG(LogTemp, Display,
		TEXT("AshDistantScenery: runtime overrides applied to %d components; %d branch-cluster tree sectors (%d trees)."),
		MaterialOverrides, TreeOverrides, TreeInstances);
	if (bKeepCutReady)
	{
		UE_LOG(LogTemp, Display,
			TEXT("AshDistantScenery: keep cut atomic replacement=%s (%d source component(s)); RidgeKeep=%s; foundation=%s; RidgeCrag=%s."),
			KeepCutSwaps == 3 ? TEXT("success") : TEXT("fallback"), KeepCutSwaps,
			RidgeKeepComponent ? TEXT("attached") : TEXT("fallback"),
			RidgeKeepFoundationComponent ? TEXT("attached") : TEXT("fallback"),
			RidgeCragComponent ? TEXT("attached") : TEXT("safe foundation fallback"));
	}
}

void AAshDistantSceneryOverlay::DestroyKeepReplacement()
{
	for (TObjectPtr<UStaticMeshComponent> Renderer : KeepCutRenderers)
	{
		if (Renderer)
		{
			Renderer->DestroyComponent();
		}
	}
	KeepCutRenderers.Reset();

	if (RidgeCragComponent)
	{
		RidgeCragComponent->DestroyComponent();
		RidgeCragComponent = nullptr;
	}
	if (RidgeKeepFoundationComponent)
	{
		RidgeKeepFoundationComponent->DestroyComponent();
		RidgeKeepFoundationComponent = nullptr;
	}
	if (RidgeKeepComponent)
	{
		RidgeKeepComponent->DestroyComponent();
		RidgeKeepComponent = nullptr;
	}
}

bool AAshDistantSceneryOverlay::AttachRidgeKeep()
{
	if (RidgeKeepComponent && RidgeKeepFoundationComponent)
	{
		return true;
	}
	if (RidgeKeepComponent || RidgeKeepFoundationComponent || RidgeCragComponent)
	{
		DestroyKeepReplacement();
		return false;
	}
	if (!RidgeKeepMesh || !RidgeKeepFoundationMesh || !StoneMID || !SceneRoot)
	{
		return false;
	}

	const FBox LocalBounds = RidgeKeepMesh->GetBoundingBox();
	const FVector LocalSize = LocalBounds.GetSize();
	if (!LocalBounds.IsValid || LocalSize.X <= KINDA_SMALL_NUMBER || LocalSize.Y <= KINDA_SMALL_NUMBER || LocalSize.Z <= KINDA_SMALL_NUMBER)
	{
		UE_LOG(LogTemp, Warning, TEXT("AshDistantScenery: SM_RidgeKeep has invalid bounds; keeping original keep."));
		return false;
	}

	const double Scale = AshDistantScenery::RidgeKeepUniformScale;
	const FRotator Rotation(0.0, AshDistantScenery::RidgeKeepYawDegrees, 0.0);
	const FVector LocalCenter = LocalBounds.GetCenter();
	const FVector RotatedCenter = Rotation.RotateVector(FVector(LocalCenter.X, LocalCenter.Y, 0.0) * Scale);
	const FVector Anchor = AshDistantScenery::RidgeKeepAnchorCm;
	const FVector Location(
		Anchor.X - RotatedCenter.X,
		Anchor.Y - RotatedCenter.Y,
		Anchor.Z - LocalBounds.Min.Z * Scale);

	RidgeKeepComponent = NewObject<UStaticMeshComponent>(this, TEXT("AshRidgeKeepReplacement"), RF_Transient);
	RidgeKeepFoundationComponent = NewObject<UStaticMeshComponent>(this, TEXT("AshRidgeKeepFoundation"), RF_Transient);
	if (RidgeCragMesh)
	{
		RidgeCragComponent = NewObject<UInstancedStaticMeshComponent>(this, TEXT("AshRidgeCrag"), RF_Transient);
		if (!RidgeCragComponent)
		{
			UE_LOG(LogTemp, Warning,
				TEXT("AshDistantScenery: could not create the SM_RidgeCrag component; keeping the safe foundation visible."));
		}
	}
	if (!RidgeKeepComponent || !RidgeKeepFoundationComponent)
	{
		DestroyKeepReplacement();
		return false;
	}

	auto ConfigureRenderer = [&](
		UStaticMeshComponent* Component,
		UStaticMesh* Mesh,
		const TCHAR* Tag,
		const FVector& ComponentLocation,
		const FRotator& ComponentRotation,
		const double ComponentScale)
	{
		AddInstanceComponent(Component);
		Component->SetupAttachment(SceneRoot);
		Component->SetMobility(EComponentMobility::Movable);
		Component->SetStaticMesh(Mesh);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetGenerateOverlapEvents(false);
		Component->SetCanEverAffectNavigation(false);
		Component->SetCastShadow(true);
		Component->SetCastHiddenShadow(false);
		Component->SetReceivesDecals(false);
		Component->ComponentTags.Add(Tag);
		Component->SetWorldScale3D(FVector(ComponentScale));
		Component->SetWorldLocationAndRotation(ComponentLocation, ComponentRotation);
	};

	ConfigureRenderer(RidgeKeepComponent.Get(), RidgeKeepMesh.Get(), TEXT("AshRidgeKeepReplacement"), Location, Rotation, Scale);
	// Source PBR normals and albedo are kept on both meshes. The ridge finish
	// keys damp seams to the face and terrain, not to a screen-space grade.
	if (auto* Finish = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/ThreePlayable/DistantScenery/Materials/MI_AW_RidgeKeepWeather.MI_AW_RidgeKeepWeather")))
		RidgeKeepComponent->SetMaterial(0,Finish);
	ConfigureRenderer(RidgeKeepFoundationComponent.Get(), RidgeKeepFoundationMesh.Get(), TEXT("AshRidgeKeepFoundation"), Location, Rotation, Scale);
	RidgeKeepFoundationComponent->SetMaterial(0, StoneMID);

	if (RidgeCragComponent)
	{
		ConfigureRenderer(
			RidgeCragComponent,
			RidgeCragMesh.Get(),
			TEXT("AshRidgeCrag"),
			FVector::ZeroVector,
			FRotator::ZeroRotator,
			1.0);
	}

	RidgeKeepComponent->RegisterComponent();
	RidgeKeepFoundationComponent->RegisterComponent();
	if (!RidgeKeepComponent->IsRegistered() || !RidgeKeepFoundationComponent->IsRegistered())
	{
		UE_LOG(LogTemp, Warning, TEXT("AshDistantScenery: could not register both RidgeKeep layers; keeping original keep."));
		DestroyKeepReplacement();
		return false;
	}

	bool bCragRegistered = false;
	if (RidgeCragComponent)
	{
		RidgeCragComponent->RegisterComponent();
		bCragRegistered = RidgeCragComponent->IsRegistered();
		if (bCragRegistered)
		{
			TArray<FTransform> CragTransforms;
			CragTransforms.Reserve(UE_ARRAY_COUNT(AshDistantScenery::RidgeCragInstances));
			for (const AshDistantScenery::FRidgeCragInstanceDef& Def : AshDistantScenery::RidgeCragInstances)
			{
				CragTransforms.Emplace(
					FRotator(0.0, Def.YawDegrees, 0.0),
					Def.LocationCm,
					FVector(Def.UniformScale));
			}
			RidgeCragComponent->AddInstances(CragTransforms, false, true, false);
			bCragRegistered = RidgeCragComponent->GetInstanceCount() == CragTransforms.Num();
		}
		if (!bCragRegistered)
		{
			UE_LOG(LogTemp, Warning,
				TEXT("AshDistantScenery: SM_RidgeCrag instances failed; keeping the safe 84-triangle foundation visible."));
			RidgeCragComponent->DestroyComponent();
			RidgeCragComponent = nullptr;
		}
		else if (AshDistantScenery::CVarAshRidgeCragMaterialMode.GetValueOnGameThread() == 1 && RidgeCragStoneMID)
		{
			RidgeCragComponent->SetMaterial(0, RidgeCragStoneMID);
		}
		else if (auto* Finish = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/ThreePlayable/DistantScenery/Materials/MI_AW_RidgeCragWeather.MI_AW_RidgeCragWeather")))
		{
			RidgeCragComponent->SetMaterial(0,Finish);
		}
	}

	// The old foundation is a registered fallback, but it must not render when
	// the real crag is live.  This is the only place its visibility changes.
	RidgeKeepFoundationComponent->SetVisibility(!bCragRegistered, false);
	RidgeKeepFoundationComponent->SetCastShadow(!bCragRegistered);
	RidgeKeepFoundationComponent->SetHiddenInGame(bCragRegistered);

	RidgeKeepComponent->MarkRenderStateDirty();
	RidgeKeepFoundationComponent->MarkRenderStateDirty();
	if (RidgeCragComponent)
	{
		RidgeCragComponent->MarkRenderStateDirty();
	}
	UE_LOG(LogTemp, Display,
		TEXT("AshDistantScenery: RidgeKeep + %s attached (top %.1f cm; foundation %s). V2 crag instances=%d materialMode=%d."),
		bCragRegistered ? TEXT("SM_RidgeCrag V2") : TEXT("safe foundation fallback"),
		Anchor.Z + LocalSize.Z * Scale,
		bCragRegistered ? TEXT("hidden") : TEXT("visible"),
		RidgeCragComponent ? RidgeCragComponent->GetInstanceCount() : 0,
		AshDistantScenery::CVarAshRidgeCragMaterialMode.GetValueOnGameThread());
	return true;
}

bool AAshDistantSceneryOverlay::TryApplyKeepCutTransaction(
	UStaticMeshComponent* StoneSource,
	UStaticMeshComponent* RoofSource,
	UStaticMeshComponent* AperturesSource)
{
	if (!StoneSource || !RoofSource || !AperturesSource || !StoneKeepCutMesh || !RoofKeepCutMesh
		|| !AperturesKeepCutMesh || !StoneMID || !RoofMID || !AperturesMID || !SceneRoot)
	{
		return false;
	}

	if (!AttachRidgeKeep())
	{
		return false;
	}

	struct FEntry
	{
		UStaticMeshComponent* Source;
		UStaticMesh* Mesh;
		UMaterialInstanceDynamic* Material;
		const TCHAR* Tag;
	};
	const FEntry Entries[] =
	{
		{StoneSource, StoneKeepCutMesh.Get(), StoneMID.Get(), TEXT("AshKeepCutStone")},
		{RoofSource, RoofKeepCutMesh.Get(), RoofMID.Get(), TEXT("AshKeepCutRoof")},
		{AperturesSource, AperturesKeepCutMesh.Get(), AperturesMID.Get(), TEXT("AshKeepCutApertures")},
	};

	TArray<UStaticMeshComponent*> CreatedRenderers;
	auto CleanupFailedTransaction = [&]()
	{
		for (UStaticMeshComponent* Renderer : CreatedRenderers)
		{
			if (Renderer)
			{
				Renderer->DestroyComponent();
			}
		}
		DestroyKeepReplacement();
	};

	for (const FEntry& Entry : Entries)
	{
		const FName UniqueName = MakeUniqueObjectName(this, UStaticMeshComponent::StaticClass(), FName(Entry.Tag));
		UStaticMeshComponent* Renderer = NewObject<UStaticMeshComponent>(this, UniqueName, RF_Transient);
		if (!Renderer)
		{
			CleanupFailedTransaction();
			return false;
		}

		AddInstanceComponent(Renderer);
		Renderer->SetupAttachment(SceneRoot);
		Renderer->SetMobility(EComponentMobility::Movable);
		Renderer->SetStaticMesh(Entry.Mesh);
		Renderer->SetMaterial(0, Entry.Material);
		Renderer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Renderer->SetGenerateOverlapEvents(false);
		Renderer->SetCanEverAffectNavigation(false);
		Renderer->SetCastShadow(Entry.Source->CastShadow);
		Renderer->SetCastHiddenShadow(false);
		Renderer->SetReceivesDecals(Entry.Source->bReceivesDecals);
		Renderer->SetRenderCustomDepth(Entry.Source->bRenderCustomDepth);
		Renderer->SetCustomDepthStencilValue(Entry.Source->CustomDepthStencilValue);
		Renderer->ComponentTags.Add(TEXT("AshKeepCutRenderer"));
		Renderer->ComponentTags.Add(Entry.Tag);
		Renderer->SetWorldLocationAndRotation(Entry.Source->GetComponentLocation(), Entry.Source->GetComponentRotation());
		Renderer->SetWorldScale3D(Entry.Source->GetComponentScale());
		Renderer->RegisterComponent();
		if (!Renderer->IsRegistered())
		{
			CleanupFailedTransaction();
			return false;
		}
		Renderer->MarkRenderStateDirty();
		CreatedRenderers.Add(Renderer);
	}

	// Commit only after all three renderers and the keep + safe-footing layers
	// exist.  A missing crag may hide only the foundation, never the keep.
	for (const FEntry& Entry : Entries)
	{
		Entry.Source->SetVisibility(false, false);
		Entry.Source->SetCastShadow(false);
		Entry.Source->SetCastHiddenShadow(false);
	}
	for (UStaticMeshComponent* Renderer : CreatedRenderers)
	{
		KeepCutRenderers.Add(Renderer);
	}
	return true;
}

int32 AAshDistantSceneryOverlay::CreateTreeOverlay(
	UInstancedStaticMeshComponent* Source,
	const ESceneryKind Kind)
{
	if (!Source || !FirMID || !SceneRoot)
	{
		return 0;
	}

	UStaticMesh* Replacement = Kind == ESceneryKind::FirNear ? FirNearMesh.Get() : FirFarMesh.Get();
	const int32 InstanceCount = Source->GetInstanceCount();
	if (!Replacement || InstanceCount <= 0 || Source->NumCustomDataFloats < 3
		|| Source->PerInstanceSMCustomData.Num() != InstanceCount * Source->NumCustomDataFloats)
	{
		return 0;
	}

	const FName BaseName = Kind == ESceneryKind::FirNear
		? FName(TEXT("AshDistantFirNear"))
		: FName(TEXT("AshDistantFirFar"));
	const FName UniqueName = MakeUniqueObjectName(this, UInstancedStaticMeshComponent::StaticClass(), BaseName);

	UInstancedStaticMeshComponent* Overlay = NewObject<UInstancedStaticMeshComponent>(this, UniqueName);
	if (!Overlay)
	{
		return 0;
	}

	Overlay->SetFlags(RF_Transient);
	Overlay->SetupAttachment(SceneRoot);
	Overlay->SetMobility(EComponentMobility::Movable);
	Overlay->SetStaticMesh(Replacement);
	Overlay->SetMaterial(0, FirMID);
	Overlay->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Overlay->SetGenerateOverlapEvents(false);
	Overlay->SetCastShadow(false);
	Overlay->SetCanEverAffectNavigation(false);
	Overlay->SetNumCustomDataFloats(3);
	Overlay->RegisterComponent();

	TArray<FTransform> Transforms;
	Transforms.Reserve(InstanceCount);
	for (int32 Index = 0; Index < InstanceCount; ++Index)
	{
		FTransform Transform;
		if (!Source->GetInstanceTransform(Index, Transform, true))
		{
			Overlay->DestroyComponent();
			return 0;
		}
		Transforms.Add(Transform);
	}

	TBitArray<> HeroMask;
	UInstancedStaticMeshComponent* Stand = Kind == ESceneryKind::FirNear
		? AshMountStormFirStand(*this, *SceneRoot, StormFirMesh, Transforms, HeroMask) : nullptr;
	TArray<FTransform> Background;
	TArray<float> Colors;
	Background.Reserve(InstanceCount);
	Colors.Reserve(3 * InstanceCount);
	for (int32 Index = 0; Index < InstanceCount; ++Index)
	{
		if (Stand && HeroMask[Index]) continue;
		Background.Add(Transforms[Index]);
		const int32 Src = Index * Source->NumCustomDataFloats;
		Colors.Append(&Source->PerInstanceSMCustomData[Src], 3);
	}
	if (Background.Num()) Overlay->AddInstances(Background, false, true, false);
	if (!Overlay->IsRegistered() || Overlay->GetInstanceCount() != Background.Num())
	{
		if (Stand) Stand->DestroyComponent();
		Overlay->DestroyComponent();
		return 0; // Keep the unsplit source visible.
	}
	Overlay->PerInstanceSMCustomData = MoveTemp(Colors);
	if (Stand) { TreeOverlays.Add(Stand); StormFirInstances += Stand->GetInstanceCount(); }
	Overlay->MarkRenderStateDirty();

	TreeOverlays.Add(Overlay);
	Source->SetVisibility(false, true);
	return InstanceCount;
}

void AAshDistantSceneryOverlay::RefreshAtmosphere(const bool bForce)
{
	if (!LandMID || !FirMID || !StoneMID || !RoofMID)
	{
		return;
	}

	(void)bForce;

	float NightAmount = 0.0f;
	FLinearColor AirColor = AshDistantScenery::FallbackAir;

	if (AAshAtmosphereDirector* Director = FindAtmosphere())
	{
		const FAshAtmosphereSkyKey Sky = Director->GetCurrentSkyKey();

		// These fields are already linear in the UE atmosphere rig. Do not apply
		// sRGB->linear conversion or a second gamma here.
		NightAmount = FMath::Clamp(Sky.StarIntensity, 0.0f, 1.0f);
		FLinearColor Air = Sky.FogColor * FMath::Lerp(0.79f, 1.0f, NightAmount);
		const float HorizonMix = 0.09f + 0.26f * NightAmount;
		Air = FLinearColor(
			FMath::Lerp(Air.R, Sky.HorizonColor.R, HorizonMix),
			FMath::Lerp(Air.G, Sky.HorizonColor.G, HorizonMix),
			FMath::Lerp(Air.B, Sky.HorizonColor.B, HorizonMix),
			1.0f);
		Air *= 1.0f + 0.85f * NightAmount;
		Air.A = 1.0f;
		AirColor = Air;
	}

	if (AperturesMID) AperturesMID->SetScalarParameterValue(TEXT("NightAmount"), NightAmount);
	for (UMaterialInstanceDynamic* MID : {LandMID.Get(), FirMID.Get(), StoneMID.Get(), RoofMID.Get(), RidgeCragStoneMID.Get()})
	{
		if (MID)
		{
			MID->SetVectorParameterValue(TEXT("AirColor"), AirColor);
			MID->SetScalarParameterValue(TEXT("NightAmount"), NightAmount);
		}
	}
}

AAshAtmosphereDirector* AAshDistantSceneryOverlay::FindAtmosphere()
{
	if (Atmosphere.IsValid())
	{
		return Atmosphere.Get();
	}

	if (UWorld* World = GetWorld())
	{
		TActorIterator<AAshAtmosphereDirector> It(World);
		if (It)
		{
			Atmosphere = *It;
			return Atmosphere.Get();
		}
	}

	return nullptr;
}

UMaterialInstanceDynamic* AAshDistantSceneryOverlay::CreateMID(
	UMaterialInterface* Base,
	const float AerialDensity)
{
	UMaterialInstanceDynamic* MID = Base ? UMaterialInstanceDynamic::Create(Base, this) : nullptr;
	if (MID)
	{
		MID->SetVectorParameterValue(TEXT("Tint"), FLinearColor::White);
		MID->SetVectorParameterValue(TEXT("AirColor"), AshDistantScenery::FallbackAir);
		MID->SetScalarParameterValue(TEXT("NightAmount"), 0.0f);
		MID->SetScalarParameterValue(TEXT("AerialDensity"), AerialDensity);
		MID->SetScalarParameterValue(TEXT("ExposureStability"), 1.0f);
	}
	return MID;
}

AAshDistantSceneryOverlay::ESceneryKind AAshDistantSceneryOverlay::ClassifyMesh(const UStaticMesh* Mesh)
{
	if (!Mesh)
	{
		return ESceneryKind::Other;
	}

	const FString Path = Mesh->GetPathName();
	const bool bOriginal = Path.Contains(AshDistantScenery::OriginalSceneryRoot);
	const bool bKeepCut = Path.Contains(AshDistantScenery::KeepCutRoot);
	if (!bOriginal && !bKeepCut)
	{
		return ESceneryKind::Other;
	}

	const FString Name = Mesh->GetName();
	if (bOriginal && Name.StartsWith(TEXT("SM_Land_")))
	{
		return ESceneryKind::Land;
	}
	if (bOriginal && Name == TEXT("SM_FirNear"))
	{
		return ESceneryKind::FirNear;
	}
	if (bOriginal && Name == TEXT("SM_FirFar"))
	{
		return ESceneryKind::FirFar;
	}
	if (Name == TEXT("SM_Stone") || Name == TEXT("SM_Stone_KeepCut"))
	{
		return ESceneryKind::Stone;
	}
	if (Name == TEXT("SM_Apertures") || Name == TEXT("SM_Apertures_KeepCut"))
	{
		return ESceneryKind::Apertures;
	}
	if (Name == TEXT("SM_Roof") || Name == TEXT("SM_Roof_KeepCut"))
	{
		return ESceneryKind::Roof;
	}
	return ESceneryKind::Other;
}
