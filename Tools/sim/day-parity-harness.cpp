// Standalone day-state parity harness. This is not UE/UBT: it prints the same
// TSV shape as Tools/sim/day-oracle.mjs so the two implementations can be diffed.
#include "AshDay.h"

#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <string>
#include <vector>

namespace
{
using namespace Ashen;

struct FStand
{
	double X;
	double Y;
	double Z;
};

struct FPoint
{
	EInteractId Id;
	const char* Name;
	double X;
	double Y;
	double Z;
	EFloor Floor;
};

constexpr FPoint Points[] = {
	{EInteractId::Lantern, "lantern", 1.8, 0.95, -6.3, EFloor::F1},
	{EInteractId::Board, "board", 2.95, 1.5, -1.6, EFloor::F1},
	{EInteractId::Refuel, "refuel", 2.2, 1.0, -4.5, EFloor::F1},
	{EInteractId::Hearth, "hearth", -2.2, 0.9, -4.4, EFloor::F1},
	{EInteractId::Pot, "pot", -2.45, 0.85, -2.55, EFloor::F1},
	{EInteractId::Woodpile, "woodpile", -2.2, 0.6, -6.45, EFloor::F1},
	{EInteractId::GhDoor, "ghDoor", -0.35, 1.2, 0.25, EFloor::F1},
	{EInteractId::Bolt, "bolt", 0.5, 1.25, -0.1, EFloor::F1},
	{EInteractId::Bell, "bell", 1.36, 1.6, 1.04, EFloor::F1},
	{EInteractId::Shelf, "shelf", -9.25, 1.1, 5.15, EFloor::F1},
	{EInteractId::Lamp, "lamp", -5.0, 1.9, 28.65, EFloor::F1},
	{EInteractId::Gate, "gate", 24.0, 5.2, 21.2, EFloor::F2},
	{EInteractId::Crate, "crate", 12.1, 1.35, 20.6, EFloor::F1},
	{EInteractId::ChapelFront, "chapelFront", 13.25, 1.65, 16.5, EFloor::F1},
	{EInteractId::Flask, "flask", 14.8, -2.0, 13.0, EFloor::B1},
	{EInteractId::Chest, "chest", 28.4, 1.7, 16.5, EFloor::F1},
	{EInteractId::Cellar, "cellar", 5.9, -1.8, 6.85, EFloor::B1},
	{EInteractId::Cot, "cot", 0.6, 0.5, -7.3, EFloor::F1},
	{EInteractId::BrazierChapel, "brazierChapel", 27.0, 1.45, 18.5, EFloor::F1},
	{EInteractId::BrazierSide, "brazierSide", -9.2, 5.0, 14.0, EFloor::F2},
};

constexpr FStand Stands[] = {
	{0.9, 0.0, -5.6},       // lantern
	{1.9, 0.0, -1.6},       // board
	{1.4, 0.0, -4.5},       // refuel
	{-1.3, 0.0, -4.4},      // hearth
	{-1.5, 0.0, -2.0},      // pot
	{-1.3, 0.0, -6.3},      // woodpile
	{-0.2, 0.0, -1.0},      // ghDoor
	{0.4, 0.0, -1.1},       // bolt
	{1.4, 0.0, 1.5},        // bell
	{-8.2, 0.0, 6.2},       // shelf
	{-5.0, 0.0, 27.4},      // lamp
	{23.2, 4.0, 21.15},     // gate
	{12.1, 0.45, 19.4},     // crate
	{12.6, 0.45, 16.5},     // chapelFront
	{15.8, -3.0, 13.0},     // flask
	{27.6, 0.45, 16.5},     // chest
	{5.9, -3.0, 8.0},       // cellar
	{0.6, 0.0, -6.5},       // cot
	{26.2, 0.45, 18.5},     // brazierChapel
	{-9.2, 4.0, 15.2},      // brazierSide
};

const FPoint& FindPoint(const EInteractId Id)
{
	for (const FPoint& Point : Points)
	{
		if (Point.Id == Id)
		{
			return Point;
		}
	}
	return Points[0];
}

const FStand& FindStand(const EInteractId Id)
{
	for (int32 Index = 0; Index < static_cast<int32>(sizeof(Points) / sizeof(Points[0])); ++Index)
	{
		if (Points[Index].Id == Id)
		{
			return Stands[Index];
		}
	}
	return Stands[0];
}

std::string Number(const double Value)
{
	char Buffer[64];
	std::snprintf(Buffer, sizeof(Buffer), "%.6f", Value);
	return Buffer;
}

std::string Integer(const int32 Value)
{
	char Buffer[64];
	std::snprintf(Buffer, sizeof(Buffer), "%d", Value);
	return Buffer;
}

std::string Boolean(const bool Value)
{
	return Value ? "true" : "false";
}

std::string Text(const FString& Value)
{
	return *Value;
}

std::string PhaseName(const EDayPhase Phase)
{
	switch (Phase)
	{
	case EDayPhase::Tutorial:
		return "tutorial";
	case EDayPhase::Day:
		return "day";
	case EDayPhase::Dusk:
		return "dusk";
	case EDayPhase::Night:
		return "night";
	case EDayPhase::Dawn:
		return "dawn";
	case EDayPhase::Ended:
		return "ended";
	case EDayPhase::Failed:
		return "failed";
	}
	return "unknown";
}

std::string FloorName(const EFloor Floor)
{
	switch (Floor)
	{
	case EFloor::B1:
		return "B1";
	case EFloor::F1:
		return "1F";
	case EFloor::F2:
		return "2F";
	}
	return "unknown";
}

std::string IdName(const EInteractId Id)
{
	for (const FPoint& Point : Points)
	{
		if (Point.Id == Id)
		{
			return Point.Name;
		}
	}
	return "none";
}

double YawTo(const FPoint& Point, const FStand& Stand)
{
	return std::atan2(Point.X - Stand.X, Point.Z - Stand.Z);
}

FDayTarget PickAt(const FDayState& State, const FPoint& Point, const FStand& Stand)
{
	return PickDayTarget(State, Stand.X, Stand.Y, Stand.Z, Point.Floor, YawTo(Point, Stand));
}

FDayTarget UseAt(FDayState& State, const EInteractId Id)
{
	const FPoint& Point = FindPoint(Id);
	const FStand& Stand = FindStand(Id);
	const FDayTarget Target = PickAt(State, Point, Stand);
	BeginDayStep(State, DayFixedDt);
	Interact(State, Stand.X, Stand.Y, Stand.Z, Point.Floor, YawTo(Point, Stand));
	SetLanternRaised(State, false);
	EndDayStep(State, DayFixedDt);
	return Target;
}

void TickSeconds(FDayState& State, const double Seconds, const bool bRaise = false)
{
	const int32 Steps = static_cast<int32>(std::llround(Seconds / DayFixedDt));
	for (int32 Index = 0; Index < Steps; ++Index)
	{
		BeginDayStep(State, DayFixedDt);
		SetLanternRaised(State, bRaise);
		EndDayStep(State, DayFixedDt);
	}
}

void ToggleStep(FDayState& State)
{
	BeginDayStep(State, DayFixedDt);
	ToggleLantern(State);
	SetLanternRaised(State, false);
	EndDayStep(State, DayFixedDt);
}

FDayState DayState()
{
	FDayState State = NewDayState();
	State.Phase = EDayPhase::Day;
	return State;
}

void Emit(const std::string& Key, const std::initializer_list<std::string>& Values)
{
	std::printf("%s", Key.c_str());
	for (const std::string& Value : Values)
	{
		std::printf("\t%s", Value.c_str());
	}
	std::printf("\n");
}

void EmitTarget(const FPoint& Point)
{
	FDayState State = NewDayState();
	const FStand& Stand = FindStand(Point.Id);
	const FDayTarget Target = PickAt(State, Point, Stand);
	Emit(std::string("target.") + Point.Name, {
		Point.Name,
		Number(Point.X), Number(Point.Y), Number(Point.Z), FloorName(Point.Floor),
		IdName(Target.Id), Boolean(Target.bEnabled), Text(Target.Label), Text(Target.Reason),
	});
}
} // namespace

