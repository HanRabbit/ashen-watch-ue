#include "AshDay.h"
#include "AshNight.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace Ashen
{
namespace
{
struct FInteractionDef
{
	EInteractId Id;
	double X;
	double Y;
	double Z;
	EFloor Floor;
	EDoorId OwnDoor;
};

// Exact a7de377 src/sim/level.ts INTERACTS, in iteration order.
constexpr FInteractionDef Interactions[] = {
	{EInteractId::Lantern, 1.8, 0.95, -6.3, EFloor::F1, EDoorId::None},
	{EInteractId::Board, 2.95, 1.5, -1.6, EFloor::F1, EDoorId::None},
	{EInteractId::Refuel, 2.2, 1.0, -4.5, EFloor::F1, EDoorId::None},
	{EInteractId::Hearth, -2.2, 0.9, -4.4, EFloor::F1, EDoorId::None},
	{EInteractId::Pot, -2.45, 0.85, -2.55, EFloor::F1, EDoorId::None},
	{EInteractId::Woodpile, -2.2, 0.6, -6.45, EFloor::F1, EDoorId::None},
	{EInteractId::GhDoor, -0.35, 1.2, 0.25, EFloor::F1, EDoorId::Gatehouse},
	{EInteractId::Bolt, 0.5, 1.25, -0.1, EFloor::F1, EDoorId::Gatehouse},
	{EInteractId::Bell, 1.36, 1.6, 1.04, EFloor::F1, EDoorId::None},
	{EInteractId::Shelf, -9.25, 1.1, 5.15, EFloor::F1, EDoorId::None},
	{EInteractId::Lamp, -5.0, 1.9, 28.65, EFloor::F1, EDoorId::None},
	{EInteractId::Gate, 24.0, 5.2, 21.2, EFloor::F2, EDoorId::Gate},
	{EInteractId::Crate, 12.1, 1.35, 20.6, EFloor::F1, EDoorId::None},
	{EInteractId::ChapelFront, 13.25, 1.65, 16.5, EFloor::F1, EDoorId::ChapelFront},
	{EInteractId::Flask, 14.8, -2.0, 13.0, EFloor::B1, EDoorId::None},
	{EInteractId::Chest, 28.4, 1.7, 16.5, EFloor::F1, EDoorId::None},
	{EInteractId::Cellar, 5.9, -1.8, 6.85, EFloor::B1, EDoorId::None},
	{EInteractId::Cot, 0.6, 0.5, -7.3, EFloor::F1, EDoorId::None},
	{EInteractId::BrazierChapel, 27.0, 1.45, 18.5, EFloor::F1, EDoorId::None},
	{EInteractId::BrazierSide, -9.2, 5.0, 14.0, EFloor::F2, EDoorId::None},
	{EInteractId::SignalPost, SignalX, 5.0, SignalZ, EFloor::F2, EDoorId::None},
};

void QueueEvent(FDayState& State, const EDayEventKind Kind, const FString& Id = FString(), const FString& Text = FString())
{
	State.PendingEvents.Add(FDayEvent{Kind, Id, Text});
}

void Toast(FDayState& State, const FString& Text)
{
	State.LastToast = Text;
	QueueEvent(State, EDayEventKind::Toast, FString(), Text);
}

void Sfx(FDayState& State, const TCHAR* Id, EDoorId Door = EDoorId::None)
{
	State.PendingEvents.Add(FDayEvent{EDayEventKind::Sfx, FString(Id), {}, Door});
}

void PhaseEvent(FDayState& State, const TCHAR* Id)
{
	QueueEvent(State, EDayEventKind::Phase, FString(Id), FString());
}

void SubtitleEvent(FDayState& State, const FString& Text)
{
	QueueEvent(State, EDayEventKind::Subtitle, FString(), Text);
}

void QuestEvent(FDayState& State)
{
	QueueEvent(State, EDayEventKind::Quest, FString(), FString());
}

FString FormatClock(const double Seconds)
{
	const double Rounded = std::ceil(Seconds > 0.0 ? Seconds : 0.0);
	const int32 Total = static_cast<int32>(Rounded);
	return FString::Printf(TEXT("%d:%02d"), Total / 60, Total % 60);
}

FString RepairDisplayName(const ERepairId Id)
{
	switch (Id)
	{
	case ERepairId::Lamp:
		return TEXT("庭院壁灯");
	case ERepairId::Gate:
		return TEXT("楼梯栅门");
	case ERepairId::Bolt:
		return TEXT("门房门闩");
	case ERepairId::None:
	default:
		return TEXT("未知修复");
	}
}

void RepairCost(const ERepairId Id, int32& OutWood, int32& OutIron)
{
	switch (Id)
	{
	case ERepairId::Lamp:
		OutWood = 2;
		OutIron = 1;
		break;
	case ERepairId::Gate:
		OutWood = 1;
		OutIron = 2;
		break;
	case ERepairId::Bolt:
		OutWood = 2;
		OutIron = 2;
		break;
	case ERepairId::None:
	default:
		OutWood = 0;
		OutIron = 0;
		break;
	}
}

void RepairGap(const FDayState& State, const ERepairId Id, int32& OutWood, int32& OutIron)
{
	int32 WoodCost = 0;
	int32 IronCost = 0;
	RepairCost(Id, WoodCost, IronCost);
	OutWood = WoodCost > State.Inv.Wood ? WoodCost - State.Inv.Wood : 0;
	OutIron = IronCost > State.Inv.Iron ? IronCost - State.Inv.Iron : 0;
}

FDayTarget EnabledTarget(const EInteractId Id, const FString& Label)
{
	FDayTarget Target;
	Target.Id = Id;
	Target.Label = Label;
	Target.bEnabled = true;
	return Target;
}

FDayTarget DisabledTarget(const EInteractId Id, const FString& Label, const FString& Reason)
{
	FDayTarget Target;
	Target.Id = Id;
	Target.Label = Label;
	Target.Reason = Reason;
	Target.bEnabled = false;
	return Target;
}

FString RepairTargetLabel(const ERepairId Id)
{
	int32 Wood = 0;
	int32 Iron = 0;
	RepairCost(Id, Wood, Iron);
	return FString::Printf(TEXT("修复%s（%d 木、%d 铁）"), *RepairDisplayName(Id), Wood, Iron);
}

FDayTarget DescribeRepair(const FDayState& State, const EInteractId InteractId, const ERepairId RepairId, const FString& What)
{
	if (CanRepairNow(State))
	{
		return EnabledTarget(InteractId, RepairTargetLabel(RepairId));
	}

	const FString Reason = State.Phase == EDayPhase::Tutorial
		? TEXT("先完成门房里的准备")
		: TEXT("入夜后无法再修复");
	return DisabledTarget(InteractId, What, Reason);
}

FString BrazierName(const EInteractId Id)
{
	return Id == EInteractId::BrazierChapel ? TEXT("祭台火盆") : TEXT("步道火盆");
}

FDayTarget DescribeBrazier(const FDayState& State, const EInteractId Id)
{
	const bool bChapel = Id == EInteractId::BrazierChapel;
	const double Burn = bChapel ? State.Braziers.Chapel : State.Braziers.Side;
	const FString Name = BrazierName(Id);
	if (Burn > 0.0)
	{
		return DisabledTarget(Id,
			FString::Printf(TEXT("%s燃烧中（余 %s）"), *Name, *FormatClock(Burn)),
			TEXT("燃尽后才能续油"));
	}
	if (State.Inv.Oil < 1)
	{
		return DisabledTarget(Id, FString::Printf(TEXT("%s（未点）"), *Name), TEXT("需要 1 份灯油"));
	}
	return EnabledTarget(Id,
		FString::Printf(TEXT("投入 1 份油点亮%s（3 分钟，亮着时鬼不敢靠近）"), *Name));
}

bool Describe(const FDayState& State, const EInteractId Id, FDayTarget& OutTarget)
{
	if (DescribeRelief(State, Id, OutTarget)) return true;
	switch (Id)
	{
	case EInteractId::Lantern:
		if (State.HasLantern)
		{
			return false;
		}
		OutTarget = EnabledTarget(Id, TEXT("拾取提灯"));
		return true;

	case EInteractId::Board:
		OutTarget = EnabledTarget(Id, TEXT("查看任务板"));
		return true;

	case EInteractId::Refuel:
		if (!State.HasLantern)
		{
			OutTarget = DisabledTarget(Id, TEXT("补油台"), TEXT("先拾取提灯"));
		}
		else if (State.Inv.Oil < 1)
		{
			OutTarget = DisabledTarget(Id, TEXT("补油台"), TEXT("没有灯油"));
		}
		else if (State.LanternOil + LanternOilPerUnit > LanternMaxOil)
		{
			OutTarget = DisabledTarget(Id, TEXT("补油台"), TEXT("油仓将满，再补会浪费"));
		}
		else
		{
			OutTarget = EnabledTarget(Id,
				FString::Printf(TEXT("补充灯油（+%d 秒，余 %d 份）"), FMath::CeilToInt(WickSeconds(LanternOilPerUnit,State.Difficulty)), State.Inv.Oil));
		}
		return true;

	case EInteractId::Hearth:
		if (State.Phase == EDayPhase::Dusk)
		{
			OutTarget = EnabledTarget(Id, TEXT("在炉火旁等到入夜（入夜后不能再修复）"));
			return true;
		}
		if (State.Phase == EDayPhase::Night)
		{
			const FFastForwardStatus Status = FastForwardStatus(State);
			const FString Head = State.Hearth.Lit
				? FString::Printf(TEXT("壁炉（余 %s）"), *FormatClock(State.Hearth.Burn))
				: FString(TEXT("壁炉（已熄）"));
			OutTarget = Status.bOk
				? EnabledTarget(Id, TEXT("在炉火旁等到晨曦"))
				: DisabledTarget(Id, Head, Status.Reason);
			return true;
		}
		{
			const FString Reason = State.Phase == EDayPhase::Dawn
				? TEXT("天已经亮了")
				: State.Phase == EDayPhase::Day
					? TEXT("黄昏时可在此等到入夜；想跳过白天去床铺休息")
					: TEXT("入夜后可在此等待晨曦");
			OutTarget = DisabledTarget(Id,
				State.Hearth.Lit ? TEXT("壁炉（炉火正旺）") : TEXT("壁炉（已熄）"), Reason);
		}
		return true;

	case EInteractId::Woodpile:
		if (State.Phase != EDayPhase::Night)
		{
			OutTarget = DisabledTarget(Id, TEXT("柴堆"),
				State.Phase == EDayPhase::Dawn ? TEXT("天已经亮了") : TEXT("入夜后才需要添柴"));
		}
		else if (State.Inv.Wood < 1)
		{
			OutTarget = DisabledTarget(Id, TEXT("柴堆"), TEXT("没有多余的木料"));
		}
		else
		{
			OutTarget = EnabledTarget(Id, TEXT("添 1 木（炉火 +2:40）"));
		}
		return true;

	case EInteractId::Pot:
		if (State.Taken.Food)
		{
			OutTarget = DisabledTarget(Id, TEXT("烹煮锅（已空）"), TEXT("储备食材已用完"));
		}
		else if (!State.Hearth.Lit)
		{
			OutTarget = DisabledTarget(Id, TEXT("烹煮锅"), TEXT("炉火熄了，做不了热食"));
		}
		else
		{
			OutTarget = EnabledTarget(Id, TEXT("用储备食材做热食"));
		}
		return true;

	case EInteractId::GhDoor:
		if (State.Phase == EDayPhase::Tutorial)
		{
			OutTarget = DisabledTarget(Id, TEXT("门房门"), TEXT("先拾取提灯并看过任务板"));
		}
		else if (State.Bolted)
		{
			OutTarget = DisabledTarget(Id, TEXT("门房门（已加闩）"), TEXT("先解除门闩"));
		}
		else
		{
			OutTarget = EnabledTarget(Id, State.Doors.Gatehouse ? TEXT("关上门房门") : TEXT("打开门房门"));
		}
		return true;

	case EInteractId::Bolt:
		if (!State.Repairs.Bolt)
		{
			OutTarget = DescribeRepair(State, Id, ERepairId::Bolt, TEXT("损坏的门闩"));
		}
		else
		{
			// Repair state, player region, bolted state and door state are
			// combined in ApplyPlayerDependentDescription().
			OutTarget = EnabledTarget(Id, TEXT("门闩"));
		}
		return true;

	case EInteractId::Bell:
		if (State.Rung)
		{
			return false;
		}
		if (State.Installed)
		{
			OutTarget = EnabledTarget(Id, State.Relief.Chapter == EReliefChapter::FirstBell ? TEXT("敲响晨钟，接下第二守") : TEXT("敲响晨钟"));
		}
		else if (!State.HasClapper)
		{
			OutTarget = DisabledTarget(Id, TEXT("晨钟（缺钟舌）"), TEXT("入夜后到礼拜堂祭台取出钟舌"));
		}
		else if (State.Phase != EDayPhase::Dawn)
		{
			OutTarget = DisabledTarget(Id, TEXT("晨钟（缺钟舌）"), TEXT("等到晨曦才能装配"));
		}
		else
		{
			OutTarget = EnabledTarget(Id, TEXT("装上钟舌"));
		}
		return true;

	case EInteractId::Shelf:
		if (State.Taken.Shelf)
		{
			return false;
		}
		OutTarget = EnabledTarget(Id, TEXT("取走货架物资（木 2、铁 2、油 1）"));
		return true;

	case EInteractId::Lamp:
		if (!State.Repairs.Lamp)
		{
			OutTarget = DescribeRepair(State, Id, ERepairId::Lamp, TEXT("缺件的壁灯"));
		}
		else if (State.LampBurn > 0.0)
		{
			OutTarget = DisabledTarget(Id,
				FString::Printf(TEXT("壁灯燃烧中（余 %s）"), *FormatClock(State.LampBurn)),
				TEXT("燃尽后才能续油"));
		}
		else if (State.Inv.Oil < 1)
		{
			OutTarget = DisabledTarget(Id, TEXT("壁灯（未点）"), TEXT("需要 1 份灯油"));
		}
		else
		{
			OutTarget = EnabledTarget(Id, TEXT("投入 1 份油点亮壁灯（3 分钟）"));
		}
		return true;

	case EInteractId::Gate:
		if (!State.Repairs.Gate)
		{
			OutTarget = DescribeRepair(State, Id, ERepairId::Gate, TEXT("卡死的栅门"));
		}
		else
		{
			OutTarget = EnabledTarget(Id, State.Doors.Gate ? TEXT("关上栅门") : TEXT("打开栅门"));
		}
		return true;

	case EInteractId::Crate:
		if (State.Taken.Crate)
		{
			return false;
		}
		OutTarget = EnabledTarget(Id, TEXT("取走货箱物资（木 2、铁 2、油 1）"));
		return true;

	case EInteractId::ChapelFront:
		OutTarget = EnabledTarget(Id, State.Doors.ChapelFront ? TEXT("关上礼拜堂正门") : TEXT("打开礼拜堂正门"));
		return true;

	case EInteractId::Flask:
		if (State.Taken.Flask)
		{
			return false;
		}
		OutTarget = EnabledTarget(Id, TEXT("拾取油瓶（油 1）"));
		return true;

	case EInteractId::Chest:
		if (State.ChestTaken)
		{
			return false;
		}
		if (State.Phase == EDayPhase::Night || State.Phase == EDayPhase::Dawn)
		{
			OutTarget = EnabledTarget(Id, TEXT("打开祭台匣，取出钟舌"));
		}
		else
		{
			OutTarget = DisabledTarget(Id, TEXT("祭台匣（上锁）"), TEXT("入夜后才会开启"));
		}
		return true;

	case EInteractId::Cellar:
		OutTarget = DisabledTarget(Id, TEXT("地下封门"), TEXT("封死的石拱后有风声——日后再探"));
		return true;

	case EInteractId::Cot:
		if (State.Phase == EDayPhase::Day)
		{
			OutTarget = EnabledTarget(Id, TEXT("休息到黄昏（白天没做完的事，黄昏还能做）"));
		}
		else if (State.Phase == EDayPhase::Tutorial)
		{
			OutTarget = DisabledTarget(Id, TEXT("床铺"), TEXT("先拾取提灯并看过任务板"));
		}
		else if (State.Phase == EDayPhase::Dusk)
		{
			OutTarget = DisabledTarget(Id, TEXT("床铺"), TEXT("天快黑了。准备好了就去壁炉旁等入夜"));
		}
		else
		{
			OutTarget = DisabledTarget(Id, TEXT("床铺"),
				State.Phase == EDayPhase::Night ? TEXT("夜里睡不得") : TEXT("天已经亮了"));
		}
		return true;

	case EInteractId::BrazierChapel:
	case EInteractId::BrazierSide:
		OutTarget = DescribeBrazier(State, Id);
		return true;

	case EInteractId::WindChainPull:
	case EInteractId::WindChainHook:
		// Wind-chain description, scoring and line of sight are owned by
		// PickWindChainTarget()/AshWindChain.cpp.
		return false;

	case EInteractId::None:
	default:
		return false;
	}
}

/**
 * The original describe('bolt') checks regionAt(w.player.x,w.player.z). Keep
 * that stateful condition here where the caller-provided player X/Z is known.
 */
void ApplyPlayerDependentDescription(const FDayState& State, const double X, const double Z, FDayTarget& Target)
{
	if (Target.Id != EInteractId::Bolt || !State.Repairs.Bolt)
	{
		return;
	}
	if (RegionAt(X, Z) != ERegion::Gatehouse)
	{
		Target = DisabledTarget(EInteractId::Bolt, TEXT("门闩"), TEXT("只能从门房内操作"));
	}
	else if (State.Bolted)
	{
		Target = EnabledTarget(EInteractId::Bolt, TEXT("解除门闩"));
	}
	else if (State.Doors.Gatehouse)
	{
		Target = DisabledTarget(EInteractId::Bolt, TEXT("门闩"), TEXT("门关上才可加闩"));
	}
	else
	{
		Target = EnabledTarget(EInteractId::Bolt, TEXT("加闩"));
	}
}

bool DoorIsOpen(const FDoors& Doors, const EDoorId Door)
{
	return IsDoorOpen(Doors, Door);
}

void SetDoorOpen(FDoors& Doors, const EDoorId Door, const bool bOpen)
{
	switch (Door)
	{
	case EDoorId::Gatehouse:
		Doors.Gatehouse = bOpen;
		break;
	case EDoorId::Gate:
		Doors.Gate = bOpen;
		break;
	case EDoorId::ChapelFront:
		Doors.ChapelFront = bOpen;
		break;
	case EDoorId::None:
	default:
		break;
	}
}

void ToggleDoor(FDayState& State, const EDoorId Door, const double X, const double Y, const double Z)
{
	const bool bOpen = DoorIsOpen(State.Doors, Door);
	if (bOpen)
	{
		FCollisionBox DoorBox;
		const bool bPlayerBlocks = TryGetDoorBox(Door, DoorBox)
			&& BodyOverlapsBox(X, Y, Z, PlayerRadius, DoorBox);
		if (bPlayerBlocks || IsGhostDoorBlocked(State, Door))
		{
			Toast(State, TEXT("门口有东西挡着，关不上"));
			return;
		}
	}

	SetDoorOpen(State.Doors, Door, !bOpen);
	Sfx(State, Door == EDoorId::Gate
		? (bOpen ? TEXT("gate-close") : TEXT("gate"))
		: (bOpen ? TEXT("door-close") : TEXT("door")), Door);

	if (State.Phase == EDayPhase::Night)
	{
		FCollisionBox DoorBox;
		if (TryGetDoorBox(Door, DoorBox))
		{
			const double CenterX = (DoorBox.X0 + DoorBox.X1) * 0.5;
			const double CenterZ = (DoorBox.Z0 + DoorBox.Z1) * 0.5;
			const double CenterY = (DoorBox.Y0 + DoorBox.H) * 0.5;
			const EFloor Floor = Door == EDoorId::Gate ? EFloor::F2 : EFloor::F1;
			if (Door == EDoorId::Gate && !bOpen)
			{
				EnqueueNightNoise(State, ENightNoiseKind::Gate,
					CenterX, CenterY, CenterZ, Floor, GhostNoiseGateRadius);
			}
			else
			{
				EnqueueNightNoise(State, ENightNoiseKind::Door,
					CenterX, CenterY, CenterZ, Floor, GhostNoiseDoorRadius);
			}
		}
	}

	++State.GhostNavRevision;
}

void TakeSupplies(FDayState& State, const int32 Wood, const int32 Iron, const int32 Oil)
{
	State.Inv.Wood += Wood;
	State.Inv.Iron += Iron;
	State.Inv.Oil += Oil;

	FString Parts;
	auto AppendPart = [&Parts](const TCHAR* Text)
	{
		if (!Parts.IsEmpty())
		{
			Parts += TEXT("、");
		}
		Parts += Text;
	};
	if (Wood > 0)
	{
		AppendPart(*FString::Printf(TEXT("木料 +%d"), Wood));
	}
	if (Iron > 0)
	{
		AppendPart(*FString::Printf(TEXT("铁件 +%d"), Iron));
	}
	if (Oil > 0)
	{
		AppendPart(*FString::Printf(TEXT("灯油 +%d"), Oil));
	}

	Sfx(State, TEXT("pickup"));
	Toast(State, FString::Printf(TEXT("获得 %s"), *Parts));
}

void OpenRepairPanel(FDayState& State, const ERepairId Id)
{
	State.OpenRepair = Id;
	QueueEvent(State, EDayEventKind::UiRepair,
		FString::Printf(TEXT("%d"), static_cast<int32>(Id)), FString());
}

void EnterDusk(FDayState& State)
{
	// The source enters dusk before snapshotting (save.ts only accepts dusk).
	// Capture at zero clock, before events, same-frame fuel burn or player actions.
	State.Phase = EDayPhase::Dusk;
	State.Clock = 0.0;
	if (State.OnDuskSnapshot != nullptr)
	{
		State.OnDuskSnapshot(State.SnapshotUser, State);
	}

	State.DuskHandoffReady = true;
	State.DuskSnapshotPending = true;
	State.NightHandoffRequested = false;
	State.bDuskBoundaryThisStep = true;
	// Original snapshot hook runs before the phase event and same-frame actions.
	QueueEvent(State, EDayEventKind::Snapshot, TEXT("dusk"), FString());
	PhaseEvent(State, TEXT("dusk"));
	Toast(State, State.Relief.Chapter == EReliefChapter::Relief
		? TEXT("第二守 · 失联哨线（已自动存档）。次日黄昏，巡队仍未归。门房值簿上有两份差事。")
		: TEXT("黄昏（已自动存档）。补油、做热食，1:30 后入夜；准备好了可在壁炉旁直接等到入夜"));
}

void BurnFixedSources(FDayState& State, const double Dt)
{
	if (State.LampBurn > 0.0)
	{
		State.LampBurn = State.LampBurn > Dt ? State.LampBurn - Dt : 0.0;
		if (State.LampBurn <= 0.0)
		{
			Sfx(State, TEXT("snuff"));
			Toast(State, TEXT("庭院壁灯燃尽了"));
		}
	}

	if (State.Braziers.Chapel > 0.0)
	{
		State.Braziers.Chapel = State.Braziers.Chapel > Dt ? State.Braziers.Chapel - Dt : 0.0;
		if (State.Braziers.Chapel <= 0.0)
		{
			Sfx(State, TEXT("snuff"));
			Toast(State, TEXT("祭台火盆燃尽了"));
			++State.GhostNavRevision;
		}
	}

	if (State.Braziers.Side > 0.0)
	{
		State.Braziers.Side = State.Braziers.Side > Dt ? State.Braziers.Side - Dt : 0.0;
		if (State.Braziers.Side <= 0.0)
		{
			Sfx(State, TEXT("snuff"));
			Toast(State, TEXT("步道火盆燃尽了"));
			++State.GhostNavRevision;
		}
	}

}

void BurnNightHearth(FDayState& State, const double Dt)
{
	if (State.Phase != EDayPhase::Night || !State.Hearth.Lit || Dt <= 0.0)
	{
		return;
	}
	State.Hearth.Burn -= State.Bolted ? Dt * BoltedHearthBurnFactor : Dt;
	if (State.Hearth.Burn <= 0.0)
	{
		State.Hearth.Burn = 0.0;
		State.Hearth.Lit = false;
		Sfx(State, TEXT("snuff"));
		Toast(State, TEXT("门房炉火熄了，这里不再回暖"));
		++State.GhostNavRevision;
	}
}

void InteractTarget(FDayState& State, const FDayTarget& Target, const double X, const double Y, const double Z, const EFloor Floor)
{
	if (!Target.bEnabled)
	{
		Toast(State, FString::Printf(TEXT("%s：%s"), *Target.Label, *Target.Reason));
		Sfx(State, TEXT("deny"));
		return;
	}
	if (State.IsTerminal())
	{
		return;
	}

	if (UseRelief(State, Target.Id)) return;
	switch (Target.Id)
	{
	case EInteractId::Lantern:
		State.HasLantern = true;
		State.LanternOn = true;
		Sfx(State, TEXT("pickup"));
		Sfx(State, TEXT("light"));
		Toast(State, TEXT("拾起提灯（油量 1:00）。F 开关，按住右键举灯"));
		break;

	case EInteractId::Board:
		State.BoardOpen = true;
		QueueEvent(State, EDayEventKind::UiBoard, TEXT("open"), FString());
		break;

	case EInteractId::Refuel:
		State.Inv.Oil -= 1;
		State.LanternOil += LanternOilPerUnit;
		Sfx(State, TEXT("pour"));
		Toast(State, FString::Printf(TEXT("提灯油量 %s"), *FormatClock(WickSeconds(State.LanternOil,State.Difficulty))));
		break;

	case EInteractId::Hearth:
		if (State.Phase == EDayPhase::Dusk)
		{
			State.Total += std::max(0.0, DuskLength - State.Clock);
			Sfx(State, TEXT("ring"));
			EnterNight(State);
		}
		else if (State.Phase == EDayPhase::Night)
		{
			if (!State.UsesHearthHold()) TryFastForward(State);
		}
		break;

	case EInteractId::Pot:
		State.Taken.Food = true;
		State.Inv.Meal += 1;
		Sfx(State, TEXT("pickup"));
		Toast(State, TEXT("做好一份热食（H 或工具栏食用）"));
		break;

	case EInteractId::GhDoor:
		ToggleDoor(State, EDoorId::Gatehouse, X, Y, Z);
		break;

	case EInteractId::Bolt:
		if (!State.Repairs.Bolt)
		{
			OpenRepairPanel(State, ERepairId::Bolt);
		}
		else
		{
			State.Bolted = !State.Bolted;
			Sfx(State, TEXT("bolt"));
			Toast(State, State.Bolted ? TEXT("门已加闩：灰影拍不开，炉火也烧得更省") : TEXT("门闩已解除"));
			++State.GhostNavRevision;
		}
		break;

	case EInteractId::Bell:
		if (!State.Installed)
		{
			State.Installed = true;
			State.HasClapper = false;
			Sfx(State, TEXT("bolt"));
			Toast(State, TEXT("钟舌装回了晨钟。再交互一次敲响它"));
			QuestEvent(State);
		}
		else if (State.Relief.Chapter == EReliefChapter::FirstBell)
		{
			// A day's rest is an ellipsis, not more time the player must idle through.
			// Set every chapter-start fact before taking the new dusk checkpoint.
			State.Relief = {};
			State.Relief.Chapter = EReliefChapter::Relief;
			State.Cold = State.HurtFlash = State.SafeT = State.NightT = 0.;
			State.Health = std::max(75., State.Health);
			State.LanternOil = std::max(LanternStartOil, State.LanternOil);
			State.LanternOn = State.LanternRaised = State.Bolted = false;
			State.Hearth = {true, 0.};
			State.Taken.Food = false;
			Sfx(State, TEXT("bell"));
			EnterDusk(State);
			SubtitleEvent(State, TEXT("【次日黄昏】去北岗接班的人，一个也没回来。"));
		}
		else
		{
			State.Relief.bNightFinish = State.Relief.Chapter == EReliefChapter::Relief && State.Phase == EDayPhase::Night;
			State.Rung = true;
			State.Phase = EDayPhase::Ended;
			Sfx(State, TEXT("bell"));
			PhaseEvent(State, TEXT("ended"));
		}
		break;

	case EInteractId::Shelf:
		State.Taken.Shelf = true;
		TakeSupplies(State, 2, 2, 1);
		break;

	case EInteractId::Lamp:
		if (!State.Repairs.Lamp)
		{
			OpenRepairPanel(State, ERepairId::Lamp);
		}
		else
		{
			State.Inv.Oil -= 1;
			State.LampBurn = WallLampBurnTime;
			Sfx(State, TEXT("pour"));
			Sfx(State, TEXT("light"));
			Toast(State, TEXT("壁灯点亮，可燃 3 分钟"));
			++State.GhostNavRevision;
		}
		break;

	case EInteractId::Gate:
		if (!State.Repairs.Gate)
		{
			OpenRepairPanel(State, ERepairId::Gate);
		}
		else
		{
			ToggleDoor(State, EDoorId::Gate, X, Y, Z);
		}
		break;

	case EInteractId::Crate:
		State.Taken.Crate = true;
		TakeSupplies(State, 2, 2, 1);
		break;

	case EInteractId::ChapelFront:
		ToggleDoor(State, EDoorId::ChapelFront, X, Y, Z);
		break;

	case EInteractId::Flask:
		State.Taken.Flask = true;
		TakeSupplies(State, 0, 0, 1);
		break;

	case EInteractId::Chest:
		State.ChestTaken = true;
		State.HasClapper = true;
		State.ClapperAt = State.Phase == EDayPhase::Dawn
			? EDayClapperAt::Dawn
			: EDayClapperAt::Night;
		Sfx(State, TEXT("chest"));
		Toast(State, State.Phase == EDayPhase::Dawn
			? TEXT("取得钟舌。回门房外装上晨钟")
			: TEXT("取得钟舌——匣盖的响声传遍了礼拜堂。带它回门房，等到晨曦"));
		QuestEvent(State);
		if (State.Phase == EDayPhase::Night)
		{
			EnqueueNightNoise(State, ENightNoiseKind::Chest,
				X, Y, Z, Floor, GhostNoiseChestRadius);
		}
		break;

	case EInteractId::Woodpile:
		State.Inv.Wood -= 1;
		State.Hearth.Burn += HearthWoodBonus;
		State.Hearth.Lit = true;
		Sfx(State, TEXT("repair"));
		Toast(State, FString::Printf(TEXT("添了柴，炉火可维持 %s"), *FormatClock(State.Hearth.Burn)));
		++State.GhostNavRevision;
		break;

	case EInteractId::Cot:
		if (State.Phase == EDayPhase::Day)
		{
			State.Total += std::max(0.0, DayLength - State.Clock);
			State.DuskWarned = true;
			EnterDusk(State);
		}
		break;

	case EInteractId::BrazierChapel:
		State.Inv.Oil -= 1;
		State.Braziers.Chapel = BrazierBurnTime;
		Sfx(State, TEXT("pour"));
		Sfx(State, TEXT("light"));
		Toast(State, TEXT("祭台火盆点亮，可燃 3 分钟。亮光里鬼不敢进来"));
		++State.GhostNavRevision;
		break;

	case EInteractId::BrazierSide:
		State.Inv.Oil -= 1;
		State.Braziers.Side = BrazierBurnTime;
		Sfx(State, TEXT("pour"));
		Sfx(State, TEXT("light"));
		Toast(State, TEXT("步道火盆点亮，可燃 3 分钟。亮光里鬼不敢进来"));
		++State.GhostNavRevision;
		break;

	case EInteractId::WindChainPull:
	case EInteractId::WindChainHook:
		UseWindChain(State, Target.Id);
		break;

	case EInteractId::Cellar:
	case EInteractId::None:
	default:
		break;
	}
}

} // namespace

FDayState NewDayState()
{
	FDayState State;
	State.LanternOil = LanternStartOil;
	State.Hearth.Lit = true;
	State.Health = 100.0;
	State.Played = 0.0;
	State.NightT = 0.0;
	State.SafeT = 0.0;
	State.HurtFlash = 0.0;
	return State;
}

void BurnLanternSeconds(FDayState& State, const double Seconds, const bool bScaleForRaised)
{
	if (!State.LanternOn || Seconds <= 0.0 || State.IsTerminal())
	{
		return;
	}
	const double Burn = Seconds * WatchRules(State.Difficulty).WickBurn * (bScaleForRaised && State.LanternRaised ? LanternRaiseMultiplier : 1.0);
	State.LanternOil = State.LanternOil > Burn ? State.LanternOil - Burn : 0.0;
	if (State.LanternOil <= 0.0)
	{
		State.LanternOil = 0.0;
		State.LanternOn = false;
		State.LanternRaised = false;
		Toast(State, TEXT("灯油耗尽，提灯熄灭"));
		Sfx(State, TEXT("snuff"));
	}
}

void ApplyHeldLanternBurn(FDayState& State, const double Dt)
{
	if (!State.bDayStepActive || State.bHeldLanternBurnedThisStep || State.IsTerminal())
	{
		return;
	}
	State.bHeldLanternBurnedThisStep = true;
	BurnLanternSeconds(State, Dt > 0.0 ? Dt : 0.0, true);
}

FDayTarget PickDayTarget(
	const FDayState& State,
	const double X,
	const double Y,
	const double Z,
	const EFloor Floor,
	const double Yaw)
{
	if (State.IsUiPaused() || State.IsTerminal())
	{
		return FDayTarget();
	}

	FDayTarget Best;
	double BestScore = std::numeric_limits<double>::infinity();

	for (const FInteractionDef& Interaction : Interactions)
	{
		if (Interaction.Floor != Floor)
		{
			continue;
		}

		const double DX = Interaction.X - X;
		const double DZ = Interaction.Z - Z;
		const double Distance = std::hypot(DX, DZ);
		if (Distance > PlayerInteractDist)
		{
			continue;
		}

		double Angle = 0.0;
		if (Distance > 0.5)
		{
			const double CosAngle = (std::sin(Yaw) * DX + std::cos(Yaw) * DZ) / Distance;
			const double Clamped = CosAngle < -1.0 ? -1.0 : (CosAngle > 1.0 ? 1.0 : CosAngle);
			Angle = std::acos(Clamped);
			if (Angle > PlayerInteractHalfAngle)
			{
				continue;
			}
		}

		// Mirror pickTarget's 0.2 m endpoint pullback so the point's own wall
		// or door does not occlude the interaction it belongs to.
		const double K = Distance > 0.25 ? (Distance - 0.2) / Distance : 0.0;
		if (!HasLineOfSight(
			X, Y + 1.5, Z,
			X + DX * K, Interaction.Y, Z + DZ * K,
			State.Doors, Interaction.OwnDoor))
		{
			continue;
		}

		FDayTarget Info;
		if (!Describe(State, Interaction.Id, Info))
		{
			continue;
		}
		ApplyPlayerDependentDescription(State, X, Z, Info);

		const double Score = Angle + Distance * 0.05;
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = Info;
		}
	}

	// Fixed original interactions retain their exact order and scoring. The
	// wind-chain owner gets the current best score and may replace it only
	// with a higher-priority visible target.
	PickWindChainTarget(State, X, Y, Z, Floor, Yaw, BestScore, Best);
	return Best;
}

