#include "AshCheckpoint.h"

#include "AshNav.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
constexpr double WindEarlyGustStart = 5.5;
constexpr double WindGustSpan = 2.5;
constexpr double WindGustStart = 12.0;
constexpr double WindEarlyMigration = WindGustStart - WindEarlyGustStart;

const TCHAR* const CorruptMessage = TEXT("存档已损坏，无法读取。可以开始新游戏。");
const TCHAR* const VersionMessage = TEXT("存档来自不兼容的版本。可以开始新游戏。");
const TCHAR* const UnavailableMessage = TEXT("存档存储不可用：进度不会保留到下次打开，本次仍可重试当晚。");

FString FloorToString(const Ashen::EFloor Floor)
{
    switch (Floor)
    {
    case Ashen::EFloor::B1:
        return TEXT("B1");
    case Ashen::EFloor::F2:
        return TEXT("2F");
    case Ashen::EFloor::F1:
    default:
        return TEXT("1F");
    }
}

bool TryParseFloor(const FString& Text, Ashen::EFloor& OutFloor)
{
    if (Text == TEXT("B1"))
    {
        OutFloor = Ashen::EFloor::B1;
        return true;
    }
    if (Text == TEXT("1F"))
    {
        OutFloor = Ashen::EFloor::F1;
        return true;
    }
    if (Text == TEXT("2F"))
    {
        OutFloor = Ashen::EFloor::F2;
        return true;
    }
    return false;
}

FString ClapperAtToString(const Ashen::EDayClapperAt ClapperAt)
{
    switch (ClapperAt)
    {
    case Ashen::EDayClapperAt::Night:
        return TEXT("night");
    case Ashen::EDayClapperAt::Dawn:
        return TEXT("dawn");
    case Ashen::EDayClapperAt::None:
    default:
        return FString();
    }
}

Ashen::EDayClapperAt ParseClapperAt(const FJsonObject* Quest)
{
    FString Text;
    if (!Quest || !Quest->TryGetStringField(TEXT("clapperAt"), Text))
    {
        return Ashen::EDayClapperAt::None;
    }
    if (Text.Equals(TEXT("night"), ESearchCase::IgnoreCase))
    {
        return Ashen::EDayClapperAt::Night;
    }
    if (Text.Equals(TEXT("dawn"), ESearchCase::IgnoreCase))
    {
        return Ashen::EDayClapperAt::Dawn;
    }
    return Ashen::EDayClapperAt::None;
}

const FJsonObject* ObjectField(const TSharedPtr<FJsonObject>& Parent, const TCHAR* Field)
{
    if (!Parent.IsValid())
    {
        return nullptr;
    }
    const TSharedPtr<FJsonObject>* Found = nullptr;
    if (!Parent->TryGetObjectField(Field, Found) || !Found || !Found->IsValid())
    {
        return nullptr;
    }
    return Found->Get();
}

bool RequiredNumber(const FJsonObject* Object, const TCHAR* Field, double& OutValue)
{
    return Object
        && Object->TryGetNumberField(Field, OutValue)
        && FMath::IsFinite(OutValue);
}

double NumberField(const FJsonObject* Object, const TCHAR* Field, const double Default)
{
    double Value = 0.0;
    return RequiredNumber(Object, Field, Value) ? Value : Default;
}

bool BoolField(const FJsonObject* Object, const TCHAR* Field, const bool Default)
{
    bool Value = false;
    return Object && Object->TryGetBoolField(Field, Value) ? Value : Default;
}

bool BoolFieldOr(const FJsonObject* Object, const TCHAR* Field, const FJsonObject* Fallback, const TCHAR* FallbackField, const bool Default)
{
    bool Value = false;
    if (Object && Object->TryGetBoolField(Field, Value))
    {
        return Value;
    }
    return BoolField(Fallback, FallbackField, Default);
}

FString StringField(const FJsonObject* Object, const TCHAR* Field, const FString& Default = FString())
{
    FString Value;
    return Object && Object->TryGetStringField(Field, Value) ? Value : Default;
}

FString WindResultToString(const AshCheckpoint::EWindResult Result)
{
    switch (Result)
    {
    case AshCheckpoint::EWindResult::Rattled:
        return TEXT("rattled");
    case AshCheckpoint::EWindResult::Muffled:
        return TEXT("muffled");
    case AshCheckpoint::EWindResult::Skipped:
        return TEXT("skipped");
    case AshCheckpoint::EWindResult::Pending:
    default:
        return TEXT("pending");
    }
}

bool TryParseWindResult(const FString& Text, AshCheckpoint::EWindResult& OutResult)
{
    if (Text == TEXT("pending"))
    {
        OutResult = AshCheckpoint::EWindResult::Pending;
        return true;
    }
    if (Text == TEXT("rattled"))
    {
        OutResult = AshCheckpoint::EWindResult::Rattled;
        return true;
    }
    if (Text == TEXT("muffled"))
    {
        OutResult = AshCheckpoint::EWindResult::Muffled;
        return true;
    }
    if (Text == TEXT("skipped"))
    {
        OutResult = AshCheckpoint::EWindResult::Skipped;
        return true;
    }
    return false;
}

AshCheckpoint::FWindChain ParseWindChain(const TSharedPtr<FJsonValue>& Value)
{
    AshCheckpoint::FWindChain Result;
    if (!Value.IsValid() || Value->IsNull())
    {
        return Result;
    }

    const TSharedPtr<FJsonObject> Object = Value->AsObject();
    if (!Object.IsValid())
    {
        return Result;
    }
    if (Object->HasField(TEXT("active")) && !BoolField(Object.Get(), TEXT("active"), true))
    {
        return Result;
    }

    double SeedNumber = 0.0;
    double GustAt = 0.0;
    if (!RequiredNumber(Object.Get(), TEXT("seed"), SeedNumber)
        || !RequiredNumber(Object.Get(), TEXT("gustAt"), GustAt)
        || SeedNumber < 0.0
        || SeedNumber >= 4294967296.0
        || FMath::FloorToDouble(SeedNumber) != SeedNumber)
    {
        return Result;
    }

    // Match windChain.ts: early single-point saves migrate to the final window.
    if (GustAt >= WindEarlyGustStart && GustAt < WindEarlyGustStart + WindGustSpan)
    {
        GustAt += WindEarlyMigration;
    }
    if (GustAt < WindGustStart || GustAt >= WindGustStart + WindGustSpan)
    {
        return Result;
    }

    AshCheckpoint::EWindResult Night = AshCheckpoint::EWindResult::Pending;
    FString NightText;
    if (Object->TryGetStringField(TEXT("night"), NightText))
    {
        if (!TryParseWindResult(NightText, Night))
        {
            return Result;
        }
    }
    else
    {
        double NightNumber = 0.0;
        if (!Object->TryGetNumberField(TEXT("night"), NightNumber)
            || FMath::FloorToDouble(NightNumber) != NightNumber
            || NightNumber < 0.0
            || NightNumber > 3.0)
        {
            return Result;
        }
        Night = static_cast<AshCheckpoint::EWindResult>(static_cast<uint8>(NightNumber));
    }

    bool bOmen = false;
    bool bHooked = false;
    bool bHurt = false;
    if (!Object->TryGetBoolField(TEXT("omen"), bOmen)
        || !Object->TryGetBoolField(TEXT("hooked"), bHooked)
        || !Object->TryGetBoolField(TEXT("hurt"), bHurt))
    {
        return Result;
    }

    Result.Active = true;
    Result.Seed = static_cast<uint32>(SeedNumber);
    Result.GustAt = GustAt;
    Result.Night = Night;
    Result.Omen = bOmen;
    Result.Hooked = bHooked;
    Result.Hurt = bHurt;
    return Result;
}