int main()
{
	Emit("constants", {
		Number(DayFixedDt), Number(DayLength), Number(DuskWarnAt), Number(DuskLength),
		Number(LanternStartOil), Number(LanternOilPerUnit), Number(LanternMaxOil),
		Number(LanternRaiseMultiplier), Number(LanternRaiseStartCost),
		Number(WallLampBurnTime), Number(BrazierBurnTime),
	});

	for (const FPoint& Point : Points)
	{
		EmitTarget(Point);
	}

	{
		FDayState State = NewDayState();
		TickSeconds(State, 30.0);
		Emit("tutorial.clock", {PhaseName(State.Phase), Number(State.Total), Number(State.Clock), Number(0.0)});
		UseAt(State, EInteractId::Lantern);
		Emit("tutorial.lantern", {PhaseName(State.Phase), Boolean(State.HasLantern), Boolean(State.LanternOn), Number(State.LanternOil)});
		TickSeconds(State, 1.0);
		Emit("tutorial.after_one_second", {PhaseName(State.Phase), Number(State.Total), Number(State.LanternOil)});
		UseAt(State, EInteractId::Board);
		Emit("tutorial.board_open", {PhaseName(State.Phase), Boolean(State.BoardRead), Boolean(State.BoardOpen), Number(State.LanternOil)});
		CloseBoard(State);
		TickSeconds(State, DayFixedDt);
		Emit("tutorial.day_start", {PhaseName(State.Phase), Number(State.Total), Number(State.Clock), Number(State.LanternOil)});
	}

	{
		FDayState State = DayState();
		UseAt(State, EInteractId::Shelf);
		UseAt(State, EInteractId::Crate);
		UseAt(State, EInteractId::Flask);
		Emit("supplies", {
			Number(State.Inv.Wood), Number(State.Inv.Iron), Number(State.Inv.Oil),
			Boolean(State.Taken.Shelf), Boolean(State.Taken.Crate), Boolean(State.Taken.Flask),
		});
		UseAt(State, EInteractId::Shelf);
		UseAt(State, EInteractId::Crate);
		Emit("supplies.twice", {Number(State.Inv.Wood), Number(State.Inv.Iron), Number(State.Inv.Oil)});
	}

	{
		FDayState State = DayState();
		UseAt(State, EInteractId::Pot);
		State.Health = 50.0;
		State.Cold = 200.0;
		BeginDayStep(State, DayFixedDt);
		EatMeal(State);
		SetLanternRaised(State, false);
		EndDayStep(State, DayFixedDt);
		Emit("food.once", {Number(State.Inv.Meal), Number(State.Health), Number(State.Cold)});
		BeginDayStep(State, DayFixedDt);
		EatMeal(State);
		SetLanternRaised(State, false);
		EndDayStep(State, DayFixedDt);
		Emit("food.twice", {Number(State.Inv.Meal), Number(State.Health), Number(State.Cold)});
	}

	{
		FDayState State = DayState();
		State.Inv.Wood = 4;
		State.Inv.Iron = 4;
		UseAt(State, EInteractId::Lamp);
		Emit("repair.open", {
			Boolean(State.Repairs.Lamp), Number(State.Inv.Wood), Number(State.Inv.Iron),
			State.OpenRepair == ERepairId::Lamp ? "lamp" : "none",
		});
		ConfirmRepair(State, ERepairId::Lamp);
		Emit("repair.lamp", {Boolean(State.Repairs.Lamp), Number(State.Inv.Wood), Number(State.Inv.Iron)});
		ConfirmRepair(State, ERepairId::Lamp);
		Emit("repair.lamp.repeat", {Boolean(State.Repairs.Lamp), Number(State.Inv.Wood), Number(State.Inv.Iron)});
		ConfirmRepair(State, ERepairId::Gate);
		Emit("repair.gate", {Boolean(State.Repairs.Gate), Number(State.Inv.Wood), Number(State.Inv.Iron)});
		const bool bBolt = ConfirmRepair(State, ERepairId::Bolt);
		Emit("repair.bolt_fail", {
			Boolean(bBolt), Boolean(State.Repairs.Bolt), Number(State.Inv.Wood), Number(State.Inv.Iron), "",
		});
	}

	{
		FDayState State = DayState();
		State.HasLantern = true;
		State.LanternOn = true;
		State.LanternOil = 60.0;
		TickSeconds(State, 10.0);
		Emit("lantern.lit10", {Number(State.LanternOil), Boolean(State.LanternOn), Boolean(State.LanternRaised)});
		TickSeconds(State, 10.0, true);
		Emit("lantern.raise10", {Number(State.LanternOil), Boolean(State.LanternOn), Boolean(State.LanternRaised)});
		ToggleStep(State);
		const double OffOil = State.LanternOil;
		TickSeconds(State, 10.0);
		Emit("lantern.off10", {Number(State.LanternOil), Boolean(State.LanternOn), Boolean(State.LanternRaised), Number(OffOil)});
		ToggleStep(State);
		TickSeconds(State, 10.0, true);
		Emit("lantern.empty", {Number(State.LanternOil), Boolean(State.LanternOn), Boolean(State.LanternRaised)});
	}

	{
		FDayState State = DayState();
		State.HasLantern = true;
		State.LanternOn = false;
		State.LanternOil = 0.0;
		State.Inv.Oil = 5;
		UseAt(State, EInteractId::Refuel);
		UseAt(State, EInteractId::Refuel);
		UseAt(State, EInteractId::Refuel);
		Emit("refuel.three", {Number(State.LanternOil), Number(State.Inv.Oil)});
		UseAt(State, EInteractId::Refuel);
		Emit("refuel.full", {Number(State.LanternOil), Number(State.Inv.Oil), ""});
		State.LanternOil = 201.0;
		UseAt(State, EInteractId::Refuel);
		Emit("refuel.overflow", {Number(State.LanternOil), Number(State.Inv.Oil)});
		State.LanternOil = 200.0;
		UseAt(State, EInteractId::Refuel);
		Emit("refuel.exact", {Number(State.LanternOil), Number(State.Inv.Oil)});
	}

	{
		FDayState State = DayState();
		State.Repairs.Lamp = true;
		State.Inv.Oil = 2;
		UseAt(State, EInteractId::Lamp);
		UseAt(State, EInteractId::BrazierChapel);
		Emit("fixed.lit", {Number(State.LampBurn), Number(State.Braziers.Chapel), Number(State.Inv.Oil)});
		TickSeconds(State, 10.0);
		Emit("fixed.ten", {Number(State.LampBurn), Number(State.Braziers.Chapel)});
	}

	{
		FDayState State = DayState();
		State.Clock = 299.0;
		State.HasLantern = true;
		State.LanternOn = true;
		State.LanternOil = 100.0;
		State.LampBurn = 50.0;
		BeginDayStep(State, 1.0);
		SetLanternRaised(State, false);
		EndDayStep(State, 1.0);
		Emit("dusk.warning", {PhaseName(State.Phase), Number(State.Clock), Number(State.Total), Boolean(State.DuskWarned)});
		State.Inv.Wood = 2;
		State.Inv.Iron = 2;
		BeginDayStep(State, 60.0);
		ConfirmRepair(State, ERepairId::Bolt);
		SetLanternRaised(State, false);
		EndDayStep(State, 60.0);
		Emit("dusk.boundary", {
			PhaseName(State.Phase), Number(State.Clock), Number(State.Total), Number(State.LanternOil),
			Number(State.LampBurn), Boolean(State.Repairs.Bolt), Number(State.DuskSnapshotPending ? 1.0 : 0.0),
		});
	}

	{
		FDayState State = DayState();
		const FPoint& Door = FindPoint(EInteractId::GhDoor);
		UseAt(State, EInteractId::GhDoor);
		Emit("door.open", {Boolean(State.Doors.Gatehouse)});
		const FStand Body{0.0, 0.0, 0.25};
		BeginDayStep(State, DayFixedDt);
		Interact(State, Body.X, Body.Y, Body.Z, EFloor::F1, YawTo(Door, Body));
		SetLanternRaised(State, false);
		EndDayStep(State, DayFixedDt);
		Emit("door.body_block", {Boolean(State.Doors.Gatehouse), Text(State.LastToast)});
		UseAt(State, EInteractId::GhDoor);
		Emit("door.close", {Boolean(State.Doors.Gatehouse)});
	}

	{
		FDayState State = DayState();
		const FPoint& Bell = FindPoint(EInteractId::Bell);
		const FStand Stand{2.2, 0.0, -0.55};
		const FDayTarget Target = PickAt(State, Bell, Stand);
		Emit("los.bell", {IdName(Target.Id)});
	}

	return 0;
}
