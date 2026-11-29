#include "AshCourtDressing.h"
#include "AshVigilFurnishings.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "UObject/UObjectGlobals.h"

namespace
{
	constexpr TCHAR BenchAsset[] =
		TEXT("/Game/ThreePlayable/CinematicDressing/SM_CoopersBench.SM_CoopersBench");
	constexpr TCHAR LecternAsset[] =
		TEXT("/Game/ThreePlayable/CinematicDressing/SM_ChoirLectern.SM_ChoirLectern");

	// Source GLB inspection (Tools/cinematic_dressing/import_dressing.py):
	// CoopersBench: local +Y is the 1.898 m long axis, local -X is the tool-wear/front side.
	// ChoirLectern: local -Y is the open-book/front side, local Z is 1.899 m high.
	constexpr double BenchTargetLengthCm = 165.0;
	constexpr double BenchNorthWallInnerY = -2850.0; // UE Y; sim z = 28.50 m
	constexpr double BenchCenterX = -872.0;           // sim x = -8.72 m
	constexpr float BenchYawDegrees = -90.0f;         // long axis +Y -> world +X, front -X -> +Y
	// Walk collision uses a level datum here, but the rendered soil does not.
	// Four load-bearing feet on architecture.glb: -1.6, -1.8, -2.9, -2.5 cm.
	// The slight crossfall is about world Y; leave the bench square to its wall.
	constexpr double BenchSeatCm = -2.65;
	constexpr double BenchCrossfallDegrees = 0.52;

	constexpr double LecternTargetHeightCm = 140.0;
	constexpr double LecternCenterX = 2950.0;         // sim x = 29.50 m
	constexpr double AltarSouthY = -1510.0;           // UE Y; sim z = 15.10 m
	constexpr double LecternFloorY = 45.0;            // raised chapel slab
	constexpr float LecternYawDegrees = 180.0f;       // open book faces south (+Y)

	// Two centimetres only around the new props; existing boxes are untouched.
	constexpr double LocalPadMetres = 0.02;

	const FVector BenchCameraEye(-700.0, -2450.0, 160.0);
	const FVector BenchCameraLook(-872.0, -2796.0, 80.0);
	constexpr float BenchCameraFov = 52.0f;
	const FVector LecternCameraEye(2600.0, -1200.0, 175.0);
	const FVector LecternCameraLook(2950.0, -1490.0, 130.0);
	constexpr float LecternCameraFov = 50.0f;

	struct FAshCourtDressingFootprint
	{
		double X0 = 0.0;
		double Z0 = 0.0;
		double X1 = 0.0;
		double Z1 = 0.0;
		double FloorY = 0.0;
		double TopY = 0.0;
		FName Tag;
	};

	FString PackageNameOf(const UObject* Object)
	{
		return Object && Object->GetPackage() ? Object->GetPackage()->GetName() : FString();
	}

	void ConfigureDressingComponent(UStaticMeshComponent* Component)
	{
		if (!Component)
		{
			return;
		}
		Component->SetMobility(EComponentMobility::Movable);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetGenerateOverlapEvents(false);
		Component->SetCanEverAffectNavigation(false);
		Component->SetCastShadow(true);
		Component->SetReceivesDecals(true);
	}

	FAshCourtDressingFootprint FootprintFromWorldBox(
		const FBox& WorldBox, const FName Tag, const double FloorY)
	{
		FAshCourtDressingFootprint Result;
		Result.X0 = WorldBox.Min.X / 100.0;
		Result.X1 = WorldBox.Max.X / 100.0;
		// UE +Y points south; sim +Z points north.
		Result.Z0 = -WorldBox.Max.Y / 100.0;
		Result.Z1 = -WorldBox.Min.Y / 100.0;
		Result.FloorY = FloorY;
		Result.TopY = WorldBox.Max.Z / 100.0;
		Result.Tag = Tag;
		return Result;
	}

	Ashen::FCollisionBox ToSimBox(const FAshCourtDressingFootprint& Footprint)
	{
		Ashen::FCollisionBox Box;
		Box.X0 = Footprint.X0 - LocalPadMetres;
		Box.Z0 = Footprint.Z0 - LocalPadMetres;
		Box.X1 = Footprint.X1 + LocalPadMetres;
		Box.Z1 = Footprint.Z1 + LocalPadMetres;
		Box.Y0 = Footprint.FloorY;
		Box.H = Footprint.TopY;
		Box.Kind = Ashen::EBoxKind::Prop;
		Box.Tag = nullptr;
		return Box;
	}
}

