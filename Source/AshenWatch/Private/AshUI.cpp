#include "AshUI.h"

#include <initializer_list>

#include "AshDay.h"
#include "Misc/App.h"
#include "AshPlayMode.h"
#include "AshPlayPawn.h"
#include "AshNight.h"
#include "AshNav.h"
#include "AshGhost.h"
#include "AshUIDraw.h"
#include "Engine/Canvas.h"
#include "GameFramework/HUD.h"

/** Friend shim that keeps the public HUD surface to PickMenuRow only. */
class FAshHUDMenuRows
{
public:
    static void Slider(AAshPlayHUD& HUD, float X, float Width) { HUD.SliderLeft = X; HUD.SliderWidth = Width; }
    static void Reset(AAshPlayHUD& HUD)
    {
        HUD.MenuHitRows.Reset();
    }

    static void Add(AAshPlayHUD& HUD, const int32 Index, const float X, const float Y, const float Width, const float Height)
    {
        if (Index == INDEX_NONE || Width <= 0.f || Height <= 0.f)
        {
            return;
        }

        FAshHUDMenuHitRow& Hit = HUD.MenuHitRows.AddDefaulted_GetRef();
        Hit.Index = Index;
        Hit.X = X;
        Hit.Y = Y;
        Hit.Width = Width;
        Hit.Height = Height;
    }
};

