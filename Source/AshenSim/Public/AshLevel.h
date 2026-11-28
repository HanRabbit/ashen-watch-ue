#pragma once

#include "CoreTypes.h"
#include "Containers/Array.h"
#include "Misc/Optional.h"

namespace Ashen
{
/** The three walkable elevations in the original Three.js level. */
enum class EFloor
{
	B1,
	F1,
	F2,
};

/** Logical 2D regions used by audio, lighting and navigation. */
enum class ERegion
{
	Gatehouse,
	Courtyard,
	Platform,
	Chapel,
	Cellar,
	Passage,
	Store,
	Walk,
	Bridge,
	Gallery,
};

struct FSupport
{
	double Y;
	EFloor Floor;
};

/** Every support candidate at (X,Z), preserving the original GROUND/stair order. */
ASHENSIM_API TArray<FSupport> SurfacesAt(double X, double Z);

/** Highest support no more than CurrentY + 0.5 m above the caller. */
ASHENSIM_API TOptional<FSupport> SupportY(double X, double Z, double CurrentY);

/** Legacy 1F render fallback. This intentionally does not use SurfacesAt. */
ASHENSIM_API double GroundY(double X, double Z);

/** Ceiling clearance for Floor; open sky is +Infinity as in the TS source. */
ASHENSIM_API double CeilingY(double X, double Z, EFloor Floor);

/** Distinct floors with at least one support at (X,Z), in first-seen order. */
ASHENSIM_API TArray<EFloor> FloorCandidates(double X, double Z);

ASHENSIM_API ERegion RegionAt(double X, double Z);
ASHENSIM_API ERegion RegionAt3(double X, double Z, EFloor Floor);

/** Exact polygonal apron/ruin predicates used by the public queries. */
ASHENSIM_API bool BaileyGroundContains(double X, double Z);
ASHENSIM_API bool NorthGroundContains(double X, double Z);
ASHENSIM_API double BaileyCeilingY(double X, double Z);
ASHENSIM_API double NorthCeilingY(double X, double Z);
}