UAshCourtDressingWorldSubsystem* UAshCourtDressingWorldSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UAshCourtDressingWorldSubsystem>() : nullptr;
}

const Ashen::FCollisionBoxes* AshCourtDressingPlayerBoxes(const UObject* WorldContextObject)
{
	const UAshCourtDressingWorldSubsystem* Subsystem =
		UAshCourtDressingWorldSubsystem::Get(WorldContextObject);
	return Subsystem ? Subsystem->GetPlayerCollisionBoxes() : nullptr;
}

void UAshCourtDressingWorldSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!InWorld.GetMapName().Contains(TEXT("ThreePlayable")))
	{
		return;
	}

	PlayableWorld = &InWorld;
	// Let the existing scene-material section split finish first. Runtime only.
	InWorld.GetTimerManager().SetTimer(
		MountTimerHandle, this, &UAshCourtDressingWorldSubsystem::MountDressing, 0.10f, false);

	UE_LOG(LogTemp, Display,
		TEXT("ASH_COURT_DRESSING_CAMERA bench eye=(%.1f,%.1f,%.1f) look=(%.1f,%.1f,%.1f) fov=%.1f; "
			 "lectern eye=(%.1f,%.1f,%.1f) look=(%.1f,%.1f,%.1f) fov=%.1f"),
		BenchCameraEye.X, BenchCameraEye.Y, BenchCameraEye.Z,
		BenchCameraLook.X, BenchCameraLook.Y, BenchCameraLook.Z, BenchCameraFov,
		LecternCameraEye.X, LecternCameraEye.Y, LecternCameraEye.Z,
		LecternCameraLook.X, LecternCameraLook.Y, LecternCameraLook.Z, LecternCameraFov);
}

void UAshCourtDressingWorldSubsystem::Deinitialize()
{
	if (UWorld* World = PlayableWorld.Get())
	{
		World->GetTimerManager().ClearTimer(MountTimerHandle);
	}
	Super::Deinitialize();
}

