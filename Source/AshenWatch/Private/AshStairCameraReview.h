#pragma once
#include "CoreMinimal.h"
class AAshPlayPawn;
class APlayerController;
// Isolated packaged Development test only. Empty result while in progress.
namespace AshStairCameraReview {
FString Step(AAshPlayPawn &Pawn, APlayerController &PC,
             const FString &FreshOutput);
}