FString TargetPrompt(
	const FDayState& State,
	const double X,
	const double Y,
	const double Z,
	const EFloor Floor,
	const double Yaw)
{
	const FDayTarget Target = PickDayTarget(State, X, Y, Z, Floor, Yaw);
	if (!Target.IsValid())
	{
		return FString();
	}
	return Target.bEnabled
		? Target.Label
		: FString::Printf(TEXT("%s：%s"), *Target.Label, *Target.Reason);
}

void Interact(
	FDayState& State,
	const double X,
	const double Y,
	const double Z,
	const EFloor Floor,
	const double Yaw)
{
	if (State.IsUiPaused() || State.IsTerminal())
	{
		return;
	}
	const FDayTarget Target = PickDayTarget(State, X, Y, Z, Floor, Yaw);
	if (!Target.IsValid())
	{
		return;
	}
	InteractTarget(State, Target, X, Y, Z, Floor);
}

bool CloseBoard(FDayState& State)
{
	if (!State.BoardOpen)
	{
		return false;
	}
	State.BoardOpen = false;
	State.BoardRead = true;
	QueueEvent(State, EDayEventKind::UiBoard, TEXT("closed"), FString());
	return true;
}

bool ConfirmRepair(FDayState& State, const ERepairId Id)
{
	if (Id == ERepairId::None)
	{
		return false;
	}
	if ((Id == ERepairId::Lamp && State.Repairs.Lamp)
		|| (Id == ERepairId::Gate && State.Repairs.Gate)
		|| (Id == ERepairId::Bolt && State.Repairs.Bolt))
	{
		Toast(State, FString::Printf(TEXT("%s已经修好了"), *RepairDisplayName(Id)));
		return false;
	}
	if (!CanRepairNow(State))
	{
		Toast(State, TEXT("入夜后无法再修复"));
		return false;
	}

	int32 WoodGap = 0;
	int32 IronGap = 0;
	RepairGap(State, Id, WoodGap, IronGap);
	if (WoodGap > 0 || IronGap > 0)
	{
		FString Parts;
		if (WoodGap > 0)
		{
			Parts += FString::Printf(TEXT("木料缺 %d"), WoodGap);
		}
		if (IronGap > 0)
		{
			if (!Parts.IsEmpty())
			{
				Parts += TEXT("、");
			}
			Parts += FString::Printf(TEXT("铁件缺 %d"), IronGap);
		}
		Toast(State, FString::Printf(TEXT("材料不足：%s"), *Parts));
		Sfx(State, TEXT("deny"));
		return false;
	}

	int32 WoodCost = 0;
	int32 IronCost = 0;
	RepairCost(Id, WoodCost, IronCost);
	State.Inv.Wood -= WoodCost;
	State.Inv.Iron -= IronCost;
	switch (Id)
	{
	case ERepairId::Lamp:
		State.Repairs.Lamp = true;
		break;
	case ERepairId::Gate:
		State.Repairs.Gate = true;
		break;
	case ERepairId::Bolt:
		State.Repairs.Bolt = true;
		break;
	case ERepairId::None:
		break;
	}
	State.OpenRepair = ERepairId::None;
	++State.GhostNavRevision;
	Sfx(State, TEXT("repair"));
	Toast(State, FString::Printf(TEXT("修好了%s"), *RepairDisplayName(Id)));
	return true;
}

