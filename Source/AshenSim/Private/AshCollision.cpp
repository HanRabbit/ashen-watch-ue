#include "AshCollision.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <numeric>

#include "AshCollisionData.inl"

namespace Ashen
{
namespace
{

constexpr double Infinity = std::numeric_limits<double>::infinity();
constexpr std::size_t DoorCount = 3;

bool OverlapsY(const FCollisionBox& Box, double Y)
{
	return Box.Y0 < Y + 1.7 && Box.H > Y + 0.1;
}

bool PushOutOfBox(double& X, double& Z, double Radius, const FCollisionBox& Box)
{
	const double CX = (std::max)(Box.X0, (std::min)(X, Box.X1));
	const double CZ = (std::max)(Box.Z0, (std::min)(Z, Box.Z1));
	double DX = X - CX;
	double DZ = Z - CZ;
	const double D2 = DX * DX + DZ * DZ;
	if (D2 >= Radius * Radius)
	{
		return false;
	}
	if (D2 > 1e-9)
	{
		const double D = std::sqrt(D2);
		const double Push = Radius - D;
		X += (DX / D) * Push;
		Z += (DZ / D) * Push;
		return true;
	}

	const double Left = X - Box.X0;
	const double Right = Box.X1 - X;
	const double Near = Z - Box.Z0;
	const double Far = Box.Z1 - Z;
	const double Minimum = (std::min)((std::min)(Left, Right), (std::min)(Near, Far));
	DX = 0.0;
	DZ = 0.0;
	if (Minimum == Left)
	{
		DX = -(Left + Radius);
	}
	else if (Minimum == Right)
	{
		DX = Right + Radius;
	}
	else if (Minimum == Near)
	{
		DZ = -(Near + Radius);
	}
	else
	{
		DZ = Far + Radius;
	}
	X += DX;
	Z += DZ;
	return true;
}

bool PushOutOfCylinder(double& X, double& Z, double Radius, const FCylinder& Cylinder)
{
	const double DX = X - Cylinder.X;
	const double DZ = Z - Cylinder.Z;
	const double Minimum = Cylinder.Radius + Radius;
	const double D2 = DX * DX + DZ * DZ;
	if (D2 >= Minimum * Minimum)
	{
		return false;
	}
	double D = std::sqrt(D2);
	D = D > 0.0 ? D : 1e-4;
	X = Cylinder.X + (DX / D) * Minimum;
	Z = Cylinder.Z + (DZ / D) * Minimum;
	return true;
}

EDoorId DoorIdAt(std::size_t Index)
{
	switch (Index)
	{
	case 0:
		return EDoorId::Gatehouse;
	case 1:
		return EDoorId::Gate;
	case 2:
		return EDoorId::ChapelFront;
	default:
		return EDoorId::None;
	}
}

template <typename CallbackType>
void ForEachDoor(CallbackType&& Callback)
{
	for (std::size_t Index = 0; Index < DoorCount; ++Index)
	{
		Callback(DoorIdAt(Index), Detail::GDoorBoxes[Index]);
	}
}

bool SegmentCylinderHit(
	double AX,
	double AY,
	double AZ,
	double BX,
	double BY,
	double BZ,
	const FCylinder& Cylinder,
	double Radius)
{
	const double DY = BY - AY;
	if (std::abs(DY) > 1e-9)
	{
		const double T0 = (Cylinder.Y0 - AY) / DY;
		const double T1 = (Cylinder.H - AY) / DY;
		const double Lo = (std::max)(0.0, (std::min)(T0, T1));
		const double Hi = (std::min)(1.0, (std::max)(T0, T1));
		if (Lo > Hi)
		{
			return false;
		}
	}
	else if (AY < Cylinder.Y0 || AY > Cylinder.H)
	{
		return false;
	}

	const double DX = BX - AX;
	const double DZ = BZ - AZ;
	const double Length2 = DX * DX + DZ * DZ;
	double T = Length2 > 0.0
		? ((Cylinder.X - AX) * DX + (Cylinder.Z - AZ) * DZ) / Length2
		: 0.0;
	T = (std::max)(0.0, (std::min)(1.0, T));
	const double PX = AX + DX * T - Cylinder.X;
	const double PZ = AZ + DZ * T - Cylinder.Z;
	return PX * PX + PZ * PZ < Radius * Radius;
}

/**
 * Exact port of sim.ts:410 doorAssist(). The original function uses the
 * global PLAYER.radius; this public step receives that value explicitly.
 */
void DoorAssist(
	double& X,
	double& Z,
	double X0,
	double Z0,
	double DX,
	double DZ,
	double Radius,
	const FCollisionBoxes& Boxes,
	const FCylinders& Cylinders)
{
	const double Length = std::hypot(DX, DZ);
	if (Length < 1e-6)
	{
		return;
	}

	const double PushX = X - (X0 + DX);
	const double PushZ = Z - (Z0 + DZ);
	const double Push = std::hypot(PushX, PushZ);
	if (Push < Length * 0.8)
	{
		return;
	}

	const double TargetX = X0 + DX;
	const double TargetZ = Z0 + DZ;
	for (const FCollisionBox& Box : Boxes)
	{
		if (Box.Kind == EBoxKind::Prop && CircleOverlapsBox(TargetX, TargetZ, Radius, Box))
		{
			return;
		}
	}
	for (const FCylinder& Cylinder : Cylinders)
	{
		if (std::hypot(TargetX - Cylinder.X, TargetZ - Cylinder.Z) < Cylinder.Radius + Radius)
		{
			return;
		}
	}

	const double NX = PushX / Push;
	const double NZ = PushZ / Push;
	const double TX = NZ;
	const double TZ = -NX;
	const double Along = (DX * TX + DZ * TZ) / Length;
	const int Only = std::abs(Along) > 0.25 ? (Along > 0.0 ? 1 : -1) : 0;
	const int Side = FindOpening(X, Z, NX, NZ, Radius, Boxes, Only, 1.2, 0.9, Cylinders);
	if (Side == 0)
	{
		return;
	}

	const double Slid = ((X - X0) * TX + (Z - Z0) * TZ) * static_cast<double>(Side);
	const double Add = (std::max)(0.0, Length - Slid);
	MoveCircle(
		X,
		Z,
		TX * static_cast<double>(Side) * Add,
		TZ * static_cast<double>(Side) * Add,
		Radius,
		Boxes,
		Cylinders);
}

} // namespace

bool IsDoorOpen(const FDoors& Doors, EDoorId Door)
{
	switch (Door)
	{
	case EDoorId::Gatehouse:
		return Doors.Gatehouse;
	case EDoorId::Gate:
		return Doors.Gate;
	case EDoorId::ChapelFront:
		return Doors.ChapelFront;
	case EDoorId::None:
	default:
		return false;
	}
}

FCollisionStats GetCollisionStats()
{
	FCollisionStats Stats;
	Stats.Walls = sizeof(Detail::GWalls) / sizeof(Detail::GWalls[0]);
	Stats.Props = sizeof(Detail::GProps) / sizeof(Detail::GProps[0]);
	Stats.StairMass = sizeof(Detail::GStairMass) / sizeof(Detail::GStairMass[0]);
	Stats.Slabs = sizeof(Detail::GSlabs) / sizeof(Detail::GSlabs[0]);
	Stats.B1FoundationBacking = sizeof(Detail::GB1FoundationBacking) / sizeof(Detail::GB1FoundationBacking[0]);
	Stats.Well = 1;
	Stats.Columns = sizeof(Detail::GColumns) / sizeof(Detail::GColumns[0]);
	Stats.Doors = DoorCount;
	return Stats;
}

FCollisionBox GetDoorBox(EDoorId Door)
{
	const std::uint8_t Index = static_cast<std::uint8_t>(Door);
	if (Index < DoorCount)
	{
		return Detail::GDoorBoxes[Index];
	}
	return FCollisionBox();
}

bool TryGetDoorBox(EDoorId Door, FCollisionBox& OutBox)
{
	const std::uint8_t Index = static_cast<std::uint8_t>(Door);
	if (Index >= DoorCount)
	{
		return false;
	}
	OutBox = Detail::GDoorBoxes[Index];
	return true;
}

void SolidBoxes(const FDoors& Doors, double Y, FCollisionBoxes& OutBoxes)
{
	OutBoxes.clear();
	OutBoxes.reserve(
		sizeof(Detail::GWalls) / sizeof(Detail::GWalls[0])
		+ sizeof(Detail::GProps) / sizeof(Detail::GProps[0])
		+ sizeof(Detail::GStairMass) / sizeof(Detail::GStairMass[0]) + DoorCount);

	for (const FCollisionBox& Box : Detail::GWalls)
	{
		if (OverlapsY(Box, Y))
		{
			OutBoxes.push_back(Box);
		}
	}
	for (const FCollisionBox& Box : Detail::GProps)
	{
		if (OverlapsY(Box, Y))
		{
			OutBoxes.push_back(Box);
		}
	}
	for (const FCollisionBox& Box : Detail::GStairMass)
	{
		if (Box.H > Y + 0.55 && OverlapsY(Box, Y))
		{
			OutBoxes.push_back(Box);
		}
	}
	ForEachDoor([&](EDoorId Door, const FCollisionBox& Box)
	{
		if (!IsDoorOpen(Doors, Door) && OverlapsY(Box, Y))
		{
			OutBoxes.push_back(Box);
		}
	});
}

FCollisionBoxes SolidBoxes(const FDoors& Doors, double Y)
{
	FCollisionBoxes Boxes;
	SolidBoxes(Doors, Y, Boxes);
	return Boxes;
}

void CylindersAt(double Y, FCylinders& OutCylinders)
{
	OutCylinders.clear();
	OutCylinders.reserve(1 + sizeof(Detail::GColumns) / sizeof(Detail::GColumns[0]));
	if (Detail::GWell.Y0 < Y + 1.7 && Detail::GWell.H > Y + 0.1)
	{
		OutCylinders.push_back(Detail::GWell);
	}
	for (const FCylinder& Cylinder : Detail::GColumns)
	{
		if (Cylinder.Y0 < Y + 1.7 && Cylinder.H > Y + 0.1)
		{
			OutCylinders.push_back(Cylinder);
		}
	}
}

FCylinders CylindersAt(double Y)
{
	FCylinders Cylinders;
	CylindersAt(Y, Cylinders);
	return Cylinders;
}

void MoveCircle(
	double& X,
	double& Z,
	double DX,
	double DZ,
	double Radius,
	const FCollisionBoxes& Boxes,
	const FCylinders& Cylinders)
{
	const double Distance = std::hypot(DX, DZ);
	const double StepSize = Radius * 0.5;
	const double StepValue = StepSize > 0.0 ? std::ceil(Distance / StepSize) : 1.0;
	int Steps = 1;
	if (std::isfinite(StepValue) && StepValue > 1.0 && StepValue < static_cast<double>((std::numeric_limits<int>::max)()))
	{
		Steps = static_cast<int>(StepValue);
	}

	for (int Step = 0; Step < Steps; ++Step)
	{
		X += DX / static_cast<double>(Steps);
		Z += DZ / static_cast<double>(Steps);
		for (int Iteration = 0; Iteration < 3; ++Iteration)
		{
			bool bHit = false;
			for (const FCollisionBox& Box : Boxes)
			{
				if (PushOutOfBox(X, Z, Radius, Box))
				{
					bHit = true;
				}
			}
			for (const FCylinder& Cylinder : Cylinders)
			{
				if (PushOutOfCylinder(X, Z, Radius, Cylinder))
				{
					bHit = true;
				}
			}
			if (!bHit)
			{
				break;
			}
		}
	}
}

bool CircleBlocked(
	double X,
	double Z,
	double Radius,
	const FCollisionBoxes& Boxes,
	const FCylinders& Cylinders)
{
	for (const FCollisionBox& Box : Boxes)
	{
		const double CX = (std::max)(Box.X0, (std::min)(X, Box.X1));
		const double CZ = (std::max)(Box.Z0, (std::min)(Z, Box.Z1));
		if ((X - CX) * (X - CX) + (Z - CZ) * (Z - CZ) < Radius * Radius - 1e-6)
		{
			return true;
		}
	}
	for (const FCylinder& Cylinder : Cylinders)
	{
		const double DX = X - Cylinder.X;
		const double DZ = Z - Cylinder.Z;
		const double Minimum = Cylinder.Radius + Radius;
		if (DX * DX + DZ * DZ < Minimum * Minimum - 1e-6)
		{
			return true;
		}
	}
	return false;
}

int FindOpening(
	double X,
	double Z,
	double NX,
	double NZ,
	double Radius,
	const FCollisionBoxes& Boxes,
	int Only,
	double Reach,
	double Ahead,
	const FCylinders& Cylinders)
{
	const double TX = NZ;
	const double TZ = -NX;
	bool Open[2] = { Only >= 0, Only <= 0 };
	for (double Offset = 0.1; Offset <= Reach + 1e-6; Offset += 0.1)
	{
		for (int Index = 0; Index < 2; ++Index)
		{
			if (!Open[Index])
			{
				continue;
			}
			const double SideValue = Index == 0 ? 1.0 : -1.0;
			const double CX = X + TX * Offset * SideValue + NX * 0.02;
			const double CZ = Z + TZ * Offset * SideValue + NZ * 0.02;
			if (CircleBlocked(CX, CZ, Radius, Boxes, Cylinders))
			{
				Open[Index] = false;
				continue;
			}
			bool bClear = true;
			for (double AheadOffset = 0.15; AheadOffset <= Ahead + 1e-6 && bClear; AheadOffset += 0.15)
			{
				bClear = !CircleBlocked(
					CX - NX * AheadOffset,
					CZ - NZ * AheadOffset,
					Radius,
					Boxes,
					Cylinders);
			}
			if (bClear)
			{
				return static_cast<int>(SideValue);
			}
		}
	}
	return 0;
}

bool CircleOverlapsBox(double X, double Z, double Radius, const FCollisionBox& Box)
{
	const double CX = (std::max)(Box.X0, (std::min)(X, Box.X1));
	const double CZ = (std::max)(Box.Z0, (std::min)(Z, Box.Z1));
	return (X - CX) * (X - CX) + (Z - CZ) * (Z - CZ) < Radius * Radius;
}

bool BodyOverlapsBox(double X, double Y, double Z, double Radius, const FCollisionBox& Box)
{
	return OverlapsY(Box, Y) && CircleOverlapsBox(X, Z, Radius, Box);
}

double SegBoxT(double AX, double AZ, double BX, double BZ, const FCollisionBox& Box)
{
	double T0 = 0.0;
	double T1 = 1.0;
	const double DX = BX - AX;
	const double DZ = BZ - AZ;
	for (int Axis = 0; Axis < 2; ++Axis)
	{
		const double Origin = Axis == 0 ? AX : AZ;
		const double Direction = Axis == 0 ? DX : DZ;
		const double Lo = Axis == 0 ? Box.X0 : Box.Z0;
		const double Hi = Axis == 0 ? Box.X1 : Box.Z1;
		if (std::abs(Direction) < 1e-9)
		{
			if (Origin < Lo || Origin > Hi)
			{
				return Infinity;
			}
		}
		else
		{
			double TA = (Lo - Origin) / Direction;
			double TB = (Hi - Origin) / Direction;
			if (TA > TB)
			{
				const double Temp = TA;
				TA = TB;
				TB = Temp;
			}
			if (TA > T0)
			{
				T0 = TA;
			}
			if (TB < T1)
			{
				T1 = TB;
			}
			if (T0 > T1)
			{
				return Infinity;
			}
		}
	}
	return T0;
}

double SegBox3T(
	double AX,
	double AY,
	double AZ,
	double BX,
	double BY,
	double BZ,
	const FCollisionBox& Box)
{
	double T0 = 0.0;
	double T1 = 1.0;
	const double Direction[3] = { BX - AX, BY - AY, BZ - AZ };
	const double Origin[3] = { AX, AY, AZ };
	const double Lo[3] = { Box.X0, Box.Y0, Box.Z0 };
	const double Hi[3] = { Box.X1, Box.H, Box.Z1 };
	for (int Axis = 0; Axis < 3; ++Axis)
	{
		if (std::abs(Direction[Axis]) < 1e-9)
		{
			if (Origin[Axis] < Lo[Axis] || Origin[Axis] > Hi[Axis])
			{
				return Infinity;
			}
		}
		else
		{
			double TA = (Lo[Axis] - Origin[Axis]) / Direction[Axis];
			double TB = (Hi[Axis] - Origin[Axis]) / Direction[Axis];
			if (TA > TB)
			{
				const double Temp = TA;
				TA = TB;
				TB = Temp;
			}
			if (TA > T0)
			{
				T0 = TA;
			}
			if (TB < T1)
			{
				T1 = TB;
			}
			if (T0 > T1)
			{
				return Infinity;
			}
		}
	}
	return T0;
}

namespace
{
constexpr int CameraBvhLeafSize = 12;
constexpr double CameraBroadphaseEpsilon = 1e-7;

struct FCameraBvhNode
{
	double MinX = 0.0;
	double MinY = 0.0;
	double MinZ = 0.0;
	double MaxX = 0.0;
	double MaxY = 0.0;
	double MaxZ = 0.0;
	int Left = -1;
	int Right = -1;
	int Begin = 0;
	int Count = 0;
};

struct FCameraSpatialIndex
{
	std::vector<FCollisionBox> Boxes;
	std::vector<int> Order;
	std::vector<FCameraBvhNode> Nodes;
	int Root = -1;

