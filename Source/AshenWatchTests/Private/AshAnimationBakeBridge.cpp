#include "AshAnimationBakeBridge.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimData/IAnimationDataController.h"

void UAshAnimationBakeBridge::FinishPopulatingTracks(UAnimSequence* Sequence)
{
    if (Sequence) Sequence->GetController().NotifyPopulated();
}
