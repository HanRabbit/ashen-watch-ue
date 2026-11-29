#pragma once

#include "CoreMinimal.h"
#include "AshCollision.h"
#include "AshLevel.h"
#include "AshWindChain.h"
#include "AshReliefWatch.h"

namespace Ashen
{
/** A watch is chosen at departure and travels with its dusk checkpoint. */
enum class EWatchDifficulty : uint8 { Keeper, Watchman, LongNight };

struct FWatchRules
{
	double WickBurn;
	double OutdoorCold;
	double StrikeWarning;
};
constexpr FWatchRules WatchRules(EWatchDifficulty Difficulty)
{
	switch (Difficulty)
	{
	case EWatchDifficulty::Keeper:    return {0.70, 0.65, 1.35};
	case EWatchDifficulty::LongNight: return {1.30, 1.35, 0.80};
	default:                          return {1.00, 1.00, 1.00};
	}
}

/** Full playable phase order. Dusk and Night are simulated, not hand-off stubs. */
enum class EDayPhase : uint8
{
	Tutorial = 0,
	Day = 1,
	Dusk = 2,
	Night = 3,
	Dawn = 4,
	Ended = 5,
	Failed = 6,
};

enum class ERepairId : uint8
{
	Lamp = 0,
	Gate = 1,
	Bolt = 2,
	None = 255,
};

/**
 * Original INTERACTS ids. The first twenty values keep their original numeric
 * order; wind-chain points are appended after them, and None stays 255.
 */
enum class EInteractId : uint8
{
	Lantern = 0,
	Board = 1,
	Refuel = 2,
	Hearth = 3,
	Woodpile = 4,
	Pot = 5,
	GhDoor = 6,
	Bolt = 7,
	Bell = 8,
	Shelf = 9,
	Lamp = 10,
	Gate = 11,
	Crate = 12,
	ChapelFront = 13,
	Flask = 14,
	Chest = 15,
	Cellar = 16,
	Cot = 17,
	BrazierChapel = 18,
	BrazierSide = 19,
	WindChainPull = 20,
	WindChainHook = 21,
	SignalPost = 22,
	None = 255,
};

enum class EDayEventKind : uint8
{
	Toast = 0,
	Sfx = 1,
	Phase = 2,
	Snapshot = 3,
	UiBoard = 4,
	UiRepair = 5,
	Handoff = 6,
	Subtitle = 7,
	Hurt = 8,
	Quest = 9,
	Noise = 10,
};

/** Night noise kinds match the original ghosts.ts Noise kinds and radii. */
enum class ENightNoiseKind : uint8
{
	Sprint = 0,
	Gate = 1,
	Chest = 2,
	Door = 3,
};

struct FDayInventory
{
	int32 Wood = 0;
	int32 Iron = 0;
	int32 Oil = 0;
	int32 Meal = 0;
};

struct FDayRepairs
{
	bool Lamp = false;
	bool Gate = false;
	bool Bolt = false;
};

struct FDayTaken
{
	bool Shelf = false;
	bool Crate = false;
	bool Flask = false;
	bool Food = false;
};

struct FDayHearth
{
	bool Lit = true;
	double Burn = 0.0;
};

struct FDayBraziers
{
	/** Remaining burn seconds; zero means unlit. */
	double Chapel = 0.0;
	double Side = 0.0;
};

struct FDayEvent
{
	EDayEventKind Kind = EDayEventKind::Toast;
	FString Id;
	FString Text;
	EDoorId DoorSource = EDoorId::None; // presentation anchor; not an AI noise
};

/** A noise generated after the frame's doors/chest/sprint resolution. */
struct FNightNoise
{
	ENightNoiseKind Kind = ENightNoiseKind::Door;
	double X = 0.0;
	double Y = 0.0;
	double Z = 0.0;
	EFloor Floor = EFloor::F1;
	double Radius = 0.0;

	FNightNoise() = default;

	FNightNoise(
		const ENightNoiseKind InKind,
		const double InX,
		const double InY,
		const double InZ,
		const EFloor InFloor,
		const double InRadius)
		: Kind(InKind), X(InX), Y(InY), Z(InZ), Floor(InFloor), Radius(InRadius)
	{
	}

