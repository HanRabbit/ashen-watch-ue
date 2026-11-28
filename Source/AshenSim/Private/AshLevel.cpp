#include "AshLevel.h"

#include "Math/UnrealMathUtility.h"

#include <cmath>
#include <limits>

namespace Ashen
{
namespace LevelData
{
#include "AshLevelData.inl"
}

namespace
{
using namespace LevelData;

constexpr double OpenCeiling = std::numeric_limits<double>::infinity();

template <typename T, SIZE_T N>
constexpr int32 ArrayCount(const T (&)[N])
{
	return static_cast<int32>(N);
}

bool InRect(const FRect& Rect, const double X, const double Z)
{
	return X >= Rect.X0 && X <= Rect.X1 && Z >= Rect.Z0 && Z <= Rect.Z1;
}

bool InArea(const FRect& Area, const double X, const double Z)
{
	return InRect(Area, X, Z);
}

double RampY(const FRect& Rect, const bool bAxisX, const double From, const double To, const double X, const double Z)
{
	const double T = bAxisX
		? (X - Rect.X0) / (Rect.X1 - Rect.X0)
		: (Z - Rect.Z0) / (Rect.Z1 - Rect.Z0);
	const double Clamped = T < 0.0 ? 0.0 : (T > 1.0 ? 1.0 : T);
	return From + (To - From) * Clamped;
}

/**
 * The TS sources scan a polygon along Z and use the minimum/maximum X hit.
 * Horizontal edges contribute both endpoints, matching Array.forEach order.
 */
bool CrossSectionContains(const FPoint2* Polygon, const int32 Count, const double X, const double Z, const double Epsilon)
{
	double MinX = OpenCeiling;
	double MaxX = -OpenCeiling;
	bool bHit = false;

	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FPoint2& A = Polygon[Index];
		const FPoint2& B = Polygon[(Index + 1) % Count];
		if (Z < FMath::Min(A.Z, B.Z) || Z > FMath::Max(A.Z, B.Z))
		{
			continue;
		}

		if (A.Z == B.Z)
		{
			MinX = FMath::Min(MinX, A.X);
			MaxX = FMath::Max(MaxX, A.X);
			MinX = FMath::Min(MinX, B.X);
			MaxX = FMath::Max(MaxX, B.X);
			bHit = true;
			continue;
		}

		const double T = (Z - A.Z) / (B.Z - A.Z);
		const double HitX = A.X + (B.X - A.X) * T;
		MinX = FMath::Min(MinX, HitX);
		MaxX = FMath::Max(MaxX, HitX);
		bHit = true;
	}

	return bHit && X >= MinX - Epsilon && X <= MaxX + Epsilon;
}

} // namespace

TArray<FSupport> SurfacesAt(const double X, const double Z)
{
	TArray<FSupport> Out;
	Out.Reserve(8);

	for (const FSupportSurface& Ground : GroundSurfaces)
	{
		if (InRect(Ground.Rect, X, Z))
		{
			Out.Add(FSupport{Ground.Y, Ground.Floor});
		}
	}

	if (Z > NorthOpening.Z1 && NorthGroundContains(X, Z))
	{
		Out.Add(FSupport{0.0, EFloor::F1});
	}

	if (X < MainCourt.X0 && Z < BaileyWingSeamZ && BaileyGroundContains(X, Z))
	{
		Out.Add(FSupport{BaileyGroundY, EFloor::F1});
	}

	if (InRect(StepRamp, X, Z))
	{
		Out.Add(FSupport{RampY(StepRamp, true, 0.0, RaisedY, X, Z), EFloor::F1});
	}

	for (int32 StairIndex = 0; StairIndex < ArrayCount(StairInfos); ++StairIndex)
	{
		const FStairInfo& Stair = StairInfos[StairIndex];
		for (const FStairRun& Run : StairRuns)
		{
			if (Run.StairIndex != StairIndex || !InRect(Run.Rect, X, Z))
			{
				continue;
			}

			const double Y = RampY(Run.Rect, Run.bAxisX, Run.From, Run.To, X, Z);
			Out.Add(FSupport{Y, Y > Stair.MidY ? Stair.HighFloor : Stair.LowFloor});
		}

		for (const FStairLanding& Landing : StairLandings)
		{
			if (Landing.StairIndex == StairIndex && InRect(Landing.Rect, X, Z))
			{
				Out.Add(FSupport{Landing.Y, Landing.Y > Stair.MidY ? Stair.HighFloor : Stair.LowFloor});
			}
		}
	}

	return Out;
}

TOptional<FSupport> SupportY(const double X, const double Z, const double CurrentY)
{
	TOptional<FSupport> Best;
	for (const FSupport& Surface : SurfacesAt(X, Z))
	{
		if (Surface.Y > CurrentY + 0.5)
		{
			continue;
		}
		if (!Best.IsSet() || Surface.Y > Best.GetValue().Y)
		{
			Best = Surface;
		}
	}
	return Best;
}

double GroundY(const double X, const double Z)
{
	if (X >= 13.0 && Z >= 10.5 && Z <= 22.5)
	{
		return RaisedY;
	}
	if (X >= 11.4 && Z >= 11.0 && Z <= 22.0)
	{
		return RaisedY;
	}
	if (X >= 10.5 && X < 11.4 && Z >= 11.0 && Z <= 22.0)
	{
		return ((X - 10.5) / 0.9) * RaisedY;
	}
	return 0.0;
}

