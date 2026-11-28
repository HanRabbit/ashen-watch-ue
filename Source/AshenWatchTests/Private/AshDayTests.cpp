#include "AshDay.h"
#include "AshNight.h"

#include "Misc/AutomationTest.h"

#include <cmath>

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
struct FDayStand
{
	double X;
	double Y;
	double Z;
	Ashen::EFloor Floor;
};

struct FDayTargetPoint
{
	Ashen::EInteractId Id;
	double X;
	double Y;
	double Z;
	Ashen::EFloor Floor;
};

constexpr FDayStand LanternStand{0.9, 0.0, -5.6, Ashen::EFloor::F1};
constexpr FDayStand BoardStand{1.9, 0.0, -1.6, Ashen::EFloor::F1};
constexpr FDayStand RefuelStand{1.4, 0.0, -4.5, Ashen::EFloor::F1};
constexpr FDayStand HearthStand{-1.3, 0.0, -4.4, Ashen::EFloor::F1};
constexpr FDayStand PotStand{-1.5, 0.0, -2.0, Ashen::EFloor::F1};
constexpr FDayStand DoorInStand{-0.2, 0.0, -1.0, Ashen::EFloor::F1};
constexpr FDayStand ShelfStand{-8.2, 0.0, 6.2, Ashen::EFloor::F1};
constexpr FDayStand LampStand{-5.0, 0.0, 27.4, Ashen::EFloor::F1};
constexpr FDayStand CrateStand{12.1, 0.45, 19.4, Ashen::EFloor::F1};
constexpr FDayStand FlaskStand{15.8, -3.0, 13.0, Ashen::EFloor::B1};
constexpr FDayStand BrazierChapelStand{26.2, 0.45, 18.5, Ashen::EFloor::F1};

constexpr FDayTargetPoint LanternPoint{Ashen::EInteractId::Lantern, 1.8, 0.95, -6.3, Ashen::EFloor::F1};
constexpr FDayTargetPoint BoardPoint{Ashen::EInteractId::Board, 2.95, 1.5, -1.6, Ashen::EFloor::F1};
constexpr FDayTargetPoint RefuelPoint{Ashen::EInteractId::Refuel, 2.2, 1.0, -4.5, Ashen::EFloor::F1};
constexpr FDayTargetPoint HearthPoint{Ashen::EInteractId::Hearth, -2.2, 0.9, -4.4, Ashen::EFloor::F1};
constexpr FDayTargetPoint PotPoint{Ashen::EInteractId::Pot, -2.45, 0.85, -2.55, Ashen::EFloor::F1};
constexpr FDayTargetPoint DoorPoint{Ashen::EInteractId::GhDoor, -0.35, 1.2, 0.25, Ashen::EFloor::F1};
constexpr FDayTargetPoint ShelfPoint{Ashen::EInteractId::Shelf, -9.25, 1.1, 5.15, Ashen::EFloor::F1};
constexpr FDayTargetPoint LampPoint{Ashen::EInteractId::Lamp, -5.0, 1.9, 28.65, Ashen::EFloor::F1};
constexpr FDayTargetPoint CratePoint{Ashen::EInteractId::Crate, 12.1, 1.35, 20.6, Ashen::EFloor::F1};
constexpr FDayTargetPoint FlaskPoint{Ashen::EInteractId::Flask, 14.8, -2.0, 13.0, Ashen::EFloor::B1};
constexpr FDayTargetPoint ChapelDoorPoint{Ashen::EInteractId::ChapelFront, 13.25, 1.65, 16.5, Ashen::EFloor::F1};
constexpr FDayTargetPoint GatePoint{Ashen::EInteractId::Gate, 24.0, 5.2, 21.2, Ashen::EFloor::F2};
constexpr FDayTargetPoint BrazierChapelPoint{Ashen::EInteractId::BrazierChapel, 27.0, 1.45, 18.5, Ashen::EFloor::F1};
constexpr FDayTargetPoint BellPoint{Ashen::EInteractId::Bell, 1.36, 1.6, 1.04, Ashen::EFloor::F1};

double YawTo(const FDayStand& Stand, const FDayTargetPoint& Point)
{
	return std::atan2(Point.X - Stand.X, Point.Z - Stand.Z);
}

Ashen::FDayTarget PickAt(const Ashen::FDayState& State, const FDayStand& Stand, const FDayTargetPoint& Point)
{
	return Ashen::PickDayTarget(State, Stand.X, Stand.Y, Stand.Z, Stand.Floor, YawTo(Stand, Point));
}