	/** Compatibility order used by the Pawn/ghost coordinator initializer. */
	FNightNoise(
		const double InX,
		const double InY,
		const double InZ,
		const EFloor InFloor,
		const double InRadius,
		const ENightNoiseKind InKind)
		: Kind(InKind), X(InX), Y(InY), Z(InZ), Floor(InFloor), Radius(InRadius)
	{
	}
};

/** Original quest.clapperAt, kept for the ending summary. */
enum class EDayClapperAt : uint8
{
	None = 0,
	Night = 1,
	Dawn = 2,
};

/**
 * Pure simulation state. Coordinates in the API use the original Three.js
 * convention in metres: X east, Y up, Z north, yaw radians (zero faces +Z).
 *
 * Public pause/UI fields:
 * - BoardOpen is true while the board panel is open. Only CloseBoard() marks
 *   BoardRead; merely opening the board does not complete the tutorial.
 * - OpenRepair is the confirmation panel currently open. Setting it pauses
 *   the simulation without spending materials.
 * - bExternalPause lets a Pawn's pause/settings/menu layer hold the clock.
 * - Health/Cold/HurtFlash are exposed so the Pawn can bind HUD and hurt FX.
 *
 * Ghost ownership remains outside AshenSim. The Pawn supplies door blocking
 * through SetGhostDoorBlocked(), supplies FNightGhostState to the night
 * survival step, and consumes PendingNoises for its ghost UpdateGhosts call.
 */
struct FDayState
{
	EWatchDifficulty Difficulty = EWatchDifficulty::Watchman;
	EDayPhase Phase = EDayPhase::Tutorial;

	/** Phase-local active seconds. Tutorial/Dawn do not advance it. */
	double Clock = 0.0;
	/** Active seconds accumulated since the original newWorld() spawn. */
	double Total = 0.0;
	/** Active seconds played this run, including tutorial and dawn; fast-forward does not add. */
	double Played = 0.0;
	/** Night-only active seconds used by ghost attack spacing. */
	double NightT = 0.0;
	/** Consecutive seconds in a warm gatehouse safe from ghost threat. */
	double SafeT = 0.0;

	FDoors Doors;

	/** Public bools requested by the Pawn integration. */
	bool HasLantern = false;
	bool LanternOn = false;
	bool LanternRaised = false;
	bool BoardOpen = false;
	bool BoardRead = false;

	double LanternOil = 60.0;

	FDayInventory Inv;
	FDayRepairs Repairs;
	FDayTaken Taken;
	FDayHearth Hearth;
	FDayBraziers Braziers;

	/** Quest state. HasClapper is the single source of truth for carrying it. */
	bool HasClapper = false;
	bool ChestTaken = false;
	bool ReturnedBeforeDawn = false;
	bool Installed = false;
	bool Rung = false;
	EDayClapperAt ClapperAt = EDayClapperAt::None;
	/** Set once by the ghost module when it first teaches the raise-lantern counter. */
	bool RaiseHint = false;

	/** Fixed-light remaining burn seconds. */
	double LampBurn = 0.0;

	bool Bolted = false;
	bool DuskWarned = false;
	/** True once dusk has been reached; cleared when night begins. */
	bool DuskHandoffReady = false;
	/** The save layer should take one dusk snapshot when this becomes true. */
	bool DuskSnapshotPending = false;
	/** The night owner has been requested/started, including same-frame hearth hand-off. */
	bool NightHandoffRequested = false;

	/** Wind-chain state owned by AshWindChain.h/.cpp. */
	FWindChain WindChain;
	FReliefWatch Relief;
	bool bPlayableHoldInput = false; // transient; historical browser replays have no held-use channel
	bool UsesHearthHold() const { return bPlayableHoldInput || Relief.Chapter != EReliefChapter::Legacy; }

	ERepairId OpenRepair = ERepairId::None;

	/** Presentation-facing values. Ghost hit/cold damage writes Health. */
	double Health = 100.0;
	double Cold = 0.0;
	/** HUD hurt-flash seconds; decremented once per active frame. */
	double HurtFlash = 0.0;
	/** Failure text retained for the Failed screen. */
	FString FailReason;

