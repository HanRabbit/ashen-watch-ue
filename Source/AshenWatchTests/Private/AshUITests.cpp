#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#include "AshUIDraw.h"

#include "CanvasItem.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "Engine/FontFace.h"
#include "EngineFontServices.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontCache.h"
#include "Fonts/FontMeasure.h"
#include "Fonts/SlateFontInfo.h"

namespace
{
class FAshCanvasTextProbe : public FCanvasTextItem
{
public:
	using FCanvasTextItem::FCanvasTextItem;

	bool IsDrawable() const
	{
		return HasValidText();
	}
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshUIEngineCanvasFontTest,
	"Ashen.UI.EngineCanvasFontChinese",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshUIEngineCanvasFontTest::RunTest(const FString& Parameters)
{
	(void)Parameters;

	TestTrue(
		TEXT("Ash HUD font resolver supplies canvas-visible UFonts and measures Chinese"),
		FAshUIDraw::IsCanvasFontReady());

	UFontFace* RegularFace = LoadObject<UFontFace>(
		nullptr, TEXT("/Engine/EngineFonts/Faces/RobotoRegular.RobotoRegular"));
	UFontFace* ChineseFallback = LoadObject<UFontFace>(
		nullptr, TEXT("/Engine/EngineFonts/Faces/DroidSansFallback.DroidSansFallback"));
	TestNotNull(TEXT("RobotoRegular engine font face loads"), RegularFace);
	TestNotNull(TEXT("DroidSansFallback engine font face loads"), ChineseFallback);

	UFont* Font = LoadObject<UFont>(nullptr, TEXT("/Engine/EngineFonts/Roboto.Roboto"));
	TestNotNull(TEXT("engine canvas font loads"), Font);
	if (!Font)
	{
		return false;
	}

	TestEqual(
		TEXT("engine canvas font uses the runtime cache"),
		static_cast<int32>(Font->FontCacheType),
		static_cast<int32>(EFontCacheType::Runtime));

	const FSlateFontInfo FontInfo(Font, 18.f, FName(TEXT("Regular")));
	TestTrue(TEXT("canvas font retains its UFont object"), Cast<UFont>(FontInfo.FontObject) == Font);
	TestTrue(TEXT("canvas font exposes a composite font"), FontInfo.HasValidFont());

	const FAshCanvasTextProbe CanvasTextProbe(
		FVector2D::ZeroVector,
		FText::FromString(TEXT("守夜")),
		FontInfo,
		FLinearColor::White);
	TestTrue(TEXT("engine UFont passes FCanvasTextItem::HasValidText"), CanvasTextProbe.IsDrawable());

	if (!FEngineFontServices::IsInitialized())
	{
		AddError(TEXT("Engine font services are not initialized"));
		return false;
	}

	const TSharedPtr<FSlateFontMeasure> FontMeasure = FEngineFontServices::Get().GetFontMeasure();
	TestTrue(TEXT("engine font measure is available"), FontMeasure.IsValid());
	if (!FontMeasure.IsValid())
	{
		return false;
	}

	const FVector2f ChineseSize = FontMeasure->Measure(TEXT("守夜 晨钟 门房"), FontInfo);
	TestTrue(TEXT("Chinese HUD copy has a positive measured width"), ChineseSize.X > 1.f);
	TestTrue(TEXT("Chinese HUD copy has a positive measured height"), ChineseSize.Y > 1.f);

	const TSharedPtr<FSlateFontCache> FontCache = FEngineFontServices::Get().GetFontCache();
	TestTrue(TEXT("engine font cache is available"), FontCache.IsValid());
	if (!FontCache.IsValid())
	{
		return false;
	}

	float FontScale = 1.f;
	const FFontData& ChineseFont = FontCache->GetFontDataForCodepoint(FontInfo, 0x5B88, FontScale);
	TestTrue(TEXT("Chinese codepoint resolves to a font face"), ChineseFont.HasFont());

	const UObject* ChineseFontFace = ChineseFont.GetFontFaceAsset();
	TestNotNull(TEXT("Chinese fallback is a cooked engine font-face asset"), ChineseFontFace);
	if (ChineseFontFace)
	{
		TestTrue(
			TEXT("Chinese fallback resolves to DroidSansFallback"),
			ChineseFontFace->GetPathName().Contains(TEXT("DroidSansFallback")));
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FAshFolioPlateTest, "Ashen.UI.FolioPrintMasters",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshFolioPlateTest::RunTest(const FString& Parameters)
{
    for (const TCHAR* Asset : { TEXT("T_FolioCuts"), TEXT("T_FolioInk") })
    {
        const FString Path = FString::Printf(TEXT("/Game/ThreePlayable/UI/%s.%s"), Asset, Asset);
        UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, *Path);
        if (!TestNotNull(*Path, Texture)) continue;
        TestEqual(TEXT("Printed atlas width matches HUD cuts"), Texture->Source.GetSizeX(), int64(1024));
        TestEqual(TEXT("Printed atlas height matches HUD cuts"), Texture->Source.GetSizeY(), int64(512));
        TestTrue(TEXT("UI texture does not wait on world streaming"), Texture->NeverStream != 0);
        TestTrue(TEXT("UI LOD group"), Texture->LODGroup == TEXTUREGROUP_UI);
        TestTrue(TEXT("UI opacity survives cooking"), !Texture->CompressionNoAlpha);
    }
    return true;
}