bool ParseSnapshot(const TSharedPtr<FJsonObject>& Object, const int32 Version, AshCheckpoint::FSnapshot& OutSnapshot)
{
    if (!Object.IsValid())
    {
        return false;
    }

    FString PhaseText;
    double PhaseNumber = 0.0;
    const bool bDuskText = Object->TryGetStringField(TEXT("phase"), PhaseText)
        && PhaseText.Equals(TEXT("dusk"), ESearchCase::IgnoreCase);
    const bool bDuskNumber = Object->TryGetNumberField(TEXT("phase"), PhaseNumber)
        && FMath::IsFinite(PhaseNumber)
        && PhaseNumber == 2.0;
    if (!bDuskText && !bDuskNumber)
    {
        return false;
    }
    OutSnapshot.Phase = Ashen::EDayPhase::Dusk;
    // Optional extension to the Web v2/v3 envelope. Old or unrecognised tiers retain original balance.
    FString Chapter;
    Object->TryGetStringField(TEXT("watchChapter"), Chapter);
    OutSnapshot.Chapter = Chapter == TEXT("first-bell") ? Ashen::EReliefChapter::FirstBell :
        Chapter == TEXT("relief") ? Ashen::EReliefChapter::Relief : Ashen::EReliefChapter::Legacy;
    FString Oath;
    Object->TryGetStringField(TEXT("watchDifficulty"),Oath);
    OutSnapshot.Difficulty = Oath==TEXT("keeper") ? Ashen::EWatchDifficulty::Keeper : Oath==TEXT("long-night") ? Ashen::EWatchDifficulty::LongNight : Ashen::EWatchDifficulty::Watchman;

    if (!RequiredNumber(Object.Get(), TEXT("clock"), OutSnapshot.Clock))
    {
        return false;
    }

    const FJsonObject* Player = ObjectField(Object, TEXT("player"));
    const FJsonObject* Inv = ObjectField(Object, TEXT("inv"));
    const FJsonObject* Lantern = ObjectField(Object, TEXT("lantern"));
    const FJsonObject* Repairs = ObjectField(Object, TEXT("repairs"));
    const FJsonObject* Doors = ObjectField(Object, TEXT("doors"));
    const FJsonObject* Taken = ObjectField(Object, TEXT("taken"));
    const FJsonObject* Quest = ObjectField(Object, TEXT("quest"));
    const FJsonObject* Hearth = ObjectField(Object, TEXT("hearth"));
    const FJsonObject* Braziers = ObjectField(Object, TEXT("braziers"));
    const FJsonObject* Hints = ObjectField(Object, TEXT("hints"));
    const TArray<TSharedPtr<FJsonValue>>* Ghosts = nullptr;
    if (!Player || !Inv || !Lantern || !Repairs || !Doors || !Taken || !Quest
        || !Hearth || !Braziers || !Hints
        || !Object->TryGetArrayField(TEXT("ghosts"), Ghosts))
    {
        return false;
    }

    double X = 0.0;
    double Y = 0.0;
    double Z = 0.0;
    double Hp = 0.0;
    if (!RequiredNumber(Player, TEXT("x"), X)
        || !RequiredNumber(Player, TEXT("z"), Z)
        || !RequiredNumber(Player, TEXT("hp"), Hp))
    {
        return false;
    }

    // v2 predates the explicit Y/floor fields. Accept undefined, null or empty
    // values there and migrate them to the original 1F / zero-height state.
    if (!RequiredNumber(Player, TEXT("y"), Y))
    {
        if (Version >= 3)
        {
            return false;
        }
        Y = 0.0;
    }

    Ashen::EFloor Floor = Ashen::EFloor::F1;
    FString FloorText;
    const bool bHasFloor = Player->TryGetStringField(TEXT("floor"), FloorText)
        && TryParseFloor(FloorText, Floor);
    if (!bHasFloor && Version >= 3)
    {
        return false;
    }

    OutSnapshot.Walker.X = X;
    OutSnapshot.Walker.Y = Y;
    OutSnapshot.Walker.Z = Z;
    OutSnapshot.Walker.Floor = Floor;
    OutSnapshot.Yaw = NumberField(Player, TEXT("yaw"), 0.0);
    OutSnapshot.Pitch = NumberField(Player, TEXT("pitch"), 0.0);
    OutSnapshot.Health = Hp;
    OutSnapshot.Cold = NumberField(Player, TEXT("cold"), 0.0);
    OutSnapshot.Moving = BoolField(Player, TEXT("moving"), false);
    OutSnapshot.Sprinting = BoolField(Player, TEXT("sprinting"), false);

    double Wood = 0.0;
    double Iron = 0.0;
    double Oil = 0.0;
    if (!RequiredNumber(Inv, TEXT("wood"), Wood)
        || !RequiredNumber(Inv, TEXT("iron"), Iron)
        || !RequiredNumber(Inv, TEXT("oil"), Oil))
    {
        return false;
    }
    OutSnapshot.Inv.Wood = FMath::RoundToInt(Wood);
    OutSnapshot.Inv.Iron = FMath::RoundToInt(Iron);
    OutSnapshot.Inv.Oil = FMath::RoundToInt(Oil);
    OutSnapshot.Inv.Meal = FMath::RoundToInt(NumberField(Inv, TEXT("meal"), 0.0));
    OutSnapshot.HasLantern = BoolField(Inv, TEXT("hasLantern"), false);
    OutSnapshot.HasClapper = BoolField(Inv, TEXT("hasClapper"), false);

    OutSnapshot.LanternOil = NumberField(Lantern, TEXT("oil"), Ashen::LanternStartOil);
    OutSnapshot.LanternOn = BoolField(Lantern, TEXT("on"), false);
    OutSnapshot.LanternRaised = BoolField(Lantern, TEXT("raised"), false);

    OutSnapshot.Repairs.Lamp = BoolField(Repairs, TEXT("lamp"), false);
    OutSnapshot.Repairs.Gate = BoolField(Repairs, TEXT("gate"), false);
    OutSnapshot.Repairs.Bolt = BoolField(Repairs, TEXT("bolt"), false);
    OutSnapshot.Doors.Gatehouse = BoolField(Doors, TEXT("gatehouse"), false);
    OutSnapshot.Doors.Gate = BoolField(Doors, TEXT("gate"), false);
    OutSnapshot.Doors.ChapelFront = BoolField(Doors, TEXT("chapelFront"), false);

    OutSnapshot.Taken.Shelf = BoolField(Taken, TEXT("shelf"), false);
    OutSnapshot.Taken.Crate = BoolField(Taken, TEXT("crate"), false);
    OutSnapshot.Taken.Flask = BoolField(Taken, TEXT("flask"), false);
    OutSnapshot.Taken.Food = BoolField(Taken, TEXT("food"), false);
    OutSnapshot.ChestTaken = BoolField(Taken, TEXT("chest"), false);

    OutSnapshot.BoardRead = BoolField(Quest, TEXT("boardRead"), false);
    OutSnapshot.ReturnedBeforeDawn = BoolField(Quest, TEXT("returnedBeforeDawn"), false);
    OutSnapshot.Installed = BoolField(Quest, TEXT("installed"), false);
    OutSnapshot.Rung = BoolField(Quest, TEXT("rung"), false);
    OutSnapshot.ClapperAt = ParseClapperAt(Quest);

    OutSnapshot.Hearth.Lit = BoolField(Hearth, TEXT("lit"), true);
    OutSnapshot.Hearth.Burn = NumberField(Hearth, TEXT("burn"), 0.0);
    OutSnapshot.Braziers.Chapel = NumberField(Braziers, TEXT("chapel"), 0.0);
    OutSnapshot.Braziers.Side = NumberField(Braziers, TEXT("side"), 0.0);

    OutSnapshot.Bolted = BoolField(Object.Get(), TEXT("bolted"), false);
    OutSnapshot.LampBurn = NumberField(Object.Get(), TEXT("lampBurn"), 0.0);
    OutSnapshot.DuskWarned = BoolField(Object.Get(), TEXT("duskWarned"), false);
    OutSnapshot.Total = NumberField(Object.Get(), TEXT("total"), 0.0);
    OutSnapshot.NightT = NumberField(Object.Get(), TEXT("nightT"), 0.0);
    OutSnapshot.SafeT = NumberField(Object.Get(), TEXT("safeT"), 0.0);
    OutSnapshot.Played = NumberField(Object.Get(), TEXT("played"), OutSnapshot.Total);
    OutSnapshot.HurtFlash = NumberField(Object.Get(), TEXT("hurtFlash"), 0.0);
    OutSnapshot.RaiseHint = BoolField(Hints, TEXT("raise"), false);
    OutSnapshot.FailReason = StringField(Object.Get(), TEXT("failReason"));

    // Accept the future flat UE contract as aliases while writing the original
    // nested Three.js shape.
    OutSnapshot.HasClapper = BoolFieldOr(Object.Get(), TEXT("hasClapper"), Inv, TEXT("hasClapper"), OutSnapshot.HasClapper);
    OutSnapshot.ChestTaken = BoolFieldOr(Object.Get(), TEXT("chestTaken"), Taken, TEXT("chest"), OutSnapshot.ChestTaken);
    OutSnapshot.ReturnedBeforeDawn = BoolFieldOr(Object.Get(), TEXT("returnedBeforeDawn"), Quest, TEXT("returnedBeforeDawn"), OutSnapshot.ReturnedBeforeDawn);
    OutSnapshot.Installed = BoolFieldOr(Object.Get(), TEXT("installed"), Quest, TEXT("installed"), OutSnapshot.Installed);
    OutSnapshot.Rung = BoolFieldOr(Object.Get(), TEXT("rung"), Quest, TEXT("rung"), OutSnapshot.Rung);
    OutSnapshot.RaiseHint = BoolFieldOr(Object.Get(), TEXT("raiseHint"), Hints, TEXT("raise"), OutSnapshot.RaiseHint);

    OutSnapshot.WindChain = ParseWindChain(Object->TryGetField(TEXT("windChain")));
    return true;
}

