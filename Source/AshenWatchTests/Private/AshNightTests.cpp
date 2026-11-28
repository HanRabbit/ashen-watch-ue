#include "AshDay.h"
#include "AshNight.h"

#include "Misc/AutomationTest.h"

#include <cmath>

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
struct FAshNightTestStand
{
	double X;
	double Y;
	double Z;
	Ashen::EFloor Floor;
};

struct FAshNightTestTargetPoint
{
	Ashen::EInteractId Id;
	double X;
	double Y;
	double Z;
	Ashen::EFloor Floor;
};

constexpr FAshNightTestStand NightTestHearthStand{-1.3, 0.0, -4.4, Ashen::EFloor::F1};
constexpr FAshNightTestStand NightTestWoodpileStand{-1.3, 0.0, -6.3, Ashen::EFloor::F1};
constexpr FAshNightTestStand NightTestDoorInsideStand{-0.2, 0.0, -1.0, Ashen::EFloor::F1};
constexpr FAshNightTestStand NightTestGateStand{23.2, 4.0, 21.15, Ashen::EFloor::F2};
constexpr FAshNightTestStand NightTestChestStand{27.6, 0.45, 16.5, Ashen::EFloor::F1};
constexpr FAshNightTestStand NightTestBellStand{1.4, 0.0, 1.5, Ashen::EFloor::F1};

constexpr FAshNightTestTargetPoint NightTestHearthPoint{Ashen::EInteractId::Hearth, -2.2, 0.9, -4.4, Ashen::EFloor::F1};
constexpr FAshNightTestTargetPoint NightTestWoodpilePoint{Ashen::EInteractId::Woodpile, -2.2, 0.6, -6.45, Ashen::EFloor::F1};
constexpr FAshNightTestTargetPoint NightTestDoorPoint{Ashen::EInteractId::GhDoor, -0.35, 1.2, 0.25, Ashen::EFloor::F1};
constexpr FAshNightTestTargetPoint NightTestGatePoint{Ashen::EInteractId::Gate, 24.0, 5.2, 21.2, Ashen::EFloor::F2};
constexpr FAshNightTestTargetPoint NightTestChestPoint{Ashen::EInteractId::Chest, 28.4, 1.7, 16.5, Ashen::EFloor::F1};
constexpr FAshNightTestTargetPoint NightTestBellPoint{Ashen::EInteractId::Bell, 1.36, 1.6, 1.04, Ashen::EFloor::F1};

double NightTestYawTo(const FAshNightTestStand& Stand, const FAshNightTestTargetPoint& Point)
{
	return std::atan2(Point.X - Stand.X, Point.Z - Stand.Z);
}

Ashen::FDayTarget NightTestPickAt(const Ashen::FDayState& State, const FAshNightTestStand& Stand, const FAshNightTestTargetPoint& Point)
{
	return Ashen::PickDayTarget(State, Stand.X, Stand.Y, Stand.Z, Stand.Floor, NightTestYawTo(Stand, Point));
}

void NightTestInteractAt(Ashen::FDayState& State, const FAshNightTestStand& Stand, const FAshNightTestTargetPoint& Point)
{
	Ashen::Interact(State, Stand.X, Stand.Y, Stand.Z, Stand.Floor, NightTestYawTo(Stand, Point));
}

bool NightTestNearlyEqual(const double A, const double B, const double Tolerance = 1e-9)
{
	return std::abs(A - B) <= Tolerance * (1.0 + std::abs(A) + std::abs(B));
}

void NightTestCheckNear(FAutomationTestBase& Test, const TCHAR* Label, const double Actual, const double Expected, const double Tolerance = 1e-9)
{
	Test.TestTrue(Label, NightTestNearlyEqual(Actual, Expected, Tolerance));
}

