#include "AshGhost.h"
#include "AshNight.h"

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#include <cmath>

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
bool GhostNear(const double A, const double B)
{
	return std::abs(A - B) <= 1e-8 * (1.0 + std::abs(A) + std::abs(B));
}

Ashen::FDayState NightDay()
{
	Ashen::FDayState Day;
	Day.Phase = Ashen::EDayPhase::Night;
	Day.HasLantern = true;
	Day.LanternOil = 400.0;
	Day.Hearth.Lit = true;
	return Day;
}

Ashen::FWalker GatehouseWalker()
{
	Ashen::FWalker Walker;
	Walker.X = 0.0;
	Walker.Y = 0.0;
	Walker.Z = -4.0;
	Walker.Floor = Ashen::EFloor::F1;
	return Walker;
}

int CountHurtEvents(const Ashen::FGhostWorld& World)
{
	int32 Count = 0;
	for (const Ashen::FGhostEvent& Event : World.Events)
	{
		if (Event.Kind == Ashen::EGhostEventKind::Hurt)
		{
			++Count;
		}
	}
	return Count;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshGhostResetTest,
	"AshenSim.Ghost.Reset",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshGhostResetTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	using namespace Ashen;
	FGhostWorld World;
	ResetGhosts(World);
	TestEqual(TEXT("two ghosts spawn"), World.Ghosts.Num(), 2);
	TestTrue(TEXT("grey spawns west of the north walk"), World.Ghosts.Num() == 2 && GhostNear(World.Ghosts[0].X, -6.0) && GhostNear(World.Ghosts[0].Z, 26.2));
	TestTrue(TEXT("wraith spawns in B1"), World.Ghosts.Num() == 2 && World.Ghosts[1].Floor == EFloor::B1);
	TestFalse(TEXT("attack permit starts clear"), World.Attack.bHasHolder || World.Attack.bHasLast);

	DissolveGhosts(World);
	for (const FGhostState& Ghost : World.Ghosts)
	{
		TestEqual(TEXT("dawn sets dissolve"), static_cast<int32>(Ghost.Mode), static_cast<int32>(EGhostMode::Dissolve));
	}
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshGhostPatrolParityTest,
	"AshenSim.Ghost.PatrolParity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshGhostPatrolParityTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	using namespace Ashen;
	FGhostWorld World;
	ResetGhosts(World);
	FDayState Day = NightDay();
	FWalker Walker = GatehouseWalker();
	for (int32 Step = 0; Step < 60 * 20; ++Step)
	{
		Day.NightT += FixedDt;
		UpdateGhosts(World, Day, Walker, FixedDt);
	}
	TestEqual(TEXT("grey and wraith remain"), World.Ghosts.Num(), 2);
	TestTrue(TEXT("grey 20s parity X"), World.Ghosts.Num() == 2 && GhostNear(World.Ghosts[0].X, 10.145213075681019));
	TestTrue(TEXT("grey 20s parity Z"), World.Ghosts.Num() == 2 && GhostNear(World.Ghosts[0].Z, 16.644372457938143));
	TestTrue(TEXT("grey 20s parity yaw"), World.Ghosts.Num() == 2 && GhostNear(World.Ghosts[0].Yaw, 1.6484774559854722));
	TestTrue(TEXT("grey 20s patrol index"), World.Ghosts.Num() == 2 && World.Ghosts[0].PatrolIdx == 3);
	TestTrue(TEXT("wraith 20s parity X"), World.Ghosts.Num() == 2 && GhostNear(World.Ghosts[1].X, 18.106682880566513));
	TestTrue(TEXT("wraith 20s parity Z"), World.Ghosts.Num() == 2 && GhostNear(World.Ghosts[1].Z, 15.124592676591087));
	TestTrue(TEXT("wraith 20s parity yaw"), World.Ghosts.Num() == 2 && GhostNear(World.Ghosts[1].Yaw, 1.1377057419915093));
	TestTrue(TEXT("wraith 20s patrol index"), World.Ghosts.Num() == 2 && World.Ghosts[1].PatrolIdx == 6);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshGhostOwnershipTest,
	"AshenSim.Ghost.DayOwnership",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshGhostOwnershipTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	using namespace Ashen;
	FGhostWorld World;
	FDayState Day = NightDay();
	FWalker Walker = GatehouseWalker();
	World.Ghosts.Reset(); // No contact should mutate survival-owned clocks.
	Day.NightT = 7.0;
	Day.SafeT = 3.25;
	Day.HurtFlash = 0.4;
	const EDayPhase PhaseBefore = Day.Phase;

	UpdateGhosts(World, Day, Walker, FixedDt);
	TestTrue(TEXT("NightT remains TickNightSurvival-owned"), GhostNear(Day.NightT, 7.0));
	TestTrue(TEXT("SafeT remains TickNightSurvival-owned"), GhostNear(Day.SafeT, 3.25));
	TestTrue(TEXT("HurtFlash decay remains BeginDayStep-owned"), GhostNear(Day.HurtFlash, 0.4));
	TestEqual(TEXT("UpdateGhosts does not commit phase"), static_cast<int32>(Day.Phase), static_cast<int32>(PhaseBefore));
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshGhostHitTest,
	"AshenSim.Ghost.HitEvents",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshGhostHitTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	using namespace Ashen;
	FGhostWorld World;
	ResetGhosts(World);
	FDayState Day = NightDay();
	Day.Health = 10.0;
	Day.NightT = 20.0;
	Day.PendingEvents.Reset();
	FWalker Walker = GatehouseWalker();
	Walker.Z = 20.0;

	FGhostState& Grey = World.Ghosts[0];
	Grey.X = 0.0;
	Grey.Y = 0.0;
	Grey.Z = 18.8;
	Grey.Floor = EFloor::F1;
	Grey.Mode = EGhostMode::Windup;
	Grey.T = GetGhostConfig().Grey.Windup - FixedDt * 0.5;
	Grey.bCanSee = true;
	Day.LanternOn = true;

	const int32 PendingBefore = Day.PendingEvents.Num();
	UpdateGhosts(World, Day, Walker, FixedDt);
	TestTrue(TEXT("strike applies damage through ghost state"), GhostNear(Day.Health, 0.0));
	TestTrue(TEXT("strike sets hurt flash"), GhostNear(Day.HurtFlash, 0.6));
	TestTrue(TEXT("strike leaves failure reason for Day"), Day.FailReason.Contains(TEXT("灰影")));
	TestEqual(TEXT("one hurt event in Ghost.Events"), CountHurtEvents(World), 1);
	TestEqual(TEXT("ghost does not queue duplicate Day hurt event"), Day.PendingEvents.Num(), PendingBefore);
	TestEqual(TEXT("EndDayStep retains failed-phase ownership"), static_cast<int32>(Day.Phase), static_cast<int32>(EDayPhase::Night));
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshGhostPermitTest,
	"AshenSim.Ghost.SharedPermit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshGhostPermitTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	using namespace Ashen;
	FGhostWorld World;
	ResetGhosts(World);
	FDayState Day = NightDay();
	Day.LanternOn = true;
	FWalker Walker = GatehouseWalker();
	Walker.Z = 20.0;

	FGhostState& Grey = World.Ghosts[0];
	FGhostState& Wraith = World.Ghosts[1];
	Grey.X = -2.4; Grey.Y = 0.0; Grey.Z = 20.0; Grey.Floor = EFloor::F1;
	Grey.Mode = EGhostMode::Chase; Grey.bCanSee = true; Grey.bHasLastKnown = true;
	Grey.LastKnownX = 0.0; Grey.LastKnownZ = 20.0;
	Wraith.X = 2.4; Wraith.Y = 0.0; Wraith.Z = 20.0; Wraith.Floor = EFloor::F1;
	Wraith.Mode = EGhostMode::Chase; Wraith.bCanSee = true; Wraith.bHasLastKnown = true;
	Wraith.LastKnownX = 0.0; Wraith.LastKnownZ = 20.0;

	int32 MaxConcurrentWindup = 0;
	int32 WindupStarts = 0;
	bool bGreyAttacked = false;
	bool bWraithAttacked = false;
	EGhostMode PreviousGrey = Grey.Mode;
	EGhostMode PreviousWraith = Wraith.Mode;
	for (int32 Step = 0; Step < 60 * 12; ++Step)
	{
		Day.NightT += FixedDt;
		UpdateGhosts(World, Day, Walker, FixedDt);
		const int32 Concurrent = (Grey.Mode == EGhostMode::Windup ? 1 : 0) + (Wraith.Mode == EGhostMode::Windup ? 1 : 0);
		MaxConcurrentWindup = FMath::Max(MaxConcurrentWindup, Concurrent);
		if (PreviousGrey != EGhostMode::Windup && Grey.Mode == EGhostMode::Windup)
		{
			++WindupStarts;
			bGreyAttacked = true;
		}
		if (PreviousWraith != EGhostMode::Windup && Wraith.Mode == EGhostMode::Windup)
		{
			++WindupStarts;
			bWraithAttacked = true;
		}
		PreviousGrey = Grey.Mode;
		PreviousWraith = Wraith.Mode;
	}

	TestTrue(TEXT("only one ghost may enter windup"), MaxConcurrentWindup <= 1);
	TestEqual(TEXT("shared permit attack-start parity"), WindupStarts, 4);
	TestTrue(TEXT("both ghosts get a turn"), bGreyAttacked && bWraithAttacked);
	TestTrue(TEXT("shared-permit damage parity"), GhostNear(Day.Health, 10.0));
	TestTrue(TEXT("latest strike sets hurt flash"), GhostNear(Day.HurtFlash, 0.6));
	TestTrue(TEXT("grey attack parity X"), GhostNear(Grey.X, -1.6799999999999993));
	TestTrue(TEXT("wraith attack parity X"), GhostNear(Wraith.X, 1.6716666666666684));
	TestTrue(TEXT("grey waits under shared permit"), Grey.bWaiting);
	TestEqual(TEXT("wraith recovers after strike"), static_cast<int32>(Wraith.Mode), static_cast<int32>(EGhostMode::Recover));
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshGhostLightNoiseWindTest,
	"AshenSim.Ghost.LightNoiseWindChain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshGhostLightNoiseWindTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	using namespace Ashen;
	FGhostWorld World;
	ResetGhosts(World);
	FDayState Day = NightDay();
	Day.LampBurn = 60.0;
	FWalker Walker = GatehouseWalker();

	FGhostState& Grey = World.Ghosts[0];
	Grey.X = -5.0; Grey.Y = 0.0; Grey.Z = 20.0; Grey.Floor = EFloor::F1;
	Grey.Mode = EGhostMode::Patrol;
	UpdateGhosts(World, Day, Walker, FixedDt);
	TestEqual(TEXT("new wall-lamp light forces flee"), static_cast<int32>(Grey.Mode), static_cast<int32>(EGhostMode::Flee));
	// The source keeps the lamp burning until the grey reaches dark ground.
	for (int32 Step = 0; Step < 60 * 4; ++Step)
	{
		Day.NightT += FixedDt;
		UpdateGhosts(World, Day, Walker, FixedDt);
	}
	TestTrue(TEXT("flee leaves the light radius"), std::hypot(Grey.X + 4.0, Grey.Z - 21.0) >= GetWallLampZone().Radius - 0.05);

	Day.LampBurn = 0.0;
	FGhostWorld NoiseWorld;
	ResetGhosts(NoiseWorld);
	FGhostState& NoiseGrey = NoiseWorld.Ghosts[0];
	NoiseGrey.X = 7.0; NoiseGrey.Y = 0.0; NoiseGrey.Z = 11.0; NoiseGrey.Floor = EFloor::F1;
	NoiseGrey.Yaw = 0.0;
	NoiseGrey.Mode = EGhostMode::Patrol;
	Day.PendingNoises.Add(FNightNoise{ENightNoiseKind::Sprint, 8.0, 0.0, 3.0, EFloor::F1, GhostNoiseSprintRadius});
	UpdateGhosts(NoiseWorld, Day, Walker, FixedDt);
	TestEqual(TEXT("UpdateGhosts consumes Day noise input"), Day.PendingNoises.Num(), 0);
	TestEqual(TEXT("sprint noise triggers investigation"), static_cast<int32>(NoiseGrey.Mode), static_cast<int32>(EGhostMode::Investigate));

	FGhostWorld WindWorld;
	ResetGhosts(WindWorld);
	FDayState WindDay = NightDay();
	WindDay.Doors.Gatehouse = true;
	WindDay.Doors.ChapelFront = true;
	FGhostState& WindGrey = WindWorld.Ghosts[0];
	WindGrey.X = WindStandX; WindGrey.Y = 0.0; WindGrey.Z = 23.0; WindGrey.Floor = EFloor::F1;
	WindGrey.Mode = EGhostMode::Patrol;
	TestTrue(TEXT("wind chain source is audible from north walk"), WindChainCanHear(
		WindDay.Doors, WindGrey.X, WindGrey.Y, WindGrey.Z, WindGrey.Floor, WindChainHearRange));
	TestFalse(TEXT("calm patrol is not engaged"), WindChainEngaged(WindWorld));
	InvestigateWindChain(WindWorld, WindDay);
	TestEqual(TEXT("wind chain redirects grey"), static_cast<int32>(WindGrey.Mode), static_cast<int32>(EGhostMode::Investigate));
	TestTrue(TEXT("wind chain path ends at authored stand"), WindGrey.Path.Num() > 0
		&& GhostNear(WindGrey.Path[WindGrey.Path.Num() - 1].X, WindStandX)
		&& GhostNear(WindGrey.Path[WindGrey.Path.Num() - 1].Z, WindStandZ));
	return !HasAnyErrors();
}

#endif
