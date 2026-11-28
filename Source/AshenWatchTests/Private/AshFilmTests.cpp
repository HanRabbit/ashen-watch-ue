#include "AshFilmComponent.h"
#include "AshFilmTypes.h"

#include "Components/PostProcessComponent.h"
#include "Engine/Texture2D.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
bool AshFilmNear(const float A, const float B, const float Tolerance = 1e-5f)
{
	return FMath::Abs(A - B) <= Tolerance * (1.0f + FMath::Abs(A) + FMath::Abs(B));
}

void TestLUTTexture(FAutomationTestBase& Test, const TCHAR* Path, const int32 Width, const int32 Height)
{
	UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, Path);
	Test.TestNotNull(FString::Printf(TEXT("texture exists: %s"), Path), Texture);
	if (!Texture)
	{
		return;
	}
	Test.TestFalse(FString::Printf(TEXT("sRGB off: %s"), Path), Texture->SRGB);
#if WITH_EDITOR && WITH_EDITORONLY_DATA
	// NullRHI never builds the render resource, so GetSizeX()/GetNumMips() are 0.
	// Editor automation must validate the imported source, which is what the asset
	// actually contains before the target machine builds the GPU resource.
	const FIntPoint ImportedSize = Texture->GetImportedSize();
	const int32 SourceMips = Texture->Source.IsValid() ? Texture->Source.GetNumMips() : 0;
	Test.TestEqual(FString::Printf(TEXT("editor source width: %s"), Path), ImportedSize.X, Width);
	Test.TestEqual(FString::Printf(TEXT("editor source height: %s"), Path), ImportedSize.Y, Height);
	Test.TestEqual(FString::Printf(TEXT("editor source one mip: %s"), Path), SourceMips, 1);
#else
	Test.TestEqual(FString::Printf(TEXT("width: %s"), Path), Texture->GetSizeX(), Width);
	Test.TestEqual(FString::Printf(TEXT("height: %s"), Path), Texture->GetSizeY(), Height);
	Test.TestEqual(FString::Printf(TEXT("one mip: %s"), Path), Texture->GetNumMips(), 1);
