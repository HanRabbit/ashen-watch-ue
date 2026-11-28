#include "AshCollision.h"
#include "AshCollisionData.inl"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <limits>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace
{
using Ashen::EDoorId;
using Ashen::FCollisionBox;
using Ashen::FDoors;
constexpr double Pi = 3.141592653589793238462643383279502884;

struct CameraCase
{
	double AX = 0.0;
	double AZ = 0.0;
	double AY = 0.0;
	double BX = 0.0;
	double BZ = 0.0;
	double BY = 0.0;
	FDoors Doors;
};

struct NamedCase
{
	std::string Label;
	CameraCase Case;
};

FDoors DoorState(int Mask)
{
	return FDoors{
		(Mask & 1) != 0,
		(Mask & 2) != 0,
		(Mask & 4) != 0,
	};
}

const char* DoorMaskText(int Mask)
{
	static const char* Text[8] = {"000", "100", "010", "001", "110", "011", "101", "111"};
	return Text[Mask & 7];
}

std::string FormatCase(const CameraCase& C)
{
	std::ostringstream Out;
	Out << std::setprecision(17)
		<< "A=(" << C.AX << "," << C.AY << "," << C.AZ << ") "
		<< "B=(" << C.BX << "," << C.BY << "," << C.BZ << ") "
		<< "doors=" << (C.Doors.Gatehouse ? 1 : 0)
		<< (C.Doors.Gate ? 1 : 0) << (C.Doors.ChapelFront ? 1 : 0);
	return Out.str();
}

bool ExactDouble(double A, double B)
{
	return std::memcmp(&A, &B, sizeof(double)) == 0;
}

// The exact pre-optimization implementation, kept local to this probe.
double BruteCameraClearT(const CameraCase& C)
{
	double Best = 1.0;
	const auto Test = [&](const FCollisionBox& Box)
	{
		const double T = Ashen::SegBox3T(C.AX, C.AY, C.AZ, C.BX, C.BY, C.BZ, Box);
		if (T == std::numeric_limits<double>::infinity() || T >= Best)
		{
			return;
		}
		Best = T;
	};
	for (const FCollisionBox& Source : Ashen::Detail::GWalls)
	{
		if (Source.Tag != nullptr && std::strcmp(Source.Tag, "parapet") == 0)
		{
			FCollisionBox CameraBox = Source;
			CameraBox.H += 0.85;
			Test(CameraBox);
		}
		else
		{
			Test(Source);
		}
	}
	for (const FCollisionBox& Box : Ashen::Detail::GB1FoundationBacking) Test(Box);
	for (const FCollisionBox& Box : Ashen::Detail::GProps)
	{
		if (Box.H > 1.2) Test(Box);
	}
	for (const FCollisionBox& Box : Ashen::Detail::GStairMass) Test(Box);
	for (const FCollisionBox& Box : Ashen::Detail::GSlabs) Test(Box);
	for (std::size_t Index = 0; Index < 3; ++Index)
	{
		const EDoorId Door = Index == 0 ? EDoorId::Gatehouse : Index == 1 ? EDoorId::Gate : EDoorId::ChapelFront;
		if (!Ashen::IsDoorOpen(C.Doors, Door)) Test(Ashen::Detail::GDoorBoxes[Index]);
	}
	return Best;
}

double OptimizedCameraClearT(const CameraCase& C)
{
	return Ashen::CameraClearT(C.AX, C.AZ, C.AY, C.BX, C.BZ, C.BY, C.Doors);
}

void Add(std::vector<NamedCase>& Out, std::string Label, const CameraCase& Case)
{
	Out.push_back({std::move(Label), Case});
}

void AddBoxBoundaryCases(std::vector<NamedCase>& Out, const FCollisionBox* Boxes, std::size_t Count, const char* Prefix, bool bPropsHeightFilter)
{
	const std::array<double, 5> YFractions = {-1e-9, 0.0, 0.25, 0.5, 1.0};
	for (std::size_t I = 0; I < Count; ++I)
	{
		const FCollisionBox& Box = Boxes[I];
		if (bPropsHeightFilter && Box.H <= 1.2) continue;
		if (!(Box.H > Box.Y0)) continue;
		const double CX = (Box.X0 + Box.X1) * 0.5;
		const double CZ = (Box.Z0 + Box.Z1) * 0.5;
		for (double F : YFractions)
		{
			const double Y = Box.Y0 + (Box.H - Box.Y0) * F;
			CameraCase C;
			C.AY = C.BY = Y;
			C.Doors = DoorState(7);
			C.AX = Box.X0 - 0.75; C.AZ = CZ; C.BX = Box.X1 + 0.75; C.BZ = CZ;
			Add(Out, std::string(Prefix) + " x", C);
			C.AX = CX; C.AZ = Box.Z0 - 0.75; C.BX = CX; C.BZ = Box.Z1 + 0.75;
			Add(Out, std::string(Prefix) + " z", C);
			C.AX = Box.X0 - 0.75; C.AZ = Box.Z0 - 0.75; C.BX = Box.X1 + 0.75; C.BZ = Box.Z1 + 0.75;
			Add(Out, std::string(Prefix) + " diagonal", C);
			C.AX = Box.X0; C.AZ = CZ; C.BX = Box.X1; C.BZ = CZ;
			Add(Out, std::string(Prefix) + " exact-edges", C);
		}
	}
}

void AddActualFans(std::vector<NamedCase>& Out)
{
	constexpr float PiF = 3.14159265358979323846f;
	const std::array<std::array<float, 2>, 14> Feet = {{
		{{0.0f, -5.5f}}, {{0.0f, -0.2f}}, {{0.0f, 0.25f}}, {{0.0f, 3.0f}},
		{{4.0f, 1.2f}}, {{9.5f, 9.9f}}, {{7.0f, 16.5f}}, {{13.25f, 16.5f}},
		{{24.0f, 21.2f}}, {{22.7f, 13.8f}}, {{-9.0f, 23.0f}}, {{-1.15f, -0.31f}},
		{{2.0f, 13.0f}}, {{15.0f, 20.0f}}
	}};
	const std::array<int, 8> DoorMasks = {0, 1, 2, 3, 4, 5, 6, 7};
	const std::array<float, 8> Yaws = {0.0f, PiF / 4.0f, PiF / 2.0f, 3.0f * PiF / 4.0f, PiF, 5.0f * PiF / 4.0f, 3.0f * PiF / 2.0f, 7.0f * PiF / 4.0f};
	for (const auto& Foot : Feet)
	{
		for (float Yaw : Yaws)
		{
			for (int Mask : DoorMasks)
			{
				const FDoors Doors = DoorState(Mask);
				for (int Side = -1; Side <= 1; Side += 2)
				{
					for (int K = 0; K <= 12; ++K)
					{
						const float Offset = (PiF / 180.0f) * 3.0f * static_cast<float>(K * Side);
						const float Direction = Yaw + PiF * 0.5f + Offset;
						const float AX = Foot[0]; const float AZ = Foot[1]; const float AY = 1.62f;
						CameraCase C;
						C.AX = AX; C.AZ = AZ; C.AY = AY;
						C.BX = static_cast<double>(AX + std::sin(Direction) * 1.08f);
						C.BZ = static_cast<double>(AZ + std::cos(Direction) * 1.08f);
						C.BY = AY;
						C.Doors = Doors;
						Add(Out, "side-fan", C);
					}
				}
				for (float Pitch : {-0.6f, -0.3f, 0.0f, 0.3f, 0.6f})
				{
					for (int Side = -1; Side <= 1; Side += 2)
					{
						for (int K = 0; K <= 12; ++K)
						{
							const float Offset = (PiF / 180.0f) * 3.0f * static_cast<float>(K * Side);
							const float Direction = Yaw + PiF + Offset;
							const float Horizontal = 3.4f * std::cos(Pitch);
							const float AX = Foot[0]; const float AZ = Foot[1]; const float AY = 1.62f;
							CameraCase C;
							C.AX = AX; C.AZ = AZ; C.AY = AY;
							C.BX = static_cast<double>(AX + std::sin(Direction) * Horizontal);
							C.BZ = static_cast<double>(AZ + std::cos(Direction) * Horizontal);
							C.BY = static_cast<double>(AY + 3.4f * std::sin(Pitch));
							C.Doors = Doors;
							Add(Out, "back-fan", C);
						}
					}
				}
			}
		}
	}
}

void AddRandomCases(std::vector<NamedCase>& Out, int Count)
{
	std::mt19937_64 Rng(0x8F3A9C2D51E4B607ULL);
	std::uniform_real_distribution<double> Position(-45.0, 45.0);
	std::uniform_real_distribution<double> Height(-4.0, 10.0);
	std::uniform_real_distribution<double> Direction(-Pi, Pi);
	std::uniform_real_distribution<double> Length(0.0, 16.0);
	std::uniform_int_distribution<int> DoorMask(0, 7);
	for (int I = 0; I < Count; ++I)
	{
		CameraCase C;
		C.AX = Position(Rng); C.AZ = Position(Rng); C.AY = Height(Rng);
		const double Dir = Direction(Rng);
		const double Len = Length(Rng);
		C.BX = C.AX + std::sin(Dir) * Len;
		C.BZ = C.AZ + std::cos(Dir) * Len;
		C.BY = Height(Rng);
		C.Doors = DoorState(DoorMask(Rng));
		if ((I % 13) == 0) C.BX = C.AX;
		if ((I % 17) == 0) C.BY = C.AY;
		if ((I % 31) == 0)
		{
			C.AX *= 3.0; C.BX *= 3.0; C.AZ *= 3.0; C.BZ *= 3.0;
		}
		Add(Out, "random", C);
	}
}

void AddDoorCases(std::vector<NamedCase>& Out)
{
	for (int Mask = 0; Mask < 8; ++Mask)
	{
		for (std::size_t I = 0; I < 3; ++I)
		{
			const FCollisionBox& Box = Ashen::Detail::GDoorBoxes[I];
			const double CX = (Box.X0 + Box.X1) * 0.5;
			const double CZ = (Box.Z0 + Box.Z1) * 0.5;
			for (double F : {0.0, 0.5, 1.0})
			{
				CameraCase C;
				C.AY = C.BY = Box.Y0 + (Box.H - Box.Y0) * F;
				C.Doors = DoorState(Mask);
				C.AX = Box.X0 - 0.8; C.AZ = CZ; C.BX = Box.X1 + 0.8; C.BZ = CZ;
				Add(Out, std::string("door ") + DoorMaskText(Mask), C);
				C.AX = CX; C.AZ = Box.Z0 - 0.8; C.BX = CX; C.BZ = Box.Z1 + 0.8;
				Add(Out, std::string("door ") + DoorMaskText(Mask), C);
			}
		}
	}
}

double Median(std::vector<double> Values)
{
	std::sort(Values.begin(), Values.end());
	const std::size_t Mid = Values.size() / 2;
	return Values.size() % 2 == 0 ? (Values[Mid - 1] + Values[Mid]) * 0.5 : Values[Mid];
}

template <typename Callable>
double MeasureSeconds(const std::vector<NamedCase>& Cases, Callable&& Function)
{
	const auto Start = std::chrono::steady_clock::now();
	double Sink = 0.0;
	for (const NamedCase& Item : Cases)
	{
		Sink += Function(Item.Case);
	}
	const auto End = std::chrono::steady_clock::now();
	volatile double Keep = Sink;
	(void)Keep;
	return std::chrono::duration<double>(End - Start).count();
}

void PrintTiming(const char* Name, const std::vector<double>& Seconds, std::size_t CaseCount)
{
	const double MedianSeconds = Median(Seconds);
	std::cout << "BENCH " << Name
		<< " median_ms=" << std::setprecision(9) << MedianSeconds * 1000.0
		<< " us_per_ray=" << std::setprecision(6) << (MedianSeconds * 1e6 / static_cast<double>(CaseCount))
		<< " rays=" << CaseCount << "\n";
}
}

int main()
{
	std::vector<NamedCase> Cases;
	Cases.reserve(70000);
	AddBoxBoundaryCases(Cases, Ashen::Detail::GWalls, std::size(Ashen::Detail::GWalls), "wall", false);
	AddBoxBoundaryCases(Cases, Ashen::Detail::GB1FoundationBacking, std::size(Ashen::Detail::GB1FoundationBacking), "b1", false);
	AddBoxBoundaryCases(Cases, Ashen::Detail::GProps, std::size(Ashen::Detail::GProps), "prop", true);
	AddBoxBoundaryCases(Cases, Ashen::Detail::GStairMass, std::size(Ashen::Detail::GStairMass), "stair", false);
	AddBoxBoundaryCases(Cases, Ashen::Detail::GSlabs, std::size(Ashen::Detail::GSlabs), "slab", false);
	AddDoorCases(Cases);
	AddActualFans(Cases);
	AddRandomCases(Cases, 20000);

	const auto ColdStart = std::chrono::steady_clock::now();
	volatile double ColdSink = OptimizedCameraClearT(Cases.front().Case);
	const auto ColdEnd = std::chrono::steady_clock::now();
	(void)ColdSink;
	std::cout << "COLD first_call_us="
		<< std::chrono::duration<double, std::micro>(ColdEnd - ColdStart).count() << "\n";

	std::size_t Mismatches = 0;
	for (const NamedCase& Item : Cases)
	{
		const double Old = BruteCameraClearT(Item.Case);
		const double New = OptimizedCameraClearT(Item.Case);
		if (!ExactDouble(Old, New))
		{
			++Mismatches;
			if (Mismatches <= 20)
			{
				std::cout << "MISMATCH " << Item.Label << "\n"
					<< "  " << FormatCase(Item.Case) << "\n"
					<< std::setprecision(17) << "  old=" << Old << " new=" << New << "\n";
			}
		}
	}
	std::cout << "ORACLE cases=" << Cases.size() << " bitwise_mismatches=" << Mismatches << "\n";
	if (Mismatches != 0)
	{
		return 1;
	}

	std::vector<NamedCase> BenchCases;
	BenchCases.reserve(15000);
	const std::size_t Stride = (std::max)(std::size_t(1), Cases.size() / 15000);
	for (std::size_t I = 0; I < Cases.size() && BenchCases.size() < 15000; I += Stride)
	{
		BenchCases.push_back(Cases[I]);
	}

	std::vector<double> OldTimes;
	std::vector<double> NewTimes;
	for (int Trial = 0; Trial < 7; ++Trial)
	{
		if ((Trial & 1) == 0)
		{
			OldTimes.push_back(MeasureSeconds(BenchCases, [](const CameraCase& C) { return BruteCameraClearT(C); }));
			NewTimes.push_back(MeasureSeconds(BenchCases, [](const CameraCase& C) { return OptimizedCameraClearT(C); }));
		}
		else
		{
			NewTimes.push_back(MeasureSeconds(BenchCases, [](const CameraCase& C) { return OptimizedCameraClearT(C); }));
			OldTimes.push_back(MeasureSeconds(BenchCases, [](const CameraCase& C) { return BruteCameraClearT(C); }));
		}
	}
	PrintTiming("brute", OldTimes, BenchCases.size());
	PrintTiming("bvh", NewTimes, BenchCases.size());
	const double OldMedian = Median(OldTimes);
	const double NewMedian = Median(NewTimes);
	std::cout << "BENCH speedup_x=" << std::setprecision(6) << OldMedian / NewMedian << "\n";

	std::vector<NamedCase> FanBench;
	FanBench.reserve(5000);
	std::size_t FanSeen = 0;
	for (const NamedCase& Item : Cases)
	{
		if (Item.Label == "side-fan" || Item.Label == "back-fan")
		{
			if ((FanSeen++ % 28) == 0) FanBench.push_back(Item);
		}
	}
	std::vector<double> FanOldTimes;
	std::vector<double> FanNewTimes;
	for (int Trial = 0; Trial < 5; ++Trial)
	{
		if ((Trial & 1) == 0)
		{
			FanOldTimes.push_back(MeasureSeconds(FanBench, [](const CameraCase& C) { return BruteCameraClearT(C); }));
			FanNewTimes.push_back(MeasureSeconds(FanBench, [](const CameraCase& C) { return OptimizedCameraClearT(C); }));
		}
		else
		{
			FanNewTimes.push_back(MeasureSeconds(FanBench, [](const CameraCase& C) { return OptimizedCameraClearT(C); }));
			FanOldTimes.push_back(MeasureSeconds(FanBench, [](const CameraCase& C) { return BruteCameraClearT(C); }));
		}
	}
	PrintTiming("fan_brute", FanOldTimes, FanBench.size());
	PrintTiming("fan_bvh", FanNewTimes, FanBench.size());
	std::cout << "BENCH_FAN speedup_x=" << std::setprecision(6)
		<< Median(FanOldTimes) / Median(FanNewTimes) << "\n";
	return 0;
}