	/** Convenience for simple HUDs; PendingEvents remains the lossless queue. */
	FString LastToast;
	/** UI/audio/phase/quest requests emitted since the caller last drained them. */
	TArray<FDayEvent> PendingEvents;
	/** Night noises for the Pawn to hand to the ghost update this frame. */
	TArray<FNightNoise> PendingNoises;

	/**
	 * Transient (never serialized) dusk-snapshot hook. EnterDusk() calls it
	 * after setting the dusk phase and zeroing Clock, before burning fuel; the caller captures its live Walker/aim and
	 * writes the save immediately. Function-pointer form intentionally avoids a
	 * TFunction dependency in the standalone parity shim.
	 */
	void (*OnDuskSnapshot)(void*, const FDayState&) = nullptr;
	void* SnapshotUser = nullptr;

	/**
	 * Runtime ghost bridge. The Pawn refreshes this before interactions/ghost
	 * update. Bits use (1 << static_cast<uint8>(EDoorId)).
	 */
	uint8 GhostDoorBlockMask = 0;
	/** Incremented when doors/bolts/lights change; ghost path caches may compare it. */
	int32 GhostNavRevision = 0;

	/** One-accepted-step transition flags consumed by the Pawn's ghost scheduler. */
	bool bNightStartedThisStep = false;
	bool bDawnStartedThisStep = false;
	/**
	 * Original step() captures `night` after advancePhase and keeps it through
	 * actions (including a same-frame hearth fast-forward to Dawn). AshNight
	 * reads this transient flag to apply that one captured night-survival block.
	 */
	bool bNightFrameCaptured = false;

	/** Menu/board/repair/external pause. Movement/Pawn ownership remains outside. */
	bool bExternalPause = false;

	/** True between BeginDayStep() and EndDayStep() in the same fixed frame. */
	bool bDayStepActive = false;
	/** True on the frame whose BeginDayStep() crossed into dusk. */
	bool bDuskBoundaryThisStep = false;
	/** Internal idempotence for the split action/burn/move sequence. */
	bool bHeldLanternBurnedThisStep = false;
	bool bNightSurvivalStepApplied = false;

	bool IsTerminal() const
	{
		return Phase == EDayPhase::Ended || Phase == EDayPhase::Failed;
	}

	bool IsUiPaused() const
	{
		return BoardOpen || OpenRepair != ERepairId::None || bExternalPause;
	}

	/** Actions are valid after BeginDayStep() until the action ends the run. */
	bool IsActionWindowOpen() const
	{
		return bDayStepActive && !IsTerminal();
	}
};

struct FDayTarget
{
	EInteractId Id = EInteractId::None;
	FString Label;
	FString Reason;
	bool bEnabled = false;

