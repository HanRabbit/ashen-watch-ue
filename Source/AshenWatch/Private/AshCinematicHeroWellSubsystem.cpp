#include "AshCinematicHeroWellSubsystem.h"
#include "AshHorizonCrest.h"
#include "AshChoirBanner.h"
#include "AshChapelCarving.h"
#include "AshChoirSconce.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "TimerManager.h"
#include "UObject/UObjectGlobals.h"

namespace
{
	const TCHAR* const LegacyWellPackage = TEXT("/Game/ThreeOriginal/well/well/StaticMeshes/well");
	const TCHAR* const HeroWellPackage = TEXT("/Game/ThreePlayable/CinematicHero/StaticMeshes/SM_AW_CinematicHero_Well");
	const TCHAR* const ExpectedHeroMaterial = TEXT("/Game/ThreePlayable/CinematicHero/Materials/M_AW_CinematicHero_Well");
	const TCHAR* const HeroVisualTag = TEXT("AshCinematicHeroWellVisual");

	// The Hyper3D gable and bucket face glTF -Z (Unreal -Y), toward the courtyard
	// approach. Keep this zero until a visual review requests a different staging.
	constexpr float HeroYawOffsetDegrees = 0.0f;

	// The authored source is 300,000 triangles. The import contract is a full
	// percent=1.0 fallback and a high-density Nanite build. These thresholds are
	// deliberately separate. GetNumNaniteTriangles() is Nanite INPUT triangles,
	// not the build log's cluster-stream count and not the fallback LOD count.
	constexpr int32 MinimumFullFallbackTriangles = 290000;
	constexpr int32 MinimumNaniteInputTriangles = 290000;

	// Hyper3D is authored around a normalized ~1.9 m height. Uniform scaling to
	// the legacy visual height preserves proportions; this compact well is about
	// 19-25% narrower than the old apron/roof, so allow shrink but reject growth
	// that would indicate an included ground plane or a duplicate skirt.
	constexpr float MaxPlanarShrink = 0.30f;
	constexpr float MaxPlanarGrowth = 0.10f;
	constexpr float MinSourceHeightToPlan = 0.85f;
	constexpr float MaxSourceHeightToPlan = 1.45f;
	constexpr float MaxAnchorErrorCm = 1.0f;

	FString WellObjectPathFromPackage(const TCHAR* PackagePath)
	{
		const FString Package(PackagePath);
		return FString::Printf(TEXT("%s.%s"), *Package, *FPackageName::GetShortName(Package));
	}

	FString WellMaterialPackage(const UMaterialInterface* Material)
	{
		return Material && Material->GetPackage() ? Material->GetPackage()->GetName() : FString();
	}

	struct FLegacyWell
	{
		AActor* Actor = nullptr;
		UStaticMeshComponent* Component = nullptr;
	};

	bool FindLegacyWell(UWorld& World, FLegacyWell& OutWell)
	{
		TArray<FLegacyWell> Matches;
		for (TActorIterator<AActor> ActorIt(&World); ActorIt; ++ActorIt)
		{
			TArray<UStaticMeshComponent*> Components;
			ActorIt->GetComponents(Components);
			for (UStaticMeshComponent* Component : Components)
			{
				if (!Component || !Component->GetStaticMesh())
				{
					continue;
				}
				const FString MeshPackage = Component->GetStaticMesh()->GetPackage()->GetName();
				if (MeshPackage == LegacyWellPackage)
				{
					Matches.Add({*ActorIt, Component});
				}
			}
		}

		if (Matches.Num() != 1)
		{
			UE_LOG(LogTemp, Warning,
				TEXT("ASH_CINEMATIC_HERO_WELL_SKIPPED expected one legacy well mesh, found %d; nothing changed."),
				Matches.Num());
			return false;
		}
		OutWell = Matches[0];
		return true;
	}

	bool HasHeroVisual(const AActor& Actor)
	{
		TArray<UStaticMeshComponent*> Components;
		Actor.GetComponents(Components);
		for (const UStaticMeshComponent* Component : Components)
		{
			if (Component && Component->ComponentHasTag(FName(HeroVisualTag)))
			{
				return true;
			}
		}
		return false;
	}
}

void UAshCinematicHeroWellSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	// PIE names are UEDPIE_0_ThreePlayable; packaged names are ThreePlayable.
	if (!InWorld.GetMapName().Contains(TEXT("ThreePlayable")))
	{
		return;
	}

	AshAssembleHorizonCrest(InWorld);
	AshMountChapelCarving(InWorld);
	AshMountChoirSconce(InWorld);
	AshMountChoirBanner(InWorld);
	PlayableWorld = &InWorld;
	// Let the legacy material subsystem finish its existing pass first. The old
	// mesh remains present (only hidden visually), so existing cook/smoke log
	// expectations and collision ownership stay stable.
	InWorld.GetTimerManager().SetTimerForNextTick(
		FTimerDelegate::CreateUObject(this, &UAshCinematicHeroWellSubsystem::TryMountWell));
}

void UAshCinematicHeroWellSubsystem::TryMountWell()
{
	if (bMountAttempted)
	{
		return;
	}
	bMountAttempted = true;

	UWorld* World = PlayableWorld.Get();
	if (!World || !World->IsGameWorld())
	{
		return;
	}

	FLegacyWell Legacy;
	if (!FindLegacyWell(*World, Legacy) || !IsValid(Legacy.Actor) || !IsValid(Legacy.Component))
	{
		return;
	}
	if (HasHeroVisual(*Legacy.Actor))
	{
		return;
	}

	UStaticMesh* HeroMesh = LoadObject<UStaticMesh>(
		nullptr,
		*WellObjectPathFromPackage(HeroWellPackage),
		nullptr,
		LOAD_NoWarn | LOAD_Quiet);
	if (!HeroMesh)
	{
		UE_LOG(LogTemp, Display,
			TEXT("ASH_CINEMATIC_HERO_WELL_SKIPPED missing %s; legacy visible mesh and collision preserved."),
			HeroWellPackage);
		return;
	}

	const FString HeroPackage = HeroMesh->GetPackage() ? HeroMesh->GetPackage()->GetName() : FString();
	if (!HeroPackage.StartsWith(TEXT("/Game/ThreePlayable/CinematicHero/")))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("ASH_CINEMATIC_HERO_WELL_SKIPPED unexpected hero package %s; legacy well preserved."),
			*HeroPackage);
		return;
	}

	// GetNumTriangles(0) is fallback LOD0. GetNumNaniteTriangles() is the
	// Nanite INPUT triangle count (source density), not the cluster-stream count
	// printed by the static mesh builder. Accept valid high-density Nanite data
	// or a full percent=1.0 fallback. This keeps non-Nanite cook targets from
	// silently showing the 9.7k auto fallback.
	const int32 FallbackTriangles = HeroMesh->GetNumTriangles(0);
	const int32 NaniteInputTriangles = HeroMesh->GetNumNaniteTriangles();
	const bool bFullFallback = FallbackTriangles >= MinimumFullFallbackTriangles;
	const bool bHighNanite =
		HeroMesh->HasValidNaniteData() && NaniteInputTriangles >= MinimumNaniteInputTriangles;
	if (!bHighNanite && !bFullFallback)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("ASH_CINEMATIC_HERO_WELL_SKIPPED render density gate: fallback_lod0=%d (min %d), nanite_input=%d (min %d), valid_nanite=%d; legacy well preserved."),
			FallbackTriangles, MinimumFullFallbackTriangles,
			NaniteInputTriangles, MinimumNaniteInputTriangles,
			HeroMesh->HasValidNaniteData() ? 1 : 0);
		return;
	}
	const TCHAR* const RenderPath =
		bHighNanite ? (bFullFallback ? TEXT("nanite+full_fallback") : TEXT("nanite"))
		            : TEXT("full_fallback");
	if (bHighNanite && !bFullFallback)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("ASH_CINEMATIC_HERO_WELL_FALLBACK_LOW Nanite path is valid, but fallback LOD0 has only %d triangles. Non-Nanite targets will skip until fallback percent=1.0 is cooked."),
			FallbackTriangles);
	}

	const TArray<FStaticMaterial>& Slots = HeroMesh->GetStaticMaterials();
	if (Slots.Num() != 1)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("ASH_CINEMATIC_HERO_WELL_SKIPPED expected one hero material slot, found %d; legacy well preserved."),
			Slots.Num());
		return;
	}
	for (const FStaticMaterial& Slot : Slots)
	{
		if (!Slot.MaterialInterface)
		{
			UE_LOG(LogTemp, Warning,
				TEXT("ASH_CINEMATIC_HERO_WELL_SKIPPED empty material slot; legacy well preserved."));
			return;
		}
	}

	const UMaterialInterface* HeroMaterial = Slots[0].MaterialInterface;
	const FString HeroMaterialPackage = WellMaterialPackage(HeroMaterial);
	if (HeroMaterialPackage != ExpectedHeroMaterial || !HeroMaterial->IsTwoSided())
	{
		UE_LOG(LogTemp, Warning,
			TEXT("ASH_CINEMATIC_HERO_WELL_SKIPPED material %s is not the expected two-sided hero PBR material %s; legacy well preserved."),
			*HeroMaterialPackage, ExpectedHeroMaterial);
		return;
	}

	const FBox HeroBox = HeroMesh->GetBoundingBox();
	const FVector HeroSize = HeroBox.GetSize();
	if (!HeroBox.IsValid || HeroSize.X < 50.0 || HeroSize.Y < 50.0 || HeroSize.Z < 100.0)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("ASH_CINEMATIC_HERO_WELL_SKIPPED invalid source bounds; legacy well preserved."));
		return;
	}

	const float SourceHeightToPlan = static_cast<float>(
		HeroSize.Z / FMath::Max(0.5 * (HeroSize.X + HeroSize.Y), 1.0));
	if (SourceHeightToPlan < MinSourceHeightToPlan || SourceHeightToPlan > MaxSourceHeightToPlan)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("ASH_CINEMATIC_HERO_WELL_SKIPPED source height/plan ratio %.3f outside [%.2f, %.2f]; legacy well preserved."),
			SourceHeightToPlan, MinSourceHeightToPlan, MaxSourceHeightToPlan);
		return;
	}

	const FTransform LegacyTransform = Legacy.Component->GetComponentTransform();
	const FRotator LegacyRotation = LegacyTransform.Rotator();
	const FVector LegacyScale = LegacyTransform.GetScale3D();
	const bool bUniformLegacyScale =
		FMath::IsNearlyEqual(LegacyScale.X, LegacyScale.Y, 0.001) &&
		FMath::IsNearlyEqual(LegacyScale.Y, LegacyScale.Z, 0.001);
	const bool bYawOnlyLegacyTransform =
		FMath::IsNearlyZero(LegacyRotation.Pitch, 0.01) &&
		FMath::IsNearlyZero(LegacyRotation.Roll, 0.01);
	if (!bUniformLegacyScale || !bYawOnlyLegacyTransform)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("ASH_CINEMATIC_HERO_WELL_SKIPPED legacy transform is not uniform yaw-only; legacy well preserved."));
		return;
	}

	const FBoxSphereBounds LegacyBounds = Legacy.Component->Bounds;
	const FVector LegacySize = LegacyBounds.BoxExtent * 2.0;
	const float UniformScale = static_cast<float>(LegacySize.Z / HeroSize.Z);
	const FVector ScaledHeroSize = HeroSize * UniformScale;
	const float PlanarDriftX = static_cast<float>((ScaledHeroSize.X - LegacySize.X) / LegacySize.X);
	const float PlanarDriftY = static_cast<float>((ScaledHeroSize.Y - LegacySize.Y) / LegacySize.Y);
	if (PlanarDriftX < -MaxPlanarShrink || PlanarDriftX > MaxPlanarGrowth ||
		PlanarDriftY < -MaxPlanarShrink || PlanarDriftY > MaxPlanarGrowth)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("ASH_CINEMATIC_HERO_WELL_SKIPPED planar scale drift x=%+.1f%% y=%+.1f%%; legacy well preserved."),
			PlanarDriftX * 100.0f, PlanarDriftY * 100.0f);
		return;
	}

	AActor* Actor = Legacy.Actor;
	UStaticMeshComponent* HeroComponent = NewObject<UStaticMeshComponent>(Actor, TEXT("AshCinematicHeroWellVisual"));
	if (!HeroComponent)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("ASH_CINEMATIC_HERO_WELL_SKIPPED cannot create visual component; legacy well preserved."));
		return;
	}

	HeroComponent->SetMobility(EComponentMobility::Movable);
	HeroComponent->SetupAttachment(Legacy.Component);
	HeroComponent->SetStaticMesh(HeroMesh);
	HeroComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HeroComponent->SetGenerateOverlapEvents(false);
	HeroComponent->SetCanEverAffectNavigation(false);
	HeroComponent->SetCastShadow(true);
	HeroComponent->SetReceivesDecals(true);
	HeroComponent->ComponentTags.Add(FName(HeroVisualTag));
	Actor->AddInstanceComponent(HeroComponent);
	HeroComponent->RegisterComponent();

	const FRotator DesiredRotation(0.0, LegacyRotation.Yaw + HeroYawOffsetDegrees, 0.0);
	const FVector LocalCenter = HeroBox.GetCenter();
	const FVector RotatedLocalCenter = DesiredRotation.RotateVector(LocalCenter) * UniformScale;
	const double LegacyBottom = LegacyBounds.Origin.Z - LegacyBounds.BoxExtent.Z;
	const FVector DesiredLocation(
		LegacyBounds.Origin.X - RotatedLocalCenter.X,
		LegacyBounds.Origin.Y - RotatedLocalCenter.Y,
		LegacyBottom - HeroBox.Min.Z * UniformScale);

	HeroComponent->SetWorldRotation(DesiredRotation);
	HeroComponent->SetWorldScale3D(FVector(UniformScale));
	HeroComponent->SetWorldLocation(DesiredLocation);
	HeroComponent->UpdateBounds();

	const FBoxSphereBounds PlacedBounds = HeroComponent->Bounds;
	const double PlacedBottom = PlacedBounds.Origin.Z - PlacedBounds.BoxExtent.Z;
	const FVector2D CenterError(
		PlacedBounds.Origin.X - LegacyBounds.Origin.X,
		PlacedBounds.Origin.Y - LegacyBounds.Origin.Y);
	const double BottomError = PlacedBottom - LegacyBottom;
	const double HeightError = PlacedBounds.BoxExtent.Z * 2.0 - LegacySize.Z;
	const bool bPlacementValid =
		FMath::Abs(CenterError.X) <= MaxAnchorErrorCm &&
		FMath::Abs(CenterError.Y) <= MaxAnchorErrorCm &&
		FMath::Abs(BottomError) <= MaxAnchorErrorCm &&
		FMath::Abs(HeightError) <= MaxAnchorErrorCm;

	if (!bPlacementValid)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("ASH_CINEMATIC_HERO_WELL_SKIPPED anchor validation failed center=(%.3f, %.3f) bottom=%.3f height=%.3f; legacy well preserved."),
			CenterError.X, CenterError.Y, BottomError, HeightError);
		HeroComponent->DestroyComponent();
		return;
	}

	// Collision, gameplay ownership, and all other legacy component state stay
	// untouched. Only the old component's rendered surface is hidden.
	Legacy.Component->SetVisibility(false, false);

	UE_LOG(LogTemp, Display,
		TEXT("ASH_CINEMATIC_HERO_WELL_MOUNTED mesh=%s path=%s fallback_lod0_tris=%d nanite_input_tris=%d valid_nanite=%d scale=%.6f source=(%.1f x %.1f x %.1f) cm placed=(%.1f x %.1f x %.1f) cm anchor=(%.2f, %.2f, %.2f) bottom_error=%.4f height_error=%.4f legacy_collision_preserved=1"),
		*HeroPackage,
		RenderPath,
		FallbackTriangles,
		NaniteInputTriangles,
		HeroMesh->HasValidNaniteData() ? 1 : 0,
		UniformScale,
		HeroSize.X, HeroSize.Y, HeroSize.Z,
		ScaledHeroSize.X, ScaledHeroSize.Y, ScaledHeroSize.Z,
		LegacyBounds.Origin.X, LegacyBounds.Origin.Y, LegacyBottom,
		BottomError,
		HeightError);
}