TSharedPtr<FJsonObject> MakeWindChainJson(const AshCheckpoint::FWindChain& WindChain)
{
    TSharedPtr<FJsonObject> Object = MakeShared<FJsonObject>();
    Object->SetBoolField(TEXT("active"), true);
    Object->SetNumberField(TEXT("seed"), static_cast<double>(WindChain.Seed));
    Object->SetNumberField(TEXT("gustAt"), WindChain.GustAt);
    Object->SetBoolField(TEXT("omen"), WindChain.Omen);
    Object->SetBoolField(TEXT("hooked"), WindChain.Hooked);
    Object->SetStringField(TEXT("night"), WindResultToString(WindChain.Night));
    Object->SetBoolField(TEXT("hurt"), WindChain.Hurt);
    return Object;
}

TSharedPtr<FJsonObject> MakeSnapshotJson(const AshCheckpoint::FSnapshot& Snapshot)
{
    TSharedPtr<FJsonObject> Object = MakeShared<FJsonObject>();
    Object->SetStringField(TEXT("phase"), TEXT("dusk"));
    if (Snapshot.Chapter != Ashen::EReliefChapter::Legacy)
        Object->SetStringField(TEXT("watchChapter"), Snapshot.Chapter == Ashen::EReliefChapter::Relief ? TEXT("relief") : TEXT("first-bell"));
    Object->SetStringField(TEXT("watchDifficulty"), Snapshot.Difficulty==Ashen::EWatchDifficulty::Keeper ? TEXT("keeper") : Snapshot.Difficulty==Ashen::EWatchDifficulty::LongNight ? TEXT("long-night") : TEXT("watchman"));
    Object->SetNumberField(TEXT("clock"), Snapshot.Clock);
    Object->SetNumberField(TEXT("total"), Snapshot.Total);
    Object->SetNumberField(TEXT("played"), Snapshot.Played);
    Object->SetBoolField(TEXT("duskWarned"), Snapshot.DuskWarned);

    TSharedPtr<FJsonObject> Player = MakeShared<FJsonObject>();
    Player->SetNumberField(TEXT("x"), Snapshot.Walker.X);
    Player->SetNumberField(TEXT("z"), Snapshot.Walker.Z);
    Player->SetNumberField(TEXT("y"), Snapshot.Walker.Y);
    Player->SetStringField(TEXT("floor"), FloorToString(Snapshot.Walker.Floor));
    Player->SetNumberField(TEXT("yaw"), Snapshot.Yaw);
    Player->SetNumberField(TEXT("pitch"), Snapshot.Pitch);
    Player->SetNumberField(TEXT("hp"), Snapshot.Health);
    Player->SetNumberField(TEXT("cold"), Snapshot.Cold);
    Player->SetBoolField(TEXT("moving"), Snapshot.Moving);
    Player->SetBoolField(TEXT("sprinting"), Snapshot.Sprinting);
    Object->SetObjectField(TEXT("player"), Player);

    TSharedPtr<FJsonObject> Inv = MakeShared<FJsonObject>();
    Inv->SetNumberField(TEXT("wood"), Snapshot.Inv.Wood);
    Inv->SetNumberField(TEXT("iron"), Snapshot.Inv.Iron);
    Inv->SetNumberField(TEXT("oil"), Snapshot.Inv.Oil);
    Inv->SetNumberField(TEXT("meal"), Snapshot.Inv.Meal);
    Inv->SetBoolField(TEXT("hasLantern"), Snapshot.HasLantern);
    Inv->SetBoolField(TEXT("hasClapper"), Snapshot.HasClapper);
    Object->SetObjectField(TEXT("inv"), Inv);

    TSharedPtr<FJsonObject> Lantern = MakeShared<FJsonObject>();
    Lantern->SetNumberField(TEXT("oil"), Snapshot.LanternOil);
    Lantern->SetBoolField(TEXT("on"), Snapshot.LanternOn);
    Lantern->SetBoolField(TEXT("raised"), Snapshot.LanternRaised);
    Object->SetObjectField(TEXT("lantern"), Lantern);

    TSharedPtr<FJsonObject> Repairs = MakeShared<FJsonObject>();
    Repairs->SetBoolField(TEXT("lamp"), Snapshot.Repairs.Lamp);
    Repairs->SetBoolField(TEXT("gate"), Snapshot.Repairs.Gate);
    Repairs->SetBoolField(TEXT("bolt"), Snapshot.Repairs.Bolt);
    Object->SetObjectField(TEXT("repairs"), Repairs);

    TSharedPtr<FJsonObject> Doors = MakeShared<FJsonObject>();
    Doors->SetBoolField(TEXT("gatehouse"), Snapshot.Doors.Gatehouse);
    Doors->SetBoolField(TEXT("gate"), Snapshot.Doors.Gate);
    Doors->SetBoolField(TEXT("chapelFront"), Snapshot.Doors.ChapelFront);
    Object->SetObjectField(TEXT("doors"), Doors);

    Object->SetBoolField(TEXT("bolted"), Snapshot.Bolted);
    Object->SetNumberField(TEXT("lampBurn"), Snapshot.LampBurn);

    TSharedPtr<FJsonObject> Braziers = MakeShared<FJsonObject>();
    Braziers->SetNumberField(TEXT("chapel"), Snapshot.Braziers.Chapel);
    Braziers->SetNumberField(TEXT("side"), Snapshot.Braziers.Side);
    Object->SetObjectField(TEXT("braziers"), Braziers);

    TSharedPtr<FJsonObject> Hearth = MakeShared<FJsonObject>();
    Hearth->SetBoolField(TEXT("lit"), Snapshot.Hearth.Lit);
    Hearth->SetNumberField(TEXT("burn"), Snapshot.Hearth.Burn);
    Object->SetObjectField(TEXT("hearth"), Hearth);

    TSharedPtr<FJsonObject> Taken = MakeShared<FJsonObject>();
    Taken->SetBoolField(TEXT("shelf"), Snapshot.Taken.Shelf);
    Taken->SetBoolField(TEXT("crate"), Snapshot.Taken.Crate);
    Taken->SetBoolField(TEXT("flask"), Snapshot.Taken.Flask);
    Taken->SetBoolField(TEXT("food"), Snapshot.Taken.Food);
    Taken->SetBoolField(TEXT("chest"), Snapshot.ChestTaken);
    Object->SetObjectField(TEXT("taken"), Taken);

    TSharedPtr<FJsonObject> Quest = MakeShared<FJsonObject>();
    Quest->SetBoolField(TEXT("boardRead"), Snapshot.BoardRead);
    if (Snapshot.ClapperAt == Ashen::EDayClapperAt::None)
    {
        Quest->SetField(TEXT("clapperAt"), MakeShared<FJsonValueNull>());
    }
    else
    {
        Quest->SetStringField(TEXT("clapperAt"), ClapperAtToString(Snapshot.ClapperAt));
    }
    Quest->SetBoolField(TEXT("returnedBeforeDawn"), Snapshot.ReturnedBeforeDawn);
    Quest->SetBoolField(TEXT("installed"), Snapshot.Installed);
    Quest->SetBoolField(TEXT("rung"), Snapshot.Rung);
    Object->SetObjectField(TEXT("quest"), Quest);

    Object->SetArrayField(TEXT("ghosts"), TArray<TSharedPtr<FJsonValue>>());

    TSharedPtr<FJsonObject> Attack = MakeShared<FJsonObject>();
    Attack->SetField(TEXT("holder"), MakeShared<FJsonValueNull>());
    Attack->SetNumberField(TEXT("lastRelease"), -100.0);
    Attack->SetField(TEXT("last"), MakeShared<FJsonValueNull>());
    Object->SetObjectField(TEXT("attack"), Attack);

    Object->SetNumberField(TEXT("nightT"), Snapshot.NightT);
    Object->SetNumberField(TEXT("safeT"), Snapshot.SafeT);
    Object->SetStringField(TEXT("failReason"), Snapshot.FailReason);

    TSharedPtr<FJsonObject> Hints = MakeShared<FJsonObject>();
    Hints->SetBoolField(TEXT("raise"), Snapshot.RaiseHint);
    Object->SetObjectField(TEXT("hints"), Hints);
    Object->SetNumberField(TEXT("hurtFlash"), Snapshot.HurtFlash);

    if (Snapshot.WindChain.Active)
    {
        Object->SetObjectField(TEXT("windChain"), MakeWindChainJson(Snapshot.WindChain));
    }
    else
    {
        Object->SetField(TEXT("windChain"), MakeShared<FJsonValueNull>());
    }
    return Object;
}

