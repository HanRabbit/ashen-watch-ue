#include "AshYardSurfaceComponent.h"

#include "AshYardContactMask.inl"

namespace
{
	constexpr double CourtX0 = -10.5;
	constexpr double CourtZ0 = 0.0;
	constexpr double CourtX1 = 10.5;
	constexpr double CourtZ1 = 29.0;
	constexpr double MudTread = 0.40;

	double SmoothStep(const double A, const double B, const double X)
	{
		const double T = FMath::Clamp((X - A) / (B - A), 0.0, 1.0);
		return T * T * (3.0 - 2.0 * T);
	}

	double RaggedEdge(const double X, const double Z)
	{
		return 0.080 * FMath::Sin(X * 3.2 + Z * 2.4)
			+ 0.047 * FMath::Sin(X * 8.9 - Z * 3.7)
			+ 0.026 * FMath::Cos(Z * 11.8 + X * 7.9);
	}

	double YardMudCoverage(const double X, const double Z)
	{
		if (X > 0.84 && X < 6.15 && Z > 1.02 && Z < 7.1)
		{
			const double U = X - 2.9;
			const double V = Z - 3.8;
			const double Rim = FMath::Sqrt(FMath::Square((U * 0.928 - V * 0.372) / 1.78)
				+ FMath::Square((U * 0.372 + V * 0.928) / 2.62));
			const double Fringe = SmoothStep(0.84, 1.33, X) * SmoothStep(1.02, 1.6, Z);
			return Fringe * (1.0 - SmoothStep(0.49, 1.03, Rim + RaggedEdge(X, Z)));
		}

		if (X > -8.9 && X < -1.02 && Z > 5.9 && Z < 11.07)
		{
			const double Dx = X + 3.76;
			const double Centre = 8.90 - 0.050 * Dx + 0.085 * FMath::Sin(Dx * 1.15)
				- 0.65 * SmoothStep(0.1, 4.7, -Dx);
			const double V = Z - Centre;
			const double Rim = FMath::Sqrt(FMath::Square((X + 4.66) / 3.88)
				+ FMath::Square((V + 0.16) / 1.70));
			const double BrokenFlags = SmoothStep(-3.3, -3.0, X) * SmoothStep(9.76, 10.0, Z);
			return (1.0 - SmoothStep(0.55, 1.06, Rim + RaggedEdge(X, Z)))
				* (1.0 - SmoothStep(-1.8, -1.02, X)) * (1.0 - BrokenFlags);
		}

		if (X > -8.7 && X < -4.9 && Z > 23.2 && Z < 28.52)
		{
			const double T = FMath::Clamp((Z - 23.8) / (27.94 - 23.8), 0.0, 1.0);
			const double AroundBarrel = 0.18 * SmoothStep(26.83, 27.35, Z)
				* (1.0 - SmoothStep(27.37, 27.80, Z));
			const double Centre = -5.74 + (-7.16 + 5.74) * T
				+ 0.24 * FMath::Sin(T * PI * 2.0) + AroundBarrel;
			const double Spread = 1.32 - 0.59 * T;
			const double D = FMath::Abs(X - Centre);
			const double Taper = SmoothStep(23.25, 24.42, Z) * (1.0 - SmoothStep(28.10, 28.48, Z));
			const double BrokenFlags = SmoothStep(-5.92, -5.65, X) * SmoothStep(23.9, 24.15, Z)
				* (1.0 - SmoothStep(25.4, 25.66, Z));
			return Taper * (1.0 - BrokenFlags)
				* (1.0 - SmoothStep(0.47, 1.04, D / Spread + RaggedEdge(X, Z)));
		}
		return 0.0;
	}
}

UAshYardSurfaceComponent::UAshYardSurfaceComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetMobility(EComponentMobility::Movable);
}

bool UAshYardSurfaceComponent::IsMud(const FVector& WorldLocation) const
{
	if (WorldLocation.ContainsNaN())
	{
		return false;
	}
	if (bConstrainToOneFloor
		&& (WorldLocation.Z < OneFloorHeightRangeCm.X || WorldLocation.Z > OneFloorHeightRangeCm.Y))
	{
		return false;
	}
	const FVector Sim = WorldToSimulation(WorldLocation);
	return IsMudAtSimulation(static_cast<float>(Sim.X), static_cast<float>(Sim.Y));
}

bool UAshYardSurfaceComponent::IsMudAtSimulation(const float SimX, const float SimZ)
{
	if (!FMath::IsFinite(SimX) || !FMath::IsFinite(SimZ))
	{
		return false;
	}
	return YardMudCoverage(SimX, SimZ) >= MudTread && SampleContactMask(SimX, SimZ);
}

bool UAshYardSurfaceComponent::IsMudAtWorld(const FVector& WorldLocation)
{
	if (!WorldLocation.ContainsNaN())
	{
		const FVector Sim = WorldToSimulation(WorldLocation);
		return Sim.Z >= -0.15 && Sim.Z <= 0.35 && IsMudAtSimulation(static_cast<float>(Sim.X), static_cast<float>(Sim.Y));
	}
	return false;
}

float UAshYardSurfaceComponent::GetMudCoverageAtSimulation(const float SimX, const float SimZ)
{
	if (!FMath::IsFinite(SimX) || !FMath::IsFinite(SimZ))
	{
		return 0.0f;
	}
	return static_cast<float>(YardMudCoverage(SimX, SimZ));
}

FVector UAshYardSurfaceComponent::SimulationToWorld(const float SimX, const float SimZ, const float SimHeightMetres)
{
	return FVector(SimX * 100.0f, -SimZ * 100.0f, SimHeightMetres * 100.0f);
}

FVector UAshYardSurfaceComponent::WorldToSimulation(const FVector& WorldLocation)
{
	return FVector(WorldLocation.X / 100.0, -WorldLocation.Y / 100.0, WorldLocation.Z / 100.0);
}

bool UAshYardSurfaceComponent::SampleContactMask(const double SimX, const double SimZ)
{
	if (SimX < AshYardContactMask::MinX || SimX > AshYardContactMask::MaxX
		|| SimZ < AshYardContactMask::MinZ || SimZ > AshYardContactMask::MaxZ)
	{
		return false;
	}

	const int32 IX = FMath::Clamp(
		FMath::FloorToInt((SimX - AshYardContactMask::MinX)
			/ (AshYardContactMask::MaxX - AshYardContactMask::MinX) * AshYardContactMask::Width),
		0, AshYardContactMask::Width - 1);
	const int32 IZ = FMath::Clamp(
		FMath::FloorToInt((SimZ - AshYardContactMask::MinZ)
			/ (AshYardContactMask::MaxZ - AshYardContactMask::MinZ) * AshYardContactMask::Height),
		0, AshYardContactMask::Height - 1);
	const int32 BitIndex = IZ * AshYardContactMask::Width + IX;
	return (AshYardContactMask::Bits[BitIndex >> 3] & (1u << (BitIndex & 7))) != 0;
}