void CancelRepair(FDayState& State)
{
	State.OpenRepair = ERepairId::None;
	QueueEvent(State, EDayEventKind::UiRepair, TEXT("cancel"), FString());
}

void ToggleLantern(FDayState& State)
{
	if (State.IsTerminal() || !State.HasLantern)
	{
		return;
	}
	if (!State.LanternOn && State.LanternOil <= 0.0)
	{
		Toast(State, TEXT("灯油耗尽，回门房补油"));
		return;
	}
	State.LanternOn = !State.LanternOn;
	if (!State.LanternOn)
	{
		State.LanternRaised = false;
	}
	Sfx(State, State.LanternOn ? TEXT("light") : TEXT("snuff"));
}

void SetLanternRaised(FDayState& State, const bool bRaised)
{
	if (State.IsTerminal())
	{
		State.LanternRaised = false;
		return;
	}
	if (bRaised && State.HasLantern && State.LanternOil > 0.0)
	{
		if (!State.LanternOn)
		{
			State.LanternOn = true;
			Sfx(State, TEXT("light"));
		}
		if (!State.LanternRaised)
		{
			Sfx(State, TEXT("lantern-raise"));
			State.LanternOil = State.LanternOil > LanternRaiseStartCost
				? State.LanternOil - LanternRaiseStartCost
				: 0.01;
		}
		State.LanternRaised = true;
	}
	else
	{
		if (State.LanternRaised) Sfx(State, TEXT("lantern-lower"));
		State.LanternRaised = false;
	}
}

