#include "AshReliefWatch.h"
#include "AshNight.h"
#include <algorithm>
#include <cmath>

namespace Ashen
{
namespace
{
void Dispatch(FDayState& S, const TCHAR* Sound, const TCHAR* Words)
{
    S.LastToast = Words;
    S.PendingEvents.Add({EDayEventKind::Sfx, Sound, {}});
    S.PendingEvents.Add({EDayEventKind::Toast, {}, Words});
    S.PendingEvents.Add({EDayEventKind::Quest, {}, {}});
}
int32 Percent(double Progress, double End) { return int32(std::clamp(100. * Progress / End, 0., 99.)); }
// Independent from the player's inventory: a finite sip from a fixed station,
// not an item that can be banked. Returning to the station can never soft-lock the signal.
constexpr double WickReserve = 30.;
}

bool ReliefOnDuty(const FDayState& S)
{
    return S.Relief.Chapter == EReliefChapter::Relief && (S.Phase == EDayPhase::Night || S.Phase == EDayPhase::Dawn);
}
bool ReliefReady(const FDayState& S) { return S.Relief.Signal == 3 && S.Relief.Ledger == 3; }

bool DescribeRelief(const FDayState& S, EInteractId Id, FDayTarget& T)
{
    if (S.Relief.Chapter != EReliefChapter::Relief) return false;
    const auto& R = S.Relief;
    const auto Set = [&](const FString& Label, const FString& Reason = FString())
    { T.Id = Id; T.Label = Label; T.Reason = Reason; T.bEnabled = Reason.IsEmpty(); return true; };
    if (Id == EInteractId::Bell)
    {
        if (ReliefOnDuty(S) && ReliefReady(S)) return Set(TEXT("敲钟放行，让失联的巡队进门"));
        return Set(TEXT("放行钟"), TEXT("要有北垛回灯和登记过的名册，方可放行"));
    }
    if (!ReliefOnDuty(S)) return false;
    if (Id == EInteractId::BrazierSide && R.Signal == 0)
        return Set(TEXT("从西步道火盆取信火（哨站灯油，不费物资）"));
    if (Id == EInteractId::SignalPost)
    {
        if (R.Signal == 0) return Set(TEXT("北垛信号站"), TEXT("先到同层西步道火盆取信火"));
        if (R.Signal == 3) return Set(TEXT("北垛回灯已收到"), TEXT("不必再发信号"));
        if (S.LanternOil < WickReserve * .5) return Set(TEXT("借站灯续一截灯芯（只补提灯）"));
        return Set(TEXT("北垛信号站"), R.Signal == 1 ? TEXT("站稳，朝院外正北举灯") : TEXT("向右转九十度，朝正东举灯"));
    }
    if (Id == EInteractId::Cellar && R.Ledger <= 1)
    {
        if (R.Ledger == 1 && !S.LanternOn && R.Listen >= ListenSeconds) return Set(TEXT("回叩石门，接过失联者名册"));
        if (R.Ledger == 1) return Set(TEXT("石缝后有人回应"), TEXT("留在封门前，熄灯站定听完三叩"));
        return Set(TEXT("俯身听地下封门的暗号"));
    }
    if (Id == EInteractId::Cellar) return Set(TEXT("封门已静"), TEXT("名册已递出"));
    if (Id == EInteractId::Board && R.Ledger == 2)
        return R.bLoose ? Set(TEXT("名册的束带松了"), TEXT("先停稳扎紧，再登记")) : Set(TEXT("在值簿上登记失联者名册"));
    return false;
}

bool UseRelief(FDayState& S, EInteractId Id)
{
    if (!ReliefOnDuty(S)) return false;
    auto& R = S.Relief;
    if (Id == EInteractId::BrazierSide && R.Signal == 0)
    {
        R.Signal = 1;
        S.LanternOil = std::max(S.LanternOil, WickReserve);
        Dispatch(S, TEXT("pour"), TEXT("已借信火。沿二层步道向北，去北墙中央；先向院外，再向东塔。"));
    }
    else if (Id == EInteractId::SignalPost && (R.Signal == 1 || R.Signal == 2) && S.LanternOil < WickReserve * .5)
    {
        S.LanternOil = WickReserve;
        Dispatch(S, TEXT("pour"), TEXT("已从站灯续芯，可以重新举灯。"));
    }
    else if (Id == EInteractId::Cellar && R.Ledger == 0)
    {
        R.Ledger = 1;
        Dispatch(S, TEXT("bolt"), TEXT("石后传来三声暗叩。熄灭手里的灯，留在封门前听。"));
    }
    else if (Id == EInteractId::Cellar && R.Ledger == 1 && !S.LanternOn && R.Listen >= ListenSeconds)
    {
        R.Ledger = 2; R.Listen = 0.;
        Dispatch(S, TEXT("pickup"), TEXT("你回叩一声，石缝里递出一卷名册。步行送回门房任务板，疾跑会扯松束带。"));
    }
    else if (Id == EInteractId::Board && R.Ledger == 2 && !R.bLoose)
    {
        R.Ledger = 3;
        if (R.Signal != 3)
        {
            ++S.Inv.Meal;
            Dispatch(S, TEXT("pickup"), TEXT("失联者已登记。先送名册的巡差领一份热食；还差城墙的回灯。"));
        }
        else Dispatch(S, TEXT("pickup"), TEXT("名册与灯号已齐。去门外敲钟，接巡队进门。"));
    }
    else return false;
    return true;
}

void TickRelief(FDayState& S, const FWalker& P, double Yaw, bool Moving, bool Sprint, bool Hit, double Dt)
{
    if (!ReliefOnDuty(S) || S.IsUiPaused() || S.Health <= 0. || Dt <= 0.) return;
    auto& R = S.Relief;
    if (R.Signal == 1 || R.Signal == 2)
    {
        const bool AtStation = P.Floor == EFloor::F2 && std::hypot(P.X - SignalX, P.Z - SignalZ) <= 2.;
        R.bAtPost = AtStation;
        R.BearingError = int32(std::round(std::remainder((R.Signal == 1 ? 0. : 1.5707963267948966) - Yaw, 6.283185307179586) * 57.295779513));
        const double Alignment = R.Signal == 1 ? std::cos(Yaw) : std::sin(Yaw);
        if (AtStation && !Moving && !Hit && S.LanternRaised && Alignment >= .92)
            R.Beam += Dt;
        else R.Beam = std::max(0., R.Beam - Dt * 2.);
        if (R.Beam >= BeamSeconds)
        {
            R.Beam = 0.; ++R.Signal;
            // Acknowledgement carries along the wall; unlike the cellar route this attracts patrols.
            EnqueueNightNoise(S, ENightNoiseKind::Gate, P.X, P.Y, P.Z, P.Floor, GhostNoiseGateRadius);
            if (R.Signal == 2) Dispatch(S, TEXT("ring"), TEXT("北岗回了一闪。向右转九十度，举灯接东岗。"));
            else if (R.Ledger != 3)
            {
                R.bBeaconFirst = true; ++S.Inv.Oil; S.LanternOil = std::max(WickReserve, S.LanternOil);
                Dispatch(S, TEXT("ring"), TEXT("东岗两闪，哨线接通。领备用灯油一份；把地下名册带回值簿。"));
            }
            else Dispatch(S, TEXT("ring"), TEXT("东岗两闪，哨线接通。回门房外敲钟放行。"));
        }
    }
    if (R.Ledger == 1)
    {
        const bool AtHatch = P.Floor == EFloor::B1 && std::hypot(P.X - 5.9, P.Z - 6.85) <= PlayerInteractDist &&
            HasLineOfSight(P.X, P.Y + 1.5, P.Z, 5.9, -1.8, 6.85, S.Doors);
        const double Before = R.Listen;
        if (AtHatch && !Moving && !S.LanternOn && !Hit) R.Listen = std::min(ListenSeconds, R.Listen + Dt);
        else if (!AtHatch) R.Listen = 0.;
        else R.Listen = 1.5 * std::floor(R.Listen / 1.5); // each heard knock is a safe point to ward a ghost
        if ((Before < 1.5 && R.Listen >= 1.5) || (Before < 3. && R.Listen >= 3.))
        {
            S.PendingEvents.Add({EDayEventKind::Sfx, TEXT("bolt"), {}});
            S.PendingEvents.Add({EDayEventKind::Subtitle, {}, R.Listen < 3. ? TEXT("【封门内】一叩。") : TEXT("【封门内】二叩，纸页擦过石缝。")});
        }
        if (Before < ListenSeconds && R.Listen >= ListenSeconds)
            Dispatch(S, TEXT("bolt"), TEXT("第三叩。保持熄灯，向封门回叩一声接册。"));
    }
    if (R.Ledger == 2)
    {
        if (!R.bLoose)
        {
            R.Strain = Moving && Sprint ? R.Strain + Dt : std::max(0., R.Strain - Dt);
            if (R.Strain >= .7 || Hit)
            {
                R.bLoose = true; R.Binding = 0.;
                Dispatch(S, TEXT("deny"), TEXT("纸页要滑出来了。可以先脱身，再停稳两秒扎紧名册。"));
            }
        }
        else
        {
            R.Binding = !Moving && !Hit ? R.Binding + Dt : 0.;
            if (R.Binding >= BindSeconds)
            {
                R.bLoose = false; R.Strain = R.Binding = 0.;
                Dispatch(S, TEXT("repair"), TEXT("名册重新扎紧，可以登记了。"));
            }
        }
    }
}

FString ReliefObjective(const FDayState& S)
{
    const auto& R = S.Relief;
    if (S.Phase == EDayPhase::Failed) return TEXT("巡队仍在门外；可从第二守黄昏重试");
    if (S.Phase == EDayPhase::Ended) return TEXT("巡队已归，守望交班");
    if (S.Phase == EDayPhase::Dusk) return TEXT("次日黄昏 · 查看值令，备妥后到壁炉旁入夜");
    if (ReliefReady(S)) return TEXT("灯号、名册已齐 · 到门房外敲钟放行");
    if (R.Ledger == 2 && R.bLoose) return FString::Printf(TEXT("名册松脱 · 停稳扎带 %d%%"), Percent(R.Binding, BindSeconds));
    if (R.Beam > 0.) return FString::Printf(TEXT("%s · 稳住信火 %d%%"), R.Signal == 1 ? TEXT("北岗") : TEXT("东岗"), Percent(R.Beam, BeamSeconds));
    if (R.bAtPost && (R.Signal == 1 || R.Signal == 2))
    {
        const TCHAR* Bearing = R.Signal == 1 ? TEXT("北岗") : TEXT("东岗");
        if (std::abs(R.BearingError) <= 23) return FString::Printf(TEXT("%s已对正 · 站稳，持续举灯"), Bearing);
        return FString::Printf(TEXT("对准%s · %s转 %d°"), Bearing, R.BearingError < 0 ? TEXT("向左") : TEXT("向右"), std::abs(R.BearingError));
    }
    if (R.Listen >= ListenSeconds) return TEXT("第三叩已落 · 熄灯面向封门，交互回叩接册");
    if (R.Listen > 0.) return FString::Printf(TEXT("封门传声 · 熄灯静听 %d / 3 叩"), int32(R.Listen / 1.5));
    if (R.Ledger == 2) return TEXT("步行把名册送回门房任务板；疾跑会松脱");
    if (R.Signal == 1 || R.Signal == 2) return R.Signal == 1 ? TEXT("二层北墙中央 · 面向院外正北站定举灯") : TEXT("留在北垛 · 朝正东站定举灯");
    if (R.Ledger == 1) return TEXT("地下封门 · 留在石拱前，熄灯站定听三叩");
    if (R.Signal == 3) return TEXT("灯号已通 · 往地下封门听取巡队名册");
    if (R.Ledger == 3) return TEXT("名册已记 · 去二层西步道火盆取信火");
    return TEXT("自选先后：二层西步道取信火 / 地下封门接名册");
}
}