namespace
{
FString JoinStrings(const TArray<FString>& Items, const TCHAR* Separator)
{
    FString Result;
    for (int32 Index = 0; Index < Items.Num(); ++Index)
    {
        if (Index > 0)
        {
            Result += Separator;
        }
        Result += Items[Index];
    }
    return Result;
}

FString FormatClock(const double Seconds)
{
    const int32 Whole = FMath::Max(0, FMath::CeilToInt(Seconds));
    return FString::Printf(TEXT("%d:%02d"), Whole / 60, Whole % 60);
}

FString FloorName(const Ashen::EFloor Floor)
{
    switch (Floor)
    {
    case Ashen::EFloor::B1: return TEXT("B1");
    case Ashen::EFloor::F2: return TEXT("2F");
    case Ashen::EFloor::F1:
    default: return TEXT("1F");
    }
}

FString PhaseName(const Ashen::FDayState& Day)
{
    if (Day.Relief.Chapter == Ashen::EReliefChapter::Relief)
    {
        if (Day.Phase == Ashen::EDayPhase::Dusk) return TEXT("次日黄昏");
        if (Day.Phase == Ashen::EDayPhase::Night) return TEXT("第二更");
        if (Day.Phase == Ashen::EDayPhase::Ended) return TEXT("交班");
    }
    switch (Day.Phase)
    {
    case Ashen::EDayPhase::Tutorial: return TEXT("清晨");
    case Ashen::EDayPhase::Day: return TEXT("白天");
    case Ashen::EDayPhase::Dusk: return TEXT("黄昏");
    case Ashen::EDayPhase::Night: return TEXT("夜间");
    case Ashen::EDayPhase::Dawn: return TEXT("晨曦");
    case Ashen::EDayPhase::Ended: return TEXT("晨曦");
    case Ashen::EDayPhase::Failed: return TEXT("夜间");
    default: return TEXT("守夜");
    }
}

FString PhaseDetail(const Ashen::FDayState& Day, const Ashen::FWalker& Pose)
{
    if (Day.Phase == Ashen::EDayPhase::Day)
    {
        return FString::Printf(TEXT("距黄昏 %s · %s"), *FormatClock(Ashen::DayLength - Day.Clock), *FloorName(Pose.Floor));
    }
    if (Day.Phase == Ashen::EDayPhase::Dusk)
    {
        return FString::Printf(TEXT("距入夜 %s · %s"), *FormatClock(Ashen::DuskLength - Day.Clock), *FloorName(Pose.Floor));
    }
    if (Day.Phase == Ashen::EDayPhase::Night)
    {
        return FString::Printf(TEXT("距晨曦 %s · %s"), *FormatClock(Ashen::NightLength - Day.Clock), *FloorName(Pose.Floor));
    }
    if (Day.Phase == Ashen::EDayPhase::Ended && Day.Relief.bNightFinish) return TEXT("夜间放行");
    if (Day.Phase == Ashen::EDayPhase::Dawn || Day.Phase == Ashen::EDayPhase::Ended)
    {
        return FString::Printf(TEXT("天已亮 · %s"), *FloorName(Pose.Floor));
    }
    if (Day.Phase == Ashen::EDayPhase::Failed)
    {
        return FString::Printf(TEXT("守夜失败 · %s"), *FloorName(Pose.Floor));
    }
    return FString::Printf(TEXT("门房 · %s"), *FloorName(Pose.Floor));
}

int32 RepairCount(const Ashen::FDayState& Day)
{
    return int32(Day.Repairs.Lamp) + int32(Day.Repairs.Gate) + int32(Day.Repairs.Bolt);
}

FString GoalText(const Ashen::FDayState& Day)
{
    if (Day.Relief.Chapter == Ashen::EReliefChapter::Relief) return Ashen::DayObjective(Day);
    if (Day.Relief.Chapter == Ashen::EReliefChapter::FirstBell && Day.Phase == Ashen::EDayPhase::Dawn && Day.Installed)
        return TEXT("去门房外敲晨钟，接下第二守的值令");
    if (Day.Phase == Ashen::EDayPhase::Tutorial)
    {
        if (!Day.HasLantern)
        {
            return TEXT("拾取床边矮凳上的提灯");
        }
        if (!Day.BoardRead)
        {
            return TEXT("查看门边的任务板");
        }
        return TEXT("从门边离开门房，开始白天");
    }

    if (Day.Phase == Ashen::EDayPhase::Day)
    {
        FString Supplies;
        if (!Day.Taken.Shelf)
        {
            Supplies = TEXT("搜集西侧货架的物资");
        }
        else if (!Day.Taken.Crate)
        {
            Supplies = TEXT("搜集礼拜堂外货箱的物资");
        }
        else
        {
            Supplies = TEXT("物资可用于修复");
        }
        return FString::Printf(
            TEXT("%s，最多修两处（已修 %d/2）。\n到床铺可休息到黄昏。"),
            *Supplies,
            FMath::Min(2, RepairCount(Day)));
    }

    if (Day.Phase == Ashen::EDayPhase::Dusk)
    {
        return TEXT("回门房补油、做热食，准备入夜。\n到壁炉可等到入夜。");
    }

    if (Day.Phase == Ashen::EDayPhase::Night)
    {
        if (Day.Rung)
        {
            return TEXT("晨钟响了");
        }
        if (Day.Installed)
        {
            return TEXT("在门房外的晨钟再交互一次，敲响它");
        }
        if (!Day.HasClapper)
        {
            return TEXT("到礼拜堂祭台匣取出钟舌");
        }
        if (!Day.ReturnedBeforeDawn)
        {
            return TEXT("带着钟舌回门房");
        }
        return TEXT("守住炉火，等到晨曦（也可在壁炉旁快进）");
    }

    if (Day.Phase == Ashen::EDayPhase::Dawn)
    {
        if (!Day.HasClapper && !Day.Installed)
        {
            return TEXT("天亮了。到礼拜堂祭台匣取出钟舌");
        }
        if (!Day.Installed)
        {
            return TEXT("到门房外的晨钟装上钟舌");
        }
        return TEXT("在门房外的晨钟再交互一次，敲响它");
    }

    if (Day.Phase == Ashen::EDayPhase::Ended)
    {
        return TEXT("晨钟响了");
    }
    if (Day.Phase == Ashen::EDayPhase::Failed)
    {
        return TEXT("守夜失败");
    }
    return Ashen::DayObjective(Day);
}

void DrawTopLeft(FAshUIDraw& Draw, const Ashen::FDayState& Day, const Ashen::FWalker& Pose)
{
    const float S = Draw.Scale();
    const float X = 34*S, Y = 30*S;
    const FString Phase = PhaseName(Day), Detail = PhaseDetail(Day, Pose), Goal = GoalText(Day);
    const float Max = FMath::Min(490*S, Draw.Width()*.39f);
    const float PhaseW = Draw.DisplaySize(Phase,1.36f,.8f*S).X;
    const float GoalW = FMath::Min(Max, float(Draw.Measure(Goal,.96f).X)+S);
    const float BodyW = FMath::Max(GoalW, PhaseW+21*S+float(Draw.Measure(Detail,.82f).X));
    const float BodyH = Draw.MeasureParagraph(Goal,GoalW,.96f);
    Draw.Shade(X-4*S,Y,BodyW+12*S,BodyH+39*S,.90f);
    Draw.Display(Phase,X,Y-5*S,1.36f,AshUIStyle::Text,.8f*S);
    Draw.Text(Detail,X+PhaseW+16*S,Y+8*S,AshUIStyle::Dim,.82f);
    Draw.Paragraph(Goal,X,Y+37*S,GoalW,AshUIStyle::Text,.96f);
}

void DrawGauge(
    FAshUIDraw& Draw,
    const FString& Label,
    const FString& Value,
    const float Ratio,
    const FLinearColor& Color,
    const bool bLow,
    const float X,
    const float Y,
    const float LabelWidth,
    const float TrackWidth)
{
    const float S = Draw.Scale();
    const float LabelSize = 0.88f;
    const float ValueSize = 0.82f;
    const float RowHeight = 30.f * S;
    Draw.Text(Label, X, Y + (RowHeight - Draw.LineHeight(LabelSize)) * 0.5f, AshUIStyle::Dim, LabelSize, EAshTextAlign::Left, false, false, 0.3f * S);

    const float TrackX = X + LabelWidth;
    const float TrackY = Y + 13.f * S;
    const float TrackH = 5.f * S;
    Draw.Rect(AshUIStyle::Line, TrackX, TrackY, TrackWidth, TrackH);
    const float FillWidth = TrackWidth * FMath::Clamp(Ratio, 0.f, 1.f);
    Draw.Rect(Color, TrackX, TrackY, FillWidth, TrackH);
    if (bLow && FillWidth > 3*S)
        Draw.Hatching(TrackX, TrackY, FillWidth, TrackH, AshUIStyle::Stone, 6*S);
    for (int32 Tick = 0; Tick <= 4; ++Tick)
    {
        const float TickX = TrackX + (TrackWidth-S) * (.25f * Tick);
        Draw.Rect(AshUIStyle::LineStrong, TickX, TrackY+TrackH+S, S, (Tick==0 || Tick==4) ? 3*S : 2*S);
    }

    const float ValueX = TrackX + TrackWidth + 12.f * S;
    Draw.Text(
        Value,
        ValueX,
        Y + (RowHeight - Draw.LineHeight(ValueSize, bLow)) * 0.5f,
        bLow ? AshUIStyle::Text : AshUIStyle::Dim,
        ValueSize,
        EAshTextAlign::Left,
        false,
        bLow);
}

float DrawStatusBars(FAshUIDraw& Draw, const Ashen::FDayState& Day)
{
    const float S = Draw.Scale();
    const float PanelW = FMath::Min(Draw.Width()*.35f, 346*S);
    const float PanelH = 92*S, X = 38*S, Y = Draw.Height()-35*S-PanelH;
    Draw.Shade(X-7*S,Y,PanelW,PanelH,.90f);
    const float LabelW = 52*S, TrackW = PanelW-LabelW-114*S;
    const float BarX = X;
    float BarY = Y + 3*S;

    const float HealthRatio = Day.Health / 100.f;
    const bool bHealthLow = Day.Health <= 30.0;
    const FString HealthText = Day.Health <= 30.0
        ? FString::Printf(TEXT("%d  危险"), FMath::CeilToInt(Day.Health))
        : FString::Printf(TEXT("%d"), FMath::CeilToInt(Day.Health));
    DrawGauge(Draw, TEXT("生命"), HealthText, HealthRatio, AshUIStyle::Danger, bHealthLow, BarX, BarY, LabelW, TrackW);
    BarY += 27.f * S;

    const float ColdRatio = Day.Cold / Ashen::HearthColdThreshold;
    FString ColdText;
    bool bColdLow = false;
    if (ColdRatio >= 1.f)
    {
        ColdText = TEXT("冻伤中！");
        bColdLow = true;
    }
    else if (ColdRatio >= 0.75f)
    {
        ColdText = TEXT("快冻僵了");
        bColdLow = true;
    }
    else if (ColdRatio > 0.02f)
    {
        ColdText = FString::Printf(TEXT("%d%%"), FMath::RoundToInt(ColdRatio * 100.f));
    }
    else
    {
        ColdText = TEXT("暖和");
    }
    DrawGauge(Draw, TEXT("冷量"), ColdText, ColdRatio, AshUIStyle::Cold, bColdLow, BarX, BarY, LabelW, TrackW);
    BarY += 27.f * S;

    const float OilRatio = Day.HasLantern ? Day.LanternOil / Ashen::LanternMaxOil : 0.f;
    FString OilText;
    bool bOilLow = false;
    if (!Day.HasLantern)
    {
        OilText = TEXT("无提灯");
    }
    else
    {
        const double LightSeconds = Ashen::WickSeconds(Day.LanternOil,Day.Difficulty,Day.LanternRaised);
        OilText = FormatClock(LightSeconds);
        if (Day.LanternOil <= 0.0)
        {
            OilText += TEXT(" 耗尽");
            bOilLow = true;
        }
        else if (Day.LanternRaised)
        {
            OilText += TEXT(" 举灯×3");
            bOilLow = LightSeconds < 30.0;
        }
        else if (Day.LanternOn)
        {
            if (LightSeconds < 30.0)
            {
                OilText += TEXT(" 将尽");
                bOilLow = true;
            }
        }
        else
        {
            OilText += TEXT(" 已熄");
        }
    }
    DrawGauge(Draw, TEXT("灯油"), OilText, OilRatio, AshUIStyle::Amber, bOilLow, BarX, BarY, LabelW, TrackW);
    return Y;
}

void DrawInventory(FAshUIDraw& Draw, const Ashen::FDayState& Day, const AAshPlayPawn& Pawn)
{
    const float S = Draw.Scale(), Right = Draw.Width()-38*S, Bottom = Draw.Height()-37*S;
    // No permanent empty slots. The ledger retains the full manifest, including zeros.
    struct FSupply { EAshFolioCut Cut; int32 Amount; const TCHAR* Name; };
    const FSupply Bag[]={{EAshFolioCut::Wood,Day.Inv.Wood,TEXT("木料")},{EAshFolioCut::Iron,Day.Inv.Iron,TEXT("铁件")},
        {EAshFolioCut::Oil,Day.Inv.Oil,TEXT("灯油")},{EAshFolioCut::Meal,Day.Inv.Meal,TEXT("热食")},
        {EAshFolioCut::Clapper,Day.HasClapper && !Day.Installed ? 1 : 0,TEXT("钟舌")}};
    float Used=0;
    for (const FSupply& Item : Bag) if (Item.Amount>0) Used+=62*S;
    const FString Open = Pawn.MouseOnly() ? FString(TEXT("中键   工具栏")) : FString::Printf(TEXT("%s   行囊"),*Pawn.BindingName(8));
    const float HintW = Draw.Measure(Open,.79f).X;
    const float W=FMath::Max(Used,HintW), H=Used>0 ? 79*S : 25*S;
    Draw.Shade(Right-W,Bottom-H,W,H,.89f);
    float CX=Right-Used+31*S;
    for (const FSupply& Item : Bag)
    {
        if (Item.Amount<=0) continue;
        Draw.Cut(Item.Cut,CX-22*S,Bottom-73*S,24*S,24*S,AshUIStyle::Warm);
        Draw.Text(FString::FromInt(Item.Amount),CX+6*S,Bottom-71*S,AshUIStyle::Text,.85f);
        Draw.Text(Item.Name,CX,Bottom-48*S,AshUIStyle::Dim,.72f,EAshTextAlign::Center);
        CX+=62*S;
    }
    Draw.Text(Open,Right,Bottom-Draw.LineHeight(.79f),AshUIStyle::Dim,.79f,EAshTextAlign::Right);
}

void DrawEdgeEffects(FAshUIDraw& Draw, const Ashen::FDayState& Day, const double ThreatAmount, const bool bThreatCues)
{
    const float S = Draw.Scale();
    const float ColdRatio = FMath::Clamp(float(Day.Cold / Ashen::HearthColdThreshold), 0.f, 1.f);
    const float ColdIntensity = ColdRatio > 0.6f ? (ColdRatio - 0.6f) / 0.4f : 0.f;
    const float LowHealthIntensity = Day.Health <= 30.f ? FMath::Clamp((30.f - float(Day.Health)) / 30.f + 0.22f, 0.f, 1.f) : 0.f;
    const float HurtIntensity = FMath::Max(LowHealthIntensity, FMath::Clamp(float(Day.HurtFlash) * 1.5f, 0.f, 1.f));

    auto Vignette = [&](const FLinearColor& BaseColor, const float Intensity)
    {
        if (Intensity <= 0.f)
        {
            return;
        }
        const int32 Bands = 7;
        for (int32 I = 0; I < Bands; ++I)
        {
            const float T = static_cast<float>(I + 1) / static_cast<float>(Bands);
            const float Thickness = 10.f * S + 18.f * S * (1.f - T);
            FLinearColor Color = BaseColor;
            Color.A = 0.045f * Intensity;
            Draw.Rect(Color, 0.f, 0.f, Draw.Width(), Thickness);
            Draw.Rect(Color, 0.f, Draw.Height() - Thickness, Draw.Width(), Thickness);
            Draw.Rect(Color, 0.f, 0.f, Thickness, Draw.Height());
            Draw.Rect(Color, Draw.Width() - Thickness, 0.f, Thickness, Draw.Height());
        }
    };

    Vignette(AshUIStyle::Cold, ColdIntensity);
    Vignette(AshUIStyle::Danger, HurtIntensity);
    const float Threat = FMath::Clamp(float(ThreatAmount), 0.f, 1.f);
    Vignette(FLinearColor(0.01f, 0.008f, 0.009f, 1.f), Threat);
    if (bThreatCues && Threat > .02f)
    {
        // A slow heartbeat on the frame edge: readable at a glance, never a full-screen flash.
        const float Beat = .55f + .45f * FMath::Square(FMath::Sin(float(FApp::GetCurrentTime()) * 3.1f));
        Vignette(FLinearColor(.38f, .05f, .04f, 1.f), FMath::Min(1.f, 1.6f * Threat * Beat));
    }
}

/** Ring markers around the crosshair for shades that hunt the warden or stand close on the same floor. */
void DrawShadeBearings(FAshUIDraw& Draw, const AAshPlayPawn& Pawn)
{
    const Ashen::FDayState& Day = Pawn.DayState();
    if (Day.Phase != Ashen::EDayPhase::Night || !Pawn.ShowsThreatCues())
    {
        return;
    }
    const float S = Draw.Scale();
    const float CX = Draw.Width() * .5f, CY = Draw.Height() * .5f, R = 132.f * S;
    const Ashen::FWalker& Me = Pawn.Pose();
    for (const Ashen::FGhostState& G : Pawn.GhostState().Ghosts)
    {
        if (G.Mode == Ashen::EGhostMode::Dissolve || G.Mode == Ashen::EGhostMode::Gone || G.Mode == Ashen::EGhostMode::Flee)
        {
            continue;
        }
        const double Dx = G.X - Me.X, Dz = G.Z - Me.Z, Dist = FMath::Sqrt(Dx * Dx + Dz * Dz);
        const bool bHunting = Ashen::GhostThreatens(G);
        const bool bClose = G.Floor == Me.Floor && Dist < 11.0;
        if (!bHunting && !bClose)
        {
            continue;
        }
        const float Angle = float(FMath::UnwindRadians(FMath::Atan2(Dx, Dz) - Pawn.ViewYaw()));
        const float Near = FMath::Clamp(1.f - float(Dist) / 16.f, .25f, 1.f);
        const bool bStrike = G.Mode == Ashen::EGhostMode::Windup;
        const float Pulse = bStrike ? .6f + .4f * FMath::Abs(FMath::Sin(float(FApp::GetCurrentTime()) * 12.f)) : 1.f;
        FLinearColor Tint = G.Kind == Ashen::EGhostKind::Grey ? AshUIStyle::Text : AshUIStyle::Danger;
        Tint.A = (bHunting ? .92f : .55f) * Near * Pulse;
        // Screen-space direction: up is ahead, right is the warden's right.
        const float Sx = FMath::Sin(Angle), Sy = -FMath::Cos(Angle);
        const float MX = CX + Sx * R, MY = CY + Sy * R;
        // Chevron pointing outward toward the shade; heavier while it hunts.
        const float L = (bHunting ? 15.f : 11.f) * S, Wd = (bHunting ? 9.f : 7.f) * S;
        const float Tx = MX + Sx * L * .5f, Ty = MY + Sy * L * .5f;
        const float Bx = MX - Sx * L * .5f, By = MY - Sy * L * .5f;
        const float Px = -Sy, Py = Sx;
        const FLinearColor Under(0.f, 0.f, 0.f, Tint.A * .7f);
        Draw.Line(Bx + Px * Wd, By + Py * Wd, Tx, Ty, Under, 4.f * S);
        Draw.Line(Bx - Px * Wd, By - Py * Wd, Tx, Ty, Under, 4.f * S);
        Draw.Line(Bx + Px * Wd, By + Py * Wd, Tx, Ty, Tint, 2.f * S);
        Draw.Line(Bx - Px * Wd, By - Py * Wd, Tx, Ty, Tint, 2.f * S);
        if (G.Floor != Me.Floor)
        {
            Draw.Text(G.Floor > Me.Floor ? TEXT("上") : TEXT("下"), MX - Sx * 18.f * S, MY - Sy * 18.f * S - 8.f * S,
                Tint, .62f, EAshTextAlign::Center, true);
        }
    }
}

/** How exposed the warden is right now: lit or dark, quiet or loud. Night only. */
void DrawPresence(FAshUIDraw& Draw, const AAshPlayPawn& Pawn, const float Bottom)
{
    const Ashen::FDayState& Day = Pawn.DayState();
    if (Day.Phase != Ashen::EDayPhase::Night || !Pawn.ShowsThreatCues())
    {
        return;
    }
    const float S = Draw.Scale();
    const bool bLit = Ashen::PlayerStandsInLight(Day, Pawn.Pose());
    const bool bLoud = Pawn.IsMakingNoise();
    const FString Seen = bLit ? FString(TEXT("身处光中 · 幽影远远就能看见你")) : FString(TEXT("隐于暗处"));
    const FString Heard = bLoud ? FString(TEXT("脚步声传开 · 9 米内可闻")) : FString();
    const float X = 38.f * S;
    const float H = (Heard.IsEmpty() ? 24.f : 46.f) * S;
    const float Y = Bottom - H;
    const float W = FMath::Max(float(Draw.Measure(Seen, .78f).X), Heard.IsEmpty() ? 0.f : float(Draw.Measure(Heard, .78f).X)) + 34.f * S;
    Draw.Shade(X - 7.f * S, Y - 2.f * S, W, H, .82f);
    // Eye glyph: an open amber eye in light, a closed dim lid in the dark.
    const float EX = X + 8.f * S, EY = Y + 10.f * S;
    if (bLit)
    {
        Draw.Diamond(EX, EY, 6.f * S, AshUIStyle::Amber);
        Draw.Diamond(EX, EY, 2.5f * S, AshUIStyle::PanelDeep);
    }
    else
    {
        Draw.Rect(AshUIStyle::Dim, EX - 6.f * S, EY, 12.f * S, FMath::Max(1.f, 1.5f * S));
    }
    Draw.Text(Seen, X + 22.f * S, Y, bLit ? AshUIStyle::Amber : AshUIStyle::Dim, .78f);
    if (!Heard.IsEmpty())
    {
        const float Beat = .6f + .4f * FMath::Abs(FMath::Sin(float(FApp::GetCurrentTime()) * 7.f));
        Draw.Text(Heard, X + 22.f * S, Y + 22.f * S, AshUIStyle::Danger.CopyWithNewOpacity(Beat), .78f);
        for (int32 Ring = 0; Ring < 3; ++Ring)
        {
            Draw.Rect(AshUIStyle::Danger.CopyWithNewOpacity(Beat * (1.f - Ring * .3f)), EX - 6.f * S + Ring * 5.f * S,
                Y + 34.f * S - (2.f + Ring * 2.f) * S, 2.f * S, (4.f + Ring * 4.f) * S);
        }
    }
}

void DrawCrosshair(FAshUIDraw& Draw, const bool bActive)
{
    const float S = Draw.Scale();
    const float CX = Draw.Width() * 0.5f;
    const float CY = Draw.Height() * 0.5f;
    Draw.Rect(FLinearColor(0.f, 0.f, 0.f, 0.72f), CX - 2.2f * S, CY - 2.2f * S, 4.4f * S, 4.4f * S);
    Draw.Rect(bActive ? AshUIStyle::Amber : AshUIStyle::Text, CX - 1.2f * S, CY - 1.2f * S, 2.4f * S, 2.4f * S);
}

void DrawToast(FAshUIDraw& Draw, const FString& Message)
{
    const float S = Draw.Scale();
    const float MaxWidth = FMath::Min(Draw.Width() * 0.52f, 760.f * S);
    const TArray<FString> Lines = Draw.Wrap(Message, MaxWidth - 36.f * S, 0.96f);
    float Width = 0.f;
    for (const FString& Line : Lines)
    {
        Width = FMath::Max(Width, Draw.Measure(Line, 0.96f).X);
    }
    Width = FMath::Min(MaxWidth, Width + 36.f * S);
    const float Height = Lines.Num() * Draw.LineHeight(0.96f) * 1.16f + 16.f * S;
    const float X = (Draw.Width() - Width) * 0.5f;
    const float Y = 35.f * S;
    Draw.Shade(X,Y,Width,Height,.92f);
    Draw.Rect(AshUIStyle::Line, X, Y, Width, FMath::Max(1.f, S));
    Draw.Rect(AshUIStyle::Line, X, Y + Height - FMath::Max(1.f, S), Width, FMath::Max(1.f, S));
    float LineY = Y + 8.f * S;
    for (const FString& Line : Lines)
    {
        Draw.Text(Line, Draw.Width() * 0.5f, LineY, AshUIStyle::Text, 0.96f, EAshTextAlign::Center, true);
        LineY += Draw.LineHeight(0.96f) * 1.16f;
    }
}

void DrawPrompt(FAshUIDraw& Draw, AAshPlayPawn& Pawn, const FString& Prompt)
{
    const float S = Draw.Scale();
    const auto& R=Pawn.DayState().Relief;
    if (R.Hold!=Ashen::EWatchHold::None)
    {
        using namespace Ashen;
        const TCHAR* Label=TEXT(""); double Fraction=0.;
        switch (R.Hold)
        {
        case EWatchHold::North: case EWatchHold::East: Label=R.Hold==EWatchHold::North ? TEXT("向北岗发信") : TEXT("向东岗发信"); Fraction=R.Beam/BeamSeconds; break;
        case EWatchHold::Hatch: Label=TEXT("静听三叩 · 接取名册"); Fraction=R.Listen/ListenSeconds; break;
        case EWatchHold::Bind: Label=TEXT("扎紧名册"); Fraction=R.Binding/BindSeconds; break;
        case EWatchHold::Hearth: Label=TEXT("守炉至晨曦"); Fraction=R.HearthHold/HearthHoldSeconds; break;
        default: break;
        }
        const FString Key=Pawn.MouseOnly()?TEXT("右键"):Pawn.BindingName(5);
        const FString Words=FString::Printf(TEXT("长按　%s　%d%%"),Label,FMath::FloorToInt(FMath::Clamp(Fraction,0.,1.)*100.));
        const float K=Draw.KeyBadgeSize(Key,27*S).X, W=Draw.Measure(Words,1.f).X+K+46*S, X=(Draw.Width()-W)*.5f, Y=Draw.Height()*.65f;
        const float H=FMath::Max(42*S,Draw.LineHeight(1.f)+16*S);
        Draw.Ink(X,Y,W,H,.94f,false); Draw.KeyBadge(Key,X+13*S,Y+(H-25*S)*.5f,27*S);
        Draw.Text(Words,X+K+23*S,Y+(H-Draw.LineHeight(1.f))*.5f,AshUIStyle::Text,1.f);
        Draw.Rect(AshUIStyle::Line,X,Y+H,W,3*S);
        Draw.Rect(AshUIStyle::Amber,X,Y+H,W*float(FMath::Clamp(Fraction,0.,1.)),3*S);
        return;
    }
    if (Prompt.IsEmpty()) return;
    const Ashen::FDayState& Day = Pawn.DayState();
    const Ashen::FWalker& Pose = Pawn.Pose();
    const double PawnYaw = FMath::DegreesToRadians(Pawn.GetActorRotation().Yaw + 90.0);
    const Ashen::FDayTarget Target = Ashen::PickDayTarget(Day, Pose.X, Pose.Y, Pose.Z, Pose.Floor, PawnYaw);
    const bool bTargetPrompt = Target.IsValid() && Prompt.Contains(Target.Label);

    if (!bTargetPrompt)
    {
        DrawToast(Draw, Prompt);
        return;
    }

    const bool bEnabled = Target.bEnabled;
    const FString InteractKey = Pawn.MouseOnly()
        ? FString(TEXT("右键"))
        : (Pawn.BindingName(5).IsEmpty() ? FString(TEXT("E")) : Pawn.BindingName(5));
    const float KeyW = Draw.KeyBadgeSize(InteractKey, 27.f * S).X;
    const float MaxWidth = FMath::Min(Draw.Width() * 0.62f, 850.f * S);
    const float TextMax = MaxWidth - (bEnabled ? KeyW + 41.f * S : 34.f * S);
    const TArray<FString> Lines = Draw.Wrap(Target.Label, TextMax, 1.0f);
    const FString Reason = bEnabled ? FString() : Target.Reason;
    const TArray<FString> ReasonLines = Reason.IsEmpty() ? TArray<FString>() : Draw.Wrap(Reason, TextMax, 0.76f);

    float ContentW = 0.f;
    for (const FString& Line : Lines)
    {
        ContentW = FMath::Max(ContentW, Draw.Measure(Line, 1.0f).X);
    }
    for (const FString& Line : ReasonLines)
    {
        ContentW = FMath::Max(ContentW, Draw.Measure(Line, 0.76f).X);
    }

    const float LabelH = Lines.Num() * Draw.LineHeight(1.0f) * 1.12f;
    const float ReasonH = ReasonLines.Num() * Draw.LineHeight(0.76f) * 1.12f;
    const float Width = FMath::Min(MaxWidth, ContentW + (bEnabled ? KeyW + 55.f * S : 34.f * S));
    const float Height = FMath::Max(39.f * S, LabelH + ReasonH + 12.f * S);
    const float X = (Draw.Width() - Width) * 0.5f;
    const float Y = Draw.Height() * 0.65f;

    Draw.Ink(X, Y, Width, Height, .94f, false);
    if (bEnabled)
    {
        Draw.Rect(AshUIStyle::Line, X, Y, Width, FMath::Max(1.f, S));
        Draw.Rect(AshUIStyle::Line, X, Y + Height - FMath::Max(1.f, S), Width, FMath::Max(1.f, S));
    }
    else
    {
        const float Dash = 8.f * S;
        for (float DX = X; DX < X + Width; DX += Dash * 2.f)
        {
            Draw.Rect(AshUIStyle::LineStrong, DX, Y, FMath::Min(Dash, X + Width - DX), FMath::Max(1.f, S));
            Draw.Rect(AshUIStyle::LineStrong, DX, Y + Height - FMath::Max(1.f, S), FMath::Min(Dash, X + Width - DX), FMath::Max(1.f, S));
        }
    }

    float TextX = X + 17.f * S;
    if (bEnabled)
    {
        Draw.KeyBadge(InteractKey, X + 13.f * S, Y + (Height - 25.f * S) * 0.5f, 27.f * S);
        TextX = X + 13.f * S + KeyW + 11.f * S;
    }
    float TextY = Y + (Height - (LabelH + ReasonH)) * 0.5f;
    for (const FString& Line : Lines)
    {
        Draw.Text(Line, TextX, TextY, bEnabled ? AshUIStyle::Text : AshUIStyle::Dim, 1.0f, EAshTextAlign::Left, true);
        TextY += Draw.LineHeight(1.0f) * 1.12f;
    }
    for (const FString& Line : ReasonLines)
    {
        Draw.Text(Line, TextX, TextY, AshUIStyle::Dim, 0.76f, EAshTextAlign::Left, true);
        TextY += Draw.LineHeight(0.76f) * 1.12f;
    }
}


enum class EAshGuideTarget : uint8
{
    None,
    Lantern,
    Board,
    Shelf,
    Crate,
    Hearth,
    Chest,
    Bell,
    Bolt,
    GatehouseDoor,
    ChapelFront, SignalWick, SignalPost, Hatch, Registry
};

struct FAshGuideStep
{
    bool bValid = false;
    double X = 0.0;
    double Y = 0.0;
    double Z = 0.0;
    Ashen::EFloor Floor = Ashen::EFloor::F1;
    bool bStairs = false;
    Ashen::EFloor NextFloor = Ashen::EFloor::F1;
};

bool SameDoors(const Ashen::FDoors& A, const Ashen::FDoors& B)
{
    return A.Gatehouse == B.Gatehouse && A.Gate == B.Gate && A.ChapelFront == B.ChapelFront;
}

EAshGuideTarget GuideDestination(const Ashen::FDayState& Day, const Ashen::FWalker& Pose)
{
    if (Day.Phase == Ashen::EDayPhase::Tutorial)
    {
        return Day.HasLantern ? EAshGuideTarget::Board : EAshGuideTarget::Lantern;
    }

    EAshGuideTarget Goal = EAshGuideTarget::None;
    if (Day.Phase == Ashen::EDayPhase::Day)
    {
        if (Day.Taken.Shelf && Day.Taken.Crate)
        {
            return EAshGuideTarget::None;
        }
        Goal = Day.Taken.Shelf ? EAshGuideTarget::Crate : EAshGuideTarget::Shelf;
    }
    else if (Day.Phase == Ashen::EDayPhase::Dusk)
    {
        Goal = EAshGuideTarget::Hearth;
    }
    else if (Day.Phase == Ashen::EDayPhase::Night || Day.Phase == Ashen::EDayPhase::Dawn)
    {
        if (Day.Rung)
        {
            return EAshGuideTarget::None;
        }
        if (Day.Relief.Chapter == Ashen::EReliefChapter::Relief)
        {
            const auto& R = Day.Relief;
            if (R.Ledger == 3 && R.Signal == 3) Goal = EAshGuideTarget::Bell;
            else if (R.Ledger == 2) Goal = EAshGuideTarget::Registry;
            else if (R.Signal == 1 || R.Signal == 2) Goal = EAshGuideTarget::SignalPost;
            else if (R.Signal == 3 || R.Ledger == 1 || (R.Ledger == 0 && Pose.Floor != Ashen::EFloor::F2)) Goal = EAshGuideTarget::Hatch;
            else Goal = EAshGuideTarget::SignalWick;
        }
        else Goal = Day.Installed
            ? EAshGuideTarget::Bell
            : (!Day.HasClapper
                ? EAshGuideTarget::Chest
                : (Day.Phase == Ashen::EDayPhase::Dawn ? EAshGuideTarget::Bell : EAshGuideTarget::Hearth));
    }
    else
    {
        return EAshGuideTarget::None;
    }

    const Ashen::ERegion Region = Pose.Floor == Ashen::EFloor::F1
        ? Ashen::RegionAt(Pose.X, Pose.Z)
        : Ashen::ERegion::Courtyard;
    if (!Day.Doors.Gatehouse
        && Pose.Floor == Ashen::EFloor::F1
        && Region == Ashen::ERegion::Gatehouse
        && Goal != EAshGuideTarget::Hearth && Goal != EAshGuideTarget::Registry)
    {
        return Day.Bolted ? EAshGuideTarget::Bolt : EAshGuideTarget::GatehouseDoor;
    }
    if (!Day.Doors.ChapelFront
        && Pose.Floor == Ashen::EFloor::F1
        && ((Region == Ashen::ERegion::Chapel) != (Goal == EAshGuideTarget::Chest)))
    {
        return EAshGuideTarget::ChapelFront;
    }
    if (!Day.Doors.Gatehouse
        && Region != Ashen::ERegion::Gatehouse
        && (Goal == EAshGuideTarget::Hearth || Goal == EAshGuideTarget::Registry))
    {
        return Day.Bolted ? EAshGuideTarget::None : EAshGuideTarget::GatehouseDoor;
    }
    return Goal;
}

FString GuideLabel(const EAshGuideTarget Target)
{
    switch (Target)
    {
    case EAshGuideTarget::Lantern: return TEXT("拾取提灯");
    case EAshGuideTarget::Board: return TEXT("查看任务板");
    case EAshGuideTarget::SignalWick: return TEXT("去西步道取信火");
    case EAshGuideTarget::SignalPost: return TEXT("去北垛发灯号");
    case EAshGuideTarget::Hatch: return TEXT("去地下封门");
    case EAshGuideTarget::Registry: return TEXT("登记名册");
    case EAshGuideTarget::Shelf: return TEXT("搜集西侧货架");
    case EAshGuideTarget::Crate: return TEXT("搜集礼拜堂外货箱");
    case EAshGuideTarget::Hearth: return TEXT("前往壁炉");
    case EAshGuideTarget::Chest: return TEXT("前往祭台匣");
    case EAshGuideTarget::Bell: return TEXT("前往晨钟");
    case EAshGuideTarget::Bolt: return TEXT("解除门闩");
    case EAshGuideTarget::GatehouseDoor: return TEXT("打开门房门");
    case EAshGuideTarget::ChapelFront: return TEXT("打开礼拜堂正门");
    default: return FString();
    }
}

bool GuideStand(const EAshGuideTarget Target, const Ashen::FWalker& Pose, Ashen::FGhostNavPoint& Out)
{
    double X = 0.0;
    double Z = 0.0;
    switch (Target)
    {
    case EAshGuideTarget::Lantern: X = 0.9; Z = -5.6; break;
    case EAshGuideTarget::SignalWick: Out = Ashen::FGhostNavPoint::At(-9.2,4.,15.2,Ashen::EFloor::F2); return true;
    case EAshGuideTarget::SignalPost: Out = Ashen::FGhostNavPoint::At(Ashen::SignalX,4.,Ashen::SignalZ,Ashen::EFloor::F2); return true;
    case EAshGuideTarget::Hatch: Out = Ashen::FGhostNavPoint::At(5.9,-3.,8.1,Ashen::EFloor::B1); return true;
    case EAshGuideTarget::Registry:
    case EAshGuideTarget::Board: X = 1.9; Z = -1.6; break;
    case EAshGuideTarget::Shelf: X = -8.2; Z = 6.2; break;
    case EAshGuideTarget::Crate: X = 12.1; Z = 19.4; break;
    case EAshGuideTarget::Hearth: X = -1.3; Z = -4.4; break;
    case EAshGuideTarget::Chest: X = 27.6; Z = 16.5; break;
    case EAshGuideTarget::Bell: X = 1.4; Z = 1.5; break;
    case EAshGuideTarget::Bolt: X = 0.4; Z = -1.1; break;
    case EAshGuideTarget::GatehouseDoor:
        X = 0.0;
        Z = (Pose.Floor == Ashen::EFloor::F1 && Ashen::RegionAt(Pose.X, Pose.Z) == Ashen::ERegion::Gatehouse) ? -1.0 : 1.4;
        break;
    case EAshGuideTarget::ChapelFront:
        X = Pose.Floor == Ashen::EFloor::F1 && Ashen::RegionAt(Pose.X, Pose.Z) == Ashen::ERegion::Chapel ? 14.4 : 12.6;
        Z = 16.5;
        break;
    default:
        return false;
    }

    const TOptional<Ashen::FSupport> Support = Ashen::SupportY(X, Z, 0.0);
    if (!Support.IsSet() || Support->Floor != Ashen::EFloor::F1)
    {
        return false;
    }
    Out = Ashen::FGhostNavPoint::At(X, Support->Y, Z, Support->Floor);
    return true;
}

bool SafeGuideLeg(const Ashen::FDayState& Day, const Ashen::FWalker& Pose, const Ashen::FGhostNavPoint& Point)
{
    if (!Point.bHasY || !Point.bHasFloor || Point.Floor != Pose.Floor)
    {
        return false;
    }

    const double DX = Point.X - Pose.X;
    const double DZ = Point.Z - Pose.Z;
    const int32 Count = FMath::Max(1, FMath::CeilToInt(FMath::Sqrt(DX * DX + DZ * DZ) / 0.35));

    // Sample the support continuously. Nav may fall back to a node behind a
    // wall, and a clear 2D line can still cross a stair shaft or floor hole.
    double PrevX = Pose.X;
    double PrevZ = Pose.Z;
    double PrevY = Pose.Y;
    Ashen::EFloor PrevFloor = Pose.Floor;
    for (int32 Index = 1; Index <= Count; ++Index)
    {
        const double Alpha = static_cast<double>(Index) / static_cast<double>(Count);
        const double X = FMath::Lerp(Pose.X, Point.X, Alpha);
        const double Z = FMath::Lerp(Pose.Z, Point.Z, Alpha);
        const TOptional<Ashen::FSupport> Support = Ashen::SupportY(X, Z, PrevY);
        if (!Support.IsSet() || Support->Floor != Pose.Floor || Support->Floor != PrevFloor || FMath::Abs(Support->Y - PrevY) > 0.5)
        {
            return false;
        }
        const double Y = FMath::Max(PrevY, Support->Y);
        const Ashen::FCollisionBoxes Boxes = Ashen::SolidBoxes(Day.Doors, Y);
        const Ashen::FCylinders Cylinders = Ashen::CylindersAt(Y);
        if (!Ashen::GhostWalkClear(PrevX, PrevZ, X, Z, Boxes, 0.3, Cylinders))
        {
            return false;
        }
        PrevX = X;
        PrevZ = Z;
        PrevY = Support->Y;
        PrevFloor = Support->Floor;
    }
    return PrevFloor == Point.Floor && FMath::Abs(PrevY - Point.Y) <= 0.5;
}

FAshGuideStep PlanGuide(const Ashen::FDayState& Day, const Ashen::FWalker& Pose, const EAshGuideTarget Target)
{
    FAshGuideStep Result;
    Ashen::FGhostNavPoint Stand;
    if (!GuideStand(Target, Pose, Stand))
    {
        return Result;
    }

    Ashen::FGhostNavContext Context;
    Context.Doors = Day.Doors;
    const Ashen::FGhostNavPoint From = Ashen::FGhostNavPoint::At(Pose.X, Pose.Y, Pose.Z, Pose.Floor);
    TArray<Ashen::FGhostNavPoint> Path;
    if (!Ashen::FindGhostPath(From, Stand, Context, true, Path) || Path.Num() == 0)
    {
        return Result;
    }

    int32 Index = 0;
    while (Index < Path.Num())
    {
        const double DX = Path[Index].X - Pose.X;
        const double DZ = Path[Index].Z - Pose.Z;
        if (FMath::Sqrt(DX * DX + DZ * DZ) > 0.03)
        {
            break;
        }
        ++Index;
    }
    if (!Path.IsValidIndex(Index) || !SafeGuideLeg(Day, Pose, Path[Index]))
    {
        return Result;
    }

    // Mirror the web route rule: if we are already at a corner waypoint, point
    // at the next safe leg instead of a zero-length instruction.
    const double FirstDX = Path[Index].X - Pose.X;
    const double FirstDZ = Path[Index].Z - Pose.Z;
    if (Path.IsValidIndex(Index + 1)
        && FMath::Sqrt(FirstDX * FirstDX + FirstDZ * FirstDZ) <= 0.18
        && SafeGuideLeg(Day, Pose, Path[Index + 1]))
    {
        ++Index;
    }

    const Ashen::FGhostNavPoint& Next = Path[Index];
    Result.bValid = true;
    Result.X = Next.X;
    Result.Y = Next.Y;
    Result.Z = Next.Z;
    Result.Floor = Next.Floor;
    for (const Ashen::FGhostNavPoint& Point : Path)
    {
        if (Point.Floor != Pose.Floor)
        {
            Result.bStairs = true;
            Result.NextFloor = Point.Floor;
            break;
        }
    }
    return Result;
}

FAshGuideStep GetGuideStep(const Ashen::FDayState& Day, const Ashen::FWalker& Pose)
{
    const EAshGuideTarget Target = GuideDestination(Day, Pose);
    static EAshGuideTarget CachedTarget = EAshGuideTarget::None;
    static bool bCached = false;
    static bool bCachedValid = false;
    static Ashen::EFloor CachedFloor = Ashen::EFloor::F1;
    static Ashen::FDoors CachedDoors;
    static double CachedX = 0.0;
    static double CachedY = 0.0;
    static double CachedZ = 0.0;
    static FAshGuideStep CachedStep;

    const double DX = Pose.X - CachedX;
    const double DY = Pose.Y - CachedY;
    const double DZ = Pose.Z - CachedZ;
    const double Moved = FMath::Sqrt(DX * DX + DY * DY + DZ * DZ);
    const bool bSameKey = bCached && Target == CachedTarget && Pose.Floor == CachedFloor && SameDoors(Day.Doors, CachedDoors);
    const double RefreshDistance = bCachedValid ? 0.22 : 0.08;
    if (bSameKey && Moved < RefreshDistance)
    {
        return CachedStep;
    }

    CachedTarget = Target;
    CachedFloor = Pose.Floor;
    CachedDoors = Day.Doors;
    CachedX = Pose.X;
    CachedY = Pose.Y;
    CachedZ = Pose.Z;
    CachedStep = Target == EAshGuideTarget::None ? FAshGuideStep() : PlanGuide(Day, Pose, Target);
    bCached = true;
    bCachedValid = CachedStep.bValid;
    return CachedStep;
}

void DrawGuide(FAshUIDraw& Draw, const AAshPlayPawn& Pawn, const FString& Prompt)
{
    if (!Prompt.IsEmpty())
    {
        return;
    }

    const Ashen::FDayState& Day = Pawn.DayState();
    const Ashen::FWalker& Pose = Pawn.Pose();
    const EAshGuideTarget Target = GuideDestination(Day, Pose);
    const FAshGuideStep Step = GetGuideStep(Day, Pose);
    if (!Step.bValid || Target == EAshGuideTarget::None)
    {
        return;
    }

    const double DX = Step.X - Pose.X;
    const double DZ = Step.Z - Pose.Z;
    const double Distance = FMath::Sqrt(DX * DX + DZ * DZ);
    if (Distance < 0.12)
    {
        return;
    }

    const float S = Draw.Scale();
    const double Yaw = FMath::DegreesToRadians(Pawn.GetActorRotation().Yaw + 90.0);
    const double Bearing = FMath::UnwindRadians(FMath::Atan2(DX, DZ) - Yaw);
    const FVector2D Direction(FMath::Sin(Bearing), -FMath::Cos(Bearing));
    const FVector2D Perp(-Direction.Y, Direction.X);
    const float CX = Draw.Width() * 0.5f;
    const float Sector = PI / 4.f;
    const float Wrapped = Bearing < 0.0 ? static_cast<float>(Bearing + 2.0 * PI) : static_cast<float>(Bearing);
    const int32 DirectionIndex = FMath::RoundToInt(Wrapped / Sector) % 8;
    const TCHAR* const Directions[] = {
        TEXT("前方"), TEXT("右前"), TEXT("右侧"), TEXT("右后"),
        TEXT("后方"), TEXT("左后"), TEXT("左侧"), TEXT("左前")
    };

    FString Label = GuideLabel(Target);
    if (Step.bStairs)
    {
        Label = FString::Printf(TEXT("楼梯 → %s"), *FloorName(Step.NextFloor));
    }
    const FString Cue = FString::Printf(
        TEXT("%s · %d 米 · %s"),
        Directions[DirectionIndex],
        FMath::RoundToInt(Distance),
        *Label);
    // A boxed bearing needle reads against both hearth and snow. No arrow crosses the actor or reticle.
    const float BoxW = Draw.Measure(Cue,.87f).X + 57*S;
    const float BoxH = FMath::Max(38*S, Draw.LineHeight(.87f)+10*S);
    const float BoxX = CX - BoxW*.5f;
    const float BoxY = Draw.Height() - ((Draw.Width()-BoxW < 920*S) ? 196*S : 100*S);
    Draw.Shade(BoxX,BoxY,BoxW,BoxH,.90f);
    const FVector2D Pin(BoxX+22*S,BoxY+BoxH*.5f);
    const FVector2D Tip = Pin+Direction*13*S, Tail = Pin-Direction*10*S;
    const FVector2D A = Pin+Perp*3.8f*S, B = Pin-Perp*3.8f*S;
    Draw.Line(Tail.X,Tail.Y,A.X,A.Y,AshUIStyle::LineStrong,S);
    Draw.Line(Tail.X,Tail.Y,B.X,B.Y,AshUIStyle::LineStrong,S);
    Draw.Line(A.X,A.Y,Tip.X,Tip.Y,AshUIStyle::Amber,1.6f*S);
    Draw.Line(B.X,B.Y,Tip.X,Tip.Y,AshUIStyle::Amber,1.6f*S);
    Draw.Line(Tip.X,Tip.Y,Pin.X,Pin.Y,AshUIStyle::Amber,1.6f*S);
    Draw.Text(Cue, BoxX+45*S, BoxY+(BoxH-Draw.LineHeight(.87f))*.5f, AshUIStyle::Text,.87f);
}

FString ControlLegend(const AAshPlayPawn& Pawn, bool bBrief)
{
    if (Pawn.MouseOnly())
        return bBrief ? TEXT("按住左键  前进      右键  交互      Esc  暂停") : TEXT("按住左键 前进 · 滚轮 冲刺 · 右键 交互 / 长按举灯 · 中键 工具栏");
    const FString Move=Pawn.BindingName(0)+Pawn.BindingName(2)+Pawn.BindingName(1)+Pawn.BindingName(3);
    if (bBrief) return FString::Printf(TEXT("%s  移动      %s  交互      Esc  暂停"),*Move,*Pawn.BindingName(5));
    return FString::Printf(TEXT("%s 移动 · %s 疾跑 · %s 交互 · %s 提灯 · %s 热食 · %s 任务"),
        *Move,*Pawn.BindingName(4),*Pawn.BindingName(5),*Pawn.BindingName(6),*Pawn.BindingName(7),*Pawn.BindingName(8));
}

void DrawControlStrip(FAshUIDraw& Draw, const AAshPlayPawn& Pawn)
{
    const auto& Day=Pawn.DayState();
    if (Day.Phase!=Ashen::EDayPhase::Tutorial || Day.HasLantern || Day.Played>=18.) return;
    const float S=Draw.Scale(), T=FMath::Clamp(float(18.-Day.Played)/3.f,0.f,1.f);
    const FString Hint=ControlLegend(Pawn,true);
    const float Y=Draw.Height()-41*S, W=Draw.Measure(Hint,.78f).X;
    Draw.Shade((Draw.Width()-W)*.5f,Y,W,Draw.LineHeight(.78f),.78f*T);
    Draw.Text(Hint,Draw.Width()*.5f,Y,AshUIStyle::Dim.CopyWithNewOpacity(T),.78f,EAshTextAlign::Center);
}

void DrawSubtitle(FAshUIDraw& Draw, const FString& Subtitle)
{
    if (Subtitle.IsEmpty())
    {
        return;
    }

    const float S = Draw.Scale();
    const float MaxWidth = FMath::Min(Draw.Width() * 0.62f, 940.f * S);
    const TArray<FString> Lines = Draw.Wrap(Subtitle, MaxWidth - 34.f * S, 0.92f);
    float TextWidth = 0.f;
    for (const FString& Line : Lines)
    {
        TextWidth = FMath::Max(TextWidth, Draw.Measure(Line, 0.92f).X);
    }
    const float Width = FMath::Min(MaxWidth, TextWidth + 34.f * S);
    const float Height = Lines.Num() * Draw.LineHeight(0.92f) * 1.16f + 15.f * S;
    const float X = (Draw.Width() - Width) * 0.5f;
    const float Y = Draw.Height() - 202.f * S;
    const bool bGrey = Subtitle.StartsWith(TEXT("【灰影】"));
    const bool bWraith = Subtitle.StartsWith(TEXT("【黑影】"));
    Draw.Rect(FLinearColor(0.012f, 0.016f, 0.022f, 0.82f), X, Y, Width, Height);
    Draw.Rect(
        bGrey ? AshUIStyle::Text : (bWraith ? AshUIStyle::Dim : AshUIStyle::Cold),
        X,
        Y,
        3.f * S,
        Height);
    float LineY = Y + 7.f * S;
    for (const FString& Line : Lines)
    {
        Draw.Text(Line, Draw.Width() * 0.5f, LineY, AshUIStyle::Text, 0.92f, EAshTextAlign::Center, true);
        LineY += Draw.LineHeight(0.92f) * 1.16f;
    }
}
}

