#include "AshLevel.h"

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include <cmath>
#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
constexpr double LevelTolerance = 1e-10;
constexpr int32 InvalidFloorCode = -1;
constexpr double SupportCurrentYs[] = {-3.25, -2.5, -1.5, -1.0, -0.5, 0.0, 0.45, 0.95, 2.0, 4.0, 10.0};
constexpr int32 SupportCurrentYCount = UE_ARRAY_COUNT(SupportCurrentYs);

bool NearlyEqual(const double A, const double B, const double Tolerance = LevelTolerance)
{
	if (std::isinf(A) || std::isinf(B))
	{
		return A == B;
	}
	return std::abs(A - B) <= Tolerance;
}

TOptional<Ashen::EFloor> DecodeFloor(const int32 Code)
{
	switch (Code)
	{
	case 0:
		return Ashen::EFloor::B1;
	case 1:
		return Ashen::EFloor::F1;
	case 2:
		return Ashen::EFloor::F2;
	default:
		return {};
	}
}

int32 EncodeFloor(const Ashen::EFloor Floor)
{
	switch (Floor)
	{
	case Ashen::EFloor::B1:
		return 0;
	case Ashen::EFloor::F1:
		return 1;
	case Ashen::EFloor::F2:
		return 2;
	}
	return InvalidFloorCode;
}

TOptional<Ashen::ERegion> DecodeRegion(const int32 Code)
{
	switch (Code)
	{
	case 0:
		return Ashen::ERegion::Gatehouse;
	case 1:
		return Ashen::ERegion::Courtyard;
	case 2:
		return Ashen::ERegion::Platform;
	case 3:
		return Ashen::ERegion::Chapel;
	case 4:
		return Ashen::ERegion::Cellar;
	case 5:
		return Ashen::ERegion::Passage;
	case 6:
		return Ashen::ERegion::Store;
	case 7:
		return Ashen::ERegion::Walk;
	case 8:
		return Ashen::ERegion::Bridge;
	case 9:
		return Ashen::ERegion::Gallery;
	default:
		return {};
	}
}

FString FloorLabel(const TOptional<Ashen::EFloor> Floor)
{
	if (!Floor.IsSet())
	{
		return TEXT("none");
	}
	switch (Floor.GetValue())
	{
	case Ashen::EFloor::B1:
		return TEXT("B1");
	case Ashen::EFloor::F1:
		return TEXT("1F");
	case Ashen::EFloor::F2:
		return TEXT("2F");
	}
	return TEXT("invalid");
}

