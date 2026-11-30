#pragma once

#include "AshDay.h"
#include "AshTraversal.h"

namespace Ashen
{
/** Original config.ts PHASE/HEARTH values for the night loop. */
inline constexpr double NightLength = 360.0;
inline constexpr double DuskRingAt = 84.0; // DuskLength - 6
inline constexpr double HearthNightBurn = 240.0;
inline constexpr double HearthWoodBonus = 160.0;
inline constexpr double HearthWarmRate = 2.0;
inline constexpr double HearthColdRate = 1.0;
inline constexpr double HearthColdThreshold = 160.0;
inline constexpr double HearthColdDamagePerSecond = 1.0;
inline constexpr double HearthFastForwardSafeSecs = 10.0;
inline constexpr double OpenWalkColdFactor = 1.5;
inline constexpr double GhostHitFlashSeconds = 0.6;
inline constexpr double GhostNoiseSprintRadius = 9.0;
inline constexpr double GhostNoiseGateRadius = 14.0;
inline constexpr double GhostNoiseChestRadius = 40.0;
inline constexpr double GhostNoiseDoorRadius = 6.0;
/** Repair tactics: each fixed facility changes the night in its own way. */
inline constexpr double LampLightColdFactor = 0.5;   // standing in the lit wall-lamp island
inline constexpr double BoltedHearthBurnFactor = 0.75; // a barred door keeps the draught off the fire
inline constexpr double GateSlamRepelRadius = 7.0;   // shades this close to a slammed iron gate lose the trail

/**
 * Ghost-owned threat snapshot for one post-movement survival step.
 * - bThreatens: GhostThreatens() over any non-gone/non-dissolve ghost.
 * - bInGatehouse: any live ghost on 1F in the gatehouse region, regardless
 *   of mode. The original playerSafe() rejects both conditions.
 *
 * The Pawn must also refresh FDayState::GhostDoorBlockMask with
 * SetGhostDoorBlocked() before interactions so closing a door over a ghost
 * keeps the original denial.
 */
struct FNightGhostState
{
	bool bThreatens = false;
	bool bInGatehouse = false;
};

struct FFastForwardStatus
{
	bool bOk = false;
	FString Reason;
};

/**
 * Called from AshDay.cpp when Dusk ends or the hearth hand-off interaction is
 * used. It resets NightT/SafeT, lights a full night hearth, and sets
 * bNightStartedThisStep so the Pawn can call ResetGhosts() before
 * UpdateGhosts().
 */
ASHENSIM_API void EnterNight(FDayState& State);

/**
 * Called at 6:00 night or by fast-forward. Sets bDawnStartedThisStep so the
 * Pawn can call DissolveGhosts() before the same frame's UpdateGhosts().
 */
ASHENSIM_API void EnterDawn(FDayState& State);

/** Converts Health <= 0 (or an explicit reason) into EDayPhase::Failed. */
ASHENSIM_API void FailNight(FDayState& State, const FString& Reason = FString());

/** Exact original inWarmZone(): lit hearth + 1F gatehouse. */
ASHENSIM_API bool InWarmZone(const FDayState& State, const FWalker& Walker);

/** Warm gatehouse plus no threatening/occupying ghost, as original playerSafe(). */
ASHENSIM_API bool PlayerSafe(
	const FDayState& State,
	const FWalker& Walker,
	const FNightGhostState& Ghosts);

/** Exact original fastForwardStatus() reasons and ordering. */
ASHENSIM_API FFastForwardStatus FastForwardStatus(const FDayState& State);

/**
 * Instant hearth wait-to-dawn. Advances Total/NightT by the remaining night,
 * burns hearth/lamp/brazier/lantern time, clears Cold, and enters Dawn.
 * Played is intentionally unchanged (original fast-forward is not real time).
 */
ASHENSIM_API bool TryFastForward(FDayState& State);

/**
 * Original post-movement cold/safeT/quest step. It does not move the player or
 * update ghosts; call after movement and before the Pawn's UpdateGhosts().
 * Cold damage only writes Health/FailReason; EndDayStep() commits Failed.
 */
ASHENSIM_API void TickNightSurvival(
	FDayState& State,
	const FWalker& Walker,
	double Dt,
	const FNightGhostState& Ghosts);

/** Ghost strike hook. Sets Health, HurtFlash=.6, FailReason and a Hurt event. */
ASHENSIM_API void ApplyGhostHit(FDayState& State, double Damage, const FString& FailReason);

/** Refreshes one ghost-body door block bit for the next interaction frame. */
ASHENSIM_API void SetGhostDoorBlocked(FDayState& State, EDoorId Door, bool bBlocked);
ASHENSIM_API bool IsGhostDoorBlocked(const FDayState& State, EDoorId Door);

/** Queues an original ghosts.ts noise only while Phase == Night. */
ASHENSIM_API void EnqueueNightNoise(
	FDayState& State,
	ENightNoiseKind Kind,
	double X,
	double Y,
	double Z,
	EFloor Floor,
	double Radius);

/** Convenience for a sprinting Walker; the Pawn only calls this while sprinting. */
ASHENSIM_API void EnqueueSprintNoise(FDayState& State, const FWalker& Walker);

/** Moves PendingNoises into OutNoises and clears the queue. */
ASHENSIM_API void DrainNightNoises(FDayState& State, TArray<FNightNoise>& OutNoises);

} // namespace Ashen