Ashen::FDayState NightTestState()
{
	Ashen::FDayState State = Ashen::NewDayState();
	State.Phase = Ashen::EDayPhase::Night;
	State.Clock = 0.0;
	State.NightT = 0.0;
	State.SafeT = 0.0;
	State.Hearth = Ashen::FDayHearth{true, Ashen::HearthNightBurn};
	return State;
}

int32 NightTestCountEvents(const Ashen::FDayState& State, const Ashen::EDayEventKind Kind)
{
	int32 Count = 0;
	for (const Ashen::FDayEvent& Event : State.PendingEvents)
	{
		if (Event.Kind == Kind)
		{
			++Count;
		}
	}
	return Count;
}

Ashen::FWalker NightTestGatehouseWalker()
{
	Ashen::FWalker Walker;
	Walker.X = -1.0;
	Walker.Y = 0.0;
	Walker.Z = -4.0;
	Walker.Floor = Ashen::EFloor::F1;
	return Walker;
}

Ashen::FWalker NightTestCourtyardWalker()
{
	Ashen::FWalker Walker;
	Walker.X = 0.0;
	Walker.Y = 0.0;
	Walker.Z = 10.0;
	Walker.Floor = Ashen::EFloor::F1;
	return Walker;
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshNightDuskToNightTest,
	"AshenSim.Night.DuskAdvancesIntoNight",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshNightDuskToNightTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	Ashen::FDayState State = Ashen::NewDayState();
	State.Phase = Ashen::EDayPhase::Dusk;
	State.Clock = 30.0;
	State.Total = 20.0;
	State.Played = 20.0;

	Ashen::BeginDayStep(State, 60.0);
	TestEqual(TEXT("dusk advances to night"), static_cast<int32>(State.Phase), static_cast<int32>(Ashen::EDayPhase::Night));
	TestTrue(TEXT("night start flag is visible to Pawn"), State.bNightStartedThisStep);
	TestTrue(TEXT("night handoff is recorded"), State.NightHandoffRequested);
	NightTestCheckNear(*this, TEXT("night clock resets"), State.Clock, 0.0);
	NightTestCheckNear(*this, TEXT("dusk step adds to Total"), State.Total, 80.0);
	NightTestCheckNear(*this, TEXT("dusk step adds to Played"), State.Played, 80.0);
	NightTestCheckNear(*this, TEXT("new night hearth burns in its transition frame"), State.Hearth.Burn, Ashen::HearthNightBurn - 60.0);
	TestTrue(TEXT("dusk handoff state clears at night"), !State.DuskHandoffReady);
	Ashen::EndDayStep(State, 60.0);

	Ashen::BeginDayStep(State, 1.0);
	NightTestCheckNear(*this, TEXT("night phase clock advances"), State.Clock, 1.0);
	NightTestCheckNear(*this, TEXT("night Total advances"), State.Total, 81.0);
	NightTestCheckNear(*this, TEXT("night Played advances"), State.Played, 81.0);
	NightTestCheckNear(*this, TEXT("night hearth burns before actions"), State.Hearth.Burn, Ashen::HearthNightBurn - 61.0);
	Ashen::EndDayStep(State, 1.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshNightFastForwardTest,
	"AshenSim.Night.HearthFastForwardAndPlayed",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshNightFastForwardTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	Ashen::FDayState State = NightTestState();
	State.Clock = 60.0;
	State.Total = 5.0;
	State.Played = 7.0;
	State.NightT = 5.0;
	State.SafeT = Ashen::HearthFastForwardSafeSecs;
	State.HasClapper = true;
	State.Hearth.Burn = Ashen::NightLength;
	State.LampBurn = 100.0;
	State.Braziers.Chapel = 100.0;
	State.Braziers.Side = 100.0;
	State.HasLantern = true;
	State.LanternOn = true;
	State.LanternOil = 50.0;
	State.Cold = 40.0;

	const Ashen::FFastForwardStatus Status = Ashen::FastForwardStatus(State);
	TestTrue(TEXT("fast-forward requirements pass"), Status.bOk);
	TestTrue(TEXT("fast-forward reason is empty on success"), Status.Reason.IsEmpty());

	NightTestInteractAt(State, NightTestHearthStand, NightTestHearthPoint);
	TestEqual(TEXT("fast-forward enters dawn"), static_cast<int32>(State.Phase), static_cast<int32>(Ashen::EDayPhase::Dawn));
	TestTrue(TEXT("dawn start flag is visible to Pawn"), State.bDawnStartedThisStep);
	TestTrue(TEXT("dawn clears night handoff"), !State.NightHandoffRequested);
	NightTestCheckNear(*this, TEXT("fast-forward advances Total"), State.Total, 305.0);
	NightTestCheckNear(*this, TEXT("fast-forward advances NightT"), State.NightT, 305.0);
	NightTestCheckNear(*this, TEXT("fast-forward does not add Played"), State.Played, 7.0);
	NightTestCheckNear(*this, TEXT("fast-forward clears Cold"), State.Cold, 0.0);
	NightTestCheckNear(*this, TEXT("fast-forward drains hearth"), State.Hearth.Burn, 60.0);
	NightTestCheckNear(*this, TEXT("fast-forward drains wall lamp"), State.LampBurn, 0.0);
	NightTestCheckNear(*this, TEXT("fast-forward drains chapel brazier"), State.Braziers.Chapel, 0.0);
	NightTestCheckNear(*this, TEXT("fast-forward drains side brazier"), State.Braziers.Side, 0.0);
	NightTestCheckNear(*this, TEXT("fast-forward burns lantern at normal rate"), State.LanternOil, 0.0);
	TestTrue(TEXT("exhausted lantern turns off"), !State.LanternOn);

	// sim.ts captures `night` before actions: after a hearth fast-forward it
	// still runs one captured night-survival block in the Dawn frame.
	Ashen::FWalker HearthWalker;
	HearthWalker.X = NightTestHearthStand.X;
	HearthWalker.Y = NightTestHearthStand.Y;
	HearthWalker.Z = NightTestHearthStand.Z;
	HearthWalker.Floor = NightTestHearthStand.Floor;
	Ashen::FNightGhostState Ghosts;
	State.bNightFrameCaptured = true;
	const double NightBeforeCapturedFrame = State.NightT;
	const double SafeBeforeCapturedFrame = State.SafeT;
	Ashen::TickNightSurvival(State, HearthWalker, Ashen::DayFixedDt, Ghosts);
	NightTestCheckNear(*this, TEXT("captured night frame still advances NightT"), State.NightT, NightBeforeCapturedFrame + Ashen::DayFixedDt);
	NightTestCheckNear(*this, TEXT("captured night frame still advances SafeT"), State.SafeT, SafeBeforeCapturedFrame + Ashen::DayFixedDt);
	TestTrue(TEXT("captured night frame still records clapper return"), State.ReturnedBeforeDawn);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshNightQuestNoiseTest,
	"AshenSim.Night.ChestQuestChestNoiseAndReturn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshNightQuestNoiseTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	Ashen::FDayState State = NightTestState();
	const int32 QuestsBefore = NightTestCountEvents(State, Ashen::EDayEventKind::Quest);

	const Ashen::FDayTarget ChestTarget = NightTestPickAt(State, NightTestChestStand, NightTestChestPoint);
	TestEqual(TEXT("night chest target exists"), static_cast<int32>(ChestTarget.Id), static_cast<int32>(Ashen::EInteractId::Chest));
	TestTrue(TEXT("night chest is enabled"), ChestTarget.bEnabled);

	NightTestInteractAt(State, NightTestChestStand, NightTestChestPoint);
	TestTrue(TEXT("chest is consumed"), State.ChestTaken);
	TestTrue(TEXT("chest grants clapper"), State.HasClapper);
	TestEqual(TEXT("clapper source records night"), static_cast<int32>(State.ClapperAt), static_cast<int32>(Ashen::EDayClapperAt::Night));
	TestEqual(TEXT("chest emits one quest update"), NightTestCountEvents(State, Ashen::EDayEventKind::Quest), QuestsBefore + 1);
	TestEqual(TEXT("chest emits one noise"), State.PendingNoises.Num(), 1);
	if (State.PendingNoises.Num() == 1)
	{
		TestEqual(TEXT("chest noise kind"), static_cast<int32>(State.PendingNoises[0].Kind), static_cast<int32>(Ashen::ENightNoiseKind::Chest));
		NightTestCheckNear(*this, TEXT("chest noise radius"), State.PendingNoises[0].Radius, Ashen::GhostNoiseChestRadius);
		NightTestCheckNear(*this, TEXT("chest noise uses player floor"), static_cast<int32>(State.PendingNoises[0].Floor), static_cast<int32>(Ashen::EFloor::F1));
	}

	const Ashen::FWalker Gatehouse = NightTestGatehouseWalker();
	Ashen::FNightGhostState Ghosts;
	const int32 QuestsAtChest = NightTestCountEvents(State, Ashen::EDayEventKind::Quest);
	Ashen::TickNightSurvival(State, Gatehouse, 1.0, Ghosts);
	TestTrue(TEXT("clapper return is recorded"), State.ReturnedBeforeDawn);
	TestEqual(TEXT("clapper return emits one quest update"), NightTestCountEvents(State, Ashen::EDayEventKind::Quest), QuestsAtChest + 1);
	NightTestCheckNear(*this, TEXT("safe gatehouse accumulates SafeT"), State.SafeT, 1.0);
	Ashen::TickNightSurvival(State, Gatehouse, 1.0, Ghosts);
	TestEqual(TEXT("clapper return does not duplicate quest update"), NightTestCountEvents(State, Ashen::EDayEventKind::Quest), QuestsAtChest + 1);

	Ghosts.bThreatens = true;
	Ashen::TickNightSurvival(State, Gatehouse, 1.0, Ghosts);
	NightTestCheckNear(*this, TEXT("threat resets SafeT"), State.SafeT, 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshNightColdFailureTest,
	"AshenSim.Night.ColdHurtAndFailureOwnership",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshNightColdFailureTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	Ashen::FDayState State = NightTestState();
	const Ashen::FWalker Outside = NightTestCourtyardWalker();
	Ashen::FNightGhostState Ghosts;

	Ashen::TickNightSurvival(State, Outside, 10.0, Ghosts);
	NightTestCheckNear(*this, TEXT("night time advances in survival"), State.NightT, 10.0);
	NightTestCheckNear(*this, TEXT("outside cold accumulates"), State.Cold, 10.0);
	NightTestCheckNear(*this, TEXT("outside SafeT stays zero"), State.SafeT, 0.0);

	const Ashen::FWalker Gatehouse = NightTestGatehouseWalker();
	Ashen::TickNightSurvival(State, Gatehouse, 2.0, Ghosts);
	NightTestCheckNear(*this, TEXT("hearth warms at original rate"), State.Cold, 6.0);
	NightTestCheckNear(*this, TEXT("gatehouse safe time accumulates"), State.SafeT, 2.0);
	Ghosts.bInGatehouse = true;
	Ashen::TickNightSurvival(State, Gatehouse, 1.0, Ghosts);
	NightTestCheckNear(*this, TEXT("gatehouse occupant resets SafeT"), State.SafeT, 0.0);

	Ashen::FDayState Fatal = NightTestState();
	Fatal.Cold = Ashen::HearthColdThreshold;
	Fatal.Health = 0.5;
	Ashen::BeginDayStep(Fatal, 0.0);
	Ashen::TickNightSurvival(Fatal, Outside, 1.0, Ghosts);
	NightTestCheckNear(*this, TEXT("cold damage drops health"), Fatal.Health, 0.0);
	TestEqual(TEXT("cold writes original failure reason"), Fatal.FailReason, FString(TEXT("你冻倒在了夜里")));
	TestEqual(TEXT("cold does not commit failure before End"), static_cast<int32>(Fatal.Phase), static_cast<int32>(Ashen::EDayPhase::Night));
	Ashen::EndDayStep(Fatal, 0.0);
	TestEqual(TEXT("End commits cold failure"), static_cast<int32>(Fatal.Phase), static_cast<int32>(Ashen::EDayPhase::Failed));
	TestEqual(TEXT("failed phase event is emitted"), NightTestCountEvents(Fatal, Ashen::EDayEventKind::Phase), 1);

	Ashen::FDayState Hit = NightTestState();
	Ashen::BeginDayStep(Hit, 0.0);
	Ashen::ApplyGhostHit(Hit, 25.0, TEXT("你倒在了灰影的扑击下"));
	NightTestCheckNear(*this, TEXT("ghost hit damages health"), Hit.Health, 75.0);
	NightTestCheckNear(*this, TEXT("ghost hit sets hurt flash"), Hit.HurtFlash, Ashen::GhostHitFlashSeconds);
	Ashen::ApplyGhostHit(Hit, 100.0, TEXT("你倒在了灰影的扑击下"));
	NightTestCheckNear(*this, TEXT("ghost hit clamps health"), Hit.Health, 0.0);
	TestEqual(TEXT("ghost hit writes supplied failure reason"), Hit.FailReason, FString(TEXT("你倒在了灰影的扑击下")));
	Ashen::EndDayStep(Hit, 0.0);
	TestEqual(TEXT("End commits ghost failure"), static_cast<int32>(Hit.Phase), static_cast<int32>(Ashen::EDayPhase::Failed));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshNightDawnDoorWindTest,
	"AshenSim.Night.DawnBellDoorsNoiseAndWindIds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshNightDawnDoorWindTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	TestEqual(TEXT("first fixed interaction id is stable"), static_cast<int32>(Ashen::EInteractId::Lantern), 0);
	TestEqual(TEXT("twentieth fixed interaction id is stable"), static_cast<int32>(Ashen::EInteractId::BrazierSide), 19);
	TestEqual(TEXT("wind pull is appended after fixed twenty"), static_cast<int32>(Ashen::EInteractId::WindChainPull), 20);
	TestEqual(TEXT("wind hook is appended after fixed twenty"), static_cast<int32>(Ashen::EInteractId::WindChainHook), 21);
	TestEqual(TEXT("none remains 255"), static_cast<int32>(Ashen::EInteractId::None), 255);

	Ashen::FDayState Dawn = Ashen::NewDayState();
	Dawn.Phase = Ashen::EDayPhase::Dawn;
	Dawn.HasClapper = true;
	Dawn.ClapperAt = Ashen::EDayClapperAt::Night;
	const Ashen::FDayTarget InstallTarget = NightTestPickAt(Dawn, NightTestBellStand, NightTestBellPoint);
	TestEqual(TEXT("dawn bell target exists"), static_cast<int32>(InstallTarget.Id), static_cast<int32>(Ashen::EInteractId::Bell));
	TestTrue(TEXT("dawn bell install is enabled"), InstallTarget.bEnabled);
	TestTrue(TEXT("dawn bell prompt installs"), InstallTarget.Label == FString(TEXT("装上钟舌")));

	const int32 QuestsBefore = NightTestCountEvents(Dawn, Ashen::EDayEventKind::Quest);
	NightTestInteractAt(Dawn, NightTestBellStand, NightTestBellPoint);
	TestTrue(TEXT("bell records installed"), Dawn.Installed);
	TestTrue(TEXT("installation consumes clapper"), !Dawn.HasClapper);
	TestEqual(TEXT("installation emits quest update"), NightTestCountEvents(Dawn, Ashen::EDayEventKind::Quest), QuestsBefore + 1);
	TestTrue(TEXT("second bell prompt rings"), NightTestPickAt(Dawn, NightTestBellStand, NightTestBellPoint).Label == FString(TEXT("敲响晨钟")));
	NightTestInteractAt(Dawn, NightTestBellStand, NightTestBellPoint);
	TestTrue(TEXT("bell rings"), Dawn.Rung);
	TestEqual(TEXT("ringing ends the run"), static_cast<int32>(Dawn.Phase), static_cast<int32>(Ashen::EDayPhase::Ended));

	Ashen::FDayState Door = NightTestState();
	Door.Doors.Gatehouse = true;
	Ashen::SetGhostDoorBlocked(Door, Ashen::EDoorId::Gatehouse, true);
	NightTestInteractAt(Door, NightTestDoorInsideStand, NightTestDoorPoint);
	TestTrue(TEXT("ghost body prevents closing gatehouse door"), Door.Doors.Gatehouse);
	TestTrue(TEXT("blocked close uses original denial"), Door.LastToast.Contains(TEXT("门口有东西挡着")));
	Ashen::SetGhostDoorBlocked(Door, Ashen::EDoorId::Gatehouse, false);
	NightTestInteractAt(Door, NightTestDoorInsideStand, NightTestDoorPoint);
	TestFalse(TEXT("clear gatehouse door closes"), Door.Doors.Gatehouse);
	TestTrue(TEXT("night door close emits noise"), Door.PendingNoises.Num() >= 1);
	if (Door.PendingNoises.Num() > 0)
	{
		const Ashen::FNightNoise& Noise = Door.PendingNoises[Door.PendingNoises.Num() - 1];
		TestEqual(TEXT("gatehouse noise is door kind"), static_cast<int32>(Noise.Kind), static_cast<int32>(Ashen::ENightNoiseKind::Door));
		NightTestCheckNear(*this, TEXT("gatehouse door noise radius"), Noise.Radius, Ashen::GhostNoiseDoorRadius);
	}

	Door.Repairs.Gate = true;
	Door.Doors.Gate = false;
	NightTestInteractAt(Door, NightTestGateStand, NightTestGatePoint);
	TestTrue(TEXT("night gate opens"), Door.Doors.Gate);
	TestTrue(TEXT("gate open emits noise"), Door.PendingNoises.Num() >= 2);
	if (Door.PendingNoises.Num() >= 2)
	{
		const Ashen::FNightNoise& Noise = Door.PendingNoises[Door.PendingNoises.Num() - 1];
		TestEqual(TEXT("opening gate uses gate noise kind"), static_cast<int32>(Noise.Kind), static_cast<int32>(Ashen::ENightNoiseKind::Gate));
		NightTestCheckNear(*this, TEXT("gate noise radius"), Noise.Radius, Ashen::GhostNoiseGateRadius);
		NightTestCheckNear(*this, TEXT("gate noise is on 2F"), static_cast<int32>(Noise.Floor), static_cast<int32>(Ashen::EFloor::F2));
	}

	Ashen::FDayState Wood = NightTestState();
	Wood.Inv.Wood = 1;
	TestTrue(TEXT("woodpile is enabled only at night"), NightTestPickAt(Wood, NightTestWoodpileStand, NightTestWoodpilePoint).bEnabled);
	NightTestInteractAt(Wood, NightTestWoodpileStand, NightTestWoodpilePoint);
	TestEqual(TEXT("woodpile consumes wood"), Wood.Inv.Wood, 0);
	NightTestCheckNear(*this, TEXT("woodpile extends hearth"), Wood.Hearth.Burn, Ashen::HearthNightBurn + Ashen::HearthWoodBonus);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshNightWindChainIntegrationTest,
	"AshenSim.Night.WindChainAfterFixedTargets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshNightWindChainIntegrationTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	Ashen::FDayState Day = Ashen::NewDayState();
	Day.Phase = Ashen::EDayPhase::Day;
	Day.WindChain = Ashen::NewWindChain(123456u, true);
	TestTrue(TEXT("wind chain starts active with forced first watch"), Day.WindChain.Active);

	const double Yaw = 0.0;
	const Ashen::FDayTarget Pull = Ashen::PickDayTarget(
		Day, Ashen::WindStandX, 0.0, Ashen::WindStandZ, Ashen::EFloor::F1, Yaw);
	TestEqual(TEXT("wind pull selected after fixed targets"), static_cast<int32>(Pull.Id), static_cast<int32>(Ashen::EInteractId::WindChainPull));
	TestTrue(TEXT("wind pull is enabled"), Pull.bEnabled);

	const int32 SfxBefore = NightTestCountEvents(Day, Ashen::EDayEventKind::Sfx);
	Ashen::Interact(Day, Ashen::WindStandX, 0.0, Ashen::WindStandZ, Ashen::EFloor::F1, Yaw);
	TestTrue(TEXT("day pull sets wind omen"), Day.WindChain.Omen);
	TestTrue(TEXT("day pull emits wind sfx"), NightTestCountEvents(Day, Ashen::EDayEventKind::Sfx) > SfxBefore);

	Ashen::FDayState Night = Day;
	Night.Phase = Ashen::EDayPhase::Night;
	const Ashen::FDayTarget Hook = Ashen::PickDayTarget(
		Night, Ashen::WindStandX, 0.0, Ashen::WindStandZ, Ashen::EFloor::F1, Yaw);
	TestEqual(TEXT("night wind hook selected"), static_cast<int32>(Hook.Id), static_cast<int32>(Ashen::EInteractId::WindChainHook));
	TestTrue(TEXT("night wind hook is enabled"), Hook.bEnabled);
	Ashen::Interact(Night, Ashen::WindStandX, 0.0, Ashen::WindStandZ, Ashen::EFloor::F1, Yaw);
	TestTrue(TEXT("night hook toggles hooked state"), Night.WindChain.Hooked);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshNightLegacyPlayedTest,
	"AshenSim.Night.PlayedPauseAndHurtFlash",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshNightLegacyPlayedTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	Ashen::FDayState Tutorial = Ashen::NewDayState();
	Ashen::BeginDayStep(Tutorial, 1.0);
	Ashen::EndDayStep(Tutorial, 1.0);
	NightTestCheckNear(*this, TEXT("tutorial Played advances"), Tutorial.Played, 1.0);
	NightTestCheckNear(*this, TEXT("tutorial Total stays frozen"), Tutorial.Total, 0.0);

	Tutorial.BoardOpen = true;
	Ashen::BeginDayStep(Tutorial, 5.0);
	Ashen::EndDayStep(Tutorial, 5.0);
	NightTestCheckNear(*this, TEXT("board pause freezes Played"), Tutorial.Played, 1.0);
	NightTestCheckNear(*this, TEXT("board pause freezes Total"), Tutorial.Total, 0.0);
	Tutorial.BoardOpen = false;

	Ashen::FDayState Night = NightTestState();
	Night.HurtFlash = 0.2;
	Ashen::BeginDayStep(Night, 0.1);
	NightTestCheckNear(*this, TEXT("active frame decays hurt flash"), Night.HurtFlash, 0.1);
	Ashen::ApplyGhostHit(Night, 10.0, FString());
	NightTestCheckNear(*this, TEXT("same-frame hit restores full flash"), Night.HurtFlash, Ashen::GhostHitFlashSeconds);
	Ashen::EndDayStep(Night, 0.1);
	Ashen::BeginDayStep(Night, 0.1);
	NightTestCheckNear(*this, TEXT("next active frame decays hit flash"), Night.HurtFlash, Ashen::GhostHitFlashSeconds - 0.1);
	Ashen::EndDayStep(Night, 0.1);
	return true;
}

#endif
