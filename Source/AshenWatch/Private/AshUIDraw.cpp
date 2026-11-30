#include "AshUIDraw.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "Engine/FontFace.h"
#include "EngineFontServices.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontCache.h"
#include "Fonts/FontMeasure.h"
#include "Fonts/SlateFontInfo.h"
#include "GameFramework/HUD.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectGlobals.h"

namespace AshUIStyle
{
// Specify printer's inks in sRGB; Canvas expects linear light, not hex/255.
const FLinearColor Stone(FColor(33, 29, 25));
const FLinearColor Panel(FColor(36, 32, 28, 247));
const FLinearColor PanelDeep(FColor(22, 20, 18, 249));
const FLinearColor Line(FColor(190, 185, 175, 73));
const FLinearColor LineStrong(FColor(200, 190, 170, 136));
const FLinearColor LineFaint(FColor(190, 191, 187, 38));
const FLinearColor Text(FColor(238, 235, 226));
const FLinearColor Dim(FColor(192, 190, 182));
const FLinearColor Amber(FColor(213, 185, 143));
const FLinearColor AmberDeep(FColor(153, 114, 67));
const FLinearColor Cold(FColor(156, 187, 189));
const FLinearColor Danger(FColor(210, 137, 114));
const FLinearColor Warm(FColor(218, 205, 174));
}