namespace
{
void DrawPanelKicker(FAshUIDraw& Draw, const FString& Kicker, const float X, const float Y)
{
    FString Short=Kicker;
    Short.RemoveFromStart(TEXT("ASHEN WATCH · "));
    Draw.Text(Short, X, Y, AshUIStyle::Warm, .74f);
}

float DrawPanelTitle(FAshUIDraw& Draw, const FString& Title, const float X, const float Y)
{
    const float S = Draw.Scale();
    Draw.Display(Title,X,Y-4*S,1.75f,AshUIStyle::Text,.4f*S);
    return FMath::Max(float(Draw.DisplaySize(Title,1.75f).Y),Draw.LineHeight(1.72f));
}

void DrawBoardOverlay(FAshUIDraw &D, const Ashen::FDayState &Day, const AAshPlayPawn &Pawn)
{
    using Ashen::EDayPhase;
    const float S = D.Scale(), W = FMath::Min(D.Width() - 44 * S, 1236 * S), H = 816 * S;
    const float X = (D.Width() - W) / 2, Y = (D.Height() - H) / 2, L = X + 38 * S, R = X + W - 38 * S;
    const float Gutter = X + 328 * S, Col = Gutter + 31 * S;
    const FLinearColor Brass(FColor(194, 162, 112)), Vellum(FColor(232, 220, 194)), Quiet(FColor(190, 184, 168));
    D.Rect(FLinearColor(0.006f, 0.008f, 0.012f, .76f), 0, 0, D.Width(), D.Height());
    D.Panel(X, Y, W, H, true, false);
    D.Rule(L, Y + 28 * S, R - L, Brass);
    D.Rule(L, Y + 33 * S, R - L, AshUIStyle::LineFaint);
    D.Text(TEXT("门房档案   /   守夜人值簿"), L, Y + 44 * S, Quiet, .78f);
    D.Text(TEXT("ORDO VIGILIAE     ·     NO. 07"), R, Y + 44 * S, Brass, .76f, EAshTextAlign::Right);
    const bool Relief = Day.Relief.Chapter == Ashen::EReliefChapter::Relief;
    const bool First = Day.Relief.Chapter == Ashen::EReliefChapter::FirstBell;
    D.Display(Relief ? TEXT("失联哨线") : TEXT("晨钟值令"), L, Y + 80 * S, 2.08f, Vellum, .7f * S);
    D.Text(Relief ? TEXT("昨晨钟响，北岗无人来换。今夜重通信号，点清归来的人。") : First ? TEXT("第一守取回钟舌；晨钟一响，再接第二守的值令。") : TEXT("失去钟舌的晨钟不会响。你的差事，是让它在天亮时再响一次。"), L, Y + 149 * S, AshUIStyle::Text,
           1.f);
    D.Rule(L, Y + 195 * S, R - L, AshUIStyle::Line);
    D.Line(Gutter, Y + 211 * S, Gutter, Y + 735 * S, AshUIStyle::LineFaint);
    D.Text(TEXT("图版 VII     /     钟匠手稿"), L, Y + 215 * S, Brass, .78f);
    D.BellSection(L - 4 * S, Y + 255 * S, 278 * S, 290 * S, Vellum);
    D.Rule(L, Y + 555 * S, 255 * S, AshUIStyle::Line);
    D.Text(TEXT("i   冠耳     ii   音环     iii   钟舌"), L, Y + 567 * S, Quiet, .76f);
    D.Display(Relief ? TEXT("传灯  /  接册  /  放行") : TEXT("祭台匣 → 门房 → 晨钟"), L, Y + 623 * S, 1.f, Vellum);
    D.Text(TEXT("值守路线  /  ITINERARIUM"), L, Y + 660 * S, Brass, .70f);
    const bool PastPrep =
        Day.Phase == EDayPhase::Night || Day.Phase == EDayPhase::Dawn || Day.Phase == EDayPhase::Ended;
    const bool Retrieved = Day.ChestTaken || Day.HasClapper || Day.Installed || Day.Rung;
    const int32 Repairs = int32(Day.Repairs.Lamp) + int32(Day.Repairs.Gate) + int32(Day.Repairs.Bolt);
    const FString CloseKey = Pawn.MouseOnly()
                                 ? FString(TEXT("左键"))
                                 : (Pawn.BindingName(5).IsEmpty() ? FString(TEXT("E")) : Pawn.BindingName(5));
    const TCHAR *Titles[] = {TEXT("备夜"), TEXT("取回钟舌"), TEXT("敲响晨钟")};
    const TCHAR *Periods[] = {TEXT("白日 · 黄昏"), TEXT("入夜 · 祭台"), TEXT("晨曦 · 门外")};
    FString Copy[] = {TEXT("西货架、礼拜堂外货箱各有木 2、铁 2、油 1。入夜后不能抢修。"),
                            TEXT("入夜开祭台匣，把钟舌带回门房。长按右键举灯驱鬼，耗油三倍。"),
                            TEXT("错过夜取，晨曦仍可补取。给门外晨钟装上钟舌，再交互一次敲响。")};
    FString Status[] = {
        FString::Printf(TEXT("%s  ·  抢修 %d/2"), PastPrep ? TEXT("已过时段") : TEXT("当值"), Repairs),
        Retrieved ? FString(TEXT("已取回")) : FString(PastPrep ? TEXT("当值") : TEXT("待入夜")),
        Day.Rung        ? FString(TEXT("已敲响"))
        : Day.Installed ? FString(TEXT("已装舌"))
                        : FString(Day.Phase == EDayPhase::Dawn && Retrieved ? TEXT("当值") : TEXT("待命"))};
    if (Relief)
    {
        Titles[0]=TEXT("北垛传灯"); Titles[1]=TEXT("封门接册"); Titles[2]=TEXT("鸣钟放行");
        Periods[0]=TEXT("二层 · 城墙"); Periods[1]=TEXT("地下 · 门房"); Periods[2]=TEXT("门外 · 钟架");
        Copy[0]=TEXT("西步道火盆借火，去北垛长按交互键发信。先向正北，再转向正东。先接通可领备用油。");
        Copy[1]=TEXT("地下封门前熄灯，长按交互键，听足三叩接册。步行送回门房值簿；先送达领热食。");
        Copy[2]=TEXT("回灯和名册缺一不可。齐备即可敲钟，不必等晨曦；若天亮，仍可补办。");
        Status[0]=Day.Relief.Signal==3 ? TEXT("已接通") : (Day.Relief.Signal>0 ? TEXT("已取火") : TEXT("未取火"));
        Status[1]=Day.Relief.Ledger==3 ? TEXT("已登记") : (Day.Relief.Ledger==2 ? TEXT("护送中") : TEXT("待接应"));
        Status[2]=Day.Relief.Signal==3 && Day.Relief.Ledger==3 ? TEXT("可放行") : TEXT("待回报");
    }
    const float RightW = R - Col;
    float Row = Y + 211 * S;
    for (int I = 0; I < 3; ++I)
    {
        const bool Current = Relief ? (I==0 ? Day.Relief.Signal!=3 : I==1 ? Day.Relief.Ledger!=3 : Day.Relief.Signal==3 && Day.Relief.Ledger==3) : I == 0   ? !PastPrep
                             : I == 1 ? (PastPrep && !Retrieved)
                                      : (Day.Phase == EDayPhase::Dawn && Retrieved && !Day.Rung);
        D.Text(FString::Printf(TEXT("0%d"), I + 1), Col, Row + 3 * S, Brass, .78f);
        D.Display(Titles[I], Col + 44 * S, Row - 3 * S, 1.25f, Current ? Vellum : AshUIStyle::Text);
        D.Text(FString::Printf(TEXT("%s    /    %s"), Periods[I], *Status[I]), R, Row + 5 * S,
               Current ? Brass : Quiet, .76f, EAshTextAlign::Right);
        D.Paragraph(Copy[I], Col + 44 * S, Row + 39 * S, RightW - 44 * S, AshUIStyle::Text, .92f, false, .09f);
        if (Current)
            D.Rect(Brass, Col - 12 * S, Row + 4 * S, 2 * S, 26 * S);
        Row += 98 * S;
        D.Rule(Col, Row - 6 * S, RightW, AshUIStyle::LineFaint);
    }
    D.Text(TEXT("炉边备忘     /     MARGINALIA"), Col, Row + 6 * S, Brass, .78f);
    FString Notes[] = {
        FString::Printf(TEXT("门房可做热食、补油（每份平提 %s）。床铺可休息到黄昏，壁炉可等到入夜。"),
                        *FormatClock(Ashen::WickSeconds(Ashen::LanternOilPerUnit, Day.Difficulty))),
        TEXT("在外久留会冻伤，门房炉火可回暖。祭台、侧廊火盆各耗 1 油；火盆和修好的壁灯点亮时可避鬼。"),
        TEXT("可自然等到天亮。带回钟舌、炉火足以撑到天亮、安全时面向壁炉长按交互键即可快进。柴堆可添木。")};
    if (Relief)
    {
        Notes[0]=TEXT("两条哨线可以交换次序。次日黄昏已经留档，失手不用重走第一夜。");
        Notes[1]=TEXT("熄灯后长按交互键听三叩。松手或遭袭会中断；先避开鬼影，再从第一叩听起。");
        Notes[2]=TEXT("束带被扯松时不必丢册：先躲开，再长按交互键扎紧。北垛站灯可临时续芯。");
    }
    Row += 38 * S;
    for (const FString &Note : Notes)
    {
        D.Diamond(Col + 3 * S, Row + 10 * S, 2 * S, Brass);
        Row += D.Paragraph(Note, Col + 17 * S, Row, RightW - 17 * S, Quiet, .84f, false, .05f) + 7 * S;
    }
    D.Rule(L, Y + 752 * S, R - L, AshUIStyle::Line);
    const float FootY = Y + 770 * S;
    D.KeyBadge(CloseKey, L, FootY, 32 * S);
    D.Text(Day.Phase == EDayPhase::Tutorial ? TEXT("收起值令，开始白天") : TEXT("收起值令"),
           L + D.KeyBadgeSize(CloseKey, 32 * S).X + 12 * S, FootY, Vellum, .92f);
    D.Text(FString::Printf(TEXT("收起才记为已读   ·   %s 亦可收起"), Pawn.MouseOnly() ? TEXT("右键") : TEXT("Q")),
           R, FootY + 3 * S, Quiet, .77f, EAshTextAlign::Right);
}

FString RepairGain(const Ashen::ERepairId Id)
{
    switch (Id)
    {
    case Ashen::ERepairId::Lamp:
        return TEXT("修好后可投入 1 份油点亮 3 分钟。点亮期间两只鬼都不敢进入庭院西侧的光区；站在光里，寒冷累积减半。适合在庭院里中转、取暖。");
    case Ashen::ERepairId::Gate:
        return TEXT("解锁通往礼拜堂侧门的近路（单程约 17 秒，主路约 31 秒）。栅门可手动开合，关上能挡住通行和视线；夜里当着追兵把铁栅摔上，7 米内的幽影会被震退并丢失你的踪迹。");
    case Ashen::ERepairId::Bolt:
        return TEXT("在门房内关门后可加闩。加闩的门，灰影拍不开；两只鬼都进不来。闩上门挡住穿堂风，炉火燃烧慢四分之一，更省柴。");
    default:
        return FString();
    }
}

float DrawRepairRow(
    FAshUIDraw& Draw,
    const FString& Label,
    const FString& Value,
    const float X,
    const float Y,
    const float Width,
    const bool bWarn)
{
    const float S = Draw.Scale();
    const float RowH = 34.f * S;
    Draw.Rect(AshUIStyle::Warm.CopyWithNewOpacity(.055f), X, Y, Width, RowH);
    Draw.Text(Label, X + 12.f * S, Y + 9.f * S, AshUIStyle::Dim, 0.82f);
    Draw.Text(Value, X + 128.f * S, Y + 9.f * S, bWarn ? AshUIStyle::Danger : AshUIStyle::Text, 0.84f, EAshTextAlign::Left, false, bWarn);
    Draw.Rect(AshUIStyle::LineFaint, X, Y + RowH - FMath::Max(1.f, S), Width, FMath::Max(1.f, S));
    return RowH;
}

void DrawRepairOverlay(FAshUIDraw& Draw, const Ashen::FDayState& Day, const AAshPlayPawn& Pawn)
{
    const float S = Draw.Scale();
    const Ashen::ERepairId Id = Day.OpenRepair;
    const FString Name = Ashen::RepairName(Id);
    const int32 NeedWood = Ashen::RepairWoodCost(Id);
    const int32 NeedIron = Ashen::RepairIronCost(Id);
    const int32 LackWood = FMath::Max(0, NeedWood - Day.Inv.Wood);
    const int32 LackIron = FMath::Max(0, NeedIron - Day.Inv.Iron);
    const bool bDone = Id == Ashen::ERepairId::Lamp ? Day.Repairs.Lamp
        : Id == Ashen::ERepairId::Gate ? Day.Repairs.Gate
        : Id == Ashen::ERepairId::Bolt ? Day.Repairs.Bolt
        : false;
    const bool bLate = !Ashen::CanRepairNow(Day);
    const bool bShort = LackWood > 0 || LackIron > 0;
    const bool bCanConfirm = !bDone && !bLate && !bShort;

    const float PanelW = FMath::Min(Draw.Width() - 70.f * S, 760.f * S);
    const float TextW = PanelW - 72.f * S;
    const float GainH = Draw.MeasureParagraph(RepairGain(Id), TextW, 0.94f);
    const float PanelH = FMath::Min(Draw.Height() - 60.f * S, 410.f * S + GainH);
    const float X = (Draw.Width() - PanelW) * 0.5f;
    const float Y = (Draw.Height() - PanelH) * 0.5f;

    Draw.Rect(FLinearColor(0.012f, 0.016f, 0.022f, 0.68f), 0.f, 0.f, Draw.Width(), Draw.Height());
    Draw.Panel(X, Y, PanelW, PanelH, true, true);

    const float InnerX = X + 36.f * S;
    float CursorY = Y + 27.f * S;
    DrawPanelKicker(Draw, TEXT("门房 · 维修记录"), InnerX, CursorY);
    CursorY += 20.f * S;
    CursorY += DrawPanelTitle(Draw, FString::Printf(TEXT("修复%s"), *Name), InnerX, CursorY);
    Draw.Rule(InnerX, CursorY + 3.f * S, TextW, AshUIStyle::Line);
    CursorY += 15.f * S;
    CursorY += Draw.Paragraph(RepairGain(Id), InnerX, CursorY, TextW, AshUIStyle::Text, 0.94f);
    CursorY += 12.f * S;

    const FString Remaining = bShort
        ? FString(TEXT("—"))
        : FString::Printf(TEXT("%d 木、%d 铁"), Day.Inv.Wood - NeedWood, Day.Inv.Iron - NeedIron);
    CursorY += DrawRepairRow(
        Draw,
        TEXT("需要"),
        FString::Printf(TEXT("%d 木、%d 铁"), NeedWood, NeedIron),
        InnerX,
        CursorY,
        TextW,
        false);
    CursorY += DrawRepairRow(
        Draw,
        TEXT("你有"),
        FString::Printf(TEXT("%d 木、%d 铁"), Day.Inv.Wood, Day.Inv.Iron),
        InnerX,
        CursorY,
        TextW,
        bShort);
    CursorY += DrawRepairRow(Draw, TEXT("修完剩余"), Remaining, InnerX, CursorY, TextW, bShort);
    CursorY += 12.f * S;

    FString Status;
    FLinearColor StatusColor = AshUIStyle::Dim;
    if (bDone)
    {
        Status = TEXT("已经修好了。");
        StatusColor = AshUIStyle::Warm;
    }
    else if (bLate)
    {
        Status = TEXT("入夜后无法再修复。");
        StatusColor = AshUIStyle::Danger;
    }
    else if (bShort)
    {
        TArray<FString> Missing;
        if (LackWood > 0)
        {
            Missing.Add(FString::Printf(TEXT("木料缺 %d"), LackWood));
        }
        if (LackIron > 0)
        {
            Missing.Add(FString::Printf(TEXT("铁件缺 %d"), LackIron));
        }
        Status = FString::Printf(
            TEXT("材料不足：%s。全图共 4 木 4 铁，三处只能修两处。"),
            *JoinStrings(Missing, TEXT("、")));
        StatusColor = AshUIStyle::Danger;
    }
    else
    {
        Status = TEXT("确认后一次性扣除材料。取消不会扣料。");
        StatusColor = AshUIStyle::Dim;
    }
    const float StatusH = Draw.MeasureParagraph(Status, TextW - 24.f * S, 0.86f) + 18.f * S;
    Draw.Rect(FLinearColor(StatusColor.R, StatusColor.G, StatusColor.B, 0.10f), InnerX, CursorY, TextW, StatusH);
    Draw.Rect(StatusColor, InnerX, CursorY, 2.f * S, StatusH);
    Draw.Paragraph(Status, InnerX + 14.f * S, CursorY + 8.f * S, TextW - 24.f * S, StatusColor, 0.86f);
    CursorY += StatusH + 16.f * S;

    const float ButtonY = Y + PanelH - 54.f * S;
    const float ButtonW = (TextW - 12.f * S) * 0.5f;
    const float ButtonH = 34.f * S;
    const FLinearColor ConfirmBg = bCanConfirm
        ? AshUIStyle::AmberDeep.CopyWithNewOpacity( 0.42f)
        : AshUIStyle::LineFaint;
    Draw.Rect(ConfirmBg, InnerX, ButtonY, ButtonW, ButtonH);
    Draw.Rect(bCanConfirm ? AshUIStyle::AmberDeep : AshUIStyle::Line, InnerX, ButtonY, ButtonW, FMath::Max(1.f, S));
    Draw.Rect(bCanConfirm ? AshUIStyle::AmberDeep : AshUIStyle::Line, InnerX, ButtonY + ButtonH - FMath::Max(1.f, S), ButtonW, FMath::Max(1.f, S));
    const FString ConfirmKey = Pawn.MouseOnly()
        ? FString(TEXT("左键"))
        : (Pawn.BindingName(5).IsEmpty() ? FString(TEXT("E")) : Pawn.BindingName(5));
    const FVector2D ConfirmKeySize = Draw.KeyBadgeSize(ConfirmKey, 27.f * S);
    Draw.KeyBadge(ConfirmKey, InnerX + 12.f * S, ButtonY + (ButtonH - 25.f * S) * 0.5f, 27.f * S);
    Draw.Text(TEXT("确认修复"), InnerX + 23.f * S + ConfirmKeySize.X, ButtonY + 7.f * S, bCanConfirm ? AshUIStyle::Text : AshUIStyle::Dim, 0.9f, EAshTextAlign::Left, false, bCanConfirm);

    const float CancelX = InnerX + ButtonW + 12.f * S;
    Draw.Rect(AshUIStyle::LineFaint, CancelX, ButtonY, ButtonW, ButtonH);
    Draw.Rect(AshUIStyle::Line, CancelX, ButtonY, ButtonW, FMath::Max(1.f, S));
    Draw.Rect(AshUIStyle::Line, CancelX, ButtonY + ButtonH - FMath::Max(1.f, S), ButtonW, FMath::Max(1.f, S));
    const FString CancelKey = Pawn.MouseOnly() ? FString(TEXT("右键")) : FString(TEXT("Q"));
    const FVector2D CancelKeySize = Draw.KeyBadgeSize(CancelKey, 27.f * S);
    Draw.KeyBadge(CancelKey, CancelX + 12.f * S, ButtonY + (ButtonH - 25.f * S) * 0.5f, 27.f * S);
    Draw.Text(bCanConfirm ? TEXT("取消") : TEXT("返回"), CancelX + 23.f * S + CancelKeySize.X, ButtonY + 7.f * S, AshUIStyle::Text, 0.9f);
}
}