#endif
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshFilmPresetParityTest,
	"AshenWatch.Film.SourcePresetParity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshFilmPresetParityTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	const FAshFilmPreset& Morning = AshFilm::GetPhasePreset(EAshAtmospherePhase::Morning);
	const FAshFilmPreset& Day = AshFilm::GetPhasePreset(EAshAtmospherePhase::Day);
	const FAshFilmPreset& Dusk = AshFilm::GetPhasePreset(EAshAtmospherePhase::Dusk);
	const FAshFilmPreset& Night = AshFilm::GetPhasePreset(EAshAtmospherePhase::Night);

	TestTrue(TEXT("morning saturation"), AshFilmNear(Morning.Grade.Saturation, 0.92f));
	TestTrue(TEXT("morning contrast"), AshFilmNear(Morning.Grade.Contrast, 1.06f));
	TestTrue(TEXT("morning bloom"), AshFilmNear(Morning.BloomIntensity, 0.12f));
	TestTrue(TEXT("morning vignette"), AshFilmNear(Morning.VignetteIntensity, 0.50f));
	TestTrue(TEXT("morning grain"), AshFilmNear(Morning.GrainIntensity, 0.020f));

	TestTrue(TEXT("day saturation"), AshFilmNear(Day.Grade.Saturation, 0.83f));
	TestTrue(TEXT("day contrast"), AshFilmNear(Day.Grade.Contrast, 1.09f));
	TestTrue(TEXT("day bloom"), AshFilmNear(Day.BloomIntensity, 0.10f));
	TestTrue(TEXT("day grain"), AshFilmNear(Day.GrainIntensity, 0.014f));

	TestTrue(TEXT("dusk saturation"), AshFilmNear(Dusk.Grade.Saturation, 0.90f));
	TestTrue(TEXT("dusk contrast"), AshFilmNear(Dusk.Grade.Contrast, 1.08f));
	TestTrue(TEXT("dusk bloom"), AshFilmNear(Dusk.BloomIntensity, 0.25f));
	TestTrue(TEXT("dusk grain"), AshFilmNear(Dusk.GrainIntensity, 0.022f));

	TestTrue(TEXT("night saturation"), AshFilmNear(Night.Grade.Saturation, 0.89f));
	TestTrue(TEXT("night contrast"), AshFilmNear(Night.Grade.Contrast, 1.05f));
	TestTrue(TEXT("night bloom"), AshFilmNear(Night.BloomIntensity, 0.19f));
	TestTrue(TEXT("night grain"), AshFilmNear(Night.GrainIntensity, 0.019f));

	TestTrue(TEXT("fixed bloom radius"), AshFilmNear(Morning.BloomRadius, 0.30f));
	TestTrue(TEXT("fixed bloom threshold"), AshFilmNear(Morning.BloomThreshold, 1.10f));
	TestEqual(TEXT("five bloom mips"), Morning.BloomMipLevels, 5);
	TestTrue(TEXT("warm mask start"), AshFilmNear(Morning.BloomWarmMaskStart, 0.10f));
	TestTrue(TEXT("warm mask end"), AshFilmNear(Morning.BloomWarmMaskEnd, 0.43f));
	TestTrue(TEXT("night shadow tint red"), AshFilmNear(Night.Grade.ShadowTint.R, 36.0f / 255.0f));
	TestTrue(TEXT("night highlight tint green"), AshFilmNear(Night.Grade.HighlightTint.G, 178.0f / 255.0f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshFilmLUTParityTest,
	"AshenWatch.Film.DisplaySpaceLUT",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshFilmLUTParityTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	const FAshFilmPreset& Morning = AshFilm::GetPhasePreset(EAshAtmospherePhase::Morning);

	TArray<uint8> Bytes;
	AshFilm::GenerateLUTBGRA(Morning.Grade, Bytes);
	TestEqual(TEXT("UE LUT byte count"), Bytes.Num(), AshFilm::LutWidth * AshFilm::LutHeight * 4);

	// Source sample at R=4/15, G=8/15, B=12/15. BGRA storage.
	const int32 Red = 4;
	const int32 Green = 8;
	const int32 Blue = 12;
	const int32 Index = (Green * AshFilm::LutWidth + Blue * AshFilm::LutSize + Red) * 4;
	TestEqual(TEXT("LUT B"), static_cast<int32>(Bytes[Index + 0]), 200);
	TestEqual(TEXT("LUT G"), static_cast<int32>(Bytes[Index + 1]), 135);
	TestEqual(TEXT("LUT R"), static_cast<int32>(Bytes[Index + 2]), 71);
	TestEqual(TEXT("LUT A"), static_cast<int32>(Bytes[Index + 3]), 255);

	// Second sample catches the old Blue->Green->Red atlas write regression:
	// R=12/15, G=4/15, B=8/15 => BGRA (134,70,199,255).
	const int32 Index2 = (4 * AshFilm::LutWidth + 8 * AshFilm::LutSize + 12) * 4;
	TestEqual(TEXT("LUT B row2"), static_cast<int32>(Bytes[Index2 + 0]), 134);
	TestEqual(TEXT("LUT G row2"), static_cast<int32>(Bytes[Index2 + 1]), 70);
	TestEqual(TEXT("LUT R row2"), static_cast<int32>(Bytes[Index2 + 2]), 199);

	const FLinearColor Black = AshFilm::EvaluateLUT(Morning.Grade, FLinearColor(0.0f, 0.0f, 0.0f, 1.0f));
	const FLinearColor White = AshFilm::EvaluateLUT(Morning.Grade, FLinearColor(1.0f, 1.0f, 1.0f, 1.0f));
	TestTrue(TEXT("LUT source endpoint preserves black"), Black.R < 1e-5f && Black.G < 1e-5f && Black.B < 1e-5f);
	TestTrue(TEXT("LUT source endpoint preserves white"), White.R > 0.9999f && White.G > 0.9999f && White.B > 0.9999f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshFilmQualityParityTest,
	"AshenWatch.Film.SourceQualityBudgets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshFilmQualityParityTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	const FAshFilmQualityProfile& Cinematic = AshFilm::GetQualityProfile(EAshFilmQualityTier::Cinematic);
	const FAshFilmQualityProfile& High = AshFilm::GetQualityProfile(EAshFilmQualityTier::High);
	const FAshFilmQualityProfile& Low = AshFilm::GetQualityProfile(EAshFilmQualityTier::Low);

	TestTrue(TEXT("cinematic has SSR"), Cinematic.bScreenSpaceReflections);
	TestFalse(TEXT("high has no SSR"), High.bScreenSpaceReflections);
	TestEqual(TEXT("cinematic glossy steps"), Cinematic.SsrGlossySteps, 44);
	TestEqual(TEXT("cinematic rough steps"), Cinematic.SsrRoughSteps, 24);
	TestEqual(TEXT("cinematic max stride"), Cinematic.SsrMaxStride, 12);
	TestEqual(TEXT("cinematic refine steps"), Cinematic.SsrRefineSteps, 6);
	TestTrue(TEXT("cinematic SSR half resolution"), AshFilmNear(Cinematic.SsrResolutionScale, 0.5f));
	TestTrue(TEXT("cinematic SSR range"), AshFilmNear(Cinematic.SsrMaxDistanceMetres, 8.0f));
	TestTrue(TEXT("cinematic SSR thickness"), AshFilmNear(Cinematic.SsrThicknessMetres, 0.08f));
	TestTrue(TEXT("cinematic SSR wet opacity"), AshFilmNear(Cinematic.SsrOpacityDay, 0.12f) && AshFilmNear(Cinematic.SsrOpacityNight, 0.32f));

	TestEqual(TEXT("cinematic GTAO samples"), Cinematic.GtaoMainSamples, 16);
	TestEqual(TEXT("high GTAO samples"), High.GtaoMainSamples, 12);
	TestEqual(TEXT("cinematic volume steps"), Cinematic.VolumeRaySteps, 32);
	TestEqual(TEXT("high volume steps"), High.VolumeRaySteps, 18);
	TestEqual(TEXT("cinematic volume divisor"), Cinematic.VolumeResolutionDivisor, 2);
	TestEqual(TEXT("high volume divisor"), High.VolumeResolutionDivisor, 3);
	TestEqual(TEXT("cinematic shadow map"), Cinematic.KeyShadowMapResolution, 2048);
	TestEqual(TEXT("high shadow map"), High.KeyShadowMapResolution, 2048);
	TestEqual(TEXT("low shadow map"), Low.KeyShadowMapResolution, 1024);
	TestTrue(TEXT("cinematic moments"), Cinematic.bKeyShadowMoments);
	TestFalse(TEXT("high PCF depth"), High.bKeyShadowMoments);
	TestTrue(TEXT("cinematic full bloom"), AshFilmNear(Cinematic.BloomResolutionScale, 1.0f));
	TestTrue(TEXT("high 64% bloom"), AshFilmNear(High.BloomResolutionScale, 0.64f));
	TestFalse(TEXT("low bypasses composer"), Low.bPostProcessChain);
	TestEqual(TEXT("low long edge cap"), Low.DisplayLongEdgeLimit, 960);
	TestEqual(TEXT("low short edge cap"), Low.DisplayShortEdgeLimit, 540);
	TestEqual(TEXT("low settled shadow budget"), Low.SettledShadowRefreshHz, 5);
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshFilmOwnedLowSuppressionTest,
	"AshenWatch.Film.LowSuppressionRestoresOwnedFields",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshFilmOwnedLowSuppressionTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	UPostProcessComponent* Process = NewObject<UPostProcessComponent>();
	UAshFilmComponent* Component = NewObject<UAshFilmComponent>();
	TestNotNull(TEXT("post process target constructed"), Process);
	TestNotNull(TEXT("film component constructed"), Component);
	if (!Process || !Component)
	{
		return false;
	}

	FPostProcessSettings& Settings = Process->Settings;
	Settings.bOverride_BloomIntensity = true;
	Settings.BloomIntensity = 0.12f;
	Settings.bOverride_VignetteIntensity = true;
	Settings.VignetteIntensity = 0.50f;
	Settings.bOverride_ColorSaturation = true;
	Settings.ColorSaturation = FVector4(0.8f, 0.8f, 0.8f, 1.0f);
	Settings.bOverride_ColorContrast = true;
	Settings.ColorContrast = FVector4(1.1f, 1.1f, 1.1f, 1.0f);
	Settings.bOverride_ColorGradingIntensity = true;
	Settings.ColorGradingIntensity = 0.75f;

	Component->SetQualityTier(EAshFilmQualityTier::Low);
	TestTrue(TEXT("low target binds"), Component->SetPostProcessTarget(Process));
	TestTrue(TEXT("low suppresses bloom"), Settings.BloomIntensity == 0.0f);
	TestTrue(TEXT("low suppresses vignette"), Settings.VignetteIntensity == 0.0f);
	TestTrue(TEXT("low suppresses grading intensity"), Settings.ColorGradingIntensity == 0.0f);
	TestTrue(TEXT("low neutralizes saturation"), Settings.ColorSaturation.Equals(FVector4(1.0f, 1.0f, 1.0f, 1.0f)));
	TestTrue(TEXT("low neutralizes contrast"), Settings.ColorContrast.Equals(FVector4(1.0f, 1.0f, 1.0f, 1.0f)));

	Component->SetFilmEnabled(false);
	TestTrue(TEXT("bloom restored"), AshFilmNear(Settings.BloomIntensity, 0.12f));
	TestTrue(TEXT("vignette restored"), AshFilmNear(Settings.VignetteIntensity, 0.50f));
	TestTrue(TEXT("grading intensity restored"), AshFilmNear(Settings.ColorGradingIntensity, 0.75f));
	TestTrue(TEXT("saturation restored"), Settings.ColorSaturation.Equals(FVector4(0.8f, 0.8f, 0.8f, 1.0f)));
	TestTrue(TEXT("contrast restored"), Settings.ColorContrast.Equals(FVector4(1.1f, 1.1f, 1.1f, 1.0f)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshFilmComponentDefaultsTest,
	"AshenWatch.Film.ComponentOwnershipDefaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshFilmComponentDefaultsTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	UAshFilmComponent* Component = NewObject<UAshFilmComponent>();
	TestNotNull(TEXT("component constructed"), Component);
	if (!Component)
	{
		return false;
	}

	TestTrue(TEXT("film starts enabled"), Component->bFilmEnabled);
	TestFalse(TEXT("does not duplicate director bloom intensity"), Component->bOwnBloomIntensity);
	TestFalse(TEXT("does not duplicate director vignette"), Component->bOwnVignetteIntensity);
	TestTrue(TEXT("neutralizes scalar grade under LUT"), Component->bNeutralizeAtmosphereSaturationAndContrast);
	TestTrue(TEXT("owns source bloom threshold"), Component->bApplySourceBloomThreshold);
	TestFalse(TEXT("stock SSR approximation is opt-in"), Component->bApplyStockSsrApproximation);
	TestTrue(TEXT("auto follows atmosphere without editing it"), Component->bAutoFollowAtmosphereDirector);
	TestTrue(TEXT("quality default"), Component->QualityTier == EAshFilmQualityTier::Cinematic);
	TestTrue(TEXT("priority exceeds director"), Component->PostProcessPriority > 100.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshFilmPackageAssetsTest,
	"AshenWatch.Film.PackageAssetsPresent",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshFilmPackageAssetsTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	TestLUTTexture(*this, TEXT("/Game/ThreePlayable/Film/Textures/T_AshFilmLUT_Morning.T_AshFilmLUT_Morning"), 256, 16);
	TestLUTTexture(*this, TEXT("/Game/ThreePlayable/Film/Textures/T_AshFilmLUT_Day.T_AshFilmLUT_Day"), 256, 16);
	TestLUTTexture(*this, TEXT("/Game/ThreePlayable/Film/Textures/T_AshFilmLUT_Dusk.T_AshFilmLUT_Dusk"), 256, 16);
	TestLUTTexture(*this, TEXT("/Game/ThreePlayable/Film/Textures/T_AshFilmLUT_Night.T_AshFilmLUT_Night"), 256, 16);
	TestLUTTexture(*this, TEXT("/Game/ThreePlayable/Film/Textures/T_AshFilmGrain.T_AshFilmGrain"), 256, 256);

	UTexture2D* LUT = LoadObject<UTexture2D>(nullptr, TEXT("/Game/ThreePlayable/Film/Textures/T_AshFilmLUT_Morning.T_AshFilmLUT_Morning"));
	if (LUT)
	{
		TestTrue(TEXT("LUT group"), LUT->LODGroup == TEXTUREGROUP_ColorLookupTable);
	}
	UTexture2D* Grain = LoadObject<UTexture2D>(nullptr, TEXT("/Game/ThreePlayable/Film/Textures/T_AshFilmGrain.T_AshFilmGrain"));
	if (Grain)
	{
		TestFalse(TEXT("grain is not sRGB"), Grain->SRGB);
	}
	return true;
}

#endif