void EatMeal(FDayState& State)
{
	if (State.IsTerminal())
	{
		return;
	}
	if (State.Inv.Meal < 1)
	{
		Toast(State, TEXT("没有热食"));
		return;
	}
	State.Inv.Meal -= 1;
	State.Health = State.Health + 30.0 > 100.0 ? 100.0 : State.Health + 30.0;
	State.Cold *= 0.5;
	Sfx(State, TEXT("eat"));
	Toast(State, TEXT("吃下热食：生命 +30，寒意减半"));
}

void BeginDayStep(FDayState& State, const double Dt)
{
	if (State.bDayStepActive)
	{
		return;
	}

	// Lifecycle flags are one accepted fixed-frame only.
	State.bDuskBoundaryThisStep = false;
	State.bNightStartedThisStep = false;
	State.bDawnStartedThisStep = false;
	State.bHeldLanternBurnedThisStep = false;
	State.bNightSurvivalStepApplied = false;
	State.bNightFrameCaptured = false;

	if (State.IsUiPaused() || State.IsTerminal())
	{
		return;
	}

	State.bDayStepActive = true;
	const double Step = Dt > 0.0 ? Dt : 0.0;
	State.Played += Step;

	// Original step(): advancePhase() before lights/actions.
	if (State.Phase == EDayPhase::Tutorial)
	{
		if (State.HasLantern && State.BoardRead)
		{
			State.Phase = EDayPhase::Day;
			State.Clock = 0.0;
			PhaseEvent(State, TEXT("day"));
			Toast(State, TEXT("白天开始。搜集木料和铁件，三处修复最多修两处。忙完可回床铺休息到黄昏"));
		}
	}
	else if (State.Phase == EDayPhase::Day)
	{
		State.Clock += Step;
		State.Total += Step;

		if (!State.DuskWarned && State.Clock >= DuskWarnAt)
		{
			State.DuskWarned = true;
			Sfx(State, TEXT("duskWarn"));
			Toast(State, TEXT("日头偏西：再过 1:00 黄昏，入夜后不能再修复"));
		}
		if (State.Clock >= DayLength)
		{
			EnterDusk(State);
		}
	}
	else if (State.Phase == EDayPhase::Dusk)
	{
		const double Before = State.Clock;
		State.Clock += Step;
		State.Total += Step;
		if (Before < DuskRingAt && State.Clock >= DuskRingAt)
		{
			Sfx(State, TEXT("ring"));
			SubtitleEvent(State, TEXT("【钟架】铁环一声闷响——夜要来了"));
		}
		if (State.Clock >= DuskLength)
		{
			EnterNight(State);
		}
	}
	else if (State.Phase == EDayPhase::Night)
	{
		State.Clock += Step;
		State.Total += Step;
		if (State.Clock >= NightLength)
		{
			EnterDawn(State);
		}
	}

	// Capture the original step()'s local `night` flag after advancePhase.
	State.bNightFrameCaptured = State.Phase == EDayPhase::Night;

	// Original hurt-flash decay precedes lights/actions and is not repeated by
	// a same-frame ghost hit.
	State.HurtFlash = std::max(0.0, State.HurtFlash - Step);

	// Fixed lights burn before actions. Crossing into Night also burns the new
	// hearth for this frame, exactly like the original step() order.
	BurnFixedSources(State, Step);
	BurnNightHearth(State, Step);
}

