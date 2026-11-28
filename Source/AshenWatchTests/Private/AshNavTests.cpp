#include "AshNav.h"

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#include <cmath>

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
bool NavNear(const double A, const double B)
{
	return std::abs(A - B) <= 1e-8 * (1.0 + std::abs(A) + std::abs(B));
}

Ashen::FDoors OpenNavDoors()
{
	Ashen::FDoors Doors;
	Doors.Gatehouse = true;
	Doors.Gate = true;
	Doors.ChapelFront = true;
	return Doors;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshNavGraphTest,
	"AshenSim.Nav.Graph",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshNavGraphTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	using namespace Ashen;
	const TArray<FGhostNavNode>& Nodes = GetGhostNavNodes();
	const TArray<FGhostNavEdge>& Edges = GetGhostNavEdges();
	TestEqual(TEXT("nav node count"), Nodes.Num(), 95);
	TestEqual(TEXT("nav edge count"), Edges.Num(), 108);
	TestEqual(TEXT("gatehouse node index"), FindGhostNavNode("gh_mid"), 0);

	FGhostNavContext Context;
	Context.Doors = OpenNavDoors();
	TArray<int32> Reachable;
	GhostReachableFrom(FindGhostNavNode("gh_mid"), Context, Reachable);
	TestEqual(TEXT("all authored nodes reachable with doors open"), Reachable.Num(), Nodes.Num());

	const FGhostLightZone& Side = GetBrazierZone(EBrazierId::Side);
	TestFalse(TEXT("side brazier light does not cross the west walk bounds"), GhostInLightZone(Side, -7.0, 14.0, 0.0, true, EFloor::F2));
	TestTrue(TEXT("side brazier center is lit"), GhostInLightZone(Side, Side.X, Side.Z, 0.0, true, EFloor::F2));

	FGhostNavContext LampContext;
	LampContext.Doors = OpenNavDoors();
	LampContext.Lit.Add(GetWallLampZone());
	GhostReachableFrom(FindGhostNavNode("gh_mid"), LampContext, Reachable);
	TestFalse(TEXT("wall lamp blocks c_nw"), Reachable.Contains(FindGhostNavNode("c_nw")));
	TestFalse(TEXT("wall lamp blocks c_n"), Reachable.Contains(FindGhostNavNode("c_n")));
	TestTrue(TEXT("wall lamp leaves south courtyard connected"), Reachable.Contains(FindGhostNavNode("c_s")));
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshNavPathTest,
	"AshenSim.Nav.Paths",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshNavPathTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	using namespace Ashen;
	FGhostNavContext Open;
	Open.Doors = OpenNavDoors();
	const FGhostNavPoint From = FGhostNavPoint::At(0.0, 0.0, -5.5, EFloor::F1);
	TArray<FGhostNavPoint> Path;

	TestTrue(TEXT("gatehouse to B1 exists"), FindGhostPath(From, FGhostNavPoint::At(15.5, -3.0, 13.0, EFloor::B1), Open, true, Path));
	TestTrue(TEXT("B1 path reaches target floor"), Path.Num() > 0 && Path[Path.Num() - 1].Floor == EFloor::B1);
	TestTrue(TEXT("gatehouse to 2F exists"), FindGhostPath(From, FGhostNavPoint::At(22.5, 4.0, 21.15, EFloor::F2), Open, true, Path));
	TestTrue(TEXT("2F path reaches target floor"), Path.Num() > 0 && Path[Path.Num() - 1].Floor == EFloor::F2);

	TestTrue(TEXT("stair refresh path exists"), FindGhostPath(
		FGhostNavPoint::At(4.365, 0.0, 9.90, EFloor::F1),
		FGhostNavPoint::At(10.15, -3.0, 9.9, EFloor::B1),
		Open, true, Path));
	TestTrue(TEXT("stair refresh starts at B1 landing"), Path.Num() > 0 && NavNear(Path[0].X, 10.2) && Path[0].Floor == EFloor::B1);

	FGhostNavContext GateShut = Open;
	GateShut.Doors.Gate = false;
	TArray<int32> ShutPath;
	TArray<int32> OpenPath;
	TestTrue(TEXT("shut-gate detour exists"), FindGhostNavNodePath(
		FindGhostNavNode("n_s4bot"), FindGhostNavNode("g_gal2"), GateShut, ShutPath));
	TestTrue(TEXT("open-gate route exists"), FindGhostNavNodePath(
		FindGhostNavNode("n_s4bot"), FindGhostNavNode("g_gal2"), Open, OpenPath));
	TestTrue(TEXT("shut gate takes the longer route"), ShutPath.Num() > OpenPath.Num());
	return !HasAnyErrors();
}

#endif
