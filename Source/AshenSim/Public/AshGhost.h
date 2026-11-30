#pragma once

#include "AshDay.h"
#include "AshNight.h"
#include "AshNav.h"
#include "AshTraversal.h"

namespace Ashen
{
enum class EGhostKind : uint8
{
	Grey = 0,
	Wraith = 1,
};

enum class EGhostMode : uint8
{
	Patrol = 0,
	Investigate = 1,
	Alert = 2,
	Chase = 3,
	Windup = 4,
	Recover = 5,
	Recoil = 6,
	Flee = 7,
	Bang = 8,
	Dissolve = 9,
	Gone = 10,
};

/** Reuse the shared Day/Night noise contract; no parallel enum is maintained. */
using EGhostNoiseKind = ENightNoiseKind;

enum class EGhostEventKind : uint8
{
	Sfx = 0,
	Subtitle = 1,
	Hurt = 2,
	Toast = 3,
};

struct FGhostKindConfig
{
	double PatrolSpeed = 0.0;
	double ChaseSpeed = 0.0;
	double SightLit = 0.0;
	double SightDark = 0.0;
	double FovHalf = 0.0;
	double Windup = 0.0;
	double Recover = 0.0;
	double Damage = 0.0;
	double AttackRange = 0.0;
	double RepelRange = 0.0;
	double DoorBangSecs = 0.0;
	double DoorEnterPause = 0.0;
	double FlankOffset = 0.0;
};

struct FGhostNoiseConfig
{
	double Sprint = 0.0;
	double Gate = 0.0;
	double Chest = 0.0;
	double Door = 0.0;
};

struct FGhostConfig
{
	double Radius = 0.0;
	double SharedAttackGap = 0.0;
	double PerceiveHz = 0.0;
	double RepelDuration = 0.0;
	double RepelCueGap = 0.0;
	double GiveUpAfter = 0.0;
	double RepelHoldMargin = 0.0;
	double CowedSecs = 0.0;
	double AlertPause = 0.0;
	double LoseSightAfter = 0.0;
	double HitRange = 0.0;
	double DissolveSecs = 0.0;
	FGhostKindConfig Grey;
	FGhostKindConfig Wraith;
	FGhostNoiseConfig Noise;
};

/**
 * One-frame sound input, in the original Three.js simulation frame. Field
 * order is intentionally {X,Y,Z,Floor,Radius,Kind} for the thin AshRun bridge.
 * UpdateGhosts also accepts FDayState::PendingNoises directly.
 */
struct FGhostNoise
{
	double X = 0.0;
	double Y = 0.0;
	double Z = 0.0;
	EFloor Floor = EFloor::F1;
	double Radius = 0.0;
	EGhostNoiseKind Kind = EGhostNoiseKind::Door;
};

/** UI/audio output; coordinates are present when the event is positional. */
struct FGhostEvent
{
	EGhostEventKind Kind = EGhostEventKind::Sfx;
	FString Id;
	FString Text;
	double X = 0.0;
	double Y = 0.0;
	double Z = 0.0;
	double Value = 0.0;
};

struct FGhostAttackPermit
{
	bool bHasHolder = false;
	EGhostKind Holder = EGhostKind::Grey;
	bool bHasLast = false;
	EGhostKind Last = EGhostKind::Grey;
	double LastRelease = -100.0;
};

/** Rendering can read this state directly; Path is the live node route in sim metres. */
struct FGhostState
{
	EGhostKind Kind = EGhostKind::Grey;
	EGhostMode Mode = EGhostMode::Patrol;
	double X = 0.0;
	double Y = 0.0;
	double Z = 0.0;
	EFloor Floor = EFloor::F1;
	double Yaw = 0.0;

	/** Active seconds in the current mode. */
	double T = 0.0;
	int32 PatrolIdx = 0;
	TArray<FGhostNavPoint> Path;

	bool bHasGoal = false;
	double GoalX = 0.0;
	double GoalZ = 0.0;

