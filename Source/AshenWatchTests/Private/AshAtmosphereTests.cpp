#include "AshAtmosphereTypes.h"

#include "AshAtmosphereAudioComponent.h"
#include "Sound/SoundWave.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"

#include <cmath>

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
bool AshNear(const double A, const double B, const double Tolerance = 1e-4)
{
	return std::abs(A - B) <= Tolerance * (1.0 + std::abs(A) + std::abs(B));
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshShelterMeterTest, "AshenWatch.Atmosphere.ShelteredEye",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAshShelterMeterTest::RunTest(const FString&)
{
    using namespace AshAtmosphere;
    const float Exterior = ShelterMeterTarget({0,-480,165},0.f);
    const float Gate = ShelterMeterTarget({0,380,165},0.f);
    TestTrue(TEXT("stone shelters eyes, not the whole map"), Gate < Exterior &&
        FMath::IsNearlyEqual(ShelterMeterTarget({0,5000,165},0.f),Exterior));
    TestTrue(TEXT("inside the nave, not above its roof"), ShelterMeterTarget({2080,-1600,220},0.f) < Exterior &&
        FMath::IsNearlyEqual(ShelterMeterTarget({2080,-1600,1500},0.f),Exterior));
    TestTrue(TEXT("cellar meter not mistaken for surface courtyard"), ShelterMeterTarget({560,-1000,-155},0.f) < Gate &&
        FMath::IsNearlyEqual(ShelterMeterTarget({560,-1000,165},0.f),Exterior));
    const FVector NaveEye(2080,-1600,220);
    TestTrue(TEXT("daylit nave cannot open its iris as far as the shuttered gatehouse"),
        ShelterMeterTarget(NaveEye,0.f) > 1.65f * Gate);
    TestTrue(TEXT("night nave does not lift black stone to gatehouse levels"), ShelterMeterTarget(NaveEye,1.f)>2.f*ShelterMeterTarget({0,380,165},1.f));
    float LastNave = Exterior;
    for (int Step = 0; Step <= 100; ++Step)
    {
        const float Current = ShelterMeterTarget(NaveEye,Step*.01f);
        if (Current > LastNave+.0001f || (Step && LastNave-Current > .004f)) {AddError(TEXT("nave iris jumps during twilight")); break;}
        LastNave=Current;
    }
    const FVector GateEye(0,340,157);
    const FVector AtDoor = (FVector(0,-48,137) - GateEye).GetSafeNormal();
    TestTrue(TEXT("open leaf admits the exterior to the meter"), GatehouseExteriorView(GateEye,AtDoor,1.f) > .95f);
    TestTrue(TEXT("closed leaf shields the central meter"), GatehouseExteriorView(GateEye,AtDoor,0.f) < .15f);
    TestTrue(TEXT("turn toward the hearth restores the room meter"), GatehouseExteriorView(GateEye,FVector(-1,0,0),1.f) < .01f);
    TestTrue(TEXT("courtyard camera is independent of gatehouse openings"), GatehouseExteriorView({0,-460,157},-AtDoor,1.f) == 0.f);
    float Previous = Exterior;
    for (int Y=-180;Y<=165;++Y)
    {
        const float Current = ShelterMeterTarget({0.,double(Y),165.},0.f);
        if (Current > Previous+.0001f || Previous-Current>.004f) {AddError(TEXT("discontinuous threshold meter")); break;}
        Previous=Current;
    }
    const float Half = ApproachMeter(Gate,Exterior,.5f);
    TestTrue(TEXT("eye response independent of frame partition"), FMath::IsNearlyEqual(ApproachMeter(Half,Exterior,.5f),ApproachMeter(Gate,Exterior,1.f),.0001f));
    TestTrue(TEXT("eyes take longer to open to deep shade"), ApproachMeter(Exterior,Gate,1.f)/Gate > Exterior/ApproachMeter(Gate,Exterior,1.f));
    TestTrue(TEXT("night exterior protects legibility"), ShelterMeterTarget({0,-480,165},1.f) < Exterior);
    const float MoonCourt=ShelterMeterTarget({0,-480,165},1.f);
    TestTrue(TEXT("moonlit courtyard cannot eye-adapt to indoor sensitivity"),MoonCourt >= .40f &&
        MoonCourt/ShelterMeterTarget({0,380,165},1.f)>6.f && MoonCourt/ShelterMeterTarget({2080,-1600,220},1.f)>3.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshAtmosphereSkyEvaluationTest,
	"AshenWatch.Atmosphere.SkyEvaluationAndHandoff",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshAtmosphereSkyEvaluationTest::RunTest(const FString& Parameters)
{
	(void)Parameters;

	const FAshAtmosphereSkyKey Morning = AshAtmosphere::EvaluateSky(EAshAtmospherePhase::Morning, 0.0, 0.0);
	const FAshAtmosphereSkyKey Day = AshAtmosphere::EvaluateSky(EAshAtmospherePhase::Day, 270.0, 0.0);
	const FAshAtmosphereSkyKey Dusk = AshAtmosphere::EvaluateSky(EAshAtmospherePhase::Dusk, 0.0, 0.0);
	const FAshAtmosphereSkyKey Handoff = AshAtmosphere::EvaluateSky(EAshAtmospherePhase::Dusk, 45.0, 0.0);
	const FAshAtmosphereSkyKey Night = AshAtmosphere::EvaluateSky(EAshAtmospherePhase::Night, 0.0, 0.0);
	const FAshAtmosphereSkyKey Dawn = AshAtmosphere::EvaluateSky(EAshAtmospherePhase::Dawn, 0.0, 5.0);

	TestTrue(TEXT("dusk key uses Three render axes, not walker axes"), Dusk.SunDirection.Equals(FVector(.8,.3,.2).GetSafeNormal(),.001));
	TestTrue(TEXT("dusk sky palette is linear radiance"), Dusk.HorizonColor.Equals(FLinearColor(FColor(0x9a,0x72,0x60)), .001f));
	TestTrue(TEXT("morning has a live key"), Morning.SunIntensity > 1.0f);
	TestTrue(TEXT("day has a live key"), Day.SunIntensity > 1.0f);
	TestTrue(TEXT("night exposes stars"), Night.StarIntensity > 0.99f);
	TestTrue(TEXT("dusk begins with the warm key"), Dusk.SunIntensity > 1.0f);
	TestTrue(TEXT("dusk midpoint extinguishes the old key"), Handoff.KeyPresence < 0.01f);
	TestTrue(TEXT("dusk midpoint is almost black at the key"), Handoff.SunIntensity < 0.05f);
	TestTrue(TEXT("dusk midpoint is between day and night sky"), Handoff.StarIntensity > 0.15f && Handoff.StarIntensity < 0.85f);
	TestTrue(TEXT("dawn returns to morning key"), AshNear(Dawn.SunIntensity, Morning.SunIntensity, 0.02));
	TestTrue(TEXT("night star material is fully visible"), AshNear(Night.StarIntensity, 1.0));
	TestTrue(TEXT("sky direction remains finite"), Night.SunDirection.GetSafeNormal().ContainsNaN() == false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshAtmosphereFireTest,
	"AshenWatch.Atmosphere.DeterministicFireFlicker",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshAtmosphereFireTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	const FAshAtmosphereFireSample A = AshAtmosphere::EvaluateFire(12.25f, 771);
	const FAshAtmosphereFireSample B = AshAtmosphere::EvaluateFire(12.25f, 771);
	const FAshAtmosphereFireSample C = AshAtmosphere::EvaluateFire(12.25f, 772);

	TestTrue(TEXT("same fire seed is deterministic"), AshNear(A.IntensityScale, B.IntensityScale, 1e-6));
	TestTrue(TEXT("different neighbours are not identical"), !AshNear(A.IntensityScale, C.IntensityScale, 1e-7));
	TestTrue(TEXT("fire intensity stays in authored band"), A.IntensityScale >= 0.72f && A.IntensityScale <= 1.08f);
	TestTrue(TEXT("fire radius stays bounded"), A.RadiusScale >= 0.94f && A.RadiusScale <= 1.04f);
	TestTrue(TEXT("fire offset stays sub-centimetre-ish"), A.LocationOffset.Size() < 1.2f);
	TestTrue(TEXT("fire color is valid"), A.Color.R >= 0.0f && A.Color.G >= 0.0f && A.Color.B >= 0.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshAtmosphereWindChainAudioTest,
	"AshenWatch.Atmosphere.WindChainAudioGateAndSite",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshAtmosphereWindChainAudioTest::RunTest(const FString& Parameters)
{
	(void)Parameters;

	const FName Rattle = AshAtmosphere::WindChainCueId(EAshWindChainCue::Rattle);
	const FName Gust = AshAtmosphere::WindChainCueId(EAshWindChainCue::Gust);
	const FName Hook = AshAtmosphere::WindChainCueId(EAshWindChainCue::Hook);
	TestEqual(TEXT("rattle cue id"), Rattle, FName(TEXT("wind-chain-rattle")));
	TestEqual(TEXT("gust cue id"), Gust, FName(TEXT("wind-chain-gust")));
	TestEqual(TEXT("hook cue id"), Hook, FName(TEXT("wind-chain-hook")));
	TestFalse(TEXT("inaudible wind chain rattle is never sent"), AshAtmosphere::ShouldEmitCue(false, Rattle));
	TestFalse(TEXT("inaudible wind chain gust is never sent"), AshAtmosphere::ShouldEmitCue(false, Gust));
	TestFalse(TEXT("inaudible wind chain hook is never sent"), AshAtmosphere::ShouldEmitCue(false, Hook));
	TestTrue(TEXT("audible cue is sent"), AshAtmosphere::ShouldEmitCue(true, Rattle));

	const FVector Site = AshAtmosphere::WindChainSourceUe();
	TestTrue(TEXT("wind chain east coordinate"), AshNear(Site.X, 237.0, 0.001));
	TestTrue(TEXT("wind chain south coordinate"), AshNear(Site.Y, -2714.0, 0.001));
	TestTrue(TEXT("wind chain height"), AshNear(Site.Z, 145.0, 0.001));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAshFieldAudioBankTest, "AshenWatch.Atmosphere.FieldRecordings",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FAshFieldAudioBankTest::RunTest(const FString&)
{
    const auto* Bank = GetDefault<UAshAtmosphereAudioComponent>();
    TestEqual(TEXT("All room beds"), Bank->LoopCues.Num(), 7);
    TestEqual(TEXT("All action takes"), Bank->SfxCues.Num(), 51);
    TSet<const USoundWave*> Unique;
    for (const bool Loop : {false, true})
    {
        for (const auto& Pair : (Loop ? Bank->LoopCues : Bank->SfxCues))
        {
            const auto* Wave = Cast<USoundWave>(Pair.Value);
            if (!TestNotNull(*Pair.Key.ToString(), Wave)) continue;
            TestEqual(*Pair.Key.ToString(), bool(Wave->bLooping), Loop);
            TestTrue(TEXT("Real duration and channel layout"), Wave->Duration > (Loop ? 6.f : .1f)
                && (Wave->NumChannels == 1 || (Loop && Wave->NumChannels == 2)));
            Unique.Add(Wave);
        }
    }
    TestEqual(TEXT("Each binding has its own edited master"), Unique.Num(), 58);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshAtmospherePackageAssetsTest,
	"AshenWatch.Atmosphere.PackageAssetsPresent",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshAtmospherePackageAssetsTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	const TCHAR* const Required[] = {
		TEXT("/Game/ThreePlayable/Atmosphere/Audio/AMB_Wind"),
		TEXT("/Game/ThreePlayable/Atmosphere/Audio/AMB_Fire"),
		TEXT("/Game/ThreePlayable/Atmosphere/Audio/AMB_Chapel"),
		TEXT("/Game/ThreePlayable/Atmosphere/Audio/AMB_Tension"),
		TEXT("/Game/ThreePlayable/Atmosphere/Audio/AMB_GreyDrone"),
		TEXT("/Game/ThreePlayable/Atmosphere/Audio/AMB_WraithScrape"),
		TEXT("/Game/ThreePlayable/Atmosphere/Audio/SFX_WindChain_Rattle"),
		TEXT("/Game/ThreePlayable/Atmosphere/Audio/SFX_WindChain_Gust"),
		TEXT("/Game/ThreePlayable/Atmosphere/Audio/SFX_WindChain_Hook"),
		TEXT("/Game/ThreePlayable/Atmosphere/Audio/SFX_Footstep_Stone_01"),
		TEXT("/Game/ThreePlayable/Atmosphere/Audio/SFX_Footstep_Wood_03"),
		TEXT("/Game/ThreePlayable/Atmosphere/Audio/SFX_Footstep_Mud_01"),
		TEXT("/Game/ThreePlayable/Atmosphere/Audio/SFX_Footstep_Mud_02"),
		TEXT("/Game/ThreePlayable/Atmosphere/Audio/SFX_Footstep_Mud_03"),
		TEXT("/Game/ThreePlayable/Atmosphere/Textures/T_AshAtmosphereStars"),
		TEXT("/Game/ThreePlayable/Atmosphere/Textures/T_AshAtmosphereFlame"),
		TEXT("/Game/ThreePlayable/Atmosphere/Textures/T_AshAtmosphereSmoke"),
		TEXT("/Game/ThreePlayable/Atmosphere/Textures/T_AshAtmosphereGlow"),
		TEXT("/Game/ThreePlayable/CinematicChapel/M_AW_QuarryGlass"),
		TEXT("/Game/ThreePlayable/Atmosphere/Materials/M_AshWeatherSky"),
		TEXT("/Game/ThreePlayable/Atmosphere/Materials/M_AW_ArcadeAir"),
		TEXT("/Game/ThreePlayable/DistantScenery/Materials/MI_AW_RidgeKeepWeather"),
		TEXT("/Game/ThreePlayable/DistantScenery/Materials/MI_AW_RidgeCragWeather"),
		TEXT("/Game/ThreePlayable/Atmosphere/Materials/M_AshAtmosphereStarDome"),
		TEXT("/Game/ThreePlayable/Atmosphere/Materials/M_AshAtmosphereFlame"),
		TEXT("/Game/ThreePlayable/Atmosphere/Materials/M_AshAtmosphereSmoke"),
		TEXT("/Game/ThreePlayable/Atmosphere/Materials/M_AshAtmosphereGlow"),
	};
	for (const TCHAR* Package : Required)
	{
		TestTrue(FString::Printf(TEXT("package exists: %s"), Package), FPackageName::DoesPackageExist(Package));
	}
	return true;
}

#endif
