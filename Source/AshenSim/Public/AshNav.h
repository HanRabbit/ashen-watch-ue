#pragma once

#include "AshCollision.h"
#include "AshLevel.h"
#include "Containers/Array.h"

namespace Ashen
{
/** One authored circular light volume, clipped to its room rectangle and floor. */
struct FGhostLightZone
{
	double X = 0.0;
	double Z = 0.0;
	double Radius = 0.0;
	double X0 = 0.0;
	double Z0 = 0.0;
	double X1 = 0.0;
	double Z1 = 0.0;
	EFloor Floor = EFloor::F1;
};

enum class EBrazierId : uint8
{
	Chapel = 0,
	Side = 1,
};

/** Exact original room-graph node. Id is stable ASCII for tools and debugging. */
struct FGhostNavNode
{
	const char* Id = "";
	double X = 0.0;
	double Y = 0.0;
	double Z = 0.0;
	EFloor Floor = EFloor::F1;
	ERegion Region = ERegion::Courtyard;
};

struct FGhostNavEdge
{
	int32 A = INDEX_NONE;
	int32 B = INDEX_NONE;
	EDoorId Door = EDoorId::None;
};

/** A path point preserves the original optional height/floor inference. */
struct FGhostNavPoint
{
	double X = 0.0;
	double Y = 0.0;
	double Z = 0.0;
	EFloor Floor = EFloor::F1;
	bool bHasY = false;
	bool bHasFloor = false;

	static FGhostNavPoint At(const double InX, const double InY, const double InZ, const EFloor InFloor)
	{
		FGhostNavPoint Point;
		Point.X = InX;
		Point.Y = InY;
		Point.Z = InZ;
		Point.Floor = InFloor;
		Point.bHasY = true;
		Point.bHasFloor = true;
		return Point;
	}

	static FGhostNavPoint XZ(const double InX, const double InZ)
	{
		FGhostNavPoint Point;
		Point.X = InX;
		Point.Z = InZ;
		return Point;
	}
};

struct FGhostNavContext
{
	FDoors Doors;
	TArray<FGhostLightZone> Lit;
};

struct FGhostStairRun
{
	double X0 = 0.0;
	double Z0 = 0.0;
	double X1 = 0.0;
	double Z1 = 0.0;
	bool bAxisX = true;
	double From = 0.0;
	double To = 0.0;
};

ASHENSIM_API const TArray<FGhostNavNode>& GetGhostNavNodes();
ASHENSIM_API const TArray<FGhostNavEdge>& GetGhostNavEdges();
ASHENSIM_API int32 FindGhostNavNode(const char* Id);
ASHENSIM_API const FGhostNavNode* FindGhostNavNodeById(const char* Id);

ASHENSIM_API const FGhostLightZone& GetWallLampZone();
ASHENSIM_API const FGhostLightZone& GetBrazierZone(EBrazierId Id);
ASHENSIM_API void BuildGhostLightZones(
	double LampBurn,
	double ChapelBrazierBurn,
	double SideBrazierBurn,
	TArray<FGhostLightZone>& OutZones);

ASHENSIM_API bool GhostInLightZone(
	const FGhostLightZone& Zone,
	double X,
	double Z,
	double Margin,
	bool bFilterFloor,
	EFloor Floor);

ASHENSIM_API bool GhostInAnyLightZone(
	const TArray<FGhostLightZone>& Zones,
	double X,
	double Z,
	double Margin,
	bool bFilterFloor,
	EFloor Floor);

/** Exact nav.ts walkClear(): inflated 2D boxes plus cylinders. */
ASHENSIM_API bool GhostWalkClear(
	double AX,
	double AZ,
	double BX,
	double BZ,
	const FCollisionBoxes& Boxes,
	double Radius = 0.3,
	const FCylinders& Cylinders = FCylinders());

ASHENSIM_API int32 NearestGhostNavNode(
	double X,
	double Z,
	EFloor Floor,
	double Y,
	const FGhostNavContext& Context,
	bool bNeedClear = true);

ASHENSIM_API bool FindGhostNavNodePath(
	int32 From,
	int32 To,
	const FGhostNavContext& Context,
	bool bStayOnFloor,
	EFloor StayFloor,
	TArray<int32>& OutPath);

ASHENSIM_API bool FindGhostNavNodePath(
	int32 From,
	int32 To,
	const FGhostNavContext& Context,
	TArray<int32>& OutPath);

ASHENSIM_API bool FindGhostPath(
	const FGhostNavPoint& From,
	const FGhostNavPoint& To,
	const FGhostNavContext& Context,
	bool bExactGoal,
	TArray<FGhostNavPoint>& OutPath);

ASHENSIM_API double GhostPathLength(
	const TArray<FGhostNavPoint>& Path,
	const FGhostNavPoint& From);

ASHENSIM_API EFloor InferGhostNavFloor(
	double X,
	double Z,
	const EFloor* FromFloor,
	const EFloor* ExplicitFloor);

ASHENSIM_API void GhostReachableFrom(
	int32 Start,
	const FGhostNavContext& Context,
	TArray<int32>& OutNodes);

/** True when the two nodes are joined by an authored stair edge. */
ASHENSIM_API bool IsGhostStairEdge(int32 A, int32 B);
ASHENSIM_API const FGhostStairRun* GetGhostStairFirstRun(int32 A, int32 B);

} // namespace Ashen
