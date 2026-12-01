#include "AshPlayPawn.h"
#include "Camera/CameraComponent.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CoreDelegates.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/FileManager.h"
#include "GameFramework/PlayerController.h"
#include "Components/InputComponent.h"
#include "Scalability.h"
#include "RenderUtils.h"
#include "RHI.h"
#include "AshFilmComponent.h"
#include "AshPlayMode.h"
#include "AshCharactersPresentationComponent.h"
#include "Misc/FileHelper.h"
namespace
{
const FKey DefaultKeys[] = {EKeys::W, EKeys::S, EKeys::A, EKeys::D,  EKeys::LeftShift,
                         EKeys::E, EKeys::F, EKeys::H, EKeys::Tab};
const TCHAR *const BindLabels[] = {TEXT("前进"), TEXT("后退"), TEXT("左移"), TEXT("右移"), TEXT("冲刺"),
                                   TEXT("交互"), TEXT("提灯"), TEXT("热食"), TEXT("任务")};
// Index 0 follows the tier. These apply to the 3D scene only, never the HUD or viewport.
constexpr int SamplingPercents[] = {0, 100, 83, 75};
const TCHAR *PrefsSection = TEXT("AshenWatch.User");
constexpr int32 SettingsBindings = 10, SettingsCount = 12; // ... ambience, UI scale, camera kick, threat cues, bindings, back
} // namespace
void AAshPlayPawn::LoadPreferences()
{
    FConfigFile Config;
    if (IFileManager::Get().FileExists(*SettingsPath)) Config.Read(SettingsPath);
    Binds.Reset();
    for (auto K : DefaultKeys)
        Binds.Add(K);
    Config.GetBool(PrefsSection, TEXT("MouseOnly"), bMouseOnly);
    Config.GetBool(PrefsSection, TEXT("WatchStarted"), bWatchStarted);
    Config.GetFloat(PrefsSection, TEXT("Sensitivity"), Sensitivity);
    Config.GetFloat(PrefsSection, TEXT("Brightness"), Brightness);
    Config.GetFloat(PrefsSection, TEXT("Volume"), Volume);
    Config.GetInt(PrefsSection, TEXT("Quality"), Quality);
    Config.GetInt(PrefsSection, TEXT("SceneSampling"), SceneSampling);
    Config.GetFloat(PrefsSection, TEXT("Ambience"), Ambience);
    Config.GetFloat(PrefsSection, TEXT("UiScale"), UiScale);
    Config.GetBool(PrefsSection, TEXT("CameraShake"), bCameraShake);
    Config.GetBool(PrefsSection, TEXT("ThreatCues"), bThreatCues);
    if (!FMath::IsFinite(Ambience))
        Ambience = 1;
    if (!FMath::IsFinite(UiScale))
        UiScale = 1;
    Ambience = FMath::Clamp(Ambience, 0.f, 1.f);
    UiScale = FMath::Clamp(UiScale, .8f, 1.5f);
    SceneSampling = FMath::Clamp(SceneSampling, 0, 3);
    if (!FMath::IsFinite(Sensitivity))
        Sensitivity = 1;
    if (!FMath::IsFinite(Brightness))
        Brightness = 1;
    if (!FMath::IsFinite(Volume))
        Volume = .7f;
    Sensitivity = FMath::Clamp(Sensitivity, .2f, 3.f);
    Brightness = FMath::Clamp(Brightness, .5f, 2.f);
    Volume = FMath::Clamp(Volume, 0.f, 1.f);
    Quality = FMath::Clamp(Quality, 0, 2);
    for (int32 I = 0; I < Binds.Num(); ++I)
    {
        FString Name;
        if (Config.GetString(PrefsSection, *FString::Printf(TEXT("Bind%d"), I), Name))
        {
            FKey K{FName(*Name)};
            if (K.IsValid() && K != EKeys::Escape)
                Binds[I] = K;
        }
    }
}
void AAshPlayPawn::WritePreferences()
{
    FConfigFile Config;
    Config.bCanSaveAllSections = true;
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(SettingsPath), true);
    Config.SetBool(PrefsSection, TEXT("MouseOnly"), bMouseOnly);
    Config.SetBool(PrefsSection, TEXT("WatchStarted"), bWatchStarted);
    Config.SetFloat(PrefsSection, TEXT("Sensitivity"), Sensitivity);
    Config.SetFloat(PrefsSection, TEXT("Brightness"), Brightness);
    Config.SetFloat(PrefsSection, TEXT("Volume"), Volume);
    Config.SetInt64(PrefsSection, TEXT("Quality"), Quality);
    Config.SetInt64(PrefsSection, TEXT("SceneSampling"), SceneSampling);
    Config.SetFloat(PrefsSection, TEXT("Ambience"), Ambience);
    Config.SetFloat(PrefsSection, TEXT("UiScale"), UiScale);
    Config.SetBool(PrefsSection, TEXT("CameraShake"), bCameraShake);
    Config.SetBool(PrefsSection, TEXT("ThreatCues"), bThreatCues);
    for (int32 I = 0; I < Binds.Num(); ++I)
        Config.SetString(PrefsSection, *FString::Printf(TEXT("Bind%d"), I), *Binds[I].ToString());
    FString Ini;
    Config.WriteToString(Ini);
    const FString Temp = SettingsPath + TEXT(".tmp");
    if (!FFileHelper::SaveStringToFile(Ini, *Temp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) ||
        !IFileManager::Get().Move(*SettingsPath, *Temp, true))
        UE_LOG(LogTemp, Warning, TEXT("AshWatch could not write preferences: %s"), *SettingsPath);
}
#if PLATFORM_MAC
void AAshPlayPawn::UpdateFogBudget(APlayerController& PC, float DeltaSeconds)
{
    if (Quality != 2 || GIsEditor)
        return;
    FogBudgetCheckSeconds -= DeltaSeconds;
    if (FogBudgetCheckSeconds > 0.f)
        return;
    FogBudgetCheckSeconds = .5f;
    int Width = 0, Height = 0;
    PC.GetViewportSize(Width, Height);
    if (Width <= 0 || Height <= 0)
        return;
    static auto* Grid = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricFog.GridPixelSize"));
    static auto* Percent = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
    if (!Grid || !Percent || (Grid->GetFlags() & ECVF_SetByMask) > ECVF_SetByScalability)
        return;
    // Budget the fog by the number of internally rendered pixels. At native 720p
    // and 1080p the resulting volume is 128 x 72 columns in both cases.
    const float Scale = FMath::Clamp(Percent->GetFloat() * .01f, .5f, 1.f);
    const float Columns = FMath::Sqrt(float(Width) * Height / (1280.f * 720.f)) * Scale;
    const int32 PixelSize = FMath::Clamp(FMath::CeilToInt(10.f * Columns), 10, 32);
    if (Grid->GetInt() != PixelSize)
        Grid->Set(PixelSize, ECVF_SetByScalability);
}
#endif

