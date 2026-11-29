#include "AshShadeReview.h"
#if !UE_BUILD_SHIPPING
#include "AshPlayPawn.h"
#include "AshTripoShade.h"
#include "AshCharactersPresentationComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "AshAtmosphereWorldSubsystem.h"
#include "AshAtmosphereDirector.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "UnrealClient.h"

// Called only in an isolated, non-editor Development process. The stage selects observation states;
// every skin, pose, light, particle and postprocess is the same one used in ordinary gameplay.
void FAshShadeReview::Tick(AAshPlayPawn &P, APlayerController &PC, const FString &Dir)
{
    static const bool Board = FParse::Param(FCommandLine::Get(), TEXT("AshReviewBoard"));
    static const bool GreyStudy=FParse::Param(FCommandLine::Get(),TEXT("AshReviewGreyFlight"));
    static const bool BlackStudy=FParse::Param(FCommandLine::Get(),TEXT("AshReviewBlackPatrol"));
    static int Step = 0, N = 0, Index = 0, Peak = 0;
    static TWeakObjectPtr<ACameraActor> Cine;
    static double Start = FPlatformTime::Seconds(), Next = Start + 2.;
    const double Now = FPlatformTime::Seconds();
    static FString Csv =
        TEXT("frame,grey_mode,black_mode,live_particles,silver_grade,soot_grade,grey_wrist_cm,black_wrist_cm,grey_L_toe_cm,grey_R_toe_cm\n");
    auto End = [&](const FString &Why) {
        FFileHelper::SaveStringToFile(Why, *(Dir / TEXT("result.txt")));
        Step = -1;
        FPlatformMisc::RequestExit(false);
    };
    if (Step < 0 || Now < Next)
        return;
    if (Now - Start > 160)
    {
        End(FString::Printf(TEXT("FAIL art stage %d frame %d prompt %s"), Step, N, *P.Prompt()));
        return;
    }
    auto Tap = [&](FKey K) {
        for (auto E : {IE_Pressed, IE_Released})
            PC.InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), K, E,
                                           FPlatformTime::Cycles64()));
    };
    auto Shot = [&](FString Name) {
        FScreenshotRequest::RequestScreenshot(Dir / (Name + TEXT(".png")), true, false, false, FIntRect(), true);
    };
    if (Step == 0)
    {
        if (P.MenuPage() != TEXT("Title"))
            return;
        if (P.MenuIndex() != 0)
        {
            Tap(EKeys::Up);
            Next = Now + .25;
            return;
        }
        Tap(EKeys::Enter);
        Step++;
        Next = Now + .5;
        return;
    }
    if (Step == 1)
    {
        if (P.MenuOpen())
            return;
        Step++;
        Next = Now + 1.;
        return;
    }
    if (Board)
    {
        if (Step == 2)
        {
            if (!P.Prompt().Contains(TEXT("任务板")))
            {
                End(TEXT("FAIL wrong wall target: ") + P.Prompt());
                return;
            }
            Tap(EKeys::E);
            Step++;
            Next = Now + .7;
            return;
        }
        if (Step == 3)
        {
            if (!P.Day.BoardOpen)
            {
                End(TEXT("FAIL E did not open the board"));
                return;
            }
            Shot(TEXT("duty-order"));
            Step++;
            return;
        }
        if (Step == 4)
        {
            if (IFileManager::Get().FileSize(*(Dir / TEXT("duty-order.png"))) <= 0)
                return;
            Tap(EKeys::Q);
            Step++;
            Next = Now + .5;
            return;
        }
        End(!P.Day.BoardOpen && P.Day.BoardRead ? TEXT("PASS read and closed in the packaged HUD")
                                                : TEXT("FAIL board close"));
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("AshReviewLiveShades")))
    {
        using M = Ashen::EGhostMode;
        static bool Held = false, SawWarn = false, SawRepel = false;
        static int LiveFrame = 0;
        if (Step == 2)
        {
            if (P.Day.Phase != Ashen::EDayPhase::Dusk)
            {
                End(TEXT("FAIL expected a normal dusk profile"));
                return;
            }
            // Skip only the 90-second wait. Natural phase transition, spawn, perception,
            // pursuit, strike permit, lighting, damage and RMB response all remain live.
            P.Day.Clock = Ashen::DuskLength - .20;
            PC.SetIgnoreLookInput(true);
            Step++;
        }
        if (P.Day.Phase != Ashen::EDayPhase::Night)
            return;
        if (FParse::Param(FCommandLine::Get(), TEXT("AshReviewCellarStrike")))
        {
            // Only the initial dusk save places the listener. Let the black shade
            // acquire its own permit and hit a stationary, unguarded player.
            static bool bWarn = false;
            static double HitAt = 0.;
            for (const auto& G : P.Ghosts.Ghosts)
            {
                if (G.Kind != Ashen::EGhostKind::Wraith) continue;
                bWarn |= G.Mode == M::Windup;
                if (bWarn && G.Mode == M::Recover && P.Day.Health < 100. && !HitAt) HitAt = Now;
            }
            if (HitAt && Now - HitAt > 1.35) End(TEXT("PASS cellar windup, live wraith strike and player hurt"));
            else if (++LiveFrame > 30*30) End(TEXT("FAIL no live cellar strike"));
            return;
        }
        // Natural AI and actual input: retreat during the first warning. The unlocked
        // follow step must be visible before Recover ends without awarding a second hit.
        if (FParse::Param(FCommandLine::Get(),TEXT("AshReviewEvade")))
        {
            static bool Retreat=false, Entered=false, Released=false; static double HP=0., Travel=0.;
            static FVector2D Contact=FVector2D::ZeroVector;
            const auto Key=[&](EInputEvent E){PC.InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),EKeys::S,E,FPlatformTime::Cycles64()));};
            for(const auto& G:P.Ghosts.Ghosts) if(G.Kind==Ashen::EGhostKind::Grey)
            {
                if(!Retreat && G.Mode==M::Windup && G.T>.16){HP=P.Day.Health; Key(IE_Pressed); Retreat=true;}
                if(Retreat && G.Mode==M::Recover)
                {
                    if(!Entered){Contact=FVector2D(G.X,G.Z);Entered=true; Shot(TEXT("miss"));}
                    Travel=FMath::Max(Travel,FVector2D::Distance(Contact,FVector2D(G.X,G.Z)));
                    if(!Released && G.T>.58){Key(IE_Released);Released=true;}
                    if(G.T>1.20 && Travel>.27 && P.Day.Health==HP){
                        if(IFileManager::Get().FileSize(*(Dir/TEXT("follow.png")))>0)
                            End(FString::Printf(TEXT("PASS live dodged strike, %.2fm of recovery travel, hp %.0f unchanged"),Travel,HP));
                        else if(!FScreenshotRequest::IsScreenshotRequested()) Shot(TEXT("follow"));
                    }
                }
            }
            if(++LiveFrame>30*30){if(Retreat && !Released) Key(IE_Released); End(FString::Printf(TEXT("FAIL miss study: retreat=%d recover=%d travel=%.2f HP=%.0f/%.0f"),Retreat,Entered,Travel,P.Day.Health,HP));}
            return;
        }
        auto Mouse = [&](EInputEvent E) {
            PC.InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0),
                                           EKeys::RightMouseButton, E, FPlatformTime::Cycles64()));
        };
        for (const auto &G : P.Ghosts.Ghosts)
            if (G.Kind == Ashen::EGhostKind::Grey)
            {
                if (G.Mode == M::Windup && G.T > .15 && !SawWarn)
                {
                    Shot(TEXT("live-warning"));
                    SawWarn = true;
                }
                if (G.Mode == M::Windup && G.T > .68 && !Held)
                {
                    Mouse(IE_Pressed);
                    Held = true;
                }
                if (G.Mode == M::Recoil && G.LightT > .24 && P.Day.LanternRaised && !SawRepel)
                {
                    Shot(TEXT("live-repel"));
                    SawRepel = true;
                }
            }
        if (SawRepel && !FScreenshotRequest::IsScreenshotRequested() &&
            IFileManager::Get().FileSize(*(Dir / TEXT("live-repel.png"))) > 0)
        {
            Mouse(IE_Released);
            End(TEXT("PASS natural dusk-to-night, AI windup and real raised-lantern recoil"));
        }
        else if (++LiveFrame > 30 * 30)
        {
            if (Held)
                Mouse(IE_Released);
            End(FString::Printf(TEXT("FAIL live: warn=%d repel=%d"), SawWarn, SawRepel));
        }
        return;
    }
    // One uninterrupted loop on the same mesh, animation instance, grip and lantern as play.
    // The separate development camera is the only override. Use the courtyard daylight so
    // both soles and the unlit side of the cloak can be read, not an exposure boost in post.
    static const bool Vigil=FParse::Param(FCommandLine::Get(),TEXT("AshReviewWardenRest"));
    if (Vigil)
    {
        if (Step==2)
        {
            P.Day.Phase=Ashen::EDayPhase::Day; P.Day.Clock=170; P.Day.bExternalPause=true;
            P.Walker.X=-.44; P.Walker.Z=9.50; P.Walker.Y=0; P.Previous=P.Walker;
            P.Yaw=0; PC.SetControlRotation(FRotator(0,-90,0)); PC.SetIgnoreLookInput(true);
            P.Day.HasLantern=P.Day.LanternOn=true; P.Day.LanternOil=60;
            Cine=P.GetWorld()->SpawnActor<ACameraActor>();
            if (!Cine.IsValid()){End(TEXT("FAIL vigil camera"));return;}
            if (auto* HUD=PC.GetHUD()) HUD->bShowHUD=false;
            PC.SetViewTarget(Cine.Get()); IFileManager::Get().MakeDirectory(*(Dir/TEXT("film")),true);
            Csv=TEXT("time,hips_x,hips_y,hips_z,head_yaw,left_ankle_z,right_ankle_z,right_wrist_z\n");
            ++Step;
        }
        const auto* Ch=P.FindComponentByClass<UAshCharactersPresentationComponent>();
        const auto* Skin=Ch?Ch->GetWatchmanMeshComponent():nullptr;
        if (!Skin || !Ch->UsesWarden()){End(TEXT("FAIL Warden mesh"));return;}
        const FRotator Body(0,Skin->GetComponentRotation().Yaw-Ch->GetMeshForwardOffset(),0);
        const FVector Feet=P.GetActorLocation();
        const FVector Eye=Feet+Body.RotateVector(FVector(283,108,119)), Look=Feet+FVector(0,0,91);
        Cine->SetActorLocationAndRotation(Eye,(Look-Eye).Rotation()); Cine->GetCameraComponent()->SetFieldOfView(64);
        FMinimalViewInfo Real; P.CalcCamera(1/30.f,Real); Cine->GetCameraComponent()->PostProcessSettings=Real.PostProcessSettings;
        if (N>=45 && (N-45)%2==0 && Index<181)
        {
            Shot(FString::Printf(TEXT("film/%04d"),Index));
            const auto Hip=Skin->GetSocketLocation(TEXT("Hips"));
            Csv+=FString::Printf(TEXT("%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f\n"),Index/15.,Hip.X,Hip.Y,Hip.Z,
                Skin->GetSocketRotation(TEXT("Head")).Yaw,Skin->GetSocketLocation(TEXT("LeftFoot")).Z,
                Skin->GetSocketLocation(TEXT("RightFoot")).Z,Skin->GetSocketLocation(TEXT("RightHand")).Z);
            ++Index;
        }
        ++N;
        if (Index==181 && IFileManager::Get().FileSize(*(Dir/TEXT("film/0180.png")))>0)
        {
            FFileHelper::SaveStringToFile(Csv,*(Dir/TEXT("poses.csv"))); End(TEXT("PASS captured uninterrupted live Warden vigil"));
        }
        return;
    }
    if (Step == 2)
    {
        P.Day.Phase = Ashen::EDayPhase::Night;
        P.Day.Clock = 55;
        P.Day.Hearth.Burn = 120;
        P.Day.bExternalPause = true;
        P.Walker.X = -.44;
        P.Walker.Z = 9.50;
        P.Walker.Y = 0;
        P.Previous = P.Walker;
        P.Yaw = 0;
        PC.SetControlRotation(FRotator(0, -90, 0));
        PC.SetIgnoreLookInput(true);
        P.Day.HasLantern = P.Day.LanternOn = true;
        P.Day.LanternOil = 60;
        P.Ghosts.Ghosts.SetNum(2);
        Cine = P.GetWorld()->SpawnActor<ACameraActor>();
        if (!Cine.IsValid())
        {
            End(TEXT("FAIL camera"));
            return;
        }
        if (auto *H = PC.GetHUD())
            H->bShowHUD = false;
        PC.SetViewTarget(Cine.Get());
        IFileManager::Get().MakeDirectory(*(Dir / TEXT("film")), true);
        Step++;
    }
    using M = Ashen::EGhostMode;
    const float T = FMath::Max(0.f, (N - 45) / 30.f);
    // Staggered individual skill beats (one attack at a time, as in the live permit system).
    for (int I = 0; I < 2; ++I)
    {
        auto &G = P.Ghosts.Ghosts[I];
        const float Local = T - (I ? 1.52f : 0);
        G.Kind = I ? Ashen::EGhostKind::Wraith : Ashen::EGhostKind::Grey;
        G.Floor = Ashen::EFloor::F1;
        G.X = (I ? 1.1 : -1.08) + .31 * FMath::Sin(T * 1.24 + I);
        G.Z = 15.3 - FMath::Clamp(T, 0.f, 2.4f) * .53 + I * .36;
        G.Y = 0;
        G.Yaw = PI + (I ? -.45f : .40f) + .88f * (1.f - FMath::SmoothStep(.75f, 1.68f, T));
        G.Mode = M::Patrol;
        G.T = T;
        if (T > 1.05)
        {
            G.Mode = M::Chase;
            G.T = T - 1.05f;
        }
        if (Local > 2.1)
        {
            G.Mode = M::Windup;
            G.T = Local - 2.1;
        }
        const double Strike = 2.1 + (I ? Ashen::GetGhostConfig().Wraith : Ashen::GetGhostConfig().Grey).Windup;
        if (Local > Strike)
        {
            G.Mode = M::Recover;
            G.T = Local - Strike;
        }
        if (Local > Strike + .65)
        {
            G.Mode = M::Recoil;
            G.T = Local - Strike - .65;
        }
        if (T > 6.5)
        {
            G.Mode = M::Dissolve;
            G.T = T - 6.5;
        }
    }
    if (GreyStudy)
    {
        // Isolated full-rate study of a travelling silhouette; one actor and no gameplay changes.
        auto& G=P.Ghosts.Ghosts[0];
        const float Sail=FMath::SmoothStep(0.f,2.85f,T), Withdraw=FMath::SmoothStep(5.55f,6.74f,T);
        G.X=-1.65+2.8*Sail+.52*Withdraw; G.Z=15.60-.70*Sail+.66*Withdraw;
        G.Yaw=PI*.56f+PI*.48f*FMath::SmoothStep(.9f,1.85f,T)-.22f*Withdraw;
        const float CastAt=3.28f, ReleasedAt=CastAt+Ashen::GetGhostConfig().Grey.Windup;
        G.Mode=M::Patrol;G.T=T;
        if(T>2.85f){G.Mode=M::Alert;G.T=T-2.85f;}
        if(T>CastAt){G.Mode=M::Windup;G.T=T-CastAt;}
        if(T>ReleasedAt){G.Mode=M::Recover;G.T=T-ReleasedAt;}
        if(T>5.32f){G.Mode=M::Recoil;G.T=T-5.32f;}
        if(T>5.9f){G.Mode=M::Flee;G.T=T-5.9f;}
        if(T>6.8f){G.Mode=M::Patrol;G.T=T-6.8f;}
        P.Ghosts.Ghosts[1].Mode=M::Gone;
    }
    if (BlackStudy)
    {
        auto& G=P.Ghosts.Ghosts[1];
        const float First=FMath::SmoothStep(0.f,2.45f,T), Turn=FMath::SmoothStep(2.18f,3.16f,T);
        const float Approach=FMath::SmoothStep(2.61f,4.33f,T),Back=FMath::SmoothStep(6.92f,7.9f,T);
        G.X=-1.95+2.45*First+.12*Approach+.13*Back;
        G.Z=15.65-.64*First-1.05*Approach+.40*Back;
        G.Yaw=PI*(.57+.41*Turn); G.Mode=M::Patrol; G.T=T;
        const float CastAt=4.35f,ReleasedAt=CastAt+Ashen::GetGhostConfig().Wraith.Windup;
        if(T>CastAt){G.Mode=M::Windup;G.T=T-CastAt;}
        if(T>ReleasedAt){G.Mode=M::Recover;G.T=T-ReleasedAt;}
        if(T>ReleasedAt+.78f){G.Mode=M::Recoil;G.T=T-ReleasedAt-.78f;}
        if(T>6.92f){G.Mode=M::Flee;G.T=T-6.92f;}
        P.Ghosts.Ghosts[0].Mode=M::Gone;
    }
    // Unlike the lantern study, let the entire strike play out. Hold the sim root still
    // through recovery to expose a static pose even if actual pursuit would mask it.
    static const bool FullRecover=FParse::Param(FCommandLine::Get(),TEXT("AshReviewFullRecover"));
    if (FullRecover && (GreyStudy || BlackStudy))
    {
        auto& G=P.Ghosts.Ghosts[BlackStudy?1:0];
        const auto& Cfg=BlackStudy?Ashen::GetGhostConfig().Wraith:Ashen::GetGhostConfig().Grey;
        const float Walk=FMath::SmoothStep(0.f,1.5f,T), CastAt=1.85f;
        G.X=-.65+1.0*Walk; G.Z=15.65-.62*Walk; G.Yaw=PI*(.79+.16*Walk);
        const double Contact=CastAt+Cfg.Windup, Exit=Contact+Cfg.Recover;
        G.bWaiting=T>=Exit && T<Exit+1.0;
        if(T<CastAt){G.Mode=M::Patrol;G.T=T;}
        else if(T<Contact){G.Mode=M::Windup;G.T=T-CastAt;}
        else if(T<Exit){G.Mode=M::Recover;G.T=T-Contact;}
        else {G.Mode=M::Chase;G.T=T-Exit;G.Z-=.84*FMath::SmoothStep(0.,1.1,T-Exit-1.);}
    }
    P.Day.LanternRaised = !FullRecover && T > 5.6 && T < 6.5;
    auto *C = Cine->GetCameraComponent();
    // Keep the lifted cowl AND the flags below both feet in the isolated review frame.
    const FVector Eye(25, -1015, 156), Look(-8, -1460, 130);
    static const bool Hands=GreyStudy && FParse::Param(FCommandLine::Get(),TEXT("AshReviewGreyHands"));
    // This framing is only the capture camera. Offset toward the striking shoulder to
    // see the wrist clear the cloth in depth, and follow the moving ghost, not the palm.
    const auto &Hero=P.Ghosts.Ghosts[0];
    const FVector Centre(100*Hero.X,-100*Hero.Z,184);
    const FVector FilmEye=Hands ? Centre+FVector(-143,204,6) : GreyStudy?FVector(-90,-1060,140):Eye;
    const FVector FilmLook=Hands ? Centre+FVector(0,9,0) : GreyStudy?FVector(1,-1478,141):Look;
    if (BlackStudy || (GreyStudy && FullRecover))
    {
        const auto& G=P.Ghosts.Ghosts[BlackStudy?1:0]; const FVector Target(100*G.X,-100*G.Z,BlackStudy?86:145);
        const FVector Track=Target+(BlackStudy?FVector(-164,321,26):FVector(127,372,10));
        Cine->SetActorLocationAndRotation(Track,(Target-Track).Rotation()); C->SetFieldOfView(59);
    }
    else
    {
        Cine->SetActorLocationAndRotation(FilmEye,(FilmLook-FilmEye).Rotation()); C->SetFieldOfView(Hands?48:GreyStudy?66:73);
    }
    FMinimalViewInfo Real;
    P.CalcCamera(1 / 30.f, Real);
    C->PostProcessSettings = Real.PostProcessSettings;
    if (N >= 45 && (N - 45) % ((GreyStudy || BlackStudy) ? 1 : 2) == 0)
    {
        Shot(FString::Printf(TEXT("film/%04d"), Index));
        auto *D = UAshAtmosphereFunctionLibrary::GetAshAtmosphereDirector(&P);
        int Part = D && D->GetVfxComponent() ? D->GetVfxComponent()->GetShadeParticleCount() : 0;
        Peak = FMath::Max(Peak, Part);
        FVector Wr[2] = {};
        double ToeL=-1.,ToeR=-1.;
        TInlineComponentArray<UAshTripoShade *> Skins(&P);
        for (auto *Skin : Skins)
        {
            FVector L, R;
            if (!Skin->IsDarkShade() && Skin->IsVisible())
            {
                const double FloorZ=100.*P.Ghosts.Ghosts[0].Y;
                ToeL=Skin->GetSocketLocation(TEXT("L_ToeBase")).Z-FloorZ;
                ToeR=Skin->GetSocketLocation(TEXT("R_ToeBase")).Z-FloorZ;
            }
            if (Skin->HandAnchors(L, R))
                Wr[Skin->IsDarkShade() ? 1 : 0] =
                    Skin->GetComponentTransform().InverseTransformPositionNoScale(Skin->IsDarkShade() ? L : R);
        }
        Csv += FString::Printf(TEXT("%d,%d,%d,%d,%.3f,%.3f,\"%s\",\"%s\",%.2f,%.2f\n"), Index, int(P.Ghosts.Ghosts[0].Mode),
                               int(P.Ghosts.Ghosts[1].Mode), Part, P.SpectralSilver, P.SpectralSoot,
                               *Wr[0].ToCompactString(), *Wr[1].ToCompactString(),ToeL,ToeR);
        ++Index;
    }
    if (++N > 45 + 30 * 8 + ((GreyStudy || BlackStudy) ? 0 : 1))
    {
        FFileHelper::SaveStringToFile(Csv, *(Dir / TEXT("poses.csv")));
        End(Peak > 10 && Peak <= 224 ? TEXT("PASS staged live Tripo poses and bounded live particles")
                                     : FString::Printf(TEXT("FAIL particle count %d"), Peak));
    }
}
#endif