namespace
{
enum class EAshMenuPage : uint8
{
    Generic,
    Pause,
    Settings,
    Bindings,
    Tasks,
    ConfirmNew,
    Toolbar,
    Failed,
    Ended,
    Title,
    WatchOath,
    Calibrate
};

struct FAshMenuOption
{
    FString Label;
    FString Value;
    FString Description;
    bool bDisabled = false;
};

struct FAshMenuView
{
    EAshMenuPage Page = EAshMenuPage::Generic;
    FString Kicker;
    FString Title;
    FString Subtitle;
    FString Intro;
    FString Notice;
    FString StorageMessage;
    FString WindNote;
    TArray<FAshMenuOption> Options;
    TArray<TPair<FString, FString>> Stats;
};

bool ContainsAny(const FString& Text, std::initializer_list<const TCHAR*> Needles)
{
    for (const TCHAR* Needle : Needles)
    {
        if (Text.Contains(Needle))
        {
            return true;
        }
    }
    return false;
}

bool PageIs(const FString& Page, const TCHAR* Name)
{
    return Page.Equals(Name, ESearchCase::IgnoreCase);
}

EAshMenuPage ParseMenuPage(const FString& Page)
{
    if (PageIs(Page, TEXT("Pause"))) return EAshMenuPage::Pause;
    if (PageIs(Page, TEXT("Settings"))) return EAshMenuPage::Settings;
    if (PageIs(Page, TEXT("Bindings"))) return EAshMenuPage::Bindings;
    if (PageIs(Page, TEXT("Tasks"))) return EAshMenuPage::Tasks;
    if (PageIs(Page, TEXT("ConfirmNew"))) return EAshMenuPage::ConfirmNew;
    if (PageIs(Page, TEXT("Toolbar"))) return EAshMenuPage::Toolbar;
    if (PageIs(Page, TEXT("Failed"))) return EAshMenuPage::Failed;
    if (PageIs(Page, TEXT("Ended"))) return EAshMenuPage::Ended;
    if (PageIs(Page, TEXT("Title"))) return EAshMenuPage::Title;
    if (PageIs(Page, TEXT("WatchOath"))) return EAshMenuPage::WatchOath;
    if (PageIs(Page, TEXT("Calibrate"))) return EAshMenuPage::Calibrate;
    return EAshMenuPage::Generic;
}

TArray<FString> ReadMenuItems(const AAshPlayPawn& Pawn)
{
    TArray<FString> Items;
    const int32 Count = FMath::Clamp(Pawn.MenuItemCount(), 0, 32);
    Items.Reserve(Count);
    for (int32 Index = 0; Index < Count; ++Index)
    {
        Items.Add(Pawn.MenuItem(Index));
    }
    return Items;
}

FString DefaultDescription(const EAshMenuPage Page, const FString& Label, const AAshPlayPawn& Pawn)
{
    if (Page == EAshMenuPage::Pause)
    {
        if (Label.Contains(TEXT("从黄昏存档继续")))
        {
            return Pawn.HasCheckpoint()
                ? FString(TEXT("读取黄昏起点快照"))
                : FString(TEXT("尚无黄昏存档"));
        }
        if (Label.Contains(TEXT("继续游戏")))
        {
            return TEXT("游戏时钟已停，回到当前时刻");
        }
        if (Label.Contains(TEXT("任务")))
        {
            return TEXT("查看当前目标、物资与修复进度");
        }
        if (Label.Contains(TEXT("设置")))
        {
            return TEXT("操作方式、镜头、显示与键位");
        }
        if (Label.Contains(TEXT("标题")) || Label.Contains(TEXT("主菜单")))
        {
            return Pawn.HasCheckpoint()
                ? TEXT("从标题界面回到黄昏起点")
                : TEXT("尚未到黄昏，本次进度不会保留");
        }
        if (Label.Contains(TEXT("重开")) || Label.Contains(TEXT("重新开始")))
        {
            return TEXT("回到清晨，白天的修复与拾取可以重选");
        }
    }
    else if (Page == EAshMenuPage::Settings)
    {
        if (Label.Contains(TEXT("操作")))
        {
            return TEXT("键盘 + 鼠标，或切换为纯鼠标操作");
        }
        if (Label.StartsWith(TEXT("场景采样")))
        {
            return TEXT("只改变 3D 画面的内部渲染分辨率，界面保持原生。卡顿时可试 83% 或 75%。");
        }
        if (Label.Contains(TEXT("画质")))
        {
            return TEXT("电影画质 / 高画质 / 流畅画质");
        }
        if (Label.Contains(TEXT("灵敏度")))
        {
            return TEXT("调整镜头转向速度");
        }
        if (Label.Contains(TEXT("亮度")))
        {
            return TEXT("调整画面亮度，建议保留暗部细节");
        }
        if (Label.Contains(TEXT("音量")))
        {
            return TEXT("总音量：脚步、交互、幽影与环境声");
        }
        if (Label.Contains(TEXT("环境声")))
        {
            return TEXT("只调风声、炉火、礼拜堂与地窖的环境底噪；幽影的声音不受影响");
        }
        if (Label.Contains(TEXT("界面缩放")))
        {
            return TEXT("放大界面文字与面板（80%–150%），远距离或高分屏时更易读");
        }
        if (Label.Contains(TEXT("镜头冲击")))
        {
            return TEXT("受击时的镜头震动、色散与动态模糊。关闭后仍保留受伤的颜色提示");
        }
        if (Label.Contains(TEXT("危险提示")))
        {
            return TEXT("夜间显示幽影方位箭头、可见度与脚步噪声提示，以及受威胁时的红色边缘");
        }
        if (Label.Contains(TEXT("恢复默认")))
        {
            return TEXT("将全部动作恢复为默认键位");
        }
        if (Label.Contains(TEXT("完成")) || Label.Contains(TEXT("返回")))
        {
            return TEXT("保存并返回上一级菜单");
        }
    }
    else if (Page == EAshMenuPage::Bindings)
    {
        if (Label.Contains(TEXT("恢复默认")))
        {
            return TEXT("把九个动作恢复为默认按键");
        }
        if (Label.Contains(TEXT("返回")))
        {
            return TEXT("返回设置");
        }
    }
    else if (Page == EAshMenuPage::ConfirmNew)
    {
        if (Label.Contains(TEXT("取消")))
        {
            return TEXT("保留当前进度并返回");
        }
        if (Label.Contains(TEXT("确认")))
        {
            return TEXT("清除当前进度，从清晨重新开始");
        }
    }
    else if (Page == EAshMenuPage::Toolbar)
    {
        if (Label.Contains(TEXT("继续")))
        {
            return TEXT("关闭工具栏并回到游戏");
        }
        if (Label.Contains(TEXT("提灯")))
        {
            return Pawn.DayState().HasLantern ? TEXT("点亮或熄灭提灯") : TEXT("尚未拾取提灯");
        }
        if (Label.Contains(TEXT("热食")))
        {
            return FString::Printf(TEXT("当前持有 %d 份热食"), Pawn.DayState().Inv.Meal);
        }
        if (Label.Contains(TEXT("任务")))
        {
            return TEXT("查看任务与资源");
        }
        if (Label.Contains(TEXT("设置")))
        {
            return TEXT("打开设置");
        }
    }
    else if (Page == EAshMenuPage::Failed)
    {
        if (Label.Contains(TEXT("余烬")))
        {
            return FString::Printf(TEXT("回到最近一次在门房添柴或带回钟舌的时刻（%s 前），炉火、物资和幽影位置一并复原"),
                *FormatClock(Pawn.EmberAge()));
        }
        if (Label.Contains(TEXT("重试当晚")))
        {
            return Pawn.HasCheckpoint()
                ? FString::Printf(TEXT("回到黄昏起点：黄昏后的修复和拾取会撤销。已重试 %d 次"), Pawn.RetryCount())
                : FString(TEXT("尚无黄昏存档"));
        }
        if (Label.Contains(TEXT("重开当天")))
        {
            return TEXT("回到清晨，白天的修复也可重选；重试计数归零");
        }
        if (Label.Contains(TEXT("标题")))
        {
            return TEXT("结束本次守夜，回到标题");
        }
    }
    else if (Page == EAshMenuPage::Ended)
    {
        if (Label.Contains(TEXT("再守一夜")) || Label.Contains(TEXT("重开")))
        {
            return TEXT("回到清晨，重新安排白天的修复与搜集");
        }
        if (Label.Contains(TEXT("标题")))
        {
            return TEXT("离开结算页，回到标题");
        }
    }
    else if (Page == EAshMenuPage::Title)
    {
        if (Label == TEXT("开始新的守夜") || Label == TEXT("开始游戏"))
        {
            return Pawn.HasCheckpoint()
                ? FString(TEXT("清除现有黄昏存档，重试计数归零"))
                : FString(TEXT("从清晨开始第一夜"));
        }
        if (Label.Contains(TEXT("继续")))
        {
            return Pawn.HasCheckpoint()
                ? TEXT("从黄昏起点恢复")
                : TEXT("尚无黄昏存档");
        }
        if (Label.Contains(TEXT("设置")))
        {
            return TEXT("操作方式、键位、灵敏度、亮度");
        }
        if (Label.Contains(TEXT("任务")))
        {
            return TEXT("查看当前目标、物资与修复进度");
        }
    }
    else if (Page == EAshMenuPage::Calibrate)
    {
        if (Label.Contains(TEXT("开始")))
        {
            return TEXT("按所选难度开始本次守夜");
        }
        if (Label.Contains(TEXT("难度"))) return TEXT("按左右切换，或展开夜巡簿查看三档差别");
        if (Label.Contains(TEXT("亮度")))
        {
            return TEXT("调整暗阶参考，直到左边几乎看不见、中间隐约可辨");
        }
        if (Label.Contains(TEXT("返回")))
        {
            return TEXT("返回标题，不开始新游戏");
        }
    }
    return FString();
}

bool SplitTrailingValue(const FString& Text, FString& OutLabel, FString& OutValue)
{
    const FString Trimmed = Text.TrimStartAndEnd();
    if (Trimmed.IsEmpty())
    {
        return false;
    }

    int32 End = Trimmed.Len() - 1;
    while (End >= 0 && FChar::IsWhitespace(Trimmed[End]))
    {
        --End;
    }
    if (End < 0)
    {
        return false;
    }

    int32 Start = End;
    while (Start > 0 && !FChar::IsWhitespace(Trimmed[Start - 1]))
    {
        --Start;
    }

    const FString Value = Trimmed.Mid(Start, End - Start + 1);
    if (!FCString::IsNumeric(*Value))
    {
        return false;
    }

    const FString Label = Trimmed.Left(Start).TrimStartAndEnd();
    if (Label.IsEmpty())
    {
        return false;
    }

    OutLabel = Label;
    OutValue = Value;
    return true;
}

FAshMenuOption MakeMenuOption(
    const EAshMenuPage Page,
    const AAshPlayPawn& Pawn,
    const FString& RawItem)
{
    FAshMenuOption Option;
    FString Label = RawItem;
    FString Description;
    int32 SplitIndex = INDEX_NONE;
    if (RawItem.FindChar(TEXT('\n'), SplitIndex))
    {
        Label = RawItem.Left(SplitIndex);
        Description = RawItem.Mid(SplitIndex + 1);
    }

    Option.Label = Label.TrimStartAndEnd();
    if ((Page == EAshMenuPage::Settings || Page == EAshMenuPage::Calibrate) && Description.IsEmpty())
    {
        FString SettingLabel;
        FString SettingValue;
        const bool bSplit = Option.Label.Split(TEXT("    "), &SettingLabel, &SettingValue, ESearchCase::CaseSensitive)
            || SplitTrailingValue(Option.Label, SettingLabel, SettingValue);
        if (bSplit)
        {
            Option.Label = SettingLabel.TrimStartAndEnd();
            Option.Value = SettingValue.TrimStartAndEnd();
        }
    }
    Option.Description = Description.TrimStartAndEnd();
    if (Option.Description.IsEmpty())
    {
        Option.Description = DefaultDescription(Page, Option.Label, Pawn);
    }
    if (Page == EAshMenuPage::Failed
        && Option.Label.Contains(TEXT("重试"))
        && !Pawn.HasCheckpoint())
    {
        Option.bDisabled = true;
    }
    if (Page == EAshMenuPage::Pause
        && Option.Label.Contains(TEXT("从黄昏存档继续"))
        && !Pawn.HasCheckpoint())
    {
        Option.bDisabled = true;
    }
    if (Option.Label.Contains(TEXT("不可用")) || Option.Label.Contains(TEXT("尚无存档")))
    {
        Option.bDisabled = true;
    }
    return Option;
}

TArray<FAshMenuOption> BuildMenuOptions(const AAshPlayPawn& Pawn, const EAshMenuPage Page)
{
    TArray<FAshMenuOption> Options;
    const TArray<FString> RawItems = ReadMenuItems(Pawn);

    if (Page == EAshMenuPage::Title || Page == EAshMenuPage::Calibrate)
    {
        // Keep labels and row order aligned with the pawn's keyboard/mouse actions.
        for (const FString& Item : RawItems) Options.Add(MakeMenuOption(Page, Pawn, Item));
        return Options;
    }

    if (Page == EAshMenuPage::Bindings)
    {
        static const TCHAR* const ActionLabels[] = {
            TEXT("前进"), TEXT("后退"), TEXT("左移"), TEXT("右移"), TEXT("冲刺"),
            TEXT("交互"), TEXT("提灯开关"), TEXT("用热食"), TEXT("任务与资源")
        };

        for (int32 Index = 0; Index < 9; ++Index)
        {
            FAshMenuOption Option;
            Option.Label = ActionLabels[Index];
            Option.Value = Pawn.BindingName(Index);
            if (Index < RawItems.Num() && RawItems[Index].Contains(TEXT("请按键")))
            {
                Option.Value = TEXT("请按键…");
            }
            Options.Add(MoveTemp(Option));
        }
        for (int32 Index = 9; Index < RawItems.Num(); ++Index)
        {
            Options.Add(MakeMenuOption(Page, Pawn, RawItems[Index]));
        }
        return Options;
    }

    TArray<FString> Items = RawItems;
    if (Items.Num() == 0)
    {
        switch (Page)
        {
        case EAshMenuPage::Pause:
            Items = {TEXT("继续游戏"), TEXT("任务与资源"), TEXT("设置"), TEXT("回到标题")};
            break;
        case EAshMenuPage::Settings:
            Items = {TEXT("操作方式"), TEXT("鼠标灵敏度"), TEXT("亮度"), TEXT("音量"), TEXT("画质"), TEXT("场景采样"), TEXT("环境声"), TEXT("界面缩放"), TEXT("镜头冲击"), TEXT("危险提示"), TEXT("键位"), TEXT("完成")};
            break;
        case EAshMenuPage::Bindings:
            Items = {TEXT("前进"), TEXT("后退"), TEXT("左移"), TEXT("右移"), TEXT("冲刺"), TEXT("交互"), TEXT("提灯开关"), TEXT("用热食"), TEXT("任务与资源")};
            break;
        case EAshMenuPage::Tasks:
            Items = {TEXT("返回")};
            break;
        case EAshMenuPage::ConfirmNew:
            Items = {TEXT("清除并开始"), TEXT("返回")};
            break;
        case EAshMenuPage::Toolbar:
            Items = {TEXT("继续游戏"), TEXT("提灯"), TEXT("热食"), TEXT("任务"), TEXT("设置")};
            break;
        case EAshMenuPage::Failed:
            Items = Pawn.HasEmber() ? TArray<FString>{TEXT("从炉边余烬再起"), TEXT("重试当晚"), TEXT("重开当天"), TEXT("回到标题")}
                                    : TArray<FString>{TEXT("重试当晚"), TEXT("重开当天"), TEXT("回到标题")};
            break;
        case EAshMenuPage::Ended:
            Items = {TEXT("再守一夜"), TEXT("回到标题")};
            break;
        default:
            Items = {TEXT("继续游戏")};
            break;
        }
    }

    for (const FString& Item : Items)
    {
        Options.Add(MakeMenuOption(Page, Pawn, Item));
    }
    return Options;
}

FAshMenuView BuildMenuView(AAshPlayPawn& Pawn)
{
    FAshMenuView View;
    View.Page = ParseMenuPage(Pawn.MenuPage());
    View.Options = BuildMenuOptions(Pawn, View.Page);
    const FString Subtitle = Pawn.SubtitleText();
    const FString WindNote = Pawn.WindNote();
    const Ashen::FDayState& Day = Pawn.DayState();
    const bool bMouseOnly = Pawn.MouseOnly();

    switch (View.Page)
    {
    case EAshMenuPage::Title:
    {
        View.Kicker = TEXT("ASHEN WATCH · 两守");
        View.Title = TEXT("灰烬守夜");
        View.Intro = TEXT("第一守，取回晨钟的钟舌。\n第二守，接回没有应钟的巡队。");
        View.Notice = bMouseOnly
            ? FString(TEXT("纯鼠标"))
            : FString(TEXT("键盘 + 鼠标"));
        View.StorageMessage = Pawn.StorageMessage();
        break;
    }
    case EAshMenuPage::Calibrate:
        View.Kicker = TEXT("ASHEN WATCH  /  出勤前");
        View.Title = TEXT("守夜准备");
        View.Intro = TEXT("调整亮度，让中间的暗格隐约可辨；再选择今晚的难度。");
        View.Notice.Reset();
        break;
    case EAshMenuPage::WatchOath:
        View.Kicker=TEXT("ASHEN WATCH  /  夜巡簿"); View.Title=TEXT("守夜难度");
        View.Intro=TEXT("晨钟相同，长夜各异。选定的难度会随黄昏存档保留。");
        break;
    case EAshMenuPage::Pause:
        View.Kicker = TEXT("ASHEN WATCH · 首夜");
        View.Title = TEXT("已暂停");
        View.Intro = TEXT("守夜已暂停。");
        View.Notice = Pawn.HasCheckpoint()
            ? FString::Printf(TEXT("黄昏存档可用 · 已重试 %d 次"), Pawn.RetryCount())
            : FString(TEXT("尚未到黄昏：本次进度不会保留，抵达黄昏后才会建立快照。"));
        View.StorageMessage = Pawn.StorageMessage();
        break;
    case EAshMenuPage::Settings:
        View.Kicker = TEXT("ASHEN WATCH · 选项");
        View.Title = TEXT("设置");
        View.Intro = TEXT("操作与显示设置独立保存，重开当天不会清除。");
        View.Notice = bMouseOnly
            ? TEXT("纯鼠标模式：直接点击选项；数值项点击调整，右键返回。")
            : TEXT("设置数值可用 ← → 调整。");
        break;
    case EAshMenuPage::Bindings:
        View.Kicker = TEXT("ASHEN WATCH · 操作");
        View.Title = TEXT("键位");
        View.Intro = TEXT("选择动作后按下新按键；Esc 取消当前绑定。");
        View.Notice = bMouseOnly
            ? TEXT("纯鼠标：直接点击动作开始绑定，右键返回。")
            : TEXT("同一按键只绑定一个动作；冲突时会自动互换。");
        break;
    case EAshMenuPage::Tasks:
        View.Kicker = TEXT("ASHEN WATCH · 行囊");
        View.Title = TEXT("任务与资源");
        View.Intro = GoalText(Day);
        break;
    case EAshMenuPage::ConfirmNew:
        View.Kicker = TEXT("ASHEN WATCH · 新的一夜");
        View.Title = TEXT("开始新游戏？");
        View.Intro = TEXT("现有的黄昏存档会被清除，重试计数归零。操作和显示设置会保留。");
        View.Notice = TEXT("新游戏会从清晨开始；当前场景中的进度将被覆盖。");
        break;
    case EAshMenuPage::Failed:
    {
        View.Kicker = Day.Relief.Chapter == Ashen::EReliefChapter::Relief ? TEXT("ASHEN WATCH · 第二守") : TEXT("ASHEN WATCH · 第一夜");
        View.Title = TEXT("守夜失败");
        FString Reason = Day.FailReason.IsEmpty() ? FString(TEXT("你没能撑到天亮。")) : Day.FailReason;
        const FString Prompt = Pawn.Prompt();
        if (Day.FailReason.IsEmpty()
            && !Prompt.IsEmpty()
            && ContainsAny(Prompt, {TEXT("失败"), TEXT("冻"), TEXT("倒下"), TEXT("伤"), TEXT("鬼")}))
        {
            Reason = Prompt;
        }
        else if (Day.FailReason.IsEmpty() && !Subtitle.IsEmpty())
        {
            Reason = Subtitle;
        }
        View.Intro = Reason;
        View.Notice = Pawn.HasCheckpoint()
            ? FString::Printf(TEXT("可重试黄昏快照 · 已重试 %d 次"), Pawn.RetryCount())
            : FString(TEXT("尚无黄昏存档：重试当晚不可用。"));
        if (Pawn.HasEmber())
        {
            View.Notice = TEXT("门房炉边留有余烬，可从那一刻再起。 · ") + View.Notice;
        }
        View.Stats.Add(TPair<FString, FString>(TEXT("用时"), FormatClock(Day.Played)));
        View.Stats.Add(TPair<FString, FString>(Day.Relief.Chapter == Ashen::EReliefChapter::Relief ? TEXT("累计重试") : TEXT("首夜重试"), FString::Printf(TEXT("%d 次"), Pawn.RetryCount())));
        View.StorageMessage = Pawn.StorageMessage();
        if (!WindNote.IsEmpty())
        {
            View.WindNote = WindNote;
        }
        break;
    }
    case EAshMenuPage::Ended:
    {
        View.Kicker = TEXT("ASHEN WATCH · 首夜完成");
        View.Title = TEXT("晨钟响了");
        View.Intro = TEXT("钟声越过庭院和礼拜堂的残顶。灰烬守夜的第一夜，结束了。");
        TArray<FString> Repairs;
        if (Day.Repairs.Lamp)
        {
            Repairs.Add(TEXT("庭院壁灯"));
        }
        if (Day.Repairs.Gate)
        {
            Repairs.Add(TEXT("楼梯栅门"));
        }
        if (Day.Repairs.Bolt)
        {
            Repairs.Add(TEXT("门房门闩"));
        }
        View.Stats.Add(TPair<FString, FString>(TEXT("用时"), FormatClock(Day.Played)));
        View.Stats.Add(TPair<FString, FString>(
            TEXT("修复"),
            Repairs.Num() > 0 ? JoinStrings(Repairs, TEXT("、")) : FString(TEXT("没有修复任何设施"))));
        View.Stats.Add(TPair<FString, FString>(Day.Relief.Chapter == Ashen::EReliefChapter::Relief ? TEXT("累计重试") : TEXT("首夜重试"), FString::Printf(TEXT("%d 次"), Pawn.RetryCount())));
        FString ClapperAt = TEXT("未取回");
        if (Day.ClapperAt == Ashen::EDayClapperAt::Night)
        {
            ClapperAt = Day.ReturnedBeforeDawn
                ? FString(TEXT("夜间，并在晨曦前带回了门房"))
                : FString(TEXT("夜间，但没在晨曦前带回门房"));
        }
        else if (Day.ClapperAt == Ashen::EDayClapperAt::Dawn)
        {
            ClapperAt = FString(TEXT("晨曦"));
        }
        View.Stats.Add(TPair<FString, FString>(TEXT("钟舌取回"), ClapperAt));
        View.Notice = TEXT("第一夜结算已记录。操作与显示设置会保留。");
        if (Day.Relief.Chapter == Ashen::EReliefChapter::Relief)
        {
            View.Kicker = TEXT("ASHEN WATCH · 两守交班");
            View.Title = Day.Relief.bNightFinish ? TEXT("夜渡归人") : TEXT("晨光归人");
            View.Intro = Day.Relief.bNightFinish ? TEXT("天还没亮，北岗的灯先回了信。门外的人听见放行钟，终于敢叫你的名字。") : TEXT("晨光照过北垛，门缝里一页薄纸已成门房的值簿。一个人也没落在名册外。");
            View.Notice = Day.Relief.bBeaconFirst ? TEXT("交班批注：先接通两岗灯号，后登记巡队名册。") : TEXT("交班批注：先登名册，后以北垛灯号接应巡队。");
        }
        if (!WindNote.IsEmpty())
        {
            View.WindNote = WindNote;
        }
        break;
    }
    case EAshMenuPage::Toolbar:
        View.Kicker = TEXT("ASHEN WATCH · 快捷栏");
        View.Title = TEXT("工具栏");
        View.Intro = bMouseOnly ? TEXT("左键选择，右键返回。") : TEXT("选择要执行的动作。");
        View.Notice = FString();
        break;
    default:
        View.Kicker = TEXT("ASHEN WATCH");
        View.Title = TEXT("守夜菜单");
        View.Intro = TEXT("游戏时钟已停。");
        View.Notice = Pawn.HasCheckpoint()
            ? FString::Printf(TEXT("黄昏存档可用 · 已重试 %d 次"), Pawn.RetryCount())
            : FString(TEXT("尚无黄昏存档。"));
        break;
    }

    if (!Subtitle.IsEmpty() && !Subtitle.Equals(View.Intro, ESearchCase::CaseSensitive) && !Subtitle.Equals(View.Notice, ESearchCase::CaseSensitive))
    {
        View.Subtitle = Subtitle;
    }
    if (View.WindNote.IsEmpty() && (View.Page == EAshMenuPage::Failed || View.Page == EAshMenuPage::Ended))
    {
        View.WindNote = WindNote;
    }
    return View;
}

FString MenuFooter(const AAshPlayPawn& Pawn, const EAshMenuPage Page)
{
    const bool bNoBack = Page == EAshMenuPage::Title
        || Page == EAshMenuPage::Failed
        || Page == EAshMenuPage::Ended;

    if (Pawn.MouseOnly())
    {
        if (Page == EAshMenuPage::Calibrate)
        {
            return TEXT("左键 点击选项 / 调整亮度 · 右键 返回");
        }
        if (Page == EAshMenuPage::Settings)
        {
            return TEXT("左键 点击选项 / 调整数值 · 右键 返回");
        }
        if (Page == EAshMenuPage::Bindings)
        {
            return TEXT("左键 点击动作 开始绑定 · 右键 返回 · Esc 取消绑定");
        }
        return bNoBack
            ? FString(TEXT("左键 点击选项"))
            : FString(TEXT("左键 点击选项 · 右键 返回"));
    }

    if (Page == EAshMenuPage::Calibrate)
    {
        return TEXT("↑↓ 选择 · ←→ 调整 · Enter / 左键 确认 · Esc 返回");
    }
    if (Page == EAshMenuPage::Settings)
    {
        return TEXT("↑↓ / 滚轮 选择 · ←→ 调整 · Enter / 左键 调整 · Esc / P / 右键 返回");
    }
    if (Page == EAshMenuPage::Bindings)
    {
        return TEXT("↑↓ / 滚轮 选择 · Enter / 左键 开始绑定 · Esc / P / 右键 返回");
    }
    return bNoBack
        ? FString(TEXT("↑↓ / 滚轮 选择 · Enter / 左键 确认"))
        : FString(TEXT("↑↓ / 滚轮 选择 · Enter / 左键 确认 · Esc / P / 右键 返回"));
}

float MeasureMenuOption(FAshUIDraw& Draw, const FAshMenuOption& Option, const float Width)
{
    const float S = Draw.Scale();
    const float LabelH = Draw.MeasureParagraph(Option.Label, Width - 55.f * S, 0.98f, true);
    const float DescH = Option.Description.IsEmpty()
        ? 0.f
        : Draw.MeasureParagraph(Option.Description, Width - 55.f * S, 0.75f);
    return LabelH + (DescH > 0.f ? DescH + 3.f * S : 0.f) + 17.f * S;
}

float DrawMenuOption(
    FAshUIDraw& Draw,
    const FAshMenuOption& Option,
    const int32 Index,
    const int32 SelectedIndex,
    const float X,
    const float Y,
    const float Width,
    AAshPlayHUD& HUD)
{
    const float S = Draw.Scale();
    const float Height = MeasureMenuOption(Draw, Option, Width);
    const bool bSelected = Index == SelectedIndex;
    const float Alpha = Option.bDisabled ? 0.42f : 1.f;

    Draw.Selection(X, Y, Width, Height, bSelected, Option.bDisabled);
    FLinearColor LabelColor = bSelected ? AshUIStyle::Text : AshUIStyle::Dim;
    if (Option.bDisabled)
    {
        LabelColor = AshUIStyle::Dim;
        LabelColor.A *= 0.7f;
    }
    Draw.Paragraph(Option.Label, X + 23.f*S, Y+7.f*S, Width-55.f*S, LabelColor, .98f,false,.08f);
    if (!Option.Value.IsEmpty())
    {
        const FString ValueText = Option.Value;
        Draw.Text(
            ValueText,
            X + Width - 16.f * S,
            Y + 7.f * S,
            bSelected ? AshUIStyle::Amber : AshUIStyle::Dim,
            0.92f,
            EAshTextAlign::Right,
            false,
            true);
    }
    if (!Option.Description.IsEmpty())
    {
        FLinearColor DescColor = AshUIStyle::Dim;
        DescColor.A *= Alpha;
        const float DescY = Y + 7.f * S + Draw.MeasureParagraph(Option.Label, Width - 55.f * S, 0.98f, true, 0.08f) + 3.f * S;
        Draw.Paragraph(Option.Description, X + 23.f * S, DescY, Width - 55.f * S, DescColor, 0.75f, false, 0.1f);
    }
    if (!Option.bDisabled)
    {
        FAshHUDMenuRows::Add(HUD, Index, X, Y, Width, Height);
    }
    return Height;
}

void DrawSettlementRows(
    FAshUIDraw& Draw,
    const TArray<TPair<FString, FString>>& Stats,
    const float X,
    const float Y,
    const float Width)
{
    const float S = Draw.Scale();
    float CursorY = Y;
    for (const TPair<FString, FString>& Row : Stats)
    {
        const float RowH = 29.f * S;
        Draw.Rect(AshUIStyle::Warm.CopyWithNewOpacity(.045f), X, CursorY, Width, RowH);
        Draw.Text(Row.Key, X + 12.f * S, CursorY + 6.f * S, AshUIStyle::Dim, 0.78f, EAshTextAlign::Left, false, false, 0.4f * S);
        Draw.Text(Row.Value, X + 125.f * S, CursorY + 5.f * S, AshUIStyle::Text, 0.84f);
        Draw.Rect(AshUIStyle::LineFaint, X, CursorY + RowH - FMath::Max(1.f, S), Width, FMath::Max(1.f, S));
        CursorY += RowH;
    }
}

float DrawWindNote(FAshUIDraw& Draw, const FString& WindNote, const float X, const float Y, const float Width)
{
    if (WindNote.IsEmpty())
    {
        return 0.f;
    }
    const float S = Draw.Scale();
    const float NoteH = Draw.MeasureParagraph(WindNote, Width - 70.f * S, 0.78f) + 18.f * S;
    Draw.Rect(AshUIStyle::AmberDeep.CopyWithNewOpacity( 0.075f), X, Y, Width, NoteH);
    Draw.Rect(AshUIStyle::AmberDeep, X, Y, 2.f * S, NoteH);
    Draw.Text(TEXT("风记"), X + 12.f * S, Y + 7.f * S, AshUIStyle::Amber, 0.72f, EAshTextAlign::Left, false, true, 0.4f * S);
    Draw.Paragraph(WindNote, X + 52.f * S, Y + 6.f * S, Width - 70.f * S, AshUIStyle::Dim, 0.78f, false, 0.1f);
    return NoteH;
}

float DrawStorageMessage(FAshUIDraw& Draw, const FString& Message, const float X, const float Y, const float Width)
{
    if (Message.IsEmpty())
    {
        return 0.f;
    }
    const float S = Draw.Scale();
    const float Height = Draw.MeasureParagraph(Message, Width - 76.f * S, 0.78f) + 18.f * S;
    Draw.Rect(AshUIStyle::Danger.CopyWithNewOpacity(.10f), X, Y, Width, Height);
    Draw.Rect(AshUIStyle::Danger, X, Y, 2.f * S, Height);
    Draw.Text(TEXT("存档状态"), X + 12.f * S, Y + 7.f * S, AshUIStyle::Danger, 0.72f, EAshTextAlign::Left, false, true, 0.3f * S);
    Draw.Paragraph(Message, X + 64.f * S, Y + 6.f * S, Width - 76.f * S, AshUIStyle::Dim, 0.78f, false, 0.1f);
    return Height;
}

void DrawSelectedOption(
    FAshUIDraw& Draw,
    const FAshMenuOption& Option,
    const int32 Index,
    const int32 SelectedIndex,
    const float X,
    const float Y,
    const float Width,
    const float Height,
    AAshPlayHUD& HUD)
{
    const float S = Draw.Scale();
    const bool bSelected = Index == SelectedIndex;
    const float Alpha = Option.bDisabled ? 0.42f : 1.f;
    Draw.Selection(X, Y, Width, Height, bSelected, Option.bDisabled);
    FLinearColor LabelColor = bSelected ? AshUIStyle::Text : AshUIStyle::Dim;
    LabelColor.A *= Alpha;
    Draw.Text(Option.Label, X + 16.f * S, Y + 8.f * S, LabelColor, 0.86f, EAshTextAlign::Left, false, bSelected);
    if (!Option.Value.IsEmpty())
    {
        FLinearColor ValueColor = bSelected ? AshUIStyle::Amber : AshUIStyle::Dim;
        ValueColor.A *= Alpha;
        Draw.Text(Option.Value, X + Width - 16.f * S, Y + 8.f * S, ValueColor, 0.92f, EAshTextAlign::Right, false, true);
    }
    if (!Option.bDisabled)
    {
        FAshHUDMenuRows::Add(HUD, Index, X, Y, Width, Height);
    }
}

void DrawStandardMenuOverlay(FAshUIDraw& Draw, AAshPlayPawn& Pawn, AAshPlayHUD& HUD)
{
    const float S = Draw.Scale();
    FAshMenuView View = BuildMenuView(Pawn);
    const float PanelW = FMath::Min(Draw.Width() - 64.f * S, 840.f * S);
    const float TextW = PanelW - 76.f * S;
    const float PanelX = (Draw.Width() - PanelW) * 0.5f;

    int32 SelectedIndex = Pawn.MenuIndex();
    if (View.Options.Num() > 0)
    {
        SelectedIndex = FMath::Clamp(SelectedIndex, 0, View.Options.Num() - 1);
    }
    const int32 PageSize = 5;
    const int32 PageCount = FMath::Max(1, (View.Options.Num() + PageSize - 1) / PageSize);
    const int32 CurrentPage = View.Options.Num() > 0 ? SelectedIndex / PageSize : 0;
    const int32 VisibleStart = CurrentPage * PageSize;
    const int32 VisibleEnd = FMath::Min(View.Options.Num(), VisibleStart + PageSize);

    float ContentH = 30.f * S + 18.f * S + 44.f * S;
    if (!View.Subtitle.IsEmpty())
    {
        ContentH += Draw.MeasureParagraph(View.Subtitle, TextW, 0.82f) + 8.f * S;
    }
    ContentH += Draw.MeasureParagraph(View.Intro, TextW, 0.96f) + 12.f * S;
    if (!View.Notice.IsEmpty())
    {
        ContentH += Draw.MeasureParagraph(View.Notice, TextW, 0.76f) + 12.f * S;
    }
    if (!View.StorageMessage.IsEmpty())
    {
        ContentH += Draw.MeasureParagraph(View.StorageMessage, TextW - 76.f * S, 0.78f) + 18.f * S + 10.f * S;
    }
    if (View.Stats.Num() > 0)
    {
        ContentH += View.Stats.Num() * 29.f * S + 12.f * S;
    }
    if (!View.WindNote.IsEmpty())
    {
        ContentH += Draw.MeasureParagraph(View.WindNote, TextW - 70.f * S, 0.78f) + 18.f * S + 12.f * S;
    }
    if (PageCount > 1)
    {
        ContentH += 22.f * S;
    }
    for (int32 Index = VisibleStart; Index < VisibleEnd; ++Index)
    {
        ContentH += MeasureMenuOption(Draw, View.Options[Index], TextW) + 7.f * S;
    }
    ContentH += 50.f * S;

    const float MaxH = Draw.Height() - 44.f * S;
    const float PanelH = FMath::Min(MaxH, ContentH + 30.f * S);
    const float PanelY = (Draw.Height() - PanelH) * 0.5f;

    Draw.Rect(FLinearColor(0.012f, 0.016f, 0.022f, 0.74f), 0.f, 0.f, Draw.Width(), Draw.Height());
    Draw.Panel(PanelX, PanelY, PanelW, PanelH, true, true);

    const float X = PanelX + 38.f * S;
    float CursorY = PanelY + 27.f * S;
    DrawPanelKicker(Draw, View.Kicker, X, CursorY);
    CursorY += 20.f * S;
    CursorY += DrawPanelTitle(Draw, View.Title, X, CursorY);
    Draw.Rule(X, CursorY + 3.f * S, TextW, AshUIStyle::Line);
    CursorY += 14.f * S;
    if (!View.Subtitle.IsEmpty())
    {
        CursorY += Draw.Paragraph(View.Subtitle, X, CursorY, TextW, AshUIStyle::Amber, 0.82f);
        CursorY += 5.f * S;
    }
    CursorY += Draw.Paragraph(View.Intro, X, CursorY, TextW, AshUIStyle::Text, 0.96f);
    CursorY += 7.f * S;

    if (!View.Notice.IsEmpty())
    {
        const FLinearColor NoticeColor = View.Page == EAshMenuPage::Failed && !Pawn.HasCheckpoint()
            ? AshUIStyle::Danger
            : AshUIStyle::Dim;
        CursorY += Draw.Paragraph(View.Notice, X, CursorY, TextW, NoticeColor, 0.76f);
        CursorY += 7.f * S;
    }

    if (!View.StorageMessage.IsEmpty())
    {
        CursorY += DrawStorageMessage(Draw, View.StorageMessage, X, CursorY, TextW);
        CursorY += 10.f * S;
    }

    if (View.Stats.Num() > 0)
    {
        DrawSettlementRows(Draw, View.Stats, X, CursorY, TextW);
        CursorY += View.Stats.Num() * 29.f * S + 10.f * S;
    }

    if (!View.WindNote.IsEmpty())
    {
        CursorY += DrawWindNote(Draw, View.WindNote, X, CursorY, TextW);
        CursorY += 10.f * S;
    }

    if (PageCount > 1)
    {
        Draw.Text(
            FString::Printf(TEXT("第 %d / %d 页 · 共 %d 项"), CurrentPage + 1, PageCount, View.Options.Num()),
            X,
            CursorY,
            AshUIStyle::Dim,
            0.72f,
            EAshTextAlign::Left,
            false,
            false,
            0.3f * S);
        Draw.Rule(X, CursorY + 18.f * S, TextW, AshUIStyle::LineFaint);
        CursorY += 22.f * S;
    }
    for (int32 Index = VisibleStart; Index < VisibleEnd; ++Index)
    {
        CursorY += DrawMenuOption(Draw, View.Options[Index], Index, SelectedIndex, X, CursorY, TextW, HUD);
        CursorY += 7.f * S;
    }

    const float FooterY = PanelY + PanelH - 35.f * S;
    Draw.ControlHint(
        MenuFooter(Pawn, View.Page),
        PanelX + PanelW * 0.5f,
        FooterY - 3.f * S,
        TextW - 18.f * S);
}

// Treat the entry as the illuminated first line of a folio, not a separate metal control.
constexpr float WatchActionType = 1.50f;
constexpr float WatchActionIndent = 76.f;
constexpr float WatchActionWidth = 364.f;

float PrimaryWatchActionHeight(FAshUIDraw& Draw, const FAshMenuOption& Option)
{
    return FMath::Max(78.f * Draw.Scale(), Draw.DisplaySize(Option.Label, WatchActionType).Y + 22.f * Draw.Scale());
}

float DrawPrimaryWatchAction(FAshUIDraw& Draw, const FAshMenuOption& Option, bool bFocused,
                             float X, float Y, float Width, AAshPlayHUD& HUD)
{
    const float S = Draw.Scale();
    const float Height = PrimaryWatchActionHeight(Draw, Option);
    const float MidY = Y+Height*.5f, TextX = X+WatchActionIndent*S;
    const float Seal = FMath::Min(Height-4*S, 69*S);
    const float Tracking = 1.1f*S;
    const FVector2D Type = Draw.DisplaySize(Option.Label, WatchActionType, Tracking);
    const FLinearColor Gilt = bFocused ? AshUIStyle::Amber : AshUIStyle::Warm;

    // Reuse the engraved lantern in its chapel arch, rather than the inventory pictogram.
    // The light stays local to the seal; no animated flicker or bright field behind the text.
    Draw.Cut(EAshFolioCut::Matte, X, MidY-Seal*.5f, Seal, Seal,
             FLinearColor(FColor(139, 103, 62)).CopyWithNewOpacity(bFocused ? .13f : .06f));
    if (!Draw.Cut(EAshFolioCut::Seal, X, MidY-Seal*.5f, Seal, Seal, Gilt))
        Draw.Diamond(X+Seal*.5f, MidY, 8*S, Gilt);
    Draw.Display(Option.Label, TextX, MidY-Type.Y*.5f, WatchActionType,
                 bFocused ? AshUIStyle::Text : AshUIStyle::Warm, Tracking);

    // An open-ended printer's rule closes with a lozenge only on focus. Neither state
    // changes the text position or the clickable rectangle.
    const float EndX = X+Width-6*S;
    const float LeadX = TextX+Type.X+18*S;
    if (EndX-LeadX > 12*S)
    {
        Draw.Rule(LeadX, MidY, EndX-LeadX-5*S, bFocused ? AshUIStyle::LineStrong : AshUIStyle::LineFaint);
        if (bFocused) Draw.Diamond(EndX, MidY, 3.5f*S, Gilt);
    }
    FAshHUDMenuRows::Add(HUD, 0, X, Y, Width, Height);
    return Height;
}

void DrawTitleOverlay(FAshUIDraw& Draw, AAshPlayPawn& Pawn, AAshPlayHUD& HUD)
{
    const float S = Draw.Scale();
    const FAshMenuView View = BuildMenuView(Pawn);
    const float W = Draw.Width(), H = Draw.Height();
    const float X = FMath::Min(W*.09f, 170*S), Col = FMath::Min(.46f*W, 570*S);
    const float ButtonW = FMath::Min(Col, WatchActionWidth*S);
    const int32 Count = View.Options.Num(), Selected = FMath::Clamp(Pawn.MenuIndex(), 0, FMath::Max(0, Count-1));
    const float PrimaryH = Count > 0 ? PrimaryWatchActionHeight(Draw, View.Options[0]) : 0.f;
    const float RowH = FMath::Max(39*S, Draw.DisplaySize(TEXT("守夜"), 1.08f).Y+10*S);
    const float Gap = 5*S;
    const float IntroH = Draw.MeasureParagraph(View.Intro, Col, .92f, false, .25f);
    const float StoreH = View.StorageMessage.IsEmpty() ? 0 : Draw.MeasureParagraph(View.StorageMessage, Col-76*S, .78f)+25*S;
    const bool bShowHint = View.Options.IsValidIndex(Selected) && (Selected != 0 || Pawn.HasCheckpoint());
    // Reserve the same space regardless of focus; hovering must not move the hit targets.
    float HintH = 0.f;
    for (const auto& Option : View.Options)
        HintH = FMath::Max(HintH, Draw.MeasureParagraph(Option.Description, Col, .80f)+12*S);
    const float MenuH = PrimaryH + 15*S + FMath::Max(0, Count-1)*(RowH+Gap);
    const float FooterY = H-33*S-Draw.LineHeight(.75f);
    const float ContentH = 24*S+IntroH+StoreH+27*S+MenuH;
    const float MaxWordH = FMath::Min(Col*.92f, 456*S)/3;
    const float WordH = FMath::Clamp(FooterY-51*S-ContentH-HintH, FMath::Min(64*S, MaxWordH), MaxWordH);
    const float WordW = WordH*3;
    const float BlockH = WordH+ContentH+HintH;
    float Y = FMath::Max(44*S, (FooterY-BlockH)*.5f);

    // The right side stays a live view of the church, without captions or a frame.
    Draw.Rect(FLinearColor(0, 0, 0, .09f), 0, 0, W, H);
    Draw.Ink(0, 0, FMath::Min(W, FMath::Max(W*.69f, X+Col+130*S)), H, .91f);
    Draw.Rule(X, Y-22*S, 24*S, AshUIStyle::LineStrong);
    Draw.Text(TEXT("第 一 夜"), X+35*S, Y-33*S, AshUIStyle::Warm, .76f);
    if (!Draw.Cut(EAshFolioCut::Wordmark, X-4*S, Y, WordW, WordH, AshUIStyle::Text))
        Draw.Display(View.Title, X, Y, 3.1f, AshUIStyle::Text);
    Y += WordH+24*S;
    Y += Draw.Paragraph(View.Intro, X, Y, Col, AshUIStyle::Dim, .92f, false, .25f);
    if (StoreH > 0) { DrawStorageMessage(Draw, View.StorageMessage, X, Y+3*S, Col); Y += StoreH; }
    Y += 27*S;

    if (Count > 0)
        Y += DrawPrimaryWatchAction(Draw, View.Options[0], Selected == 0, X, Y, ButtonW, HUD)+15*S;
    for (int32 I = 1; I < Count; ++I)
    {
        const auto& Opt = View.Options[I];
        const bool bFocused = I == Selected;
        if (bFocused)
        {
            const float MarkY = Y+RowH*.5f;
            Draw.Rule(X+21*S, MarkY, 16*S, AshUIStyle::LineStrong);
            Draw.Diamond(X+42*S, MarkY, 3.5f*S, AshUIStyle::Amber);
        }
        const float LabelY = Y+(RowH-Draw.DisplaySize(Opt.Label, 1.08f).Y)*.5f;
        Draw.Display(Opt.Label, X+WatchActionIndent*S, LabelY, 1.08f,
                     bFocused ? AshUIStyle::Text : AshUIStyle::Dim, .35f*S);
        if (!Opt.bDisabled) FAshHUDMenuRows::Add(HUD, I, X, Y, ButtonW, RowH);
        Y += RowH+Gap;
    }
    if (bShowHint && Y+HintH < FooterY)
        Draw.Paragraph(View.Options[Selected].Description, X, Y+7*S, Col, AshUIStyle::Dim, .80f);
    Draw.Text(Pawn.MouseOnly() ? TEXT("左键  选择") : TEXT("↑ ↓  选择      Enter  /  左键  确认"),
              X, FooterY, AshUIStyle::Dim, .75f);
}

// An entry in the watch register, not a graphics preset. The time in the margin is
// computed from the same wick units as the refuelling station, not a separate balance table.
void DrawWatchOathOverlay(FAshUIDraw& Draw, AAshPlayPawn& Pawn, AAshPlayHUD& HUD)
{
    const auto View = BuildMenuView(Pawn);
    if (View.Options.Num()!=4) return;
    const float S=Draw.Scale(), W=FMath::Min(980*S,Draw.Width()-64*S), H=608*S;
    const float L=(Draw.Width()-W)*.5f, T=(Draw.Height()-H)*.5f, X=L+48*S, R=L+W-48*S;
    Draw.Rect(FLinearColor(0.012f,.016f,.022f,.64f),0,0,Draw.Width(),Draw.Height());
    Draw.Panel(L,T,W,H,true);
    DrawPanelKicker(Draw,View.Kicker,X,T+26*S);
    Draw.Display(View.Title,X,T+51*S,2.08f,AshUIStyle::Text,.85f*S);
    Draw.Text(TEXT("原野值勤录    /    01"),R,T+60*S,AshUIStyle::Warm,.84f,EAshTextAlign::Right);
    Draw.Text(View.Intro,X,T+112*S,AshUIStyle::Text,.93f);
    Draw.Rule(X,T+153*S,R-X,AshUIStyle::LineStrong);
    Draw.Text(TEXT("值 勤 誓 约"),X,T+169*S,AshUIStyle::Warm,.80f);
    Draw.Text(TEXT("一份灯油  /  平提续航"),R,T+169*S,AshUIStyle::Warm,.80f,EAshTextAlign::Right);
    const TCHAR* Ranks[]={TEXT("I"),TEXT("II"),TEXT("III")};
    const TCHAR* Tones[]={TEXT("宽容"),TEXT("标准"),TEXT("严苛")};
    const EAshFolioCut Cuts[]={EAshFolioCut::Oil,EAshFolioCut::Lantern,EAshFolioCut::Clapper};
    const float RH=100*S;
    float Y=T+203*S;
    for (int I=0; I<3; ++I,Y+=RH)
    {
        const bool Focus=I==Pawn.MenuIndex(); const auto& Opt=View.Options[I];
        const auto Choice=static_cast<Ashen::EWatchDifficulty>(I);
        const auto Ink=Focus ? AshUIStyle::Amber : AshUIStyle::Dim;
        if (Focus) Draw.Rule(X-23*S,Y+42*S,15*S,AshUIStyle::Amber);
        Draw.Cut(Cuts[I],X,Y+12*S,46*S,46*S,Ink);
        Draw.Text(Ranks[I],X+23*S,Y+63*S,Ink,.72f,EAshTextAlign::Center);
        Draw.Display(Opt.Label,X+65*S,Y+4*S,1.34f,Focus ? AshUIStyle::Text : AshUIStyle::Warm,.5f*S);
        Draw.Text(Tones[I],X+177*S,Y+12*S,Ink,.86f);
        Draw.Paragraph(Opt.Description,X+65*S,Y+53*S,R-X-200*S,AshUIStyle::Text,.86f);
        Draw.Display(FormatClock(Ashen::WickSeconds(Ashen::LanternOilPerUnit,Choice)),R-76*S,Y+13*S,1.24f,Ink);
        Draw.Rule(X,Y+RH-8*S,R-X,AshUIStyle::LineFaint);
        FAshHUDMenuRows::Add(HUD,I,X-25*S,Y,R-X+25*S,RH);
    }
    if (Pawn.MenuIndex()==3) Draw.Rule(X-23*S,Y+21*S,15*S,AshUIStyle::Amber);
    Draw.Text(View.Options[3].Label,X,Y+8*S,Pawn.MenuIndex()==3 ? AshUIStyle::Text : AshUIStyle::Dim,.96f);
    FAshHUDMenuRows::Add(HUD,3,X-25*S,Y,R-X+25*S,50*S);
    Draw.Text(MenuFooter(Pawn,View.Page),X,T+H-38*S,AshUIStyle::Dim,.76f);
}

void DrawPauseOverlay(FAshUIDraw& Draw, AAshPlayPawn& Pawn, AAshPlayHUD& HUD)
{
    // The shoulder camera puts the watchman on the left. Open the menu on his empty side.
    const auto View=BuildMenuView(Pawn);
    const auto& Day=Pawn.DayState();
    const float S=Draw.Scale(), W=Draw.Width(), H=Draw.Height();
    const float Col=FMath::Min(W*.44f,548*S), X=W-FMath::Min(W*.08f,126*S)-Col;
    const float Veil=FMath::Min(W,FMath::Max(W*.64f,W-X+178*S));
    Draw.Rect(FLinearColor(0,0,0,.22f),0,0,W,H);
    Draw.Ink(W-Veil,0,Veil,H,.96f,true,true);
    const FString Goal=GoalText(Day), Legend=ControlLegend(Pawn,false);
    const float GoalH=Draw.MeasureParagraph(Goal,Col,.94f);
    const float RowH=FMath::Max(49*S,float(Draw.DisplaySize(TEXT("继续游戏"),1.02f).Y)+11*S);
    const float SubH=View.Subtitle.IsEmpty() ? 0 : Draw.MeasureParagraph(View.Subtitle,Col,.8f)+8*S;
    const float StoreH=View.StorageMessage.IsEmpty() ? 0 : Draw.MeasureParagraph(View.StorageMessage,Col-76*S,.78f)+24*S;
    const float NoteH=Draw.MeasureParagraph(View.Notice,Col,.79f);
    float DetailH=0;
    for (const auto& Opt : View.Options) DetailH=FMath::Max(DetailH,Draw.MeasureParagraph(Opt.Description,Col,.80f));
    float Y=FMath::Max(36*S,(H-(169*S+GoalH+SubH+StoreH+NoteH+DetailH+RowH*View.Options.Num()))*.40f);
    Draw.Text(PhaseName(Day)+TEXT("   /   ")+PhaseDetail(Day,Pawn.Pose())+TEXT("   /   ")+Pawn.DifficultyName(Day.Difficulty),X,Y,AshUIStyle::Warm,.80f);
    Y+=30*S;
    Draw.Display(TEXT("暂停"),X,Y,2.34f,AshUIStyle::Text,1.1f*S);
    Y+=Draw.DisplaySize(TEXT("暂停"),2.34f).Y+12*S;
    Draw.Paragraph(Goal,X,Y,Col,AshUIStyle::Text,.94f); Y+=GoalH;
    if (SubH>0) { Draw.Paragraph(View.Subtitle,X,Y,Col,AshUIStyle::Dim,.8f); Y+=SubH; }
    Y+=18*S;
    Draw.Rule(X,Y,32*S,AshUIStyle::LineStrong); Y+=15*S;
    const int32 Selected=Pawn.MenuIndex();
    for (int32 I=0; I<View.Options.Num(); ++I)
    {
        const auto& Opt=View.Options[I];
        if (I==Selected) Draw.Rule(X-26*S,Y+RowH*.5f,16*S,Opt.bDisabled ? AshUIStyle::Dim : AshUIStyle::Amber);
        Draw.Display(Opt.Label,X,Y+(RowH-Draw.DisplaySize(Opt.Label,1.03f).Y)*.5f,1.03f,
            Opt.bDisabled ? AshUIStyle::Dim.CopyWithNewOpacity(.60f) : (I==Selected ? AshUIStyle::Text : AshUIStyle::Dim));
        if (!Opt.bDisabled) FAshHUDMenuRows::Add(HUD,I,X-27*S,Y,Col+27*S,RowH);
        Y+=RowH;
    }
    Y+=12*S;
    if (View.Options.IsValidIndex(Selected)) Draw.Paragraph(View.Options[Selected].Description,X,Y,Col,AshUIStyle::Warm,.80f);
    Y+=DetailH+6*S;
    Draw.Paragraph(View.Notice,X,Y,Col,AshUIStyle::Dim,.79f); Y+=NoteH;
    if (StoreH>0) DrawStorageMessage(Draw,View.StorageMessage,X,Y+4*S,Col);
    // Full instructions remain discoverable here after the in-world tutorial cue fades.
    const float Foot=H-32*S-Draw.MeasureParagraph(Legend,Col,.74f)-Draw.LineHeight(.74f)-5*S;
    Draw.Paragraph(Legend,X,Foot,Col,AshUIStyle::Dim,.74f);
    Draw.Text(MenuFooter(Pawn,View.Page),X, H-32*S-Draw.LineHeight(.74f),AshUIStyle::Dim,.74f);
}

void DrawTasksOverlay(FAshUIDraw& Draw, AAshPlayPawn& Pawn, AAshPlayHUD& HUD)
{
    const float S = Draw.Scale();
    const FAshMenuView View = BuildMenuView(Pawn);
    const auto& Day = Pawn.DayState();
    const float W = FMath::Min(Draw.Width()-56*S, 920*S), Inner = W-84*S;
    const float Col = (Inner-55*S)*.5f;
    const float GoalH = Draw.MeasureParagraph(View.Intro, Inner, 1.13f);
    const float NoteH = View.Subtitle.IsEmpty() ? 0 : Draw.MeasureParagraph(View.Subtitle, Inner, .83f)+8*S;
    const float H = 456*S + GoalH + NoteH;
    const float L = (Draw.Width()-W)*.5f, Top = (Draw.Height()-H)*.5f;
    const float X = L+42*S, R = X+Col+55*S;
    Draw.Rect(FLinearColor(0.f,0.f,0.f,.58f),0,0,Draw.Width(),Draw.Height());
    Draw.Panel(L, Top, W, H, true);
    Draw.Display(TEXT("值夜手记"), X, Top+14*S, 1.48f, AshUIStyle::Text, .7f*S);
    Draw.Text(FloorName(Pawn.Pose().Floor), X+Inner, Top+27*S, AshUIStyle::Dim, .79f, EAshTextAlign::Right);
    Draw.Rule(X, Top+58*S, Inner, AshUIStyle::Line);
    Draw.Text(TEXT("当值目标"), X, Top+71*S, AshUIStyle::Amber, .78f);
    float Y = Top+98*S;
    Y += Draw.Paragraph(View.Intro,X,Y,Inner,AshUIStyle::Text,1.13f);
    if (NoteH>0) { Draw.Paragraph(View.Subtitle,X,Y+4*S,Inner,AshUIStyle::Dim,.83f); Y+=NoteH; }
    Y += 22*S;
    Draw.Display(TEXT("随身行囊"),X,Y-5*S,1.03f,AshUIStyle::Text);
    Draw.Display(Day.Relief.Chapter == Ashen::EReliefChapter::Relief ? TEXT("巡差回报") : TEXT("修缮记录"),R,Y-5*S,1.03f,AshUIStyle::Text);
    Y += 29*S;
    Draw.Rule(X,Y,Col,AshUIStyle::Line); Draw.Rule(R,Y,Col,AshUIStyle::Line);
    Draw.Rect(AshUIStyle::LineFaint,X+Col+27*S,Y-25*S,FMath::Max(1.f,S),213*S);
    const TCHAR* Names[] = {TEXT("木料"),TEXT("铁件"),TEXT("灯油"),TEXT("热食")};
    const int32 Counts[] = {Day.Inv.Wood,Day.Inv.Iron,Day.Inv.Oil,Day.Inv.Meal};
    const EAshFolioCut Cuts[] = {EAshFolioCut::Wood,EAshFolioCut::Iron,EAshFolioCut::Oil,EAshFolioCut::Meal};
    for (int I=0; I<4; ++I)
    {
        const float CX=X+Col*(I+.5f)/4;
        Draw.Cut(Cuts[I],CX-16*S,Y+12*S,32*S,32*S,Counts[I] ? AshUIStyle::Text : AshUIStyle::Dim);
        Draw.Text(Names[I],CX,Y+54*S,AshUIStyle::Dim,.78f,EAshTextAlign::Center);
        Draw.Text(FString::FromInt(Counts[I]),CX,Y+78*S,AshUIStyle::Text,1.0f,EAshTextAlign::Center);
    }
    Draw.Rule(X,Y+115*S,Col,AshUIStyle::LineFaint);
    const FString Lamp = !Day.HasLantern ? FString(TEXT("未拾取")) : FString::Printf(TEXT("%s / %s · %s"),
        *FormatClock(Ashen::WickSeconds(Day.LanternOil,Day.Difficulty)), *FormatClock(Ashen::WickSeconds(Ashen::LanternMaxOil,Day.Difficulty)), Day.LanternOn?TEXT("点亮"):TEXT("熄灭"));
    const TCHAR* Bell = Day.Rung ? TEXT("已敲钟") : Day.Installed ? TEXT("已装") : Day.HasClapper ? TEXT("持有") : TEXT("待取");
    Draw.Text(TEXT("提灯"),X,Y+126*S,AshUIStyle::Dim,.87f);
    Draw.Text(Lamp,X+Col,Y+126*S,AshUIStyle::Text,.87f,EAshTextAlign::Right);
    Draw.Text(TEXT("钟舌"),X,Y+162*S,AshUIStyle::Dim,.87f);
    Draw.Text(Bell,X+Col,Y+162*S,AshUIStyle::Text,.87f,EAshTextAlign::Right);
    const Ashen::ERepairId IDs[] = {Ashen::ERepairId::Lamp,Ashen::ERepairId::Gate,Ashen::ERepairId::Bolt};
    const bool Done[] = {Day.Repairs.Lamp,Day.Repairs.Gate,Day.Repairs.Bolt};
    for (int I=0; I<3; ++I)
    {
        const float RY = Y+11*S+65*S*I;
        if (Day.Relief.Chapter == Ashen::EReliefChapter::Relief)
        {
            const TCHAR* Lines[] = {TEXT("北垛信火"), TEXT("失联名册"), TEXT("放行钟")};
            const TCHAR* Reply[] = {Day.Relief.Signal==3 ? TEXT("两岗已回灯") : Day.Relief.Signal ? TEXT("已取信火") : TEXT("去西步道借火"),
                Day.Relief.Ledger==3 ? TEXT("已登记") : Day.Relief.Ledger==2 ? TEXT("护送中") : TEXT("待地下接应"),
                Day.Relief.Signal==3 && Day.Relief.Ledger==3 ? TEXT("可敲钟") : TEXT("待灯号与名册")};
            Draw.Text(Lines[I],R,RY,AshUIStyle::Text,.96f); Draw.Text(Reply[I],R,RY+27*S,AshUIStyle::Amber,.82f);
            Draw.Rule(R,RY+52*S,Col,AshUIStyle::LineFaint); continue;
        }
        const auto Id = IDs[I];
        Draw.Diamond(R+4*S,RY+12*S,3.3f*S,Done[I] ? AshUIStyle::Amber : AshUIStyle::LineStrong);
        Draw.Text(Ashen::RepairName(Id),R+19*S,RY,AshUIStyle::Text,.96f);
        const FString Need = Done[I] ? FString(TEXT("已修好")) : FString::Printf(TEXT("待修   /   %d 木 · %d 铁"), Ashen::RepairWoodCost(Id), Ashen::RepairIronCost(Id));
        Draw.Text(Need,R+19*S,RY+27*S,Done[I] ? AshUIStyle::Amber : AshUIStyle::Dim,.82f);
        Draw.Rule(R,RY+52*S,Col,AshUIStyle::LineFaint);
    }
    if (!View.Options.IsEmpty()) DrawMenuOption(Draw,View.Options[0],0,Pawn.MenuIndex(),X,Y+207*S,Inner,HUD);
    Draw.ControlHint(MenuFooter(Pawn,View.Page),Draw.Width()*.5f,Top+H-41*S,Inner);

}

void DrawBindingsOverlay(FAshUIDraw& Draw, AAshPlayPawn& Pawn, AAshPlayHUD& HUD)
{
    const float S = Draw.Scale();
    FAshMenuView View = BuildMenuView(Pawn);
    const float PanelW = FMath::Min(Draw.Width() - 64.f * S, 900.f * S);
    const float TextW = PanelW - 76.f * S;
    const float PanelX = (Draw.Width() - PanelW) * 0.5f;
    const int32 Columns = 3;
    const int32 Rows = FMath::Max(1, (View.Options.Num() + Columns - 1) / Columns);
    const float Gap = 8.f * S;
    const float CellW = (TextW - Gap * (Columns - 1)) / Columns;
    const float CellH = 61.f * S;
    float ContentH = 30.f * S + 18.f * S + 44.f * S + 14.f * S;
    ContentH += Draw.MeasureParagraph(View.Intro, TextW, 0.94f) + 10.f * S;
    if (!View.Notice.IsEmpty())
    {
        ContentH += Draw.MeasureParagraph(View.Notice, TextW, 0.75f) + 10.f * S;
    }
    ContentH += Rows * CellH + (Rows - 1) * Gap + 16.f * S;
    ContentH += 54.f * S;
    const float PanelH = FMath::Min(Draw.Height() - 50.f * S, ContentH + 28.f * S);
    const float PanelY = (Draw.Height() - PanelH) * 0.5f;

    Draw.Rect(FLinearColor(0.012f, 0.016f, 0.022f, 0.72f), 0.f, 0.f, Draw.Width(), Draw.Height());
    Draw.Panel(PanelX, PanelY, PanelW, PanelH, true, true);

    const float X = PanelX + 38.f * S;
    float CursorY = PanelY + 27.f * S;
    DrawPanelKicker(Draw, View.Kicker, X, CursorY);
    CursorY += 20.f * S;
    CursorY += DrawPanelTitle(Draw, View.Title, X, CursorY);
    Draw.Rule(X, CursorY + 3.f * S, TextW, AshUIStyle::Line);
    CursorY += 14.f * S;
    CursorY += Draw.Paragraph(View.Intro, X, CursorY, TextW, AshUIStyle::Text, 0.94f);
    CursorY += 7.f * S;
    if (!View.Notice.IsEmpty())
    {
        CursorY += Draw.Paragraph(View.Notice, X, CursorY, TextW, AshUIStyle::Dim, 0.75f);
        CursorY += 8.f * S;
    }

    int32 SelectedIndex = Pawn.MenuIndex();
    if (View.Options.Num() > 0)
    {
        SelectedIndex = FMath::Clamp(SelectedIndex, 0, View.Options.Num() - 1);
    }
    for (int32 Index = 0; Index < View.Options.Num(); ++Index)
    {
        const int32 Row = Index / Columns;
        const int32 Column = Index % Columns;
        const float CellX = X + Column * (CellW + Gap);
        const float CellY = CursorY + Row * (CellH + Gap);
        DrawSelectedOption(Draw, View.Options[Index], Index, SelectedIndex, CellX, CellY, CellW, CellH, HUD);
    }
    CursorY += Rows * CellH + (Rows - 1) * Gap + 12.f * S;
    Draw.ControlHint(MenuFooter(Pawn, View.Page), PanelX + PanelW * 0.5f, PanelY + PanelH - 37.f * S, TextW - 30.f * S);
}

void DrawToolbarOverlay(FAshUIDraw& Draw, AAshPlayPawn& Pawn, AAshPlayHUD& HUD)
{
    const float S = Draw.Scale();
    FAshMenuView View = BuildMenuView(Pawn);
    const int32 Count = FMath::Max(1, View.Options.Num());
    const float Available = FMath::Min(Draw.Width() - 100.f * S, 900.f * S);
    const float Gap = 7.f * S;
    const float ItemW = FMath::Min(150.f * S, (Available - Gap * (Count - 1)) / Count);
    const float TotalW = ItemW * Count + Gap * (Count - 1);
    const float PanelW = FMath::Min(Draw.Width() - 60.f * S, TotalW + 60.f * S);
    const float PanelH = 100.f * S;
    const float PanelX = (Draw.Width() - PanelW) * 0.5f;
    const float PanelY = Draw.Height() - 306.f * S;
    Draw.Rect(FLinearColor(0.012f, 0.016f, 0.022f, 0.38f), 0.f, 0.f, Draw.Width(), Draw.Height());
    Draw.Panel(PanelX, PanelY, PanelW, PanelH, true, true);

    if (View.Options.Num() == 0)
    {
        Draw.Text(TEXT("暂无可用操作"), Draw.Width() * 0.5f, PanelY + 20.f * S, AshUIStyle::Dim, 0.9f, EAshTextAlign::Center);
        return;
    }

    const int32 SelectedIndex = FMath::Clamp(Pawn.MenuIndex(), 0, View.Options.Num() - 1);
    const float BarX = PanelX + (PanelW - TotalW) * 0.5f;
    for (int32 Index = 0; Index < View.Options.Num(); ++Index)
    {
        const FAshMenuOption& Option = View.Options[Index];
        const float ItemX = BarX + Index * (ItemW + Gap);
        const bool bSelected = Index == SelectedIndex;
        Draw.Selection(ItemX,PanelY+11*S,ItemW,55*S,bSelected,Option.bDisabled);
        const FString Label = Option.Description.IsEmpty()
            ? Option.Label
            : FString::Printf(TEXT("%s\n%s"), *Option.Label, *Option.Description);
        Draw.Paragraph(Label, ItemX + 8.f * S, PanelY + 20.f * S, ItemW - 16.f * S, bSelected ? AshUIStyle::Text : AshUIStyle::Dim, 0.82f, false, 0.06f);
        if (!Option.bDisabled)
        {
            FAshHUDMenuRows::Add(HUD, Index, ItemX, PanelY + 11.f * S, ItemW, 55.f * S);
        }
    }

    Draw.ControlHint(MenuFooter(Pawn, View.Page), Draw.Width() * 0.5f, PanelY + PanelH - 31.f * S, PanelW - 40.f * S);
}

float CalibrationBrightness(const FAshMenuView& View)
{
    float Brightness = 1.f;
    if (View.Options.IsValidIndex(1) && !View.Options[1].Value.IsEmpty())
    {
        Brightness = FCString::Atof(*View.Options[1].Value);
    }
    return FMath::IsFinite(Brightness) ? FMath::Clamp(Brightness, 0.5f, 2.f) : 1.f;
}

float DrawCalibrationSwatches(
    FAshUIDraw& Draw,
    const float Brightness,
    const float X,
    const float Y,
    const float Width,
    const float CellH)
{
    const float S = Draw.Scale();
    const float Gap = 8.f * S;
    const float CellW = (Width - Gap * 2.f) / 3.f;
    const float LabelSize = 1.42f * FMath::Min(1.f, CellH / (54.f * S));
    const float LabelH = Draw.LineHeight(LabelSize, true);
    const TCHAR* Labels[] = {TEXT("灰"), TEXT("烬"), TEXT("守夜")};
    const int32 BaseColor[][3] = {{9, 9, 10}, {24, 25, 27}, {70, 72, 76}};

    for (int32 Index = 0; Index < 3; ++Index)
    {
        const float CellX = X + Index * (CellW + Gap);
        Draw.Rect(FLinearColor(0.f, 0.f, 0.f, 1.f), CellX, Y, CellW, CellH);
        Draw.Rect(AshUIStyle::Line, CellX, Y, CellW, FMath::Max(1.f, S));
        Draw.Rect(AshUIStyle::Line, CellX, Y + CellH - FMath::Max(1.f, S), CellW, FMath::Max(1.f, S));
        Draw.Rect(AshUIStyle::Line, CellX, Y, FMath::Max(1.f, S), CellH);
        Draw.Rect(AshUIStyle::Line, CellX + CellW - FMath::Max(1.f, S), Y, FMath::Max(1.f, S), CellH);

        const FColor Step(
            static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(BaseColor[Index][0] * Brightness), 0, 255)),
            static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(BaseColor[Index][1] * Brightness), 0, 255)),
            static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(BaseColor[Index][2] * Brightness), 0, 255)),
            255);
        const FLinearColor StepColor(Step);
        Draw.Text(
            Labels[Index],
            CellX + CellW * 0.5f,
            Y + (CellH - LabelH) * 0.5f,
            StepColor,
            LabelSize,
            EAshTextAlign::Center,
            true,
            true,
            2.f * S);
    }

    Draw.Text(
        TEXT("左：几乎不可见  ·  中：隐约可辨  ·  右：清楚可见"),
        X,
        Y + CellH + 6.f * S,
        AshUIStyle::Dim,
        0.72f,
        EAshTextAlign::Left,
        false,
        false,
        0.2f * S);
    return CellH + 25.f * S;
}