	void Add(const FCollisionBox& Source, bool bExpandParapet)
	{
		FCollisionBox Box = Source;
		if (bExpandParapet)
		{
			Box.H += 0.85;
		}
		Box.Tag = nullptr;
		Boxes.push_back(Box);
	}

	int Build(int Begin, int End)
	{
		FCameraBvhNode Node;
		Node.Begin = Begin;
		for (int Index = Begin; Index < End; ++Index)
		{
			const FCollisionBox& Box = Boxes[Order[Index]];
			if (Index == Begin)
			{
				Node.MinX = Box.X0;
				Node.MinY = Box.Y0;
				Node.MinZ = Box.Z0;
				Node.MaxX = Box.X1;
				Node.MaxY = Box.H;
				Node.MaxZ = Box.Z1;
			}
			else
			{
				Node.MinX = (std::min)(Node.MinX, Box.X0);
				Node.MinY = (std::min)(Node.MinY, Box.Y0);
				Node.MinZ = (std::min)(Node.MinZ, Box.Z0);
				Node.MaxX = (std::max)(Node.MaxX, Box.X1);
				Node.MaxY = (std::max)(Node.MaxY, Box.H);
				Node.MaxZ = (std::max)(Node.MaxZ, Box.Z1);
			}
		}

		const int NodeIndex = static_cast<int>(Nodes.size());
		Nodes.push_back(Node);
		if (End - Begin <= CameraBvhLeafSize)
		{
			Nodes[NodeIndex].Count = End - Begin;
			return NodeIndex;
		}

		const double ExtentX = Node.MaxX - Node.MinX;
		const double ExtentY = Node.MaxY - Node.MinY;
		const double ExtentZ = Node.MaxZ - Node.MinZ;
		const int Axis = ExtentX >= ExtentY && ExtentX >= ExtentZ ? 0 : (ExtentY >= ExtentZ ? 1 : 2);
		const auto Center = [&](int BoxIndex)
		{
			const FCollisionBox& Box = Boxes[BoxIndex];
			if (Axis == 0) return Box.X0 + (Box.X1 - Box.X0) * 0.5;
			if (Axis == 1) return Box.Y0 + (Box.H - Box.Y0) * 0.5;
			return Box.Z0 + (Box.Z1 - Box.Z0) * 0.5;
		};
		std::sort(Order.begin() + Begin, Order.begin() + End, [&](int A, int B)
		{
			return Center(A) < Center(B);
		});

		const int Mid = Begin + (End - Begin) / 2;
		const int Left = Build(Begin, Mid);
		const int Right = Build(Mid, End);
		Nodes[NodeIndex].Left = Left;
		Nodes[NodeIndex].Right = Right;
		return NodeIndex;
	}

	static bool SegmentAabbT(
		double AX,
		double AY,
		double AZ,
		double BX,
		double BY,
		double BZ,
		const FCameraBvhNode& Node,
		double& OutT0)
	{
		double T0 = 0.0;
		double T1 = 1.0;
		const double Origin[3] = { AX, AY, AZ };
		const double Direction[3] = { BX - AX, BY - AY, BZ - AZ };
		const double Lo[3] = { Node.MinX - CameraBroadphaseEpsilon, Node.MinY - CameraBroadphaseEpsilon, Node.MinZ - CameraBroadphaseEpsilon };
		const double Hi[3] = { Node.MaxX + CameraBroadphaseEpsilon, Node.MaxY + CameraBroadphaseEpsilon, Node.MaxZ + CameraBroadphaseEpsilon };
		for (int Axis = 0; Axis < 3; ++Axis)
		{
			if (std::abs(Direction[Axis]) < 1e-9)
			{
				if (Origin[Axis] < Lo[Axis] || Origin[Axis] > Hi[Axis])
				{
					return false;
				}
			}
			else
			{
				double TA = (Lo[Axis] - Origin[Axis]) / Direction[Axis];
				double TB = (Hi[Axis] - Origin[Axis]) / Direction[Axis];
				if (TA > TB)
				{
					const double Temp = TA;
					TA = TB;
					TB = Temp;
				}
				if (TA > T0)
				{
					T0 = TA;
				}
				if (TB < T1)
				{
					T1 = TB;
				}
				if (T0 > T1)
				{
					return false;
				}
			}
		}
		OutT0 = T0;
		return true;
	}