void UAshCourtDressingWorldSubsystem::MountDressing()
{
	if (bMountAttempted)
	{
		return;
	}
	bMountAttempted = true;

	UWorld* World = PlayableWorld.Get();
	if (!World)
	{
		return;
	}

	UStaticMesh* BenchMesh = LoadObject<UStaticMesh>(nullptr, BenchAsset);
	UStaticMesh* LecternMesh = LoadObject<UStaticMesh>(nullptr, LecternAsset);

	auto SpawnDressing = [World](UStaticMesh* Mesh, const TCHAR* Tag) -> AStaticMeshActor*
	{
		if (!Mesh || Mesh->GetNumTriangles(0) <= 0)
		{
			return nullptr;
		}
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.ObjectFlags |= RF_Transient;
		AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(
			AStaticMeshActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
		if (!Actor)
		{
			return nullptr;
		}
		Actor->Tags.Add(FName(Tag));
		UStaticMeshComponent* Component = Actor->GetStaticMeshComponent();
		ConfigureDressingComponent(Component);
		Component->SetStaticMesh(Mesh);
		return Actor;
	};

	AStaticMeshActor* BenchActor = SpawnDressing(BenchMesh, TEXT("AshCourtDressing_CoopersBench"));
	if (BenchActor && BenchMesh)
	{
		const FBox Box = BenchMesh->GetBoundingBox();
		const FVector Size = Box.GetSize();
		if (Size.Y > 1.0)
		{
			const double Scale = BenchTargetLengthCm / Size.Y;
			const FVector LevelOrigin(
				BenchCenterX - 0.5 * (Box.Min.Y + Box.Max.Y) * Scale,
				BenchNorthWallInnerY + Box.Max.X * Scale,
				-Box.Min.Z * Scale);
			const FQuat Tilt(FVector::RightVector, FMath::DegreesToRadians(BenchCrossfallDegrees));
			const FVector Pivot(BenchCenterX, LevelOrigin.Y, 0);
			const FVector Location = Pivot + Tilt.RotateVector(LevelOrigin - Pivot) + FVector(0, 0, BenchSeatCm);
			const FQuat Rotation = Tilt * FRotator(0.0f, BenchYawDegrees, 0.0f).Quaternion();
			BenchActor->SetActorScale3D(FVector(Scale));
			BenchActor->SetActorLocationAndRotation(Location, Rotation, false);
			BenchActor->GetStaticMeshComponent()->UpdateBounds();
			const FBox WorldBox = BenchActor->GetStaticMeshComponent()->Bounds.GetBox();
			const FAshCourtDressingFootprint Footprint = FootprintFromWorldBox(
				WorldBox, FName(TEXT("AshCourtDressing_CoopersBench")), WorldBox.Min.Z / 100.0);
			PlayerBoxes.push_back(ToSimBox(Footprint));
			UE_LOG(LogTemp, Display,
				TEXT("ASH_COURT_DRESSING_MOUNT bench asset=%s tris=%d source_cm=(%.2f,%.2f,%.2f) "
					 "scale=%.5f location=(%.1f,%.1f,%.1f) world_bounds=(%.1f,%.1f,%.1f)-(%.1f,%.1f,%.1f)"),
				*PackageNameOf(BenchMesh), BenchMesh->GetNumTriangles(0), Size.X, Size.Y, Size.Z,
				Scale, Location.X, Location.Y, Location.Z,
				WorldBox.Min.X, WorldBox.Min.Y, WorldBox.Min.Z,
				WorldBox.Max.X, WorldBox.Max.Y, WorldBox.Max.Z);
		}
		else
		{
			UE_LOG(LogTemp, Warning,
				TEXT("ASH_COURT_DRESSING_SKIPPED bench source axis mismatch size_cm=(%.2f,%.2f,%.2f)"),
				Size.X, Size.Y, Size.Z);
			BenchActor->Destroy();
			BenchActor = nullptr;
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("ASH_COURT_DRESSING_SKIPPED CoopersBench missing %s"), BenchAsset);
	}

	AStaticMeshActor* LecternActor = SpawnDressing(LecternMesh, TEXT("AshCourtDressing_ChoirLectern"));
	if (LecternActor && LecternMesh)
	{
		const FBox Box = LecternMesh->GetBoundingBox();
		const FVector Size = Box.GetSize();
		if (Size.Z > 1.0)
		{
			const double Scale = LecternTargetHeightCm / Size.Z;
			const FVector Location(
				LecternCenterX + 0.5 * (Box.Min.X + Box.Max.X) * Scale,
				AltarSouthY + Box.Max.Y * Scale,
				LecternFloorY - Box.Min.Z * Scale);
			const FRotator Rotation(0.0f, LecternYawDegrees, 0.0f);
			LecternActor->SetActorScale3D(FVector(Scale));
			LecternActor->SetActorLocationAndRotation(Location, Rotation, false);
			LecternActor->GetStaticMeshComponent()->UpdateBounds();
			const FBox WorldBox = LecternActor->GetStaticMeshComponent()->Bounds.GetBox();
			const FAshCourtDressingFootprint Footprint = FootprintFromWorldBox(
				WorldBox, FName(TEXT("AshCourtDressing_ChoirLectern")), LecternFloorY / 100.0);
			PlayerBoxes.push_back(ToSimBox(Footprint));
			UE_LOG(LogTemp, Display,
				TEXT("ASH_COURT_DRESSING_MOUNT lectern asset=%s tris=%d source_cm=(%.2f,%.2f,%.2f) "
					 "scale=%.5f location=(%.1f,%.1f,%.1f) world_bounds=(%.1f,%.1f,%.1f)-(%.1f,%.1f,%.1f)"),
				*PackageNameOf(LecternMesh), LecternMesh->GetNumTriangles(0), Size.X, Size.Y, Size.Z,
				Scale, Location.X, Location.Y, Location.Z,
				WorldBox.Min.X, WorldBox.Min.Y, WorldBox.Min.Z,
				WorldBox.Max.X, WorldBox.Max.Y, WorldBox.Max.Z);
		}
		else
		{
			UE_LOG(LogTemp, Warning,
				TEXT("ASH_COURT_DRESSING_SKIPPED lectern source axis mismatch size_cm=(%.2f,%.2f,%.2f)"),
				Size.X, Size.Y, Size.Z);
			LecternActor->Destroy();
			LecternActor = nullptr;
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("ASH_COURT_DRESSING_SKIPPED ChoirLectern missing %s"), LecternAsset);
	}

	UE_LOG(LogTemp, Display,
		TEXT("ASH_COURT_DRESSING_OK props=%d bench=%d lectern=%d collision=step_input_box_set"),
		static_cast<int32>(PlayerBoxes.size()), BenchActor ? 1 : 0, LecternActor ? 1 : 0);
	AshSeatVigilFurnishings(*World, PlayerBoxes);
}
