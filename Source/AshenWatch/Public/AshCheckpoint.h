#pragma once

#include "CoreMinimal.h"
#include "AshDay.h"
#include "AshTraversal.h"
#include "Misc/Optional.h"

namespace AshCheckpoint
{
/** The Three.js save envelope is currently v3; v2 can be migrated in memory. */
inline constexpr int32 CurrentSaveVersion = 3;
inline constexpr int32 OldestCompatibleVersion = 2;

enum class ELoadStatus : uint8
{
    None,
    Ok,
    Corrupt,
    Version,
    Unavailable,
};

/** Use the simulation-owned types so Day/WindChain mapping stays lossless. */
using EWindResult = Ashen::EWindResult;
using FWindChain = Ashen::FWindChain;

/**
 * A self-contained dusk snapshot. Position and phase live here so checkpoint
 * loading never depends on a Pawn's current transform or a live Day object.
 *
 * CaptureDusk() normalises the callback's pre-transition Day state to the
 * actual dusk start (Phase=Dusk, Clock=0). ApplyDusk() writes every serialised
 * Day field back and repairs unsafe saved positions.
 */
struct FSnapshot
{
    Ashen::EReliefChapter Chapter = Ashen::EReliefChapter::Legacy;
    Ashen::EWatchDifficulty Difficulty = Ashen::EWatchDifficulty::Watchman;
    Ashen::EDayPhase Phase = Ashen::EDayPhase::Dusk;
    double Clock = 0.0;
    double Total = 0.0;
    double NightT = 0.0;
    double SafeT = 0.0;
    double Played = 0.0;
    double HurtFlash = 0.0;

    Ashen::FWalker Walker;
    double Yaw = 0.0;
    double Pitch = 0.0;
    double Health = 100.0;
    double Cold = 0.0;
    bool Moving = false;
    bool Sprinting = false;

    bool DuskWarned = false;
    Ashen::FDoors Doors;

    bool HasLantern = false;
    bool LanternOn = false;
    bool LanternRaised = false;
    bool BoardRead = false;
    double LanternOil = Ashen::LanternStartOil;

    Ashen::FDayInventory Inv;
    Ashen::FDayRepairs Repairs;
    Ashen::FDayTaken Taken;
    Ashen::FDayHearth Hearth;
    Ashen::FDayBraziers Braziers;

    double LampBurn = 0.0;
    bool Bolted = false;

    bool HasClapper = false;
    bool ChestTaken = false;
    bool ReturnedBeforeDawn = false;
    bool Installed = false;
    bool Rung = false;
    Ashen::EDayClapperAt ClapperAt = Ashen::EDayClapperAt::None;
    bool RaiseHint = false;
    FString FailReason;

    FWindChain WindChain;
};

struct FEnvelope
{
    int32 Version = CurrentSaveVersion;
    FString SavedAt;
    int32 Retries = 0;
    bool bCompleted = false;
    TOptional<FSnapshot> Dusk;
};

struct FLoadResult
{
    ELoadStatus Status = ELoadStatus::None;
    FString Message;

    bool IsOk() const { return Status == ELoadStatus::Ok; }
};

struct FWriteResult
{
    /** The in-memory envelope accepted the change. */
    bool bAccepted = false;
    /** The same envelope is present in the checkpoint file. */
    bool bPersisted = false;
    /** True only when this operation rewrote the file contents. */
    bool bChanged = false;
    FString Message;
};

ASHENWATCH_API FString DefaultSavePath();

ASHENWATCH_API FString LoadStatusMessage(ELoadStatus Status);

/** Copy every serialisable Day field and the live Pawn pose into a dusk snapshot. */
ASHENWATCH_API FSnapshot CaptureDusk(
    const Ashen::FDayState& Day,
    const Ashen::FWalker& Walker,
    double Yaw,
    double Pitch);

/**
 * Apply every serialisable Day field and pose. The saved position is validated
 * like restoreWorld(): invalid/blocked positions fall back to the nearest
 * authored nav node, then snap to SupportY(). Health/yaw/pitch are clamped.
 */
ASHENWATCH_API void ApplyDusk(
    const FSnapshot& Snapshot,
    Ashen::FDayState& InOutDay,
    Ashen::FWalker& InOutWalker,
    double& OutYaw,
    double& OutPitch);

/**
 * File-backed checkpoint store with an in-memory fallback. Empty FilePath is
 * explicitly memory-only, which is useful for tests and storage failure UX.
 */
class ASHENWATCH_API FStore
{
public:
    explicit FStore(FString InFilePath = DefaultSavePath());

    /** Re-read the file and replace the cached envelope on success. */
    FLoadResult Load();

    FWriteResult SaveDusk(const FSnapshot& Snapshot, int32 Retries = 0);
    FWriteResult SetRetries(int32 Retries);
    FWriteResult MarkCompleted();
    FWriteResult ClearProgress();

    const FEnvelope* GetEnvelope() const { return MemEnvelope.IsSet() ? &MemEnvelope.GetValue() : nullptr; }
    bool HasSnapshot() const;
    TOptional<FSnapshot> GetDuskCopy() const;

    bool IsStorageAvailable() const { return bStorageAvailable; }
    const FString& GetFilePath() const { return FilePath; }
    const FLoadResult& GetLastLoadResult() const { return LastLoadResult; }

private:
    FWriteResult WriteEnvelope(const FEnvelope& Envelope);
    void SetUnavailable();

    FString FilePath;
    bool bStorageAvailable = true;
    TOptional<FEnvelope> MemEnvelope;
    FLoadResult LastLoadResult;
};

/**
 * Session-level continue/retry/new-game policy matching src/sim/session.ts.
 * The actual Day/Pawn state remains owned by gameplay code.
 */
class ASHENWATCH_API FSession
{
public:
    explicit FSession(FString InFilePath = DefaultSavePath());

    FLoadResult Reload();
    bool HasSnapshot() const { return Store.HasSnapshot(); }
    bool IsStorageAvailable() const { return Store.IsStorageAvailable(); }
    int32 GetRetries() const { return Retries; }
    /** Refresh from disk when the in-memory completion flag is stale. */
    bool IsCompleted();

    FWriteResult SaveDusk(const FSnapshot& Snapshot);
    bool ContinueDusk(FSnapshot& OutSnapshot);
    bool RetryNight(FSnapshot& OutSnapshot, double PlayedToPreserve = 0.0);
    FWriteResult NewGame();
    FWriteResult Complete();

    FStore& GetStore() { return Store; }
    const FStore& GetStore() const { return Store; }
    const FLoadResult& GetLastLoadResult() const { return Store.GetLastLoadResult(); }

private:
    void SyncFromEnvelope();

    FStore Store;
    int32 Retries = 0;
};
} // namespace AshCheckpoint
