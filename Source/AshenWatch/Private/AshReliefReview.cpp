#include "AshReliefReview.h"
#if !UE_BUILD_SHIPPING
#include "AshPlayPawn.h"
#include "AshReliefReplay.h"
#include "AshMorningBell.h"
#include "AshReplyBell.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

// Caller gates on Development standalone, an explicit route flag and an isolated save directory.
void AshReliefReview::Tick(AAshPlayPawn& P,APlayerController& PC,const FString& Out)
{
    using namespace Ashen;
    static ReliefReplay::FDriver Driver(false);
    const double Now=FPlatformTime::Seconds();
    static double Start=Now, Last=Now, Changed=Now, Active=-1.;
    static int Prev=-1; static bool Begun=false, Finished=false, Held=false, Using=false, Raised=false, LedgerShot=false, BeamShot=false, ReplyShot=false;
    if (Finished) return;
    const auto Key=[&](FKey K,EInputEvent E){PC.InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),K,E,FPlatformTime::Cycles64()));};
    const auto Tap=[&](FKey K){Key(K,IE_Pressed);Key(K,IE_Released);};
    const auto& S=P.DayState(); const auto& A=P.Pose();
    const double Dt=FMath::Clamp(Now-Last,0.,.12); Last=Now;
    auto End=[&](FString Msg){Key(EKeys::E,IE_Released);Key(EKeys::W,IE_Released);Key(EKeys::RightMouseButton,IE_Released); FFileHelper::SaveStringToFile(Msg+TEXT("\n"),*(Out/TEXT("result.txt"))); Finished=true; FPlatformMisc::RequestExit(false);};
    if (!Begun && Now-Start>=3.) { Begun=true; PC.SetIgnoreLookInput(true); Tap(EKeys::Enter); return; }
    static TWeakObjectPtr<AAshMorningBell> Bell; static float MaxAngle=0,MinAngle=0;
    static TWeakObjectPtr<AAshReplyBell> Reply; static float ReplyMin=0,ReplyMax=0;
    if (!Reply.IsValid()) { TActorIterator<AAshReplyBell> It(P.GetWorld()); if (It) Reply=*It; }
    if (Reply.IsValid() && S.Relief.Signal>=2) { const auto Angle=Reply->SwingDegrees(); ReplyMin=FMath::Min(ReplyMin,Angle); ReplyMax=FMath::Max(ReplyMax,Angle); }
    if (S.Rung)
    {
        if (!Bell.IsValid()) { TActorIterator<AAshMorningBell> It(P.GetWorld()); if (It) Bell=*It; }
        if (Bell.IsValid()) { const float Angle=Bell->GetSwingAngleDegrees(); MaxAngle=FMath::Max(MaxAngle,Angle); MinAngle=FMath::Min(MinAngle,Angle); }
    }
    if (S.Phase==EDayPhase::Ended && S.Relief.Signal==3 && S.Relief.Ledger==3 && S.Rung && S.Relief.bNightFinish && P.MenuPage()==TEXT("Ended"))
    {
        if (!Bell.IsValid() || !Bell->IsClapperInstalled() || !Bell->AreLegacyBellActorsSuppressed() || MaxAngle<5.f || MinAngle>-4.f)
        { End(FString::Printf(TEXT("FAIL replacement bell never swung across hinge (%.2f, %.2f)"),MinAngle,MaxAngle)); return; }
        if (ReplyMax<3.f || ReplyMin>-3.f) { End(TEXT("FAIL no two-sided signal bell swing")); return; }
        UE_LOG(LogTemp,Display,TEXT("ASH_REPLY_SWEEP min_deg=%.2f max_deg=%.2f"),ReplyMin,ReplyMax);
        UE_LOG(LogTemp,Display,TEXT("ASH_PEAL_SWEEP installed=1 min_deg=%.2f max_deg=%.2f"),MinAngle,MaxAngle);
        const FString File=Out/TEXT("return.png");
        if (IFileManager::Get().FileSize(*File)>0) End(FString::Printf(TEXT("PASS both errands via real controller input; night return, ledger first, active_s=%.2f hp=%.1f"),S.Played-Active,S.Health));
        else if (!FScreenshotRequest::IsScreenshotRequested()) FScreenshotRequest::RequestScreenshot(File,true,false,false,FIntRect(),true);
        return;
    }
    if (S.Phase==EDayPhase::Failed || Now-Changed>45. || Now-Start>260.) {End(FString::Printf(TEXT("FAIL mark=%d pose=%.2f,%.2f,%.2f phase=%d signal=%d ledger=%d lamp=%d held=%d hold=%d waitRelease=%d listen=%.2f last=%s page=%s"),Driver.Index,A.X,A.Y,A.Z,int(S.Phase),S.Relief.Signal,S.Relief.Ledger,S.LanternOn,PC.IsInputKeyDown(EKeys::E),int(S.Relief.Hold),S.Relief.bAwaitRelease,S.Relief.Listen,*S.LastToast,*P.MenuPage()));return;}
    if (!Begun || P.MenuOpen() || S.IsTerminal()) return;
    if (S.Relief.Chapter!=EReliefChapter::Relief) {End(TEXT("FAIL expected second-watch dusk checkpoint")); return;}
    if (Active<0.) Active=S.Played;
    if (!ReplyShot && S.Relief.Ledger==2)
    {
        ReplyShot=true; FScreenshotRequest::RequestScreenshot(Out/TEXT("handover.png"),true,false,false,FIntRect(),true);
        return;
    }
    FRunInput I=Driver.Input(S,A,Dt);
    PC.SetControlRotation(FRotator(-7.,FMath::RadiansToDegrees(I.Yaw)-90.,0));
    const bool Move=I.Forward>.5;
    if (Move!=Held || (Move && !PC.IsInputKeyDown(EKeys::W))) {Held=Move;Key(EKeys::W,Move?IE_Pressed:IE_Released);}
    if (I.Raise!=Raised) {Raised=I.Raise;Key(EKeys::RightMouseButton,Raised?IE_Pressed:IE_Released);}
    if (I.UseHeld!=Using || (I.UseHeld && !PC.IsInputKeyDown(EKeys::E))) {Using=I.UseHeld;Key(EKeys::E,Using?IE_Pressed:IE_Released);}
    for(auto K:I.Actions) Tap(K==ERunAction::Light?EKeys::F:EKeys::E);
    if (!LedgerShot && S.Relief.Listen>2.) {LedgerShot=true;FScreenshotRequest::RequestScreenshot(Out/TEXT("hatch.png"),true,false,false,FIntRect(),true);}
    if (!BeamShot && S.Relief.Signal==2 && S.Relief.Beam>.4) {BeamShot=true;FScreenshotRequest::RequestScreenshot(Out/TEXT("signal.png"),true,false,false,FIntRect(),true);}
    if (Driver.Index!=Prev)
    {
        Prev=Driver.Index;Changed=Now;
        UE_LOG(LogTemp,Display,TEXT("ASH_RELIEF_ROUTE mark=%d play=%.2f pos=%.2f,%.2f,%.2f hp=%.1f signal=%d ledger=%d"),Prev,S.Played,A.X,A.Y,A.Z,S.Health,S.Relief.Signal,S.Relief.Ledger);
    }
}
#endif
