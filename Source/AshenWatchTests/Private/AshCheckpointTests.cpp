#include "AshCheckpoint.h"

#include "AshCollision.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
class FTempCheckpointFile
{
public:
    FTempCheckpointFile()
    {
        const FString Directory = FPaths::Combine(FPlatformProcess::UserTempDir(), TEXT("AshenWatchAutomation"));
        IFileManager::Get().MakeDirectory(*Directory, true);
        Path = FPaths::Combine(
            Directory,
            FString::Printf(TEXT("checkpoint-%s.json"), *FGuid::NewGuid().ToString(EGuidFormats::Digits)));
    }

    ~FTempCheckpointFile()
    {
        IFileManager::Get().Delete(*Path, false, true, true);
        IFileManager::Get().Delete(*(Path + TEXT(".tmp")), false, true, true);
    }

    bool Write(const FString& Text) const
    {
        return FFileHelper::SaveStringToFile(
            Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    }

    FString Read() const
    {
        FString Text;
        FFileHelper::LoadFileToString(Text, *Path);
        return Text;
    }

    FString Path;
};

bool NearlyEqual(const double A, const double B)
{
    return FMath::IsNearlyEqual(A, B, 1e-9);
}

AshCheckpoint::FSnapshot SampleSnapshot()
{
    AshCheckpoint::FSnapshot Snapshot;
    Snapshot.Phase = Ashen::EDayPhase::Dusk;
    Snapshot.Clock = 0.0;
    Snapshot.Total = 412.5;
    Snapshot.NightT = 123.5;
    Snapshot.SafeT = 7.5;
    Snapshot.Played = 456.5;
    Snapshot.HurtFlash = 0.8;

    Snapshot.Walker.X = 4.25;
    Snapshot.Walker.Y = 0.45;
    Snapshot.Walker.Z = 9.5;
    Snapshot.Walker.Floor = Ashen::EFloor::F1;
    Snapshot.Yaw = 1.25;
    Snapshot.Pitch = -0.2;
    Snapshot.Health = 77.0;
    Snapshot.Cold = 12.0;
    Snapshot.Moving = true;
    Snapshot.Sprinting = false;

    Snapshot.DuskWarned = true;
    Snapshot.Doors.Gatehouse = true;
    Snapshot.Doors.Gate = false;
    Snapshot.Doors.ChapelFront = true;
    Snapshot.HasLantern = true;
    Snapshot.LanternOn = false;
    Snapshot.LanternRaised = true;
    Snapshot.BoardRead = true;
    Snapshot.LanternOil = 222.0;

    Snapshot.Inv.Wood = 3;
    Snapshot.Inv.Iron = 2;
    Snapshot.Inv.Oil = 1;
    Snapshot.Inv.Meal = 1;
    Snapshot.Repairs.Lamp = true;
    Snapshot.Repairs.Gate = true;
    Snapshot.Repairs.Bolt = false;

    Snapshot.Taken.Shelf = true;
    Snapshot.Taken.Crate = false;
    Snapshot.Taken.Flask = true;
    Snapshot.Taken.Food = true;

    Snapshot.Hearth.Lit = true;
    Snapshot.Hearth.Burn = 37.0;
    Snapshot.Braziers.Chapel = 90.0;
    Snapshot.Braziers.Side = 0.0;
    Snapshot.LampBurn = 55.0;
    Snapshot.Bolted = true;

    Snapshot.HasClapper = true;
    Snapshot.ChestTaken = true;
    Snapshot.ReturnedBeforeDawn = true;
    Snapshot.Installed = true;
    Snapshot.Rung = true;
    Snapshot.ClapperAt = Ashen::EDayClapperAt::Night;
    Snapshot.RaiseHint = true;
    Snapshot.FailReason = TEXT("cold");

    Snapshot.WindChain.Active = true;
    Snapshot.WindChain.Seed = 123456u;
    Snapshot.WindChain.GustAt = 12.75;
    Snapshot.WindChain.Omen = true;
    Snapshot.WindChain.Hooked = true;
    Snapshot.WindChain.Hurt = false;
    Snapshot.WindChain.Night = AshCheckpoint::EWindResult::Pending;
    return Snapshot;
}

void CheckSnapshot(FAutomationTestBase& Test, const AshCheckpoint::FSnapshot& Actual, const AshCheckpoint::FSnapshot& Expected)
{
    Test.TestEqual(TEXT("phase"), static_cast<int32>(Actual.Phase), static_cast<int32>(Expected.Phase));
    Test.TestTrue(TEXT("clock"), NearlyEqual(Actual.Clock, Expected.Clock));
    Test.TestTrue(TEXT("total"), NearlyEqual(Actual.Total, Expected.Total));
    Test.TestTrue(TEXT("played"), NearlyEqual(Actual.Played, Expected.Played));
    Test.TestTrue(TEXT("nightT"), NearlyEqual(Actual.NightT, Expected.NightT));
    Test.TestTrue(TEXT("safeT"), NearlyEqual(Actual.SafeT, Expected.SafeT));
    Test.TestTrue(TEXT("hurtFlash"), NearlyEqual(Actual.HurtFlash, Expected.HurtFlash));

    Test.TestTrue(TEXT("walker x"), NearlyEqual(Actual.Walker.X, Expected.Walker.X));
    Test.TestTrue(TEXT("walker y"), NearlyEqual(Actual.Walker.Y, Expected.Walker.Y));
    Test.TestTrue(TEXT("walker z"), NearlyEqual(Actual.Walker.Z, Expected.Walker.Z));
    Test.TestEqual(TEXT("walker floor"), static_cast<int32>(Actual.Walker.Floor), static_cast<int32>(Expected.Walker.Floor));
    Test.TestTrue(TEXT("yaw"), NearlyEqual(Actual.Yaw, Expected.Yaw));
    Test.TestTrue(TEXT("pitch"), NearlyEqual(Actual.Pitch, Expected.Pitch));
    Test.TestTrue(TEXT("health"), NearlyEqual(Actual.Health, Expected.Health));
    Test.TestTrue(TEXT("cold"), NearlyEqual(Actual.Cold, Expected.Cold));
    Test.TestEqual(TEXT("moving"), Actual.Moving, Expected.Moving);
    Test.TestEqual(TEXT("sprinting"), Actual.Sprinting, Expected.Sprinting);

    Test.TestEqual(TEXT("dusk warned"), Actual.DuskWarned, Expected.DuskWarned);
    Test.TestEqual(TEXT("gatehouse door"), Actual.Doors.Gatehouse, Expected.Doors.Gatehouse);
    Test.TestEqual(TEXT("gate door"), Actual.Doors.Gate, Expected.Doors.Gate);
    Test.TestEqual(TEXT("chapel door"), Actual.Doors.ChapelFront, Expected.Doors.ChapelFront);
    Test.TestEqual(TEXT("has lantern"), Actual.HasLantern, Expected.HasLantern);
    Test.TestEqual(TEXT("lantern on"), Actual.LanternOn, Expected.LanternOn);
    Test.TestEqual(TEXT("lantern raised"), Actual.LanternRaised, Expected.LanternRaised);
    Test.TestEqual(TEXT("board read"), Actual.BoardRead, Expected.BoardRead);
    Test.TestTrue(TEXT("lantern oil"), NearlyEqual(Actual.LanternOil, Expected.LanternOil));

    Test.TestEqual(TEXT("wood"), Actual.Inv.Wood, Expected.Inv.Wood);
    Test.TestEqual(TEXT("iron"), Actual.Inv.Iron, Expected.Inv.Iron);
    Test.TestEqual(TEXT("oil"), Actual.Inv.Oil, Expected.Inv.Oil);
    Test.TestEqual(TEXT("meal"), Actual.Inv.Meal, Expected.Inv.Meal);
    Test.TestEqual(TEXT("lamp repair"), Actual.Repairs.Lamp, Expected.Repairs.Lamp);
    Test.TestEqual(TEXT("gate repair"), Actual.Repairs.Gate, Expected.Repairs.Gate);
    Test.TestEqual(TEXT("bolt repair"), Actual.Repairs.Bolt, Expected.Repairs.Bolt);
    Test.TestEqual(TEXT("shelf taken"), Actual.Taken.Shelf, Expected.Taken.Shelf);
    Test.TestEqual(TEXT("crate taken"), Actual.Taken.Crate, Expected.Taken.Crate);
    Test.TestEqual(TEXT("flask taken"), Actual.Taken.Flask, Expected.Taken.Flask);
    Test.TestEqual(TEXT("food taken"), Actual.Taken.Food, Expected.Taken.Food);
    Test.TestEqual(TEXT("chest taken"), Actual.ChestTaken, Expected.ChestTaken);

    Test.TestEqual(TEXT("hearth lit"), Actual.Hearth.Lit, Expected.Hearth.Lit);
    Test.TestTrue(TEXT("hearth burn"), NearlyEqual(Actual.Hearth.Burn, Expected.Hearth.Burn));
    Test.TestTrue(TEXT("chapel brazier"), NearlyEqual(Actual.Braziers.Chapel, Expected.Braziers.Chapel));
    Test.TestTrue(TEXT("side brazier"), NearlyEqual(Actual.Braziers.Side, Expected.Braziers.Side));
    Test.TestTrue(TEXT("lamp burn"), NearlyEqual(Actual.LampBurn, Expected.LampBurn));
    Test.TestEqual(TEXT("bolted"), Actual.Bolted, Expected.Bolted);

    Test.TestEqual(TEXT("has clapper"), Actual.HasClapper, Expected.HasClapper);
    Test.TestEqual(TEXT("returned before dawn"), Actual.ReturnedBeforeDawn, Expected.ReturnedBeforeDawn);
    Test.TestEqual(TEXT("installed"), Actual.Installed, Expected.Installed);
    Test.TestEqual(TEXT("rung"), Actual.Rung, Expected.Rung);
    Test.TestEqual(TEXT("clapper at"), static_cast<int32>(Actual.ClapperAt), static_cast<int32>(Expected.ClapperAt));
    Test.TestEqual(TEXT("raise hint"), Actual.RaiseHint, Expected.RaiseHint);
    Test.TestEqual(TEXT("fail reason"), Actual.FailReason, Expected.FailReason);

    Test.TestEqual(TEXT("wind active"), Actual.WindChain.Active, Expected.WindChain.Active);
    Test.TestEqual(TEXT("wind seed"), Actual.WindChain.Seed, Expected.WindChain.Seed);
    Test.TestTrue(TEXT("wind gust"), NearlyEqual(Actual.WindChain.GustAt, Expected.WindChain.GustAt));
    Test.TestEqual(TEXT("wind omen"), Actual.WindChain.Omen, Expected.WindChain.Omen);
    Test.TestEqual(TEXT("wind hooked"), Actual.WindChain.Hooked, Expected.WindChain.Hooked);
    Test.TestEqual(TEXT("wind hurt"), Actual.WindChain.Hurt, Expected.WindChain.Hurt);
    Test.TestEqual(
        TEXT("wind night"),
        static_cast<int32>(Actual.WindChain.Night),
        static_cast<int32>(Expected.WindChain.Night));
}

/** Complete dusk object with optional comma-separated extra fields. */
FString CompleteDuskJson(const FString& ExtraFields = FString())
{
    FString Json = FString(TEXT("{"))
        + TEXT("\"phase\":\"dusk\",\"clock\":0,\"total\":120,\"played\":120,\"duskWarned\":true,")
        + TEXT("\"player\":{\"x\":1.5,\"z\":8,\"y\":0.45,\"floor\":\"1F\",\"yaw\":0.5,\"pitch\":0,\"hp\":88,\"cold\":3,\"moving\":false,\"sprinting\":false},")
        + TEXT("\"inv\":{\"wood\":2,\"iron\":1,\"oil\":3,\"meal\":0,\"hasLantern\":true,\"hasClapper\":false},")
        + TEXT("\"lantern\":{\"oil\":210,\"on\":false,\"raised\":false},")
        + TEXT("\"repairs\":{\"lamp\":true,\"gate\":false,\"bolt\":false},")
        + TEXT("\"doors\":{\"gatehouse\":true,\"gate\":false,\"chapelFront\":false},")
        + TEXT("\"bolted\":false,\"lampBurn\":0,")
        + TEXT("\"braziers\":{\"chapel\":0,\"side\":0},")
        + TEXT("\"hearth\":{\"lit\":true,\"burn\":0},")
        + TEXT("\"taken\":{\"shelf\":true,\"crate\":false,\"flask\":false,\"food\":false,\"chest\":false},")
        + TEXT("\"quest\":{\"boardRead\":true,\"clapperAt\":null,\"returnedBeforeDawn\":false,\"installed\":false,\"rung\":false},")
        + TEXT("\"ghosts\":[],\"nightT\":0,\"safeT\":0,\"failReason\":\"\",\"hints\":{\"raise\":false},\"hurtFlash\":0");
    if (!ExtraFields.IsEmpty())
    {
        Json += TEXT(",");
        Json += ExtraFields;
    }
    Json += TEXT("}");
    return Json;
}

FString V2SaveJson()
{
    return FString(TEXT("{\"version\":2,\"savedAt\":\"\",\"retries\":1,\"completed\":false,\"dusk\":"))
        + TEXT("{\"phase\":\"dusk\",\"clock\":0,\"total\":99,\"played\":99,\"duskWarned\":true,")
        + TEXT("\"player\":{\"x\":2,\"z\":7,\"y\":null,\"floor\":\"\",\"hp\":55,\"yaw\":0,\"pitch\":0,\"cold\":0},")
        + TEXT("\"inv\":{\"wood\":1,\"iron\":1,\"oil\":1,\"meal\":0,\"hasLantern\":true},")
        + TEXT("\"lantern\":{\"oil\":100,\"on\":false,\"raised\":false},")
        + TEXT("\"repairs\":{\"lamp\":false,\"gate\":false,\"bolt\":false},")
        + TEXT("\"doors\":{\"gatehouse\":false,\"gate\":false,\"chapelFront\":false},")
        + TEXT("\"bolted\":false,\"lampBurn\":0,")
        + TEXT("\"braziers\":{\"chapel\":0,\"side\":0},")
        + TEXT("\"hearth\":{\"lit\":true,\"burn\":0},")
        + TEXT("\"taken\":{\"shelf\":false,\"crate\":false,\"flask\":false,\"food\":false,\"chest\":false},")
        + TEXT("\"quest\":{\"boardRead\":true,\"returnedBeforeDawn\":false,\"installed\":false,\"rung\":false},")
        + TEXT("\"ghosts\":[],\"nightT\":0,\"safeT\":0,\"failReason\":\"\",\"hints\":{\"raise\":false},\"hurtFlash\":0}}");
}

FString EarlyWindSaveJson()
{
    return FString(TEXT("{\"version\":3,\"savedAt\":\"\",\"retries\":0,\"completed\":false,\"dusk\":"))
        + CompleteDuskJson(TEXT("\"windChain\":{\"seed\":42,\"gustAt\":6.25,\"omen\":true,\"hooked\":true,\"night\":\"pending\",\"hurt\":false}"))
        + TEXT("}");
}

} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshDifficultyPersistenceTest, "AshenWatch.Checkpoint.WatchDifficulty",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAshDifficultyPersistenceTest::RunTest(const FString&)
{
    using namespace Ashen;
    FTempCheckpointFile File;
    AshCheckpoint::FStore Store(File.Path);
    FDayState Day = NewDayState();
    FWalker Walker = SampleSnapshot().Walker;
    for (const auto Choice : {EWatchDifficulty::Watchman, EWatchDifficulty::Keeper, EWatchDifficulty::LongNight})
    {
        Day.Difficulty = Choice;
        TestTrue(TEXT("save chosen watch"), Store.SaveDusk(AshCheckpoint::CaptureDusk(Day,Walker,0.,0.),0).bPersisted);
        AshCheckpoint::FStore Disk(File.Path);
        if (!TestTrue(TEXT("reload dusk"), Disk.Load().IsOk() && Disk.GetDuskCopy().IsSet())) return false;
        FDayState Restored = NewDayState(); FWalker Position; double Yaw,Pitch;
        AshCheckpoint::ApplyDusk(Disk.GetDuskCopy().GetValue(),Restored,Position,Yaw,Pitch);
        TestTrue(TEXT("difficulty survives capture, disk and restore"), Restored.Difficulty==Choice);
    }
    const FString Unknown = FString(TEXT("{\"version\":3,\"dusk\":")) + CompleteDuskJson(TEXT("\"watchDifficulty\":\"unknown\"")) + TEXT("}");
    for (const FString& Text : {V2SaveJson(), EarlyWindSaveJson(), Unknown})
    {
        File.Write(Text);
        AshCheckpoint::FStore Old(File.Path);
        TestTrue(TEXT("missing or unrecognised difficulty uses original balance"), Old.Load().IsOk()
            && Old.GetDuskCopy().IsSet() && Old.GetDuskCopy()->Difficulty==EWatchDifficulty::Watchman);
    }
    return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FAshCheckpointRoundTripTest,
    "AshenWatch.Checkpoint.RoundTrip",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshCheckpointRoundTripTest::RunTest(const FString& Parameters)
{
    (void)Parameters;
    FTempCheckpointFile File;
    AshCheckpoint::FStore Store(File.Path);
    TestEqual(TEXT("fresh load is none"), static_cast<int32>(Store.Load().Status), static_cast<int32>(AshCheckpoint::ELoadStatus::None));

    const AshCheckpoint::FSnapshot Expected = SampleSnapshot();
    const AshCheckpoint::FWriteResult Written = Store.SaveDusk(Expected, 2);
    TestTrue(TEXT("snapshot accepted"), Written.bAccepted);
    TestTrue(TEXT("snapshot persisted"), Written.bPersisted);
    TestTrue(TEXT("save file exists"), IFileManager::Get().FileExists(*File.Path));

    const FString Raw = File.Read();
    TestTrue(TEXT("writes current version"), Raw.Contains(TEXT("\"version\":3")));
    TestTrue(TEXT("writes TS dusk phase"), Raw.Contains(TEXT("\"phase\":\"dusk\"")));
    TestTrue(TEXT("writes position"), Raw.Contains(TEXT("\"x\":4.25")));
    TestTrue(TEXT("writes wind chain"), Raw.Contains(TEXT("\"windChain\":{\"active\":true")));
    TestTrue(TEXT("writes clapperAt"), Raw.Contains(TEXT("\"clapperAt\":\"night\"")));
    TestTrue(TEXT("writes played"), Raw.Contains(TEXT("\"played\":456.5")));

    AshCheckpoint::FStore Reloaded(File.Path);
    const AshCheckpoint::FLoadResult Loaded = Reloaded.Load();
    TestEqual(TEXT("reload ok"), static_cast<int32>(Loaded.Status), static_cast<int32>(AshCheckpoint::ELoadStatus::Ok));
    TestTrue(TEXT("snapshot present"), Reloaded.HasSnapshot());
    const AshCheckpoint::FEnvelope* Envelope = Reloaded.GetEnvelope();
    TestNotNull(TEXT("envelope present"), Envelope);
    if (Envelope)
    {
        TestEqual(TEXT("retry count"), Envelope->Retries, 2);
        TestFalse(TEXT("not completed"), Envelope->bCompleted);
        TestTrue(TEXT("dusk present"), Envelope->Dusk.IsSet());
        if (Envelope->Dusk.IsSet())
        {
            CheckSnapshot(*this, Envelope->Dusk.GetValue(), Expected);
        }
    }

    AshCheckpoint::FSnapshot Latest = Expected;
    Latest.Walker.X = 99.0;
    TestTrue(TEXT("second save accepted"), Store.SaveDusk(Latest, 3).bPersisted);
    AshCheckpoint::FStore LatestReloaded(File.Path);
    TestTrue(TEXT("latest save reloads"), LatestReloaded.Load().IsOk());
    const AshCheckpoint::FEnvelope* LatestEnvelope = LatestReloaded.GetEnvelope();
    TestNotNull(TEXT("latest envelope"), LatestEnvelope);
    if (LatestEnvelope && LatestEnvelope->Dusk.IsSet())
    {
        TestTrue(TEXT("only latest position remains"), NearlyEqual(LatestEnvelope->Dusk.GetValue().Walker.X, 99.0));
        TestEqual(TEXT("only latest retries remain"), LatestEnvelope->Retries, 3);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FAshCheckpointDuskOnlyTest,
    "AshenWatch.Checkpoint.DuskOnly",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshCheckpointDuskOnlyTest::RunTest(const FString& Parameters)
{
    (void)Parameters;
    FTempCheckpointFile File;
    AshCheckpoint::FStore Store(File.Path);
    AshCheckpoint::FSnapshot Snapshot = SampleSnapshot();
    Snapshot.Phase = Ashen::EDayPhase::Day;

    const AshCheckpoint::FWriteResult Result = Store.SaveDusk(Snapshot, 0);
    TestFalse(TEXT("non-dusk rejected"), Result.bAccepted);
    TestFalse(TEXT("non-dusk not persisted"), Result.bPersisted);
    TestFalse(TEXT("non-dusk file absent"), IFileManager::Get().FileExists(*File.Path));
    TestFalse(TEXT("store has no snapshot"), Store.HasSnapshot());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FAshCheckpointCaptureApplyTest,
    "AshenWatch.Checkpoint.CaptureApplyMapping",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshCheckpointCaptureApplyTest::RunTest(const FString& Parameters)
{
    (void)Parameters;
    FTempCheckpointFile File;
    Ashen::FDayState Source = Ashen::NewDayState();
    Source.Phase = Ashen::EDayPhase::Day;
    Source.Clock = Ashen::DayLength - 0.1;
    Source.Total = 240.0;
    Source.Played = 321.75;
    Source.NightT = 4.5;
    Source.SafeT = 2.25;
    Source.HurtFlash = 0.8;
    Source.DuskWarned = true;
    Source.Doors.Gatehouse = true;
    Source.Doors.Gate = true;
    Source.HasLantern = true;
    Source.LanternOn = true;
    Source.LanternRaised = true;
    Source.BoardRead = true;
    Source.LanternOil = 187.0;
    Source.Inv = Ashen::FDayInventory{3, 2, 1, 1};
    Source.Repairs = Ashen::FDayRepairs{true, true, false};
    Source.Taken = Ashen::FDayTaken{true, false, true, true};
    Source.Hearth = Ashen::FDayHearth{true, 37.0};
    Source.Braziers = Ashen::FDayBraziers{60.0, 90.0};
    Source.LampBurn = 13.0;
    Source.Bolted = true;
    Source.HasClapper = true;
    Source.ChestTaken = true;
    Source.ReturnedBeforeDawn = true;
    Source.Installed = true;
    Source.Rung = true;
    Source.ClapperAt = Ashen::EDayClapperAt::Dawn;
    Source.RaiseHint = true;
    Source.FailReason = TEXT("night-cold");
    Source.Health = 73.0;
    Source.Cold = 12.0;
    Source.WindChain.Active = true;
    Source.WindChain.Seed = 98765u;
    Source.WindChain.GustAt = 13.25;
    Source.WindChain.Omen = true;
    Source.WindChain.Hooked = true;
    Source.WindChain.Hurt = true;
    Source.WindChain.Night = Ashen::EWindResult::Muffled;

    Ashen::FWalker SourceWalker;
    SourceWalker.X = 0.0;
    SourceWalker.Y = 0.0;
    SourceWalker.Z = -5.5;
    SourceWalker.Floor = Ashen::EFloor::F1;

    const AshCheckpoint::FSnapshot Captured =
        AshCheckpoint::CaptureDusk(Source, SourceWalker, 1.25, -0.2);
    TestEqual(TEXT("callback phase normalised"), static_cast<int32>(Captured.Phase), static_cast<int32>(Ashen::EDayPhase::Dusk));
    TestTrue(TEXT("callback clock normalised"), NearlyEqual(Captured.Clock, 0.0));
    TestTrue(TEXT("played captured"), NearlyEqual(Captured.Played, 321.75));
    TestTrue(TEXT("wind captured"), Captured.WindChain.Active);
    TestEqual(TEXT("clapperAt captured"), static_cast<int32>(Captured.ClapperAt), static_cast<int32>(Ashen::EDayClapperAt::Dawn));

    AshCheckpoint::FSession Session(File.Path);
    const AshCheckpoint::FWriteResult Saved = Session.SaveDusk(Captured);
    TestTrue(TEXT("pre-transition callback snapshot saves"), Saved.bAccepted && Saved.bPersisted);

    Ashen::FDayState Target = Ashen::NewDayState();
    Target.BoardOpen = true;
    Target.OpenRepair = Ashen::ERepairId::Lamp;
    Target.bExternalPause = true;
    Target.bDayStepActive = true;
    Target.bDuskBoundaryThisStep = true;
    Target.bHeldLanternBurnedThisStep = true;
    Target.bNightStartedThisStep = true;
    Target.bDawnStartedThisStep = true;
    Target.bNightSurvivalStepApplied = true;
    Target.DuskHandoffReady = false;
    Target.DuskSnapshotPending = true;
    Target.GhostNavRevision = 9;
    Target.PendingEvents.Add(Ashen::FDayEvent());
    Target.PendingNoises.Add(Ashen::FNightNoise());

    Ashen::FWalker TargetWalker;
    double TargetYaw = 0.0;
    double TargetPitch = 0.0;
    AshCheckpoint::ApplyDusk(Captured, Target, TargetWalker, TargetYaw, TargetPitch);

    TestTrue(TEXT("played applied"), NearlyEqual(Target.Played, 321.75));
    TestTrue(TEXT("wind applied"), Target.WindChain.Active && NearlyEqual(Target.WindChain.GustAt, 13.25));
    TestEqual(TEXT("clapperAt applied"), static_cast<int32>(Target.ClapperAt), static_cast<int32>(Ashen::EDayClapperAt::Dawn));
    TestTrue(TEXT("quest applied"), Target.HasClapper && Target.ChestTaken && Target.ReturnedBeforeDawn && Target.Installed && Target.Rung);
    TestTrue(TEXT("health applied"), NearlyEqual(Target.Health, 73.0));
    TestTrue(TEXT("cold applied"), NearlyEqual(Target.Cold, 12.0));

    TestFalse(TEXT("board transient cleared"), Target.BoardOpen);
    TestEqual(TEXT("repair transient cleared"), static_cast<int32>(Target.OpenRepair), static_cast<int32>(Ashen::ERepairId::None));
    TestFalse(TEXT("external pause cleared"), Target.bExternalPause);
    TestFalse(TEXT("day step cleared"), Target.bDayStepActive);
    TestFalse(TEXT("dusk boundary cleared"), Target.bDuskBoundaryThisStep);
    TestFalse(TEXT("night transition cleared"), Target.bNightStartedThisStep);
    TestFalse(TEXT("dawn transition cleared"), Target.bDawnStartedThisStep);
    TestTrue(TEXT("dusk handoff ready"), Target.DuskHandoffReady);
    TestFalse(TEXT("snapshot pending cleared"), Target.DuskSnapshotPending);
    TestEqual(TEXT("events cleared"), Target.PendingEvents.Num(), 0);
    TestEqual(TEXT("noises cleared"), Target.PendingNoises.Num(), 0);
    TestEqual(TEXT("nav revision reset"), Target.GhostNavRevision, 0);

    const AshCheckpoint::FSnapshot RoundTrip =
        AshCheckpoint::CaptureDusk(Target, TargetWalker, TargetYaw, TargetPitch);
    CheckSnapshot(*this, RoundTrip, Captured);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FAshCheckpointRestorePositionTest,
    "AshenWatch.Checkpoint.RestoreWorldPositionRepair",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshCheckpointRestorePositionTest::RunTest(const FString& Parameters)
{
    (void)Parameters;
    AshCheckpoint::FSnapshot Snapshot = SampleSnapshot();
    Snapshot.Health = 0.0;
    Snapshot.Yaw = std::numeric_limits<double>::quiet_NaN();
    Snapshot.Pitch = std::numeric_limits<double>::quiet_NaN();
    Snapshot.Walker.X = -10.3;
    Snapshot.Walker.Y = 0.0;
    Snapshot.Walker.Z = 14.0;
    Snapshot.Walker.Floor = Ashen::EFloor::F1;

    Ashen::FDayState Day = Ashen::NewDayState();
    Ashen::FWalker Walker;
    double Yaw = 1.0;
    double Pitch = 1.0;
    AshCheckpoint::ApplyDusk(Snapshot, Day, Walker, Yaw, Pitch);

    TestTrue(TEXT("blocked x repaired"), FMath::IsFinite(Walker.X) && FMath::Abs(Walker.X) <= 40.0);
    TestTrue(TEXT("blocked z repaired"), FMath::IsFinite(Walker.Z) && FMath::Abs(Walker.Z) <= 40.0);
    const Ashen::FCollisionBoxes Boxes = Ashen::SolidBoxes(Day.Doors, Walker.Y);
    const Ashen::FCylinders Cylinders = Ashen::CylindersAt(Walker.Y);
    TestFalse(TEXT("repaired point is walkable"), Ashen::CircleBlocked(Walker.X, Walker.Z, Ashen::PlayerRadius, Boxes, Cylinders));
    TestTrue(TEXT("repaired point has support"), Ashen::SupportY(Walker.X, Walker.Z, Walker.Y).IsSet());
    TestTrue(TEXT("zero health clamped"), NearlyEqual(Day.Health, 1.0));
    TestTrue(TEXT("invalid yaw reset"), NearlyEqual(Yaw, 0.0));
    TestTrue(TEXT("invalid pitch reset"), NearlyEqual(Pitch, 0.0));

    Snapshot.Walker.X = 500.0;
    Snapshot.Walker.Y = 0.0;
    Snapshot.Walker.Z = -900.0;
    Snapshot.Walker.Floor = Ashen::EFloor::F1;
    AshCheckpoint::ApplyDusk(Snapshot, Day, Walker, Yaw, Pitch);
    TestTrue(TEXT("far x repaired"), FMath::Abs(Walker.X) <= 40.0);
    TestTrue(TEXT("far z repaired"), FMath::Abs(Walker.Z) <= 40.0);
    const Ashen::FCollisionBoxes FarBoxes = Ashen::SolidBoxes(Day.Doors, Walker.Y);
    const Ashen::FCylinders FarCylinders = Ashen::CylindersAt(Walker.Y);
    TestFalse(TEXT("far point repaired to walkable"), Ashen::CircleBlocked(Walker.X, Walker.Z, Ashen::PlayerRadius, FarBoxes, FarCylinders));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FAshCheckpointSessionTest,
    "AshenWatch.Checkpoint.SessionContinueRetry",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshCheckpointSessionTest::RunTest(const FString& Parameters)
{
    (void)Parameters;
    FTempCheckpointFile File;
    const AshCheckpoint::FSnapshot Expected = SampleSnapshot();
    {
        AshCheckpoint::FSession Session(File.Path);
        TestFalse(TEXT("no snapshot initially"), Session.HasSnapshot());

        const AshCheckpoint::FWriteResult Saved = Session.SaveDusk(Expected);
        TestTrue(TEXT("session saved"), Saved.bAccepted && Saved.bPersisted);
    }

    AshCheckpoint::FSession Continued(File.Path);
    AshCheckpoint::FSession StaleRetry(File.Path);
    AshCheckpoint::FSnapshot Out;
    TestTrue(TEXT("continue succeeds"), Continued.ContinueDusk(Out));
    TestEqual(TEXT("continue keeps retries"), Continued.GetRetries(), 0);
    CheckSnapshot(*this, Out, Expected);

    TestTrue(TEXT("retry succeeds"), Continued.RetryNight(Out, 500.0));
    TestEqual(TEXT("retry increments"), Continued.GetRetries(), 1);
    TestTrue(TEXT("played preserved"), NearlyEqual(Out.Played, 500.0));
    TestTrue(TEXT("retry restores wind chain"), Out.WindChain.Active);
    TestTrue(TEXT("retry restores wind gust"), NearlyEqual(Out.WindChain.GustAt, 12.75));

    const AshCheckpoint::FWriteResult StaleRetrySave = StaleRetry.SaveDusk(Expected);
    TestFalse(TEXT("stale retry save is idempotent"), StaleRetrySave.bChanged);
    TestEqual(TEXT("stale retry save preserves retry count"), StaleRetry.GetRetries(), 1);

    const TOptional<AshCheckpoint::FSnapshot> Stored = Continued.GetStore().GetDuskCopy();
    TestTrue(TEXT("stored dusk still present"), Stored.IsSet());
    if (Stored.IsSet())
    {
        CheckSnapshot(*this, Stored.GetValue(), Expected);
    }

    AshCheckpoint::FSession Reloaded(File.Path);
    TestEqual(TEXT("retry persisted"), Reloaded.GetRetries(), 1);
    TestTrue(TEXT("continue after reload"), Reloaded.ContinueDusk(Out));
    TestEqual(TEXT("continue does not add retry"), Reloaded.GetRetries(), 1);

    const AshCheckpoint::FWriteResult Reset = Reloaded.NewGame();
    TestTrue(TEXT("new game accepted"), Reset.bAccepted);
    TestFalse(TEXT("new game clears snapshot"), Reloaded.HasSnapshot());
    TestEqual(TEXT("new game clears retries"), Reloaded.GetRetries(), 0);
    TestFalse(TEXT("new game removes file"), IFileManager::Get().FileExists(*File.Path));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FAshCheckpointCompletedTest,
    "AshenWatch.Checkpoint.CompletedPersists",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshCheckpointCompletedTest::RunTest(const FString& Parameters)
{
    (void)Parameters;
    FTempCheckpointFile File;
    {
        AshCheckpoint::FSession Session(File.Path);
        const AshCheckpoint::FWriteResult Saved = Session.SaveDusk(SampleSnapshot());
        TestTrue(TEXT("initial save accepted"), Saved.bAccepted && Saved.bPersisted);
        TestTrue(TEXT("initial save changed file"), Saved.bChanged);
        const FString SavedText = File.Read();

        const AshCheckpoint::FWriteResult RepeatedSave = Session.SaveDusk(SampleSnapshot());
        TestTrue(TEXT("repeat save still persisted"), RepeatedSave.bPersisted);
        TestFalse(TEXT("repeat save is idempotent"), RepeatedSave.bChanged);
        TestEqual(TEXT("repeat save keeps bytes"), File.Read(), SavedText);

        // Load before completion: this Session now has a stale completed=false
        // envelope and must not overwrite completion later.
        AshCheckpoint::FSession Stale(File.Path);
        AshCheckpoint::FSession StaleWriter(File.Path);
        AshCheckpoint::FSession StaleDelete(File.Path);
        TestFalse(TEXT("stale starts not completed"), Stale.IsCompleted());

        const AshCheckpoint::FWriteResult Completed = Session.Complete();
        TestTrue(TEXT("complete accepted"), Completed.bAccepted);
        TestTrue(TEXT("complete persisted"), Completed.bPersisted);
        TestTrue(TEXT("complete changed file"), Completed.bChanged);
        TestTrue(TEXT("session completed"), Session.IsCompleted());
        TestTrue(TEXT("stale query refreshes completion"), Stale.IsCompleted());
        const FString CompletedText = File.Read();

        const AshCheckpoint::FWriteResult CompletedAgain = Session.Complete();
        TestTrue(TEXT("repeat complete persisted"), CompletedAgain.bPersisted);
        TestFalse(TEXT("repeat complete is idempotent"), CompletedAgain.bChanged);
        TestEqual(TEXT("repeat complete keeps bytes"), File.Read(), CompletedText);

        const AshCheckpoint::FWriteResult StaleSave = StaleWriter.SaveDusk(SampleSnapshot());
        TestTrue(TEXT("stale save preserved completion"), StaleWriter.IsCompleted());
        TestFalse(TEXT("stale save did not rewrite identical completed scene"), StaleSave.bChanged);
        TestEqual(TEXT("stale save keeps completed bytes"), File.Read(), CompletedText);

        AshCheckpoint::FSession StaleReset(File.Path);
        const AshCheckpoint::FWriteResult Reset = Session.NewGame();
        TestTrue(TEXT("new game accepted"), Reset.bAccepted);
        TestTrue(TEXT("new game changed file"), Reset.bChanged);
        TestFalse(TEXT("new game clears dusk"), Session.HasSnapshot());
        TestTrue(TEXT("new game keeps completed"), Session.IsCompleted());
        const FString ResetText = File.Read();

        const AshCheckpoint::FWriteResult ResetAgain = Session.NewGame();
        TestFalse(TEXT("repeat new game idempotent"), ResetAgain.bChanged);
        TestEqual(TEXT("repeat new game keeps bytes"), File.Read(), ResetText);

        const AshCheckpoint::FWriteResult StaleResetResult = StaleReset.NewGame();
        TestFalse(TEXT("stale new game does not rewrite"), StaleResetResult.bChanged);
        TestTrue(TEXT("stale new game preserves completed"), StaleReset.IsCompleted());
        TestFalse(TEXT("stale new game clears dusk"), StaleReset.HasSnapshot());
        TestEqual(TEXT("stale reset keeps completed bytes"), File.Read(), ResetText);

        const AshCheckpoint::FWriteResult StaleDeleteResult = StaleDelete.NewGame();
        TestFalse(TEXT("stale completed=false reset does not rewrite"), StaleDeleteResult.bChanged);
        TestTrue(TEXT("stale completed=false reset discovers completion"), StaleDelete.IsCompleted());
        TestFalse(TEXT("stale completed=false reset clears dusk"), StaleDelete.HasSnapshot());
        TestEqual(TEXT("stale delete keeps completed bytes"), File.Read(), ResetText);
    }

    AshCheckpoint::FSession Reloaded(File.Path);
    TestTrue(TEXT("reloaded load ok"), Reloaded.GetLastLoadResult().IsOk());
    TestTrue(TEXT("completed survives reload"), Reloaded.IsCompleted());
    TestFalse(TEXT("completed has no snapshot"), Reloaded.HasSnapshot());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FAshCheckpointCorruptionTest,
    "AshenWatch.Checkpoint.CorruptionAndVersion",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshCheckpointCorruptionTest::RunTest(const FString& Parameters)
{
    (void)Parameters;
    FTempCheckpointFile File;

    struct FCase
    {
        const TCHAR* Name;
        FString Raw;
        AshCheckpoint::ELoadStatus Expected;
    };
    TArray<FCase> Cases;
    Cases.Add({TEXT("not json"), TEXT("{oops"), AshCheckpoint::ELoadStatus::Corrupt});
    Cases.Add({TEXT("not object"), TEXT("42"), AshCheckpoint::ELoadStatus::Corrupt});
    Cases.Add({TEXT("missing version"), TEXT("{\"dusk\":null}"), AshCheckpoint::ELoadStatus::Corrupt});
    Cases.Add({TEXT("future version"), TEXT("{\"version\":4,\"dusk\":null}"), AshCheckpoint::ELoadStatus::Version});
    Cases.Add({TEXT("missing dusk"), TEXT("{\"version\":3}"), AshCheckpoint::ELoadStatus::Corrupt});
    Cases.Add({TEXT("wrong phase"), TEXT("{\"version\":3,\"dusk\":{\"phase\":\"night\"}}"), AshCheckpoint::ELoadStatus::Corrupt});

    for (const FCase& Case : Cases)
    {
        TestTrue(*FString::Printf(TEXT("%s write"), Case.Name), File.Write(Case.Raw));
        AshCheckpoint::FStore Store(File.Path);
        const AshCheckpoint::FLoadResult Result = Store.Load();
        TestEqual(*FString::Printf(TEXT("%s status"), Case.Name), static_cast<int32>(Result.Status), static_cast<int32>(Case.Expected));
        TestFalse(*FString::Printf(TEXT("%s no snapshot"), Case.Name), Store.HasSnapshot());
        TestFalse(*FString::Printf(TEXT("%s has message"), Case.Name), Result.Message.IsEmpty());
    }

    AshCheckpoint::FSession Recovery(File.Path);
    TestFalse(TEXT("corrupt session cannot continue"), Recovery.HasSnapshot());
    AshCheckpoint::FSnapshot Out;
    TestFalse(TEXT("corrupt continue fails"), Recovery.ContinueDusk(Out));
    Recovery.NewGame();
    const AshCheckpoint::FWriteResult Saved = Recovery.SaveDusk(SampleSnapshot());
    TestTrue(TEXT("new game overwrites corrupt save"), Saved.bPersisted);

    AshCheckpoint::FStore Reopened(File.Path);
    TestEqual(TEXT("recovered save loads"), static_cast<int32>(Reopened.Load().Status), static_cast<int32>(AshCheckpoint::ELoadStatus::Ok));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FAshCheckpointV2Test,
    "AshenWatch.Checkpoint.V2Migration",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshCheckpointV2Test::RunTest(const FString& Parameters)
{
    (void)Parameters;
    FTempCheckpointFile File;
    TestTrue(TEXT("write v2"), File.Write(V2SaveJson()));

    AshCheckpoint::FStore Store(File.Path);
    const AshCheckpoint::FLoadResult Loaded = Store.Load();
    TestEqual(TEXT("v2 loads"), static_cast<int32>(Loaded.Status), static_cast<int32>(AshCheckpoint::ELoadStatus::Ok));
    const AshCheckpoint::FEnvelope* Envelope = Store.GetEnvelope();
    TestNotNull(TEXT("v2 envelope"), Envelope);
    if (Envelope)
    {
        TestEqual(TEXT("v2 retries"), Envelope->Retries, 1);
        TestTrue(TEXT("v2 snapshot"), Envelope->Dusk.IsSet());
        if (Envelope->Dusk.IsSet())
        {
            const AshCheckpoint::FSnapshot& Snapshot = Envelope->Dusk.GetValue();
            TestTrue(TEXT("v2 defaults y"), NearlyEqual(Snapshot.Walker.Y, 0.0));
            TestEqual(TEXT("v2 defaults floor"), static_cast<int32>(Snapshot.Walker.Floor), static_cast<int32>(Ashen::EFloor::F1));
            TestTrue(TEXT("untagged v2 retains original single watch"), Snapshot.Chapter == Ashen::EReliefChapter::Legacy);
            TestFalse(TEXT("v2 missing wind is quiet"), Snapshot.WindChain.Active);
            TestFalse(TEXT("v2 missing chest defaults false"), Snapshot.ChestTaken);
            TestFalse(TEXT("v2 missing raise hint defaults false"), Snapshot.RaiseHint);
            TestEqual(TEXT("v2 missing clapperAt defaults none"), static_cast<int32>(Snapshot.ClapperAt), static_cast<int32>(Ashen::EDayClapperAt::None));
        }
    }

    const AshCheckpoint::FWriteResult Migrated = Store.SetRetries(2);
    TestTrue(TEXT("v2 can be rewritten"), Migrated.bPersisted);
    TestTrue(TEXT("rewritten as v3"), File.Read().Contains(TEXT("\"version\":3")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FAshCheckpointWindChainTest,
    "AshenWatch.Checkpoint.WindChainMigrationAndFallback",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshCheckpointWindChainTest::RunTest(const FString& Parameters)
{
    (void)Parameters;
    FTempCheckpointFile File;

    TestTrue(TEXT("write early wind save"), File.Write(EarlyWindSaveJson()));
    AshCheckpoint::FStore Store(File.Path);
    TestEqual(TEXT("early wind save loads"), static_cast<int32>(Store.Load().Status), static_cast<int32>(AshCheckpoint::ELoadStatus::Ok));
    const AshCheckpoint::FEnvelope* Envelope = Store.GetEnvelope();
    TestNotNull(TEXT("wind envelope"), Envelope);
    if (Envelope && Envelope->Dusk.IsSet())
    {
        const AshCheckpoint::FWindChain& Chain = Envelope->Dusk.GetValue().WindChain;
        TestTrue(TEXT("wind remains active"), Chain.Active);
        TestEqual(TEXT("wind seed"), Chain.Seed, 42u);
        TestTrue(TEXT("early gust migrated"), NearlyEqual(Chain.GustAt, 12.75));
        TestTrue(TEXT("wind omen"), Chain.Omen);
        TestTrue(TEXT("wind hooked"), Chain.Hooked);
        TestEqual(TEXT("wind night pending"), static_cast<int32>(Chain.Night), static_cast<int32>(AshCheckpoint::EWindResult::Pending));
    }

    FString WithoutWind = V2SaveJson();
    TestTrue(TEXT("write quiet v2"), File.Write(WithoutWind));
    AshCheckpoint::FStore Quiet(File.Path);
    TestEqual(TEXT("quiet v2 loads"), static_cast<int32>(Quiet.Load().Status), static_cast<int32>(AshCheckpoint::ELoadStatus::Ok));
    if (const AshCheckpoint::FEnvelope* QuietEnvelope = Quiet.GetEnvelope(); QuietEnvelope && QuietEnvelope->Dusk.IsSet())
    {
        TestFalse(TEXT("missing wind is inactive"), QuietEnvelope->Dusk.GetValue().WindChain.Active);
    }

    const FString Malformed = TEXT("{\"version\":3,\"savedAt\":\"\",\"retries\":0,\"completed\":false,\"dusk\":")
        + CompleteDuskJson(TEXT("\"windChain\":{\"seed\":1,\"gustAt\":99,\"omen\":true,\"hooked\":false,\"night\":\"rattled\",\"hurt\":false}"))
        + TEXT("}");
    TestTrue(TEXT("write malformed wind"), File.Write(Malformed));
    AshCheckpoint::FStore Fallback(File.Path);
    TestEqual(TEXT("malformed wind does not corrupt save"), static_cast<int32>(Fallback.Load().Status), static_cast<int32>(AshCheckpoint::ELoadStatus::Ok));
    if (const AshCheckpoint::FEnvelope* FallbackEnvelope = Fallback.GetEnvelope(); FallbackEnvelope && FallbackEnvelope->Dusk.IsSet())
    {
        TestFalse(TEXT("malformed wind is inactive"), FallbackEnvelope->Dusk.GetValue().WindChain.Active);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FAshCheckpointMemoryOnlyTest,
    "AshenWatch.Checkpoint.MemoryOnlyFallback",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshCheckpointMemoryOnlyTest::RunTest(const FString& Parameters)
{
    (void)Parameters;
    AshCheckpoint::FSession Session{FString()};
    TestEqual(
        TEXT("memory only load unavailable"),
        static_cast<int32>(Session.GetLastLoadResult().Status),
        static_cast<int32>(AshCheckpoint::ELoadStatus::Unavailable));
    TestTrue(TEXT("unavailable message"), Session.GetLastLoadResult().Message.Contains(TEXT("存储不可用")));
    TestFalse(TEXT("not persisted known"), Session.IsStorageAvailable());

    const AshCheckpoint::FWriteResult Saved = Session.SaveDusk(SampleSnapshot());
    TestTrue(TEXT("memory save accepted"), Saved.bAccepted);
    TestFalse(TEXT("memory save not persisted"), Saved.bPersisted);
    TestTrue(TEXT("memory snapshot usable"), Session.HasSnapshot());

    AshCheckpoint::FSnapshot Out;
    TestTrue(TEXT("memory retry succeeds"), Session.RetryNight(Out, 800.0));
    TestEqual(TEXT("memory retry count"), Session.GetRetries(), 1);
    TestTrue(TEXT("memory retry preserves played"), NearlyEqual(Out.Played, 800.0));
    TestTrue(TEXT("memory retry restores snapshot"), Out.WindChain.Active);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshReliefCheckpoint, "AshenWatch.Checkpoint.ReliefChapterRollback", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAshReliefCheckpoint::RunTest(const FString&)
{
    using namespace Ashen;
    FTempCheckpointFile F;
    AshCheckpoint::FSession Session(F.Path);
    auto D=NewDayState(); FWalker P; double Yaw=0., Pitch=0.;
    for (const auto Chapter : {EReliefChapter::Legacy, EReliefChapter::FirstBell, EReliefChapter::Relief})
    {
        D.Relief.Chapter=Chapter;
        auto Snap=AshCheckpoint::CaptureDusk(D,P,Yaw,Pitch);
        TestTrue(TEXT("chapter change is a durable write"),Session.SaveDusk(Snap).bChanged);
        TestFalse(TEXT("identical dusk is idempotent"),Session.SaveDusk(Snap).bChanged);
        AshCheckpoint::FSession Reopened(F.Path);
        if (!TestTrue(TEXT("can continue stored chapter"),Reopened.ContinueDusk(Snap))) return false;
        if (Chapter == EReliefChapter::Relief)
        {
            if (!TestTrue(TEXT("retry in a new session uses the second dusk"),Reopened.RetryNight(Snap,123.) && Snap.Chapter==Chapter && Snap.Played==123.)) return false;
            AshCheckpoint::FSession Again(F.Path);
            TestTrue(TEXT("retry count survives reload without changing chapter"),Again.GetRetries()==1 && Again.ContinueDusk(Snap) && Snap.Chapter==Chapter);
        }
        D.Relief.Ledger=2; D.Relief.Signal=2; D.Relief.bLoose=true;
        AshCheckpoint::ApplyDusk(Snap,D,P,Yaw,Pitch);
        TestTrue(TEXT("restores chapter, not half-completed errands"),D.Relief.Chapter==Chapter && D.Relief.Ledger==0 && D.Relief.Signal==0 && !D.Relief.bLoose);
    }
    return !HasAnyErrors();
}

#endif // WITH_DEV_AUTOMATION_TESTS
