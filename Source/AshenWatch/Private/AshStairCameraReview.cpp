#include "AshStairCameraReview.h"
#if !UE_BUILD_SHIPPING
#include "AshCharactersCameraComponent.h"
#include "AshCharactersPresentationComponent.h"
#include "AshPlayPawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "InputKeyEventArgs.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
namespace {
struct FStation {
  FVector Target;
  const TCHAR *Capture;
  float Yaw, Pitch;
}; // sim xyz in metres, control angles in UE degrees
const FStation Stations[] = {
    {{-.35, 0, 1.48}, nullptr, 0, 0},
    {{3.62, 0, 1.42}, TEXT("foot-of-stairs"), 0, 9},
    {{6.75, 2.27, 1.42}, TEXT("stair-climb"), 0, 8},
    {{9.40, 4, 1.42}, nullptr, 0, 0},
    {{9.2, 4, 9.0}, TEXT("ridge-player"), 37.8, 21},
    {{9.40, 4, 1.42}, TEXT("stair-return"), 180, -15},
    {{3.55, 0, 1.42}, nullptr, 0, 0},
    {{-.35, 0, 1.48}, TEXT("back-in-court"), -90, -2},
};
struct FStairTrace {
  int32 I = 0;
  double Since = 0, At = 0;
  bool Held = false, Asked = false;
  FString Rows = TEXT("station,time_s,walk_key,x_m,y_m,z_m,floor,eye_x_cm,eye_"
                      "y_cm,eye_z_cm,eye_yaw,eye_pitch,boom_m,fov\n");
  void Move(APlayerController &PC, bool Press) {
    if (Held != Press) {
      Held = Press;
      PC.InputKey(FInputKeyEventArgs(
          nullptr, FInputDeviceId::CreateFromInternalId(0), EKeys::W,
          Press ? IE_Pressed : IE_Released, FPlatformTime::Cycles64()));
    }
  }
  FString Save(const FString &Dir, const FString &Result) const {
    return FFileHelper::SaveStringToFile(Rows, *(Dir / TEXT("stairs.csv")))
               ? Result
               : TEXT("FAIL writing stairs trace");
  }
  FString Tick(AAshPlayPawn &P, APlayerController &PC, const FString &Dir) {
    const double Now = FPlatformTime::Seconds();
    if (!Since)
      Since = Now;
    const auto &A = P.Pose();
    const auto &S = Stations[I];
    auto *Ch = P.FindComponentByClass<UAshCharactersPresentationComponent>();
    auto *Cam = Ch ? Ch->GetOverShoulderCamera() : nullptr;
    if (!Cam || PC.GetViewTarget() != &P || P.MenuOpen()) {
      Move(PC, false);
      return Save(Dir,
                  TEXT("FAIL missing actual player camera or unexpected menu"));
    }
    const auto Eye = Cam->GetComponentLocation();
    const auto Rot = Cam->GetComponentRotation();
    Rows += FString::Printf(TEXT("%d,%.5f,%d,%.5f,%.5f,%.5f,%d,%.3f,%.3f,%.3f,%"
                                 ".3f,%.3f,%.4f,%.3f\n"),
                            I, P.GetWorld()->GetTimeSeconds(), int(Held), A.X,
                            A.Y, A.Z, int(A.Floor), Eye.X, Eye.Y, Eye.Z,
                            Rot.Yaw, Rot.Pitch, Cam->GetLastBoomDistanceM(),
                            Cam->FieldOfView);
    const FVector2D D(S.Target.X - A.X, S.Target.Z - A.Z);
    if (Now - Since > 14.) {
      Move(PC, false);
      return Save(
          Dir, FString::Printf(TEXT("FAIL stair station %d: at %.2f,%.2f,%.2f"),
                               I, A.X, A.Y, A.Z));
    }
    if (!At && D.Size() > .095) {
      PC.SetControlRotation(FRotator(
          0, FMath::RadiansToDegrees(FMath::Atan2(D.X, D.Y)) - 90., 0));
      Move(PC, true);
      return {};
    }
    Move(PC, false);
    if (FMath::Abs(A.Y - S.Target.Y) > .23 ||
        ((I == 3 || I == 4 || I == 5) && A.Floor != Ashen::EFloor::F2))
      return Save(Dir, FString::Printf(
                           TEXT("FAIL wrong support at station %d height %.3f"),
                           I, A.Y));
    if (S.Capture) {
      PC.SetControlRotation(FRotator(S.Pitch, S.Yaw, 0));
      if (!At)
        At = Now;
      if (Now - At < 1.5)
        return {};
      const FString File = Dir / (FString(S.Capture) + TEXT(".png"));
      if (!Asked) {
        FScreenshotRequest::RequestScreenshot(File, true, false, false,
                                              FIntRect(), true);
        Asked = true;
        return {};
      }
      if (IFileManager::Get().FileSize(*File) <= 0)
        return {};
    }
    At = 0;
    Since = Now;
    Asked = false;
    if (++I == UE_ARRAY_COUNT(Stations))
      return Save(Dir, TEXT("PASS ascended from courtyard to F2 and returned "
                            "on foot; five normal follow-camera views"));
    return {};
  }
};
} // namespace
FString AshStairCameraReview::Step(AAshPlayPawn &P, APlayerController &PC,
                                   const FString &Dir) {
  static FStairTrace Run;
  return Run.Tick(P, PC, Dir);
}
#endif