bool ParseSupportPair(const TArray<FString>& Tokens, int32& Cursor, int32& OutFloor, double& OutY)
{
	if (Cursor + 1 >= Tokens.Num())
	{
		return false;
	}
	OutFloor = FCString::Atoi(*Tokens[Cursor++]);
	OutY = FCString::Atod(*Tokens[Cursor++]);
	return true;
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenLevelOriginalParityTest,
	"AshenSim.Level.OriginalDenseParity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshenLevelOriginalParityTest::RunTest(const FString& Parameters)
{
	const FString GoldenPath = FPaths::Combine(FPaths::ProjectDir(), TEXT("Tools/sim/level-golden.tsv"));
	FString GoldenText;
	if (!FFileHelper::LoadFileToString(GoldenText, *GoldenPath))
	{
		AddError(FString::Printf(TEXT("Unable to load original level oracle: %s"), *GoldenPath));
		return false;
	}

	TArray<FString> Lines;
	GoldenText.ParseIntoArrayLines(Lines, true);
	int32 ComparedRows = 0;
	int32 ErrorCount = 0;
	constexpr int32 MaxReportedErrors = 20;

	for (const FString& RawLine : Lines)
	{
		const FString Line = RawLine.TrimStartAndEnd();
		if (Line.IsEmpty() || Line.StartsWith(TEXT("#")))
		{
			continue;
		}

		TArray<FString> Tokens;
		Line.ParseIntoArrayWS(Tokens);
		int32 Cursor = 0;
		auto ReadDouble = [&Tokens, &Cursor](double& Out) -> bool
		{
			if (Cursor >= Tokens.Num())
			{
				return false;
			}
			Out = FCString::Atod(*Tokens[Cursor++]);
			return true;
		};
		auto ReadInt = [&Tokens, &Cursor](int32& Out) -> bool
		{
			if (Cursor >= Tokens.Num())
			{
				return false;
			}
			Out = FCString::Atoi(*Tokens[Cursor++]);
			return true;
		};
		auto ReadCeiling = [&Tokens, &Cursor](double& Out) -> bool
		{
			if (Cursor >= Tokens.Num())
			{
				return false;
			}
			const FString& Token = Tokens[Cursor++];
			if (Token == TEXT("inf"))
			{
				Out = std::numeric_limits<double>::infinity();
			}
			else if (Token == TEXT("-inf"))
			{
				Out = -std::numeric_limits<double>::infinity();
			}
			else
			{
				Out = FCString::Atod(*Token);
			}
			return true;
		};

		double X = 0.0;
		double Z = 0.0;
		int32 SurfaceCount = 0;
		if (!ReadDouble(X) || !ReadDouble(Z) || !ReadInt(SurfaceCount) || SurfaceCount < 0)
		{
			AddError(FString::Printf(TEXT("Malformed oracle row: %s"), *Line));
			return false;
		}

		TArray<Ashen::FSupport> ExpectedSurfaces;
		ExpectedSurfaces.Reserve(SurfaceCount);
		bool bRowValid = true;
		for (int32 Index = 0; Index < SurfaceCount && bRowValid; ++Index)
		{
			int32 FloorCode = InvalidFloorCode;
			double Y = 0.0;
			bRowValid = ParseSupportPair(Tokens, Cursor, FloorCode, Y);
			const TOptional<Ashen::EFloor> Floor = DecodeFloor(FloorCode);
			if (!bRowValid || !Floor.IsSet())
			{
				bRowValid = false;
				break;
			}
			ExpectedSurfaces.Add(Ashen::FSupport{Y, Floor.GetValue()});
		}

		TArray<int32> ExpectedSupportFloors;
		TArray<double> ExpectedSupportYs;
		for (int32 Index = 0; Index < SupportCurrentYCount && bRowValid; ++Index)
		{
			int32 FloorCode = InvalidFloorCode;
			double Y = 0.0;
			bRowValid = ParseSupportPair(Tokens, Cursor, FloorCode, Y);
			ExpectedSupportFloors.Add(FloorCode);
			ExpectedSupportYs.Add(Y);
		}

		double ExpectedGround = 0.0;
		double ExpectedCeilingB1 = 0.0;
		double ExpectedCeilingF1 = 0.0;
		double ExpectedCeilingF2 = 0.0;
		bRowValid = bRowValid
			&& ReadDouble(ExpectedGround)
			&& ReadCeiling(ExpectedCeilingB1)
			&& ReadCeiling(ExpectedCeilingF1)
			&& ReadCeiling(ExpectedCeilingF2);

		int32 RegionAtCode = -1;
		int32 RegionB1Code = -1;
		int32 RegionF1Code = -1;
		int32 RegionF2Code = -1;
		bRowValid = bRowValid
			&& ReadInt(RegionAtCode)
			&& ReadInt(RegionB1Code)
			&& ReadInt(RegionF1Code)
			&& ReadInt(RegionF2Code);

		int32 CandidateCount = 0;
		TArray<int32> ExpectedCandidates;
		bRowValid = bRowValid && ReadInt(CandidateCount) && CandidateCount >= 0;
		for (int32 Index = 0; Index < CandidateCount && bRowValid; ++Index)
		{
			int32 FloorCode = InvalidFloorCode;
			bRowValid = ReadInt(FloorCode);
			ExpectedCandidates.Add(FloorCode);
		}

		if (!bRowValid || Cursor != Tokens.Num())
		{
			AddError(FString::Printf(TEXT("Malformed oracle row: %s"), *Line));
			return false;
		}

		const TArray<Ashen::FSupport> ActualSurfaces = Ashen::SurfacesAt(X, Z);
		bool bPointMatches = ActualSurfaces.Num() == ExpectedSurfaces.Num();
		if (bPointMatches)
		{
			for (int32 Index = 0; Index < ActualSurfaces.Num(); ++Index)
			{
				if (ActualSurfaces[Index].Floor != ExpectedSurfaces[Index].Floor
					|| !NearlyEqual(ActualSurfaces[Index].Y, ExpectedSurfaces[Index].Y))
				{
					bPointMatches = false;
					break;
				}
			}
		}

		TArray<FString> Mismatches;
		if (!bPointMatches)
		{
			Mismatches.Add(TEXT("surfaces"));
		}

		for (int32 Index = 0; Index < SupportCurrentYCount && bPointMatches; ++Index)
		{
			const TOptional<Ashen::FSupport> Actual = Ashen::SupportY(X, Z, SupportCurrentYs[Index]);
			const TOptional<Ashen::EFloor> ExpectedFloor = DecodeFloor(ExpectedSupportFloors[Index]);
			const bool bExpectedSet = ExpectedFloor.IsSet();
			if (Actual.IsSet() != bExpectedSet)
			{
				bPointMatches = false;
				Mismatches.Add(FString::Printf(TEXT("supportY(%g)"), SupportCurrentYs[Index]));
			}
			else if (Actual.IsSet()
				&& (Actual.GetValue().Floor != ExpectedFloor.GetValue()
					|| !NearlyEqual(Actual.GetValue().Y, ExpectedSupportYs[Index])))
			{
				bPointMatches = false;
				Mismatches.Add(FString::Printf(TEXT("supportY(%g)"), SupportCurrentYs[Index]));
			}
		}

		if (bPointMatches && !NearlyEqual(Ashen::GroundY(X, Z), ExpectedGround))
		{
			bPointMatches = false;
			Mismatches.Add(TEXT("groundY"));
		}
		if (bPointMatches && !NearlyEqual(Ashen::CeilingY(X, Z, Ashen::EFloor::B1), ExpectedCeilingB1))
		{
			bPointMatches = false;
			Mismatches.Add(TEXT("ceilingY(B1)"));
		}
		if (bPointMatches && !NearlyEqual(Ashen::CeilingY(X, Z, Ashen::EFloor::F1), ExpectedCeilingF1))
		{
			bPointMatches = false;
			Mismatches.Add(TEXT("ceilingY(1F)"));
		}
		if (bPointMatches && !NearlyEqual(Ashen::CeilingY(X, Z, Ashen::EFloor::F2), ExpectedCeilingF2))
		{
			bPointMatches = false;
			Mismatches.Add(TEXT("ceilingY(2F)"));
		}

		const TOptional<Ashen::ERegion> ExpectedRegionAt = DecodeRegion(RegionAtCode);
		const TOptional<Ashen::ERegion> ExpectedRegionB1 = DecodeRegion(RegionB1Code);
		const TOptional<Ashen::ERegion> ExpectedRegionF1 = DecodeRegion(RegionF1Code);
		const TOptional<Ashen::ERegion> ExpectedRegionF2 = DecodeRegion(RegionF2Code);
		if (bPointMatches && (!ExpectedRegionAt.IsSet() || Ashen::RegionAt(X, Z) != ExpectedRegionAt.GetValue()))
		{
			bPointMatches = false;
			Mismatches.Add(TEXT("regionAt"));
		}
		if (bPointMatches && (!ExpectedRegionB1.IsSet() || Ashen::RegionAt3(X, Z, Ashen::EFloor::B1) != ExpectedRegionB1.GetValue()))
		{
			bPointMatches = false;
			Mismatches.Add(TEXT("regionAt3(B1)"));
		}
		if (bPointMatches && (!ExpectedRegionF1.IsSet() || Ashen::RegionAt3(X, Z, Ashen::EFloor::F1) != ExpectedRegionF1.GetValue()))
		{
			bPointMatches = false;
			Mismatches.Add(TEXT("regionAt3(1F)"));
		}
		if (bPointMatches && (!ExpectedRegionF2.IsSet() || Ashen::RegionAt3(X, Z, Ashen::EFloor::F2) != ExpectedRegionF2.GetValue()))
		{
			bPointMatches = false;
			Mismatches.Add(TEXT("regionAt3(2F)"));
		}

		const TArray<Ashen::EFloor> ActualCandidates = Ashen::FloorCandidates(X, Z);
		if (bPointMatches && ActualCandidates.Num() != ExpectedCandidates.Num())
		{
			bPointMatches = false;
			Mismatches.Add(TEXT("floorCandidates"));
		}
		else if (bPointMatches)
		{
			for (int32 Index = 0; Index < ActualCandidates.Num(); ++Index)
			{
				if (EncodeFloor(ActualCandidates[Index]) != ExpectedCandidates[Index])
				{
					bPointMatches = false;
					Mismatches.Add(TEXT("floorCandidates"));
					break;
				}
			}
		}

		if (!bPointMatches)
		{
			++ErrorCount;
			if (ErrorCount <= MaxReportedErrors)
			{
				FString ActualSummary;
				for (const Ashen::FSupport& Surface : ActualSurfaces)
				{
					ActualSummary += FString::Printf(TEXT("[%s %g]"), *FloorLabel(Surface.Floor), Surface.Y);
				}
				AddError(FString::Printf(
					TEXT("Level oracle mismatch at (%.9g, %.9g): %s; surfaces=%s"),
					X, Z, *FString::Join(Mismatches, TEXT(",")), *ActualSummary));
			}
		}
		++ComparedRows;
	}

	if (ComparedRows < 15000)
	{
		AddError(FString::Printf(TEXT("Dense oracle lost coverage: only %d rows"), ComparedRows));
	}
	if (ErrorCount > MaxReportedErrors)
	{
		AddError(FString::Printf(TEXT("%d additional level oracle mismatches"), ErrorCount - MaxReportedErrors));
	}
	if (ErrorCount == 0)
	{
		AddInfo(FString::Printf(TEXT("Matched %d dense TS/C++ level samples"), ComparedRows));
	}
	return ErrorCount == 0 && ComparedRows >= 15000;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshenLevelAnchorsTest,
	"AshenSim.Level.OriginalAnchors",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshenLevelAnchorsTest::RunTest(const FString& Parameters)
{
	const TOptional<Ashen::FSupport> ShaftSupport = Ashen::SupportY(7.0, 9.9, 0.0);
	TestTrue(TEXT("S1 shaft has a support"), ShaftSupport.IsSet());
	if (ShaftSupport.IsSet())
	{
		TestTrue(TEXT("S1 shaft drops below 1F"), ShaftSupport.GetValue().Y < 0.0);
		TestTrue(TEXT("S1 shaft is classified 1F"), ShaftSupport.GetValue().Floor == Ashen::EFloor::F1);
	}

	const TOptional<Ashen::FSupport> S4Upper = Ashen::SupportY(26.0, 21.15, 4.0);
	TestTrue(TEXT("S4 upper support exists"), S4Upper.IsSet());
	if (S4Upper.IsSet())
	{
		TestTrue(TEXT("S4 upper Y matches the pitch"), NearlyEqual(S4Upper.GetValue().Y, 2.9425531914893623));
		TestTrue(TEXT("S4 upper is 2F"), S4Upper.GetValue().Floor == Ashen::EFloor::F2);
	}

	const TOptional<Ashen::FSupport> S4Lower = Ashen::SupportY(26.0, 21.15, 0.45);
	TestTrue(TEXT("S4 lower support exists"), S4Lower.IsSet());
	if (S4Lower.IsSet())
	{
		TestTrue(TEXT("S4 lower settles on chapel floor"), NearlyEqual(S4Lower.GetValue().Y, 0.45));
		TestTrue(TEXT("S4 lower is 1F"), S4Lower.GetValue().Floor == Ashen::EFloor::F1);
	}

	const TArray<Ashen::FSupport> CellarSurfaces = Ashen::SurfacesAt(5.5, 13.0);
	TestEqual(TEXT("cellar has ground and B1 surfaces"), CellarSurfaces.Num(), 2);
	if (CellarSurfaces.Num() == 2)
	{
		TestTrue(TEXT("ground surface comes first"), CellarSurfaces[0].Floor == Ashen::EFloor::F1);
		TestTrue(TEXT("ground surface is at y=0"), NearlyEqual(CellarSurfaces[0].Y, 0.0));
		TestTrue(TEXT("B1 surface comes second"), CellarSurfaces[1].Floor == Ashen::EFloor::B1);
		TestTrue(TEXT("B1 surface is at y=-3"), NearlyEqual(CellarSurfaces[1].Y, -3.0));
	}

	TestTrue(TEXT("B1 chamber ceiling"), NearlyEqual(Ashen::CeilingY(5.5, 13.0, Ashen::EFloor::B1), -0.75));
	TestTrue(TEXT("B1 passage ceiling"), NearlyEqual(Ashen::CeilingY(12.0, 10.3, Ashen::EFloor::B1), -0.95));
	TestTrue(TEXT("S1 ceiling is open"), std::isinf(Ashen::CeilingY(7.0, 9.9, Ashen::EFloor::B1)));
	TestTrue(TEXT("2F walk is open"), std::isinf(Ashen::CeilingY(9.2, 12.0, Ashen::EFloor::F2)));
	TestTrue(TEXT("Bailey portal crown"), NearlyEqual(Ashen::CeilingY(-10.9, 6.88, Ashen::EFloor::F1), 3.42));
	TestTrue(TEXT("Bailey portal low corbel"), NearlyEqual(Ashen::CeilingY(-10.9, 4.79, Ashen::EFloor::F1), 2.38));
	TestTrue(TEXT("Bailey bearing outside the carved head"), NearlyEqual(Ashen::CeilingY(-9.2, 8.4, Ashen::EFloor::F1), 3.7));
	TestTrue(TEXT("North arch crown"), NearlyEqual(Ashen::CeilingY(0.01, 28.6, Ashen::EFloor::F1), 3.34, 1e-9));
	TestTrue(TEXT("West arch south mouth"), NearlyEqual(Ashen::CeilingY(-10.25, 11.85, Ashen::EFloor::F1), 3.5));
	TestTrue(TEXT("West arch corbel"), NearlyEqual(Ashen::CeilingY(-10.25, 10.32, Ashen::EFloor::F1), 2.46));

	TestTrue(TEXT("Bailey polygon inside"), Ashen::BaileyGroundContains(-18.8, 4.61));
	TestTrue(TEXT("Bailey polygon outside"), !Ashen::BaileyGroundContains(-19.04, 4.61));
	TestTrue(TEXT("North polygon inside"), Ashen::NorthGroundContains(-4.2, 32.5));
	TestTrue(TEXT("North polygon outside"), !Ashen::NorthGroundContains(-5.25, 33.0));

	const TArray<Ashen::EFloor> BaileyFloors = Ashen::FloorCandidates(-17.07, 4.68);
	TestEqual(TEXT("Bailey is 1F only"), BaileyFloors.Num(), 1);
	if (BaileyFloors.Num() == 1)
	{
		TestTrue(TEXT("Bailey floor is 1F"), BaileyFloors[0] == Ashen::EFloor::F1);
	}

	TestTrue(TEXT("gatehouse region"), Ashen::RegionAt(0.0, -5.0) == Ashen::ERegion::Gatehouse);
	TestTrue(TEXT("chapel region"), Ashen::RegionAt(20.0, 16.0) == Ashen::ERegion::Chapel);
	TestTrue(TEXT("platform region"), Ashen::RegionAt(11.0, 16.0) == Ashen::ERegion::Platform);
	TestTrue(TEXT("cellar region"), Ashen::RegionAt3(5.5, 13.0, Ashen::EFloor::B1) == Ashen::ERegion::Cellar);
	TestTrue(TEXT("passage region"), Ashen::RegionAt3(12.0, 10.3, Ashen::EFloor::B1) == Ashen::ERegion::Passage);
	TestTrue(TEXT("store fallback"), Ashen::RegionAt3(-20.0, -20.0, Ashen::EFloor::B1) == Ashen::ERegion::Store);
	TestTrue(TEXT("gallery region"), Ashen::RegionAt3(20.0, 21.0, Ashen::EFloor::F2) == Ashen::ERegion::Gallery);
	TestTrue(TEXT("bridge region"), Ashen::RegionAt3(9.0, 20.0, Ashen::EFloor::F2) == Ashen::ERegion::Bridge);
	TestTrue(TEXT("walk fallback"), Ashen::RegionAt3(9.2, 12.0, Ashen::EFloor::F2) == Ashen::ERegion::Walk);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
