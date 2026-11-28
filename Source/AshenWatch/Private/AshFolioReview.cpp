#include "AshFolioReview.h"
#if !UE_BUILD_SHIPPING
#include "AshPlayMode.h"
#include "AshPlayPawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/FileHelper.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

// Called only through the standalone Development, isolated-profile gate in the route driver.
// Capture the actual HUD and check its hit map, never copy or reconstruct the screen in a test.
void AshFolioReview::Tick(AAshPlayPawn& P, APlayerController& PC, const FString& Out)
{
    const double Now = FPlatformTime::Seconds();
    static double Begin = Now, Next = Now+3.;
    static int32 Step = 0;
    static FString Pending;
    static const bool bOath = FParse::Param(FCommandLine::Get(),TEXT("AshReviewDifficulty"));
    static const bool bPreserveOath = FParse::Param(FCommandLine::Get(),TEXT("AshReviewPreserveOath"));
    static int32 OathStep = 0;
    auto End = [&](const FString& Message) {
        FFileHelper::SaveStringToFile(Message+TEXT("\n"), *(Out/TEXT("result.txt")));
        Step=-1; FPlatformMisc::RequestExit(false);
    };
    if (Step < 0 || Now<Next) return;
    if (Now-Begin>50.) { End(FString::Printf(TEXT("FAIL UI step %d page %s waiting for %s"), Step,*P.MenuPage(),*Pending)); return; }
    if (!Pending.IsEmpty())
    {
        if (FScreenshotRequest::IsScreenshotRequested() || IFileManager::Get().FileSize(*Pending)<=0) return;
        Pending.Reset();
    }
    auto Shot = [&](const TCHAR* Name) {
        Pending=Out/(FString(Name)+TEXT(".png"));
        FScreenshotRequest::RequestScreenshot(Pending,true,false,false,FIntRect(),true);
    };
    auto Tap = [&](FKey Key) {
        for (auto E : { IE_Pressed, IE_Released }) PC.InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),Key,E,FPlatformTime::Cycles64()));
    };
    // A screenshot or a real mouse move may have given a different row hover focus.
    // Navigate from the actual selection, as a keyboard user would; don't assume index zero.
    auto FocusRow = [&](int32 Row) {
        if (P.MenuIndex()==Row) return true;
        Tap(P.MenuIndex()>Row ? EKeys::Up : EKeys::Down);
        Next=Now+.15;
        return false;
    };
    const FString Page=P.MenuPage();
    if (bPreserveOath)
    {
        // Run with the legacy, no-tier route checkpoint. Use normal menu input all the way
        // through the overwrite confirmation, abandon the draft, then continue the old watch.
        switch (Step)
        {
        case 0: if (Page!=TEXT("Title") || !P.HasCheckpoint() || !FocusRow(1)) return; Tap(EKeys::Enter); break;
        case 1: if (Page!=TEXT("ConfirmNew") || !FocusRow(1)) return; Tap(EKeys::Enter); break;
        case 2: if (Page!=TEXT("Calibrate") || !FocusRow(2)) return; Tap(EKeys::Right); break;
        case 3: if (P.GetPendingDifficulty()!=Ashen::EWatchDifficulty::LongNight) { End(TEXT("FAIL legacy overwrite draft")); return; }
                Tap(EKeys::Escape); break;
        case 4: if (Page!=TEXT("Title") || !P.HasCheckpoint() || !FocusRow(0)) return; Tap(EKeys::Enter); break;
        case 5: if (P.MenuOpen()) return;
                if (P.DayState().Difficulty!=Ashen::EWatchDifficulty::Watchman || P.DayState().Phase!=Ashen::EDayPhase::Dusk)
                { End(TEXT("FAIL legacy watch changed")); return; }
                End(TEXT("PASS cancelled replacement preserves original dusk and Watchman difficulty")); return;
        }
        ++Step; Next=Now+.4; return;
    }
    switch (Step)
    {
        case 0: {
            if (Page!=TEXT("Title")) return;
            const auto* HUD=Cast<AAshPlayHUD>(PC.GetHUD()); if (!HUD) return;
            int32 W,H; PC.GetViewportSize(W,H);
            int32 Rows=0, Last=INDEX_NONE;
            for (int32 Y=0; Y<H; ++Y)
            {
                const int32 Hit=HUD->PickMenuRow(W*.23f,Y);
                if (Hit!=INDEX_NONE && Hit!=Last) { if (Hit!=Rows++) { End(TEXT("FAIL title row order")); return; } Last=Hit; }
            }
            if (Rows!=P.MenuItemCount() || HUD->PickMenuRow(W-2,H*.5f)!=INDEX_NONE) { End(TEXT("FAIL title hit map")); return; }
            if (!FocusRow(0)) return;
            Shot(TEXT("title")); break;
        }
        case 1: if (Page!=TEXT("Title") || !FocusRow(0)) return; Tap(EKeys::Enter); break;
        case 2: if (P.HasCheckpoint() && !P.MenuOpen()) { ++Step; break; }
                if (Page!=TEXT("Calibrate")) return;
                Shot(TEXT("calibrate")); break;
        case 3: if (bOath && OathStep < 9)
                {
                    using Ashen::EWatchDifficulty;
                    auto Check = [&](EWatchDifficulty Desired) { if (P.GetPendingDifficulty()==Desired) return true;
                        End(FString::Printf(TEXT("FAIL draft at %d"),OathStep)); return false; };
                    switch (OathStep)
                    {
                    case 0: if (Page!=TEXT("Calibrate") || !FocusRow(2) || !Check(EWatchDifficulty::Watchman)) return; Tap(EKeys::Left); break;
                    case 1: if (!Check(EWatchDifficulty::Keeper)) return; Tap(EKeys::Enter); break;
                    case 2: if (Page!=TEXT("WatchOath") || !FocusRow(2)) return; Tap(EKeys::Escape); break;
                    case 3: if (Page!=TEXT("Calibrate") || !Check(EWatchDifficulty::Keeper) || !FocusRow(2)) return; Tap(EKeys::Right); break;
                    case 4: if (!Check(EWatchDifficulty::Watchman)) return; Tap(EKeys::Enter); break;
                    case 5: {
                        if (Page!=TEXT("WatchOath") || !FocusRow(1)) return;
                        const auto* HUD=Cast<AAshPlayHUD>(PC.GetHUD()); if (!HUD) return;
                        int32 W,H; PC.GetViewportSize(W,H); int32 Row=INDEX_NONE;
                        for (int32 Y=0; Y<H; ++Y) {
                            int32 Hit=HUD->PickMenuRow(W*.5f,Y); if (Hit==INDEX_NONE || Hit==Row) continue;
                            if (Hit!=++Row) { End(TEXT("FAIL oath row order")); return; }
                        }
                        if (Row!=3) { End(TEXT("FAIL missing oath hit region")); return; }
                        Shot(TEXT("three-watches")); break;
                    }
                    case 6: if (Page!=TEXT("WatchOath") || !FocusRow(2)) return; Tap(EKeys::Enter); break;
                    case 7: if (Page!=TEXT("Calibrate") || !Check(EWatchDifficulty::LongNight)) return; Shot(TEXT("long-night-ready")); break;
                    case 8: if (!FocusRow(0)) return; break;
                    }
                    ++OathStep; Next=Now+.4; return;
                }
                if (Page!=TEXT("Calibrate") || !FocusRow(0)) return; Tap(EKeys::Enter); break;
        case 4: if (P.MenuOpen()) return; if (bOath && P.DayState().Difficulty!=Ashen::EWatchDifficulty::LongNight) { End(TEXT("FAIL new game ignored draft")); return; } Shot(TEXT("hud")); break;
        case 5: Tap(EKeys::P); break;
        case 6: if (Page!=TEXT("Pause")) return; Shot(TEXT("pause")); break;
        case 7: if (Page!=TEXT("Pause") || !FocusRow(1)) return; break;
        case 8: if (Page!=TEXT("Pause") || !FocusRow(1)) return; Tap(EKeys::Enter); break;
        case 9: if (Page!=TEXT("Tasks")) return; Shot(TEXT("tasks")); break;
        case 10: End(bOath ? TEXT("PASS three watch drafts, cancel, long-night departure and pause") : TEXT("PASS title hit regions, input focus and real HUD captures")); return;
    }
    ++Step; Next = Now + ((Step==4) ? 2. : .45);
}
#endif
