#include "AshDay.h"
#include "AshGhost.h"
#include "AshNight.h"

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
Ashen::FDayState RepairNightState()
{
	Ashen::FDayState State = Ashen::NewDayState();
	State.Phase = Ashen::EDayPhase::Night;
	State.Hearth = Ashen::FDayHearth{true, Ashen::HearthNightBurn};
	return State;
}

Ashen::FWalker LampWalker()
{
	const Ashen::FGhostLightZone& Zone = Ashen::GetWallLampZone();
	Ashen::FWalker Walker;
	Walker.X = Zone.X;
	Walker.Z = Zone.Z;
	Walker.Floor = Zone.Floor;
	return Walker;
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshRepairTacticsTest,
	"AshenSim.Repairs.Tactics",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshRepairTacticsTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	using namespace Ashen;
	const FNightGhostState Calm;

	// Lamp: the lit island halves cold build-up, only while repaired and burning.
	FDayState Dark = RepairNightState();
	FDayState Lit = RepairNightState();
	Lit.Repairs.Lamp = true;
	Lit.LampBurn = 100.0;
	TickNightSurvival(Dark, LampWalker(), 4.0, Calm);
	TickNightSurvival(Lit, LampWalker(), 4.0, Calm);
	TestTrue(TEXT("dark courtyard still chills"), Dark.Cold > 0.0);
	TestEqual(TEXT("lit wall lamp halves the chill"), Lit.Cold, Dark.Cold * LampLightColdFactor, 1e-8);

	// Bolt: a barred door slows the night hearth.
	FDayState Open = RepairNightState();
	FDayState Barred = RepairNightState();
	Barred.Repairs.Bolt = true;
	Barred.Bolted = true;
	BeginDayStep(Open, 1.0);
	BeginDayStep(Barred, 1.0);
	TestEqual(TEXT("open door burns at full rate"), Open.Hearth.Burn, HearthNightBurn - 1.0, 1e-8);
	TestEqual(TEXT("bolted door saves fuel"), Barred.Hearth.Burn, HearthNightBurn - BoltedHearthBurnFactor, 1e-8);

	// Gate: slamming the repaired gate shakes off a nearby hunter on 2F.
	for (const bool bRepaired : {false, true})
	{
		FGhostWorld World;
		ResetGhosts(World);
		FDayState Day = RepairNightState();
		Day.HasLantern = true;
		Day.Repairs.Gate = bRepaired;
		FWalker Walker;
		Walker.X = 26.0; Walker.Y = 4.0; Walker.Z = 21.15; Walker.Floor = EFloor::F2;
		FGhostState& Grey = World.Ghosts[0];
		Grey.X = 20.0; Grey.Y = 4.0; Grey.Z = 21.15; Grey.Floor = EFloor::F2;
		Grey.Mode = EGhostMode::Chase;
		Grey.bHasLastKnown = true;
		Grey.LastKnownX = Walker.X;
		Grey.LastKnownZ = Walker.Z;
		World.Ghosts[1].X = -30.0; World.Ghosts[1].Z = -30.0; World.Ghosts[1].Floor = EFloor::B1;
		Day.PendingNoises.Add(FNightNoise{ENightNoiseKind::Door, 24.0, 4.0, 21.2, EFloor::F2, GhostNoiseDoorRadius});
		UpdateGhosts(World, Day, Walker, FixedDt);
		if (bRepaired)
		{
			TestEqual(TEXT("slammed gate breaks the chase"), static_cast<int32>(Grey.Mode), static_cast<int32>(EGhostMode::Patrol));
			TestFalse(TEXT("slammed gate wipes last known"), Grey.bHasLastKnown);
			TestTrue(TEXT("slammed gate cows the shade"), Grey.Cowed > 0.0);
		}
		else
		{
			TestTrue(TEXT("unrepaired gate noise does not repel"), GhostThreatens(Grey));
		}
	}
	return !HasAnyErrors();
}

#endif
