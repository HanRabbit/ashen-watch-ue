#include "AshCollision.h"
#include "AshRun.h"
#include "AshTraversal.h"

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#include <cmath>

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	bool Near(double A, double B, double Tolerance = 1e-8)
	{
		return std::abs(A - B) <= Tolerance * (1.0 + std::abs(A) + std::abs(B));
	}

	Ashen::FCollisionBox BenchBox()
	{
		return {
			-9.565, 27.401, -7.875, 28.520, 0.0, 1.166,
			false, Ashen::EBoxKind::Prop, "bench"
		};
	}

	Ashen::FCollisionBox LecternBox()
	{
		return {
			29.064, 14.394, 29.936, 15.120, 0.45, 1.850,
			false, Ashen::EBoxKind::Prop, "lectern"
		};
	}

	Ashen::FWalker WalkNorth(
		double X, double Z, double Y, int Steps, const Ashen::FCollisionBoxes* ExtraBoxes)
	{
		Ashen::FWalker Walker;
		Walker.X = X;
		Walker.Y = Y;
		Walker.Z = Z;
		Walker.Floor = Ashen::EFloor::F1;
		const Ashen::FDoors Doors{};
		for (int Step = 0; Step < Steps; ++Step)
		{
			Ashen::StepWalk(Walker, Doors, 1.0, 0.0, 0.0, false, ExtraBoxes);
		}
		return Walker;
	}

	Ashen::FWalker WalkEast(
		double X, double Z, double Y, int Steps, const Ashen::FCollisionBoxes* ExtraBoxes)
	{
		Ashen::FWalker Walker;
		Walker.X = X;
		Walker.Y = Y;
		Walker.Z = Z;
		Walker.Floor = Ashen::EFloor::F1;
		const Ashen::FDoors Doors{};
		for (int Step = 0; Step < Steps; ++Step)
		{
			Ashen::StepWalk(Walker, Doors, 1.0, 0.0, UE_PI / 2.0, false, ExtraBoxes);
		}
		return Walker;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshCourtDressingCollisionTest,
	"AshenSim.CourtDressing.Collision",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshCourtDressingCollisionTest::RunTest(const FString& Parameters)
{
	(void)Parameters;

	const Ashen::FCollisionBoxes Bench = { BenchBox() };
	const Ashen::FCollisionBoxes Lectern = { LecternBox() };

	// Entering the bench from the courtyard stops at its padded front edge.
	const Ashen::FWalker BenchBlocked = WalkNorth(-8.72, 26.80, 0.0, 30, &Bench);
	TestTrue(TEXT("bench blocks the player before its south face"),
		BenchBlocked.Z <= 27.08 && BenchBlocked.Z > 26.80);
	TestTrue(TEXT("bench blocking stays on the courtyard floor"), Near(BenchBlocked.Y, 0.0));

	// A parallel route south of the bench is unchanged.
	const Ashen::FWalker BenchBypassNoDressing = WalkEast(-9.00, 26.80, 0.0, 12, nullptr);
	const Ashen::FWalker BenchBypassWithDressing = WalkEast(-9.00, 26.80, 0.0, 12, &Bench);
	TestTrue(TEXT("bench dressing does not alter the parallel bypass"),
		Near(BenchBypassNoDressing.X, BenchBypassWithDressing.X));

	// The lectern is on the raised chapel slab and blocks at its south face.
	const Ashen::FWalker LecternBlocked = WalkNorth(29.50, 13.80, 0.45, 30, &Lectern);
	TestTrue(TEXT("lectern blocks the player before its south face"),
		LecternBlocked.Z <= 14.10 && LecternBlocked.Z > 13.80);
	TestTrue(TEXT("lectern blocking stays on the chapel floor"), Near(LecternBlocked.Y, 0.45));

	// A parallel route south of the lectern is unchanged.
	const Ashen::FWalker LecternBypassNoDressing = WalkEast(28.50, 13.80, 0.45, 12, nullptr);
	const Ashen::FWalker LecternBypassWithDressing = WalkEast(28.50, 13.80, 0.45, 12, &Lectern);
	TestTrue(TEXT("lectern dressing does not alter the parallel bypass"),
		Near(LecternBypassNoDressing.X, LecternBypassWithDressing.X));

	// The shoulder solver formerly ignored both mounted pieces even though the body stopped.
	const Ashen::FDoors Doors{};
	TestTrue(TEXT("lectern intercepts the boom before it enters the book stand"),
		Ashen::ShoulderCameraClearT(29.5, 13.9, 1.65, 29.5, 14.9, 1.65, Doors, &Lectern) < .49);
	TestTrue(TEXT("low lens stops against the cooper's bench"),
		Ashen::ShoulderCameraClearT(-8.72, 26.9, 1.05, -8.72, 28.0, 1.05, Doors, &Bench) < .49);
	TestTrue(TEXT("bench does not catch a lens on the walkway above"),
		Near(Ashen::ShoulderCameraClearT(-8.72, 26.9, 5., -8.72, 28., 5., Doors, &Bench),
		     Ashen::ShoulderCameraClearT(-8.72, 26.9, 5., -8.72, 28., 5., Doors)));

	// A raised box must not block a player on the lower floor.
	Ashen::FCollisionBox RaisedFake = LecternBox();
	RaisedFake.X0 = -9.0;
	RaisedFake.X1 = -8.4;
	RaisedFake.Z0 = 26.7;
	RaisedFake.Z1 = 27.3;
	const Ashen::FCollisionBoxes Raised = { RaisedFake };
	const Ashen::FWalker LowerFloor = WalkNorth(-8.72, 26.45, 0.0, 12, &Raised);
	const Ashen::FWalker LowerFloorNoDressing = WalkNorth(-8.72, 26.45, 0.0, 12, nullptr);
	TestTrue(TEXT("raised dressing box is floor-limited"),
		Near(LowerFloor.Z, LowerFloorNoDressing.Z));

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