void EndDayStep(FDayState& State, const double Dt)
{
	if (!State.bDayStepActive)
	{
		return;
	}

	const double Step = Dt > 0.0 ? Dt : 0.0;

	// Ringing the bell returns from the original action list before any burn,
	// movement or ghost update.
	if (State.Phase == EDayPhase::Ended)
	{
		State.bDayStepActive = false;
		return;
	}

	// Defensive compatibility: existing Pawn calls End before movement. Full
	// night integration may call ApplyHeldLanternBurn before movement instead.
	ApplyHeldLanternBurn(State, Step);
	State.bDayStepActive = false;

	// Use the captured original `night` flag, not the post-action Phase. A
	// dusk->night interaction frame therefore still takes the non-night cold
	// recovery branch, while a night fast-forward does not.
	if (!State.bNightFrameCaptured && State.Phase != EDayPhase::Failed && State.Cold > 0.0)
	{
		State.Cold = State.Cold > NonNightColdRecovery * Step
			? State.Cold - NonNightColdRecovery * Step
			: 0.0;
	}

	if (State.Health <= 0.0 && State.Phase != EDayPhase::Ended && State.Phase != EDayPhase::Failed)
	{
		FailNight(State, State.FailReason);
	}
}

void TickDay(FDayState& State, const double Dt)
{
	BeginDayStep(State, Dt);
	// Empty input means the right mouse button is not held this frame.
	SetLanternRaised(State, false);
	EndDayStep(State, Dt);
}

