#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "AshPlayMode.h"
#include "AshCourtDressing.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "AshPlayPawn.h"
#include "AshFilmComponent.h"
#include "AshAtmosphereDirector.h"
#include "Components/RectLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "AshCharactersPresentationComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Misc/ConfigCacheIni.h"
#include "Editor.h"
#include "Engine/GameViewportClient.h"
#include "ImageUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "UnrealClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameModeBase.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"

namespace
{
// Send keys to the real controller, not directly to StepWalk or Interact. Progress is gated
// by the pawn's simulated position rather than a sleep derived from host frame rate.
class FAshPlayInput : public IAutomationLatentCommand
{
public:
    explicit FAshPlayInput(FAutomationTestBase* InTest) : Test(InTest) {}
    bool Update() override
    {
        if (!Start) Start=FPlatformTime::Seconds();
        auto* World = GEditor->PlayWorld.Get();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        auto* Pawn = PC ? Cast<AAshPlayPawn>(PC->GetPawn()) : nullptr;
        if (FPlatformTime::Seconds()-Start > 100.)
        {
            Test->AddError(FString::Printf(TEXT("PIE input timeout at phase %d, pawn=%s prompt=%s"),Phase,*GetNameSafe(Pawn),Pawn?*Pawn->Prompt():TEXT("-"))); return true;
        }
        if (!Pawn) return false;
        auto Key = [&](const FKey& K, EInputEvent E){ PC->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0),K,E,FPlatformTime::Cycles64())); };
        auto Face = [&](double X,double Z){
            PC->SetControlRotation(FRotator(0, FMath::RadiansToDegrees(FMath::Atan2(X-Pawn->Pose().X,Z-Pawn->Pose().Z))-90.,0));
        };
        auto Near = [&](double X,double Z){ return FMath::Square(X-Pawn->Pose().X)+FMath::Square(Z-Pawn->Pose().Z)<.16*.16; };
        auto Capture = [&](const TCHAR* Arg){
            FString Path;
            if (!FParse::Value(FCommandLine::Get(), Arg, Path)) return;
            auto* Client=World->GetGameViewport(); auto* V=Client?Client->Viewport:nullptr;
            TArray<FColor> Pixels; TArray64<uint8> Png;
            if (V && V->ReadPixels(Pixels)) {
                const FIntPoint Size=V->GetSizeXY(); for (auto& Pixel : Pixels) Pixel.A=255;
                FImageUtils::PNGCompressImageArray(Size.X,Size.Y,Pixels,Png);
            }
            Test->TestTrue(TEXT("Saved real PIE viewport"), !Png.IsEmpty() && FFileHelper::SaveArrayToFile(Png,*Path));
        };
        auto CheckDaylight = [&](bool bWindow, bool bThreshold) {
            TActorIterator<AAshAtmosphereDirector> It(World);
            if (!Test->TestTrue(TEXT("Daylight director present"), bool(It))) return;
            TInlineComponentArray<URectLightComponent*> Lights(*It);
            int Checked = 0;
            for (const auto* Light : Lights) {
                const FString Name = Light->GetName();
                if (Name != TEXT("GateCourtyardQuarries") && Name != TEXT("GateRearQuarries") && Name != TEXT("GateOpenThreshold")) continue;
                bool Expected = Name == TEXT("GateOpenThreshold") ? bThreshold : bWindow;
                Test->TestEqual(*FString::Printf(TEXT("%s follows real door and sky phase"), *Name),
                    Light->IsVisible() && Light->Intensity > .05f, Expected); ++Checked;
            }
            Test->TestEqual(TEXT("Two window apertures and one articulated threshold"), Checked, 3);
            TInlineComponentArray<UStaticMeshComponent*> Meshes(*It); int VisibleAir=0, AllAir=0;
            for (const auto* Mesh : Meshes) {
                const auto* Mat=Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0));
                if (!Mat || !Mat->Parent || Mat->Parent->GetFName()!=TEXT("M_AW_ApertureAir")) continue;
                ++AllAir;
                float Density=0;
                if (Mesh->IsVisible() && Mat->GetScalarParameterValue(FMaterialParameterInfo(TEXT("AirDensity")),Density) && Density>0) ++VisibleAir;
            }
            Test->TestEqual(TEXT("Two panes, doorway, clerestory and cellar stair media"), AllAir, 5);
            Test->TestEqual(TEXT("Live scattering pockets follow window and threshold"), VisibleAir, (bWindow?4:0)+(bThreshold?1:0));
        };
        if (Phase == -3)
        {
            if (World->GetTimeSeconds() < 1.0) return false;
            Test->TestEqual(TEXT("fresh profile opens title"), Pawn->MenuPage(), FString(TEXT("Title")));
            Capture(TEXT("AshTitleScreenshot="));
            Key(EKeys::Enter, IE_Pressed); Phase=-2; return false;
        }
        if (Phase == -2)
        {
            if (Pawn->MenuPage() != TEXT("Calibrate")) return false;
            Key(EKeys::Enter, IE_Released); Phase=-1; return false;
        }
        if (Phase == -1)
        {
            Capture(TEXT("AshCalibrateScreenshot="));
            Key(EKeys::Enter, IE_Pressed); StartPlay=World->GetTimeSeconds(); Phase=0; return false;
        }
        if (Phase==0)
        {
            if (World->GetTimeSeconds() - StartPlay < 1.5 || Pawn->MenuOpen()) return false;
            Key(EKeys::Enter, IE_Released);
            FVector Eye; FRotator Facing; PC->GetPlayerViewPoint(Eye,Facing);
            auto* Ch = Pawn->FindComponentByClass<UAshCharactersPresentationComponent>();
            auto* Leader = Ch ? Ch->GetWatchmanMeshComponent() : nullptr;
            auto* Body = Ch ? Ch->GetRenderedWatchmanMesh() : nullptr;
            if (Body) Test->AddInfo(FString::Printf(TEXT("Spawn framing: eye %s rot %s, pawn %s, mesh %s (extent %s), control %s"), *Eye.ToString(), *Facing.ToString(), *Pawn->GetActorLocation().ToString(), *Body->Bounds.Origin.ToString(), *Body->Bounds.BoxExtent.ToString(), *PC->GetControlRotation().ToString()));
            Test->TestTrue(TEXT("Original hunter pose leader present"), Leader && Leader->GetSkeletalMeshAsset());
            Test->TestTrue(TEXT("Visible animated hunter is human-sized, not a scaled reference pose"), Body && Body->Bounds.BoxExtent.Z * 2 > 120 && Body->Bounds.BoxExtent.Z * 2 < 240);
            if (Leader && Body != Leader)
            {
                const FBox Visible = Body ? Body->Bounds.GetBox() : FBox(ForceInit);
                const auto& Joints = Leader->GetComponentSpaceTransforms();
                FBox Evaluated(ForceInit);
                for (const FTransform& T : Joints) Evaluated += Leader->GetComponentTransform().TransformPosition(T.GetTranslation());
                Test->TestTrue(TEXT("Visible culling bounds cover the actual human-size animated leader joints"),
                    Visible.IsValid && Evaluated.IsValid && Evaluated.GetSize().Z > 110. && Evaluated.GetSize().Z < 230.
                    && Visible.ExpandBy(3.).IsInsideOrOn(Evaluated.Min) && Visible.ExpandBy(3.).IsInsideOrOn(Evaluated.Max));
            }
            const FVector Look = Facing.Vector();
            Test->TestTrue(TEXT("Spawn camera looks into the gatehouse along sim north"), Look.Y < -.8 && Eye.Y > Pawn->GetActorLocation().Y);
            Test->TestNotNull(TEXT("Playable camera film component"),Pawn->FindComponentByClass<UAshFilmComponent>());
            const auto* Boxes=AshCourtDressingPlayerBoxes(Pawn);
            int Seated=0;
            for (TActorIterator<AStaticMeshActor> It(World);It;++It) {
                for (const auto* Name : {TEXT("CellarStillage"),TEXT("LinenAumbry"),TEXT("OssuaryBay"),TEXT("QuireStalls"),TEXT("ChoirTriptych")}) {
                    if (!It->ActorHasTag(FName(Name))) continue;
                    const auto* C=It->GetStaticMeshComponent();
                    if (!Test->TestTrue(Name,C && C->IsVisible() && C->GetStaticMesh() && C->GetStaticMesh()->GetNumTriangles(0)>50000)) continue;
                    const auto B=C->Bounds.GetBox(); bool Matches=false;
                    if (Boxes) for(const auto& Box:*Boxes) Matches |= FMath::IsNearlyEqual(Box.X0*100.,B.Min.X,.1) &&
                        FMath::IsNearlyEqual(Box.Z1*-100.,B.Min.Y,.1) && FMath::IsNearlyEqual(Box.Y0*100.,B.Min.Z,.1) &&
                        FMath::IsNearlyEqual(Box.X1*100.,B.Max.X,.1) && FMath::IsNearlyEqual(Box.Z0*-100.,B.Max.Y,.1) &&
                        FMath::IsNearlyEqual(Box.H*100.,B.Max.Z,.1);
                    Test->TestTrue(TEXT("collision matches nonempty rendered bounds"),Matches && B.GetSize().GetMin()>20.);
                    ++Seated;
                }
            }
            Test->TestEqual(TEXT("Five separately mounted vigil interiors"),Seated,5);
            CheckDaylight(true,false);
            Capture(TEXT("AshPlayScreenshot="));
            Test->TestTrue(TEXT("Per-map playable game mode"), World->GetAuthGameMode()->IsA<AAshPlayMode>());
            Test->TestTrue(TEXT("Possessed pawn is also the view target"), PC->GetViewTarget()==Pawn);
            Test->TestTrue(TEXT("Gatehouse spawn"),FMath::IsNearlyEqual(Pawn->Pose().Z,-5.5,1.e-6));
            for (TActorIterator<AActor> It(World);It;++It) if (It->ActorHasTag(TEXT("AW_Prop_pickLantern"))) Pickup=*It;
            Test->TestTrue(TEXT("Pickup visible before interaction"),Pickup.IsValid() && !Pickup->IsHidden());
            PC->SetControlRotation(FRotator(0,-90,0));
            Key(EKeys::D,IE_Pressed); Phase=1;
        }
        else if (Phase==1 && Pawn->Pose().X >= .88)
        {
            Key(EKeys::D,IE_Released);
            // Face the actual pickup using the same controller aim as the mouse, not a sim teleport.
            const auto& Pos = Pawn->Pose();
            const double Aim = FMath::RadiansToDegrees(FMath::Atan2(1.8-Pos.X,-6.3-Pos.Z))-90.;
            PC->SetControlRotation(FRotator(0,Aim,0));
            Test->TestTrue(TEXT("WASD changed logical position"),Pawn->Pose().X > .6);
            Phase=4;
        }
        else if (Phase==4 && Pawn->Prompt()==TEXT("拾取提灯")) { Key(EKeys::E,IE_Pressed); Phase=2; }
        else if (Phase==2 && Pawn->DayState().HasLantern)
        {
            Key(EKeys::E,IE_Released);
            Test->TestTrue(TEXT("Pickup hidden after collecting it"),Pickup.IsValid() && Pickup->IsHidden());
            Test->TestTrue(TEXT("Original pickup lights the lantern"),Pawn->DayState().LanternOn);
            Key(EKeys::F,IE_Pressed); Phase=3;
        }
        else if (Phase==3 && !Pawn->DayState().LanternOn)
        {
            Key(EKeys::F,IE_Released); Face(.9,-1.6); Key(EKeys::W,IE_Pressed); Phase=5;
        }
        else if (Phase==5 && Near(.9,-1.6)) { Face(1.82,-1.6); Phase=6; }
        else if (Phase==6 && Near(1.82,-1.6)) { Key(EKeys::W,IE_Released); Face(2.95,-1.6); Phase=7; }
        else if (Phase==7 && Pawn->Prompt()==TEXT("查看任务板")) { Key(EKeys::E,IE_Pressed); Phase=8; }
        else if (Phase==8 && Pawn->DayState().BoardOpen) { Key(EKeys::E,IE_Released); Phase=9; }
        else if (Phase==9) { Key(EKeys::E,IE_Pressed); Phase=10; }
        else if (Phase==10 && Pawn->DayState().BoardRead)
        {
            Key(EKeys::E,IE_Released); Face(-.2,-1); Key(EKeys::W,IE_Pressed); Phase=11;
        }
        else if (Phase==11 && Near(-.2,-1)) { Key(EKeys::W,IE_Released); Face(-.35,.25); Phase=12; }
        else if (Phase==12 && Pawn->Prompt()==TEXT("打开门房门")) { Key(EKeys::E,IE_Pressed); Phase=13; }
        else if (Phase==13 && Pawn->DayState().Doors.Gatehouse)
        {
            Key(EKeys::E,IE_Released); Face(0,3); Key(EKeys::W,IE_Pressed); Phase=14;
        }
        else if (Phase==14 && Pawn->Pose().Z>1.8)
        {
            Key(EKeys::W,IE_Released);
            Test->TestTrue(TEXT("fresh playable starts the two-watch campaign"),Pawn->DayState().Relief.Chapter==Ashen::EReliefChapter::FirstBell);
            Test->TestTrue(TEXT("Tutorial reached daytime"),Pawn->DayState().Phase==Ashen::EDayPhase::Day);
            bool Swung=false;
            for (TActorIterator<AActor> It(World);It;++It)
                if (It->ActorHasTag(TEXT("AW_Door_gatehouse"))) Swung=It->GetActorRotation().Yaw < -75.;
            Test->TestTrue(TEXT("Gatehouse leaf swung as player crossed into courtyard"),Swung);
            CheckDaylight(true,true);
            Capture(TEXT("AshCourtScreenshot="));
            FString Profile;
            if (!FParse::Param(FCommandLine::Get(),TEXT("AshIsolatedTest")) || !FParse::Value(FCommandLine::Get(),TEXT("AshProfile="),Profile)) return true;
            Phase=15;
        }
        else if (Phase==15) { Face(0.,-4.8); Key(EKeys::W,IE_Pressed); Phase=16; }
        else if (Phase==16 && Pawn->Pose().Z < -4.65) { Face(.6,-6.2); Phase=17; }
        else if (Phase==17 && Near(.6,-6.2)) { Key(EKeys::W,IE_Released); Face(.6,-7.3); Phase=18; }
        else if (Phase==18 && Pawn->Prompt().StartsWith(TEXT("休息到黄昏"))) {Key(EKeys::E,IE_Pressed); Phase=19;}
        else if (Phase==19 && Pawn->DayState().Phase==Ashen::EDayPhase::Dusk) {
            Key(EKeys::E,IE_Released);
            FString Profile; FParse::Value(FCommandLine::Get(),TEXT("AshProfile="),Profile);
            const FString Path=FPaths::Combine(Profile,TEXT("checkpoint.json")); AshCheckpoint::FSession Persisted(Path); AshCheckpoint::FSnapshot Snap;
            Test->TestTrue(TEXT("sleep at cot wrote an independently readable, zero-clock dusk checkpoint"),Persisted.ContinueDusk(Snap) && Snap.Phase==Ashen::EDayPhase::Dusk && Snap.Clock==0 && Snap.BoardRead && Snap.HasLantern && Snap.Doors.Gatehouse && Snap.Chapter==Ashen::EReliefChapter::FirstBell);
            FConfigFile Prefs; Prefs.Read(FPaths::Combine(Profile,TEXT("preferences.ini")));
            bool Started=false; FString Bind;
            Test->TestTrue(TEXT("First-watch flag and interaction binding survive a new settings reader"), Prefs.GetBool(TEXT("AshenWatch.User"),TEXT("WatchStarted"),Started) && Started && Prefs.GetString(TEXT("AshenWatch.User"),TEXT("Bind5"),Bind) && Bind==TEXT("E"));
            // This file belongs exclusively to the explicitly isolated test profile.
            IFileManager::Get().Delete(*Path); Phase=20; StartPlay=World->GetTimeSeconds();
        }
        else if (Phase==20 && World->GetTimeSeconds()-StartPlay>3.) {
            CheckDaylight(false,false); return true;
        }
        return false;
    }
private:
    FAutomationTestBase* Test; int Phase=-3; double Start=0,StartPlay=0; TWeakObjectPtr<AActor> Pickup;
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshPlayablePIE, "Ashen.Playable.RealInput", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAshPlayablePIE::RunTest(const FString&)
{
    FString Dir;
    if (!FParse::Param(FCommandLine::Get(),TEXT("AshIsolatedTest")) || !FParse::Value(FCommandLine::Get(),TEXT("AshProfile="),Dir))
    { AddInfo(TEXT("Skipped interactive file-writing test without an isolated profile. Use verify-playable-mac.sh test.")); return true; }
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/Maps/ThreePlayable")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FAshPlayInput(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif
