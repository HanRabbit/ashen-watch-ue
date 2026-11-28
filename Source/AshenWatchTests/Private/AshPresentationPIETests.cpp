#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "AshCheckpoint.h"
#include "AshPlayPawn.h"
#include "AshWatchmanOutfitComponent.h"
#include "AshCharactersPresentationComponent.h"
#include "AshCharactersCameraComponent.h"
#include "Camera/CameraActor.h"
#include "Components/SkeletalMeshComponent.h"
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
// A travelling side witness (not a replacement for the player's follow camera) makes the two legs observable.
// Start from a normal disk checkpoint, then use the real input bindings. No manual pose or bone injection.
class FAshMotionReview final : public IAutomationLatentCommand
{
    FAutomationTestBase &Test;
    FString Dir,
        Csv = TEXT("frame,time,stage,x_cm,y_cm,gait,speed_mps,cycle,cadence_hz,stride_m,left_planted,right_"
                   "planted,left_x,left_y,left_z,right_x,right_y,right_z,left_plants,right_plants\n");
    TWeakObjectPtr<ACameraActor> Witness;
    int Stage = -2, Frame = 0;
    double Started = FPlatformTime::Seconds(), StageStart = 0, SampleStart = 0;
    FVector StartPos = FVector::ZeroVector;

  public:
    FAshMotionReview(FAutomationTestBase &T, FString D) : Test(T), Dir(MoveTemp(D))
    {
    }
    bool Update() override
    {
        if (FPlatformTime::Seconds() - Started > 180)
        {
            Test.AddError(FString::Printf(TEXT("Motion review timeout, stage %d"), Stage));
            return true;
        }
        auto *W = GEditor->PlayWorld.Get();
        auto *PC = W ? W->GetFirstPlayerController() : nullptr;
        auto *P = PC ? Cast<AAshPlayPawn>(PC->GetPawn()) : nullptr;
        if (!P)
            return false;
        double Now = W->GetTimeSeconds();
        auto Key = [&](FKey K, EInputEvent E) {
            PC->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), K, E,
                                            FPlatformTime::Cycles64()));
        };
        auto *Ch = P->FindComponentByClass<UAshCharactersPresentationComponent>();
        auto Capture = [&](FString File) {
            auto *Client = W->GetGameViewport();
            auto *V = Client ? Client->Viewport : nullptr;
            TArray<FColor> Pixels;
            TArray64<uint8> Data;
            if (V && V->ReadPixels(Pixels))
            {
                auto Size = V->GetSizeXY();
                for (auto &Px : Pixels)
                    Px.A = 255;
                FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, Data);
            }
            return Test.TestTrue(TEXT("Saved Metal viewport"),
                                 !Data.IsEmpty() &&
                                     FFileHelper::SaveArrayToFile(Data, *FPaths::Combine(Dir, File)));
        };
        if (Stage == -2)
        {
            if (Now < 1)
                return false;
            Key(EKeys::Enter, IE_Pressed);
            Stage++;
            return false;
        }
        if (Stage == -1)
        {
            if (P->MenuOpen() || !Ch)
                return false;
            Key(EKeys::Enter, IE_Released);
            PC->SetControlRotation(FRotator(0, -90, 0));
            auto *C = W->SpawnActor<ACameraActor>();
            Witness = C;
            auto *Cam = C->GetCameraComponent();
            Cam->bConstrainAspectRatio = true;
            Cam->AspectRatio = 16.f / 9;
            Cam->FieldOfView = FMath::RadiansToDegrees(
                2 * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(55. / 2)) * 16. / 9));
            PC->SetViewTarget(C);
            if (PC->GetHUD())
                PC->GetHUD()->bShowHUD = false;
            Stage = 0;
            StageStart = Now;
        }
        if (!Witness.IsValid() || !Ch)
        {
            Test.AddError(TEXT("Missing review camera / character"));
            return true;
        }
        auto *C = Witness.Get();
        auto *Cam = C->GetCameraComponent();
        Cam->PostProcessSettings = Ch->GetOverShoulderCamera()->PostProcessSettings;
        FVector A = P->GetActorLocation(), Eye, Target;
        if (Stage == 0)
        {
            Eye = {-935, -2650, 175};
            Target = {1580, -1530, 520};
        }
        else if (Stage == 1)
        {
            Eye = {400, -120, 200};
            Target = {50, -1920, 300};
        }
        else if (Stage == 9)
        {
            Eye = {5800, 1800, 4600};
            Target = {12000, 7000, 7200};
        }
        else if (Stage == 10)
        {
            Eye = {-3000, -7000, 7000};
            Target = {6000, 5000, 4500};
        }
        else
        {
            Eye = A + FVector(245, -42, 105);
            Target = A + FVector(0, 0, 95);
        }
        C->SetActorLocationAndRotation(Eye, (Target - Eye).Rotation());
        if (Stage <= 1)
        {
            if (Now - StageStart < 2.)
                return false;
            if (!Capture(Stage == 0 ? TEXT("ref.png") : TEXT("court.png")))
                return true;
            Stage++;
            StageStart = Now;
            if (Stage == 2)
            {
                StartPos = A;
                SampleStart = Now;
                Test.TestTrue(TEXT("Warden drives its own skinned body from its native locomotion graph"), Ch->UsesWarden() && Ch->IsWatchmanGaitIKActive());
                auto* Body=Ch->GetRenderedWatchmanMesh();
                Test.TestTrue(TEXT("Warden lower legs and lantern hand are mapped on the rendered skin"),Body && Body->GetParentBone(TEXT("LeftFoot"))==TEXT("LeftLeg") && Body->GetParentBone(TEXT("RightFoot"))==TEXT("RightLeg") && Body->GetParentBone(TEXT("RightHand"))==TEXT("RightForeArm"));
                if (FParse::Param(FCommandLine::Get(), TEXT("AshSceneryOnly")))
                    Stage = 9;
            }
            return false;
        }
        if (Stage >= 9)
        {
            if (Now - StageStart < 2.)
                return false;
            if (!Capture(Stage == 9    ? TEXT("keep.png")
                         : Stage == 10 ? TEXT("panorama.png")
                                       : TEXT("follow.png")))
                return true;
            ++Stage;
            StageStart = Now;
            if (Stage == 11)
                PC->SetViewTarget(P);
            return Stage == 12;
        }
        static const TCHAR *Labels[] = {TEXT("idle"),   TEXT("walk"), TEXT("sprint"), TEXT("stop"),
                                        TEXT("strafe"), TEXT("back"), TEXT("settle")};
        static const double Duration[] = {.65, 1.85, 1.55, .65, 1., .9, .55};
        int Index = Stage - 2;
        FVector L, R;
        if (!Ch->GetWatchmanFootWorldLocation(EAshCharactersFoot::Left, L) ||
            !Ch->GetWatchmanFootWorldLocation(EAshCharactersFoot::Right, R))
        {
            Test.AddError(TEXT("Missing foot bones"));
            return true;
        }
        Csv += FString::Printf(
            TEXT("%d,%.4f,%s,%.3f,%.3f,%d,%.3f,%.4f,%.4f,%.4f,%d,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d,%d\n"),
            Frame, Now - SampleStart, Labels[Index], A.X, A.Y, (int)Ch->GetWatchmanGaitState(),
            Ch->GetWatchmanMeasuredSpeed(), Ch->GetWatchmanGaitPhase(), Ch->GetWatchmanCadenceHz(),
            Ch->GetWatchmanStrideMeters(), Ch->IsWatchmanFootPlanted(EAshCharactersFoot::Left),
            Ch->IsWatchmanFootPlanted(EAshCharactersFoot::Right), L.X, L.Y, L.Z, R.X, R.Y, R.Z,
            Ch->GetFootPlantCount(EAshCharactersFoot::Left), Ch->GetFootPlantCount(EAshCharactersFoot::Right));
        if (!Capture(FString::Printf(TEXT("frames/%04d.png"), Frame++)))
            return true;
        if (Now - StageStart < Duration[Index])
            return false;
        switch (Index)
        {
        case 0:
            Key(EKeys::W, IE_Pressed);
            break;
        case 1:
            Key(EKeys::LeftShift, IE_Pressed);
            break;
        case 2:
            Test.TestTrue(TEXT("Walk/run travelled at least six metres"), StartPos.Y - A.Y > 600);
            Key(EKeys::W, IE_Released);
            Key(EKeys::LeftShift, IE_Released);
            break;
        case 3:
            Key(EKeys::D, IE_Pressed);
            break;
        case 4:
            Key(EKeys::D, IE_Released);
            Key(EKeys::S, IE_Pressed);
            break;
        case 5:
            Key(EKeys::S, IE_Released);
            break;
        default:
            if (!Test.TestTrue(
                    TEXT("Wrote measured bone tracks"),
                    FFileHelper::SaveStringToFile(Csv, *FPaths::Combine(Dir, TEXT("motion.csv")),
                                                  FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)))
                return true;
            break;
        }
        ++Stage;
        StageStart = Now;
        return false;
    }
};
} // namespace
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshMotionPIE, "Ashen.Presentation.MotionAndCourt",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAshMotionPIE::RunTest(const FString &)
{
    FString Dir, Profile;
    if (!FParse::Value(FCommandLine::Get(), TEXT("AshMotionReview="), Dir) ||
        !FParse::Param(FCommandLine::Get(), TEXT("AshIsolatedTest")) ||
        !FParse::Value(FCommandLine::Get(), TEXT("AshProfile="), Profile))
    {
        AddInfo(TEXT("Opt-in GPU review; run verify-presentation-mac.sh"));
        return true;
    }
    IFileManager::Get().MakeDirectory(*FPaths::Combine(Dir, TEXT("frames")), true);
    FString Path = FPaths::Combine(Profile, TEXT("checkpoint.json"));
    if (IFileManager::Get().FileExists(*Path))
    {
        AddError(TEXT("Refusing to overwrite an existing checkpoint"));
        return false;
    }
    Ashen::FDayState S = Ashen::NewDayState();
    S.Phase = Ashen::EDayPhase::Dusk;
    S.HasLantern = S.BoardRead = S.Doors.Gatehouse = true;
    S.LanternOn = false;
    S.WindChain = Ashen::NewWindChain(7, true);
    AshCheckpoint::FSession Setup(Path);
    if (!TestTrue(
            TEXT("Seeded isolated review profile"),
            Setup.SaveDusk(AshCheckpoint::CaptureDusk(S, {-.35, 0, 4.5, Ashen::EFloor::F1}, 0, 0)).bPersisted))
        return false;
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/Maps/ThreePlayable")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FAshMotionReview(*this, Dir));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif
