#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "AshPlayMode.generated.h"

class FAshHUDMenuRows;

struct FAshHUDMenuHitRow
{
    int32 Index = INDEX_NONE;
    float X = 0.f;
    float Y = 0.f;
    float Width = 0.f;
    float Height = 0.f;
};

// Opt-in on ThreePlayable only; the reference and Blockout maps retain their original settings.
UCLASS()
class ASHENWATCH_API AAshPlayMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    AAshPlayMode();
};

UCLASS()
class ASHENWATCH_API AAshPlayHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;

    /** Returns the menu row under the supplied viewport pixel, or INDEX_NONE outside a clickable row. */
    int32 PickMenuRow(float X, float Y) const;
    float BrightnessAt(float X) const { return FMath::GridSnap(.5f + 1.5f * FMath::Clamp((X - SliderLeft) / FMath::Max(1.f, SliderWidth), 0.f, 1.f), .05f); }

private:
    bool bSubmittedBootFrame = false;
    float TitleFocus = -1.f;
    uint64 LastTitleFrame = 0;
    float SliderLeft = 0, SliderWidth = 1;
    TArray<FAshHUDMenuHitRow> MenuHitRows;
    friend class FAshHUDMenuRows;
};
