#include "AshCollision.h"

#include <cmath>
#include <iomanip>
#include <iostream>
#include <locale>
#include <sstream>
#include <string>
#include <vector>

namespace Parity
{
struct Vec3
{
	double X;
	double Y;
	double Z;
};

struct DoorState
{
	bool Gatehouse;
	bool Gate;
	bool ChapelFront;
};

struct FilterCase
{
	double Y;
	DoorState Doors;
};

struct PointCase
{
	double X;
	double Z;
	double Radius;
	double Y;
	DoorState Doors;
};

struct OpeningCase
{
	double X;
	double Z;
	double NX;
	double NZ;
	double Radius;
	double Y;
	int Only;
	double Reach;
	double Ahead;
	DoorState Doors;
};

struct BoxPointCase
{
	double X;
	double Z;
	double Radius;
	Ashen::FCollisionBox Box;
};

struct BodyPointCase
{
	double X;
	double Y;
	double Z;
	double Radius;
	Ashen::FCollisionBox Box;
};

struct Segment2Case
{
	double AX;
	double AZ;
	double BX;
	double BZ;
	Ashen::FCollisionBox Box;
};

struct Segment3Case
{
	double AX;
	double AY;
	double AZ;
	double BX;
	double BY;
	double BZ;
	Ashen::FCollisionBox Box;
};

struct LosCase
{
	Vec3 A;
	Vec3 B;
	DoorState Doors;
	int IgnoreDoor;
};

struct CameraCase
{
	double AX;
	double AZ;
	double AY;
	double BX;
	double BZ;
	double BY;
	DoorState Doors;
};

struct MoveCase
{
	double X;
	double Z;
	double DX;
	double DZ;
	double Radius;
	double Y;
	DoorState Doors;
};

struct PlayerCase
{
	double X;
	double Z;
	double Y;
	double DX;
	double DZ;
	double Radius;
	DoorState Doors;
};
} // namespace Parity

using Ashen::EBoxKind;

#include "collision-parity-cases.inc"