void InteractAt(Ashen::FDayState& State, const FDayStand& Stand, const FDayTargetPoint& Point)
{
	Ashen::Interact(State, Stand.X, Stand.Y, Stand.Z, Stand.Floor, YawTo(Stand, Point));
}

Ashen::FDayTarget UseInStep(Ashen::FDayState& State, const FDayStand& Stand, const FDayTargetPoint& Point)
{
	const Ashen::FDayTarget Target = PickAt(State, Stand, Point);
	Ashen::BeginDayStep(State, Ashen::DayFixedDt);
	InteractAt(State, Stand, Point);
	Ashen::SetLanternRaised(State, false);
	Ashen::EndDayStep(State, Ashen::DayFixedDt);
	return Target;
}

FString PromptAt(const Ashen::FDayState& State, const FDayStand& Stand, const FDayTargetPoint& Point)
{
	return Ashen::TargetPrompt(State, Stand.X, Stand.Y, Stand.Z, Stand.Floor, YawTo(Stand, Point));
}

bool NearlyEqual(const double A, const double B, const double Tolerance = 1e-9)
{
	return std::abs(A - B) <= Tolerance * (1.0 + std::abs(A) + std::abs(B));
}

void CheckNear(FAutomationTestBase& Test, const TCHAR* Label, const double Actual, const double Expected, const double Tolerance = 1e-9)
{
	Test.TestTrue(Label, NearlyEqual(Actual, Expected, Tolerance));
}

void CheckToastContains(FAutomationTestBase& Test, const FString& Text, const FString& Substring)
{
	const bool bFound = Text.Contains(Substring);
	Test.TestTrue(*FString::Printf(TEXT("toast '%s' contains '%s'"), *Text, *Substring), bFound);
}

Ashen::FDayState DayState()
{
	Ashen::FDayState State = Ashen::NewDayState();
	State.Phase = Ashen::EDayPhase::Day;
	return State;
}

struct FDuskSnapshotProbe
{
	int32 Calls = 0;
	Ashen::EDayPhase PhaseAtCall = Ashen::EDayPhase::Tutorial;
	double ClockAtCall = 0.0;
};

