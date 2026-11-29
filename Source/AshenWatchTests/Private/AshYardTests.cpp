#include "Misc/AutomationTest.h"

#include "AshYardDetails.h"
#include "AshYardFootprintComponent.h"
#include "AshYardSurfaceComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshYardContactTest,
	"AshenWatch.Yard.MudContactAndCoordinateMapping",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshYardContactTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	const TArray<FVector2D> MudPoints = {
		FVector2D(2.68f, 3.55f),
		FVector2D(-5.65f, 8.48f),
		FVector2D(-6.96f, 26.69f),
	};
	for (const FVector2D& Point : MudPoints)
	{
		TestTrue(FString::Printf(TEXT("exposed mud at %.2f, %.2f"), Point.X, Point.Y),
			UAshYardSurfaceComponent::IsMudAtSimulation(Point.X, Point.Y));
		TestTrue(TEXT("coverage clears tread threshold"),
			UAshYardSurfaceComponent::GetMudCoverageAtSimulation(Point.X, Point.Y) >= 0.40f);
		const FVector World = UAshYardSurfaceComponent::SimulationToWorld(Point.X, Point.Y, 0.0f);
		TestTrue(TEXT("UE world query agrees with simulation query"),
			UAshYardSurfaceComponent::IsMudAtWorld(World));
		const FVector Back = UAshYardSurfaceComponent::WorldToSimulation(World);
		TestTrue(TEXT("coordinate mapping round-trips"), Back.Equals(FVector(Point.X, Point.Y, 0.0), 0.001));
	}

	const TArray<FVector2D> StonePoints = {
		FVector2D(0.0f, 0.62f),
		FVector2D(3.85f, 2.19f),
		FVector2D(3.0f, 21.0f),
		FVector2D(-7.16f, 27.94f),
		FVector2D(4.62f, 9.97f),
	};
	for (const FVector2D& Point : StonePoints)
	{
		TestFalse(FString::Printf(TEXT("stone/drain excluded at %.2f, %.2f"), Point.X, Point.Y),
			UAshYardSurfaceComponent::IsMudAtSimulation(Point.X, Point.Y));
	}
	const float NaN = std::numeric_limits<float>::quiet_NaN();
	const float Infinity = std::numeric_limits<float>::infinity();
	TestFalse(TEXT("NaN is not mud"), UAshYardSurfaceComponent::IsMudAtSimulation(NaN, 4.0f));
	TestFalse(TEXT("infinite Z is not mud"), UAshYardSurfaceComponent::IsMudAtSimulation(2.0f, Infinity));

	UAshYardSurfaceComponent* Query = NewObject<UAshYardSurfaceComponent>(GetTransientPackage());
	TestTrue(TEXT("surface query component"), Query != nullptr);
	if (Query)
	{
		const FVector Mud = UAshYardSurfaceComponent::SimulationToWorld(2.68f, 3.55f, 0.0f);
		TestTrue(TEXT("1F sole height is accepted"), Query->IsMud(Mud));
		TestFalse(TEXT("2F height is rejected"), Query->IsMud(Mud + FVector(0.0, 0.0, 400.0)));
		Query->bConstrainToOneFloor = false;
		TestTrue(TEXT("manual floor ownership can disable the height guard"), Query->IsMud(Mud + FVector(0.0, 0.0, 400.0)));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshYardAssetsTest,
	"AshenWatch.Yard.PackageAssetsAndTriangleBudget",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshYardAssetsTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	struct FAssetExpectation
	{
		const TCHAR* Path;
		int32 Triangles;
	};
	const FAssetExpectation Meshes[] = {
		{TEXT("/Game/ThreePlayable/Yard/StaticMeshes/SM_AshYardMud"), 5448},
		{TEXT("/Game/ThreePlayable/Yard/StaticMeshes/SM_AshYardDrainIron"), 180},
		{TEXT("/Game/ThreePlayable/Yard/StaticMeshes/SM_AshYardDrainStone"), 96},
		{TEXT("/Game/ThreePlayable/Yard/StaticMeshes/SM_AshYardDrainBed"), 12},
	};
	for (const FAssetExpectation& Expected : Meshes)
	{
		TestTrue(FString::Printf(TEXT("package exists: %s"), Expected.Path),
			FPackageName::DoesPackageExist(Expected.Path));
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Expected.Path);
		TestTrue(FString::Printf(TEXT("mesh loads: %s"), Expected.Path), Mesh != nullptr);
		if (Mesh)
		{
			TestEqual(FString::Printf(TEXT("LOD0 triangles: %s"), Expected.Path),
				Mesh->GetNumTriangles(0), Expected.Triangles);
			TestTrue(FString::Printf(TEXT("material assigned: %s"), Expected.Path), Mesh->GetMaterial(0) != nullptr);
		}
	}

	const TCHAR* Materials[] = {
		TEXT("/Game/ThreePlayable/Yard/Materials/M_AshYardMud"),
		TEXT("/Game/ThreePlayable/Yard/Materials/M_AshYardDrainIron"),
		TEXT("/Game/ThreePlayable/Yard/Materials/M_AshYardDrainStone"),
		TEXT("/Game/ThreePlayable/Yard/Materials/M_AshYardDrainBed"),
		TEXT("/Game/ThreePlayable/Yard/Materials/M_AshYardFootprint"),
	};
	for (const TCHAR* Path : Materials)
	{
		TestTrue(FString::Printf(TEXT("material package exists: %s"), Path),
			FPackageName::DoesPackageExist(Path));
	}
	TestTrue(TEXT("footprint mask exists"),
		FPackageName::DoesPackageExist(TEXT("/Game/ThreePlayable/Yard/Textures/T_AshYardFootprintMask")));
	TestTrue(TEXT("footprint normal exists"),
		FPackageName::DoesPackageExist(TEXT("/Game/ThreePlayable/Yard/Textures/T_AshYardFootprintNormal")));

	UTexture2D* Coverage = LoadObject<UTexture2D>(nullptr,
		TEXT("/Game/ThreePlayable/Yard/Textures/T_AshYardMudCoverage"));
	TestTrue(TEXT("mud coverage texture loads"), Coverage != nullptr);
	if (Coverage)
	{
		TestEqual(TEXT("mud coverage width"), int32(Coverage->Source.GetSizeX()), 1024);
		TestEqual(TEXT("mud coverage height"), int32(Coverage->Source.GetSizeY()), 1408);
	}

	UMaterialInterface* MudMaterial = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/ThreePlayable/Yard/Materials/M_AshYardMud"));
	TestTrue(TEXT("mud material loads"), MudMaterial != nullptr);
	if (MudMaterial)
	{
		TestTrue(TEXT("mud silhouette is texture-masked, not a triangle stencil"),
			MudMaterial->GetBlendMode() == BLEND_Masked);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshYardFootprintDefaultsTest,
	"AshenWatch.Yard.FootprintPoolDefaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshYardFootprintDefaultsTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	UAshYardFootprintComponent* Footprints = NewObject<UAshYardFootprintComponent>(GetTransientPackage());
	TestTrue(TEXT("footprint component"), Footprints != nullptr);
	if (Footprints)
	{
		TestTrue(TEXT("bounded pool"), Footprints->PoolSize > 0 && Footprints->PoolSize <= 96);
		TestTrue(TEXT("finite lifetime"), Footprints->LifetimeSeconds >= 0.1f);
		TestTrue(TEXT("fade shorter than lifetime"), Footprints->FadeSeconds <= Footprints->LifetimeSeconds);
		TestTrue(TEXT("sole-sized decal"), Footprints->DecalSizeCm.Y > 0.0 && Footprints->DecalSizeCm.Z > Footprints->DecalSizeCm.Y);
		TestEqual(TEXT("empty before simulation"), Footprints->GetActiveFootprintCount(), 0);
	}
	return true;
}

#endif
