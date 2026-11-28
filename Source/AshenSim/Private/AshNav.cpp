#include "AshNav.h"

#include <cmath>
#include <cstring>
#include <limits>

namespace Ashen
{
namespace NavData
{
#include "AshNavData.inl"
}

namespace
{
constexpr double Infinity = std::numeric_limits<double>::infinity();

const TArray<FGhostNavNode>& Nodes()
{
	static const TArray<FGhostNavNode> Value = []()
	{
		TArray<FGhostNavNode> Out;
		Out.Reserve(static_cast<int32>(sizeof(NavData::NavNodes) / sizeof(NavData::NavNodes[0])));
		for (const FGhostNavNode& Node : NavData::NavNodes)
		{
			Out.Add(Node);
		}
		return Out;
	}();
	return Value;
}

const TArray<FGhostNavEdge>& Edges()
{
	static const TArray<FGhostNavEdge> Value = []()
	{
		TArray<FGhostNavEdge> Out;
		Out.Reserve(static_cast<int32>(sizeof(NavData::NavEdges) / sizeof(NavData::NavEdges[0])));
		for (const FGhostNavEdge& Edge : NavData::NavEdges)
		{
			Out.Add(Edge);
		}
		return Out;
	}();
	return Value;
}

bool InRect(const double X, const double Z, const double X0, const double Z0, const double X1, const double Z1)
{
	return X >= X0 && X <= X1 && Z >= Z0 && Z <= Z1;
}

double RampY(const FGhostStairRun& Run, const double X, const double Z)
{
	const double T = Run.bAxisX
		? (X - Run.X0) / (Run.X1 - Run.X0)
		: (Z - Run.Z0) / (Run.Z1 - Run.Z0);
	const double Clamped = T < 0.0 ? 0.0 : (T > 1.0 ? 1.0 : T);
	return Run.From + (Run.To - Run.From) * Clamped;
}

bool SegmentHitsZone(const FGhostLightZone& Zone, const double AX, const double AZ, const double BX, const double BZ)
{
	const double DX = BX - AX;
	const double DZ = BZ - AZ;
	const double Len2 = DX * DX + DZ * DZ;
	double T = Len2 > 0.0 ? ((Zone.X - AX) * DX + (Zone.Z - AZ) * DZ) / Len2 : 0.0;
	T = T < 0.0 ? 0.0 : (T > 1.0 ? 1.0 : T);
	const double PX = AX + DX * T;
	const double PZ = AZ + DZ * T;
	return PX >= Zone.X0 && PX <= Zone.X1 && PZ >= Zone.Z0 && PZ <= Zone.Z1
		&& (PX - Zone.X) * (PX - Zone.X) + (PZ - Zone.Z) * (PZ - Zone.Z) < Zone.Radius * Zone.Radius;
}

bool SegmentHitsLit(
	const TArray<FGhostLightZone>& Zones,
	const double AX,
	const double AZ,
	const double BX,
	const double BZ,
	const EFloor Floor)
{
	for (const FGhostLightZone& Zone : Zones)
	{
		if (Zone.Floor == Floor && SegmentHitsZone(Zone, AX, AZ, BX, BZ))
		{
			return true;
		}
	}
	return false;
}

bool NodeOpen(const int32 NodeIndex, const FGhostNavContext& Context)
{
	const FGhostNavNode& Node = Nodes()[NodeIndex];
	return !GhostInAnyLightZone(Context.Lit, Node.X, Node.Z, 0.0, true, Node.Floor);
}

bool EdgeOpen(
	const int32 A,
	const int32 B,
	const EDoorId Door,
	const FGhostNavContext& Context)
{
	if (Door != EDoorId::None && !IsDoorOpen(Context.Doors, Door))
	{
		return false;
	}
	const FGhostNavNode& NA = Nodes()[A];
	const FGhostNavNode& NB = Nodes()[B];
	if (NA.Floor != NB.Floor)
	{
		return true;
	}
	return !SegmentHitsLit(Context.Lit, NA.X, NA.Z, NB.X, NB.Z, NA.Floor);
}

bool IsEdgeForNode(const FGhostNavEdge& Edge, const int32 Node)
{
	return Edge.A == Node || Edge.B == Node;
}

int32 OtherNode(const FGhostNavEdge& Edge, const int32 Node)
{
	return Edge.A == Node ? Edge.B : Edge.A;
}

double EdgeCost(const FGhostNavEdge& Edge)
{
	const FGhostNavNode& A = Nodes()[Edge.A];
	const FGhostNavNode& B = Nodes()[Edge.B];
	return std::hypot(B.X - A.X, B.Z - A.Z, B.Y - A.Y);
}

double DefaultYForFloor(const EFloor Floor)
{
	return Floor == EFloor::B1 ? -3.0 : (Floor == EFloor::F2 ? 4.0 : 0.0);
}

int32 FindStairEdge(const int32 A, const int32 B)
{
	for (int32 Index = 0; Index < static_cast<int32>(sizeof(NavData::Stairs) / sizeof(NavData::Stairs[0])); ++Index)
	{
		const NavData::FStairDef& Stair = NavData::Stairs[Index];
		if ((Stair.A == A && Stair.B == B) || (Stair.A == B && Stair.B == A))
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

} // namespace

const TArray<FGhostNavNode>& GetGhostNavNodes()
{
	return Nodes();
}

const TArray<FGhostNavEdge>& GetGhostNavEdges()
{
	return Edges();
}

int32 FindGhostNavNode(const char* Id)
{
	if (Id == nullptr)
	{
		return INDEX_NONE;
	}
	const TArray<FGhostNavNode>& AllNodes = Nodes();
	for (int32 Index = 0; Index < AllNodes.Num(); ++Index)
	{
		const char* NodeId = AllNodes[Index].Id;
		if (NodeId != nullptr && std::strcmp(NodeId, Id) == 0)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

const FGhostNavNode* FindGhostNavNodeById(const char* Id)
{
	const int32 Index = FindGhostNavNode(Id);
	return Index == INDEX_NONE ? nullptr : &Nodes()[Index];
}

const FGhostLightZone& GetWallLampZone()
{
	return NavData::WallLampZoneData;
}

const FGhostLightZone& GetBrazierZone(const EBrazierId Id)
{
	return NavData::BrazierZoneData[Id == EBrazierId::Chapel ? 0 : 1];
}

void BuildGhostLightZones(
	const double LampBurn,
	const double ChapelBrazierBurn,
	const double SideBrazierBurn,
	TArray<FGhostLightZone>& OutZones)
{
	OutZones.Reset();
	if (LampBurn > 0.0)
	{
		OutZones.Add(GetWallLampZone());
	}
	if (ChapelBrazierBurn > 0.0)
	{
		OutZones.Add(GetBrazierZone(EBrazierId::Chapel));
	}
	if (SideBrazierBurn > 0.0)
	{
		OutZones.Add(GetBrazierZone(EBrazierId::Side));
	}
}

bool GhostInLightZone(
	const FGhostLightZone& Zone,
	const double X,
	const double Z,
	const double Margin,
	const bool bFilterFloor,
	const EFloor Floor)
{
	if (bFilterFloor && Zone.Floor != Floor)
	{
		return false;
	}
	if (X < Zone.X0 || X > Zone.X1 || Z < Zone.Z0 || Z > Zone.Z1)
	{
		return false;
	}
	const double Radius = Zone.Radius + Margin;
	return (X - Zone.X) * (X - Zone.X) + (Z - Zone.Z) * (Z - Zone.Z) < Radius * Radius;
}

bool GhostInAnyLightZone(
	const TArray<FGhostLightZone>& Zones,
	const double X,
	const double Z,
	const double Margin,
	const bool bFilterFloor,
	const EFloor Floor)
{
	for (const FGhostLightZone& Zone : Zones)
	{
		if (GhostInLightZone(Zone, X, Z, Margin, bFilterFloor, Floor))
		{
			return true;
		}
	}
	return false;
}

bool GhostWalkClear(
	const double AX,
	const double AZ,
	const double BX,
	const double BZ,
	const FCollisionBoxes& Boxes,
	const double Radius,
	const FCylinders& Cylinders)
{
	for (const FCollisionBox& Box : Boxes)
	{
		FCollisionBox Inflated = Box;
		Inflated.X0 -= Radius;
		Inflated.Z0 -= Radius;
		Inflated.X1 += Radius;
		Inflated.Z1 += Radius;
		if (SegBoxT(AX, AZ, BX, BZ, Inflated) != Infinity)
		{
			return false;
		}
	}

	const double DX = BX - AX;
	const double DZ = BZ - AZ;
	const double Len2 = DX * DX + DZ * DZ;
	for (const FCylinder& Cylinder : Cylinders)
	{
		double T = Len2 > 0.0 ? ((Cylinder.X - AX) * DX + (Cylinder.Z - AZ) * DZ) / Len2 : 0.0;
		T = T < 0.0 ? 0.0 : (T > 1.0 ? 1.0 : T);
		const double PX = AX + DX * T - Cylinder.X;
		const double PZ = AZ + DZ * T - Cylinder.Z;
		const double RadiusSum = Cylinder.Radius + Radius;
		if (PX * PX + PZ * PZ < RadiusSum * RadiusSum)
		{
			return false;
		}
	}
	return true;
}

int32 NearestGhostNavNode(
	const double X,
	const double Z,
	const EFloor Floor,
	const double Y,
	const FGhostNavContext& Context,
	const bool bNeedClear)
{
	const FCollisionBoxes Boxes = SolidBoxes(Context.Doors, Y);
	const FCylinders Cylinders = CylindersAt(Y);
	const TArray<FGhostNavNode>& AllNodes = Nodes();
	int32 Best = INDEX_NONE;
	double BestD = Infinity;
	for (int32 Index = 0; Index < AllNodes.Num(); ++Index)
	{
		const FGhostNavNode& Node = AllNodes[Index];
		if (Node.Floor != Floor || !NodeOpen(Index, Context))
		{
			continue;
		}
		const double D = (Node.X - X) * (Node.X - X) + (Node.Z - Z) * (Node.Z - Z);
		if (D >= BestD)
		{
			continue;
		}
		if (bNeedClear && !GhostWalkClear(X, Z, Node.X, Node.Z, Boxes, 0.3, Cylinders))
		{
			continue;
		}
		Best = Index;
		BestD = D;
	}
	return Best;
}

bool FindGhostNavNodePath(
	const int32 From,
	const int32 To,
	const FGhostNavContext& Context,
	const bool bStayOnFloor,
	const EFloor StayFloor,
	TArray<int32>& OutPath)
{
	OutPath.Reset();
	const TArray<FGhostNavNode>& AllNodes = Nodes();
	if (From < 0 || To < 0 || From >= AllNodes.Num() || To >= AllNodes.Num())
	{
		return false;
	}
	if (From == To)
	{
		OutPath.Add(From);
		return true;
	}

	const int32 Count = AllNodes.Num();
	const FGhostNavNode& Goal = AllNodes[To];
	auto Heuristic = [&AllNodes, &Goal](const int32 Index)
	{
		const FGhostNavNode& Node = AllNodes[Index];
		return std::hypot(Node.X - Goal.X, Node.Z - Goal.Z, Node.Y - Goal.Y);
	};

	TArray<int32> Open;
	TArray<double> G;
	TArray<int32> Came;
	TArray<uint8> bInOpen;
	G.Init(Infinity, Count);
	Came.Init(INDEX_NONE, Count);
	bInOpen.Init(0, Count);
	Open.Add(From);
	bInOpen[From] = 1;
	G[From] = 0.0;

	while (Open.Num() > 0)
	{
		int32 CurPos = 0;
		double CurF = Infinity;
		for (int32 OpenIndex = 0; OpenIndex < Open.Num(); ++OpenIndex)
		{
			const int32 Id = Open[OpenIndex];
			const double F = G[Id] + Heuristic(Id);
			if (F < CurF)
			{
				CurF = F;
				CurPos = OpenIndex;
			}
		}

		const int32 Cur = Open[CurPos];
		if (Cur == To)
		{
			TArray<int32> Reverse;
			int32 Walk = Cur;
			Reverse.Add(Walk);
			while (Came[Walk] != INDEX_NONE)
			{
				Walk = Came[Walk];
				Reverse.Add(Walk);
			}
			OutPath.Reserve(Reverse.Num());
			for (int32 Index = Reverse.Num() - 1; Index >= 0; --Index)
			{
				OutPath.Add(Reverse[Index]);
			}
			return true;
		}

		Open.RemoveAt(CurPos);
		bInOpen[Cur] = 0;

		for (const FGhostNavEdge& Edge : Edges())
		{
			if (!IsEdgeForNode(Edge, Cur))
			{
				continue;
			}
			const int32 Next = OtherNode(Edge, Cur);
			if (bStayOnFloor && AllNodes[Next].Floor != StayFloor)
			{
				continue;
			}
			if (!NodeOpen(Next, Context) || !EdgeOpen(Cur, Next, Edge.Door, Context))
			{
				continue;
			}
			const double NewG = G[Cur] + EdgeCost(Edge);
			if (NewG < G[Next])
			{
				G[Next] = NewG;
				Came[Next] = Cur;
				if (!bInOpen[Next])
				{
					bInOpen[Next] = 1;
					Open.Add(Next);
				}
			}
		}
	}
	return false;
}

bool FindGhostNavNodePath(
	const int32 From,
	const int32 To,
	const FGhostNavContext& Context,
	TArray<int32>& OutPath)
{
	return FindGhostNavNodePath(From, To, Context, false, EFloor::F1, OutPath);
}

bool FindGhostPath(
	const FGhostNavPoint& From,
	const FGhostNavPoint& To,
	const FGhostNavContext& Context,
	const bool bExactGoal,
	TArray<FGhostNavPoint>& OutPath)
{
	OutPath.Reset();
	const double FY = From.bHasY ? From.Y : 0.0;
	const EFloor FF = From.bHasFloor ? From.Floor : EFloor::F1;
	const EFloor TF = InferGhostNavFloor(To.X, To.Z, &FF, To.bHasFloor ? &To.Floor : nullptr);
	const double TY = To.bHasY ? To.Y : DefaultYForFloor(TF);

	const FCollisionBoxes BoxesF = SolidBoxes(Context.Doors, FY);
	const FCylinders CylindersF = CylindersAt(FY);
	if (FF == TF)
	{
		const bool bLampBlocks = SegmentHitsLit(Context.Lit, From.X, From.Z, To.X, To.Z, FF);
		if (!bLampBlocks && GhostWalkClear(From.X, From.Z, To.X, To.Z, BoxesF, 0.3, CylindersF))
		{
			OutPath.Add(FGhostNavPoint::At(To.X, TY, To.Z, TF));
			return true;
		}
	}

	int32 A = NearestGhostNavNode(From.X, From.Z, FF, FY, Context, true);
	if (A == INDEX_NONE)
	{
		A = NearestGhostNavNode(From.X, From.Z, FF, FY, Context, false);
	}
	for (const NavData::FStairDef& Stair : NavData::Stairs)
	{
		bool bOnRamp = false;
		for (int32 RunIndex = 0; RunIndex < Stair.RunCount; ++RunIndex)
		{
			const FGhostStairRun& Run = NavData::StairRuns[Stair.FirstRun + RunIndex];
			if (InRect(From.X, From.Z, Run.X0, Run.Z0, Run.X1, Run.Z1)
				&& std::abs(FY - RampY(Run, From.X, From.Z)) < 0.18)
			{
				bOnRamp = true;
				break;
			}
		}
		if (bOnRamp)
		{
			const FGhostNavNode& NA = Nodes()[Stair.A];
			const FGhostNavNode& NB = Nodes()[Stair.B];
			if (TF == NA.Floor || TF == NB.Floor)
			{
				A = NA.Floor == TF ? Stair.A : Stair.B;
			}
			else
			{
				const double DA = std::hypot(NA.X - From.X, NA.Z - From.Z);
				const double DB = std::hypot(NB.X - From.X, NB.Z - From.Z);
				A = DA < DB ? Stair.A : Stair.B;
			}
			break;
		}
	}

	const FCollisionBoxes BoxesT = SolidBoxes(Context.Doors, TY);
	const FCylinders CylindersT = CylindersAt(TY);
	int32 B = NearestGhostNavNode(To.X, To.Z, TF, TY, Context, true);
	if (B == INDEX_NONE)
	{
		B = NearestGhostNavNode(To.X, To.Z, TF, TY, Context, false);
	}
	if (A == INDEX_NONE || B == INDEX_NONE)
	{
		return false;
	}

	TArray<int32> Ids;
	if (Nodes()[A].Floor == Nodes()[B].Floor
		&& FindGhostNavNodePath(A, B, Context, true, Nodes()[A].Floor, Ids))
	{
		// Same-floor route wins, matching nav.ts.
	}
	else if (!FindGhostNavNodePath(A, B, Context, Ids))
	{
		return false;
	}

	TArray<FGhostNavPoint> Points;
	Points.Reserve(Ids.Num());
	for (const int32 Id : Ids)
	{
		const FGhostNavNode& Node = Nodes()[Id];
		Points.Add(FGhostNavPoint::At(Node.X, Node.Y, Node.Z, Node.Floor));
	}

	while (Points.Num() > 1
		&& Points[0].Floor == FF && Points[1].Floor == FF
		&& GhostWalkClear(From.X, From.Z, Points[1].X, Points[1].Z, BoxesF, 0.3, CylindersF)
		&& !SegmentHitsLit(Context.Lit, From.X, From.Z, Points[1].X, Points[1].Z, FF))
	{
		Points.RemoveAt(0);
	}

	const FGhostNavNode& Entry = Nodes()[Ids[0]];
	const FGhostNavNode* Exit = Ids.Num() > 1 ? &Nodes()[Ids[1]] : nullptr;
	int32 StairIndex = Exit != nullptr ? FindStairEdge(Ids[0], Ids[1]) : INDEX_NONE;
	if (StairIndex != INDEX_NONE && Exit != nullptr
		&& Points[0].X == Entry.X && Points[0].Z == Entry.Z && FF == Entry.Floor)
	{
		const NavData::FStairDef& Stair = NavData::Stairs[StairIndex];
		const FGhostStairRun& Run = NavData::StairRuns[Stair.FirstRun];
		const double Along = Run.bAxisX ? From.X : From.Z;
		const double Start = Run.bAxisX ? Entry.X : Entry.Z;
		const double End = Run.bAxisX ? Exit->X : Exit->Z;
		const double Side = Run.bAxisX ? From.Z : From.X;
		const double Min = Run.bAxisX ? Run.Z0 : Run.X0;
		const double Max = Run.bAxisX ? Run.Z1 : Run.X1;
		if ((Along - Start) * (End - Start) >= 0.0
			&& (Along - End) * (End - Start) < 0.0
			&& Side >= Min + 0.42 && Side <= Max - 0.42)
		{
			Points.RemoveAt(0);
		}
	}

	const FGhostNavPoint& Last = Points[Points.Num() - 1];
	const bool bGoalLit = GhostInAnyLightZone(Context.Lit, To.X, To.Z, 0.0, true, TF);
	if (bExactGoal && !bGoalLit && Last.Floor == TF
		&& GhostWalkClear(Last.X, Last.Z, To.X, To.Z, BoxesT, 0.3, CylindersT))
	{
		Points.Add(FGhostNavPoint::At(To.X, TY, To.Z, TF));
	}

	OutPath = MoveTemp(Points);
	return true;
}

double GhostPathLength(
	const TArray<FGhostNavPoint>& Path,
	const FGhostNavPoint& From)
{
	double Length = 0.0;
	double PX = From.X;
	double PZ = From.Z;
	double PY = From.bHasY ? From.Y : 0.0;
	for (const FGhostNavPoint& Point : Path)
	{
		const double Y = Point.bHasY ? Point.Y : PY;
		Length += std::hypot(Point.X - PX, Point.Z - PZ, Y - PY);
		PX = Point.X;
		PZ = Point.Z;
		PY = Y;
	}
	return Length;
}

EFloor InferGhostNavFloor(
	const double X,
	const double Z,
	const EFloor* FromFloor,
	const EFloor* ExplicitFloor)
{
	if (ExplicitFloor != nullptr)
	{
		return *ExplicitFloor;
	}

	const TArray<EFloor> Candidates = FloorCandidates(X, Z);
	if (Candidates.Num() == 1)
	{
		return Candidates[0];
	}
	for (const NavData::FNavInteractionDef& Interaction : NavData::NavInteractions)
	{
		if (std::hypot(Interaction.X - X, Interaction.Z - Z) < 2.5 && Candidates.Contains(Interaction.Floor))
		{
			return Interaction.Floor;
		}
	}
	if (FromFloor != nullptr && Candidates.Contains(*FromFloor))
	{
		return *FromFloor;
	}
	if (Candidates.Contains(EFloor::F1))
	{
		return EFloor::F1;
	}
	return Candidates.Num() > 0 ? Candidates[0] : EFloor::F1;
}

void GhostReachableFrom(
	const int32 Start,
	const FGhostNavContext& Context,
	TArray<int32>& OutNodes)
{
	OutNodes.Reset();
	const TArray<FGhostNavNode>& AllNodes = Nodes();
	if (Start < 0 || Start >= AllNodes.Num())
	{
		return;
	}

	TArray<uint8> Seen;
	Seen.Init(0, AllNodes.Num());
	Seen[Start] = 1;
	TArray<int32> Stack;
	Stack.Add(Start);
	OutNodes.Add(Start);

	while (Stack.Num() > 0)
	{
		const int32 Cur = Stack[Stack.Num() - 1];
		Stack.RemoveAt(Stack.Num() - 1);
		for (const FGhostNavEdge& Edge : Edges())
		{
			if (!IsEdgeForNode(Edge, Cur))
			{
				continue;
			}
			const int32 Next = OtherNode(Edge, Cur);
			if (Seen[Next] || !NodeOpen(Next, Context) || !EdgeOpen(Cur, Next, Edge.Door, Context))
			{
				continue;
			}
			Seen[Next] = 1;
			OutNodes.Add(Next);
			Stack.Add(Next);
		}
	}
}

bool IsGhostStairEdge(const int32 A, const int32 B)
{
	return FindStairEdge(A, B) != INDEX_NONE;
}

const FGhostStairRun* GetGhostStairFirstRun(const int32 A, const int32 B)
{
	const int32 Index = FindStairEdge(A, B);
	if (Index == INDEX_NONE)
	{
		return nullptr;
	}
	return &NavData::StairRuns[NavData::Stairs[Index].FirstRun];
}

} // namespace Ashen