void CaptureDuskSnapshot(void* User, const Ashen::FDayState& State)
{
	FDuskSnapshotProbe* Probe = static_cast<FDuskSnapshotProbe*>(User);
	++Probe->Calls;
	Probe->PhaseAtCall = State.Phase;
	Probe->ClockAtCall = State.Clock;
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshDayTutorialTest,
	"AshenSim.Day.TutorialBoardAndPause",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshDayTutorialTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	Ashen::FDayState State = Ashen::NewDayState();
	TestEqual(TEXT("starts in tutorial"), static_cast<int32>(State.Phase), static_cast<int32>(Ashen::EDayPhase::Tutorial));
	TestEqual(TEXT("starts with no lantern"), State.HasLantern, false);
	TestEqual(TEXT("starts with board unread"), State.BoardRead, false);
	CheckNear(*this, TEXT("original starting oil"), State.LanternOil, 60.0);

	Ashen::TickDay(State, 30.0);
	CheckNear(*this, TEXT("tutorial clock stays frozen"), State.Total, 0.0);
	TestEqual(TEXT("tutorial stays tutorial"), static_cast<int32>(State.Phase), static_cast<int32>(Ashen::EDayPhase::Tutorial));

	TestTrue(TEXT("lantern prompt"), PromptAt(State, LanternStand, LanternPoint) == FString(TEXT("拾取提灯")));
	UseInStep(State, LanternStand, LanternPoint);
	TestTrue(TEXT("lantern picked up"), State.HasLantern);
	TestTrue(TEXT("pickup lights the lantern"), State.LanternOn);
	CheckNear(*this, TEXT("pickup frame burns the newly lit hand lantern"), State.LanternOil, 60.0 - Ashen::DayFixedDt);

	Ashen::TickDay(State, 1.0);
	TestEqual(TEXT("lantern alone does not start day"), static_cast<int32>(State.Phase), static_cast<int32>(Ashen::EDayPhase::Tutorial));
	CheckNear(*this, TEXT("lantern burns during tutorial"), State.LanternOil, 59.0 - Ashen::DayFixedDt);

	TestTrue(TEXT("board prompt"), PromptAt(State, BoardStand, BoardPoint) == FString(TEXT("查看任务板")));
	UseInStep(State, BoardStand, BoardPoint);
	TestTrue(TEXT("board opens"), State.BoardOpen);
	TestFalse(TEXT("opening board does not count as read"), State.BoardRead);

	const double OilBeforePause = State.LanternOil;
	Ashen::TickDay(State, 30.0);
	CheckNear(*this, TEXT("open board freezes total time"), State.Total, 0.0);
	CheckNear(*this, TEXT("open board freezes lantern burn"), State.LanternOil, OilBeforePause);

	TestTrue(TEXT("board close succeeds"), Ashen::CloseBoard(State));
	TestFalse(TEXT("board closed"), State.BoardOpen);
	TestTrue(TEXT("closing board marks it read"), State.BoardRead);
	TestEqual(TEXT("still tutorial until next BeginDayStep"), static_cast<int32>(State.Phase), static_cast<int32>(Ashen::EDayPhase::Tutorial));

	Ashen::TickDay(State, Ashen::DayFixedDt);
	TestEqual(TEXT("tutorial advances to day"), static_cast<int32>(State.Phase), static_cast<int32>(Ashen::EDayPhase::Day));
	CheckNear(*this, TEXT("transition frame does not add day time"), State.Total, 0.0);
	CheckNear(*this, TEXT("same-frame hand lantern burn after transition"), State.LanternOil, OilBeforePause - Ashen::DayFixedDt);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshDayBeginEndOrderTest,
	"AshenSim.Day.BeginEndSameFrameOrder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshDayBeginEndOrderTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	Ashen::FDayState State = DayState();
	State.HasLantern = true;
	State.LanternOn = true;
	State.LanternOil = 100.0;
	State.LampBurn = 100.0;
	State.Braziers.Chapel = 100.0;
	State.Inv.Oil = 1;

	// advancePhase/fixed-light burn happen before the action.
	Ashen::BeginDayStep(State, 10.0);
	CheckNear(*this, TEXT("begin advances clock"), State.Clock, 10.0);
	CheckNear(*this, TEXT("lamp burns in Begin"), State.LampBurn, 90.0);
	CheckNear(*this, TEXT("brazier burns in Begin"), State.Braziers.Chapel, 90.0);
	CheckNear(*this, TEXT("hand lantern not burned before actions"), State.LanternOil, 100.0);
	TestTrue(TEXT("action window is open"), State.IsActionWindowOpen());

	// Refuel uses the pre-End oil level and is then followed by held-lantern burn.
	InteractAt(State, RefuelStand, RefuelPoint);
	CheckNear(*this, TEXT("refuel adds 100 before End"), State.LanternOil, 200.0);
	TestEqual(TEXT("refuel consumes oil stock"), State.Inv.Oil, 0);
	Ashen::SetLanternRaised(State, true);
	CheckNear(*this, TEXT("raise start cost is immediate"), State.LanternOil, 197.0);
	Ashen::EndDayStep(State, 10.0);
	CheckNear(*this, TEXT("End burns held lantern after action"), State.LanternOil, 167.0);
	TestFalse(TEXT("step is no longer active"), State.bDayStepActive);

	// No Begin means no End burn.
	const double Oil = State.LanternOil;
	Ashen::EndDayStep(State, 10.0);
	CheckNear(*this, TEXT("orphan End does nothing"), State.LanternOil, Oil);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshDayDuskBoundaryTest,
	"AshenSim.Day.DuskBoundaryAndSameFrameActions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshDayDuskBoundaryTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	Ashen::FDayState State = DayState();
	State.Clock = 299.0;
	State.HasLantern = true;
	State.LanternOn = true;
	State.LanternOil = 100.0;
	State.LampBurn = 50.0;
	FDuskSnapshotProbe Probe;
	State.OnDuskSnapshot = &CaptureDuskSnapshot;
	State.SnapshotUser = &Probe;

	Ashen::BeginDayStep(State, 1.0);
	CheckNear(*this, TEXT("warning threshold reached"), State.Clock, 300.0);
	TestTrue(TEXT("dusk warning fired once"), State.DuskWarned);
	TestEqual(TEXT("still day at five minutes"), static_cast<int32>(State.Phase), static_cast<int32>(Ashen::EDayPhase::Day));
	Ashen::EndDayStep(State, 1.0);

	State.Inv.Wood = 2;
	State.Inv.Iron = 2;
	Ashen::BeginDayStep(State, 60.0);
	TestEqual(TEXT("day reaches dusk boundary"), static_cast<int32>(State.Phase), static_cast<int32>(Ashen::EDayPhase::Dusk));
	TestTrue(TEXT("dusk handoff is ready"), State.DuskHandoffReady);
	TestTrue(TEXT("dusk snapshot is pending"), State.DuskSnapshotPending);
	TestTrue(TEXT("dusk transition frame permits actions"), State.bDuskBoundaryThisStep && State.IsActionWindowOpen());
	CheckNear(*this, TEXT("dusk resets phase clock"), State.Clock, 0.0);
	CheckNear(*this, TEXT("fixed lamp burns on transition frame"), State.LampBurn, 0.0);
	TestEqual(TEXT("snapshot callback ran exactly once"), Probe.Calls, 1);
	TestEqual(TEXT("snapshot callback can be loaded as dusk"), static_cast<int32>(Probe.PhaseAtCall), static_cast<int32>(Ashen::EDayPhase::Dusk));
	CheckNear(*this, TEXT("snapshot callback sees fresh dusk clock"), Probe.ClockAtCall, 0.0);

	int32 SnapshotIndex = INDEX_NONE;
	int32 RepairSfxIndex = INDEX_NONE;
	for (int32 Index = 0; Index < State.PendingEvents.Num(); ++Index)
	{
		const Ashen::FDayEvent& Event = State.PendingEvents[Index];
		if (Event.Kind == Ashen::EDayEventKind::Snapshot)
		{
			SnapshotIndex = Index;
		}
	}
	TestTrue(TEXT("repair is legal at dusk"), Ashen::ConfirmRepair(State, Ashen::ERepairId::Bolt));
	for (int32 Index = 0; Index < State.PendingEvents.Num(); ++Index)
	{
		const Ashen::FDayEvent& Event = State.PendingEvents[Index];
		if (Event.Kind == Ashen::EDayEventKind::Sfx && Event.Id == FString(TEXT("repair")))
		{
			RepairSfxIndex = Index;
		}
	}
	TestTrue(TEXT("snapshot is queued before same-frame dusk action"), SnapshotIndex != INDEX_NONE && RepairSfxIndex > SnapshotIndex);
	TestTrue(TEXT("dusk repair consumes once"), State.Repairs.Bolt);

	const double TotalBeforeHandoff = State.Total;
	InteractAt(State, HearthStand, HearthPoint);
	TestEqual(TEXT("hearth at dusk starts night"), static_cast<int32>(State.Phase), static_cast<int32>(Ashen::EDayPhase::Night));
	TestTrue(TEXT("night handoff is recorded"), State.NightHandoffRequested);
	TestTrue(TEXT("night start is visible to ghost scheduler"), State.bNightStartedThisStep);
	TestTrue(TEXT("night hearth is re-lit"), State.Hearth.Lit);
	CheckNear(*this, TEXT("night hearth starts at 240s"), State.Hearth.Burn, Ashen::HearthNightBurn);
	CheckNear(*this, TEXT("hearth handoff adds remaining dusk to Total"), State.Total, TotalBeforeHandoff + Ashen::DuskLength);
	CheckNear(*this, TEXT("night resets phase clock"), State.Clock, 0.0);
	CheckNear(*this, TEXT("night resets NightT"), State.NightT, 0.0);
	CheckNear(*this, TEXT("night resets SafeT"), State.SafeT, 0.0);

	Ashen::EndDayStep(State, 60.0);
	CheckNear(*this, TEXT("hand lantern still burns on transition frame"), State.LanternOil, 39.0);
	const double NightTotal = State.Total;
	Ashen::BeginDayStep(State, 1.0);
	CheckNear(*this, TEXT("night clock advances"), State.Clock, 1.0);
	CheckNear(*this, TEXT("night time advances Total"), State.Total, NightTotal + 1.0);
	CheckNear(*this, TEXT("night hearth burns before actions"), State.Hearth.Burn, Ashen::HearthNightBurn - 1.0);
	Ashen::EndDayStep(State, 1.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshDaySuppliesRepairsTest,
	"AshenSim.Day.SuppliesRepairConfirmation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshDaySuppliesRepairsTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	Ashen::FDayState State = DayState();

	InteractAt(State, ShelfStand, ShelfPoint);
	InteractAt(State, CrateStand, CratePoint);
	InteractAt(State, FlaskStand, FlaskPoint);
	TestEqual(TEXT("shelf wood"), State.Inv.Wood, 4);
	TestEqual(TEXT("shelf/crate iron"), State.Inv.Iron, 4);
	TestEqual(TEXT("three oil pickups"), State.Inv.Oil, 3);
	TestTrue(TEXT("shelf consumed"), State.Taken.Shelf);
	TestTrue(TEXT("crate consumed"), State.Taken.Crate);
	TestTrue(TEXT("flask consumed"), State.Taken.Flask);

	InteractAt(State, ShelfStand, ShelfPoint);
	InteractAt(State, CrateStand, CratePoint);
	TestEqual(TEXT("one-shot supplies do not duplicate wood"), State.Inv.Wood, 4);
	TestEqual(TEXT("one-shot supplies do not duplicate iron"), State.Inv.Iron, 4);
	TestEqual(TEXT("one-shot supplies do not duplicate oil"), State.Inv.Oil, 3);

	State.Inv = Ashen::FDayInventory{4, 4, 0, 0};
	InteractAt(State, LampStand, LampPoint);
	TestEqual(TEXT("repair target opens confirmation"), static_cast<int32>(State.OpenRepair), static_cast<int32>(Ashen::ERepairId::Lamp));
	TestEqual(TEXT("opening repair spends no wood"), State.Inv.Wood, 4);
	TestEqual(TEXT("opening repair spends no iron"), State.Inv.Iron, 4);

	const double PausedClock = State.Clock;
	Ashen::TickDay(State, 30.0);
	CheckNear(*this, TEXT("repair confirmation pauses time"), State.Clock, PausedClock);
	Ashen::CancelRepair(State);
	TestEqual(TEXT("cancel closes repair UI"), static_cast<int32>(State.OpenRepair), static_cast<int32>(Ashen::ERepairId::None));
	TestEqual(TEXT("cancel leaves wood"), State.Inv.Wood, 4);
	TestEqual(TEXT("cancel leaves iron"), State.Inv.Iron, 4);

	InteractAt(State, LampStand, LampPoint);
	TestTrue(TEXT("lamp repair confirmed"), Ashen::ConfirmRepair(State, Ashen::ERepairId::Lamp));
	TestEqual(TEXT("lamp costs 2 wood"), State.Inv.Wood, 2);
	TestEqual(TEXT("lamp costs 1 iron"), State.Inv.Iron, 3);
	TestTrue(TEXT("lamp marked repaired"), State.Repairs.Lamp);
	Ashen::ConfirmRepair(State, Ashen::ERepairId::Lamp);
	TestEqual(TEXT("repeat confirmation does not spend wood"), State.Inv.Wood, 2);
	TestEqual(TEXT("repeat confirmation does not spend iron"), State.Inv.Iron, 3);

	TestTrue(TEXT("gate repair confirmed"), Ashen::ConfirmRepair(State, Ashen::ERepairId::Gate));
	TestEqual(TEXT("two repairs leave 1 wood"), State.Inv.Wood, 1);
	TestEqual(TEXT("two repairs leave 1 iron"), State.Inv.Iron, 1);
	TestFalse(TEXT("third repair lacks materials"), Ashen::ConfirmRepair(State, Ashen::ERepairId::Bolt));
	TestFalse(TEXT("bolt remains unrepaired"), State.Repairs.Bolt);
	TestEqual(TEXT("failed bolt does not spend wood"), State.Inv.Wood, 1);
	TestEqual(TEXT("failed bolt does not spend iron"), State.Inv.Iron, 1);
	CheckToastContains(*this, State.LastToast, FString(TEXT("材料不足")));

	Ashen::FDayState Food = DayState();
	UseInStep(Food, PotStand, PotPoint);
	TestTrue(TEXT("pot consumes the one food reserve"), Food.Taken.Food);
	TestEqual(TEXT("pot produces one meal"), Food.Inv.Meal, 1);
	Food.Health = 50.0;
	Food.Cold = 200.0;
	Ashen::BeginDayStep(Food, Ashen::DayFixedDt);
	Ashen::EatMeal(Food);
	Ashen::SetLanternRaised(Food, false);
	Ashen::EndDayStep(Food, Ashen::DayFixedDt);
	CheckNear(*this, TEXT("meal heals 30"), Food.Health, 80.0);
	CheckNear(*this, TEXT("meal halves cold, then day recovery settles the frame"), Food.Cold, 100.0 - Ashen::NonNightColdRecovery * Ashen::DayFixedDt);
	TestEqual(TEXT("meal consumed"), Food.Inv.Meal, 0);
	Ashen::BeginDayStep(Food, Ashen::DayFixedDt);
	Ashen::EatMeal(Food);
	Ashen::SetLanternRaised(Food, false);
	Ashen::EndDayStep(Food, Ashen::DayFixedDt);
	CheckNear(*this, TEXT("no second meal heal"), Food.Health, 80.0);
	CheckNear(*this, TEXT("non-night cold keeps recovering"), Food.Cold, 100.0 - 2.0 * Ashen::NonNightColdRecovery * Ashen::DayFixedDt);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshDayLanternBurnTest,
	"AshenSim.Day.LanternRefuelAndFixedBurns",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshDayLanternBurnTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	Ashen::FDayState State = DayState();
	State.HasLantern = true;
	State.LanternOn = true;
	State.LanternOil = 60.0;

	Ashen::TickDay(State, 10.0);
	CheckNear(*this, TEXT("lit lantern burns one second per second"), State.LanternOil, 50.0);
	Ashen::BeginDayStep(State, 10.0);
	Ashen::SetLanternRaised(State, true);
	CheckNear(*this, TEXT("raise spends 3 immediately"), State.LanternOil, 47.0);
	Ashen::EndDayStep(State, 10.0);
	CheckNear(*this, TEXT("raised lantern burns at 3x"), State.LanternOil, 17.0);

	Ashen::BeginDayStep(State, Ashen::DayFixedDt);
	Ashen::ToggleLantern(State);
	Ashen::SetLanternRaised(State, false);
	Ashen::EndDayStep(State, Ashen::DayFixedDt);
	TestFalse(TEXT("toggle turns lantern off"), State.LanternOn);
	Ashen::TickDay(State, 10.0);
	CheckNear(*this, TEXT("off lantern does not burn"), State.LanternOil, 17.0);

	Ashen::BeginDayStep(State, Ashen::DayFixedDt);
	Ashen::ToggleLantern(State);
	Ashen::SetLanternRaised(State, false);
	Ashen::EndDayStep(State, Ashen::DayFixedDt);
	CheckNear(*this, TEXT("toggle-on frame burns one-second rate"), State.LanternOil, 17.0 - Ashen::DayFixedDt);

	Ashen::BeginDayStep(State, 10.0);
	Ashen::SetLanternRaised(State, true);
	CheckNear(*this, TEXT("second raise start cost"), State.LanternOil, 14.0 - Ashen::DayFixedDt);
	Ashen::EndDayStep(State, 10.0);
	CheckNear(*this, TEXT("oil never goes negative"), State.LanternOil, 0.0);
	TestFalse(TEXT("empty lantern turns off"), State.LanternOn);
	TestFalse(TEXT("empty lantern drops raised state"), State.LanternRaised);
	Ashen::SetLanternRaised(State, true);
	TestFalse(TEXT("empty lantern cannot be raised/lit"), State.LanternOn);

	State.LanternOn = false;
	State.LanternOil = 0.0;
	State.Inv.Oil = 5;
	InteractAt(State, RefuelStand, RefuelPoint);
	InteractAt(State, RefuelStand, RefuelPoint);
	InteractAt(State, RefuelStand, RefuelPoint);
	CheckNear(*this, TEXT("three refuels reach 300"), State.LanternOil, 300.0);
	TestEqual(TEXT("three refuels consume three stock"), State.Inv.Oil, 2);
	InteractAt(State, RefuelStand, RefuelPoint);
	CheckNear(*this, TEXT("full tank refuses refuel"), State.LanternOil, 300.0);
	TestEqual(TEXT("full tank does not spend stock"), State.Inv.Oil, 2);
	CheckToastContains(*this, State.LastToast, FString(TEXT("浪费")));

	State.LanternOil = 201.0;
	InteractAt(State, RefuelStand, RefuelPoint);
	CheckNear(*this, TEXT("would-overflow refuel refused"), State.LanternOil, 201.0);
	TestEqual(TEXT("would-overflow leaves stock"), State.Inv.Oil, 2);
	State.LanternOil = 200.0;
	InteractAt(State, RefuelStand, RefuelPoint);
	CheckNear(*this, TEXT("exactly-full refuel accepted"), State.LanternOil, 300.0);
	TestEqual(TEXT("exactly-full refuel spends one"), State.Inv.Oil, 1);

	Ashen::FDayState Lights = DayState();
	Lights.Repairs.Lamp = true;
	Lights.Inv.Oil = 2;
	UseInStep(Lights, LampStand, LampPoint);
	CheckNear(*this, TEXT("wall lamp starts at 180"), Lights.LampBurn, 180.0);
	TestEqual(TEXT("wall lamp spends one oil"), Lights.Inv.Oil, 1);
	UseInStep(Lights, BrazierChapelStand, BrazierChapelPoint);
	CheckNear(*this, TEXT("next Begin burns the already-lit wall lamp"), Lights.LampBurn, 180.0 - Ashen::DayFixedDt);
	CheckNear(*this, TEXT("chapel brazier starts at 180"), Lights.Braziers.Chapel, 180.0);
	TestEqual(TEXT("chapel brazier spends one oil"), Lights.Inv.Oil, 0);

	Ashen::TickDay(Lights, 10.0);
	CheckNear(*this, TEXT("wall lamp burns during Begin"), Lights.LampBurn, 170.0 - Ashen::DayFixedDt);
	CheckNear(*this, TEXT("brazier burns during Begin"), Lights.Braziers.Chapel, 170.0);
	Ashen::TickDay(Lights, 200.0);
	CheckNear(*this, TEXT("wall lamp reaches zero"), Lights.LampBurn, 0.0);
	CheckNear(*this, TEXT("brazier reaches zero"), Lights.Braziers.Chapel, 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshDayDoorsAndLosTest,
	"AshenSim.Day.DoorsBodyBlockAndLineOfSight",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshDayDoorsAndLosTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	Ashen::FDayState Tutorial = Ashen::NewDayState();
	const Ashen::FDayTarget TutorialDoor = PickAt(Tutorial, DoorInStand, DoorPoint);
	TestTrue(TEXT("tutorial door is visible"), TutorialDoor.Id == Ashen::EInteractId::GhDoor);
	TestFalse(TEXT("tutorial door is disabled"), TutorialDoor.bEnabled);
	TestTrue(TEXT("tutorial door reason"),
		FString::Printf(TEXT("%s：%s"), *TutorialDoor.Label, *TutorialDoor.Reason)
			== FString(TEXT("门房门：先拾取提灯并看过任务板")));

	Ashen::FDayState State = DayState();
	const Ashen::FDayTarget ClosedDoorTarget = PickAt(State, DoorInStand, DoorPoint);
	TestTrue(TEXT("closed door remains targetable through its own ignoreDoor"), ClosedDoorTarget.Id == Ashen::EInteractId::GhDoor);
	TestTrue(TEXT("closed door prompt opens it"), ClosedDoorTarget.bEnabled);

	InteractAt(State, DoorInStand, DoorPoint);
	TestTrue(TEXT("gatehouse door opens"), State.Doors.Gatehouse);
	Ashen::Interact(State, 0.0, 0.0, 0.25, Ashen::EFloor::F1, YawTo(FDayStand{0.0, 0.0, 0.25, Ashen::EFloor::F1}, DoorPoint));
	TestTrue(TEXT("body in door footprint prevents closing"), State.Doors.Gatehouse);
	CheckToastContains(*this, State.LastToast, FString(TEXT("门口有东西挡着")));

	InteractAt(State, DoorInStand, DoorPoint);
	TestFalse(TEXT("clear inside stand closes gatehouse door"), State.Doors.Gatehouse);

	State.Doors.ChapelFront = true;
	Ashen::Interact(State, ChapelDoorPoint.X, 0.45, ChapelDoorPoint.Z, Ashen::EFloor::F1,
		YawTo(FDayStand{ChapelDoorPoint.X, 0.45, ChapelDoorPoint.Z, Ashen::EFloor::F1}, ChapelDoorPoint));
	TestTrue(TEXT("body in chapel door prevents closing"), State.Doors.ChapelFront);

	State.Repairs.Gate = true;
	State.Doors.Gate = true;
	Ashen::Interact(State, GatePoint.X, 4.0, GatePoint.Z, Ashen::EFloor::F2,
		YawTo(FDayStand{GatePoint.X, 4.0, GatePoint.Z, Ashen::EFloor::F2}, GatePoint));
	TestTrue(TEXT("body in 2F gate prevents closing"), State.Doors.Gate);

	Ashen::FDayState Los = DayState();
	const FDayStand BellStand{2.2, 0.0, -0.55, Ashen::EFloor::F1};
	const Ashen::FDayTarget BellTarget = PickAt(Los, BellStand, BellPoint);
	TestFalse(TEXT("closed-door/wall LOS prevents selecting the bell through the gatehouse shell"),
		BellTarget.Id == Ashen::EInteractId::Bell);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshDayAllTargetsTest,
	"AshenSim.Day.AllOriginalInteractionPoints",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshDayAllTargetsTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	struct FCase
	{
		Ashen::EInteractId Id;
		FDayTargetPoint Point;
		FDayStand Stand;
	};
	const FCase Cases[] = {
		{Ashen::EInteractId::Lantern, LanternPoint, LanternStand},
		{Ashen::EInteractId::Board, BoardPoint, BoardStand},
		{Ashen::EInteractId::Refuel, RefuelPoint, RefuelStand},
		{Ashen::EInteractId::Hearth, {Ashen::EInteractId::Hearth, -2.2, 0.9, -4.4, Ashen::EFloor::F1}, {-1.3, 0.0, -4.4, Ashen::EFloor::F1}},
		{Ashen::EInteractId::Pot, {Ashen::EInteractId::Pot, -2.45, 0.85, -2.55, Ashen::EFloor::F1}, {-1.5, 0.0, -2.0, Ashen::EFloor::F1}},
		{Ashen::EInteractId::Woodpile, {Ashen::EInteractId::Woodpile, -2.2, 0.6, -6.45, Ashen::EFloor::F1}, {-1.3, 0.0, -6.3, Ashen::EFloor::F1}},
		{Ashen::EInteractId::GhDoor, DoorPoint, DoorInStand},
		{Ashen::EInteractId::Bolt, {Ashen::EInteractId::Bolt, 0.5, 1.25, -0.1, Ashen::EFloor::F1}, {0.4, 0.0, -1.1, Ashen::EFloor::F1}},
		{Ashen::EInteractId::Bell, BellPoint, {1.4, 0.0, 1.5, Ashen::EFloor::F1}},
		{Ashen::EInteractId::Shelf, ShelfPoint, ShelfStand},
		{Ashen::EInteractId::Lamp, LampPoint, LampStand},
		{Ashen::EInteractId::Gate, GatePoint, {23.2, 4.0, 21.15, Ashen::EFloor::F2}},
		{Ashen::EInteractId::Crate, CratePoint, CrateStand},
		{Ashen::EInteractId::ChapelFront, ChapelDoorPoint, {12.6, 0.45, 16.5, Ashen::EFloor::F1}},
		{Ashen::EInteractId::Flask, FlaskPoint, FlaskStand},
		{Ashen::EInteractId::Chest, {Ashen::EInteractId::Chest, 28.4, 1.7, 16.5, Ashen::EFloor::F1}, {27.6, 0.45, 16.5, Ashen::EFloor::F1}},
		{Ashen::EInteractId::Cellar, {Ashen::EInteractId::Cellar, 5.9, -1.8, 6.85, Ashen::EFloor::B1}, {5.9, -3.0, 8.0, Ashen::EFloor::B1}},
		{Ashen::EInteractId::Cot, {Ashen::EInteractId::Cot, 0.6, 0.5, -7.3, Ashen::EFloor::F1}, {0.6, 0.0, -6.5, Ashen::EFloor::F1}},
		{Ashen::EInteractId::BrazierChapel, BrazierChapelPoint, BrazierChapelStand},
		{Ashen::EInteractId::BrazierSide, {Ashen::EInteractId::BrazierSide, -9.2, 5.0, 14.0, Ashen::EFloor::F2}, {-9.2, 4.0, 15.2, Ashen::EFloor::F2}},
	};

	for (const FCase& Case : Cases)
	{
		Ashen::FDayState State = Ashen::NewDayState();
		const Ashen::FDayTarget Target = PickAt(State, Case.Stand, Case.Point);
		if (Target.Id != Case.Id)
		{
			AddError(FString::Printf(TEXT("target %d expected from original stand, got %d"),
				static_cast<int32>(Case.Id), static_cast<int32>(Target.Id)));
		}
	}
	return !HasAnyErrors();
}
#endif