float DrawCalibrationBrightnessOption(
    FAshUIDraw& Draw,
    const FAshMenuOption& Option,
    const int32 Index,
    const int32 SelectedIndex,
    const float X,
    const float Y,
    const float Width,
    const float Brightness,
    AAshPlayHUD& HUD)
{
    const float S = Draw.Scale();
    const float Height = 74.f * S;
    const bool bSelected = Index == SelectedIndex;
    const float Alpha = Option.bDisabled ? 0.42f : 1.f;

    Draw.Selection(X, Y, Width, Height, bSelected, Option.bDisabled);
    FLinearColor NumberColor = bSelected ? AshUIStyle::Amber : AshUIStyle::Dim;
    NumberColor.A *= Alpha;
    Draw.Text(FString::Printf(TEXT("%02d"), Index + 1), X + 16.f * S, Y + 8.f * S, NumberColor, 0.68f, EAshTextAlign::Left, false, true);
    FLinearColor LabelColor = bSelected ? AshUIStyle::Text : AshUIStyle::Dim;
    LabelColor.A *= Alpha;
    Draw.Text(TEXT("亮度"), X + 48.f * S, Y + 8.f * S, LabelColor, 0.98f, EAshTextAlign::Left, false, true, 0.08f * S);
    Draw.Text(
        FString::Printf(TEXT("%.2f"), Brightness),
        X + Width - 16.f * S,
        Y + 7.f * S,
        bSelected ? AshUIStyle::Amber : AshUIStyle::Dim,
        0.92f,
        EAshTextAlign::Right,
        false,
        true);

    const float TrackX = X + 48.f * S;
    const float TrackY = Y + 43.f * S;
    const float TrackW = Width - 64.f * S;
    const float TrackH = 8.f * S;
    FAshHUDMenuRows::Slider(HUD, TrackX, TrackW);
    const float Ratio = FMath::Clamp((Brightness - 0.5f) / 1.5f, 0.f, 1.f);
    Draw.Rect(AshUIStyle::LineStrong, TrackX, TrackY, TrackW, TrackH);
    Draw.Rect(FLinearColor(0.012f, 0.016f, 0.022f, 0.92f), TrackX + S, TrackY + S, TrackW - 2.f * S, TrackH - 2.f * S);
    if (Ratio > 0.f)
    {
        Draw.Rect(AshUIStyle::AmberDeep, TrackX + S, TrackY + S, (TrackW - 2.f * S) * Ratio, TrackH - 2.f * S);
    }
    const float KnobX = TrackX + Ratio * TrackW;
    Draw.Rect(bSelected ? AshUIStyle::Amber : AshUIStyle::LineStrong, KnobX - 2.f * S, TrackY - 4.f * S, 4.f * S, TrackH + 8.f * S);
    Draw.Text(TEXT("0.50"), TrackX, Y + 57.f * S, AshUIStyle::Dim, 0.62f, EAshTextAlign::Left, false, false, 0.2f * S);
    Draw.Text(TEXT("2.00"), TrackX + TrackW, Y + 57.f * S, AshUIStyle::Dim, 0.62f, EAshTextAlign::Right, false, false, 0.2f * S);

    if (!Option.bDisabled)
    {
        FAshHUDMenuRows::Add(HUD, Index, X, Y, Width, Height);
    }
    return Height;
}