	bool bHasLastKnown = false;
	double LastKnownX = 0.0;
	double LastKnownZ = 0.0;

	bool bCanSee = false;
	double LoseT = 0.0;
	double SenseT = 0.0;
	double RepathT = 0.0;
	double StuckT = 0.0;
	double RepelCd = 0.0;
	double LightT = 0.0;
	double Cowed = 0.0;
	bool bSawSprint = false;
	double FlankSide = 1.0;
	bool bBangOpens = false;
	bool bWaiting = false;
};

struct FGhostWorld
{
	TArray<FGhostState> Ghosts;
	FGhostAttackPermit Attack;

	/** Queue before UpdateGhosts(); consumed by that update. */
	TArray<FGhostNoise> Noises;
	/** Retained until the presentation drains it. */
	TArray<FGhostEvent> Events;

	bool bInvalidatePathsRequested = false;
	/** Mirrors FDayState::GhostNavRevision so door/light changes invalidate routes once. */
	uint32 LastNavRevision = 0;
};

ASHENSIM_API const FGhostConfig& GetGhostConfig();
ASHENSIM_API double GhostNoiseRadius(EGhostNoiseKind Kind);

ASHENSIM_API FGhostState CreateGhostState(EGhostKind Kind);
/** Clears the previous encounter, spawns grey then wraith, and resets the permit. */
ASHENSIM_API void ResetGhosts(FGhostWorld& World);

/**
 * Runs one fixed simulation step after TickNightSurvival and before EndDayStep.
 * NightT/SafeT/HurtFlash decay and the Failed commit stay owned by Day/Night.
 * Consumes Day.PendingNoises plus World.Noises; leaves World.Events for Pawn.
 */
ASHENSIM_API void UpdateGhosts(
	FGhostWorld& World,
	FDayState& Day,
	const FWalker& Walker,
	double Dt, const FCollisionBoxes* Dressing = nullptr);

ASHENSIM_API void DissolveGhosts(FGhostWorld& World);
ASHENSIM_API bool GhostThreatens(const FGhostState& Ghost);
/** Same lit test the shades use for sight: carried flame, a burning fixed light, or the warm gatehouse. */
ASHENSIM_API bool PlayerStandsInLight(const FDayState& Day, const FWalker& Walker);
ASHENSIM_API void InvalidateGhostPaths(FGhostWorld& World);

ASHENSIM_API void QueueGhostNoise(FGhostWorld& World, const FGhostNoise& Noise);
ASHENSIM_API void ClearGhostNoises(FGhostWorld& World);
ASHENSIM_API void ConsumeGhostEvents(FGhostWorld& World, TArray<FGhostEvent>& OutEvents);

ASHENSIM_API FGhostState* FindGhostState(FGhostWorld& World, EGhostKind Kind);
ASHENSIM_API const FGhostState* FindGhostState(const FGhostWorld& World, EGhostKind Kind);
ASHENSIM_API double GhostDissolveAlpha(const FGhostState& Ghost);

/** Snapshot for AshNight::TickNightSurvival(); call before this frame's UpdateGhosts(). */
ASHENSIM_API FNightGhostState MakeNightGhostState(const FGhostWorld& World);

/**
 * Refreshes Day.GhostDoorBlockMask from current ghost bodies. Call before the
 * frame's interaction/action window so Day can preserve close-door denial.
 */
ASHENSIM_API void SyncGhostDoorBlockMask(FDayState& Day, const FGhostWorld& World);

// Current Web working-tree additions for the optional wind-chain event.
inline constexpr double WindChainHearRange = 10.0;

ASHENSIM_API bool WindChainEngaged(const FGhostWorld& World);
ASHENSIM_API bool WindChainUnderThreat(
	const FGhostWorld& World,
	const FDayState& Day,
	const FWalker& Walker);
ASHENSIM_API void InvestigateWindChain(FGhostWorld& World, const FDayState& Day);

} // namespace Ashen