namespace
{
void AddTypefaceEntry(FTypeface& Typeface, const TCHAR* EntryName, UFontFace* Face)
{
    if (!Face)
    {
        return;
    }

    FTypefaceEntry& Entry = Typeface.Fonts.AddDefaulted_GetRef();
    Entry.Name = FName(EntryName);
    Entry.Font = FFontData(Face);
}

UFont* BuildEngineCanvasFont(bool bDisplay = false)
{
    // Use engine-cooked font-face assets rather than the host OS. Roboto covers
    // the Latin HUD text; DroidSansFallback covers all of the Chinese copy.
    UFontFace* RegularFace = LoadObject<UFontFace>(
        nullptr, TEXT("/Engine/EngineFonts/Faces/RobotoRegular.RobotoRegular"));
    UFontFace* BoldFace = LoadObject<UFontFace>(
        nullptr, TEXT("/Engine/EngineFonts/Faces/RobotoBold.RobotoBold"));
    UFontFace* ItalicFace = LoadObject<UFontFace>(
        nullptr, TEXT("/Engine/EngineFonts/Faces/RobotoItalic.RobotoItalic"));
    UFontFace* BoldItalicFace = LoadObject<UFontFace>(
        nullptr, TEXT("/Engine/EngineFonts/Faces/RobotoBoldItalic.RobotoBoldItalic"));
    UFontFace* ChineseFallback = LoadObject<UFontFace>(
        nullptr, TEXT("/Engine/EngineFonts/Faces/DroidSansFallback.DroidSansFallback"));

    if (!RegularFace || !ChineseFallback)
    {
        return nullptr;
    }

    UFont* Font = NewObject<UFont>(GetTransientPackage(), NAME_None, RF_Transient);
    Font->FontCacheType = EFontCacheType::Runtime;
    Font->RuntimeFontSource = ERuntimeFontSource::Asset;
    Font->LegacyFontSize = 18;
    Font->LegacyFontName = FName(TEXT("Regular"));

    FCompositeFont& Composite = Font->GetMutableInternalCompositeFont();
    if (bDisplay)
    {
        UFontFace* Register = LoadObject<UFontFace>(nullptr,TEXT("/Game/ThreePlayable/UI/WatchRegister.WatchRegister"));
        if (!Register) return nullptr;
        AddTypefaceEntry(Composite.DefaultTypeface,TEXT("Regular"),Register);
    }
    else
    {
        AddTypefaceEntry(Composite.DefaultTypeface, TEXT("Regular"), RegularFace);
        AddTypefaceEntry(Composite.DefaultTypeface, TEXT("Bold"), BoldFace);
        AddTypefaceEntry(Composite.DefaultTypeface, TEXT("Italic"), ItalicFace);
        AddTypefaceEntry(Composite.DefaultTypeface, TEXT("BoldItalic"), BoldItalicFace);
    }
    AddTypefaceEntry(Composite.FallbackTypeface.Typeface, TEXT("Regular"), ChineseFallback);
    return Font;
}

UFont* ResolveCanvasFont()
{
    if (UFont* Font = BuildEngineCanvasFont())
    {
        return Font;
    }

    if (UFont* Font = LoadObject<UFont>(nullptr, TEXT("/Engine/EngineFonts/Roboto.Roboto")))
    {
        if (Font->FontCacheType == EFontCacheType::Runtime)
        {
            return Font;
        }
    }

    if (GEngine)
    {
        UFont* EngineFonts[] = {
            GEngine->GetMediumFont(),
            GEngine->GetLargeFont(),
            GEngine->GetSmallFont()
        };
        for (UFont* Font : EngineFonts)
        {
            if (Font && Font->FontCacheType == EFontCacheType::Runtime)
            {
                return Font;
            }
        }
    }

    return nullptr;
}

UFont* GetCanvasFont()
{
    static TStrongObjectPtr<UFont> Font(ResolveCanvasFont());
    return Font.Get();
}

FSlateFontInfo MakeFontInfo(float Size, bool bBold)
{
    UFont* Font = GetCanvasFont();
    if (!Font)
    {
        return FSlateFontInfo();
    }

    // FCanvasSimpleTextItem::HasValidText() requires FSlateFontInfo::FontObject
    // to be a UFont. Passing only a TSharedPtr<FCompositeFont> measures and
    // loads correctly, but the Canvas item is rejected before it reaches Metal.
    return FSlateFontInfo(
        Font,
        Size,
        bBold ? FName(TEXT("Bold")) : FName(TEXT("Regular")));
}

FSlateFontInfo MakeDisplayFontInfo(float Size)
{
    // Isolate the display face: it must never become the CJK fallback on tiny live gauges.
    static TStrongObjectPtr<UFont> DisplayFont(BuildEngineCanvasFont(true));
    return DisplayFont.IsValid() ? FSlateFontInfo(DisplayFont.Get(),Size,TEXT("Regular")) : MakeFontInfo(Size,false);
}

FVector2D MeasureSlateText(
    const FString& InText,
    const FSlateFontInfo& FontInfo,
    float Tracking)
{
    if (FEngineFontServices::IsInitialized())
    {
        if (TSharedPtr<FSlateFontMeasure> Measure = FEngineFontServices::Get().GetFontMeasure())
        {
            auto Size = Measure->Measure(InText, FontInfo);
            float Width = static_cast<float>(Size.X);
            if (Tracking != 0.f && InText.Len() > 1)
            {
                Width += Tracking * static_cast<float>(InText.Len() - 1);
            }
            return FVector2D(Width, static_cast<float>(Size.Y));
        }
    }

    return FVector2D(static_cast<float>(InText.Len()) * FontInfo.Size * 0.72f, FontInfo.Size);
}
}

bool FAshUIDraw::IsCanvasFontReady()
{
    const FSlateFontInfo Regular = MakeFontInfo(18.f, false);
    const FSlateFontInfo Bold = MakeFontInfo(18.f, true);
    if (!Cast<UFont>(Regular.FontObject) || !Cast<UFont>(Bold.FontObject))
    {
        return false;
    }

    if (!FEngineFontServices::IsInitialized())
    {
        return false;
    }

    const TSharedPtr<FSlateFontMeasure> Measure = FEngineFontServices::Get().GetFontMeasure();
    const TSharedPtr<FSlateFontCache> FontCache = FEngineFontServices::Get().GetFontCache();
    if (!Measure.IsValid() || !FontCache.IsValid())
    {
        return false;
    }

    float ChineseFontScale = 1.f;
    const FFontData& ChineseFont = FontCache->GetFontDataForCodepoint(Regular, 0x5B88, ChineseFontScale);
    if (!ChineseFont.HasFont())
    {
        return false;
    }

    float RegisterScale=1.f;
    const UObject* Register=FontCache->GetFontDataForCodepoint(MakeDisplayFontInfo(24.f),0x5B88,RegisterScale).GetFontFaceAsset();
    if (!Register || Register->GetFName()!=TEXT("WatchRegister") || !ChineseFont.GetFontFaceAsset() ||
        ChineseFont.GetFontFaceAsset()->GetFName()!=TEXT("DroidSansFallback")) return false;
    const FVector2f ChineseSize = Measure->Measure(TEXT("守夜 晨钟 门房"), Regular);
    return ChineseSize.X > 1.f && ChineseSize.Y > 1.f;
}

