#pragma once
#include "Kismet/BlueprintFunctionLibrary.h"
#include "AshAnimationBakeBridge.generated.h"

class UAnimSequence;

UCLASS()
class ASHENWATCHTESTS_API UAshAnimationBakeBridge final : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    /** Controller::NotifyPopulated is native-only. Sync platform sample rate after replacing every track. */
    UFUNCTION(BlueprintCallable, Category="Ash|Animation Bake")
    static void FinishPopulatingTracks(UAnimSequence* Sequence);
};
