#pragma once
#include "CoreMinimal.h"
class AAshPlayPawn;
class APlayerController;
#if !UE_BUILD_SHIPPING
struct FAshShadeReview
{
    static void Tick(AAshPlayPawn &P, APlayerController &PC, const FString &Dir);
};
#endif