bool SerializeEnvelope(const AshCheckpoint::FEnvelope& Envelope, FString& OutText)
{
    TSharedPtr<FJsonObject> Root = MakeShared<FJsonObject>();
    Root->SetNumberField(TEXT("version"), AshCheckpoint::CurrentSaveVersion);
    Root->SetStringField(TEXT("savedAt"), Envelope.SavedAt);
    Root->SetNumberField(TEXT("retries"), FMath::Max(0, Envelope.Retries));
    Root->SetBoolField(TEXT("completed"), Envelope.bCompleted);
    if (Envelope.Dusk.IsSet())
    {
        Root->SetObjectField(TEXT("dusk"), MakeSnapshotJson(Envelope.Dusk.GetValue()));
    }
    else
    {
        Root->SetField(TEXT("dusk"), MakeShared<FJsonValueNull>());
    }

    OutText.Empty();
    const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
        TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&OutText);
    return FJsonSerializer::Serialize(Root.ToSharedRef(), Writer);
}

bool DeserializeEnvelope(const FString& Text, AshCheckpoint::FEnvelope& OutEnvelope, AshCheckpoint::ELoadStatus& OutStatus)
{
    TSharedPtr<FJsonObject> Root;
    const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
    if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
    {
        OutStatus = AshCheckpoint::ELoadStatus::Corrupt;
        return false;
    }

    double VersionNumber = 0.0;
    if (!Root->TryGetNumberField(TEXT("version"), VersionNumber) || !FMath::IsFinite(VersionNumber))
    {
        OutStatus = AshCheckpoint::ELoadStatus::Corrupt;
        return false;
    }
    if (VersionNumber != 2.0 && VersionNumber != 3.0)
    {
        OutStatus = AshCheckpoint::ELoadStatus::Version;
        return false;
    }
    const int32 Version = static_cast<int32>(VersionNumber);

    const TSharedPtr<FJsonValue> DuskValue = Root->TryGetField(TEXT("dusk"));
    if (!DuskValue.IsValid())
    {
        OutStatus = AshCheckpoint::ELoadStatus::Corrupt;
        return false;
    }

    AshCheckpoint::FEnvelope Parsed;
    Parsed.Version = AshCheckpoint::CurrentSaveVersion;
    Parsed.SavedAt = StringField(Root.Get(), TEXT("savedAt"));
    const double RetriesNumber = NumberField(Root.Get(), TEXT("retries"), 0.0);
    Parsed.Retries = RetriesNumber >= 0.0 ? FMath::FloorToInt(RetriesNumber) : 0;
    Parsed.bCompleted = BoolField(Root.Get(), TEXT("completed"), false);

    if (!DuskValue->IsNull())
    {
        const TSharedPtr<FJsonObject> Dusk = DuskValue->AsObject();
        AshCheckpoint::FSnapshot Snapshot;
        if (!Dusk.IsValid() || !ParseSnapshot(Dusk, Version, Snapshot))
        {
            OutStatus = AshCheckpoint::ELoadStatus::Corrupt;
            return false;
        }
        Parsed.Dusk = Snapshot;
    }

    OutEnvelope = MoveTemp(Parsed);
    OutStatus = AshCheckpoint::ELoadStatus::Ok;
    return true;
}

