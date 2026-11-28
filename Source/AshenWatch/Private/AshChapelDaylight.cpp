#include "AshChapelDaylight.h"

#include "AshAtmosphereDirector.h"
#include "AshAtmosphereTypes.h"
#include "Components/SceneComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace
{
constexpr TCHAR MountTag[] = TEXT("AshChapelDaylight");

// Geometry is extracted from the actual landmarks_2 glass primitive by
// Tools/cinematic_chapel_daylight/inspect_chapel_windows.py.
const FVector WestGreatCenterCm(1338.54, -1650.0, 1088.90);
const FVector WestLancetCenterCm(1333.33, -1282.0, 911.49);
const FVector WestOutward(-1.0, 0.0, 0.0);

// The imported landmarks_2 instance is BLEND_Translucent, but its embedded
// base-color alpha is uniformly 255, so it does not actually pass light. Emit from
// the nave-side face of the actual aperture rather than pretending the sheet transmits.
// The glass plane is ~16.5 cm west of the stone's nave face; this offset also
// clears the 8 cm soft-source radius, so the emitter cannot start inside the wall.
constexpr float WestInteriorClearanceCm = 36.0f;
const FVector WestInward(1.0f, 0.0f, 0.0f);

float Smooth01(float A, float B, float X)
{
	const float T = FMath::Clamp((X - A) / (B - A), 0.0f, 1.0f);
	return T * T * (3.0f - 2.0f * T);
}

void ConfigureWindowLight(USpotLightComponent* Light, float OuterConeDegrees, float InnerConeDegrees, float RadiusCm)
{
	if (!Light)
	{
		return;
	}
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetIntensity(0.0f);
	Light->SetAttenuationRadius(RadiusCm);
	Light->SetInnerConeAngle(InnerConeDegrees);
	Light->SetOuterConeAngle(OuterConeDegrees);
	Light->SetLightFalloffExponent(2.0f);
	Light->SetUseInverseSquaredFalloff(true);
	Light->SetSourceRadius(8.0f);
	Light->SetSoftSourceRadius(4.0f);
	Light->SetCastShadows(true);
	Light->SetCastVolumetricShadow(false);
	Light->SetVolumetricScatteringIntensity(0.0f);
	Light->SetAffectGlobalIllumination(false);
	Light->SetAffectReflection(true);
	Light->SetIndirectLightingIntensity(0.0f);
	Light->SetSpecularScale(0.35f);
	Light->SetVisibility(false);
}

void UpdateWindow(
	USpotLightComponent* Light,
	const FVector& WindowCenterCm,
	const FVector& OutwardNormal,
	float InteriorClearanceCm,
	float MaxIntensity,
	const FAshAtmosphereSkyKey& Sky)
{
	if (!Light)
	{
		return;
	}

	const FVector SunDirection = Sky.SunDirection.GetSafeNormal();
	const float Alignment = FVector::DotProduct(OutwardNormal, SunDirection);
	const float AlignFactor = Smooth01(0.08f, 0.42f, Alignment);
	const float ElevationFactor = Smooth01(0.04f, 0.22f, static_cast<float>(SunDirection.Z));
	const float NightFactor = 1.0f - Smooth01(0.40f, 0.65f, Sky.StarIntensity);
	const float SunStrength = FMath::Clamp(Sky.SunIntensity / 8.0f, 0.0f, 1.5f);
	const float Presence = FMath::Clamp(Sky.KeyPresence, 0.0f, 1.0f);
	const float Amount = AlignFactor * ElevationFactor * NightFactor * SunStrength * Presence;

	const FVector Incoming = (-SunDirection).GetSafeNormal();
	// Keep the source on the nave side of the real opening. The inward offset is
	// independent of the sun angle so a low sun cannot pull it back into stone.
	const FVector Source = WindowCenterCm + WestInward * InteriorClearanceCm;
	Light->SetWorldLocation(Source);
	Light->SetWorldRotation(Incoming.Rotation());
	Light->SetLightColor(Sky.SunColor);
	Light->SetIntensity(MaxIntensity * Amount);
	Light->SetVisibility(Amount > 0.005f);
}
}

AAshChapelDaylight::AAshChapelDaylight()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	PrimaryActorTick.TickInterval = 0.10f;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("AshChapelDaylightRoot"));
	SetRootComponent(Root);
	Root->SetMobility(EComponentMobility::Movable);

	WestGreatLight = CreateDefaultSubobject<USpotLightComponent>(TEXT("WestGreatWindowLight"));
	WestGreatLight->SetupAttachment(Root);
	ConfigureWindowLight(WestGreatLight, 50.0f, 24.0f, 1200.0f);

	WestLancetLight = CreateDefaultSubobject<USpotLightComponent>(TEXT("WestLancetWindowLight"));
	WestLancetLight->SetupAttachment(Root);
	ConfigureWindowLight(WestLancetLight, 34.0f, 15.0f, 800.0f);
}

void AAshChapelDaylight::BeginPlay()
{
	Super::BeginPlay();
	UpdateDaylight();
}

void AAshChapelDaylight::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	(void)DeltaSeconds;
	UpdateDaylight();
}

AAshChapelDaylight* AAshChapelDaylight::EnsureForWorld(UWorld* World)
{
	if (!World || !World->GetMapName().Contains(TEXT("ThreePlayable")))
	{
		return nullptr;
	}
	TActorIterator<AAshChapelDaylight> It(World);
	if (It)
	{
		return *It;
	}

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAshChapelDaylight* Actor = World->SpawnActor<AAshChapelDaylight>(
		AAshChapelDaylight::StaticClass(), FTransform::Identity, Params);
	if (Actor)
	{
		Actor->Tags.Add(FName(MountTag));
	}
	return Actor;
}

AAshAtmosphereDirector* AAshChapelDaylight::FindAtmosphere()
{
	if (Atmosphere.IsValid())
	{
		return Atmosphere.Get();
	}
	if (UWorld* World = GetWorld())
	{
		TActorIterator<AAshAtmosphereDirector> It(World);
		if (It)
		{
			Atmosphere = *It;
			return Atmosphere.Get();
		}
	}
	return nullptr;
}

void AAshChapelDaylight::UpdateDaylight()
{
	if (!bEnable)
	{
		if (WestGreatLight) WestGreatLight->SetVisibility(false);
		if (WestLancetLight) WestLancetLight->SetVisibility(false);
		return;
	}

	AAshAtmosphereDirector* Director = FindAtmosphere();
	if (!Director)
	{
		if (WestGreatLight) WestGreatLight->SetVisibility(false);
		if (WestLancetLight) WestLancetLight->SetVisibility(false);
		return;
	}

	const FAshAtmosphereSkyKey Sky = Director->GetCurrentSkyKey();
	UpdateWindow(WestGreatLight, WestGreatCenterCm, WestOutward, WestInteriorClearanceCm, WestGreatIntensity, Sky);
	UpdateWindow(WestLancetLight, WestLancetCenterCm, WestOutward, WestInteriorClearanceCm, WestLancetIntensity, Sky);

	if (!bLoggedFirstUpdate)
	{
		const float SunDot = FVector::DotProduct(WestOutward, Sky.SunDirection.GetSafeNormal());
		UE_LOG(LogTemp, Display,
			TEXT("AshChapelDaylight: mounted west openings; sun_dot=%.3f star=%.3f sun=%.3f great=%.1f lancet=%.1f"),
			SunDot, Sky.StarIntensity, Sky.SunIntensity, WestGreatLight->Intensity, WestLancetLight->Intensity);
		bLoggedFirstUpdate = true;
	}
}