float MeasureCalibrationOption(FAshUIDraw& Draw, const FAshMenuOption& Option, const int32 Index, const float Width)
{
    if (Index == 0) return PrimaryWatchActionHeight(Draw, Option);
    return Index == 1 ? 74.f * Draw.Scale() : MeasureMenuOption(Draw, Option, Width);
}

float DrawCalibrationOption(
    FAshUIDraw& Draw,
    const FAshMenuOption& Option,
    const int32 Index,
    const int32 SelectedIndex,
    const float X,
    const float Y,
    const float Width,
    const float Brightness,
    AAshPlayHUD& HUD)
{
    if (Index == 0)
    {
        const float EntryW = FMath::Min(Width, WatchActionWidth*Draw.Scale());
        return DrawPrimaryWatchAction(Draw, Option, SelectedIndex == 0, X+(Width-EntryW)*.5f, Y, EntryW, HUD);
    }
    if (Index == 1)
    {
        return DrawCalibrationBrightnessOption(Draw, Option, Index, SelectedIndex, X, Y, Width, Brightness, HUD);
    }
    return DrawMenuOption(Draw, Option, Index, SelectedIndex, X, Y, Width, HUD);
}

void DrawCalibrationOverlay(FAshUIDraw& Draw, AAshPlayPawn& Pawn, AAshPlayHUD& HUD)
{
    const float S = Draw.Scale();
    const FAshMenuView View = BuildMenuView(Pawn);
    const float PanelW = FMath::Min(Draw.Width() - 64.f * S, 820.f * S);
    const float TextW = PanelW - 76.f * S;
    const float Brightness = CalibrationBrightness(View);

    const FString Footer = MenuFooter(Pawn, View.Page);
    const float FooterW = TextW - 30.f * S;
    const float FooterH = Draw.Wrap(Footer, FooterW-20*S, .72f).Num()*Draw.LineHeight(.72f)+10*S;
    const float TitleH = FMath::Max(float(Draw.DisplaySize(View.Title, 1.75f).Y), Draw.LineHeight(1.72f));
    const float IntroH = Draw.MeasureParagraph(View.Intro, TextW, .94f);
    const float NoticeH = View.Notice.IsEmpty() ? 0.f : Draw.MeasureParagraph(View.Notice, TextW, .76f)+8*S;
    float OptionsH = 0.f;
    for (int32 Index = 0; Index < View.Options.Num(); ++Index)
        OptionsH += MeasureCalibrationOption(Draw, View.Options[Index], Index, TextW);

    // Fit the whole panel before drawing: larger UI should preserve readable text and full
    // hit regions. Reclaim decorative whitespace and swatch height before reducing any controls.
    const float FixedH = TitleH+IntroH+NoticeH+OptionsH+FooterH+(20+20+25)*S;
    const int32 RowGaps = FMath::Max(0, View.Options.Num()-1);
    const float Room = Draw.Height() - 32*S;
    const bool bCompact = FixedH+(27+14+7+12+33+86+7*RowGaps)*S > Room;
    const float TopPad = (bCompact ? 16.f : 27.f)*S;
    const float TitleGap = (bCompact ? 10.f : 14.f)*S;
    const float IntroGap = (bCompact ? 4.f : 7.f)*S;
    const float SwatchGap = (bCompact ? 7.f : 12.f)*S;
    const float RowGap = (bCompact ? 4.f : 7.f)*S;
    const float FooterPad = (bCompact ? 20.f : 33.f)*S; // includes space both above and below the hint
    const float BaseH = FixedH+TopPad+TitleGap+IntroGap+SwatchGap+RowGap*RowGaps+FooterPad;
    const float SwatchH = FMath::Clamp(Room-BaseH, 34*S, 86*S);
    const float PanelH = BaseH+SwatchH;
    const float PanelX = (Draw.Width() - PanelW) * 0.5f;
    const float PanelY = (Draw.Height() - PanelH) * 0.5f;

    Draw.Rect(FLinearColor(0.012f, 0.016f, 0.022f, 0.72f), 0.f, 0.f, Draw.Width(), Draw.Height());
    Draw.Panel(PanelX, PanelY, PanelW, PanelH, true, true);

    const float X = PanelX + 38.f * S;
    float CursorY = PanelY + TopPad;
    DrawPanelKicker(Draw, View.Kicker, X, CursorY);
    CursorY += 20.f * S;
    CursorY += DrawPanelTitle(Draw, View.Title, X, CursorY);
    Draw.Rule(X, CursorY + 3.f * S, TextW, AshUIStyle::Line);
    CursorY += TitleGap;
    CursorY += Draw.Paragraph(View.Intro, X, CursorY, TextW, AshUIStyle::Text, 0.94f);
    CursorY += IntroGap;
    if (!View.Notice.IsEmpty())
    {
        CursorY += Draw.Paragraph(View.Notice, X, CursorY, TextW, AshUIStyle::Dim, 0.76f);
        CursorY += 8.f * S;
    }

    Draw.Text(TEXT("暗阶参考"), X, CursorY, AshUIStyle::Amber, 0.72f, EAshTextAlign::Left, false, true, 0.35f * S);
    CursorY += 20.f * S;
    CursorY += DrawCalibrationSwatches(Draw, Brightness, X, CursorY, TextW, SwatchH);
    CursorY += SwatchGap;

    int32 SelectedIndex = Pawn.MenuIndex();
    if (View.Options.Num() > 0)
    {
        SelectedIndex = FMath::Clamp(SelectedIndex, 0, View.Options.Num() - 1);
    }
    for (int32 Index = 0; Index < View.Options.Num(); ++Index)
    {
        CursorY += DrawCalibrationOption(Draw, View.Options[Index], Index, SelectedIndex, X, CursorY, TextW, Brightness, HUD);
        if (Index+1 < View.Options.Num()) CursorY += RowGap;
    }

    Draw.ControlHint(Footer, PanelX + PanelW * .5f, CursorY+FooterPad*.5f, FooterW);
}
}

