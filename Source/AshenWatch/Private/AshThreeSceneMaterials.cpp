#include "AshThreeSceneMaterials.h"
#include "AshInteriorFinish.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "Misc/CommandLine.h"
#include "UObject/UObjectGlobals.h"

namespace
{
	struct FAshSceneMaterialBinding
	{
		const TCHAR* MeshPackage;
		int32 SlotIndex;
		const TCHAR* SourceMaterialPackage;
		const TCHAR* ReplacementMaterialPackage;
	};

	// Package paths are stable in editor, PIE, cooked, and packaged builds. Slot
	// numbers were checked against the imported StaticMaterials arrays. The
	// source package is retained as a fallback if a future import reorders slots.
	const FAshSceneMaterialBinding GAshSceneMaterialBindings[] =
	{
		// /Game/ThreeOriginal/architecture/architecture/StaticMeshes/architecture
		{TEXT("/Game/ThreeOriginal/architecture/architecture/StaticMeshes/architecture"), 3, TEXT("/Game/ThreeOriginal/architecture/architecture/Materials/architecture_3"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Arch03_Rubble")},
		{TEXT("/Game/ThreeOriginal/architecture/architecture/StaticMeshes/architecture"), 4, TEXT("/Game/ThreeOriginal/architecture/architecture/Materials/architecture_4"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Arch04_RubbleAlt")},
		{TEXT("/Game/ThreeOriginal/architecture/architecture/StaticMeshes/architecture"), 6, TEXT("/Game/ThreeOriginal/architecture/architecture/Materials/architecture_6"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Arch06_Ashlar")},
		{TEXT("/Game/ThreeOriginal/architecture/architecture/StaticMeshes/architecture"), 7, TEXT("/Game/ThreeOriginal/architecture/architecture/Materials/architecture_7"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Arch07_RoughStone")},
		{TEXT("/Game/ThreeOriginal/architecture/architecture/StaticMeshes/architecture"), 8, TEXT("/Game/ThreeOriginal/architecture/architecture/Materials/architecture_8"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Arch08_Trim")},
		{TEXT("/Game/ThreeOriginal/architecture/architecture/StaticMeshes/architecture"), 9, TEXT("/Game/ThreeOriginal/architecture/architecture/Materials/architecture_9"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Arch09_Cobble")},
		{TEXT("/Game/ThreeOriginal/architecture/architecture/StaticMeshes/architecture"), 10, TEXT("/Game/ThreeOriginal/architecture/architecture/Materials/architecture_10"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Arch10_Earth")},
		{TEXT("/Game/ThreeOriginal/architecture/architecture/StaticMeshes/architecture"), 11, TEXT("/Game/ThreeOriginal/architecture/architecture/Materials/architecture_11"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Arch11_Flag")},
		// The GLB baked the web loading brick rather than the asynchronously loaded gatehouse flags.
		{TEXT("/Game/ThreeOriginal/architecture/architecture/StaticMeshes/architecture"), 15, TEXT("/Game/ThreeOriginal/architecture/architecture/Materials/architecture_15"), TEXT("/Game/ThreePlayable/Gatehouse/M_AW_WebGateFlags")},
		{TEXT("/Game/ThreeOriginal/architecture/architecture/StaticMeshes/architecture"), 17, TEXT("/Game/ThreeOriginal/architecture/architecture/Materials/architecture_17"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Arch17_Oak")},
		{TEXT("/Game/ThreeOriginal/architecture/architecture/StaticMeshes/architecture"), 18, TEXT("/Game/ThreeOriginal/architecture/architecture/Materials/architecture_18"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Arch18_CobbleAlt")},
		{TEXT("/Game/ThreeOriginal/architecture/architecture/StaticMeshes/architecture"), 22, TEXT("/Game/ThreeOriginal/architecture/architecture/Materials/architecture_22"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Arch22_Slate")},

		// /Game/ThreeOriginal/floors/floors/StaticMeshes/floors
		{TEXT("/Game/ThreeOriginal/floors/floors/StaticMeshes/floors"), 0, TEXT("/Game/ThreeOriginal/floors/floors/Materials/floors_0"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Floor00_Rubble")},
		{TEXT("/Game/ThreeOriginal/floors/floors/StaticMeshes/floors"), 2, TEXT("/Game/ThreeOriginal/floors/floors/Materials/floors_2"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Floor02_Oak")},
		{TEXT("/Game/ThreeOriginal/floors/floors/StaticMeshes/floors"), 3, TEXT("/Game/ThreeOriginal/floors/floors/Materials/floors_3"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Floor03_RoughStone")},
		{TEXT("/Game/ThreeOriginal/floors/floors/StaticMeshes/floors"), 4, TEXT("/Game/ThreeOriginal/floors/floors/Materials/floors_4"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Floor04_Ashlar")},
		{TEXT("/Game/ThreeOriginal/floors/floors/StaticMeshes/floors"), 5, TEXT("/Game/ThreeOriginal/floors/floors/Materials/floors_5"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Floor05_OakAlt")},
		{TEXT("/Game/ThreeOriginal/floors/floors/StaticMeshes/floors"), 6, TEXT("/Game/ThreeOriginal/floors/floors/Materials/floors_6"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Floor06_InteriorStone")},
		{TEXT("/Game/ThreeOriginal/floors/floors/StaticMeshes/floors"), 7, TEXT("/Game/ThreeOriginal/floors/floors/Materials/floors_7"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Floor07_RubbleAlt")},
		{TEXT("/Game/ThreeOriginal/floors/floors/StaticMeshes/floors"), 8, TEXT("/Game/ThreeOriginal/floors/floors/Materials/floors_8"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Floor08_Trim")},
		{TEXT("/Game/ThreeOriginal/floors/floors/StaticMeshes/floors"), 9, TEXT("/Game/ThreeOriginal/floors/floors/Materials/floors_9"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Floor09_OakWorn")},

		// /Game/ThreeOriginal/landmarks/landmarks/StaticMeshes/landmarks
		{TEXT("/Game/ThreeOriginal/landmarks/landmarks/StaticMeshes/landmarks"), 0, TEXT("/Game/ThreeOriginal/landmarks/landmarks/Materials/landmarks_0"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Landmark00_Rubble")},
		{TEXT("/Game/ThreeOriginal/landmarks/landmarks/StaticMeshes/landmarks"), 4, TEXT("/Game/ThreeOriginal/landmarks/landmarks/Materials/landmarks_4"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Landmark04_Ashlar")},
		{TEXT("/Game/ThreeOriginal/landmarks/landmarks/StaticMeshes/landmarks"), 5, TEXT("/Game/ThreeOriginal/landmarks/landmarks/Materials/landmarks_5"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Landmark05_RoughStone")},
		{TEXT("/Game/ThreeOriginal/landmarks/landmarks/StaticMeshes/landmarks"), 6, TEXT("/Game/ThreeOriginal/landmarks/landmarks/Materials/landmarks_6"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Landmark06_Oak")},
		{TEXT("/Game/ThreeOriginal/landmarks/landmarks/StaticMeshes/landmarks"), 7, TEXT("/Game/ThreeOriginal/landmarks/landmarks/Materials/landmarks_7"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Landmark07_Cobble")},
		{TEXT("/Game/ThreeOriginal/landmarks/landmarks/StaticMeshes/landmarks"), 8, TEXT("/Game/ThreeOriginal/landmarks/landmarks/Materials/landmarks_8"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Landmark08_OakAlt")},

		// /Game/ThreeOriginal/well/well/StaticMeshes/well
		{TEXT("/Game/ThreeOriginal/well/well/StaticMeshes/well"), 0, TEXT("/Game/ThreeOriginal/well/well/Materials/well_0"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Well00_Rubble")},
		{TEXT("/Game/ThreeOriginal/well/well/StaticMeshes/well"), 1, TEXT("/Game/ThreeOriginal/well/well/Materials/well_1"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Well01_RoughStone")},
		{TEXT("/Game/ThreeOriginal/well/well/StaticMeshes/well"), 3, TEXT("/Game/ThreeOriginal/well/well/Materials/well_3"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Well03_Oak")},
		{TEXT("/Game/ThreeOriginal/well/well/StaticMeshes/well"), 5, TEXT("/Game/ThreeOriginal/well/well/Materials/well_5"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Well05_Roof")},

		// /Game/ThreePlayable/Doors/StaticMeshes/*
		{TEXT("/Game/ThreePlayable/Doors/StaticMeshes/SM_AW_Door_gatehouse"), 0, TEXT("/Game/ThreePlayable/Doors/Materials/AW_Door_Gatehouse_Oak"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Door_GatehouseOak")},
		{TEXT("/Game/ThreePlayable/Doors/StaticMeshes/SM_AW_Door_chapelFrontL"), 0, TEXT("/Game/ThreePlayable/Doors/Materials/AW_Door_Chapel_Oak"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Door_ChapelOak")},
		{TEXT("/Game/ThreePlayable/Doors/StaticMeshes/SM_AW_Door_chapelFrontR"), 0, TEXT("/Game/ThreePlayable/Doors/Materials/AW_Door_Chapel_Oak"), TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Door_ChapelOak")},
	};

	struct FAshSceneSectionBinding
	{
		const TCHAR* SourceMeshPackage;
		const TCHAR* OpaqueMeshPackage;
		const TCHAR* NonOpaqueMeshPackage;
	};

	// Source-alpha subsets generated by Tools/cinematic_geometry. The original
	// source components remain alive for collision; these assets only replace
	// their rendering. well is intentionally absent and remains source-owned.
	const FAshSceneSectionBinding GAshSceneSectionBindings[] =
	{
		{
			TEXT("/Game/ThreeOriginal/architecture/architecture/StaticMeshes/architecture"),
			TEXT("/Game/ThreePlayable/Scene/Nanite/SM_AW_Scene_Architecture_OpaqueNanite"),
			TEXT("/Game/ThreePlayable/Scene/Nanite/SM_AW_Scene_Architecture_NonOpaque")
		},
		{
			TEXT("/Game/ThreeOriginal/floors/floors/StaticMeshes/floors"),
			TEXT("/Game/ThreePlayable/Scene/Nanite/SM_AW_Scene_Floors_OpaqueNanite"),
			nullptr
		},
		{
			TEXT("/Game/ThreeOriginal/landmarks/landmarks/StaticMeshes/landmarks"),
			TEXT("/Game/ThreePlayable/Scene/Nanite/SM_AW_Scene_Landmarks_OpaqueNanite"),
			TEXT("/Game/ThreePlayable/Scene/Nanite/SM_AW_Scene_Landmarks_NonOpaque")
		},
		{
			TEXT("/Game/ThreeOriginal/furniture/furniture/StaticMeshes/furniture"),
			TEXT("/Game/ThreePlayable/Scene/Nanite/SM_AW_Scene_Furniture_OpaqueNanite"),
			TEXT("/Game/ThreePlayable/Scene/Nanite/SM_AW_Scene_Furniture_NonOpaque")
		},
	};

	FString ObjectPathFromPackage(const TCHAR* PackagePath)
	{
		const FString Package(PackagePath);
		return FString::Printf(TEXT("%s.%s"), *Package, *FPackageName::GetShortName(Package));
	}

	FString MaterialPackage(const UMaterialInterface* Material)
	{
		return Material && Material->GetPackage() ? Material->GetPackage()->GetName() : FString();
	}

	const FAshSceneMaterialBinding* FindBinding(
		const FString& MeshPackage,
		const FString& CurrentMaterialPackage)
	{
		// Match the actual material already assigned to this component. This is
		// stable in cooked builds and deliberately preserves any custom override:
		// slot index is metadata/validation only, never a blind replacement key.
		// The replacement package also matches so the pass is idempotent.
		for (const FAshSceneMaterialBinding& Binding : GAshSceneMaterialBindings)
		{
			if (MeshPackage != Binding.MeshPackage)
			{
				continue;
			}
			if (CurrentMaterialPackage == Binding.SourceMaterialPackage ||
				CurrentMaterialPackage == Binding.ReplacementMaterialPackage)
			{
				return &Binding;
			}
		}
		return nullptr;
	}

	const FAshSceneSectionBinding* FindSectionBinding(const FString& MeshPackage)
	{
		for (const FAshSceneSectionBinding& Binding : GAshSceneSectionBindings)
		{
			if (MeshPackage == Binding.SourceMeshPackage)
			{
				return &Binding;
			}
		}
		return nullptr;
	}

	UStaticMesh* LoadGeneratedMesh(const TCHAR* PackagePath)
	{
		return PackagePath
			? LoadObject<UStaticMesh>(nullptr, *ObjectPathFromPackage(PackagePath), nullptr, LOAD_NoWarn | LOAD_Quiet)
			: nullptr;
	}

	// This combined castle mesh is large enough that millimetric changes to its cook can
	// redistribute Lumen cards between rooms. Keep the confirmed macro geometry for bounce
	// only. Direct shadows, depth and visible pixels come solely from the detailed section.
	bool BindArchitectureBounce(UStaticMeshComponent& Visible)
	{
		UStaticMesh* Macro = LoadGeneratedMesh(TEXT("/Game/ThreePlayable/Scene/SurfaceDepth/SM_AW_Architecture_IndirectProxy"));
		if (!Macro || Macro->GetStaticMaterials().Num() != Visible.GetNumMaterials()) return false;
		AActor* Owner = Visible.GetOwner();
		auto* Bounce = NewObject<UStaticMeshComponent>(Owner, NAME_None, RF_Transient);
		Owner->AddInstanceComponent(Bounce);
		Bounce->SetupAttachment(&Visible);
		Bounce->SetMobility(Visible.Mobility);
		Bounce->SetStaticMesh(Macro);
		for (int32 I = 0; I < Visible.GetNumMaterials(); ++I) Bounce->SetMaterial(I, Visible.GetMaterial(I));
		Bounce->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Bounce->SetCanEverAffectNavigation(false);
		Bounce->SetGenerateOverlapEvents(false);
		Bounce->SetReceivesDecals(false);
		Bounce->SetCastShadow(true);
		Bounce->SetCastHiddenShadow(false);
		Bounce->SetAffectDistanceFieldLighting(true);
		Bounce->SetAffectDynamicIndirectLighting(true);
		Bounce->SetAffectIndirectLightingWhileHidden(true);
		// The coarse software-GI solid is not the visible receiver for a direct shadow ray.
		Bounce->SetVisibleInRayTracing(false);
		Bounce->SetHiddenInGame(true);
		Bounce->ComponentTags.Add(TEXT("AshArchitectureIndirectOnly"));
		Bounce->RegisterComponent();
		if (!Bounce->IsRegistered()) { Bounce->DestroyComponent(); return false; }
		Visible.SetAffectDistanceFieldLighting(false);
		// SW traces the macro proxy; HW traces the detailed visible surface. Without its
		// cache cards a triangle hit can return black, especially inside the nave.
		Visible.SetAffectDynamicIndirectLighting(true);
		return true;
	}

	int32 ApplySectionRenderers(UWorld& InWorld)
	{
		int32 SplitSourceComponents = 0;
		int32 OpaqueRenderers = 0;
		int32 NonOpaqueRenderers = 0;
		// Treat the translucent pane and its perforated lead sheet as a pair. glTF
		// discarded both the pane shader and the separate Three.js green-channel alphaMap.
		UMaterialInterface* const Glass = LoadObject<UMaterialInterface>(nullptr,
			TEXT("/Game/ThreePlayable/CinematicChapel/M_AW_QuarryGlass.M_AW_QuarryGlass"));
		UMaterialInterface* const Cames = LoadObject<UMaterialInterface>(nullptr,
			TEXT("/Game/ThreePlayable/CinematicChapel/M_AW_QuarryCames.M_AW_QuarryCames"));
		bool bRestoreGlazing = Glass && Cames;
#if !UE_BUILD_SHIPPING
		if (FParse::Param(FCommandLine::Get(), TEXT("AshIsolatedTest")) &&
			FParse::Param(FCommandLine::Get(), TEXT("AshReviewLegacyGlass")))
		{
			bRestoreGlazing = false;
		}
#endif

		for (TActorIterator<AActor> ActorIt(&InWorld); ActorIt; ++ActorIt)
		{
			AActor* Owner = *ActorIt;
			TInlineComponentArray<UStaticMeshComponent*> Components(Owner);

			for (UStaticMeshComponent* Source : Components)
			{
				if (!Source || !Source->GetStaticMesh() || Source->ComponentHasTag(TEXT("AshSectionRenderer")))
				{
					continue;
				}

				const FString SourcePackage = Source->GetStaticMesh()->GetPackage()->GetName();
				const FAshSceneSectionBinding* Binding = FindSectionBinding(SourcePackage);
				if (!Binding || Source->ComponentHasTag(TEXT("AshSectionSource")))
				{
					continue;
				}

				UStaticMesh* OpaqueMesh = LoadGeneratedMesh(Binding->OpaqueMeshPackage);
				UStaticMesh* NonOpaqueMesh = LoadGeneratedMesh(Binding->NonOpaqueMeshPackage);
				const bool bNeedsNonOpaque = Binding->NonOpaqueMeshPackage != nullptr;
				if (!OpaqueMesh || (bNeedsNonOpaque && !NonOpaqueMesh))
				{
					UE_LOG(LogTemp, Warning,
						TEXT("AshThreeSceneMaterials: section variants incomplete for %s; retaining the original non-Nanite fallback."),
						*SourcePackage);
					continue;
				}

				// Canonicalize the already-resolved source slots back to the original
				// material packages. Generated meshes use those packages as defaults.
				TMap<FString, UMaterialInterface*> SourceMaterialsByPackage;
				for (int32 SlotIndex = 0; SlotIndex < Source->GetNumMaterials(); ++SlotIndex)
				{
					UMaterialInterface* Current = Source->GetMaterial(SlotIndex);
					const FString CurrentPackage = MaterialPackage(Current);
					if (!Current || CurrentPackage.IsEmpty())
					{
						continue;
					}

					FString CanonicalPackage = CurrentPackage;
					if (const FAshSceneMaterialBinding* MaterialBinding = FindBinding(SourcePackage, CurrentPackage))
					{
						CanonicalPackage = MaterialBinding->SourceMaterialPackage;
					}
					SourceMaterialsByPackage.Add(CanonicalPackage, Current);
				}

				auto CreateRenderer = [&](UStaticMesh* Mesh, const FName Tag) -> UStaticMeshComponent*
				{
					const FName UniqueName = MakeUniqueObjectName(Owner, UStaticMeshComponent::StaticClass(), Tag);
					UStaticMeshComponent* Renderer = NewObject<UStaticMeshComponent>(Owner, UniqueName, RF_Transient);
					if (!Renderer)
					{
						return nullptr;
					}

					Owner->AddInstanceComponent(Renderer);
					Renderer->SetupAttachment(Source);
					Renderer->SetMobility(Source->Mobility);
					Renderer->SetStaticMesh(Mesh);
					Renderer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					Renderer->SetGenerateOverlapEvents(false);
					Renderer->SetCanEverAffectNavigation(false);
					Renderer->SetCastShadow(Source->CastShadow);
					Renderer->SetCastHiddenShadow(false);
					Renderer->SetReceivesDecals(Source->bReceivesDecals);
					Renderer->SetRenderCustomDepth(Source->bRenderCustomDepth);
					Renderer->SetCustomDepthStencilValue(Source->CustomDepthStencilValue);
					Renderer->SetBoundsScale(Source->BoundsScale);
					Renderer->ComponentTags.Add(TEXT("AshSectionRenderer"));
					Renderer->ComponentTags.Add(Tag);

					int32 BoundSlots = 0;
					for (int32 SlotIndex = 0; SlotIndex < Renderer->GetNumMaterials(); ++SlotIndex)
					{
						const FString DefaultPackage = MaterialPackage(Mesh->GetMaterial(SlotIndex));
						// Cook-safe material copies preserve the canonical identity for the binding lookup.
						static const FString CopyRoot(TEXT("/Game/ThreePlayable/NaniteBindings/"));
						const FString Canonical = DefaultPackage.StartsWith(CopyRoot)
							? FString(TEXT("/Game/")) + DefaultPackage.RightChop(CopyRoot.Len()) : DefaultPackage;
						if (UMaterialInterface* const* Resolved = SourceMaterialsByPackage.Find(Canonical))
						{
							const bool bUnmodified = MaterialPackage(*Resolved) == Canonical;
							UMaterialInterface* NewMaterial = bUnmodified ? Mesh->GetMaterial(SlotIndex) : *Resolved;
							if (bRestoreGlazing && bUnmodified && Tag == TEXT("AshSectionNonOpaque"))
							{
                                // Both gatehouse windows were exported with emissive paint. Use the
                                // neutral field of the quarry glass; its ornament is scoped to the west nave.
                                if (Canonical == TEXT("/Game/ThreeOriginal/architecture/architecture/Materials/architecture_0") ||
                                    Canonical == TEXT("/Game/ThreeOriginal/architecture/architecture/Materials/architecture_1"))
                                {
                                    NewMaterial = Glass;
                                    UE_LOG(LogTemp, Display, TEXT("ASH_GATE_CLEAR_GLASS %s"), *Canonical);
                                }
                                else if (Canonical == TEXT("/Game/ThreeOriginal/landmarks/landmarks/Materials/landmarks_1"))
								{
									NewMaterial = Cames;
									UE_LOG(LogTemp, Display, TEXT("ASH_QUARRY_CAMES_BOUND mask_slot=%d mesh=%s"), SlotIndex, *Mesh->GetName());
								}
								else if (Canonical == TEXT("/Game/ThreeOriginal/landmarks/landmarks/Materials/landmarks_2"))
								{
									NewMaterial = Glass;
									UE_LOG(LogTemp, Display, TEXT("ASH_QUARRY_GLASS_BOUND pane_slot=%d mesh=%s separate_lead_preserved=1"), SlotIndex, *Mesh->GetName());
								}
							}
							Renderer->SetMaterial(SlotIndex, NewMaterial);
							if (Canonical == TEXT("/Game/ThreeOriginal/architecture/architecture/Materials/architecture_15") &&
								Tag == TEXT("AshSectionOpaque") && MaterialPackage(Renderer->GetMaterial(SlotIndex)) == TEXT("/Game/ThreePlayable/Gatehouse/M_AW_WebGateFlags"))
							{
								UE_LOG(LogTemp, Display, TEXT("ASH_GATE_FLAGS_BOUND renderer=%s slot=%d scan=worn_tile_floor repeat_cm=200"), *Mesh->GetName(), SlotIndex);
							}
							++BoundSlots;
						}
					}

					if (BoundSlots != Renderer->GetNumMaterials())
					{
						UE_LOG(LogTemp, Warning,
							TEXT("AshThreeSceneMaterials: %s binding fell back (%d/%d slots); keeping source mesh %s."),
							*Mesh->GetPackage()->GetName(), BoundSlots, Renderer->GetNumMaterials(), *SourcePackage);
						Owner->RemoveInstanceComponent(Renderer);
						Renderer->DestroyComponent();
						return nullptr;
					}

#if PLATFORM_MAC && RHI_RAYTRACING
					// In the inline TLAS this masked sheet is a complete triangle, not the thin
					// lead between quarries. The pair contains only the window panes and came
					// masks; masonry/tracery remains solid. Raster and VSM still see both.
					if (bRestoreGlazing && Tag == TEXT("AshSectionNonOpaque") &&
						SourcePackage == TEXT("/Game/ThreeOriginal/landmarks/landmarks/StaticMeshes/landmarks"))
						Renderer->SetVisibleInRayTracing(false);
#endif
					Renderer->RegisterComponent();
					return Renderer->IsRegistered() ? Renderer : nullptr;
				};

				UStaticMeshComponent* OpaqueRenderer = CreateRenderer(OpaqueMesh, TEXT("AshSectionOpaque"));
				UStaticMeshComponent* NonOpaqueRenderer = bNeedsNonOpaque
					? CreateRenderer(NonOpaqueMesh, TEXT("AshSectionNonOpaque"))
					: nullptr;

				if (!OpaqueRenderer || (bNeedsNonOpaque && !NonOpaqueRenderer))
				{
					if (OpaqueRenderer)
					{
						OpaqueRenderer->DestroyComponent();
					}
					if (NonOpaqueRenderer)
					{
						NonOpaqueRenderer->DestroyComponent();
					}
					continue;
				}

				Source->ComponentTags.Add(TEXT("AshSectionSource"));
				Source->SetVisibility(false, false);
				Source->SetCastShadow(false);
				Source->SetCastHiddenShadow(false);

				if (SourcePackage == TEXT("/Game/ThreeOriginal/architecture/architecture/StaticMeshes/architecture"))
				{
					const bool bMacroBounce = BindArchitectureBounce(*OpaqueRenderer);
					UE_LOG(LogTemp, Display, TEXT("ASH_ARCHITECTURE_RELIEF render_lod0=%d visual_collision=%d original_mesh=%s macro_bounce=%d"),
						OpaqueRenderer->GetStaticMesh()->GetNumTriangles(0), static_cast<int32>(OpaqueRenderer->GetCollisionEnabled()), *Source->GetStaticMesh()->GetName(), bMacroBounce ? 1 : 0);
				}

				++SplitSourceComponents;
				++OpaqueRenderers;
				if (NonOpaqueRenderer)
				{
					++NonOpaqueRenderers;
				}
			}
		}

		UE_LOG(LogTemp, Display,
			TEXT("AshThreeSceneMaterials: section split %d source component(s) into %d opaque Nanite + %d nonopaque renderer(s); collision components retained."),
			SplitSourceComponents, OpaqueRenderers, NonOpaqueRenderers);
		return SplitSourceComponents;
	}
}

void UAshThreeSceneMaterialSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	// PIE map names are commonly UEDPIE_0_ThreePlayable; packaged names are
	// ThreePlayable. The broad contains check intentionally stays scoped by the
	// explicit mesh/material-package table below.
	if (!InWorld.GetMapName().Contains(TEXT("ThreePlayable")))
	{
		return;
	}

	int32 ConsideredSlots = 0;
	int32 ReplacedSlots = 0;
	int32 TouchedComponents = 0;
	TSet<FString> MissingAssets;
	TMap<FString, UMaterialInterface*> LoadedMaterials;

	for (TActorIterator<AActor> ActorIt(&InWorld); ActorIt; ++ActorIt)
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
			bool bTouchedThisComponent = false;

			for (int32 SlotIndex = 0; SlotIndex < Component->GetNumMaterials(); ++SlotIndex)
			{
				const UMaterialInterface* Current = Component->GetMaterial(SlotIndex);
				const FString CurrentPackage = MaterialPackage(Current);
				const FAshSceneMaterialBinding* Binding = FindBinding(MeshPackage, CurrentPackage);
				if (!Binding)
				{
					continue;
				}

				++ConsideredSlots;
				const FString ReplacementPackage(Binding->ReplacementMaterialPackage);
				if (CurrentPackage == ReplacementPackage)
				{
					continue;
				}

				UMaterialInterface* Replacement = LoadedMaterials.FindRef(ReplacementPackage);
				if (!Replacement)
				{
					Replacement = LoadObject<UMaterialInterface>(
						nullptr,
						*ObjectPathFromPackage(Binding->ReplacementMaterialPackage),
						nullptr,
						LOAD_NoWarn | LOAD_Quiet);
					if (Replacement)
					{
						LoadedMaterials.Add(ReplacementPackage, Replacement);
					}
				}

				if (!Replacement)
				{
					MissingAssets.Add(ReplacementPackage);
					continue;
				}

				Component->SetMaterial(SlotIndex, Replacement);
				++ReplacedSlots;
				bTouchedThisComponent = true;
			}

			if (bTouchedThisComponent)
			{
				++TouchedComponents;
			}
		}
	}

	if (MissingAssets.Num() > 0)
	{
		for (const FString& Missing : MissingAssets)
		{
			UE_LOG(LogTemp, Warning,
				TEXT("AshThreeSceneMaterials: missing generated material %s. Run Tools/ue/build-three-playable-surfaces-mac.sh."),
				*Missing);
		}
	}

	UE_LOG(LogTemp, Display,
		TEXT("AshThreeSceneMaterials: evaluated %d mapped slot(s), replaced %d on %d component(s); missing=%d."),
		ConsideredSlots, ReplacedSlots, TouchedComponents, MissingAssets.Num());

	ApplySectionRenderers(InWorld);
	AshBindShelteredStone(InWorld);
}