void AAshPlayPawn::ApplyPreferences(bool ChangeQuality)
{
    Camera->PostProcessSettings.bOverride_AutoExposureBias = true;
    Camera->PostProcessSettings.AutoExposureBias = FMath::Log2(Brightness);
    Film->SetQualityTier(Quality == 2 ? EAshFilmQualityTier::Cinematic : Quality == 1 ? EAshFilmQualityTier::High : EAshFilmQualityTier::Low);
#if PLATFORM_MAC && RHI_RAYTRACING
    // Do not change another map, the interactive editor, or an explicit console A/B override.
    // The Metal shader permutations must have actually been cooked; hardware capability alone is not enough.
    if (!GIsEditor && GetWorld() && GetWorld()->GetMapName().EndsWith(TEXT("ThreePlayable")) &&
        IsRayTracingAllowed() && GRHISupportsInlineRayTracing)
    {
        static IConsoleVariable* const Rt = IConsoleManager::Get().FindConsoleVariable(TEXT("r.RayTracing.Enable"));
        // Streaming/building Metal BLAS for the whole yard just to shade two lamp shadows
        // creates long tail frames. Keep the cinematic surfaces, software Lumen and VSM
        // unchanged in normal play. Hardware shadows/global Lumen remain an explicit launch choice.
        static const bool RequestHardware = FParse::Param(FCommandLine::Get(), TEXT("AshHardwareShadows"));
        const int32 Desired = Quality == 2 && RequestHardware ? 1 : 0;
        if (Rt && Rt->GetInt() != Desired && (Rt->GetFlags() & ECVF_SetByMask) <= ECVF_SetByCode)
            Rt->Set(Desired, ECVF_SetByCode);
    }
#endif
    if (ChangeQuality && !GIsEditor)
    {
        Scalability::FQualityLevels Q;
        Q.SetFromSingleQualityLevel(Quality == 2 ? 3 : Quality == 1 ? 2 : 0);
        if (SceneSampling > 0) Q.ResolutionQuality = SamplingPercents[SceneSampling];
        Scalability::SetQualityLevels(Q);
    }
}
void AAshPlayPawn::SetupPlayerInputComponent(UInputComponent *Input)
{
    Super::SetupPlayerInputComponent(Input);
    Input->BindKey(EKeys::AnyKey, IE_Pressed, this, &AAshPlayPawn::KeyDown);
    Input->BindKey(EKeys::AnyKey, IE_Released, this, &AAshPlayPawn::KeyUp);
}
void AAshPlayPawn::FocusLost()
{
    if (!MenuOpen() && !Day.IsUiPaused() && !Day.IsTerminal())
        ChangePage(TEXT("Pause"));
}
bool AAshPlayPawn::IsTitleScene() const
{
    return Page == TEXT("Title") || Parents.Contains(TEXT("Title"));
}
void AAshPlayPawn::SyncCursor()
{
    auto* PC = Cast<APlayerController>(Controller);
    if (!PC || !PC->IsLocalController()) return;
    if (bBrightnessDrag)
    {
        float X, Y;
        if (Page == TEXT("Calibrate") && PC->GetMousePosition(X,Y))
            if (const auto* HUD = Cast<AAshPlayHUD>(PC->GetHUD())) Brightness = HUD->BrightnessAt(X);
        if (!PC->IsInputKeyDown(EKeys::LeftMouseButton)) { bBrightnessDrag = false; WritePreferences(); }
    }
    const int32 Desired = MenuOpen() ? 1 : 0;
    if (Desired && Rebind == INDEX_NONE && !bBrightnessDrag)
    {
        float X, Y;
        if (PC->GetMousePosition(X,Y))
        {
            const FVector2D Point(X,Y);
            // A stationary cursor must never steal focus after keyboard navigation or a page change.
            if (LastMenuPointer.IsSet() && !Point.Equals(*LastMenuPointer, .5f))
                if (const auto* HUD = Cast<AAshPlayHUD>(PC->GetHUD()))
                {
                    const int32 Hit = HUD->PickMenuRow(X,Y);
                    if (Hit >= 0 && Hit < MenuItemCount()) Selection = Hit;
                }
            LastMenuPointer = Point;
        }
        else LastMenuPointer.Reset();
    }
    if (Desired == AppliedCursorMode) return;
    AppliedCursorMode = Desired;
    PC->bShowMouseCursor = Desired != 0;
    if (Desired)
    {
        FInputModeGameAndUI Mode; Mode.SetHideCursorDuringCapture(false); Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        PC->SetInputMode(Mode);
    }
    else
    {
        FInputModeGameOnly Mode; Mode.SetConsumeCaptureMouseDown(false); PC->SetInputMode(Mode);
    }
}
void AAshPlayPawn::ChangePage(FString P)
{
    // Opening a new watch never edits the current run. Returning from its selector keeps the draft.
    if (P==TEXT("Calibrate") && Page!=TEXT("WatchOath")) PendingDifficulty=Ashen::EWatchDifficulty::Watchman;
    LastMenuPointer.Reset();
    Page = MoveTemp(P);
    if (Page == TEXT("Title"))
    {
        // A stationary showcase, not a playable night or a save. ResetSession replaces this state.
        Parents.Reset(); Day = Ashen::NewDayState(); Ghosts = {};
        Day.Phase = Ashen::EDayPhase::Night;
        Day.Repairs.Lamp = true; Day.LampBurn = 250;
        Day.Braziers.Chapel = Day.Braziers.Side = 150; Day.Hearth.Lit = true; Day.Hearth.Burn = 300;
    }
    Characters->SetPresentationEnabled(!IsTitleScene());
    SyncCursor();
    Selection = Page == TEXT("WatchOath") ? int32(PendingDifficulty) : 0;
    Rebind = INDEX_NONE;
    RightSince = -1;
    bMouseHoldingTask = false;
    bIgnoreHeld = true;
    bSprintLock = false;
    Queued.Reset();
    Day.bExternalPause = MenuOpen();
    Accum = 0;
    Previous = Walker;
}
void AAshPlayPawn::PushPage(const FString &P)
{
    Parents.Add(Page);
    ChangePage(P);
}
void AAshPlayPawn::Back()
{
    if (Rebind >= 0)
    {
        Rebind = -1;
        return;
    }
    if (!Parents.IsEmpty())
    {
        const bool bFromOath = Page == TEXT("WatchOath");
        ChangePage(Parents.Pop());
        if (bFromOath && Page == TEXT("Calibrate")) Selection = 2;
        return;
    }
    if (Page == TEXT("Failed") || Page == TEXT("Ended") || Page == TEXT("Title"))
        return;
    ChangePage({});
}
FString AAshPlayPawn::BindingName(int32 I) const
{
    return Binds.IsValidIndex(I) ? Binds[I].GetDisplayName().ToString() : FString();
}
const TCHAR* AAshPlayPawn::DifficultyName(Ashen::EWatchDifficulty Value)
{
    switch (Value) {
    case Ashen::EWatchDifficulty::Keeper: return TEXT("守灯人");
    case Ashen::EWatchDifficulty::LongNight: return TEXT("长夜人");
    default: return TEXT("值夜人");
    }
}
int32 AAshPlayPawn::MenuItemCount() const
{
    if (Page == TEXT("Pause"))
        return 6;
    if (Page == TEXT("Title"))
        return HasCheckpoint() ? 4 : 3;
    if (Page == TEXT("Calibrate") || Page == TEXT("WatchOath")) return 4;
    if (Page == TEXT("Settings"))
        return SettingsCount;
    if (Page == TEXT("Bindings"))
        return 11;
    if (Page == TEXT("ConfirmNew"))
        return 2;
    if (Page == TEXT("Failed"))
        return HasEmber() ? 4 : 3;
    if (Page == TEXT("Ended"))
        return 2;
    if (Page == TEXT("Toolbar"))
        return 5;
    return MenuOpen() ? 1 : 0;
}
FString AAshPlayPawn::MenuItem(int32 I) const
{
    if (I < 0 || I >= MenuItemCount())
        return {};
    if (Page == TEXT("Pause"))
    {
        const TCHAR *A[] = {TEXT("继续游戏"), TEXT("任务与资源"), TEXT("设置"), TEXT("从黄昏存档继续"),
                            TEXT("重开当天"), TEXT("回到标题")};
        return A[I];
    }
    if (Page == TEXT("Title"))
    {
        if (HasCheckpoint())
        {
            const TCHAR *A[] = {TEXT("继续守夜"), TEXT("开始新的守夜"), TEXT("设置"), TEXT("任务与资源")};
            return A[I];
        }
        const TCHAR *A[] = {TEXT("开始游戏"), TEXT("设置"), TEXT("任务与资源")};
        return A[I];
    }
    if (Page == TEXT("Calibrate"))
        return I == 0 ? TEXT("开始游戏") : I == 1 ? FString::Printf(TEXT("亮度    %.2f"), Brightness) : I == 2 ? FString::Printf(TEXT("守夜难度    %s"),DifficultyName(PendingDifficulty)) : TEXT("返回");
    if (Page == TEXT("WatchOath"))
    {
        static const TCHAR* Descriptions[]={ TEXT("灯油耐烧，露天失温慢。幽影出手前，会给你更久的警告。"), TEXT("一芯灯火，一夜风寒。沿用原本的耗油、失温和预警节奏。"), TEXT("油去得快，夜风更冷。幽影起手后留给你的时间更短。") };
        return I<3 ? FString::Printf(TEXT("%s\n%s"),DifficultyName(static_cast<Ashen::EWatchDifficulty>(I)),Descriptions[I]) : TEXT("返回，不更改");
    }
    if (Page == TEXT("Toolbar"))
    {
        const TCHAR *A[] = {TEXT("继续游戏"), TEXT("切换提灯"), TEXT("吃热食"), TEXT("任务与资源"), TEXT("设置")};
        return A[I];
    }
    if (Page == TEXT("Failed"))
    {
        const TCHAR *A[] = {TEXT("从炉边余烬再起"), TEXT("重试当晚"), TEXT("重开当天"), TEXT("回到标题")};
        return A[I + (HasEmber() ? 0 : 1)];
    }
    if (Page == TEXT("Ended"))
        return I == 0 ? TEXT("再守一夜") : TEXT("回到标题");
    if (Page == TEXT("ConfirmNew"))
        return I == 0 ? TEXT("取消，保留当前进度") : TEXT("确认重开当天");
    if (Page == TEXT("Settings"))
    {
        switch (I)
        {
        case 0:
            return bMouseOnly ? TEXT("操作：纯鼠标") : TEXT("操作：键盘 + 鼠标");
        case 1:
            return FString::Printf(TEXT("灵敏度    %.2f"), Sensitivity);
        case 2:
            return FString::Printf(TEXT("亮度    %.2f"), Brightness);
        case 3:
            return FString::Printf(TEXT("音量    %.2f"), Volume);
        case 4:
            return FString::Printf(TEXT("画质    %s"), Quality == 2 ? TEXT("电影")
                                                       : Quality    ? TEXT("高")
                                                                    : TEXT("流畅"));
        case 5:
            return SceneSampling ? FString::Printf(TEXT("场景采样    %d%%"), SamplingPercents[SceneSampling]) : TEXT("场景采样    随画质");
        case 6:
            return FString::Printf(TEXT("环境声    %.2f"), Ambience);
        case 7:
            return FString::Printf(TEXT("界面缩放    %d%%"), FMath::RoundToInt(UiScale * 100.f));
        case 8:
            return bCameraShake ? TEXT("镜头冲击    开") : TEXT("镜头冲击    关");
        case 9:
            return bThreatCues ? TEXT("危险提示    开") : TEXT("危险提示    关");
        case 10:
            return TEXT("自定义键位");
        }
    }
    if (Page == TEXT("Bindings"))
    {
        if (I < 9)
            return FString::Printf(TEXT("%s    %s"), BindLabels[I],
                                   I == Rebind ? TEXT("请按键…") : *BindingName(I));
        if (I == 9)
            return TEXT("恢复默认键位");
    }
    return TEXT("返回");
}
void AAshPlayPawn::Select(int Dir)
{
    const int I = Selection;
    if (Page == TEXT("Calibrate"))
    {
        if (I == 1)
        {
            Brightness = (!Dir && Brightness >= 1.999f) ? .5f : FMath::Clamp(Brightness + (Dir < 0 ? -.05f : .05f), .5f, 2.f);
            ApplyPreferences(); WritePreferences();
        }
        else if (I==2)
        {
            if (!Dir) PushPage(TEXT("WatchOath"));
            else PendingDifficulty=static_cast<Ashen::EWatchDifficulty>((int32(PendingDifficulty)+(Dir<0?2:1))%3);
        }
        else if (!Dir) { if (I == 0) ResetSession(false); else Back(); }
        return;
    }
    if (Page == TEXT("WatchOath"))
    {
        if (!Dir) {
            if (I<3) PendingDifficulty=static_cast<Ashen::EWatchDifficulty>(I);
            Back();
        }
        return;
    }
    if (Page == TEXT("Settings"))
    {
        if (I >= SettingsBindings)
        {
            if (Dir)
                return;
            if (I == SettingsBindings)
                PushPage(TEXT("Bindings"));
            else
                Back();
            return;
        }
        auto Adjust = [Dir](float &Value, float Lo, float Hi)
        {
            if (!Dir && Value >= Hi - .001f)
                Value = Lo;
            else
                Value = FMath::Clamp(Value + (Dir < 0 ? -.05f : .05f), Lo, Hi);
        };
        if (I == 0)
            bMouseOnly = !bMouseOnly;
        if (I == 1)
            Adjust(Sensitivity, .2f, 3.f);
        if (I == 2)
            Adjust(Brightness, .5f, 2.f);
        if (I == 3)
            Adjust(Volume, 0, 1);
        if (I == 4)
            Quality = (Quality + (Dir < 0 ? 2 : 1)) % 3;
        if (I == 5) SceneSampling = (SceneSampling + (Dir < 0 ? 3 : 1)) % 4;
        if (I == 6)
            Adjust(Ambience, 0, 1);
        if (I == 7)
            UiScale = (!Dir && UiScale >= 1.449f) ? .8f : FMath::Clamp(UiScale + (Dir < 0 ? -.1f : .1f), .8f, 1.5f);
        if (I == 8)
            bCameraShake = !bCameraShake;
        if (I == 9)
            bThreatCues = !bThreatCues;
        WritePreferences();
        ApplyPreferences(I == 4 || I == 5);
        return;
    }
    if (Dir)
        return;
    if (Page == TEXT("Bindings"))
    {
        if (I < 9)
            Rebind = I;
        else if (I == 9)
        {
            for (int J = 0; J < 9; ++J)
                Binds[J] = DefaultKeys[J];
            WritePreferences();
        }
        else
            Back();
        return;
    }
    if (Page == TEXT("ConfirmNew"))
    {
        if (I == 0)
            Back();
        else
        {
            Back();
            PushPage(TEXT("Calibrate"));
        }
        return;
    }
    if (Page == TEXT("Tasks"))
    {
        Back();
        return;
    }
    if (Page == TEXT("Title"))
    {
        const int32 Action = I + (HasCheckpoint() ? 0 : 1);
        if (Action == 0) ResetSession(true);
        if (Action == 1) PushPage(HasCheckpoint() ? TEXT("ConfirmNew") : TEXT("Calibrate"));
        if (Action == 2) PushPage(TEXT("Settings"));
        if (Action == 3) PushPage(TEXT("Tasks"));
        return;
    }
    if (Page == TEXT("Failed"))
    {
        const int32 Action = I + (HasEmber() ? 0 : 1);
        if (Action == 0)
            RestoreEmber();
        if (Action == 1)
            ResetSession(true, true);
        if (Action == 2)
            PushPage(TEXT("ConfirmNew"));
        if (Action == 3)
            ChangePage(TEXT("Title"));
        return;
    }
    if (Page == TEXT("Ended"))
    {
        if (I == 0)
            PushPage(TEXT("ConfirmNew"));
        else
            ChangePage(TEXT("Title"));
        return;
    }
    if (Page == TEXT("Pause"))
    {
        if (I == 0)
            Back();
        if (I == 1)
            PushPage(TEXT("Tasks"));
        if (I == 2)
            PushPage(TEXT("Settings"));
        if (I == 3)
            ResetSession(true);
        if (I == 4)
            PushPage(TEXT("ConfirmNew"));
        if (I == 5) ChangePage(TEXT("Title"));
        return;
    }
    if (Page == TEXT("Toolbar"))
    {
        if (I < 3)
        {
            Back();
            if (I == 1)
                Queued.Add(Ashen::ERunAction::Light);
            if (I == 2)
                Queued.Add(Ashen::ERunAction::Eat);
        }
        else
            PushPage(I == 3 ? TEXT("Tasks") : TEXT("Settings"));
    }
}
void AAshPlayPawn::KeyDown(FKey K)
{
    if (Binds.Num() != 9)
        return;
    if (Rebind >= 0)
    {
        if (K == EKeys::Escape)
        {
            Rebind = -1;
            return;
        }
        if (!K.IsMouseButton() && !K.IsGamepadKey())
        {
            const int32 Other = Binds.IndexOfByKey(K);
            if (Other != INDEX_NONE && Other != Rebind) Binds[Other] = Binds[Rebind];
            Binds[Rebind] = K;
            Rebind = -1;
            WritePreferences();
        }
        return;
    }
    if (MenuOpen())
    {
        int N = MenuItemCount();
        if (K == EKeys::Up || K == EKeys::MouseScrollUp)
            Selection = (Selection + N - 1) % N;
        else if (K == EKeys::Down || K == EKeys::MouseScrollDown)
            Selection = (Selection + 1) % N;
        else if (K == EKeys::Left || K == EKeys::Right)
            Select(K == EKeys::Left ? -1 : 1);
        else if (K == EKeys::LeftMouseButton)
        {
            auto* PC = Cast<APlayerController>(Controller);
            auto* HUD = PC ? Cast<AAshPlayHUD>(PC->GetHUD()) : nullptr;
            float X, Y;
            if (HUD && PC->GetMousePosition(X,Y))
            {
                const int32 Hit = HUD->PickMenuRow(X,Y);
                if (Hit >= 0 && Hit < N)
                {
                    Selection = Hit;
                    if (Page == TEXT("Calibrate") && Hit == 1) { Brightness = HUD->BrightnessAt(X); bBrightnessDrag = true; }
                    else Select();
                }
            }
        }
        else if (K == EKeys::Enter || K == Binds[5])
            Select();
        else if (K == EKeys::Escape || K == EKeys::P || K == EKeys::RightMouseButton || K == Binds[8])
            Back();
        return;
    }
    if (Day.BoardOpen || Day.OpenRepair != Ashen::ERepairId::None)
    {
        if (K == Binds[5] || K == EKeys::Enter || K == EKeys::LeftMouseButton)
            Queued.Add(Ashen::ERunAction::Use);
        else if (K == EKeys::Q || K == EKeys::Escape || K == EKeys::RightMouseButton)
            Queued.Add(Ashen::ERunAction::Cancel);
        return;
    }
    if (K == EKeys::Escape || K == EKeys::P)
        ChangePage(TEXT("Pause"));
    else if (K == Binds[8])
        PushPage(TEXT("Tasks"));
    else if (K == EKeys::MiddleMouseButton && bMouseOnly)
        PushPage(TEXT("Toolbar"));
    else if (K == Binds[5])
        Queued.Add(Ashen::ERunAction::Use);
    else if (K == Binds[6])
        Queued.Add(Ashen::ERunAction::Light);
    else if (K == Binds[7])
        Queued.Add(Ashen::ERunAction::Eat);
    else if (K == EKeys::RightMouseButton)
    {
        RightSince = FPlatformTime::Seconds();
        bMouseHoldingTask = bMouseOnly && Ashen::WatchHoldAt(Day,Walker,Yaw)!=Ashen::EWatchHold::None;
    }
    else if (bMouseOnly && (K == EKeys::MouseScrollUp || K == EKeys::MouseScrollDown))
        bSprintLock = K == EKeys::MouseScrollUp;
}
void AAshPlayPawn::KeyUp(FKey K)
{
    if (K == EKeys::RightMouseButton)
    {
        if (bMouseOnly && !bMouseHoldingTask && !Day.IsUiPaused() && RightSince >= 0 && FPlatformTime::Seconds() - RightSince < .25)
            Queued.Add(Ashen::ERunAction::Use);
        RightSince = -1;
        bMouseHoldingTask=false;
    }
}