bool BaileyGroundContains(const double X, const double Z)
{
	if (Z < BaileyZMin || Z > BaileyWingSeamZ || X < BaileyMinX || X > BaileyMaxX)
	{
		return false;
	}
	return CrossSectionContains(BaileyOutline, ArrayCount(BaileyOutline), X, Z, 1e-8);
}

bool NorthGroundContains(const double X, const double Z)
{
	if (Z < NorthOpening.Z1 || Z > NorthLimit)
	{
		return false;
	}
	return CrossSectionContains(NorthOutline, ArrayCount(NorthOutline), X, Z, 0.0);
}

double NorthCeilingY(const double X, const double Z)
{
	if (Z < NorthArchZ0 || Z > NorthArchZ1)
	{
		return OpenCeiling;
	}

	for (const FArchProfile& Arch : NorthArches)
	{
		if (X <= Arch.X0 || X >= Arch.X1)
		{
			continue;
		}

		int32 Index = 0;
		while (Index < ArrayCount(Arch.Points) && Arch.Points[Index].X < X)
		{
			++Index;
		}
		if (Index <= 0 || Index >= ArrayCount(Arch.Points))
		{
			return OpenCeiling;
		}

		const FPoint2& A = Arch.Points[Index - 1];
		const FPoint2& B = Arch.Points[Index];
		return A.Z + (B.Z - A.Z) * (X - A.X) / (B.X - A.X);
	}

	return OpenCeiling;
}

double BaileyCeilingY(const double X, const double Z)
{
	if (X < BaileyPortalX0 || X > -8.4 || Z < BaileyPortalZ0 || Z > BaileyPortalZ1)
	{
		return OpenCeiling;
	}

	for (const FArchHead& Head : BaileyPortalHeads)
	{
		if (X <= Head.Rect.X1 && Z >= Head.Rect.Z0 && Z <= Head.Rect.Z1)
		{
			return Head.Bottom;
		}
	}
	return BaileyPortalBearing;
}

double CeilingY(const double X, const double Z, const EFloor Floor)
{
	if (Floor == EFloor::B1)
	{
		if (InRect(S1Shaft, X, Z))
		{
			return OpenCeiling;
		}
		if (InRect(S2Shaft, X, Z))
		{
			for (const FSlabSurface& Slab : DeckSlabs)
			{
				if (InRect(Slab.Rect, X, Z))
				{
					return Slab.Bottom;
				}
			}
			return 9.3;
		}
		for (const FSlabSurface& Ceiling : B1Ceilings)
		{
			if (InRect(Ceiling.Rect, X, Z))
			{
				return Ceiling.Bottom;
			}
		}
		return 0.15;
	}

	if (Floor == EFloor::F2)
	{
		if (InArea(GalleryArea, X, Z))
		{
			return 9.3;
		}
		return OpenCeiling;
	}

	const double NorthHead = NorthCeilingY(X, Z);
	if (std::isfinite(NorthHead))
	{
		return NorthHead;
	}
	if (InRect(NorthDeck, X, Z))
	{
		return NorthWalkBearing;
	}

	const double BaileyHead = BaileyCeilingY(X, Z);
	if (std::isfinite(BaileyHead))
	{
		return BaileyHead;
	}

	for (const FArchHead& Head : WestArchHeads)
	{
		if (InRect(Head.Rect, X, Z))
		{
			return Head.Bottom;
		}
	}

	const ERegion Region = RegionAt(X, Z);
	if (Region == ERegion::Gatehouse)
	{
		return 3.25;
	}
	if (Region == ERegion::Chapel)
	{
		return 9.3;
	}
	return OpenCeiling;
}

TArray<EFloor> FloorCandidates(const double X, const double Z)
{
	TArray<EFloor> Out;
	for (const FSupport& Surface : SurfacesAt(X, Z))
	{
		if (!Out.Contains(Surface.Floor))
		{
			Out.Add(Surface.Floor);
		}
	}
	return Out;
}

ERegion RegionAt(const double X, const double Z)
{
	if (Z < 0.25 && X > -3.5 && X < 3.5)
	{
		return ERegion::Gatehouse;
	}
	if (X >= 13.25 && Z >= 10.5 && Z <= 22.5)
	{
		return ERegion::Chapel;
	}
	if (X > 10.25 && Z >= 11.0 && Z <= 22.0)
	{
		return ERegion::Platform;
	}
	return ERegion::Courtyard;
}

ERegion RegionAt3(const double X, const double Z, const EFloor Floor)
{
	if (Floor == EFloor::B1)
	{
		if (InArea(CellarArea, X, Z))
		{
			return ERegion::Cellar;
		}
		if (InArea(PassageArea, X, Z))
		{
			return ERegion::Passage;
		}
		return ERegion::Store;
	}

	if (Floor == EFloor::F2)
	{
		if (InArea(GalleryArea, X, Z))
		{
			return ERegion::Gallery;
		}
		if (InArea(BridgeArea, X, Z))
		{
			return ERegion::Bridge;
		}
		return ERegion::Walk;
	}

	return RegionAt(X, Z);
}
} // namespace Ashen