	bool IsValid() const
	{
		return Id != EInteractId::None;
	}
};

inline constexpr double DayFixedDt = 1.0 / 60.0;
inline constexpr double DayLength = 360.0;
inline constexpr double DuskWarnAt = 300.0;
inline constexpr double DuskLength = 90.0;
inline constexpr double PlayerRadius = 0.35;
inline constexpr double PlayerInteractDist = 2.0;
inline constexpr double PlayerInteractHalfAngle = 1.3962634015954636; // 80 degrees
inline constexpr double LanternStartOil = 60.0;
inline constexpr double LanternOilPerUnit = 100.0;
inline constexpr double LanternMaxOil = 300.0;
inline constexpr double LanternRaiseMultiplier = 3.0;
/** Oil is stored as original-balance wick units. A duration shown to the player is not a raw tank level. */
constexpr double WickSeconds(double Oil, EWatchDifficulty Difficulty, bool Raised = false)
{
	return Oil / (WatchRules(Difficulty).WickBurn * (Raised ? LanternRaiseMultiplier : 1.0));
}
inline constexpr double LanternRaiseStartCost = 3.0;
inline constexpr double WallLampBurnTime = 180.0;
inline constexpr double BrazierBurnTime = 180.0;
inline constexpr double NonNightColdRecovery = 2.0;

ASHENSIM_API FDayState NewDayState();

/** The same pickTarget()/describe() result used by TargetPrompt(). */
ASHENSIM_API FDayTarget PickDayTarget(
	const FDayState& State,
	double X,
	double Y,
	double Z,
	EFloor Floor,
	double Yaw);

/**
 * Empty when no target is visible. Enabled targets return Label. Disabled
 * targets return "Label：Reason", matching the original deny-toast wording.
 */
ASHENSIM_API FString TargetPrompt(
	const FDayState& State,
	double X,
	double Y,
	double Z,
	EFloor Floor,
	double Yaw);

/** Uses PickDayTarget(), then applies the enabled interaction to State. */
ASHENSIM_API void Interact(
	FDayState& State,
	double X,
	double Y,
	double Z,
	EFloor Floor,
	double Yaw);

/** Tutorial board panel action. This is the only operation that marks BoardRead. */
ASHENSIM_API bool CloseBoard(FDayState& State);

/** Confirmation action. Returns false and leaves State unchanged on failure. */
ASHENSIM_API bool ConfirmRepair(FDayState& State, ERepairId Id);

/** Returns from a repair confirmation without changing inventory or repairs. */
ASHENSIM_API void CancelRepair(FDayState& State);

/** F action equivalent. Will not light a zero-oil lantern. */
ASHENSIM_API void ToggleLantern(FDayState& State);

/**
 * Hold-right-mouse equivalent. The first raising transition spends the start
 * cost immediately.
 */
ASHENSIM_API void SetLanternRaised(FDayState& State, bool bRaised);

/** H/toolbar equivalent, including the original heal and cold-halving rule. */
ASHENSIM_API void EatMeal(FDayState& State);

/**
 * Public burn primitive used by both EndDayStep and AshNight fast-forward.
 * Raised lanterns burn at 3x only when bScaleForRaised is true; original
 * fast-forward deliberately burns at the unraised one-second rate.
 */
ASHENSIM_API void BurnLanternSeconds(FDayState& State, double Seconds, bool bScaleForRaised = true);

/**
 * First half of the original step() order. Performs the full phase clock,
 * dusk/night/dawn transitions, hurt-flash decay and fixed light/hearth burn
 * before Pawn/actions. A board/repair/external pause freezes the frame.
 *
 * Recommended full order:
 *   BeginDayStep
 *   interact / confirmRepair / closeBoard / toggleLantern / eat actions
 *   SetLanternRaised
 *   ApplyHeldLanternBurn
 *   movement
 *   TickNightSurvival (AshNight.h)
 *   Pawn ghost UpdateGhosts (after applying bNight/bDawn transition flags)
 *   EndDayStep
 *   drain events/noises
 *
 * EndDayStep() calls ApplyHeldLanternBurn() if it was not called earlier, so
 * the existing Pawn sequence keeps its current day-frame behavior.
 */
ASHENSIM_API void BeginDayStep(FDayState& State, double Dt);

/**
 * Burns the held lantern once for this accepted step. Safe to call before or
 * after movement; EndDayStep() calls it defensively if omitted.
 */
ASHENSIM_API void ApplyHeldLanternBurn(FDayState& State, double Dt);

/**
 * Second/final half. Recovers non-night cold, burns the held lantern if needed,
 * and converts Health <= 0 into EDayPhase::Failed. Call after ghost update.
 * Does nothing if BeginDayStep() did not start this frame.
 */
ASHENSIM_API void EndDayStep(FDayState& State, double Dt);

/**
 * Empty-input wrapper: BeginDayStep(), SetLanternRaised(false), EndDayStep().
 * It advances all phase clocks but has no Pawn position, so callers that need
 * night cold/safeT must additionally call TickNightSurvival() with FWalker.
 */
ASHENSIM_API void TickDay(FDayState& State, double Dt);

ASHENSIM_API bool CanRepairNow(const FDayState& State);
ASHENSIM_API int32 RepairWoodCost(ERepairId Id);
ASHENSIM_API int32 RepairIronCost(ERepairId Id);
ASHENSIM_API FString RepairName(ERepairId Id);

/** Short HUD objective for the current full phase. */
ASHENSIM_API FString DayObjective(const FDayState& State);

/** Moves PendingEvents into OutEvents and clears the state queue. */
ASHENSIM_API void DrainDayEvents(FDayState& State, TArray<FDayEvent>& OutEvents);

} // namespace Ashen
