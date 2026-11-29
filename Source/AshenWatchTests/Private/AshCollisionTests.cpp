#include "AshCollision.h"

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#include <cmath>

#if WITH_DEV_AUTOMATION_TESTS

namespace
{

bool Near(double A, double B, double Tolerance = 1e-10)
{
	return std::abs(A - B) <= Tolerance * (1.0 + std::abs(A) + std::abs(B));
}

Ashen::FDoors Doors(bool Gatehouse, bool Gate, bool ChapelFront)
{
	Ashen::FDoors Result;
	Result.Gatehouse = Gatehouse;
	Result.Gate = Gate;
	Result.ChapelFront = ChapelFront;
	return Result;
}

} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshCollisionDataTest,
	"AshenSim.Collision.Data",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshCollisionDataTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	const Ashen::FCollisionStats Stats = Ashen::GetCollisionStats();
	TestEqual(TEXT("wall count"), static_cast<int32>(Stats.Walls), 665);
	TestEqual(TEXT("prop count"), static_cast<int32>(Stats.Props), 31);
	TestEqual(TEXT("stair mass count"), static_cast<int32>(Stats.StairMass), 82);
	TestEqual(TEXT("slab count"), static_cast<int32>(Stats.Slabs), 100);
	TestEqual(TEXT("B1 backing count"), static_cast<int32>(Stats.B1FoundationBacking), 2);
	TestEqual(TEXT("well count"), static_cast<int32>(Stats.Well), 1);
	TestEqual(TEXT("column count"), static_cast<int32>(Stats.Columns), 2);
	TestEqual(TEXT("door count"), static_cast<int32>(Stats.Doors), 3);

	const Ashen::FCollisionBox Gatehouse = Ashen::GetDoorBox(Ashen::EDoorId::Gatehouse);
	TestTrue(TEXT("gatehouse door x0"), Near(Gatehouse.X0, -0.8));
	TestTrue(TEXT("gatehouse door z1"), Near(Gatehouse.Z1, 0.38));
	TestTrue(TEXT("gatehouse door height"), Near(Gatehouse.H, 2.6));
	TestTrue(TEXT("gatehouse door has no tag"), Gatehouse.Tag == nullptr);

	const Ashen::FCollisionBox Chapel = Ashen::GetDoorBox(Ashen::EDoorId::ChapelFront);
	TestTrue(TEXT("chapel door is raised"), Near(Chapel.Y0, 0.45));
	TestTrue(TEXT("chapel door z span"), Near(Chapel.Z0, 15.6) && Near(Chapel.Z1, 17.4));

	Ashen::FCollisionBox Ignored;
	TestFalse(TEXT("None is not a real door"), Ashen::TryGetDoorBox(Ashen::EDoorId::None, Ignored));

	const Ashen::FCollisionBoxes Closed1F = Ashen::SolidBoxes(Doors(false, false, false), 0.0);
	const Ashen::FCollisionBoxes Open1F = Ashen::SolidBoxes(Doors(true, true, true), 0.0);
	TestEqual(TEXT("closed 1F solid count"), static_cast<int32>(Closed1F.size()), 582);
	TestEqual(TEXT("open 1F solid count"), static_cast<int32>(Open1F.size()), 580);
	TestEqual(TEXT("1F cylinder count"), static_cast<int32>(Ashen::CylindersAt(0.0).size()), 3);
	TestEqual(TEXT("B1 cylinder count"), static_cast<int32>(Ashen::CylindersAt(-3.0).size()), 0);
	TestEqual(TEXT("2F cylinder count"), static_cast<int32>(Ashen::CylindersAt(4.0).size()), 2);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshCollisionPrimitiveTest,
	"AshenSim.Collision.Primitives",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshCollisionPrimitiveTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	const Ashen::FCollisionBox Box = { -1.0, -2.0, 2.0, 1.0, 0.0, 3.0, true, Ashen::EBoxKind::Wall, "parity" };
	TestTrue(TEXT("circle overlaps interior"), Ashen::CircleOverlapsBox(0.0, 0.0, 0.3, Box));
	TestTrue(TEXT("circle overlaps rounded corner"), Ashen::CircleOverlapsBox(2.2, 1.1, 0.3, Box));
	TestFalse(TEXT("circle clear of rounded corner"), Ashen::CircleOverlapsBox(2.3, 1.1, 0.3, Box));
	TestFalse(TEXT("circle clear of box"), Ashen::CircleOverlapsBox(4.0, 4.0, 2.0, Box));

	const Ashen::FCollisionBox Raised = { 0.0, 0.0, 2.0, 1.0, 1.0, 3.0, false, Ashen::EBoxKind::Prop, "parity" };
	TestTrue(TEXT("body rises into raised box"), Ashen::BodyOverlapsBox(1.0, 0.0, 0.5, 0.3, Raised));
	TestTrue(TEXT("body intersects raised box"), Ashen::BodyOverlapsBox(1.0, 2.7, 0.5, 0.3, Raised));
	TestFalse(TEXT("body above raised box"), Ashen::BodyOverlapsBox(1.0, 2.9, 0.5, 0.3, Raised));
	TestFalse(TEXT("body outside raised box footprint"), Ashen::BodyOverlapsBox(3.0, 1.5, 2.0, 0.3, Box));

	const double Seg2 = Ashen::SegBoxT(-2.0, 0.5, 3.0, 0.5, Box);
	TestTrue(TEXT("2D segment first hit"), Near(Seg2, 0.2));
	const double Seg2Miss = Ashen::SegBoxT(-2.0, 2.0, 3.0, 2.0, Box);
	TestTrue(TEXT("2D segment miss is infinity"), std::isinf(Seg2Miss));

	const double Seg3 = Ashen::SegBox3T(-2.0, 2.0, 0.5, 3.0, 2.0, 0.5, Raised);
	TestTrue(TEXT("3D segment first hit"), Near(Seg3, 0.4));
	const double Seg3Miss = Ashen::SegBox3T(-2.0, 0.5, 0.5, 3.0, 0.5, 0.5, Raised);
	TestTrue(TEXT("3D segment miss is infinity"), std::isinf(Seg3Miss));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshCollisionVisibilityTest,
	"AshenSim.Collision.Visibility",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshCollisionVisibilityTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	const Ashen::FDoors Closed = Doors(false, false, false);
	const Ashen::FDoors GatehouseOpen = Doors(true, false, false);

	TestFalse(TEXT("closed gatehouse door blocks LOS"),
		Ashen::HasLineOfSight(0.0, 1.7, -2.2, 0.0, 1.7, 2.2, Closed));
	TestTrue(TEXT("open gatehouse door clears LOS"),
		Ashen::HasLineOfSight(0.0, 1.7, -2.2, 0.0, 1.7, 2.2, GatehouseOpen));
	TestTrue(TEXT("ignoreDoor matches original"),
		Ashen::HasLineOfSight(0.0, 1.7, -2.2, 0.0, 1.7, 2.2, Closed, Ashen::EDoorId::Gatehouse));

	TestFalse(TEXT("well blocks low LOS"),
		Ashen::HasLineOfSight(0.0, 1.7, 13.0, 6.0, 1.7, 13.0, GatehouseOpen));
	TestTrue(TEXT("well does not block above its height"),
		Ashen::HasLineOfSight(0.0, 3.0, 13.0, 6.0, 3.0, 13.0, GatehouseOpen));

	const double ClosedCamera = Ashen::CameraClearT(0.0, -2.2, 1.7, 0.0, 2.2, 1.7, Closed);
	TestTrue(TEXT("camera stops at closed gatehouse door"), Near(ClosedCamera, 0.5272727272727273, 1e-9));
	const double OpenCamera = Ashen::CameraClearT(0.0, -2.2, 1.7, 0.0, 2.2, 1.7, GatehouseOpen);
	TestTrue(TEXT("camera passes open gatehouse door"), Near(OpenCamera, 1.0));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshCollisionMovementTest,
	"AshenSim.Collision.Movement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshCollisionMovementTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	double X = -1.15;
	double Z = -0.31;
	Ashen::MovePlayerCircle(X, Z, 0.0, 0.0, 0.2, 0.35, Doors(false, false, false));
	TestTrue(TEXT("closed gatehouse door keeps x"), Near(X, -1.15));
	TestTrue(TEXT("closed gatehouse door stops at wall"), Near(Z, -0.35));

	X = -1.15;
	Z = -0.31;
	Ashen::MovePlayerCircle(X, Z, 0.0, 0.0, 0.2, 0.35, Doors(true, false, false));
	TestTrue(TEXT("door assist shifts x toward opening"), Near(X, -0.95, 1e-9));
	TestTrue(TEXT("door assist keeps wall clearance"), Near(Z, -0.35));

	const Ashen::FCollisionBoxes ChapelBoxes = Ashen::SolidBoxes(Doors(false, false, true), 0.45);
	const int Side = Ashen::FindOpening(13.65, 16.5, -1.0, 0.0, 0.35, ChapelBoxes, 1);
	TestEqual(TEXT("findOpening respects positive side filter"), Side, 1);
	const Ashen::FCollisionBoxes Boxes = Ashen::SolidBoxes(Doors(true, false, false), 0.0);

	double MoveX = 1.0;
	double MoveZ = 13.0;
	Ashen::MoveCircle(MoveX, MoveZ, 1.5, 0.0, 0.35, Boxes, Ashen::CylindersAt(0.0));
	TestTrue(TEXT("well pushes circle out on x"), Near(MoveX, 1.35, 1e-9));
	TestTrue(TEXT("well keeps z"), Near(MoveZ, 13.0));
    for (auto Station : {FVector(-9.2,14.,4.), FVector(27.,18.5,.45)})
    {
        X=Station.X; Z=Station.Y-1.;
        for(int I=0;I<50;++I) Ashen::MovePlayerCircle(X,Z,Station.Z,0.,.04,.35,Doors(true,true,true));
        TestTrue(TEXT("player stops at the basket rather than inside the coals"), Z<=Station.Y-.68 && Z>Station.Y-.72);
    }
    X=-8.42; Z=12.95;
    for(int I=0;I<65;++I) Ashen::MovePlayerCircle(X,Z,4.,0.,.04,.35,Doors(true,true,true));
    TestTrue(TEXT("there is a walkable route past the brazier"), Z>15.2);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
