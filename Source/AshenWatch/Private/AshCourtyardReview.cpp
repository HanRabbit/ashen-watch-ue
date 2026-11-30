#include "AshCourtyardReview.h"
#include "AshReliefReview.h"
#include "AshStairCameraReview.h"
#include "AshFolioReview.h"
#include "AshShadeReview.h"
#include "AshPlayPawn.h"
#if !UE_BUILD_SHIPPING
#include "Algo/AllOf.h"
#include "AshFieldMixReview.h"
#include "AshCharactersCameraComponent.h"
#include "AshCharactersPresentationComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "DynamicRHI.h"
#include "ContentStreaming.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RHI.h"
#include "RenderUtils.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "UnrealClient.h"
namespace
{
struct FRun
{
    struct FGalleryView
    {
        FString Name;
        FVector Eye, Target;
        float Fov;
    };
    TArray<FGalleryView> Views;
    bool bGallery = false, bCookReview = false, bCookPressed = false;
    // This review mode records an entire playable route in a separate, fixed-step run.
    // The file readback stalls the renderer: timings from this mode are never benchmark data.
    bool bRouteFilm = false, bFilmRaise = false;
    int32 LampToggles = 0;
    int32 FilmFrame = 0, AisleStation = 0;
    double ChancelArrival = -1.;
    FString FilmIndex = TEXT("frame,game_s,leg,aisle_station,x_m,y_m,z_m,walk,sprint,door_open,view_target,lamp_on,lamp_raised,oil,eye_x_cm,eye_y_cm,eye_z_cm,eye_yaw,eye_pitch,eye_fov,boom_m\n");
    uint64 WarmStartFrame = 0, ProfileFrame = 0;
    FString StreamRows = TEXT("shot,frames_since_cut,pool_mib,over_budget_mib,wanting_resources,day_phase,phase_seconds\n");
    FString Dir, Rows = TEXT("leg,x_m,z_m,wall_ms,gpu_ms\n");
    int32 Leg = -2, Shot = 0, MenuStep = 0;
    bool bSprint = false, bWalk = false, bOpening = false, bCapture = false, bSaved = false,
         bRequested = false;
    double Start = 0., Last = 0., Since = 0., Entered = 0.;
    TWeakObjectPtr<ACameraActor> Camera;
    const FVector2D Points[6] = {{-.35, 8.5}, {.35, 13.6},   {2., 16.3},
                                 {7., 16.5},  {11.70, 16.5}, {14.65, 16.5}};
    void Key(APlayerController &PC, FKey K, EInputEvent E)
    {
        PC.InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), K, E,
                                       FPlatformTime::Cycles64()));
    }
    void Walk(APlayerController &PC, bool Move)
    {
        // AppKit can flush held keys on a physical device reconnect without pausing the
        // viewport. Reassert the real W key only if the controller lost it; never move the pawn here.
        if (bWalk != Move || (Move && !PC.IsInputKeyDown(EKeys::W)))
        {
            bWalk = Move;
            Key(PC, EKeys::W, Move ? IE_Pressed : IE_Released);
        }
    }
    float Var(const TCHAR *N)
    {
        auto *V = IConsoleManager::Get().FindConsoleVariable(N);
        return V ? V->GetFloat() : -1.f;
    }
    void End(APlayerController &PC, const FString &Note)
    {
        if (bFilmRaise) Key(PC, EKeys::RightMouseButton, IE_Released);
        if (bSprint)
            Key(PC, EKeys::LeftShift, IE_Released);
        Walk(PC, false);
        if (WarmStartFrame) FFileHelper::SaveStringToFile(StreamRows, *(Dir / TEXT("view-streaming.csv")));
        FFileHelper::SaveStringToFile(Rows, *(Dir / TEXT("frames.csv")));
        if (bRouteFilm)
            FFileHelper::SaveStringToFile(FilmIndex, *(Dir / TEXT("walk-film/index.csv")));
        FFileHelper::SaveStringToFile(Note, *(Dir / TEXT("result.txt")));
        UE_LOG(LogTemp, Display, TEXT("AshCourtyardReview: %s"), *Note);
        Leg = 99;
        FPlatformMisc::RequestExit(false);
    }
    #include "AshShowcaseTake.inl"
    void Tick(AAshPlayPawn &P, APlayerController &PC)
    {
        if (Leg == 99)
            return;
        UWorld *W = P.GetWorld();
        auto *View = W->GetGameViewport();
        if (!View || !View->Viewport)
            return;
        double T = FPlatformTime::Seconds();
        if (Start == 0.)
        {
            Start = Since = Last = T;
            // Recorded yaw comes from SetControlRotation. Ignore ambient desktop mouse deltas
            // during this isolated process; the normal movement/collision path is still used.
            if (FParse::Param(FCommandLine::Get(),TEXT("AshReviewRouteFilm"))) PC.SetIgnoreLookInput(true);
            bCapture = FParse::Param(FCommandLine::Get(), TEXT("AshReviewShots"));
            bGallery = FParse::Param(FCommandLine::Get(), TEXT("AshReviewGallery"));
            bRouteFilm = FParse::Param(FCommandLine::Get(), TEXT("AshReviewRouteFilm"));
            bCookReview = bGallery && FParse::Param(FCommandLine::Get(), TEXT("AshReviewCookMeal"));
            if (bRouteFilm)
                IFileManager::Get().MakeDirectory(*(Dir / TEXT("walk-film/frames")), true);
            bShowcaseTake = FParse::Param(FCommandLine::Get(), TEXT("AshShowcaseTake"));
            if (bShowcaseTake && !LoadTakes()) { End(PC,TEXT("FAIL showcase shot list")); return; }
            if (bGallery && !bShowcaseTake)
            {
                TArray<FString> Lines;
                FFileHelper::LoadFileToStringArray(Lines, *(Dir / TEXT("views.csv")));
                for (const FString &Line : Lines)
                {
                    if (Line.IsEmpty() || Line.StartsWith(TEXT("#")))
                        continue;
                    TArray<FString> V;
                    Line.ParseIntoArray(V, TEXT(","), false);
                    if (V.Num() != 8 || V[0].IsEmpty() ||
                        !Algo::AllOf(V[0], [](TCHAR C) { return FChar::IsAlnum(C) || C == '-'; }))
                    {
                        End(PC, TEXT("FAIL invalid gallery camera"));
                        return;
                    }
                    Views.Add({V[0],
                               FVector(FCString::Atod(*V[1]), FCString::Atod(*V[2]), FCString::Atod(*V[3])),
                               FVector(FCString::Atod(*V[4]), FCString::Atod(*V[5]), FCString::Atod(*V[6])),
                               FCString::Atof(*V[7])});
                }
                if (Views.IsEmpty())
                {
                    End(PC, TEXT("FAIL gallery cameras missing"));
                    return;
                }
            }
        }
        const double Wall = T - Last;
        Last = T;
        const auto &A = P.Pose();
        if (T - Start > (bRouteFilm ? 270. : bGallery ? 180. : 100.) || (Leg >= 0 && Leg < 6 && T - Since > (bRouteFilm ? 45. : 14.)))
        {
            End(PC, FString::Printf(TEXT("FAIL leg=%d pos=%.3f,%.3f %s"), Leg, A.X, A.Z, *P.Prompt()));
            return;
        }
        if (Leg == -2)
        {
            if (T - Start < 3.)
                return;
            Leg = -1;
            Since = T - .4;
        }
        if (Leg == -1)
        {
            // An AppKit mouse reconnect or hover can select a different menu row while
            // the shaders warm. Drive the actual selected row, not a one-shot blind Enter.
            if (P.MenuOpen())
            {
                if (T - Since < .35) return;
                Since = T;
                const FString Page = P.MenuPage();
                FKey Action = EKeys::Escape;
                if (Page == TEXT("Title") || (bGallery && Page == TEXT("Calibrate")))
                    Action = P.MenuIndex() == 0 ? EKeys::Enter : EKeys::Up;
                Key(PC, Action, IE_Pressed);
                Key(PC, Action, IE_Released);
                return;
            }
            if (T - Start < 6.)
                return;
            Leg = FParse::Param(FCommandLine::Get(),TEXT("AshReviewSamplingMenu")) ? 10 : bGallery ? 7 : FParse::Param(FCommandLine::Get(),TEXT("AshReviewStairs")) ? 8 : 0;
            Since = T;
            auto Sz = View->Viewport->GetSizeXY();
            FFileHelper::SaveStringToFile(
                FString::Printf(TEXT("viewport=%dx%d\nGI=%.0f\nreflections=%.0f\nHWRTCapable=%"
                                     "d\nprojectRayTracing=%.0f\nlumenHWRTSetting=%.0f\nLumenGIAllow=%."
                                     "0f\nLumenReflectionsAllow=%.0f\nVolumetricFog=%.0f\nShadowQuality=%."
                                     "0f\nAAQuality=%.0f\nScreenPercentage=%.1f\nVSync=%.0f\nAntiAliasingMethod=%.0f\n"
                                     "fogPixelSize=%.0f\nfogDepthSlices=%.0f\nfogHistoryMissSamples=%.0f\n"),
                                Sz.X, Sz.Y, Var(TEXT("r.DynamicGlobalIlluminationMethod")),
                                Var(TEXT("r.ReflectionMethod")), (int)GRHISupportsRayTracing,
                                Var(TEXT("r.RayTracing")), Var(TEXT("r.Lumen.HardwareRayTracing")),
                                Var(TEXT("r.Lumen.DiffuseIndirect.Allow")),
                                Var(TEXT("r.Lumen.Reflections.Allow")), Var(TEXT("r.VolumetricFog")),
                                Var(TEXT("sg.ShadowQuality")), Var(TEXT("sg.AntiAliasingQuality")),
                                Var(TEXT("r.ScreenPercentage")), Var(TEXT("r.VSync")), Var(TEXT("r.AntiAliasingMethod")),
                                Var(TEXT("r.VolumetricFog.GridPixelSize")), Var(TEXT("r.VolumetricFog.GridSizeZ")),
                                Var(TEXT("r.VolumetricFog.HistoryMissSupersampleCount"))),
                *(Dir / TEXT("renderer.txt")));
            FString Rt = FString::Printf(TEXT("runtimeHWRT=%d\nHWRTReflections=%.0f\nHWRTScreenProbes=%.0f\nHWRTRadianceCache=%.0f\nHWRTDirect=%.0f\nHWRTShadows=%.0f\n"),
                int(IsRayTracingEnabled(GMaxRHIShaderPlatform)),Var(TEXT("r.Lumen.Reflections.HardwareRayTracing")),
                Var(TEXT("r.Lumen.ScreenProbeGather.HardwareRayTracing")), Var(TEXT("r.Lumen.RadianceCache.HardwareRayTracing")),
                Var(TEXT("r.LumenScene.DirectLighting.HardwareRayTracing")), Var(TEXT("r.RayTracing.Shadows")));
            Rt += FString::Printf(TEXT("HWRTRadiosity=%.0f\nHWRTAO=%.0f\nnormalBiasCm=%.2f\n"),
                Var(TEXT("r.LumenScene.Radiosity.HardwareRayTracing")), Var(TEXT("r.Lumen.ScreenProbeGather.ShortRangeAO.HardwareRayTracing")),
                Var(TEXT("r.RayTracing.NormalBias")));
            Rt += FString::Printf(TEXT("pinnedLODs=%.0f\npoolMB=%.0f\n"),Var(TEXT("r.RayTracing.NumAlwaysResidentLODs")),Var(TEXT("r.RayTracing.ResidentGeometryMemoryPoolSizeInMB")));
            Rt += FString::Printf(TEXT("lumenGlobalHardware=%.0f\nshadowedChoirPolicy=%s\n"),
                Var(TEXT("r.Lumen.HardwareRayTracing")), PLATFORM_MAC ? TEXT("per-light; validate GPU pass") : TEXT("platform default"));
            Rt += FString::Printf(TEXT("supportsInline=%d\nsupportsRaygen=%d\n"),int(GRHISupportsInlineRayTracing),int(GRHISupportsRayTracingShaders));
            Rt += FString::Printf(TEXT("shortRangeAO=%.0f\nvisibilityBitmask=%.0f\nslices=%.0f\nsteps=%.0f\ndownsample=%.0f\nbentNormal=%.0f\nanisotropy=%.0f\n"),
                Var(TEXT("r.Lumen.ScreenProbeGather.ShortRangeAO")), Var(TEXT("r.Lumen.ScreenProbeGather.ShortRangeAO.HorizonSearch.VisibilityBitmask")),
                Var(TEXT("r.Lumen.ScreenProbeGather.ShortRangeAO.HorizonSearch.SliceCount")), Var(TEXT("r.Lumen.ScreenProbeGather.ShortRangeAO.HorizonSearch.StepsPerSlice")),
                Var(TEXT("r.Lumen.ScreenProbeGather.ShortRangeAO.DownsampleFactor")), Var(TEXT("r.Lumen.ScreenProbeGather.ShortRangeAO.BentNormal")), Var(TEXT("r.MaxAnisotropy")));
            FFileHelper::SaveStringToFile(Rt, *(Dir / TEXT("raytracing.txt")));
#if CSV_PROFILER
            if (FParse::Param(FCommandLine::Get(), TEXT("AshReviewMemory")))
            {
                FCsvProfiler::Get()->BeginCapture(160,Dir,TEXT("geometry-residency.csv"));
            }
#endif
            return;
        }
        if (bShowcaseTake) { FilmTake(P,PC); return; }
        if (bCookReview)
        {
            const auto& State = P.DayState();
            if (bCookPressed && State.Taken.Food && State.Inv.Meal == 1)
            {
                UE_LOG(LogTemp, Display, TEXT("ASH_REVIEW_MEAL cooked_by_input=1 inventory=1"));
                bCookReview = false;
            }
            else
            {
                if (T - Since > 6. || (!bCookPressed && (State.Taken.Food || State.Inv.Meal)))
                {
                    End(PC, FString::Printf(TEXT("FAIL cooking at %.2f,%.2f: %s"), A.X,A.Z,*P.Prompt()));
                    return;
                }
                const FVector ToPot(-245. - A.X * 100., 255. + A.Z * 100., -67.);
                PC.SetControlRotation(ToPot.Rotation());
                if (!bCookPressed && P.Prompt().Contains(TEXT("用储备食材做热食")))
                {
                    Key(PC, EKeys::E, IE_Pressed);
                    Key(PC, EKeys::E, IE_Released);
                    bCookPressed = true;
                }
                return;
            }
        }
        if (Leg == 10)
        {
            // Real key events through the controller. Never inject a quality cvar or call Select here.
            if (T-Since<.13) return;
            Since=T;
            auto Tap=[&](const FKey& K){ Key(PC,K,IE_Pressed); Key(PC,K,IE_Released); };
            if (MenuStep==0) Tap(EKeys::P);
            else if (MenuStep<=3 && P.MenuPage()==TEXT("Pause")) Tap(MenuStep==3 ? EKeys::Enter : EKeys::Down);
            else if (MenuStep>=4 && MenuStep<=8 && P.MenuPage()==TEXT("Settings")) Tap(EKeys::Down);
            else if ((MenuStep==9 || MenuStep==10) && P.MenuItem(P.MenuIndex()).StartsWith(TEXT("场景采样"))) Tap(EKeys::Right);
            else if (MenuStep==11 && P.MenuItem(P.MenuIndex()).Contains(TEXT("83%")) && FMath::IsNearlyEqual(Var(TEXT("r.ScreenPercentage")),83.f))
            {
                FScreenshotRequest::RequestScreenshot(Dir/TEXT("sampling-menu.png"),true,false,false,FIntRect(),true);
            }
            else if (MenuStep==12)
            {
                if (IFileManager::Get().FileSize(*(Dir/TEXT("sampling-menu.png")))<=0) return;
                Tap(EKeys::Escape);
            }
            else if (MenuStep==13 && P.MenuPage()==TEXT("Pause")) Tap(EKeys::Escape);
            else if (MenuStep==14 && !P.MenuOpen() && FMath::IsNearlyEqual(Var(TEXT("r.ScreenPercentage")),83.f))
            { End(PC,TEXT("PASS actual pause/settings keys switched scene sampling to 83% and resumed")); return; }
            else { End(PC,FString::Printf(TEXT("FAIL sampling menu phase %d page=%s selected=%s r.ScreenPercentage=%.2f"),MenuStep,*P.MenuPage(),*P.MenuItem(P.MenuIndex()),Var(TEXT("r.ScreenPercentage")))); return; }
            ++MenuStep;
            return;
        }
        if (Leg == 8)
        {
            const FString Result=AshStairCameraReview::Step(P, PC, Dir);
            if (!Result.IsEmpty()) End(PC, Result);
            return;
        }
        if (bRouteFilm && Leg >= 0 && Leg <= 6)
        {
            if (PC.GetViewTarget() != &P || P.MenuOpen() || FScreenshotRequest::IsScreenshotRequested())
            {
                End(PC, TEXT("FAIL player view, menu or pending film readback"));
                return;
            }
            const FString File = Dir / FString::Printf(TEXT("walk-film/frames/%05d.png"), FilmFrame);
            FScreenshotRequest::RequestScreenshot(File, true, false, false, FIntRect(), true);
            const auto* Follow=P.FindComponentByClass<UAshCharactersPresentationComponent>()->GetOverShoulderCamera();
            const FVector Eye=Follow->GetComponentLocation(); const FRotator Aim=Follow->GetComponentRotation();
            FilmIndex += FString::Printf(TEXT("%d,%.6f,%d,%d,%.4f,%.4f,%.4f,%d,%d,%d,pawn,%d,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.4f\n"),
                FilmFrame++, W->GetTimeSeconds(), Leg, AisleStation, A.X, A.Y, A.Z,
                int(bWalk), int(bSprint), int(P.DayState().Doors.ChapelFront),
                int(P.DayState().LanternOn), int(P.DayState().LanternRaised), P.DayState().LanternOil, Eye.X,Eye.Y,Eye.Z,Aim.Yaw,Aim.Pitch,Follow->FieldOfView,Follow->GetLastBoomDistanceM());
            // Record a normal raise in motion, plus a stationary lit / unlit / relit comparison
            // at the lectern. Use the same player actions as the interactive game, never edit Day.
            const double Dwell = ChancelArrival < 0. ? -1. : W->GetTimeSeconds() - ChancelArrival;
            const bool WantRaise = Leg == 3 || (Dwell >= 2.8 && Dwell < 4.3);
            if (WantRaise != bFilmRaise)
            {
                Key(PC,EKeys::RightMouseButton, WantRaise ? IE_Pressed : IE_Released);
                bFilmRaise = WantRaise;
            }
            if ((LampToggles == 0 && Dwell >= 1.0) || (LampToggles == 1 && Dwell >= 2.45))
            {
                Key(PC,EKeys::F,IE_Pressed); Key(PC,EKeys::F,IE_Released); ++LampToggles;
            }
        }
        if (Leg < 6)
        {
            Rows += FString::Printf(TEXT("%d,%.4f,%.4f,%.3f,%.3f\n"), Leg, A.X, A.Z, Wall * 1000.,
                                    FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()));
            if (bOpening)
            {
                Key(PC, EKeys::E, IE_Released);
                if (P.DayState().Doors.ChapelFront)
                {
                    bOpening = false;
                    ++Leg;
                    Since = T;
                }
                return;
            }
            const bool WantsSprint = Leg == 1 || Leg == 2;
            if (WantsSprint != bSprint)
            {
                bSprint = WantsSprint;
                Key(PC, EKeys::LeftShift, bSprint ? IE_Pressed : IE_Released);
            }
            FVector2D D = Points[Leg] - FVector2D(A.X, A.Z);
            if (D.Size() > .20)
            {
                PC.SetControlRotation(
                    FRotator(-3., FMath::RadiansToDegrees(FMath::Atan2(D.X, D.Y)) - 90., 0));
                Walk(PC, true);
                return;
            }
            if (Leg == 4)
            {
                Walk(PC, false);
                PC.SetControlRotation(FRotator(0, 0, 0));
                if (Entered == 0.)
                {
                    Entered = T;
                    return;
                }
                if (T - Entered < .3)
                    return;
                Key(PC, EKeys::E, IE_Pressed);
                bOpening = true;
                return;
            }
            ++Leg;
            Since = T;
            if (Leg < 6)
                return;
            Walk(PC, false);
            if (!bCapture)
            {
                End(PC, TEXT("PASS opened chapel door and crossed threshold on foot"));
                return;
            }
            // Keep the over-shoulder camera and HUD for the first screenshot.
            Since = T;
        }
        // Untimed: leave the chapel through the open door and stop in the actual
        // shoulder camera. This is independent of the fixed art review angles.
        if (Leg == 6 && bRouteFilm)
        {
            // The stone partition blocks a direct shot to the altar. Walk around its south opening,
            // then through the real centre aisle between the two banks of pews; no teleports.
            static const FVector2D Aisle[] = {{16.20,16.48}, {16.25,12.65}, {19.1,12.65},
                                               {19.12,16.45}, {26.42,16.45}, {27.65,15.50}};
            if (AisleStation < UE_ARRAY_COUNT(Aisle))
            {
                const FVector2D V = Aisle[AisleStation] - FVector2D(A.X,A.Z);
                if (V.Size() > .12)
                {
                    PC.SetControlRotation(FRotator(-2., FMath::RadiansToDegrees(FMath::Atan2(V.X,V.Y))-90., 0));
                    Walk(PC,true);
                }
                else
                {
                    Walk(PC,false);
                    ++AisleStation;
                }
                return;
            }
            Walk(PC,false);
            PC.SetControlRotation(FRotator(7.,19.5,0.));
            if (ChancelArrival < 0.) ChancelArrival = W->GetTimeSeconds();
            if (W->GetTimeSeconds() - ChancelArrival > 5.0)
                End(PC, TEXT("PASS continuous player camera to choir lectern via working chapel door and aisle"));
            return;
        }
        if (Leg == 6)
        {
            PC.SetControlRotation(FRotator(-3., 180., 0.));
            if (A.X > 8.2)
            {
                Walk(PC, true);
                return;
            }
            Walk(PC, false);
            ++Leg;
        }
        // Measurements stop at the threshold. Capture on the renderer's screenshot frame,
        // not during pawn tick: backbuffer ReadPixels between presents is black on Metal.
        const FVector Eyes[] = {{36, -1010, 168}, {155, -1163, 125}, {850, -1540, 168}, {-935, -2650, 175}};
        const FVector Looks[] = {
            {300, -1300, 112}, {298, -1300, 105}, {1325, -1650, 208}, {1580, -1530, 520}};
        const TCHAR *Names[] = {TEXT("follow"), TEXT("well"),  TEXT("coping"),
                                TEXT("chapel"), TEXT("court"), TEXT("relief"), TEXT("watchman-front"), TEXT("watchman-back")};
        if (!bSaved)
        {
            if (bGallery || Shot > 0)
            {
                if (!Camera.IsValid())
                {
                    if (auto *Hud = PC.GetHUD())
                        Hud->bShowHUD = false;
                    Camera = W->SpawnActor<ACameraActor>();
                    if (!Camera.IsValid())
                    {
                        End(PC, TEXT("FAIL camera"));
                        return;
                    }
                    PC.SetViewTarget(Camera.Get());
                }
                auto *C = Camera->GetCameraComponent();
                if (auto *Ch = P.FindComponentByClass<UAshCharactersPresentationComponent>())
                    if (auto *PlayerCam = Ch->GetOverShoulderCamera())
                        C->PostProcessSettings = PlayerCam->PostProcessSettings;
                FVector Eye, Look;
                if (bGallery)
                {
                    Eye = Views[Shot].Eye;
                    Look = Views[Shot].Target;
                    // Outfit portraits use centimetres relative to the live mesh's travel axis.
                    // Never move the pawn or alter the lighting just for a review camera.
                    if (Views[Shot].Name.StartsWith(TEXT("warden-")))
                    {
                        auto* Ch=P.FindComponentByClass<UAshCharactersPresentationComponent>();
                        const auto* Mesh=Ch ? Ch->GetWatchmanMeshComponent() : nullptr;
                        if (!Mesh || !Ch->UsesWarden()) { End(PC,TEXT("FAIL Veiled Warden not mounted")); return; }
                        const FRotator Body(0,Mesh->GetComponentRotation().Yaw-Ch->GetMeshForwardOffset(),0);
                        Eye=P.GetActorLocation()+Body.RotateVector(Eye);
                        Look=P.GetActorLocation()+Body.RotateVector(Look);
                    }
                }
                else if (Shot == 6 || Shot == 7)
                {
                    const FVector Foot=P.GetActorLocation(), Facing=P.GetActorForwardVector(), Right=P.GetActorRightVector();
                    Eye=Foot + Facing*(Shot == 6 ? 111. : -137.) + Right*(Shot == 6 ? 27. : 39.) + FVector(0,0,151.);
                    Look=Foot + FVector(0,0,149.);
                }
                else if (Shot == 5)
                {
                    Eye = FVector(1085, -1420, 185);
                    Look = FVector(1280, -1475, 220);
                    FString XYZ;
                    if (FParse::Value(FCommandLine::Get(), TEXT("AshReliefEye="), XYZ))
                        Eye.InitFromString(XYZ);
                    if (FParse::Value(FCommandLine::Get(), TEXT("AshReliefLook="), XYZ))
                        Look.InitFromString(XYZ);
                }
                else
                {
                    Eye = Eyes[Shot - 1];
                    Look = Looks[Shot - 1];
                }
                C->SetFieldOfView(bGallery ? Views[Shot].Fov : Shot >= 5 ? 45.f : Shot == 2 ? 56.f : 76.f);
                Camera->SetActorLocationAndRotation(Eye, (Look - Eye).Rotation());
            }
            Since = T;
            WarmStartFrame = GFrameCounter;
            bSaved = true;
            return;
        }
        // A gallery view is still a gameplay lens: its meter changes AFTER the cut. Copying
        // once at camera placement leaves a nave photo using the preceding courtyard's EV.
        if (bGallery && Camera.IsValid()) {
            FMinimalViewInfo Live; P.CalcCamera(0.f,Live);
            Camera->GetCameraComponent()->PostProcessSettings=Live.PostProcessSettings;
        }
        // Gallery timing excludes camera cuts, screenshots and readback stalls.
        if (bGallery && !bRequested && GFrameCounter-WarmStartFrame>=24 && T-Since<2.)
            Rows += FString::Printf(TEXT("%d,%.4f,%.4f,%.3f,%.3f\n"),Shot,Views[Shot].Eye.X*.01,-Views[Shot].Eye.Y*.01,
                                    Wall*1000.,FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()));
        if (T - Since < 2. || GFrameCounter - WarmStartFrame < 48)
            return;
        // Profile the settled gameplay view, not a synchronous screenshot readback.
        // Keep the camera still while Metal resolves its counters before taking the PNG.
        if (Shot == 2 && FParse::Param(FCommandLine::Get(), TEXT("AshReviewGPUProfile")))
        {
            if (!ProfileFrame) { ProfileFrame = GFrameCounter; PC.ConsoleCommand(TEXT("ProfileGPU"),true); }
            if (GFrameCounter - ProfileFrame < 8) return;
        }
        const FString File = Dir / ((bGallery ? Views[Shot].Name : FString(Names[Shot])) + TEXT(".png"));
        if (!bRequested)
        {
            auto& Streaming = IStreamingManager::Get().GetRenderAssetStreamingManager();
            StreamRows += FString::Printf(TEXT("%d,%llu,%.3f,%.3f,%d,%d,%.3f\n"),Shot,
                static_cast<unsigned long long>(GFrameCounter-WarmStartFrame),Streaming.GetPoolSize()/1048576.,
                Streaming.GetMemoryOverBudget()/1048576.,Streaming.GetNumWantingResources(),int(P.DayState().Phase),P.DayState().Clock);
            FScreenshotRequest::RequestScreenshot(File, true, false, false, FIntRect(), true);
            bRequested = true;
            return;
        }
        if (IFileManager::Get().FileSize(*File) <= 0)
        {
            if (T - Since > 8.)
                End(PC, TEXT("FAIL GPU screenshot"));
            return;
        }
        ++Shot;
        bSaved = bRequested = false;
        if (bGallery && Shot == Views.Num())
        {
            End(PC, TEXT("PASS captured gallery in new game"));
            return;
        }
        if (!bGallery && Shot == UE_ARRAY_COUNT(Names))
            End(PC, TEXT("PASS opened chapel door, crossed threshold on foot, captured 8 game viewports"));
    }
};
} // namespace
#endif
void AshCourtyardReview::Tick(AAshPlayPawn &Pawn, APlayerController &PC)
{
#if !UE_BUILD_SHIPPING
    // Only a standalone Development build and a throw-away profile can drive this opt-in route.
    static FRun Run;
    static const bool Active = []() {
        FString Profile;
        return FParse::Value(FCommandLine::Get(), TEXT("AshCineReview="), Run.Dir) &&
               FParse::Param(FCommandLine::Get(), TEXT("AshIsolatedTest")) &&
               FParse::Value(FCommandLine::Get(), TEXT("AshProfile="), Profile) &&
               FPaths::IsSamePath(Profile, Run.Dir / TEXT("profile"));
    }();
    if (Active && !GIsEditor && Pawn.GetWorld()->GetMapName().EndsWith(TEXT("ThreePlayable")))
    {
        static const bool bFolio = FParse::Param(FCommandLine::Get(), TEXT("AshReviewUI"));
        static const bool Shades=FParse::Param(FCommandLine::Get(),TEXT("AshReviewShades"))||FParse::Param(FCommandLine::Get(),TEXT("AshReviewBoard"))||FParse::Param(FCommandLine::Get(),TEXT("AshReviewLiveShades"));
        static const bool Relief = FParse::Param(FCommandLine::Get(),TEXT("AshReviewRelief"));
        static const bool bSound = FParse::Param(FCommandLine::Get(), TEXT("AshReviewSound"));
        if (bSound && !Pawn.MenuOpen()) AshFieldMixReview::Tick(*Pawn.GetWorld(), Run.Dir, false);
        if (Relief) AshReliefReview::Tick(Pawn,PC,Run.Dir);
        else if(Shades) FAshShadeReview::Tick(Pawn,PC,Run.Dir);
        else if (bFolio) AshFolioReview::Tick(Pawn, PC, Run.Dir);
        else Run.Tick(Pawn, PC);
        if (bSound && IsEngineExitRequested()) AshFieldMixReview::Tick(*Pawn.GetWorld(), Run.Dir, true);
    }
#endif
}
