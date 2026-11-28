#include "AshNight.h"
#include "AshRun.h"

#include "Misc/AutomationTest.h"

#include <cmath>

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
bool AshRunNightNear(const double A, const double B, const double Tolerance = 1e-9)
{
	return std::abs(A - B) <= Tolerance * (1.0 + std::abs(A) + std::abs(B));
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshRunNightIntegrationTest,
	"AshenSim.Night.StepRunOwnsClockAndGhostLifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshRunNightIntegrationTest::RunTest(const FString& Parameters)
{
	(void)Parameters;

	Ashen::FDayState Day = Ashen::NewDayState();
	Day.Phase = Ashen::EDayPhase::Dusk;
	Day.Clock = Ashen::DuskLength - Ashen::FixedDt;
	Day.Total = 100.0;
	Day.Played = 100.0;
	Day.HasLantern = true;

	Ashen::FWalker Walker;
	Walker.X = -1.0;
	Walker.Y = 0.0;
	Walker.Z = -4.0;
	Walker.Floor = Ashen::EFloor::F1;

	Ashen::FGhostWorld Ghosts;
	Ashen::FRunInput Input;
	Input.Yaw = 0.0;
	Ashen::StepRun(Day, Walker, Ghosts, Input);

	TestEqual(TEXT("StepRun crosses dusk into night"), static_cast<int32>(Day.Phase), static_cast<int32>(Ashen::EDayPhase::Night));
	TestEqual(TEXT("StepRun resets the two ghosts on night start"), Ghosts.Ghosts.Num(), 2);
	TestTrue(TEXT("TickNightSurvival is the only NightT writer"), AshRunNightNear(Day.NightT, Ashen::FixedDt));
	TestTrue(TEXT("Played advances once for the transition frame"), AshRunNightNear(Day.Played, 100.0 + Ashen::FixedDt));
	TestTrue(TEXT("night transition frame starts SafeT"), AshRunNightNear(Day.SafeT, Ashen::FixedDt));

	Day.Clock = 0.0;
	Day.Hearth.Burn = 1000.0;
	Day.SafeT = Ashen::HearthFastForwardSafeSecs;
	Day.HasClapper = true;
	Day.PendingEvents.Reset();
	Walker.X = -1.3;
	Walker.Y = 0.0;
	Walker.Z = -4.4;
	Walker.Floor = Ashen::EFloor::F1;
	Input.Yaw = std::atan2(-2.2 - Walker.X, -4.4 - Walker.Z);
	Input.Actions.Add(Ashen::ERunAction::Use);
	Ashen::StepRun(Day, Walker, Ghosts, Input);

	TestEqual(TEXT("hearth interaction fast-forwards to dawn"), static_cast<int32>(Day.Phase), static_cast<int32>(Ashen::EDayPhase::Dawn));
	TestTrue(TEXT("fast-forward Played does not include skipped time"), AshRunNightNear(Day.Played, 100.0 + 2.0 * Ashen::FixedDt));
	bool bAllDissolving = Ghosts.Ghosts.Num() == 2;
	for (const Ashen::FGhostState& Ghost : Ghosts.Ghosts)
	{
		bAllDissolving = bAllDissolving
			&& (Ghost.Mode == Ashen::EGhostMode::Dissolve || Ghost.Mode == Ashen::EGhostMode::Gone);
	}
	TestTrue(TEXT("dawn dissolves the night ghosts"), bAllDissolving);
	TestTrue(
		TEXT("captured night frame ends at original 360.0166667 NightT"),
		AshRunNightNear(Day.NightT, Ashen::NightLength + Ashen::FixedDt));
	return !HasAnyErrors();
}

#endif
