#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AshYardDetails.generated.h"

class UAshYardFootprintComponent;
class UAshYardSurfaceComponent;
class USceneComponent;
class UStaticMeshComponent;

/**
 * Self-contained ThreePlayable yard-detail actor.
 *
 * UAshYardWorldSubsystem spawns one transient instance at runtime on
 * /Game/Maps/ThreePlayable, so no level package or imported static layer is
 * modified. Geometry is four local meshes under /Game/ThreePlayable/Yard:
 * exposed mud, drain grate, curb and bed. All components are NoCollision.
 */
UCLASS(ClassGroup = (AshenWatch))
class ASHENWATCH_API AAshYardDetails : public AActor
{
	GENERATED_BODY()

public:
	AAshYardDetails();

	/** Sound/step hook requested by gameplay integration. */
	UFUNCTION(BlueprintPure, Category = "Ash Yard|Surface")
	bool IsMud(const FVector& WorldLocation) const;

	UFUNCTION(BlueprintPure, Category = "Ash Yard|Surface")
	UAshYardSurfaceComponent* GetSurfaceComponent() const { return SurfaceQuery; }

	UFUNCTION(BlueprintPure, Category = "Ash Yard|Footprint")
	UAshYardFootprintComponent* GetFootprintComponent() const { return Footprints; }

private:
	UPROPERTY(VisibleAnywhere, Category = "Ash Yard")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, Category = "Ash Yard")
	TObjectPtr<UStaticMeshComponent> MudMesh;

	UPROPERTY(VisibleAnywhere, Category = "Ash Yard")
	TObjectPtr<UStaticMeshComponent> DrainIronMesh;

	UPROPERTY(VisibleAnywhere, Category = "Ash Yard")
	TObjectPtr<UStaticMeshComponent> DrainStoneMesh;

	UPROPERTY(VisibleAnywhere, Category = "Ash Yard")
	TObjectPtr<UStaticMeshComponent> DrainBedMesh;

	UPROPERTY(VisibleAnywhere, Category = "Ash Yard")
	TObjectPtr<UAshYardSurfaceComponent> SurfaceQuery;

	UPROPERTY(VisibleAnywhere, Category = "Ash Yard")
	TObjectPtr<UAshYardFootprintComponent> Footprints;
};