bool LoadEnvelopeFromDisk(
    const FString& Path,
    AshCheckpoint::FEnvelope& OutEnvelope,
    AshCheckpoint::ELoadStatus& OutStatus)
{
    OutStatus = AshCheckpoint::ELoadStatus::None;
    if (Path.IsEmpty() || !IFileManager::Get().FileExists(*Path))
    {
        return false;
    }

    FString Text;
    if (!FFileHelper::LoadFileToString(Text, *Path))
    {
        OutStatus = AshCheckpoint::ELoadStatus::Unavailable;
        return false;
    }
    return DeserializeEnvelope(Text, OutEnvelope, OutStatus);
}

bool SnapshotContentsEqual(const AshCheckpoint::FSnapshot& A, const AshCheckpoint::FSnapshot& B)
{
    return A.Chapter == B.Chapter && A.Difficulty == B.Difficulty && A.Phase == B.Phase
        && A.Clock == B.Clock
        && A.Total == B.Total
        && A.NightT == B.NightT
        && A.SafeT == B.SafeT
        && A.Played == B.Played
        && A.HurtFlash == B.HurtFlash
        && A.Walker.X == B.Walker.X
        && A.Walker.Y == B.Walker.Y
        && A.Walker.Z == B.Walker.Z
        && A.Walker.Floor == B.Walker.Floor
        && A.Yaw == B.Yaw
        && A.Pitch == B.Pitch
        && A.Health == B.Health
        && A.Cold == B.Cold
        && A.Moving == B.Moving
        && A.Sprinting == B.Sprinting
        && A.DuskWarned == B.DuskWarned
        && A.Doors.Gatehouse == B.Doors.Gatehouse
        && A.Doors.Gate == B.Doors.Gate
        && A.Doors.ChapelFront == B.Doors.ChapelFront
        && A.HasLantern == B.HasLantern
        && A.LanternOn == B.LanternOn
        && A.LanternRaised == B.LanternRaised
        && A.BoardRead == B.BoardRead
        && A.LanternOil == B.LanternOil
        && A.Inv.Wood == B.Inv.Wood
        && A.Inv.Iron == B.Inv.Iron
        && A.Inv.Oil == B.Inv.Oil
        && A.Inv.Meal == B.Inv.Meal
        && A.Repairs.Lamp == B.Repairs.Lamp
        && A.Repairs.Gate == B.Repairs.Gate
        && A.Repairs.Bolt == B.Repairs.Bolt
        && A.Taken.Shelf == B.Taken.Shelf
        && A.Taken.Crate == B.Taken.Crate
        && A.Taken.Flask == B.Taken.Flask
        && A.Taken.Food == B.Taken.Food
        && A.Hearth.Lit == B.Hearth.Lit
        && A.Hearth.Burn == B.Hearth.Burn
        && A.Braziers.Chapel == B.Braziers.Chapel
        && A.Braziers.Side == B.Braziers.Side
        && A.LampBurn == B.LampBurn
        && A.Bolted == B.Bolted
        && A.HasClapper == B.HasClapper
        && A.ChestTaken == B.ChestTaken
        && A.ReturnedBeforeDawn == B.ReturnedBeforeDawn
        && A.Installed == B.Installed
        && A.Rung == B.Rung
        && A.ClapperAt == B.ClapperAt
        && A.RaiseHint == B.RaiseHint
        && A.FailReason == B.FailReason
        && A.WindChain.Active == B.WindChain.Active
        && A.WindChain.Omen == B.WindChain.Omen
        && A.WindChain.Hooked == B.WindChain.Hooked
        && A.WindChain.Hurt == B.WindChain.Hurt
        && A.WindChain.Seed == B.WindChain.Seed
        && A.WindChain.GustAt == B.WindChain.GustAt
        && A.WindChain.Night == B.WindChain.Night;
}

bool EnvelopesHaveSameContent(const AshCheckpoint::FEnvelope& A, const AshCheckpoint::FEnvelope& B)
{
    if (A.Retries != B.Retries
        || A.bCompleted != B.bCompleted
        || A.Dusk.IsSet() != B.Dusk.IsSet())
    {
        return false;
    }
    return !A.Dusk.IsSet() || SnapshotContentsEqual(A.Dusk.GetValue(), B.Dusk.GetValue());
}

bool ReadDiskCompleted(const FString& Path, bool& bOutCompleted)
{
    AshCheckpoint::FEnvelope DiskEnvelope;
    AshCheckpoint::ELoadStatus DiskStatus = AshCheckpoint::ELoadStatus::None;
    if (!LoadEnvelopeFromDisk(Path, DiskEnvelope, DiskStatus)
        || DiskStatus != AshCheckpoint::ELoadStatus::Ok)
    {
        return false;
    }
    bOutCompleted = DiskEnvelope.bCompleted;
    return true;
}

bool IsValidSnapshot(const AshCheckpoint::FSnapshot& Snapshot, FString& OutError)
{
    if (Snapshot.Phase != Ashen::EDayPhase::Dusk)
    {
        OutError = TEXT("只允许记录黄昏快照");
        return false;
    }

    const double Numbers[] = {
        Snapshot.Clock,
        Snapshot.Total,
        Snapshot.NightT,
        Snapshot.SafeT,
        Snapshot.Played,
        Snapshot.HurtFlash,
        Snapshot.Walker.X,
        Snapshot.Walker.Y,
        Snapshot.Walker.Z,
        Snapshot.Yaw,
        Snapshot.Pitch,
        Snapshot.Health,
        Snapshot.Cold,
        Snapshot.LanternOil,
        Snapshot.LampBurn,
        Snapshot.Hearth.Burn,
        Snapshot.Braziers.Chapel,
        Snapshot.Braziers.Side,
    };
    for (const double Number : Numbers)
    {
        if (!FMath::IsFinite(Number))
        {
            OutError = TEXT("快照包含非有限数值");
            return false;
        }
    }

    if (Snapshot.Walker.Floor != Ashen::EFloor::B1
        && Snapshot.Walker.Floor != Ashen::EFloor::F1
        && Snapshot.Walker.Floor != Ashen::EFloor::F2)
    {
        OutError = TEXT("快照楼层无效");
        return false;
    }
    return true;
}

