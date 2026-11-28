#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "AshAtmosphereAudioComponent.h"
#include "AshAtmosphereDirector.h"
#include "AshAtmosphereWorldSubsystem.h"
#include "AshCheckpoint.h"
#include "AshCharactersPresentationComponent.h"
#include "AshCharactersCameraComponent.h"
#include "AshPlayPawn.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Editor.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Tests/AutomationEditorCommon.h"
#include "UnrealClient.h"
namespace
{
class FRealNightInput final : public IAutomationLatentCommand
{
    FAutomationTestBase &Test;
    int Stage = 0;
    double Started = FPlatformTime::Seconds(), PausedAt = 0, PausedClock = 0;

  public:
    static bool Capture(UWorld *W, const FString &Path)
    {
        auto *V = W->GetGameViewport() ? W->GetGameViewport()->Viewport : nullptr;
        TArray<FColor> Pixels;
        if (!V || !V->ReadPixels(Pixels))
            return false;
        for (auto &Px : Pixels)
            Px.A = 255;
        const auto Size = V->GetSizeXY();
        TArray64<uint8> Png;
        FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, Png);
        return !Png.IsEmpty() && FFileHelper::SaveArrayToFile(Png, *Path);
    }
    FString LandscapeShot;
    double ViewChangedAt = 0;
    explicit FRealNightInput(FAutomationTestBase &InTest) : Test(InTest)
    {
    }
    bool Update() override
    {
        UWorld *W = GEditor->PlayWorld.Get();
        auto *PC = W ? W->GetFirstPlayerController() : nullptr;
        auto *P = PC ? Cast<AAshPlayPawn>(PC->GetPawn()) : nullptr;
        if (FPlatformTime::Seconds() - Started > 85)
        {
            Test.AddError(
                FString::Printf(TEXT("Dusk/PIE timeout %d: %s"), Stage, P ? *P->Prompt() : TEXT("no pawn")));
            return true;
        }
        if (!P)
            return false;
        auto Key = [&](FKey K, EInputEvent E) {
            PC->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), K, E,
                                            FPlatformTime::Cycles64()));
        };
        const auto &D = P->DayState();
        switch (Stage)
        {
        case 0:
            if (W->GetTimeSeconds() < .8)
                return false;
            Test.TestEqual(TEXT("existing disk save opens title"), P->MenuPage(), FString(TEXT("Title")));
            Key(EKeys::Enter, IE_Pressed);
            ++Stage;
            break;
        case 1:
            if (D.Phase != Ashen::EDayPhase::Dusk)
                return false;
            Key(EKeys::Enter, IE_Released);
            Test.TestTrue(TEXT("continued without retry"),
                          !P->MenuOpen() && P->RetryCount() == 0 && D.WindChain.Hooked);
            PC->SetControlRotation(FRotator(0, -180, 0));
            ++Stage;
            break;
        case 2: {
            auto Target =
                Ashen::PickDayTarget(D, P->Pose().X, P->Pose().Y, P->Pose().Z, P->Pose().Floor, -UE_PI / 2);
            if (Target.Id != Ashen::EInteractId::Hearth)
            {
                Test.AddError(TEXT("Invalid dusk fixture: hearth not targeted"));
                return true;
            }
            Key(EKeys::E, IE_Pressed);
            ++Stage;
            break;
        }
        case 3:
            if (D.Phase != Ashen::EDayPhase::Night)
                return false;
            Key(EKeys::E, IE_Released);
            Test.TestTrue(TEXT("actual hearth interaction spawned grey and wraith"),
                          P->GhostState().Ghosts.Num() == 2);
            Key(EKeys::P, IE_Pressed);
            ++Stage;
            break;
        case 4:
            if (!P->MenuOpen())
                return false;
            Key(EKeys::P, IE_Released);
            PausedAt = W->GetTimeSeconds();
            PausedClock = D.Clock;
            ++Stage;
            break;
        case 5:
            if (W->GetTimeSeconds() - PausedAt < .4)
                return false;
            Test.TestEqual(TEXT("native pause freezes night sim"), D.Clock, PausedClock);
            Key(EKeys::Enter, IE_Pressed);
            ++Stage;
            break;
        case 6:
            if (P->MenuOpen())
                return false;
            Key(EKeys::Enter, IE_Released);
            if (D.Clock < .1)
                return false;
            Key(EKeys::RightMouseButton, IE_Pressed);
            ++Stage;
            break;
        case 7:
            if (!D.LanternRaised || D.Clock < 1.)
                return false;
            {
                auto *Atmo = UAshAtmosphereFunctionLibrary::GetAshAtmosphereDirector(P);
                Test.TestTrue(TEXT("night lighting and packaged cue registry attached to actual map"),
                              Atmo && Atmo->GetActivePhase() == EAshAtmospherePhase::Night &&
                                  Atmo->GetAudioComponent()->GetLoadedCueCount() >= 39);
                FString Shot;
                if (FParse::Value(FCommandLine::Get(), TEXT("AshNightScreenshot="), Shot))
                    Test.TestTrue(TEXT("night PIE readback"), Capture(W, Shot));
                Key(EKeys::RightMouseButton, IE_Released);
                if (FParse::Value(FCommandLine::Get(), TEXT("AshNightLandscape="), LandscapeShot))
                {
                    // Same lens/pose as the distant keep at dusk; only the camera moves.
                    const FVector Eye(5800, 1800, 4600), Look(12000, 7000, 7200);
                    auto *Cam = W->SpawnActor<ACameraActor>(Eye, (Look - Eye).Rotation());
                    if (!Test.TestNotNull(TEXT("Night landscape witness"), Cam))
                        return true;
                    if (auto* Ch=P->FindComponentByClass<UAshCharactersPresentationComponent>())
                        if (auto* PlayerCam=Ch->GetOverShoulderCamera())
                            Cam->GetCameraComponent()->PostProcessSettings=PlayerCam->PostProcessSettings;
                    Cam->GetCameraComponent()->SetAspectRatio(16.f / 9.f);
                    Cam->GetCameraComponent()->SetFieldOfView(FMath::RadiansToDegrees(
                        2 * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(55.f / 2)) * 16.f / 9)));
                    PC->SetViewTarget(Cam);
                    if (PC->GetHUD())
                        PC->GetHUD()->bShowHUD = false;
                    ViewChangedAt = W->GetTimeSeconds();
                    ++Stage;
                    break;
                }
                return true;
            }
        case 8:
            if (W->GetTimeSeconds() - ViewChangedAt < 2.)
                return false;
            Test.TestTrue(TEXT("night distant keep PIE readback"), Capture(W, LandscapeShot));
            PC->SetViewTarget(P);
            return true;
        }
        return false;
    }
};
class FRemoveFixture final : public IAutomationLatentCommand
{
    FString Path;

  public:
    explicit FRemoveFixture(FString P) : Path(MoveTemp(P))
    {
    }
    bool Update() override
    {
        IFileManager::Get().Delete(*Path);
        return true;
    }
};
} // namespace
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshNightMap, "Ashen.Playable.DuskDiskToLiveNight",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAshNightMap::RunTest(const FString &)
{
    FString Profile;
    if (!FParse::Param(FCommandLine::Get(), TEXT("AshIsolatedTest")) ||
        !FParse::Value(FCommandLine::Get(), TEXT("AshProfile="), Profile))
    {
        AddInfo(TEXT("No isolated profile supplied; refusing to touch player saves. Run "
                     "Tools/verify-playable-mac.sh test."));
        return true;
    }
    const FString Path = FPaths::Combine(Profile, TEXT("checkpoint.json"));
    if (IFileManager::Get().FileExists(*Path))
    {
        AddError(TEXT("Expected an empty isolated profile"));
        return false;
    }
    Ashen::FDayState S = Ashen::NewDayState();
    S.Phase = Ashen::EDayPhase::Dusk;
    S.HasLantern = S.BoardRead = S.LanternOn = true;
    S.Doors.Gatehouse = true;
    S.WindChain = Ashen::NewWindChain(7, true);
    S.WindChain.Hooked = true;
    AshCheckpoint::FSession Setup(Path);
    auto R = Setup.SaveDusk(AshCheckpoint::CaptureDusk(S, {-1.3, 0, -4.4, Ashen::EFloor::F1}, -UE_PI / 2, 0));
    if (!TestTrue(TEXT("wrote isolated dusk fixture"), R.bPersisted))
        return false;
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/Maps/ThreePlayable")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FRealNightInput(*this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    ADD_LATENT_AUTOMATION_COMMAND(FRemoveFixture(Path));
    return true;
}
#endif
