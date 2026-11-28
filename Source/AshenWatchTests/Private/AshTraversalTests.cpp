#include "AshTraversal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshWalkReplay, "Ashen.Walk.OriginalReplay", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAshWalkReplay::RunTest(const FString&)
{
    using namespace Ashen;
    struct FCase { const TCHAR* Name; FWalker Start, End; double Yaw,F,S; bool Sprint; int Doors,N; };
    static const FCase Cases[] = {
#include "AshWalkOracle.inl"
    };
    for (const FCase& C : Cases)
    {
        FWalker P = C.Start; FDoors Doors{bool(C.Doors&1),bool(C.Doors&2),bool(C.Doors&4)};
        for (int I=0;I<C.N;++I) StepWalk(P,Doors,C.F,C.S,C.Yaw,C.Sprint);
        if (!FMath::IsNearlyEqual(P.X,C.End.X,1e-8) || !FMath::IsNearlyEqual(P.Y,C.End.Y,1e-8) ||
            !FMath::IsNearlyEqual(P.Z,C.End.Z,1e-8) || P.Floor!=C.End.Floor)
            AddError(FString::Printf(TEXT("%s: got (%.9f %.9f %.9f)/%d, expected (%.9f %.9f %.9f)/%d"),C.Name,P.X,P.Y,P.Z,int(P.Floor),C.End.X,C.End.Y,C.End.Z,int(C.End.Floor)));
    }
    return !HasAnyErrors();
}
#endif