void RepairRestoredPosition(const Ashen::FDoors& Doors, Ashen::FWalker& Walker)
{
    const bool bFinitePosition =
        FMath::IsFinite(Walker.X) && FMath::IsFinite(Walker.Y) && FMath::IsFinite(Walker.Z);
    bool bBlocked = !bFinitePosition
        || FMath::Abs(Walker.X) > 40.0
        || FMath::Abs(Walker.Z) > 40.0;
    if (!bBlocked)
    {
        bBlocked = !Ashen::SupportY(Walker.X, Walker.Z, Walker.Y).IsSet();
    }
    if (!bBlocked)
    {
        const Ashen::FCollisionBoxes Boxes = Ashen::SolidBoxes(Doors, Walker.Y);
        const Ashen::FCylinders Cylinders = Ashen::CylindersAt(Walker.Y);
        bBlocked = Ashen::CircleBlocked(Walker.X, Walker.Z, Ashen::PlayerRadius, Boxes, Cylinders);
    }

    if (bBlocked)
    {
        double BestD = TNumericLimits<double>::Max();
        double BestX = 0.0;
        double BestY = 0.0;
        double BestZ = -5.5;
        Ashen::EFloor BestFloor = Ashen::EFloor::F1;

        if (FMath::IsFinite(Walker.X) && FMath::IsFinite(Walker.Z))
        {
            for (const Ashen::FGhostNavNode& Node : Ashen::GetGhostNavNodes())
            {
                const double SameFloorPenalty = Node.Floor == Walker.Floor ? 0.0 : 1000.0;
                const double DX = Node.X - Walker.X;
                const double DZ = Node.Z - Walker.Z;
                const double Distance = SameFloorPenalty + DX * DX + DZ * DZ;
                if (Distance < BestD)
                {
                    BestD = Distance;
                    BestX = Node.X;
                    BestY = Node.Y;
                    BestZ = Node.Z;
                    BestFloor = Node.Floor;
                }
            }
        }

        Walker.X = BestX;
        Walker.Y = BestY;
        Walker.Z = BestZ;
        Walker.Floor = BestFloor;
    }

    if (const TOptional<Ashen::FSupport> Support = Ashen::SupportY(Walker.X, Walker.Z, Walker.Y);
        Support.IsSet())
    {
        Walker.Y = Support.GetValue().Y;
        Walker.Floor = Support.GetValue().Floor;
    }
}