bool CanRepairNow(const FDayState& State)
{
	return State.Phase == EDayPhase::Day || State.Phase == EDayPhase::Dusk;
}

int32 RepairWoodCost(const ERepairId Id)
{
	int32 Wood = 0;
	int32 Iron = 0;
	RepairCost(Id, Wood, Iron);
	return Wood;
}

int32 RepairIronCost(const ERepairId Id)
{
	int32 Wood = 0;
	int32 Iron = 0;
	RepairCost(Id, Wood, Iron);
	return Iron;
}

FString RepairName(const ERepairId Id)
{
	return RepairDisplayName(Id);
}

FString DayObjective(const FDayState& State)
{
	if (State.Relief.Chapter == EReliefChapter::Relief) return ReliefObjective(State);
	switch (State.Phase)
	{
	case EDayPhase::Tutorial:
		if (!State.HasLantern)
		{
			return TEXT("拾取提灯");
		}
		if (!State.BoardRead)
		{
			return TEXT("查看任务板并收起（只打开不算读过）");
		}
		return TEXT("开始白天");

	case EDayPhase::Day:
		if (!State.Taken.Shelf || !State.Taken.Crate || !State.Taken.Flask)
		{
			return TEXT("搜集西侧货架、礼拜堂外货箱与地下油瓶物资");
		}
		if (!State.Repairs.Lamp || !State.Repairs.Gate || !State.Repairs.Bolt)
		{
			return TEXT("三处修复最多修两处；忙完回床铺休息到黄昏");
		}
		return TEXT("回床铺休息到黄昏");

	case EDayPhase::Dusk:
		return TEXT("回门房补油、做热食，准备入夜；到壁炉旁可等到入夜");

	case EDayPhase::Night:
		if (!State.HasClapper)
		{
			return TEXT("到礼拜堂祭台匣取出钟舌");
		}
		if (!State.ReturnedBeforeDawn)
		{
			return TEXT("带着钟舌回门房");
		}
		return TEXT("守住炉火，等到晨曦（也可在壁炉旁快进）");

	case EDayPhase::Dawn:
		if (State.Installed)
		{
			return TEXT("到门房外敲响晨钟");
		}
		if (State.HasClapper)
		{
			return TEXT("到门房外装上钟舌");
		}
		return TEXT("天亮了。到礼拜堂祭台匣取出钟舌");

	case EDayPhase::Ended:
		return TEXT("晨钟响了");

	case EDayPhase::Failed:
		return TEXT("守夜失败");
	}
	return FString();
}

void DrainDayEvents(FDayState& State, TArray<FDayEvent>& OutEvents)
{
	OutEvents.Append(State.PendingEvents);
	State.PendingEvents.Reset();
}
} // namespace Ashen