FAshUIDraw::FAshUIDraw(AHUD& InHUD, UCanvas& InCanvas, const float UserScale)
    : HUD(InHUD)
    , Canvas(InCanvas)
{
    CanvasWidth = FMath::Max(1.f, static_cast<float>(Canvas.ClipX));
    CanvasHeight = FMath::Max(1.f, static_cast<float>(Canvas.ClipY));
    const float Preferred = FMath::Clamp(FMath::Min(CanvasHeight / 1000.f, CanvasWidth / 1370.f), .60f, 2.2f);
    UIScale = FMath::Min(Preferred, FMath::Min(CanvasHeight / 870.f, CanvasWidth / 1120.f));
    // Larger text may cost layout margin, but never more than the canvas can physically hold.
    const float User = FMath::Clamp(FMath::IsFinite(UserScale) ? UserScale : 1.f, .8f, 1.5f);
    UIScale = FMath::Min(UIScale * User, FMath::Min(CanvasHeight / 640.f, CanvasWidth / 900.f));
}

void FAshUIDraw::Rect(const FLinearColor& Color, float X, float Y, float W, float H) const
{
    if (W <= 0.f || H <= 0.f || Color.A <= 0.f)
    {
        return;
    }
    HUD.DrawRect(Color, X, Y, W, H);
}

void FAshUIDraw::Line(float X0, float Y0, float X1, float Y1, const FLinearColor& Color, float Thickness) const
{
    HUD.DrawLine(X0, Y0, X1, Y1, Color, FMath::Max(1.f, Thickness));
}

bool FAshUIDraw::Cut(EAshFolioCut CutId, float X, float Y, float W, float H, const FLinearColor& Tint) const
{
    static TStrongObjectPtr<UTexture2D> Plate(LoadObject<UTexture2D>(nullptr, TEXT("/Game/ThreePlayable/UI/T_FolioCuts.T_FolioCuts")));
    if (!Plate.IsValid() || !Plate->GetResource()) return false;
    if (CutId == EAshFolioCut::Matte)
    {
        HUD.DrawTexture(Plate.Get(), X, Y, W, H, .75f, .5f, .25f, .5f, Tint);
        return true;
    }
    const bool bSeal = CutId == EAshFolioCut::Seal, bTitle = CutId == EAshFolioCut::Wordmark;
    const int32 Left = bSeal ? 0 : bTitle ? 256 : 128 * (int32(CutId) - int32(EAshFolioCut::Wood));
    HUD.DrawTexture(Plate.Get(), X, Y, W, H, Left / 1024.f, (bSeal || bTitle) ? 0.f : .5f,
        (bSeal ? 256.f : bTitle ? 768.f : 128.f) / 1024.f, (bSeal || bTitle) ? .5f : .25f, Tint);
    return true;
}

void FAshUIDraw::BellSection(float X, float Y, float W, float H, const FLinearColor& Tint) const
{
    static TStrongObjectPtr<UTexture2D> Plate(LoadObject<UTexture2D>(nullptr,TEXT("/Game/ThreePlayable/DutyNotice/T_BellSection.T_BellSection")));
    if (Plate.IsValid() && Plate->GetResource()) HUD.DrawTexture(Plate.Get(),X,Y,W,H,0,0,1,1,Tint);
}

