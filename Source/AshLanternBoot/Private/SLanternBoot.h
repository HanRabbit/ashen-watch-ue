#pragma once

#include "Widgets/SLeafWidget.h"
#include "Fonts/SlateFontInfo.h"
#include <atomic>

// Only the game thread publishes checkpoints. The loading Slate thread reads a snapshot, never a UWorld.
struct FAshBootProgress
{
    std::atomic<int32> Steps{0};
    void Reach(int32 Step)
    {
        if (Steps.load() < Step)
            Steps.store(Step);
    }
};

class SLanternBoot final : public SLeafWidget
{
  public:
    SLATE_BEGIN_ARGS(SLanternBoot)
    {
    }
    SLATE_END_ARGS()
    void Construct(const FArguments&, TSharedRef<FAshBootProgress> InProgress, bool bReveal);
    virtual FVector2D ComputeDesiredSize(float) const override
    {
        return FVector2D(320, 220);
    }
    virtual int32 OnPaint(const FPaintArgs&, const FGeometry&, const FSlateRect&, FSlateWindowElementList&, int32,
                          const FWidgetStyle&, bool) const override;
    bool RevealFinished() const;

  private:
    TSharedPtr<FAshBootProgress> Progress;
    TSharedPtr<const FCompositeFont> Typeface;
    bool bHandoff = false;
    mutable double FirstPaint = -1;
    mutable double PreviousPaint = -1;
    mutable float LineSteps = 0;
};