void AshUI::DrawGameHUD(AAshPlayHUD& HUD, UCanvas& Canvas, AAshPlayPawn& Pawn)
{
    FAshHUDMenuRows::Reset(HUD);
    FAshUIDraw Draw(HUD, Canvas, Pawn.GetUiScaleSetting());
    const Ashen::FDayState& Day = Pawn.DayState();
    const bool bMenu = Pawn.MenuOpen();
    const EAshMenuPage Page = ParseMenuPage(Pawn.MenuPage());

    if (bMenu && (Page == EAshMenuPage::Title || Page == EAshMenuPage::Calibrate))
    {
        if (Page == EAshMenuPage::Title)
        {
            DrawTitleOverlay(Draw, Pawn, HUD);
        }
        else
        {
            DrawCalibrationOverlay(Draw, Pawn, HUD);
        }
        return;
    }

    DrawEdgeEffects(Draw, Day, Pawn.ThreatAmount(), Pawn.ShowsThreatCues());
    const bool bBoard = Day.BoardOpen;
    const bool bRepair = Day.OpenRepair != Ashen::ERepairId::None;
    if (!bBoard && !bRepair && !bMenu)
    {
        DrawTopLeft(Draw, Day, Pawn.Pose());
        const float BarsTop = DrawStatusBars(Draw, Day);
        DrawPresence(Draw, Pawn, BarsTop - 8.f * Draw.Scale());
        DrawInventory(Draw, Day, Pawn);
        const FString Prompt = Pawn.Prompt();
        DrawShadeBearings(Draw, Pawn);
        DrawCrosshair(Draw, !Prompt.IsEmpty());
        DrawPrompt(Draw, Pawn, Prompt);
        DrawGuide(Draw, Pawn, Prompt);
        DrawSubtitle(Draw, Pawn.SubtitleText());
        DrawControlStrip(Draw, Pawn);
    }

    if (bBoard)
    {
        DrawBoardOverlay(Draw, Day, Pawn);
    }
    else if (bRepair)
    {
        DrawRepairOverlay(Draw, Day, Pawn);
    }
    else if (bMenu)
    {
        switch (Page)
        {
        case EAshMenuPage::WatchOath:
            DrawWatchOathOverlay(Draw, Pawn, HUD);
            break;
        case EAshMenuPage::Pause:
            DrawPauseOverlay(Draw, Pawn, HUD);
            break;
        case EAshMenuPage::Tasks:
            DrawTasksOverlay(Draw, Pawn, HUD);
            break;
        case EAshMenuPage::Bindings:
            DrawBindingsOverlay(Draw, Pawn, HUD);
            break;
        case EAshMenuPage::Toolbar:
            DrawToolbarOverlay(Draw, Pawn, HUD);
            break;
        case EAshMenuPage::Title:
            DrawTitleOverlay(Draw, Pawn, HUD);
            break;
        case EAshMenuPage::Calibrate:
            DrawCalibrationOverlay(Draw, Pawn, HUD);
            break;
        default:
            DrawStandardMenuOverlay(Draw, Pawn, HUD);
            break;
        }
    }
}