void FAshUIDraw::Shade(float X, float Y, float W, float H, float Opacity) const
{
    // Expand around the measured copy, rather than letting a rectangle cut across the world.
    const float FeatherX = FMath::Max(24.f*UIScale,W*.30f), FeatherY = FMath::Max(14.f*UIScale,H*.70f);
    if (!Cut(EAshFolioCut::Matte,X-FeatherX,Y-FeatherY,W+2*FeatherX,H+2*FeatherY,FLinearColor(.003f,.004f,.005f,Opacity)))
        Rect(AshUIStyle::PanelDeep.CopyWithNewOpacity(Opacity),X,Y,W,H);
}

FVector2D FAshUIDraw::DisplaySize(const FString& Str, float Size, float Tracking) const
{
    const auto Face=MakeDisplayFontInfo(18.f*UIScale*Size);
    return MeasureSlateText(Str,Face,Tracking);
}

void FAshUIDraw::Display(const FString& Str, float X, float Y, float Size, const FLinearColor& Color, float Tracking) const
{
    const auto Face=MakeDisplayFontInfo(18.f*UIScale*Size);
    FCanvasTextItem Item(FVector2D(X,Y),FText::FromString(Str),Face,Color);
    Item.HorizSpacingAdjust=Tracking;
    Canvas.DrawItem(Item);
}

void FAshUIDraw::Ink(float X, float Y, float W, float H, float Opacity, bool bFade, bool bFromRight) const
{
    static TStrongObjectPtr<UTexture2D> Plate(LoadObject<UTexture2D>(nullptr, TEXT("/Game/ThreePlayable/UI/T_FolioInk.T_FolioInk")));
    if (Plate.IsValid() && Plate->GetResource())
        HUD.DrawTexture(Plate.Get(), X, Y, W, H, bFromRight ? 1.f : 0.f, 0.f, bFromRight ? -1.f : bFade ? 1.f : .22f, 1.f, FLinearColor(1.f, 1.f, 1.f, Opacity));
    else
        Rect(AshUIStyle::Stone.CopyWithNewOpacity(Opacity), X, Y, W, H);
}

void FAshUIDraw::Selection(float X, float Y, float W, float H, bool bSelected, bool bDisabled) const
{
    const float S = UIScale;
    if (!bSelected) return;
    // One short side-stroke: focus is legible by shape, with no gold box or filled card.
    const FLinearColor C = bDisabled ? AshUIStyle::Dim : AshUIStyle::Amber;
    Rule(X, Y + H*.5f, FMath::Min(12*S,W*.1f), C);
}

void FAshUIDraw::Panel(float X, float Y, float W, float H, bool bStrong, bool bAccentTop) const
{
    if (W <= 0.f || H <= 0.f) return;
    const float S = UIScale;
    Shade(X,Y,W,H,.23f);
    Ink(X, Y, W, H, bStrong ? .965f : .88f, false);
    if (bAccentTop) Rule(X+30*S, Y, W-60*S, AshUIStyle::LineFaint);

}

void FAshUIDraw::Rule(float X, float Y, float W, const FLinearColor& Color) const
{
    Rect(Color, X, Y, W, FMath::Max(1.f, UIScale));
}

void FAshUIDraw::Diamond(float CenterX, float CenterY, float Radius, const FLinearColor& Color) const
{
    const float S = UIScale;
    Line(CenterX, CenterY - Radius, CenterX + Radius, CenterY, Color, S);
    Line(CenterX + Radius, CenterY, CenterX, CenterY + Radius, Color, S);
    Line(CenterX, CenterY + Radius, CenterX - Radius, CenterY, Color, S);
    Line(CenterX - Radius, CenterY, CenterX, CenterY - Radius, Color, S);
}

void FAshUIDraw::Hatching(float X, float Y, float W, float H, const FLinearColor& Color, float Spacing) const
{
    const float Step = FMath::Max(3.f, Spacing);
    for (float StartX = X - H; StartX < X + W; StartX += Step)
    {
        const float StartY = Y + H;
        const float EndX = FMath::Min(X + W, StartX + H);
        const float EndY = FMath::Max(Y, StartY - (EndX - StartX));
        Line(FMath::Max(X, StartX), StartY, EndX, EndY, Color, FMath::Max(1.f, UIScale));
    }
}

