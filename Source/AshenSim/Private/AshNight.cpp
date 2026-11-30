#include "AshNight.h"
#include "AshNav.h"

#include <algorithm>
#include <cmath>

namespace Ashen
{
namespace
{
FString FormatNightClock(const double Seconds)
{
	const double Rounded = std::ceil(Seconds > 0.0 ? Seconds : 0.0);
	const int32 Total = static_cast<int32>(Rounded);
	return FString::Printf(TEXT("%d:%02d"), Total / 60, Total % 60);
}

void QueueNightEvent(FDayState& State, const EDayEventKind Kind, const FString& Id = FString(), const FString& Text = FString())
{
	State.PendingEvents.Add(FDayEvent{Kind, Id, Text});
}

void NightToast(FDayState& State, const FString& Text)
{
	State.LastToast = Text;
	QueueNightEvent(State, EDayEventKind::Toast, FString(), Text);
}

void NightPhaseEvent(FDayState& State, const TCHAR* Id)
{
	QueueNightEvent(State, EDayEventKind::Phase, FString(Id), FString());
}

void NightQuestEvent(FDayState& State)
{
	QueueNightEvent(State, EDayEventKind::Quest, FString(), FString());
}

bool IsNightTerminalPhase(const EDayPhase Phase)
{
	return Phase == EDayPhase::Ended || Phase == EDayPhase::Failed;
}
} // namespace

void EnterNight(FDayState& State)
{
	State.Phase = EDayPhase::Night;
	State.Clock = 0.0;
	State.NightT = 0.0;
	State.SafeT = 0.0;
	State.Hearth = FDayHearth{true, HearthNightBurn};
	State.Cold = 0.0;
	State.FailReason = FString();
	State.DuskHandoffReady = false;
	State.NightHandoffRequested = true;
	State.bNightStartedThisStep = true;
	State.bDawnStartedThisStep = false;
	NightPhaseEvent(State, TEXT("night"));
	NightToast(State, State.Relief.Chapter == EReliefChapter::Relief
		? TEXT("第二守入夜。去西步道取信火，或先去地下封门接名册。") : TEXT("入夜了。礼拜堂的祭台匣已开启——取回钟舌"));
}

void EnterDawn(FDayState& State)
{
	if (IsNightTerminalPhase(State.Phase))
	{
		return;
	}
	State.Phase = EDayPhase::Dawn;
	State.Clock = 0.0;
	State.NightHandoffRequested = false;
	State.bDawnStartedThisStep = true;
	NightPhaseEvent(State, TEXT("dawn"));
	NightToast(State,
		State.Relief.Chapter == EReliefChapter::Relief ? TEXT("天亮了，鬼影已退。未完的灯号与名册仍可补办，巡队还在等你。") : State.HasClapper
			? TEXT("晨曦到了。到门房外装上钟舌，敲响晨钟")
			: TEXT("晨曦到了，两只鬼消散。去礼拜堂祭台取钟舌"));
}

void FailNight(FDayState& State, const FString& Reason)
{
	if (State.Phase == EDayPhase::Ended)
	{
		return;
	}
	if (State.Phase == EDayPhase::Failed)
	{
		if (!Reason.IsEmpty())
		{
			State.FailReason = Reason;
		}
		return;
	}
	State.Phase = EDayPhase::Failed;
	if (!Reason.IsEmpty())
	{
		State.FailReason = Reason;
	}
	if (State.FailReason.IsEmpty())
	{
		State.FailReason = TEXT("你没能撑到天亮");
	}
	NightPhaseEvent(State, TEXT("failed"));
}

bool InWarmZone(const FDayState& State, const FWalker& Walker)
{
	return State.Hearth.Lit
		&& Walker.Floor == EFloor::F1
		&& RegionAt(Walker.X, Walker.Z) == ERegion::Gatehouse;
}

bool PlayerSafe(const FDayState& State, const FWalker& Walker, const FNightGhostState& Ghosts)
{
	return InWarmZone(State, Walker) && !Ghosts.bThreatens && !Ghosts.bInGatehouse;
}

FFastForwardStatus FastForwardStatus(const FDayState& State)
{
	FFastForwardStatus Status;
	if (State.Phase != EDayPhase::Night)
	{
		Status.Reason = TEXT("入夜后可在炉火旁等待晨曦");
		return Status;
	}
	if (State.Relief.Chapter == EReliefChapter::Relief)
	{
		Status.Reason = ReliefReady(State) ? TEXT("巡队到了：去门外敲钟即可放行") : TEXT("巡队仍失联：先接通灯号、送回名册");
		return Status;
	}
	if (!State.HasClapper)
	{
		Status.Reason = TEXT("需要先带回钟舌");
		return Status;
	}
	if (!State.Hearth.Lit)
	{
		Status.Reason = TEXT("炉火已熄，添柴后才能等待");
		return Status;
	}

	const double Remain = NightLength - State.Clock > 0.0 ? NightLength - State.Clock : 0.0;
	if (State.Hearth.Burn < Remain)
	{
		Status.Reason = FString::Printf(
			TEXT("柴火撑不到天亮（还差 %s），可在柴堆添 1 木"),
			*FormatNightClock(Remain - State.Hearth.Burn));
		return Status;
	}
	if (State.UsesHearthHold() && State.SafeT <= 0.)
	{
		Status.Reason = TEXT("炉边不安全，先避开巡影");
		return Status;
	}
	if (!State.UsesHearthHold() && State.SafeT < HearthFastForwardSafeSecs)
	{
		Status.Reason = FString::Printf(
			TEXT("需在炉火旁安全停留 10 秒（已 %d 秒）"),
			static_cast<int32>(std::floor(State.SafeT)));
		return Status;
	}

	Status.bOk = true;
	return Status;
}

bool TryFastForward(FDayState& State)
{
	const FFastForwardStatus Status = FastForwardStatus(State);
	if (!Status.bOk)
	{
		NightToast(State, Status.Reason);
		return false;
	}

	const double Remain = std::max(0.0, NightLength - State.Clock);
	State.Hearth.Burn = std::max(0.0, State.Hearth.Burn - Remain);
	State.LampBurn = std::max(0.0, State.LampBurn - Remain);
	State.Braziers.Chapel = std::max(0.0, State.Braziers.Chapel - Remain);
	State.Braziers.Side = std::max(0.0, State.Braziers.Side - Remain);
	// The original fast-forward passes the raw remaining seconds to
	// burnLantern(), i.e. no 3x raised-lantern multiplier.
	BurnLanternSeconds(State, Remain, false);
	State.Total += Remain;
	State.NightT += Remain;
	State.Cold = 0.0;

	NightToast(State, FString::Printf(TEXT("在炉火旁守过了余下的 %s"), *FormatNightClock(Remain)));
	EnterDawn(State);
	return true;
}

void TickNightSurvival(
	FDayState& State,
	const FWalker& Walker,
	const double Dt,
	const FNightGhostState& Ghosts)
{
	// AshRun captures the original `night` flag before actions. A hearth
	// fast-forward can change Phase to Dawn in that same frame, but sim.ts still
	// runs the captured night-survival block once. Allow that one transition
	// frame; natural 6:00 dawn calls this only when the captured flag was false.
	const bool bCapturedNightFrame = State.Phase == EDayPhase::Night
		|| State.bNightFrameCaptured;
	if (!bCapturedNightFrame || State.IsTerminal())
	{
		return;
	}

	const double Step = Dt > 0.0 ? Dt : 0.0;
	State.bNightSurvivalStepApplied = true;
	State.NightT += Step;

	if (InWarmZone(State, Walker))
	{
		State.Cold = std::max(0.0, State.Cold - HearthWarmRate * Step);
	}
	else
	{
		const ERegion Region = RegionAt3(Walker.X, Walker.Z, Walker.Floor);
		const bool bOpen2F = Region == ERegion::Walk || Region == ERegion::Bridge;
		const bool bExposed = bOpen2F || Region == ERegion::Courtyard || Region == ERegion::Platform;
		// A repaired, burning wall lamp makes its light island a windbreak too.
		const bool bLampWarm = State.Repairs.Lamp && State.LampBurn > 0.0
			&& GhostInLightZone(GetWallLampZone(), Walker.X, Walker.Z, 0.0, true, Walker.Floor);
		const double ColdRate = HearthColdRate * (bOpen2F ? OpenWalkColdFactor : 1.0)
			* (bExposed ? WatchRules(State.Difficulty).OutdoorCold : 1.0)
			* (bLampWarm ? LampLightColdFactor : 1.0);
		State.Cold = std::min(HearthColdThreshold, State.Cold + ColdRate * Step);
		if (State.Cold >= HearthColdThreshold)
		{
			State.Health = std::max(0.0, State.Health - HearthColdDamagePerSecond * Step);
			if (State.Health <= 0.0)
			{
				State.FailReason = TEXT("你冻倒在了夜里");
			}
		}
	}

	State.SafeT = PlayerSafe(State, Walker, Ghosts)
		? State.SafeT + Step
		: 0.0;

	if (State.HasClapper
		&& Walker.Floor == EFloor::F1
		&& RegionAt(Walker.X, Walker.Z) == ERegion::Gatehouse
		&& !State.ReturnedBeforeDawn)
	{
		State.ReturnedBeforeDawn = true;
		NightToast(State, TEXT("钟舌带回了门房。守住炉火，等到晨曦"));
		NightQuestEvent(State);
	}
}

void ApplyGhostHit(FDayState& State, const double Damage, const FString& FailReason)
{
	if (State.IsTerminal())
	{
		return;
	}

	const double AppliedDamage = Damage > 0.0 ? Damage : 0.0;
	State.Health = std::max(0.0, State.Health - AppliedDamage);
	State.HurtFlash = GhostHitFlashSeconds;
	QueueNightEvent(State, EDayEventKind::Hurt, FString(),
		FString::Printf(TEXT("被鬼影击中 −%.0f"), AppliedDamage));

	if (State.Health <= 0.0)
	{
		State.FailReason = FailReason.IsEmpty()
			? TEXT("你倒在了鬼影的扑击下")
			: FailReason;
	}
}

void SetGhostDoorBlocked(FDayState& State, const EDoorId Door, const bool bBlocked)
{
	if (Door == EDoorId::None)
	{
		return;
	}
	const uint8 Bit = static_cast<uint8>(1u << static_cast<uint8>(Door));
	if (bBlocked)
	{
		State.GhostDoorBlockMask |= Bit;
	}
	else
	{
		State.GhostDoorBlockMask &= static_cast<uint8>(~Bit);
	}
}

bool IsGhostDoorBlocked(const FDayState& State, const EDoorId Door)
{
	if (Door == EDoorId::None)
	{
		return false;
	}
	const uint8 Bit = static_cast<uint8>(1u << static_cast<uint8>(Door));
	return (State.GhostDoorBlockMask & Bit) != 0;
}

void EnqueueNightNoise(
	FDayState& State,
	const ENightNoiseKind Kind,
	const double X,
	const double Y,
	const double Z,
	const EFloor Floor,
	const double Radius)
{
	if (State.Phase != EDayPhase::Night || State.IsTerminal() || Radius <= 0.0)
	{
		return;
	}
	State.PendingNoises.Add(FNightNoise{Kind, X, Y, Z, Floor, Radius});
}

void EnqueueSprintNoise(FDayState& State, const FWalker& Walker)
{
	EnqueueNightNoise(State, ENightNoiseKind::Sprint,
		Walker.X, Walker.Y, Walker.Z, Walker.Floor, GhostNoiseSprintRadius);
}

void DrainNightNoises(FDayState& State, TArray<FNightNoise>& OutNoises)
{
	OutNoises.Append(State.PendingNoises);
	State.PendingNoises.Reset();
}
} // namespace Ashen