namespace
{

std::string Number(double Value)
{
	if (!std::isfinite(Value))
	{
		return "null";
	}
	std::ostringstream Stream;
	Stream.imbue(std::locale::classic());
	Stream << std::setprecision(17) << Value;
	return Stream.str();
}

std::string Quoted(const char* Value)
{
	if (Value == nullptr)
	{
		return "null";
	}
	std::ostringstream Stream;
	Stream << '"';
	for (const char* Cursor = Value; *Cursor != '\0'; ++Cursor)
	{
		if (*Cursor == '"' || *Cursor == '\\')
		{
			Stream << '\\' << *Cursor;
		}
		else
		{
			Stream << *Cursor;
		}
	}
	Stream << '"';
	return Stream.str();
}

void WriteBox(std::ostream& Out, const Ashen::FCollisionBox& Box)
{
	Out << "{\"x0\":" << Number(Box.X0)
		<< ",\"z0\":" << Number(Box.Z0)
		<< ",\"x1\":" << Number(Box.X1)
		<< ",\"z1\":" << Number(Box.Z1)
		<< ",\"y0\":" << Number(Box.Y0)
		<< ",\"h\":" << Number(Box.H)
		<< ",\"los\":" << (Box.bBlocksSight ? "true" : "false")
		<< ",\"kind\":\"" << (Box.Kind == Ashen::EBoxKind::Prop ? "prop" : Box.Kind == Ashen::EBoxKind::Slab ? "slab" : "wall") << '"'
		<< ",\"tag\":" << Quoted(Box.Tag) << '}';
}

void WriteBoxes(std::ostream& Out, const Ashen::FCollisionBoxes& Boxes)
{
	Out << '[';
	for (std::size_t Index = 0; Index < Boxes.size(); ++Index)
	{
		if (Index != 0)
		{
			Out << ',';
		}
		WriteBox(Out, Boxes[Index]);
	}
	Out << ']';
}

void WriteCylinder(std::ostream& Out, const Ashen::FCylinder& Cylinder)
{
	Out << "{\"x\":" << Number(Cylinder.X)
		<< ",\"z\":" << Number(Cylinder.Z)
		<< ",\"r\":" << Number(Cylinder.Radius)
		<< ",\"losR\":" << Number(Cylinder.SightRadius)
		<< ",\"y0\":" << Number(Cylinder.Y0)
		<< ",\"h\":" << Number(Cylinder.H) << '}';
}

Ashen::FDoors ToDoors(const Parity::DoorState& State)
{
	Ashen::FDoors Doors;
	Doors.Gatehouse = State.Gatehouse;
	Doors.Gate = State.Gate;
	Doors.ChapelFront = State.ChapelFront;
	return Doors;
}

Ashen::EDoorId ToDoorId(int Value)
{
	return Value < 0 ? Ashen::EDoorId::None : static_cast<Ashen::EDoorId>(Value);
}

void WriteResult(std::ostream& Out)
{
	const Ashen::FCollisionStats Stats = Ashen::GetCollisionStats();
	Out << "{\"stats\":{\"walls\":" << Stats.Walls
		<< ",\"props\":" << Stats.Props
		<< ",\"stairMass\":" << Stats.StairMass
		<< ",\"slabs\":" << Stats.Slabs
		<< ",\"b1FoundationBacking\":" << Stats.B1FoundationBacking
		<< ",\"well\":" << Stats.Well
		<< ",\"columns\":" << Stats.Columns
		<< ",\"doors\":" << Stats.Doors << '}';

	Out << ",\"filters\":[";
	for (std::size_t Index = 0; Index < ParityCases::FilterCasesCount; ++Index)
	{
		const Parity::FilterCase& Case = ParityCases::FilterCases[Index];
		const Ashen::FDoors Doors = ToDoors(Case.Doors);
		const Ashen::FCollisionBoxes Boxes = Ashen::SolidBoxes(Doors, Case.Y);
		const Ashen::FCylinders Cylinders = Ashen::CylindersAt(Case.Y);
		if (Index != 0)
		{
			Out << ',';
		}
		Out << "{\"boxes\":";
		WriteBoxes(Out, Boxes);
		Out << ",\"cyls\":[";
		for (std::size_t CylinderIndex = 0; CylinderIndex < Cylinders.size(); ++CylinderIndex)
		{
			if (CylinderIndex != 0)
			{
				Out << ',';
			}
			WriteCylinder(Out, Cylinders[CylinderIndex]);
		}
		Out << "]}";
	}
	Out << ']';

	Out << ",\"points\":[";
	for (std::size_t Index = 0; Index < ParityCases::PointCasesCount; ++Index)
	{
		const Parity::PointCase& Case = ParityCases::PointCases[Index];
		const Ashen::FDoors Doors = ToDoors(Case.Doors);
		const Ashen::FCollisionBoxes Boxes = Ashen::SolidBoxes(Doors, Case.Y);
		const Ashen::FCylinders Cylinders = Ashen::CylindersAt(Case.Y);
		if (Index != 0)
		{
			Out << ',';
		}
		Out << (Ashen::CircleBlocked(Case.X, Case.Z, Case.Radius, Boxes, Cylinders) ? "true" : "false");
	}
	Out << ']';

	Out << ",\"openings\":[";
	for (std::size_t Index = 0; Index < ParityCases::OpeningCasesCount; ++Index)
	{
		const Parity::OpeningCase& Case = ParityCases::OpeningCases[Index];
		const Ashen::FDoors Doors = ToDoors(Case.Doors);
		const Ashen::FCollisionBoxes Boxes = Ashen::SolidBoxes(Doors, Case.Y);
		const Ashen::FCylinders Cylinders = Ashen::CylindersAt(Case.Y);
		if (Index != 0)
		{
			Out << ',';
		}
		Out << Ashen::FindOpening(
			Case.X,
			Case.Z,
			Case.NX,
			Case.NZ,
			Case.Radius,
			Boxes,
			Case.Only,
			Case.Reach,
			Case.Ahead,
			Cylinders);
	}
	Out << ']';

	Out << ",\"boxPoints\":[";
	for (std::size_t Index = 0; Index < ParityCases::BoxPointCasesCount; ++Index)
	{
		const Parity::BoxPointCase& Case = ParityCases::BoxPointCases[Index];
		if (Index != 0)
		{
			Out << ',';
		}
		Out << (Ashen::CircleOverlapsBox(Case.X, Case.Z, Case.Radius, Case.Box) ? "true" : "false");
	}
	Out << ']';

	Out << ",\"bodyPoints\":[";
	for (std::size_t Index = 0; Index < ParityCases::BodyPointCasesCount; ++Index)
	{
		const Parity::BodyPointCase& Case = ParityCases::BodyPointCases[Index];
		if (Index != 0)
		{
			Out << ',';
		}
		Out << (Ashen::BodyOverlapsBox(Case.X, Case.Y, Case.Z, Case.Radius, Case.Box) ? "true" : "false");
	}
	Out << ']';

	Out << ",\"seg2d\":[";
	for (std::size_t Index = 0; Index < ParityCases::Segment2CasesCount; ++Index)
	{
		const Parity::Segment2Case& Case = ParityCases::Segment2Cases[Index];
		if (Index != 0)
		{
			Out << ',';
		}
		Out << Number(Ashen::SegBoxT(Case.AX, Case.AZ, Case.BX, Case.BZ, Case.Box));
	}
	Out << ']';

	Out << ",\"seg3d\":[";
	for (std::size_t Index = 0; Index < ParityCases::Segment3CasesCount; ++Index)
	{
		const Parity::Segment3Case& Case = ParityCases::Segment3Cases[Index];
		if (Index != 0)
		{
			Out << ',';
		}
		Out << Number(Ashen::SegBox3T(Case.AX, Case.AY, Case.AZ, Case.BX, Case.BY, Case.BZ, Case.Box));
	}
	Out << ']';

	Out << ",\"los\":[";
	for (std::size_t Index = 0; Index < ParityCases::LosCasesCount; ++Index)
	{
		const Parity::LosCase& Case = ParityCases::LosCases[Index];
		if (Index != 0)
		{
			Out << ',';
		}
		Out << (Ashen::HasLineOfSight(
			Case.A.X,
			Case.A.Y,
			Case.A.Z,
			Case.B.X,
			Case.B.Y,
			Case.B.Z,
			ToDoors(Case.Doors),
			ToDoorId(Case.IgnoreDoor)) ? "true" : "false");
	}
	Out << ']';

	Out << ",\"cameras\":[";
	for (std::size_t Index = 0; Index < ParityCases::CameraCasesCount; ++Index)
	{
		const Parity::CameraCase& Case = ParityCases::CameraCases[Index];
		if (Index != 0)
		{
			Out << ',';
		}
		Out << Number(Ashen::CameraClearT(
			Case.AX,
			Case.AZ,
			Case.AY,
			Case.BX,
			Case.BZ,
			Case.BY,
			ToDoors(Case.Doors)));
	}
	Out << ']';

	Out << ",\"moves\":[";
	for (std::size_t Index = 0; Index < ParityCases::MoveCasesCount; ++Index)
	{
		const Parity::MoveCase& Case = ParityCases::MoveCases[Index];
		double X = Case.X;
		double Z = Case.Z;
		Ashen::MoveCircle(
			X,
			Z,
			Case.DX,
			Case.DZ,
			Case.Radius,
			Ashen::SolidBoxes(ToDoors(Case.Doors), Case.Y),
			Ashen::CylindersAt(Case.Y));
		if (Index != 0)
		{
			Out << ',';
		}
		Out << "{\"x\":" << Number(X) << ",\"z\":" << Number(Z) << '}';
	}
	Out << ']';

	Out << ",\"players\":[";
	for (std::size_t Index = 0; Index < ParityCases::PlayerCasesCount; ++Index)
	{
		const Parity::PlayerCase& Case = ParityCases::PlayerCases[Index];
		double X = Case.X;
		double Z = Case.Z;
		Ashen::MovePlayerCircle(X, Z, Case.Y, Case.DX, Case.DZ, Case.Radius, ToDoors(Case.Doors));
		if (Index != 0)
		{
			Out << ',';
		}
		Out << "{\"x\":" << Number(X) << ",\"z\":" << Number(Z) << '}';
	}
	Out << ']';

	Out << ",\"doors\":[";
	for (int Index = 0; Index < 3; ++Index)
	{
		if (Index != 0)
		{
			Out << ',';
		}
		WriteBox(Out, Ashen::GetDoorBox(static_cast<Ashen::EDoorId>(Index)));
	}
	Out << "]}\n";
}

} // namespace

int main()
{
	WriteResult(std::cout);
	return 0;
}