FVector2D FAshUIDraw::Measure(const FString& InText, float SizeMultiplier, bool bBold, float Tracking) const
{
    const float PixelSize = FMath::Max(1.f, 18.f * UIScale * SizeMultiplier);
    return MeasureSlateText(InText, MakeFontInfo(PixelSize, bBold), Tracking);
}

float FAshUIDraw::LineHeight(float SizeMultiplier, bool bBold) const
{
    const FVector2D Size = Measure(TEXT("守夜Ag"), SizeMultiplier, bBold);
    return FMath::Max(8.f * UIScale, static_cast<float>(Size.Y) * 1.18f);
}

float FAshUIDraw::Text(
    const FString& InText,
    float X,
    float Y,
    const FLinearColor& Color,
    float SizeMultiplier,
    EAshTextAlign Alignment,
    bool bShadow,
    bool bBold,
    float Tracking) const
{
    if (InText.IsEmpty())
    {
        return 0.f;
    }

    const FVector2D Size = Measure(InText, SizeMultiplier, bBold, Tracking);
    float DrawX = X;
    if (Alignment == EAshTextAlign::Center)
    {
        DrawX -= Size.X * 0.5f;
    }
    else if (Alignment == EAshTextAlign::Right)
    {
        DrawX -= Size.X;
    }

    const float PixelSize = FMath::Max(1.f, 18.f * UIScale * SizeMultiplier);
    const FSlateFontInfo FontInfo = MakeFontInfo(PixelSize, bBold);
    auto DrawOnce = [&](float OffsetX, float OffsetY, const FLinearColor& DrawColor)
    {
        FCanvasTextItem Item(
            FVector2D(DrawX + OffsetX, Y + OffsetY),
            FText::FromString(InText),
            FontInfo,
            DrawColor);
        Item.HorizSpacingAdjust = Tracking;
        Item.Scale = FVector2D::UnitVector;
        Canvas.DrawItem(Item);
    };

    if (bShadow)
    {
        DrawOnce(UIScale, UIScale, FLinearColor(0.f, 0.f, 0.f, 0.82f));
    }
    DrawOnce(0.f, 0.f, Color);
    if (bBold)
    {
        DrawOnce(0.45f * UIScale, 0.f, Color);
    }
    return Size.X;
}

TArray<FString> FAshUIDraw::Wrap(
    const FString& InText,
    float MaxWidth,
    float SizeMultiplier,
    bool bBold) const
{
    TArray<FString> Lines;
    TArray<FString> Paragraphs;
    InText.ParseIntoArray(Paragraphs, TEXT("\n"), false);
    if (Paragraphs.Num() == 0)
    {
        Lines.Add(FString());
        return Lines;
    }

    const float SafeWidth = FMath::Max(12.f, MaxWidth);
    for (FString Paragraph : Paragraphs)
    {
        if (Paragraph.IsEmpty())
        {
            Lines.Add(FString());
            continue;
        }

        FString Current;
        for (int32 Index = 0; Index < Paragraph.Len(); ++Index)
        {
            const TCHAR Ch = Paragraph[Index];
            FString Candidate = Current;
            Candidate.AppendChar(Ch);

            if (!Current.IsEmpty() && Measure(Candidate, SizeMultiplier, bBold).X > SafeWidth)
            {
                // Latin words move whole to the next line; CJK still breaks between any two glyphs.
                int32 Space = INDEX_NONE;
                if (FChar::IsAlnum(Ch) && Ch < 0x2E80 && Current.FindLastChar(TEXT(' '), Space) && Space > 0)
                {
                    bool bLatinTail = true;
                    for (int32 Tail = Space + 1; Tail < Current.Len() && bLatinTail; ++Tail)
                    {
                        bLatinTail = Current[Tail] < 0x2E80 && !FChar::IsWhitespace(Current[Tail]);
                    }
                    if (bLatinTail)
                    {
                        Lines.Add(Current.Left(Space).TrimEnd());
                        Current = Current.Mid(Space + 1);
                        Current.AppendChar(Ch);
                        continue;
                    }
                }
                Lines.Add(Current.TrimEnd());
                Current.Reset();
                if (Ch != TEXT(' ') && Ch != TEXT('\t'))
                {
                    Current.AppendChar(Ch);
                }
            }
            else
            {
                Current.AppendChar(Ch);
            }
        }

        if (!Current.IsEmpty())
        {
            Lines.Add(Current.TrimEnd());
        }
    }

    if (Lines.Num() == 0)
    {
        Lines.Add(FString());
    }
    return Lines;
}

