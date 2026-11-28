#include "AshGhost.h"
#include "AshNight.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace Ashen
{
void SetGhostDoorBlocked(FDayState& State, const EDoorId Door, const bool bBlocked)
{
	if (Door == EDoorId::None)
	{
		return;
	}
	const uint8 Bit = static_cast<uint8>(1u << static_cast<uint8>(Door));
	if (bBlocked)
	{
		State.GhostDoorBlockMask |= Bit;
	}
	else
	{
		State.GhostDoorBlockMask &= static_cast<uint8>(~Bit);
	}
}

bool WindChainCanHear(const FDoors& Doors, const double X, const double Y, const double Z, const EFloor Floor, const double Range)
{
	if (Floor != EFloor::F1)
	{
		return false;
	}
	const double SourceX = (1.82 + 2.92) / 2.0;
	const double SourceY = 1.45;
	const double SourceZ = 27.32 - 0.18;
	return std::hypot(SourceX - X, SourceZ - Z) <= Range
		&& HasLineOfSight(SourceX, SourceY, SourceZ, X, Y + 1.5, Z, Doors);
}
}

namespace
{
int Failures = 0;

void Check(const char* Label, const bool Value)
{
	if (!Value)
	{
		std::fprintf(stderr, "FAIL: %s\n", Label);
		++Failures;
	}
}

bool Near(const double A, const double B, const double Tolerance = 1e-8)
{
	return std::abs(A - B) <= Tolerance * (1.0 + std::abs(A) + std::abs(B));
}

Ashen::FDoors AllOpen()
{
	Ashen::FDoors Doors;
	Doors.Gatehouse = true;
	Doors.Gate = true;
	Doors.ChapelFront = true;
	return Doors;
}

Ashen::FGhostNavContext EmptyContext(const Ashen::FDoors& Doors)
{
	Ashen::FGhostNavContext Context;
	Context.Doors = Doors;
	return Context;
}

int CountThreats(const Ashen::FGhostWorld& World)
{
	int Count = 0;
	for (const Ashen::FGhostState& Ghost : World.Ghosts)
	{
		Count += Ashen::GhostThreatens(Ghost) ? 1 : 0;
	}
	return Count;
}

void Advance(Ashen::FGhostWorld& World, Ashen::FDayState& Day, const Ashen::FWalker& Walker, const int Steps, const double Dt = Ashen::FixedDt)
{
	for (int Step = 0; Step < Steps; ++Step)
	{
		Day.NightT += Dt;
		Ashen::UpdateGhosts(World, Day, Walker, Dt);
	}
}

void TestNav()
{
	using namespace Ashen;
	const TArray<FGhostNavNode>& Nodes = GetGhostNavNodes();
	const TArray<FGhostNavEdge>& Edges = GetGhostNavEdges();
	Check("95 nav nodes", Nodes.Num() == 95);
	Check("108 nav edges", Edges.Num() == 108);
	const int32 Start = FindGhostNavNode("gh_mid");
	Check("start node exists", Start == 0);

	FGhostNavContext Open = EmptyContext(AllOpen());
	TArray<int32> Reachable;
	GhostReachableFrom(Start, Open, Reachable);
	Check("all nodes reachable when open", Reachable.Num() == Nodes.Num());

	FGhostNavPoint From = FGhostNavPoint::At(0.0, 0.0, -5.5, EFloor::F1);
	FGhostNavPoint ToB1 = FGhostNavPoint::At(15.5, -3.0, 13.0, EFloor::B1);
	TArray<FGhostNavPoint> Path;
	Check("path to B1 exists", FindGhostPath(From, ToB1, Open, true, Path));
	Check("path to B1 ends at B1", Path.Num() > 0 && Path[Path.Num() - 1].Floor == EFloor::B1);

	FGhostNavPoint To2F = FGhostNavPoint::At(22.5, 4.0, 21.15, EFloor::F2);
	Check("path to 2F exists", FindGhostPath(From, To2F, Open, true, Path));
	Check("path to 2F ends at 2F", Path.Num() > 0 && Path[Path.Num() - 1].Floor == EFloor::F2);

	FGhostNavPoint StairFrom = FGhostNavPoint::At(4.365, 0.0, 9.90, EFloor::F1);
	FGhostNavPoint StairTo = FGhostNavPoint::At(10.15, -3.0, 9.9, EFloor::B1);
	Check("stair refresh path exists", FindGhostPath(StairFrom, StairTo, Open, true, Path));
	Check("stair refresh skips backward entrance", Path.Num() > 0 && Near(Path[0].X, 10.2) && Path[0].Floor == EFloor::B1);

	FGhostNavContext GateShut = EmptyContext(AllOpen());
	GateShut.Doors.Gate = false;
	FGhostNavContext GateOpen = EmptyContext(AllOpen());
	TArray<int32> ShutPath;
	TArray<int32> OpenPath;
	Check("gate-shut detour exists", FindGhostNavNodePath(FindGhostNavNode("n_s4bot"), FindGhostNavNode("g_gal2"), GateShut, ShutPath));
	Check("gate-open route exists", FindGhostNavNodePath(FindGhostNavNode("n_s4bot"), FindGhostNavNode("g_gal2"), GateOpen, OpenPath));
	Check("shut gate forces detour", ShutPath.Num() > OpenPath.Num());

	FGhostNavContext Lamp = EmptyContext(AllOpen());
	Lamp.Lit.Add(GetWallLampZone());
	GhostReachableFrom(Start, Lamp, Reachable);
	Check("lamp removes north courtyard nodes", !Reachable.Contains(FindGhostNavNode("c_nw")) && !Reachable.Contains(FindGhostNavNode("c_n")));
	Check("lamp leaves south courtyard connected", Reachable.Contains(FindGhostNavNode("c_s")));
}

void TestResetAndPatrol()
{
	using namespace Ashen;
	FGhostWorld World;
	ResetGhosts(World);
	Check("reset spawns two ghosts", World.Ghosts.Num() == 2);
	Check("grey spawn x", Near(World.Ghosts[0].X, -6.0));
	Check("grey spawn z", Near(World.Ghosts[0].Z, 26.2));
	Check("wraith spawn floor", World.Ghosts[1].Floor == EFloor::B1);
	Check("attack permit clear", !World.Attack.bHasHolder && !World.Attack.bHasLast);

	FDayState Day;
	Day.Phase = EDayPhase::Night;
	Day.LanternOn = false;
	Day.HasLantern = true;
	Day.LanternOil = 400.0;
	FWalker Walker;
	Walker.X = 0.0;
	Walker.Y = 0.0;
	Walker.Z = -4.0;
	Walker.Floor = EFloor::F1;

	const double StartX0 = World.Ghosts[0].X;
	const double StartZ0 = World.Ghosts[0].Z;
	const double StartX1 = World.Ghosts[1].X;
	const double StartZ1 = World.Ghosts[1].Z;
	Advance(World, Day, Walker, 60 * 20);
	Check("grey patrol moved", std::hypot(World.Ghosts[0].X - StartX0, World.Ghosts[0].Z - StartZ0) > 1.0);
	Check("wraith patrol moved", std::hypot(World.Ghosts[1].X - StartX1, World.Ghosts[1].Z - StartZ1) > 1.0);
	Check("grey remains patrolling after 20s", World.Ghosts[0].Mode == EGhostMode::Patrol);
	Check("wraith remains patrolling after 20s", World.Ghosts[1].Mode == EGhostMode::Patrol);
	Check("grey 20s parity X", Near(World.Ghosts[0].X, 10.145213075681019));
	Check("grey 20s parity Z", Near(World.Ghosts[0].Z, 16.644372457938143));
	Check("grey 20s parity yaw", Near(World.Ghosts[0].Yaw, 1.6484774559854722));
	Check("grey 20s patrol index", World.Ghosts[0].PatrolIdx == 3);
	Check("wraith 20s parity X", Near(World.Ghosts[1].X, 18.106682880566513));
	Check("wraith 20s parity Z", Near(World.Ghosts[1].Z, 15.124592676591087));
	Check("wraith 20s parity yaw", Near(World.Ghosts[1].Yaw, 1.1377057419915093));
	Check("wraith 20s patrol index", World.Ghosts[1].PatrolIdx == 6);
}

void TestSharedAttackPermit()
{
	using namespace Ashen;
	FGhostWorld World;
	ResetGhosts(World);
	FDayState Day;
	Day.Phase = EDayPhase::Night;
	Day.LanternOn = true;
	Day.HasLantern = true;
	Day.LanternOil = 400.0;
	FWalker Walker;
	Walker.X = 0.0;
	Walker.Y = 0.0;
	Walker.Z = 20.0;
	Walker.Floor = EFloor::F1;

	FGhostState& Grey = World.Ghosts[0];
	FGhostState& Wraith = World.Ghosts[1];
	Grey.X = -2.4; Grey.Y = 0; Grey.Z = 20; Grey.Floor = EFloor::F1;
	Grey.Mode = EGhostMode::Chase; Grey.bCanSee = true; Grey.bHasLastKnown = true; Grey.LastKnownX = 0; Grey.LastKnownZ = 20;
	Wraith.X = 2.4; Wraith.Y = 0; Wraith.Z = 20; Wraith.Floor = EFloor::F1;
	Wraith.Mode = EGhostMode::Chase; Wraith.bCanSee = true; Wraith.bHasLastKnown = true; Wraith.LastKnownX = 0; Wraith.LastKnownZ = 20;

	int MaxConcurrent = 0;
	int Starts = 0;
	bool bGreyStarted = false;
	bool bWraithStarted = false;
	EGhostMode PrevGrey = Grey.Mode;
	EGhostMode PrevWraith = Wraith.Mode;
	for (int Step = 0; Step < 60 * 12; ++Step)
	{
		Day.NightT += FixedDt;
		UpdateGhosts(World, Day, Walker, FixedDt);
		MaxConcurrent = std::max(MaxConcurrent, CountThreats(World) >= 1 ? static_cast<int>(Grey.Mode == EGhostMode::Windup) + static_cast<int>(Wraith.Mode == EGhostMode::Windup) : 0);
		if (PrevGrey != EGhostMode::Windup && Grey.Mode == EGhostMode::Windup) { ++Starts; bGreyStarted = true; }
		if (PrevWraith != EGhostMode::Windup && Wraith.Mode == EGhostMode::Windup) { ++Starts; bWraithStarted = true; }
		PrevGrey = Grey.Mode;
		PrevWraith = Wraith.Mode;
	}
	Check("never concurrent windup", MaxConcurrent <= 1);
	Check("attack-start parity", Starts == 4);
	Check("both ghosts attack", bGreyStarted && bWraithStarted);
	Check("damage parity", Near(Day.Health, 10.0));
	Check("hurt flash parity", Near(Day.HurtFlash, 0.6));
	Check("grey attack parity X", Near(Grey.X, -1.6799999999999993));
	Check("wraith attack parity X", Near(Wraith.X, 1.6716666666666684));
	Check("grey waits under shared permit", Grey.bWaiting);
	Check("wraith recovers after strike", Wraith.Mode == EGhostMode::Recover);
}

void TestLightFleeAndNoise()
{
	using namespace Ashen;
	FGhostWorld World;
	ResetGhosts(World);
	FDayState Day;
	Day.Phase = EDayPhase::Night;
	Day.LanternOn = false;
	Day.HasLantern = true;
	Day.LanternOil = 400.0;
	Day.LampBurn = 60.0;
	FWalker Walker;
	Walker.X = 0.0; Walker.Y = 0.0; Walker.Z = -4.0; Walker.Floor = EFloor::F1;

	FGhostState& Grey = World.Ghosts[0];
	Grey.X = -5.0; Grey.Y = 0.0; Grey.Z = 20.0; Grey.Floor = EFloor::F1;
	Grey.Mode = EGhostMode::Patrol;
	UpdateGhosts(World, Day, Walker, FixedDt);
	Check("ghost in new light flees", Grey.Mode == EGhostMode::Flee);
	Advance(World, Day, Walker, 60 * 6);
	Check("ghost leaves wall-lamp radius", std::hypot(Grey.X + 4.0, Grey.Z - 21.0) >= GetWallLampZone().Radius - 0.05);

	FGhostWorld NoiseWorld;
	ResetGhosts(NoiseWorld);
	FGhostState& NoiseGrey = NoiseWorld.Ghosts[0];
	NoiseGrey.X = 7.0; NoiseGrey.Y = 0.0; NoiseGrey.Z = 11.0; NoiseGrey.Floor = EFloor::F1; NoiseGrey.Yaw = 0.0;
	NoiseGrey.Mode = EGhostMode::Patrol;
	Day.LampBurn = 0.0;
	Day.PendingNoises.Add(FNightNoise{ENightNoiseKind::Sprint, 8.0, 0.0, 3.0, EFloor::F1, GhostNoiseSprintRadius});
	UpdateGhosts(NoiseWorld, Day, Walker, FixedDt);
	Check("sprint noise is consumed by UpdateGhosts", Day.PendingNoises.Num() == 0);
	Check("sprint noise starts investigation", NoiseGrey.Mode == EGhostMode::Investigate);
}

void TestDoorBang()
{
	using namespace Ashen;
	FGhostWorld World;
	ResetGhosts(World);
	FDayState Day;
	Day.Phase = EDayPhase::Night;
	Day.LanternOn = false;
	Day.HasLantern = false;
	Day.Repairs.Bolt = true;
	Day.Bolted = true;
	FWalker Walker;
	Walker.X = 0.0; Walker.Y = 0.0; Walker.Z = -3.0; Walker.Floor = EFloor::F1;

	FGhostState& Grey = World.Ghosts[0];
	Grey.X = 0.0; Grey.Y = 0.0; Grey.Z = 6.0; Grey.Floor = EFloor::F1;
	Grey.Mode = EGhostMode::Chase; Grey.bCanSee = false;
	Grey.bHasLastKnown = true; Grey.LastKnownX = 0.0; Grey.LastKnownZ = 0.9;
	bool bBanged = false;
	for (int Step = 0; Step < 60 * 20; ++Step)
	{
		Day.NightT += FixedDt;
		UpdateGhosts(World, Day, Walker, FixedDt);
		bBanged = bBanged || Grey.Mode == EGhostMode::Bang;
	}
	Check("bolted gatehouse door is banged", bBanged);
	Check("bolted gatehouse door stays closed", !Day.Doors.Gatehouse);
	Check("grey returns to patrol after failed bang", Grey.Mode == EGhostMode::Patrol);
}

void TestWindChain()
{
	using namespace Ashen;
	FGhostWorld World;
	ResetGhosts(World);
	FDayState Day;
	Day.Phase = EDayPhase::Night;
	Day.Doors.Gatehouse = true;
	Day.Doors.ChapelFront = true;
	FGhostState& Grey = World.Ghosts[0];
	Grey.X = 2.37; Grey.Y = 0.0; Grey.Z = 23.0; Grey.Floor = EFloor::F1; Grey.Mode = EGhostMode::Patrol;

	Check("wind chain can hear grey", WindChainCanHear(Day.Doors, Grey.X, Grey.Y, Grey.Z, Grey.Floor, WindChainHearRange));
	Check("wind chain initially not engaged", !WindChainEngaged(World));
	FWalker Walker;
	Walker.X = 0.0; Walker.Y = 0.0; Walker.Z = -4.0; Walker.Floor = EFloor::F1;
	Check("wind chain under threat before investigate", !WindChainUnderThreat(World, Day, Walker));
	InvestigateWindChain(World, Day);
	Check("wind chain investigate starts", Grey.Mode == EGhostMode::Investigate);
	Check("wind chain path reaches stand", Grey.Path.Num() > 0 && Near(Grey.Path[Grey.Path.Num() - 1].X, WindStandX) && Near(Grey.Path[Grey.Path.Num() - 1].Z, WindStandZ));

	Grey.Mode = EGhostMode::Windup;
	World.Attack.bHasHolder = true;
	World.Attack.Holder = EGhostKind::Grey;
	Check("wind chain engaged by permit", WindChainEngaged(World));
	Check("wind chain engaged blocks event", WindChainUnderThreat(World, Day, Walker));
}

} // namespace

int main()
{
	TestNav();
	TestResetAndPatrol();
	TestSharedAttackPermit();
	TestLightFleeAndNoise();
	TestDoorBang();
	TestWindChain();
	if (Failures != 0)
	{
		std::fprintf(stderr, "%d ghost/nav checks failed\n", Failures);
		return 1;
	}
	std::puts("ghost/nav standalone checks passed");
	return 0;
}