bool TryWriteTextAtomic(const FString& Path, const FString& Text)
{
    const FString Directory = FPaths::GetPath(Path);
    if (!Directory.IsEmpty())
    {
        IFileManager::Get().MakeDirectory(*Directory, true);
    }

    const FString TempPath = Path + TEXT(".tmp");
    if (!FFileHelper::SaveStringToFile(Text, *TempPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
    {
        IFileManager::Get().Delete(*TempPath, false, true, true);
        return false;
    }
    if (!IFileManager::Get().Move(*Path, *TempPath, true, true))
    {
        IFileManager::Get().Delete(*TempPath, false, true, true);
        return false;
    }
    return true;
}
} // namespace

namespace AshCheckpoint
{
FString DefaultSavePath()
{
    return FPaths::ConvertRelativePathToFull(FPaths::Combine(
        FPaths::ProjectSavedDir(), TEXT("SaveGames"), TEXT("AshenWatch"), TEXT("checkpoint.json")));
}

FString LoadStatusMessage(const ELoadStatus Status)
{
    switch (Status)
    {
    case ELoadStatus::Corrupt:
        return CorruptMessage;
    case ELoadStatus::Version:
        return VersionMessage;
    case ELoadStatus::Unavailable:
        return UnavailableMessage;
    case ELoadStatus::None:
    case ELoadStatus::Ok:
    default:
        return FString();
    }
}

FSnapshot CaptureDusk(
    const Ashen::FDayState& Day,
    const Ashen::FWalker& Walker,
    const double Yaw,
    const double Pitch)
{
    FSnapshot Snapshot;
    // EnterDusk() invokes OnDuskSnapshot before changing Phase/Clock. A save is
    // always the start of dusk, so normalise that pre-transition callback state.
    Snapshot.Chapter=Day.Relief.Chapter;
    Snapshot.Difficulty=Day.Difficulty;
    Snapshot.Phase = Ashen::EDayPhase::Dusk;
    Snapshot.Clock = 0.0;
    Snapshot.Total = Day.Total;
    Snapshot.NightT = Day.NightT;
    Snapshot.SafeT = Day.SafeT;
    Snapshot.Played = Day.Played;
    Snapshot.HurtFlash = Day.HurtFlash;

    Snapshot.Walker = Walker;
    Snapshot.Yaw = Yaw;
    Snapshot.Pitch = Pitch;
    Snapshot.Health = Day.Health;
    Snapshot.Cold = Day.Cold;

    Snapshot.DuskWarned = Day.DuskWarned;
    Snapshot.Doors = Day.Doors;
    Snapshot.HasLantern = Day.HasLantern;
    Snapshot.LanternOn = Day.LanternOn;
    Snapshot.LanternRaised = Day.LanternRaised;
    Snapshot.BoardRead = Day.BoardRead;
    Snapshot.LanternOil = Day.LanternOil;
    Snapshot.Inv = Day.Inv;
    Snapshot.Repairs = Day.Repairs;
    Snapshot.Taken = Day.Taken;
    Snapshot.Hearth = Day.Hearth;
    Snapshot.Braziers = Day.Braziers;
    Snapshot.LampBurn = Day.LampBurn;
    Snapshot.Bolted = Day.Bolted;

    Snapshot.HasClapper = Day.HasClapper;
    Snapshot.ChestTaken = Day.ChestTaken;
    Snapshot.ReturnedBeforeDawn = Day.ReturnedBeforeDawn;
    Snapshot.Installed = Day.Installed;
    Snapshot.Rung = Day.Rung;
    Snapshot.ClapperAt = Day.ClapperAt;
    Snapshot.RaiseHint = Day.RaiseHint;
    Snapshot.FailReason = Day.FailReason;
    Snapshot.WindChain = Day.WindChain;
    return Snapshot;
}

void ApplyDusk(
    const FSnapshot& Snapshot,
    Ashen::FDayState& InOutDay,
    Ashen::FWalker& InOutWalker,
    double& OutYaw,
    double& OutPitch)
{
    InOutDay.Relief = {}; // rollback the night, not the chapter
    InOutDay.Relief.Chapter = Snapshot.Chapter;
    InOutDay.Difficulty=Snapshot.Difficulty;
    InOutDay.Phase = Ashen::EDayPhase::Dusk;
    InOutDay.Clock = 0.0;
    InOutDay.Total = FMath::IsFinite(Snapshot.Total) ? Snapshot.Total : 0.0;
    InOutDay.Played = FMath::IsFinite(Snapshot.Played) ? Snapshot.Played : InOutDay.Total;
    InOutDay.NightT = FMath::IsFinite(Snapshot.NightT) ? Snapshot.NightT : 0.0;
    InOutDay.SafeT = FMath::IsFinite(Snapshot.SafeT) ? Snapshot.SafeT : 0.0;
    InOutDay.HurtFlash = FMath::IsFinite(Snapshot.HurtFlash) ? Snapshot.HurtFlash : 0.0;
    InOutDay.DuskWarned = Snapshot.DuskWarned;
    InOutDay.Doors = Snapshot.Doors;
    InOutDay.HasLantern = Snapshot.HasLantern;
    InOutDay.LanternOn = Snapshot.LanternOn;
    InOutDay.LanternRaised = Snapshot.LanternRaised;
    InOutDay.BoardRead = Snapshot.BoardRead;
    InOutDay.LanternOil = FMath::IsFinite(Snapshot.LanternOil) ? Snapshot.LanternOil : Ashen::LanternStartOil;
    InOutDay.Inv = Snapshot.Inv;
    InOutDay.Repairs = Snapshot.Repairs;
    InOutDay.Taken = Snapshot.Taken;
    InOutDay.Hearth = Snapshot.Hearth;
    InOutDay.Braziers = Snapshot.Braziers;
    InOutDay.LampBurn = FMath::IsFinite(Snapshot.LampBurn) ? Snapshot.LampBurn : 0.0;
    InOutDay.Bolted = Snapshot.Bolted;

    InOutDay.HasClapper = Snapshot.HasClapper;
    InOutDay.ChestTaken = Snapshot.ChestTaken;
    InOutDay.ReturnedBeforeDawn = Snapshot.ReturnedBeforeDawn;
    InOutDay.Installed = Snapshot.Installed;
    InOutDay.Rung = Snapshot.Rung;
    InOutDay.ClapperAt = Snapshot.ClapperAt == Ashen::EDayClapperAt::Night
            || Snapshot.ClapperAt == Ashen::EDayClapperAt::Dawn
        ? Snapshot.ClapperAt
        : Ashen::EDayClapperAt::None;
    InOutDay.RaiseHint = Snapshot.RaiseHint;
    InOutDay.FailReason = Snapshot.FailReason;
    InOutDay.WindChain = Snapshot.WindChain;

    const double SafeHealth = FMath::IsFinite(Snapshot.Health) ? Snapshot.Health : 100.0;
    InOutDay.Health = FMath::Clamp(SafeHealth, 1.0, 100.0);
    InOutDay.Cold = FMath::IsFinite(Snapshot.Cold) ? Snapshot.Cold : 0.0;

    // The snapshot is the start of a fresh dusk attempt, not an open UI or
    // partially-completed simulation frame.
    InOutDay.BoardOpen = false;
    InOutDay.OpenRepair = Ashen::ERepairId::None;
    InOutDay.bExternalPause = false;
    InOutDay.bDayStepActive = false;
    InOutDay.bDuskBoundaryThisStep = false;
    InOutDay.bHeldLanternBurnedThisStep = false;
    InOutDay.bNightStartedThisStep = false;
    InOutDay.bDawnStartedThisStep = false;
    InOutDay.bNightSurvivalStepApplied = false;
    InOutDay.DuskHandoffReady = true;
    InOutDay.DuskSnapshotPending = false;
    InOutDay.NightHandoffRequested = false;
    InOutDay.GhostDoorBlockMask = 0;
    InOutDay.GhostNavRevision = 0;
    InOutDay.OnDuskSnapshot = nullptr;
    InOutDay.SnapshotUser = nullptr;
    InOutDay.PendingEvents.Reset();
    InOutDay.PendingNoises.Reset();
    InOutDay.LastToast.Empty();

    InOutWalker = Snapshot.Walker;
    RepairRestoredPosition(InOutDay.Doors, InOutWalker);
    OutYaw = FMath::IsFinite(Snapshot.Yaw) ? Snapshot.Yaw : 0.0;
    OutPitch = FMath::IsFinite(Snapshot.Pitch) ? Snapshot.Pitch : 0.0;
}

FStore::FStore(FString InFilePath)
    : FilePath(MoveTemp(InFilePath))
{
    bStorageAvailable = !FilePath.IsEmpty();
}

FLoadResult FStore::Load()
{
    if (FilePath.IsEmpty() || !bStorageAvailable)
    {
        bStorageAvailable = false;
        LastLoadResult.Status = MemEnvelope.IsSet() ? ELoadStatus::Ok : ELoadStatus::Unavailable;
        LastLoadResult.Message = UnavailableMessage;
        return LastLoadResult;
    }

    IFileManager& FileManager = IFileManager::Get();
    if (!FileManager.FileExists(*FilePath))
    {
        MemEnvelope.Reset();
        LastLoadResult = FLoadResult{ELoadStatus::None, FString()};
        return LastLoadResult;
    }

    FString Text;
    if (!FFileHelper::LoadFileToString(Text, *FilePath))
    {
        bStorageAvailable = false;
        LastLoadResult.Status = MemEnvelope.IsSet() ? ELoadStatus::Ok : ELoadStatus::Unavailable;
        LastLoadResult.Message = UnavailableMessage;
        return LastLoadResult;
    }

    FEnvelope Parsed;
    ELoadStatus Status = ELoadStatus::Corrupt;
    if (!DeserializeEnvelope(Text, Parsed, Status))
    {
        MemEnvelope.Reset();
        LastLoadResult.Status = Status;
        LastLoadResult.Message = LoadStatusMessage(Status);
        return LastLoadResult;
    }

    MemEnvelope = MoveTemp(Parsed);
    LastLoadResult = FLoadResult{ELoadStatus::Ok, FString()};
    return LastLoadResult;
}

FWriteResult FStore::SaveDusk(const FSnapshot& Snapshot, const int32 Retries)
{
    FString ValidationError;
    if (!IsValidSnapshot(Snapshot, ValidationError))
    {
        return FWriteResult{false, false, false, MoveTemp(ValidationError)};
    }

    int32 EffectiveRetries = FMath::Max(0, Retries);
    FEnvelope DiskEnvelope;
    ELoadStatus DiskStatus = ELoadStatus::None;
    if (LoadEnvelopeFromDisk(FilePath, DiskEnvelope, DiskStatus)
        && DiskStatus == ELoadStatus::Ok)
    {
        EffectiveRetries = FMath::Max(EffectiveRetries, DiskEnvelope.Retries);
    }

    FEnvelope Envelope;
    Envelope.Version = CurrentSaveVersion;
    Envelope.SavedAt = FDateTime::UtcNow().ToIso8601();
    Envelope.Retries = EffectiveRetries;
    Envelope.bCompleted = MemEnvelope.IsSet() && MemEnvelope.GetValue().bCompleted;
    Envelope.Dusk = Snapshot;
    if (Envelope.Dusk.GetValue().ClapperAt != Ashen::EDayClapperAt::Night
        && Envelope.Dusk.GetValue().ClapperAt != Ashen::EDayClapperAt::Dawn)
    {
        Envelope.Dusk.GetValue().ClapperAt = Ashen::EDayClapperAt::None;
    }

    // A malformed optional wind chain is treated like an old quiet save rather
    // than blocking the whole dusk checkpoint.
    if (Envelope.Dusk.GetValue().WindChain.Active)
    {
        FWindChain Chain = Envelope.Dusk.GetValue().WindChain;
        if (Chain.GustAt >= WindEarlyGustStart && Chain.GustAt < WindEarlyGustStart + WindGustSpan)
        {
            Chain.GustAt += WindEarlyMigration;
        }
        const bool bValidResult = static_cast<uint8>(Chain.Night) <= static_cast<uint8>(EWindResult::Skipped);
        if (!FMath::IsFinite(Chain.GustAt)
            || Chain.GustAt < WindGustStart
            || Chain.GustAt >= WindGustStart + WindGustSpan
            || !bValidResult)
        {
            Chain = FWindChain();
        }
        Envelope.Dusk.GetValue().WindChain = Chain;
    }
    else
    {
        Envelope.Dusk.GetValue().WindChain = FWindChain();
    }
    return WriteEnvelope(Envelope);
}

FWriteResult FStore::SetRetries(const int32 Retries)
{
    if (!MemEnvelope.IsSet())
    {
        return FWriteResult{false, false, false, TEXT("没有可更新的黄昏快照")};
    }
    FEnvelope Envelope = MemEnvelope.GetValue();
    Envelope.Version = CurrentSaveVersion;
    Envelope.Retries = FMath::Max(0, Retries);
    return WriteEnvelope(Envelope);
}

FWriteResult FStore::MarkCompleted()
{
    FEnvelope Envelope;
    if (MemEnvelope.IsSet())
    {
        Envelope = MemEnvelope.GetValue();
    }
    Envelope.Version = CurrentSaveVersion;
    Envelope.SavedAt = FDateTime::UtcNow().ToIso8601();
    Envelope.Retries = MemEnvelope.IsSet() ? FMath::Max(0, MemEnvelope.GetValue().Retries) : 0;
    Envelope.bCompleted = true;
    return WriteEnvelope(Envelope);
}

FWriteResult FStore::ClearProgress()
{
    bool bCompleted = MemEnvelope.IsSet() && MemEnvelope.GetValue().bCompleted;
    bool bDiskCompleted = false;
    if (!bCompleted && ReadDiskCompleted(FilePath, bDiskCompleted) && bDiskCompleted)
    {
        bCompleted = true;
        if (MemEnvelope.IsSet())
        {
            MemEnvelope.GetValue().bCompleted = true;
        }
    }

    if (bCompleted)
    {
        FEnvelope Envelope;
        Envelope.Version = CurrentSaveVersion;
        Envelope.SavedAt = FDateTime::UtcNow().ToIso8601();
        Envelope.Retries = 0;
        Envelope.bCompleted = true;
        return WriteEnvelope(Envelope);
    }

    MemEnvelope.Reset();
    if (FilePath.IsEmpty() || !bStorageAvailable)
    {
        return FWriteResult{true, false, false, UnavailableMessage};
    }

    IFileManager& FileManager = IFileManager::Get();
    if (!FileManager.FileExists(*FilePath))
    {
        LastLoadResult = FLoadResult{ELoadStatus::None, FString()};
        return FWriteResult{true, true, false, FString()};
    }
    if (!FileManager.Delete(*FilePath, false, true, true))
    {
        SetUnavailable();
        return FWriteResult{true, false, false, UnavailableMessage};
    }
    LastLoadResult = FLoadResult{ELoadStatus::None, FString()};
    return FWriteResult{true, true, true, FString()};
}

FWriteResult FStore::WriteEnvelope(const FEnvelope& Envelope)
{
    FEnvelope Effective = Envelope;
    FEnvelope DiskEnvelope;
    ELoadStatus DiskStatus = ELoadStatus::None;
    const bool bHasDiskEnvelope = LoadEnvelopeFromDisk(FilePath, DiskEnvelope, DiskStatus);

    // A second Session can legitimately observe an older in-memory envelope.
    // Never let that stale copy erase an already persisted completion flag.
    if (bHasDiskEnvelope && DiskEnvelope.bCompleted)
    {
        Effective.bCompleted = true;
    }
    MemEnvelope = Effective;

    if (FilePath.IsEmpty() || !bStorageAvailable)
    {
        bStorageAvailable = false;
        return FWriteResult{true, false, false, UnavailableMessage};
    }

    // Idempotent writes: repeated SaveDusk/Complete/NewGame calls with the same
    // logical envelope should not churn savedAt or rewrite the file.
    if (bHasDiskEnvelope && EnvelopesHaveSameContent(DiskEnvelope, Effective))
    {
        // Keep the cache aligned with the bytes actually on disk (not the new
        // would-be savedAt), so a skipped/idempotent write cannot go stale.
        MemEnvelope = DiskEnvelope;
        LastLoadResult = FLoadResult{ELoadStatus::Ok, FString()};
        return FWriteResult{true, true, false, FString()};
    }

    FString Text;
    if (!SerializeEnvelope(Effective, Text))
    {
        return FWriteResult{true, false, false, TEXT("存档序列化失败")};
    }
    if (!TryWriteTextAtomic(FilePath, Text))
    {
        SetUnavailable();
        return FWriteResult{true, false, false, UnavailableMessage};
    }
    LastLoadResult = FLoadResult{ELoadStatus::Ok, FString()};
    return FWriteResult{true, true, true, FString()};
}

void FStore::SetUnavailable()
{
    bStorageAvailable = false;
}

bool FStore::HasSnapshot() const
{
    return MemEnvelope.IsSet() && MemEnvelope.GetValue().Dusk.IsSet();
}

TOptional<FSnapshot> FStore::GetDuskCopy() const
{
    if (!HasSnapshot())
    {
        return TOptional<FSnapshot>();
    }
    return TOptional<FSnapshot>(MemEnvelope.GetValue().Dusk.GetValue());
}

FSession::FSession(FString InFilePath)
    : Store(MoveTemp(InFilePath))
{
    Reload();
}

FLoadResult FSession::Reload()
{
    const FLoadResult Result = Store.Load();
    SyncFromEnvelope();
    return Result;
}

bool FSession::IsCompleted()
{
    const FEnvelope* Envelope = Store.GetEnvelope();
    if (Envelope && Envelope->bCompleted)
    {
        return true;
    }
    if (Store.GetFilePath().IsEmpty())
    {
        return false;
    }

    // Completion is a lifetime flag shared through the file. Refresh a stale
    // session before reporting false so another session's completion is seen.
    Store.Load();
    SyncFromEnvelope();
    Envelope = Store.GetEnvelope();
    return Envelope && Envelope->bCompleted;
}

FWriteResult FSession::SaveDusk(const FSnapshot& Snapshot)
{
    const FWriteResult Result = Store.SaveDusk(Snapshot, Retries);
    SyncFromEnvelope();
    return Result;
}

bool FSession::ContinueDusk(FSnapshot& OutSnapshot)
{
    // Continue/retry are entry points after a pause or failure. Refresh first
    // so a stale Session cannot resurrect a snapshot a newer write removed.
    Store.Load();
    SyncFromEnvelope();
    const TOptional<FSnapshot> Copy = Store.GetDuskCopy();
    if (!Copy.IsSet())
    {
        return false;
    }
    OutSnapshot = Copy.GetValue();
    SyncFromEnvelope();
    return true;
}

bool FSession::RetryNight(FSnapshot& OutSnapshot, const double PlayedToPreserve)
{
    Store.Load();
    SyncFromEnvelope();
    const TOptional<FSnapshot> Copy = Store.GetDuskCopy();
    if (!Copy.IsSet())
    {
        return false;
    }

    const FEnvelope* Envelope = Store.GetEnvelope();
    int32 BaseRetries = Envelope ? FMath::Max(0, Envelope->Retries) : 0;
    FEnvelope DiskEnvelope;
    ELoadStatus DiskStatus = ELoadStatus::None;
    if (LoadEnvelopeFromDisk(Store.GetFilePath(), DiskEnvelope, DiskStatus)
        && DiskStatus == ELoadStatus::Ok)
    {
        BaseRetries = FMath::Max(BaseRetries, DiskEnvelope.Retries);
    }
    Retries = BaseRetries + 1;
    Store.SetRetries(Retries);
    OutSnapshot = Copy.GetValue();
    OutSnapshot.Played = FMath::IsFinite(PlayedToPreserve)
        ? FMath::Max(PlayedToPreserve, OutSnapshot.Played)
        : OutSnapshot.Played;
    SyncFromEnvelope();
    return true;
}

FWriteResult FSession::NewGame()
{
    const FWriteResult Result = Store.ClearProgress();
    SyncFromEnvelope();
    return Result;
}

FWriteResult FSession::Complete()
{
    const FWriteResult Result = Store.MarkCompleted();
    SyncFromEnvelope();
    return Result;
}

void FSession::SyncFromEnvelope()
{
    const FEnvelope* Envelope = Store.GetEnvelope();
    Retries = Envelope ? FMath::Max(0, Envelope->Retries) : 0;
}
} // namespace AshCheckpoint