float FAshUIDraw::Paragraph(
    const FString& InText,
    float X,
    float Y,
    float MaxWidth,
    const FLinearColor& Color,
    float SizeMultiplier,
    bool bBold,
    float ExtraLineGap) const
{
    const TArray<FString> Lines = Wrap(InText, MaxWidth, SizeMultiplier, bBold);
    const float LH = LineHeight(SizeMultiplier, bBold) * (1.f + ExtraLineGap);
    float CursorY = Y;
    for (const FString& LineText : Lines)
    {
        if (!LineText.IsEmpty())
        {
            Text(LineText, X, CursorY, Color, SizeMultiplier, EAshTextAlign::Left, false, bBold);
        }
        CursorY += LH;
    }
    return CursorY - Y;
}

float FAshUIDraw::MeasureParagraph(
    const FString& InText,
    float MaxWidth,
    float SizeMultiplier,
    bool bBold,
    float ExtraLineGap) const
{
    const TArray<FString> Lines = Wrap(InText, MaxWidth, SizeMultiplier, bBold);
    return static_cast<float>(Lines.Num()) * LineHeight(SizeMultiplier, bBold) * (1.f + ExtraLineGap);
}

FVector2D FAshUIDraw::KeyBadgeSize(const FString& Key, float MinWidth) const
{
    const float Height = 25.f * UIScale;
    const float Width = FMath::Max(MinWidth, Measure(Key, 0.76f, true).X + 16.f * UIScale);
    return FVector2D(Width, Height);
}

void FAshUIDraw::KeyBadge(const FString& Key, float X, float Y, float MinWidth) const
{
    const FVector2D Size = KeyBadgeSize(Key, MinWidth);
    Rect(AshUIStyle::Stone, X, Y, Size.X, Size.Y);
    Rule(X, Y, Size.X, AshUIStyle::Amber);
    Rule(X, Y + Size.Y - UIScale, Size.X, AshUIStyle::AmberDeep);
    Rect(AshUIStyle::Line, X, Y, UIScale, Size.Y);
    Rect(AshUIStyle::Line, X+Size.X-UIScale, Y, UIScale, Size.Y);
    Text(
        Key,
        X + Size.X * 0.5f,
        Y + (Size.Y - LineHeight(0.76f, true)) * 0.5f,
        AshUIStyle::Text,
        0.76f,
        EAshTextAlign::Center,
        false,
        true);
}

void FAshUIDraw::ControlHint(const FString& InText, float X, float Y, float MaxWidth) const
{
    const float Size = 0.72f;
    const float PaddingX = 10.f * UIScale;
    const float PaddingY = 5.f * UIScale;
    const TArray<FString> Lines = Wrap(InText, MaxWidth - PaddingX * 2.f, Size);
    const float LH = LineHeight(Size);
    const float Width = FMath::Min(MaxWidth, Measure(InText, Size).X + PaddingX * 2.f);
    const float Height = static_cast<float>(Lines.Num()) * LH + PaddingY * 2.f;
    Y = FMath::Min(Y, CanvasHeight - Height - 3.f * UIScale);
    Shade(X-Width*.5f,Y,Width,Height,.69f);
    float LineY = Y + PaddingY;
    for (const FString& LineText : Lines)
    {
        Text(LineText, X, LineY, AshUIStyle::Dim, Size, EAshTextAlign::Center);
        LineY += LH;
    }
}
