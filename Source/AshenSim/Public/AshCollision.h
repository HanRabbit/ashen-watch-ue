#pragma once

// The simulation module is intentionally free of UObject/Engine dependencies.
// A standalone define lets the source-parity tool compile this header without UBT.
#if !defined(ASHEN_COLLISION_STANDALONE)
#include "CoreMinimal.h"
#endif

#include <cstddef>
#include <cstdint>
#include <vector>

#if !defined(ASHENSIM_API)
#define ASHENSIM_API
#endif

namespace Ashen
{

/** Door state used by collision, line-of-sight and camera queries. */
struct FDoors
{
	bool Gatehouse = false;
	bool Gate = false;
	bool ChapelFront = false;
};

enum class EBoxKind : std::uint8_t
{
	Wall,
	Prop,
	Slab
};

enum class EDoorId : std::uint8_t
{
	Gatehouse = 0,
	Gate = 1,
	ChapelFront = 2,
	None = 255
};

/** Axis-aligned horizontal footprint with a vertical [Y0, H] extent. */
struct FCollisionBox
{
	double X0 = 0.0;
	double Z0 = 0.0;
	double X1 = 0.0;
	double Z1 = 0.0;
	double Y0 = 0.0;
	double H = 0.0;
	bool bBlocksSight = true;
	EBoxKind Kind = EBoxKind::Wall;
	const char* Tag = nullptr;
};

/** Vertical cylinder used by the well and chapel columns. */
struct FCylinder
{
	double X = 0.0;
	double Z = 0.0;
	double Radius = 0.0;
	double SightRadius = 0.0;
	double Y0 = 0.0;
	double H = 0.0;
};

/** Counts are exposed so automation can detect stale generated level data. */
struct FCollisionStats
{
	std::size_t Walls = 0;
	std::size_t Props = 0;
	std::size_t StairMass = 0;
	std::size_t Slabs = 0;
	std::size_t B1FoundationBacking = 0;
	std::size_t Well = 0;
	std::size_t Columns = 0;
	std::size_t Doors = 0;
};

using FCollisionBoxes = std::vector<FCollisionBox>;
using FCylinders = std::vector<FCylinder>;

ASHENSIM_API bool IsDoorOpen(const FDoors& Doors, EDoorId Door);
ASHENSIM_API FCollisionStats GetCollisionStats();
/** Default box for None/invalid ids; use TryGetDoorBox when validity matters. */
ASHENSIM_API FCollisionBox GetDoorBox(EDoorId Door);
ASHENSIM_API bool TryGetDoorBox(EDoorId Door, FCollisionBox& OutBox);

/** Equivalent to collision.ts solidBoxes(). */
ASHENSIM_API void SolidBoxes(const FDoors& Doors, double Y, FCollisionBoxes& OutBoxes);
ASHENSIM_API FCollisionBoxes SolidBoxes(const FDoors& Doors, double Y = 0.0);

/** Equivalent to collision.ts cylsAt(): the well followed by the chapel columns. */
ASHENSIM_API void CylindersAt(double Y, FCylinders& OutCylinders);
ASHENSIM_API FCylinders CylindersAt(double Y);

/** Equivalent to collision.ts moveCircle(); steps are at most Radius * 0.5. */
ASHENSIM_API void MoveCircle(
	double& X,
	double& Z,
	double DX,
	double DZ,
	double Radius,
	const FCollisionBoxes& Boxes,
	const FCylinders& Cylinders = FCylinders());

ASHENSIM_API bool CircleBlocked(
	double X,
	double Z,
	double Radius,
	const FCollisionBoxes& Boxes,
	const FCylinders& Cylinders = FCylinders());

/** Returns +1, -1, or 0 for the selected opening side. */
ASHENSIM_API int FindOpening(
	double X,
	double Z,
	double NX,
	double NZ,
	double Radius,
	const FCollisionBoxes& Boxes,
	int Only = 0,
	double Reach = 1.2,
	double Ahead = 0.9,
	const FCylinders& Cylinders = FCylinders());

ASHENSIM_API bool CircleOverlapsBox(double X, double Z, double Radius, const FCollisionBox& Box);
ASHENSIM_API bool BodyOverlapsBox(double X, double Y, double Z, double Radius, const FCollisionBox& Box);

/** First 2D slab-intersection parameter, or +Infinity when there is no hit. */
ASHENSIM_API double SegBoxT(
	double AX,
	double AZ,
	double BX,
	double BZ,
	const FCollisionBox& Box);

/** First 3D slab-intersection parameter, or +Infinity when there is no hit. */
ASHENSIM_API double SegBox3T(
	double AX,
	double AY,
	double AZ,
	double BX,
	double BY,
	double BZ,
	const FCollisionBox& Box);

/** Direct 3D visibility through the level; IgnoreDoor mirrors ignoreDoor. */
ASHENSIM_API bool HasLineOfSight(
	double AX,
	double AY,
	double AZ,
	double BX,
	double BY,
	double BZ,
	const FDoors& Doors,
	EDoorId IgnoreDoor = EDoorId::None);

/** Original parameter order: A(x,z,y), B(x,z,y). */
ASHENSIM_API double CameraClearT(
	double AX,
	double AZ,
	double AY,
	double BX,
	double BZ,
	double BY,
	const FDoors& Doors);

/** Shoulder camera only: also test the round well, nave columns and any mounted dressing.
 * Does not change the original Web parity ray or any player/AI collision. Same argument order as CameraClearT. */
ASHENSIM_API double ShoulderCameraClearT(double AX, double AZ, double AY, double BX, double BZ, double BY, const FDoors& Doors,
	const FCollisionBoxes* Dressing = nullptr);

/** Minimum boom endpoint height when a high walkway guard crosses the player's sightline; -inf elsewhere. */
ASHENSIM_API double ShoulderRailEyeFloor(double AX, double AZ, double PivotY, double BX, double BZ);

/**
 * One original sim.ts movement step: moveCircle() followed by doorAssist().
 * Y selects the floor-height collision set and is not changed by this call.
 */
ASHENSIM_API void MovePlayerCircle(
	double& X,
	double& Z,
	double Y,
	double DX,
	double DZ,
	double Radius,
	const FDoors& Doors,
	const FCollisionBoxes* ExtraBoxes = nullptr);

} // namespace Ashen
