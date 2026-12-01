#include "SLanternBoot.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"

namespace
{
constexpr double FadeSeconds = .55;
}

void SLanternBoot::Construct(const FArguments&, TSharedRef<FAshBootProgress> InProgress, bool bReveal)
{
    Progress = InProgress;
    bHandoff = bReveal;
    Typeface = MakeShared<FCompositeFont>(TEXT("Regular"),
                                          FPaths::ProjectContentDir() / TEXT("Slate/AshBoot/LanternRegister.otf"),
                                          EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
    SetVisibility(EVisibility::HitTestInvisible);
    ForceVolatile(true);
}

bool SLanternBoot::RevealFinished() const
{
    return bHandoff && FirstPaint >= 0 && FPlatformTime::Seconds() - FirstPaint >= FadeSeconds;
}

int32 SLanternBoot::OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out,
                            int32 L, const FWidgetStyle&, bool) const
{
    const FVector2f Size(G.GetLocalSize());
    if (Size.X <= 0 || Size.Y <= 0)
        return L;
    const double Now = FPlatformTime::Seconds();
    if (FirstPaint < 0)
    {
        FirstPaint = Now;
        UE_LOG(LogTemp, Display, TEXT("ASH_LANTERN_BOOT paint=%s step=%d"),
               bHandoff ? TEXT("handoff") : TEXT("loading"), Progress->Steps.load());
    }
    const float A = bHandoff ? 1.f - FMath::SmoothStep(0.f, 1.f, float((Now - FirstPaint) / FadeSeconds)) : 1.f;
    if (A <= 0)
        return L;
    const float K = FMath::Min(Size.X / 308.f, FMath::Clamp(Size.Y / 1080.f, .6875f, 1.75f));
    const FVector2f Center = Size * .5f;
    const auto Pos = [&](float X, float Y) { return Center + FVector2f(X, Y) * K; };
    const auto Color = [A](FColor C) {
        FLinearColor V(C);
        V.A *= A;
        return V;
    };
    const auto Ink = Color(FColor(228, 225, 216)), Dim = Color(FColor(168, 166, 157)),
               Amber = Color(FColor(240, 168, 74));
    auto Renderer = FSlateApplication::Get().GetRenderer();
    const auto* White = FCoreStyle::Get().GetBrush("WhiteBrush");
    // One opaque-to-transparent pass for the original cool radial stone backdrop, including ultrawide corners.
    TArray<FSlateVertex> V;
    TArray<SlateIndex> I;
    constexpr int N = 32;
    V.Reserve(1 + N * 2);
    I.Reserve(N * 9);
    const auto Vertex = [&](FVector2f P, FColor C) {
        C.A = uint8(A * 255 + .5f);
        V.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(G.GetAccumulatedRenderTransform(), P,
                                                                 FVector2f(.5f, .5f), C));
    };
    Vertex(Center, FColor(16, 19, 26));
    for (float Radius : {1.2f, 1.5f})
        for (int J = 0; J < N; ++J)
        {
            float S, C;
            FMath::SinCos(&S, &C, 2.f * PI * J / N);
            Vertex(Center + FVector2f(C * Center.X, S * Center.Y) * Radius, FColor(11, 13, 16));
        }
    for (int J = 0; J < N; ++J)
    {
        const SlateIndex B = 1 + J, E = 1 + (J + 1) % N;
        I.Append({0, B, E, B, SlateIndex(B + N), E, E, SlateIndex(B + N), SlateIndex(E + N)});
    }
    FSlateDrawElement::MakeCustomVerts(Out, L, Renderer->GetResourceHandle(*White), V, I, nullptr, 0, 0);
    // Same 32-unit hex lantern drawing as #i-lantern, not the in-game prop or a spinner.
    const auto Icon = [&](float X, float Y) { return Pos((X - 16) * 1.6f, -116 + Y * 1.6f); };
    const auto Stroke = [&](std::initializer_list<FVector2f> Path) {
        TArray<FVector2f> P;
        for (auto Pt : Path)
            P.Add(Icon(Pt.X, Pt.Y));
        FSlateDrawElement::MakeLines(Out, L + 1, G.ToPaintGeometry(), MoveTemp(P), ESlateDrawEffect::None, Amber,
                                     true, 2.55f * K);
    };
    TArray<FVector2f> Ring;
    for (int J = 0; J <= 24; ++J)
    {
        float S, C;
        FMath::SinCos(&S, &C, J * PI / 12.f);
        Ring.Add(Icon(16 + 2.5f * C, 4.5f + 2.5f * S));
    }
    FSlateDrawElement::MakeLines(Out, L + 1, G.ToPaintGeometry(), MoveTemp(Ring), ESlateDrawEffect::None, Amber, true,
                                 2.55f * K);
    Stroke({{7, 13}, {25, 13}});
    Stroke({{8, 13}, {16, 8}, {24, 13}});
    Stroke({{10, 13}, {10, 24}, {22, 24}, {22, 13}});
    Stroke({{13.5, 13}, {13.5, 24}});
    Stroke({{18.5, 13}, {18.5, 24}});
    Stroke({{9, 24}, {23, 24}, {23, 26.5}, {9, 26.5}, {9, 24}});
    const float Breath = .5f + .5f * FMath::Sin(float(FMath::Fmod(Now, 4.0) * PI * .5));
    Stroke({{16, 21}, {15.5f, 20}, {16, 17.3f - Breath * .6f}, {16.65f, 20}, {16, 21}});
    const auto Measure = Renderer->GetFontMeasureService();
    const auto Font = [&](float Px, int Tracking) {
        FSlateFontInfo F(Typeface, Px * K * .75f);
        F.LetterSpacing = Tracking;
        return F;
    };
    const auto Word = [&](const FString& Text, const FSlateFontInfo& F, FVector2f At, FLinearColor Tint) {
        FSlateDrawElement::MakeText(Out, L + 2, G.ToPaintGeometry(Size, FSlateLayoutTransform(At)), Text, F,
                                    ESlateDrawEffect::None, Tint);
    };
    const auto CenterWord = [&](const TCHAR* Text, float Y, float Px, int Tracking, FLinearColor Tint) {
        auto F = Font(Px, Tracking);
        const FVector2f D(Measure->Measure(FStringView(Text), F));
        Word(Text, F, Pos(0, Y) - D * .5f, Tint);
    };
    CenterWord(TEXT("灰烬守夜"), -35, 42, 360, Ink);
    CenterWord(TEXT("ASHEN WATCH"), 11, 16, 325, Dim);
    const int Steps = Progress->Steps.load();
    // The line eases only toward completed work. It never advances on a timer while loading stalls.
    LineSteps = bHandoff || PreviousPaint < 0
                    ? float(Steps)
                    : FMath::Lerp(LineSteps, float(Steps), float(1. - FMath::Exp(-12. * (Now - PreviousPaint))));
    PreviousPaint = Now;
    const float Width = 256.f * K, H = FMath::Max(1.f, K);
    const auto Bar = [&](float W, FLinearColor C) {
        if (W > 0)
            FSlateDrawElement::MakeBox(Out, L + 1,
                                       G.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(Pos(-128, 54))),
                                       White, ESlateDrawEffect::None, C);
    };
    Bar(Width, Color(FColor(63, 67, 71)));
    Bar(Width * LineSteps * .25f, Amber);
    const auto F = Font(16, 95);
    const FString Note = TEXT("正在点亮提灯… "), Pct = FString::Printf(TEXT("%d%%"), Steps * 25);
    const FVector2f D(Measure->Measure(Note, F)), E(Measure->Measure(Pct, F));
    const FVector2f At = Pos(0, 84) - FVector2f((D.X + E.X) * .5f, D.Y * .5f);
    Word(Note, F, At, Dim);
    Word(Pct, F, At + FVector2f(D.X, 0), Amber);
    return L + 2;
}