	void QueryNode(
		int NodeIndex,
		double AX,
		double AY,
		double AZ,
		double BX,
		double BY,
		double BZ,
		double& Best) const
	{
		if (NodeIndex < 0)
		{
			return;
		}
		double NodeT = 0.0;
		if (!SegmentAabbT(AX, AY, AZ, BX, BY, BZ, Nodes[NodeIndex], NodeT) || NodeT >= Best)
		{
			return;
		}
		if (Nodes[NodeIndex].Count > 0)
		{
			for (int Index = Nodes[NodeIndex].Begin; Index < Nodes[NodeIndex].Begin + Nodes[NodeIndex].Count; ++Index)
			{
				const double T = SegBox3T(AX, AY, AZ, BX, BY, BZ, Boxes[Order[Index]]);
				if (T < Best)
				{
					Best = T;
				}
			}
			return;
		}
		QueryNode(Nodes[NodeIndex].Left, AX, AY, AZ, BX, BY, BZ, Best);
		QueryNode(Nodes[NodeIndex].Right, AX, AY, AZ, BX, BY, BZ, Best);
	}

	void Query(double AX, double AY, double AZ, double BX, double BY, double BZ, double& Best) const
	{
		QueryNode(Root, AX, AY, AZ, BX, BY, BZ, Best);
	}
};

const FCameraSpatialIndex& GetCameraSpatialIndex()
{
	static const FCameraSpatialIndex Index = []()
	{
		// CameraClearT intentionally owns only these legacy collision arrays.
		// Do not fold in unrelated furniture or other proxy geometry here.
		FCameraSpatialIndex Result;
		Result.Boxes.reserve(
			sizeof(Detail::GWalls) / sizeof(Detail::GWalls[0])
			+ sizeof(Detail::GB1FoundationBacking) / sizeof(Detail::GB1FoundationBacking[0])
			+ sizeof(Detail::GProps) / sizeof(Detail::GProps[0])
			+ sizeof(Detail::GStairMass) / sizeof(Detail::GStairMass[0])
			+ sizeof(Detail::GSlabs) / sizeof(Detail::GSlabs[0]));
		for (const FCollisionBox& Box : Detail::GWalls)
		{
			Result.Add(Box, Box.Tag != nullptr && std::strcmp(Box.Tag, "parapet") == 0);
		}
		for (const FCollisionBox& Box : Detail::GB1FoundationBacking)
		{
			Result.Add(Box, false);
		}
		for (const FCollisionBox& Box : Detail::GProps)
		{
			if (Box.H > 1.2)
			{
				Result.Add(Box, false);
			}
		}
		for (const FCollisionBox& Box : Detail::GStairMass)
		{
			Result.Add(Box, false);
		}
		for (const FCollisionBox& Box : Detail::GSlabs)
		{
			Result.Add(Box, false);
		}
		Result.Order.resize(Result.Boxes.size());
		std::iota(Result.Order.begin(), Result.Order.end(), 0);
		Result.Nodes.reserve(Result.Boxes.size() * 2);
		if (!Result.Boxes.empty())
		{
			Result.Root = Result.Build(0, static_cast<int>(Result.Order.size()));
		}
		return Result;
	}();
	return Index;
}
} // namespace

bool HasLineOfSight(
	double AX,
	double AY,
	double AZ,
	double BX,
	double BY,
	double BZ,
	const FDoors& Doors,
	EDoorId IgnoreDoor)
{
	for (const FCollisionBox& Box : Detail::GWalls)
	{
		if (SegBox3T(AX, AY, AZ, BX, BY, BZ, Box) != Infinity)
		{
			return false;
		}
	}
	for (const FCollisionBox& Box : Detail::GProps)
	{
		if (Box.bBlocksSight && SegBox3T(AX, AY, AZ, BX, BY, BZ, Box) != Infinity)
		{
			return false;
		}
	}
	for (const FCollisionBox& Box : Detail::GStairMass)
	{
		if (SegBox3T(AX, AY, AZ, BX, BY, BZ, Box) != Infinity)
		{
			return false;
		}
	}
	for (const FCollisionBox& Box : Detail::GSlabs)
	{
		if (SegBox3T(AX, AY, AZ, BX, BY, BZ, Box) != Infinity)
		{
			return false;
		}
	}
	for (std::size_t Index = 0; Index < DoorCount; ++Index)
	{
		const EDoorId Door = DoorIdAt(Index);
		if (IsDoorOpen(Doors, Door) || Door == IgnoreDoor)
		{
			continue;
		}
		if (SegBox3T(AX, AY, AZ, BX, BY, BZ, Detail::GDoorBoxes[Index]) != Infinity)
		{
			return false;
		}
	}
	if (SegmentCylinderHit(AX, AY, AZ, BX, BY, BZ, Detail::GWell, Detail::GWell.SightRadius))
	{
		return false;
	}
	for (const FCylinder& Cylinder : Detail::GColumns)
	{
		if (SegmentCylinderHit(AX, AY, AZ, BX, BY, BZ, Cylinder, Cylinder.SightRadius))
		{
			return false;
		}
	}
	return true;
}

double CameraClearT(
	double AX,
	double AZ,
	double AY,
	double BX,
	double BZ,
	double BY,
	const FDoors& Doors)
{
	double Best = 1.0;
	GetCameraSpatialIndex().Query(AX, AY, AZ, BX, BY, BZ, Best);

	for (std::size_t Index = 0; Index < DoorCount; ++Index)
	{
		const EDoorId Door = DoorIdAt(Index);
		if (!IsDoorOpen(Doors, Door))
		{
			const double T = SegBox3T(AX, AY, AZ, BX, BY, BZ, Detail::GDoorBoxes[Index]);
			if (T != Infinity && T < Best)
			{
				Best = T;
			}
		}
	}
	return Best;
}

double ShoulderRailEyeFloor(double AX, double AZ, double PivotY, double BX, double BZ)
{
    // A ray can legally pass just over a rail, yet the rail still covers the actor's head if
    // the camera dives below it. Use the authored guard footprints, not a map-wide height clamp.
    static const auto Guards = [] {
        std::vector<FCollisionBox> Out;
        for (const auto& W : Detail::GWalls)
            if (W.Tag && std::strcmp(W.Tag, "rail") == 0) Out.push_back(W);
        return Out;
    }();
    double Floor = -Infinity;
    for (const auto& W : Guards)
        if (PivotY >= W.H && PivotY <= W.H + 1.15 && SegBox3T(AX,W.H,AZ,BX,W.H,BZ,W) != Infinity)
            Floor = std::max(Floor, W.H + .48);
    return Floor;
}

double ShoulderCameraClearT(double AX, double AZ, double AY, double BX, double BZ, double BY, const FDoors& Doors, const FCollisionBoxes* Dressing)
{
    double Best = CameraClearT(AX, AZ, AY, BX, BZ, BY, Doors);
    // Render-only meshes have no UE sweep response. Use the same world bounds as
    // movement, plus near-plane clearance for oblique corner crossings.
    if (Dressing) for (auto Box : *Dressing)
    {
        constexpr double LensPad = 0.12;
        Box.X0 -= LensPad; Box.X1 += LensPad; Box.Z0 -= LensPad; Box.Z1 += LensPad;
        Box.Y0 -= LensPad; Box.H += LensPad;
        Best = std::min(Best, SegBox3T(AX, AY, AZ, BX, BY, BZ, Box));
    }
    const double DX = BX-AX, DZ = BZ-AZ, DY = BY-AY, A = DX*DX+DZ*DZ;
    // A lens looking past a column must not pop out on its far side. Intersect the
    // horizontal ray interval with the vertical slab (important when aiming up stairs).
    const auto Clip = [&](const FCylinder& C) {
        const double R = C.SightRadius;
        if ((AX < C.X-R && BX < C.X-R) || (AX > C.X+R && BX > C.X+R) ||
            (AZ < C.Z-R && BZ < C.Z-R) || (AZ > C.Z+R && BZ > C.Z+R) ||
            (AY < C.Y0 && BY < C.Y0) || (AY > C.H && BY > C.H)) return;
        double Lo = 0., Hi = Best;
        if (std::abs(DY)>1e-12) {
            const double T0 = (C.Y0-AY)/DY, T1 = (C.H-AY)/DY;
            Lo=std::max(Lo,std::min(T0,T1)); Hi=std::min(Hi,std::max(T0,T1));
        }
        const double X=AX-C.X, Z=AZ-C.Z, Radial=X*X+Z*Z-R*R;
        if (A<1e-18) { if (Radial>0.) return; }
        else {
            const double B=X*DX+Z*DZ, Discriminant=B*B-A*Radial;
            if (Discriminant<0.) return;
            const double Delta=std::sqrt(Discriminant);
            Lo=std::max(Lo,(-B-Delta)/A); Hi=std::min(Hi,(-B+Delta)/A);
        }
        if (Lo<=Hi) Best=Lo;
    };
    Clip(Detail::GWell); for (const auto& C : Detail::GColumns) Clip(C);
    return Best;
}

void MovePlayerCircle(
	double& X,
	double& Z,
	double Y,
	double DX,
	double DZ,
	double Radius,
	const FDoors& Doors,
	const FCollisionBoxes* ExtraBoxes)
{
	const double X0 = X;
	const double Z0 = Z;
	FCollisionBoxes Boxes = SolidBoxes(Doors, Y);
	if (ExtraBoxes)
	{
		for (const FCollisionBox& Box : *ExtraBoxes)
		{
			if (OverlapsY(Box, Y))
			{
				Boxes.push_back(Box);
			}
		}
	}
	FCylinders Cylinders = CylindersAt(Y);
	// Forge basket + lip; body blockers, not eye-height occluders. Upper wall walk is above the courtyard.
	static constexpr FCylinder Braziers[] = {{-9.2,14.,.34,0.,4.,5.14},{27.,18.5,.34,0.,.45,1.59}};
	for (const auto& B : Braziers) if (B.Y0 < Y+1.7 && B.H > Y+.1) Cylinders.push_back(B);
	MoveCircle(X, Z, DX, DZ, Radius, Boxes, Cylinders);
	DoorAssist(X, Z, X0, Z0, DX, DZ, Radius, Boxes, Cylinders);
}

} // namespace Ashen
