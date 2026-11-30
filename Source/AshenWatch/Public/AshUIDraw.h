#pragma once

#include "CoreMinimal.h"

class AHUD;
class UCanvas;

namespace AshUIStyle
{
extern const FLinearColor Stone;
extern const FLinearColor Panel;
extern const FLinearColor PanelDeep;
extern const FLinearColor Line;
extern const FLinearColor LineStrong;
extern const FLinearColor LineFaint;
extern const FLinearColor Text;
extern const FLinearColor Dim;
extern const FLinearColor Amber;
extern const FLinearColor AmberDeep;
extern const FLinearColor Cold;
extern const FLinearColor Danger;
extern const FLinearColor Warm;
}

// Fixed plates from the watch register. Labels, values and controls remain live text.
enum class EAshFolioCut : uint8 { Seal, Wordmark, Wood, Iron, Oil, Meal, Lantern, Clapper, Matte };

enum class EAshTextAlign : uint8
{
    Left,
    Center,
    Right
};

/**
 * Small immediate-mode drawing layer over AHUD. Text is measured through
 * Slate's runtime font cache and drawn through FCanvasTextItem with an engine
 * UFont. Keeping the UFont as FSlateFontInfo::FontObject is required by
 * FCanvasSimpleTextItem::HasValidText(), and the engine composite font supplies
 * DroidSansFallback for the Chinese HUD copy.
 */
class FAshUIDraw
{
public:
    /** UserScale is the player's accessibility multiplier (0.8-1.5) applied on top of the canvas fit. */
    FAshUIDraw(AHUD& InHUD, UCanvas& InCanvas, float UserScale = 1.f);

    /** True when both HUD typefaces satisfy FCanvasTextItem's UFont requirement. */
    static ASHENWATCH_API bool IsCanvasFontReady();

    float Width() const { return CanvasWidth; }
    float Height() const { return CanvasHeight; }
    float Scale() const { return UIScale; }

    void Rect(const FLinearColor& Color, float X, float Y, float W, float H) const;
    void Line(float X0, float Y0, float X1, float Y1, const FLinearColor& Color, float Thickness = 1.f) const;

    void BellSection(float X, float Y, float W, float H, const FLinearColor& Tint) const;
    bool Cut(EAshFolioCut Cut, float X, float Y, float W, float H, const FLinearColor& Tint) const;
    void Shade(float X, float Y, float W, float H, float Opacity = .84f) const;
    FVector2D DisplaySize(const FString& Str, float Size, float Tracking = 0.f) const;
    void Display(const FString& Str, float X, float Y, float Size, const FLinearColor& Color, float Tracking = 0.f) const;
    void Ink(float X, float Y, float W, float H, float Opacity, bool bFade = true, bool bFromRight = false) const;
    void Selection(float X, float Y, float W, float H, bool bSelected, bool bDisabled = false) const;
    void Panel(float X, float Y, float W, float H, bool bStrong = false, bool bAccentTop = true) const;
    void Rule(float X, float Y, float W, const FLinearColor& Color = AshUIStyle::LineFaint) const;
    void Diamond(float CenterX, float CenterY, float Radius, const FLinearColor& Color) const;
    void Hatching(float X, float Y, float W, float H, const FLinearColor& Color, float Spacing = 8.f) const;

    FVector2D Measure(const FString& Text, float SizeMultiplier = 1.f, bool bBold = false, float Tracking = 0.f) const;
    float LineHeight(float SizeMultiplier = 1.f, bool bBold = false) const;
    float Text(
        const FString& Text,
        float X,
        float Y,
        const FLinearColor& Color = AshUIStyle::Text,
        float SizeMultiplier = 1.f,
        EAshTextAlign Alignment = EAshTextAlign::Left,
        bool bShadow = false,
        bool bBold = false,
        float Tracking = 0.f) const;

    TArray<FString> Wrap(const FString& Text, float MaxWidth, float SizeMultiplier = 1.f, bool bBold = false) const;
    float Paragraph(
        const FString& Text,
        float X,
        float Y,
        float MaxWidth,
        const FLinearColor& Color = AshUIStyle::Text,
        float SizeMultiplier = 1.f,
        bool bBold = false,
        float ExtraLineGap = 0.18f) const;
    float MeasureParagraph(
        const FString& Text,
        float MaxWidth,
        float SizeMultiplier = 1.f,
        bool bBold = false,
        float ExtraLineGap = 0.18f) const;

    void KeyBadge(const FString& Key, float X, float Y, float MinWidth = 0.f) const;
    FVector2D KeyBadgeSize(const FString& Key, float MinWidth = 0.f) const;
    void ControlHint(const FString& Text, float X, float Y, float MaxWidth) const;

private:
    AHUD& HUD;
    UCanvas& Canvas;
    float CanvasWidth = 0.f;
    float CanvasHeight = 0.f;
    float UIScale = 1.f;
};
