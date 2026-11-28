#include "AshCinematicLighting.h"

#include "AshAtmosphereDirector.h"
#include "AshPlayPawn.h"
#include "Components/PointLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SpotLightComponent.h"
#include "DataDrivenShaderPlatformInfo.h"
#include "Engine/Engine.h"
#include "Engine/EngineTypes.h"
#include "Engine/Scene.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "RHI.h"
#include "RenderUtils.h"
#include "SceneManagement.h"

namespace
{
const FVector ChapelBrazierLocation(2700.0f, -1850.0f, 145.0f);
// Aim the authored brazier's light through the west-facing chapel doorway.
// The beam is disabled unless the real chapel door is open.
const FVector ChapelDoorTarget(1325.0f, -1650.0f, 155.0f);
const FVector WallLampLocation(-500.0f, -2880.0f, 270.0f);
const FVector WallLampTarget(-500.0f, -2620.0f, 40.0f);
const FVector SideBrazierLocation(-920.0f, -1400.0f, 500.0f);
const FVector SideBrazierTarget(-720.0f, -1500.0f, 50.0f);

constexpr float SourceMatchToleranceSquared = 35.0f * 35.0f;
constexpr float MaxPracticalIntensity = 3000.0f;

// Handles are stable once the renderer is loaded; read their *live* values, not a cached quality setting.
struct FRenderCVarHandles
{
    IConsoleVariable* const DistanceFieldShadowing = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DistanceFieldShadowing"));
    IConsoleVariable* const DynamicGlobalIlluminationMethod = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DynamicGlobalIlluminationMethod"));
    IConsoleVariable* const LumenDiffuseIndirectAllow = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Lumen.DiffuseIndirect.Allow"));
    IConsoleVariable* const LumenHardwareRayTracing = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Lumen.HardwareRayTracing"));
    IConsoleVariable* const LumenReflectionsAllow = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Lumen.Reflections.Allow"));
    IConsoleVariable* const RayTracing = IConsoleManager::Get().FindConsoleVariable(TEXT("r.RayTracing"));
    IConsoleVariable* const ReflectionMethod = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ReflectionMethod"));
    IConsoleVariable* const ShadowVirtualEnable = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.Virtual.Enable"));
    IConsoleVariable* const ShadowVirtualNonNaniteIncludeInCoarsePages = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.Virtual.NonNanite.IncludeInCoarsePages"));
    IConsoleVariable* const VolumetricFog = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricFog"));
 };
const FRenderCVarHandles& CVars() { static FRenderCVarHandles Values; return Values; }
int32 GetCVarInt(const IConsoleVariable* CVar, const int32 Fallback) { return CVar ? CVar->GetInt() : Fallback; }

float SmoothStepRange(const float Edge0, const float Edge1, const float X)
{
	if (Edge1 <= Edge0)
	{
		return X >= Edge1 ? 1.0f : 0.0f;
	}
	const float T = FMath::Clamp((X - Edge0) / (Edge1 - Edge0), 0.0f, 1.0f);
	return T * T * (3.0f - 2.0f * T);
}

bool IsLumenReflectionActive()
{
	return GetCVarInt(CVars().ReflectionMethod, 0) == 1
		&& GetCVarInt(CVars().LumenReflectionsAllow, 1) != 0;
}

bool IsDistanceFieldShadowAvailable()
{
	return GetCVarInt(CVars().DistanceFieldShadowing, 1) != 0
		&& DoesPlatformSupportDistanceFieldShadowing(GMaxRHIShaderPlatform)
		&& DoesProjectSupportDistanceFields();
}

struct FAshCinematicBudget
{
	bool bChapelBeam = false;
	bool bWallBeam = false;
	bool bSideBrazierBeam = false;
	bool bHeldLanternBeam = false;
	bool bChapelShadow = false;
	bool bScreenTraces = true;

	float ChapelBeamIntensity = 0.0f;
	float ChapelBeamRadius = 0.0f;
	float ChapelBeamVolumetric = 0.0f;
	float WallBeamIntensity = 0.0f;
	float WallBeamRadius = 0.0f;
	float WallBeamVolumetric = 0.0f;
	float SideBeamIntensity = 0.0f;
	float SideBeamRadius = 0.0f;
	float SideBeamVolumetric = 0.0f;
	float HeldBeamIntensity = 0.0f;
	float HeldBeamRadius = 0.0f;
	float HeldBeamVolumetric = 0.0f;
	float VolumetricScale = 1.0f;
	float VolumetricDistance = 18000.0f;
	float VolumetricStartDistance = 500.0f;
	float ReflectionQuality = 0.0f;
	float MaxRoughness = 0.0f;
};

FAshCinematicBudget MakeBudget(const EAshCinematicLightingQuality Quality)
{
	FAshCinematicBudget Budget;
	switch (Quality)
	{
	case EAshCinematicLightingQuality::Off:
		Budget.bScreenTraces = false;
		break;
	case EAshCinematicLightingQuality::Low:
		Budget.bChapelBeam = true;
		Budget.ChapelBeamIntensity = 500.0f;
		Budget.ChapelBeamRadius = 1800.0f;
		Budget.ChapelBeamVolumetric = 0.32f;
		Budget.VolumetricScale = 0.72f;
		Budget.VolumetricDistance = 12000.0f;
		Budget.VolumetricStartDistance = 700.0f;
		Budget.ReflectionQuality = 0.45f;
		Budget.MaxRoughness = 0.15f;
		Budget.bScreenTraces = false;
		break;
	case EAshCinematicLightingQuality::Medium:
		Budget.bChapelBeam = true;
		Budget.bHeldLanternBeam = true;
		Budget.ChapelBeamIntensity = 750.0f;
		Budget.ChapelBeamRadius = 1900.0f;
		Budget.ChapelBeamVolumetric = 0.52f;
		Budget.HeldBeamIntensity = 420.0f;
		Budget.HeldBeamRadius = 780.0f;
		Budget.HeldBeamVolumetric = 0.45f;
		Budget.VolumetricScale = 0.88f;
		Budget.VolumetricDistance = 15500.0f;
		Budget.VolumetricStartDistance = 560.0f;
		Budget.ReflectionQuality = 0.65f;
		Budget.MaxRoughness = 0.25f;
		Budget.bScreenTraces = true;
		break;
	case EAshCinematicLightingQuality::High:
		Budget.bChapelBeam = true;
		Budget.bWallBeam = true;
		Budget.bSideBrazierBeam = true;
		Budget.bHeldLanternBeam = true;
		Budget.bChapelShadow = true;
		Budget.ChapelBeamIntensity = 950.0f;
		Budget.ChapelBeamRadius = 2000.0f;
		Budget.ChapelBeamVolumetric = 0.72f;
		Budget.WallBeamIntensity = 650.0f;
		Budget.WallBeamRadius = 820.0f;
		Budget.WallBeamVolumetric = 0.66f;
		Budget.SideBeamIntensity = 550.0f;
		Budget.SideBeamRadius = 900.0f;
		Budget.SideBeamVolumetric = 0.62f;
		Budget.HeldBeamIntensity = 520.0f;
		Budget.HeldBeamRadius = 840.0f;
		Budget.HeldBeamVolumetric = 0.56f;
		Budget.VolumetricScale = 1.0f;
		Budget.VolumetricDistance = 18000.0f;
		Budget.VolumetricStartDistance = 500.0f;
		Budget.ReflectionQuality = 0.85f;
		Budget.MaxRoughness = 0.35f;
		Budget.bScreenTraces = true;
		break;
	case EAshCinematicLightingQuality::Cinematic:
		Budget.bChapelBeam = true;
		Budget.bWallBeam = true;
		Budget.bSideBrazierBeam = true;
		Budget.bHeldLanternBeam = true;
		Budget.bChapelShadow = true;
		Budget.ChapelBeamIntensity = 1200.0f;
		Budget.ChapelBeamRadius = 2200.0f;
		Budget.ChapelBeamVolumetric = 0.90f;
		Budget.WallBeamIntensity = 800.0f;
		Budget.WallBeamRadius = 950.0f;
		Budget.WallBeamVolumetric = 0.80f;
		Budget.SideBeamIntensity = 700.0f;
		Budget.SideBeamRadius = 1050.0f;
		Budget.SideBeamVolumetric = 0.76f;
		Budget.HeldBeamIntensity = 650.0f;
		Budget.HeldBeamRadius = 980.0f;
		Budget.HeldBeamVolumetric = 0.68f;
		Budget.VolumetricScale = 1.15f;
		Budget.VolumetricDistance = 22000.0f;
		Budget.VolumetricStartDistance = 420.0f;
		Budget.ReflectionQuality = 1.10f;
		Budget.MaxRoughness = 0.50f;
		Budget.bScreenTraces = true;
		break;
	case EAshCinematicLightingQuality::Auto:
	default:
		return MakeBudget(EAshCinematicLightingQuality::High);
	}
	return Budget;
}

void TagCinematicBeam(USpotLightComponent* Beam)
{
	if (Beam)
	{
		Beam->ComponentTags.AddUnique(FName(TEXT("AshCinematicLighting.IgnoreAutoFire")));
	}
}

void AimLight(USpotLightComponent* Beam, const FVector& From, const FVector& To)
{
	if (!Beam)
	{
		return;
	}
	const FVector Direction = (To - From).GetSafeNormal();
	if (!Direction.IsNearlyZero())
	{
		Beam->SetWorldLocation(From);
		Beam->SetWorldRotation(Direction.Rotation());
	}
}
}

AAshCinematicLightingRig::AAshCinematicLightingRig()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	ChapelBrazierBeam = CreateDefaultSubobject<USpotLightComponent>(TEXT("ChapelBrazierBeam"));
	TagCinematicBeam(ChapelBrazierBeam);
	ChapelBrazierBeam->SetupAttachment(Root);
	ChapelBrazierBeam->SetMobility(EComponentMobility::Movable);
	ChapelBrazierBeam->SetLightColor(FLinearColor(1.0f, 0.50f, 0.20f));
	ChapelBrazierBeam->SetIntensity(0.0f);
	ChapelBrazierBeam->SetAttenuationRadius(2000.0f);
	ChapelBrazierBeam->SetInnerConeAngle(3.0f);
	ChapelBrazierBeam->SetOuterConeAngle(12.0f);
	ChapelBrazierBeam->SetLightFalloffExponent(2.0f);
	ChapelBrazierBeam->SetSourceRadius(12.0f);
	ChapelBrazierBeam->SetSoftSourceRadius(4.0f);
	ChapelBrazierBeam->SetCastShadows(false);
	ChapelBrazierBeam->SetCastVolumetricShadow(false);
	ChapelBrazierBeam->SetAffectGlobalIllumination(false);
	// The colocated gameplay point light owns the brazier's surface glint.
	// Keep the doorway throw and fog, without a second specular emitter.
	ChapelBrazierBeam->SetAffectReflection(false);
	ChapelBrazierBeam->SetSpecularScale(0.0f);
	ChapelBrazierBeam->SetIndirectLightingIntensity(0.0f);
	ChapelBrazierBeam->SetVisibility(false);
	AimLight(ChapelBrazierBeam, ChapelBrazierLocation, ChapelDoorTarget);

	WallLampBeam = CreateDefaultSubobject<USpotLightComponent>(TEXT("WallLampBeam"));
	TagCinematicBeam(WallLampBeam);
	WallLampBeam->SetupAttachment(Root);
	WallLampBeam->SetMobility(EComponentMobility::Movable);
	WallLampBeam->SetLightColor(FLinearColor(1.0f, 0.55f, 0.26f));
	WallLampBeam->SetIntensity(0.0f);
	WallLampBeam->SetAttenuationRadius(820.0f);
	WallLampBeam->SetInnerConeAngle(3.0f);
	WallLampBeam->SetOuterConeAngle(55.0f);
	WallLampBeam->SetLightFalloffExponent(2.0f);
	WallLampBeam->SetSourceRadius(12.0f);
	WallLampBeam->SetSoftSourceRadius(4.0f);
	WallLampBeam->SetCastShadows(false);
	WallLampBeam->SetCastVolumetricShadow(false);
	WallLampBeam->SetAffectGlobalIllumination(false);
	WallLampBeam->SetAffectReflection(true);
	WallLampBeam->SetDiffuseScale(.38f);
	WallLampBeam->SetSpecularScale(0.f);
	WallLampBeam->SetIndirectLightingIntensity(0.0f);
	WallLampBeam->SetVisibility(false);
	AimLight(WallLampBeam, WallLampLocation, WallLampTarget);

	SideBrazierBeam = CreateDefaultSubobject<USpotLightComponent>(TEXT("SideBrazierBeam"));
	TagCinematicBeam(SideBrazierBeam);
	SideBrazierBeam->SetupAttachment(Root);
	SideBrazierBeam->SetMobility(EComponentMobility::Movable);
	SideBrazierBeam->SetLightColor(FLinearColor(1.0f, 0.55f, 0.26f));
	SideBrazierBeam->SetIntensity(0.0f);
	SideBrazierBeam->SetAttenuationRadius(900.0f);
	SideBrazierBeam->SetInnerConeAngle(7.0f);
	SideBrazierBeam->SetOuterConeAngle(40.0f);
	SideBrazierBeam->SetLightFalloffExponent(2.1f);
	SideBrazierBeam->SetSourceRadius(12.0f);
	SideBrazierBeam->SetSoftSourceRadius(4.0f);
	SideBrazierBeam->SetCastShadows(false);
	SideBrazierBeam->SetCastVolumetricShadow(false);
	SideBrazierBeam->SetAffectGlobalIllumination(false);
	SideBrazierBeam->SetAffectReflection(true);
	SideBrazierBeam->SetSpecularScale(0.65f);
	SideBrazierBeam->SetIndirectLightingIntensity(0.0f);
	SideBrazierBeam->SetVisibility(false);
	AimLight(SideBrazierBeam, SideBrazierLocation, SideBrazierTarget);

	HeldLanternBeam = CreateDefaultSubobject<USpotLightComponent>(TEXT("HeldLanternBeam"));
	TagCinematicBeam(HeldLanternBeam);
	HeldLanternBeam->SetupAttachment(Root);
	HeldLanternBeam->SetMobility(EComponentMobility::Movable);
	HeldLanternBeam->SetLightColor(FLinearColor(1.0f, 0.63f, 0.31f));
	HeldLanternBeam->SetIntensity(0.0f);
	HeldLanternBeam->SetAttenuationRadius(840.0f);
	HeldLanternBeam->SetInnerConeAngle(3.0f);
	HeldLanternBeam->SetOuterConeAngle(78.0f);
	HeldLanternBeam->SetLightFalloffExponent(2.0f);
	HeldLanternBeam->SetSourceRadius(8.0f);
	HeldLanternBeam->SetSoftSourceRadius(13.0f);
	HeldLanternBeam->SetCastShadows(false);
	HeldLanternBeam->SetCastVolumetricShadow(false);
	HeldLanternBeam->SetAffectGlobalIllumination(false);
	HeldLanternBeam->SetAffectReflection(true);
	// Keep the haze contribution but not a second reflection of the same wick.
	HeldLanternBeam->SetSpecularScale(0.f);
	HeldLanternBeam->SetDiffuseScale(.32f);
	HeldLanternBeam->SetIndirectLightingIntensity(0.0f);
	HeldLanternBeam->SetVisibility(false);

	ReflectionGrade = CreateDefaultSubobject<UPostProcessComponent>(TEXT("CinematicReflectionGrade"));
	ReflectionGrade->SetupAttachment(Root);
	ReflectionGrade->bUnbound = true;
	ReflectionGrade->Priority = 101.0f;
	ReflectionGrade->BlendWeight = 1.0f;
	ReflectionGrade->bEnabled = false;

}

void AAshCinematicLightingRig::BeginPlay()
{
	Super::BeginPlay();
	RefreshCapabilities();
	ResolveEffectiveQuality();
	ApplyQuality();
	RefreshPracticalBindings();
	LogCapabilityReport();
}

void AAshCinematicLightingRig::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Elapsed += DeltaSeconds;

	if (Elapsed >= NextBindingRefresh)
	{
		NextBindingRefresh = Elapsed + 1.5;
		RefreshPracticalBindings();
	}

	const EAshCinematicLightingQuality PreviousQuality = EffectiveQuality;
	ResolveEffectiveQuality();
	if (PreviousQuality != EffectiveQuality)
	{
		ApplyQuality();
	}

	UpdateLighting();
	UpdateDiagnostics();
}

void AAshCinematicLightingRig::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	BoundPawn.Reset();
	WallLampSource.Reset();
	ChapelBrazierSource.Reset();
	SideBrazierSource.Reset();
	HeldLanternSource.Reset();
	Super::EndPlay(EndPlayReason);
}

void AAshCinematicLightingRig::SetQuality(const EAshCinematicLightingQuality NewQuality)
{
	Quality = NewQuality;
	RefreshCapabilities();
	ResolveEffectiveQuality();
	ApplyQuality();
	UpdateLighting();
	LogCapabilityReport();
}

void AAshCinematicLightingRig::SetOptionalHardwareRayTracedShadows(const bool bEnable)
{
	bAllowOptionalHardwareRayTracedShadows = bEnable;
	RefreshCapabilities();
	ApplyQuality();
	UpdateLighting();
	LogCapabilityReport();
}

void AAshCinematicLightingRig::SetDiagnosticsEnabled(const bool bEnable)
{
	bShowDiagnostics = bEnable;
	if (bShowDiagnostics)
	{
		LogCapabilityReport();
	}
}

void AAshCinematicLightingRig::SetRigEnabled(const bool bEnable)
{
	bRigEnabled = bEnable;
	ApplyQuality();
	UpdateLighting();
}

void AAshCinematicLightingRig::SetAtmosphereState(const EAshAtmospherePhase NewPhase, const FAshAtmosphereSkyKey& NewSky)
{
	AtmospherePhase = NewPhase;
	AtmosphereSky = NewSky;
	bHasAtmosphereState = true;
}

void AAshCinematicLightingRig::RefreshCapabilities()
{
	bHardwareRayTracingActive = IsRayTracingEnabled(GMaxRHIShaderPlatform);
	bLumenReflectionActive = IsLumenReflectionActive();
}

void AAshCinematicLightingRig::ResolveEffectiveQuality()
{
	if (!bRigEnabled || Quality == EAshCinematicLightingQuality::Off)
	{
		EffectiveQuality = EAshCinematicLightingQuality::Off;
		return;
	}
	if (Quality != EAshCinematicLightingQuality::Auto)
	{
		EffectiveQuality = Quality;
		return;
	}

	const bool bVolumetric = GetCVarInt(CVars().VolumetricFog, 1) != 0;
	const bool bLumenGI = GetCVarInt(CVars().DynamicGlobalIlluminationMethod, 0) == 1
		&& GetCVarInt(CVars().LumenDiffuseIndirectAllow, 1) != 0;
	const bool bVSM = GetCVarInt(CVars().ShadowVirtualEnable, 1) != 0;

	if (!bVolumetric && !bLumenGI)
	{
		EffectiveQuality = EAshCinematicLightingQuality::Low;
	}
	else if (bLumenGI && bVSM)
	{
		EffectiveQuality = EAshCinematicLightingQuality::High;
	}
	else
	{
		EffectiveQuality = EAshCinematicLightingQuality::Medium;
	}
}

void AAshCinematicLightingRig::ApplyQuality()
{
	ResolveEffectiveQuality();
	const FAshCinematicBudget Budget = MakeBudget(EffectiveQuality);

	ApplyShadowMode(Budget.bChapelShadow);
	ApplyReflectionGrade();
}

void AAshCinematicLightingRig::ApplyShadowMode(const bool bWantChapelShadow)
{
	if (ChapelBrazierBeam)
	{
		bChapelShadowActive = false;
		bDistanceFieldChapelShadowActive = false;
		ChapelBrazierBeam->SetUseRayTracedDistanceFieldShadows(false);
		ChapelBrazierBeam->SetCastRaytracedShadows(ECastRayTracedShadow::Disabled);
		ChapelBrazierBeam->SetCastShadows(false);

		if (bWantChapelShadow && bAllowOptionalHardwareRayTracedShadows && bHardwareRayTracingActive)
		{
			ChapelBrazierBeam->SetUseRayTracedDistanceFieldShadows(false);
			ChapelBrazierBeam->SetCastRaytracedShadows(ECastRayTracedShadow::Enabled);
			ChapelBrazierBeam->SetCastShadows(true);
			bChapelShadowActive = true;
		}
		else if (bWantChapelShadow && bAllowDistanceFieldChapelShadow && IsDistanceFieldShadowAvailable())
		{
			ChapelBrazierBeam->SetUseRayTracedDistanceFieldShadows(true);
			ChapelBrazierBeam->SetCastRaytracedShadows(ECastRayTracedShadow::Disabled);
			ChapelBrazierBeam->SetCastShadows(true);
			bChapelShadowActive = true;
			bDistanceFieldChapelShadowActive = true;
		}

		// Volumetric shadows are intentionally not enabled: the current scene has
		// many non-Nanite meshes and already reports a VSM marking queue overflow.
		ChapelBrazierBeam->SetCastVolumetricShadow(false);
	}

	USpotLightComponent* OtherBeams[] = { WallLampBeam.Get(), SideBrazierBeam.Get(), HeldLanternBeam.Get() };
	for (USpotLightComponent* Beam : OtherBeams)
	{
		if (!Beam)
		{
			continue;
		}
		Beam->SetUseRayTracedDistanceFieldShadows(false);
		Beam->SetCastRaytracedShadows(ECastRayTracedShadow::Disabled);
		Beam->SetCastShadows(false);
		Beam->SetCastVolumetricShadow(false);
	}
}

void AAshCinematicLightingRig::ApplyReflectionGrade()
{
	if (!ReflectionGrade)
	{
		return;
	}

	ReflectionGrade->bEnabled = false;
	if (!bAllowReflectionGrade || !bRigEnabled || EffectiveQuality == EAshCinematicLightingQuality::Off || !bLumenReflectionActive)
	{
		return;
	}

	const FAshCinematicBudget Budget = MakeBudget(EffectiveQuality);
	FPostProcessSettings& Settings = ReflectionGrade->Settings;
	Settings.bOverride_LumenReflectionQuality = true;
	Settings.LumenReflectionQuality = Budget.ReflectionQuality;
	Settings.bOverride_LumenReflectionsScreenTraces = true;
	Settings.LumenReflectionsScreenTraces = Budget.bScreenTraces ? 1 : 0;
	Settings.bOverride_LumenMaxRoughnessToTraceReflections = true;
	Settings.LumenMaxRoughnessToTraceReflections = Budget.MaxRoughness;
	ReflectionGrade->bEnabled = true;
}

void AAshCinematicLightingRig::RefreshPracticalBindings()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	RefreshCapabilities();
	if (Quality == EAshCinematicLightingQuality::Auto)
	{
		const EAshCinematicLightingQuality Previous = EffectiveQuality;
		ResolveEffectiveQuality();
		if (Previous != EffectiveQuality)
		{
			ApplyQuality();
		}
	}

	BoundPawn = Cast<AAshPlayPawn>(UGameplayStatics::GetPlayerPawn(this, 0));

	UPointLightComponent* FoundWallLamp = WallLampSource.Get();
	UPointLightComponent* FoundChapelBrazier = ChapelBrazierSource.Get();
	UPointLightComponent* FoundSideBrazier = SideBrazierSource.Get();
	UPointLightComponent* FoundHeldLantern = HeldLanternSource.Get();

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		TArray<UPointLightComponent*> Lights;
		It->GetComponents<UPointLightComponent>(Lights);
		for (UPointLightComponent* Light : Lights)
		{
			if (!Light || Light->GetOwner() == this)
			{
				continue;
			}

			const FVector Location = Light->GetComponentLocation();
			if (FVector::DistSquared(Location, WallLampLocation) <= SourceMatchToleranceSquared)
			{
				FoundWallLamp = Light;
			}
			else if (FVector::DistSquared(Location, ChapelBrazierLocation) <= SourceMatchToleranceSquared)
			{
				FoundChapelBrazier = Light;
			}
			else if (FVector::DistSquared(Location, SideBrazierLocation) <= SourceMatchToleranceSquared)
			{
				FoundSideBrazier = Light;
			}

			if (Light->GetName().Contains(TEXT("HeldLantern")))
			{
				FoundHeldLantern = Light;
			}
		}
	}

	WallLampSource = FoundWallLamp;
	ChapelBrazierSource = FoundChapelBrazier;
	SideBrazierSource = FoundSideBrazier;
	HeldLanternSource = FoundHeldLantern;

	// Reflect the current renderer setting even if no quality transition occurred.
	ApplyReflectionGrade();
}

float AAshCinematicLightingRig::GetPracticalAmount() const
{
	if (!bHasAtmosphereState)
	{
		return 0.0f;
	}

	const float StarAmount = SmoothStepRange(0.04f, 0.82f, AtmosphereSky.StarIntensity);
	switch (AtmospherePhase)
	{
	case EAshAtmospherePhase::Dusk:
		return FMath::Max(0.42f, StarAmount);
	case EAshAtmospherePhase::Night:
		return 1.0f;
	case EAshAtmospherePhase::Dawn:
		return StarAmount * 0.45f;
	case EAshAtmospherePhase::Failed:
		return FMath::Max(0.58f, StarAmount * 0.75f);
	case EAshAtmospherePhase::Ended:
		return StarAmount * 0.20f;
	case EAshAtmospherePhase::Morning:
	case EAshAtmospherePhase::Day:
	default:
		return 0.0f;
	}
}

void AAshCinematicLightingRig::UpdateBeam(
	USpotLightComponent* Beam,
	UPointLightComponent* Source,
	const bool bSourceVisible,
	const float BudgetIntensity,
	const float BudgetRadius,
	const float BudgetVolumetric,
	const float PracticalAmount,
	const FVector& FixedLocation,
	const FVector& FixedTarget)
{
	if (!Beam)
	{
		return;
	}

	if (!bSourceVisible || PracticalAmount <= 0.01f || BudgetIntensity <= 0.0f)
	{
		Beam->SetVisibility(false);
		return;
	}

	const FVector From = Source ? Source->GetComponentLocation() : FixedLocation;
	const FVector Direction = (FixedTarget - From).GetSafeNormal();
	if (!Direction.IsNearlyZero())
	{
		Beam->SetWorldLocation(From);
		Beam->SetWorldRotation(Direction.Rotation());
	}

	const float SourceStrength = Source
		? FMath::Clamp(Source->Intensity / 1000.0f, 0.15f, 3.0f)
		: 1.0f;
	const float Intensity = FMath::Min(
		MaxPracticalIntensity,
		BudgetIntensity * SourceStrength * PracticalAmount * PracticalIntensityScale);

	Beam->SetLightColor(Source ? Source->GetLightColor() : FLinearColor(1.0f, 0.55f, 0.26f));
	Beam->SetIntensity(Intensity);
	Beam->SetAttenuationRadius(BudgetRadius);
	Beam->SetVolumetricScatteringIntensity(BudgetVolumetric * PracticalAmount);
	Beam->SetVisibility(true);
}

void AAshCinematicLightingRig::UpdateHeldLanternBeam(
	const float BudgetIntensity,
	const float BudgetRadius,
	const float BudgetVolumetric,
	const float PracticalAmount)
{
	if (!HeldLanternBeam)
	{
		return;
	}

	UPointLightComponent* Source = HeldLanternSource.Get();
	if (!Source || !Source->IsVisible() || PracticalAmount <= 0.01f || BudgetIntensity <= 0.0f)
	{
		HeldLanternBeam->SetVisibility(false);
		return;
	}

	const FVector From = Source->GetComponentLocation();
	FVector Forward = Source->GetForwardVector();
	if (const AAshPlayPawn* Pawn = BoundPawn.Get())
	{
		Forward = Pawn->GetActorForwardVector();
	}
	const FVector Target = From + Forward.GetSafeNormal() * 650.0f - FVector(0.0f, 0.0f, 140.0f);
	const FVector Direction = (Target - From).GetSafeNormal();
	if (!Direction.IsNearlyZero())
	{
		HeldLanternBeam->SetWorldLocation(From);
		HeldLanternBeam->SetWorldRotation(Direction.Rotation());
	}

	const float SourceStrength = FMath::Clamp(Source->Intensity / 1000.0f, 0.15f, 3.0f);
	HeldLanternBeam->SetLightColor(Source->GetLightColor());
	HeldLanternBeam->SetIntensity(FMath::Min(
		MaxPracticalIntensity,
		0.18f * BudgetIntensity * SourceStrength * PracticalAmount * PracticalIntensityScale));
	HeldLanternBeam->SetAttenuationRadius(BudgetRadius);
	HeldLanternBeam->SetVolumetricScatteringIntensity(BudgetVolumetric * PracticalAmount);
	HeldLanternBeam->SetVisibility(true);
}

void AAshCinematicLightingRig::UpdateLighting()
{
	const FAshCinematicBudget Budget = MakeBudget(EffectiveQuality);
	const float PracticalAmount = GetPracticalAmount();

	const AAshPlayPawn* Pawn = BoundPawn.Get();
	const Ashen::FDayState* Day = Pawn ? &Pawn->DayState() : nullptr;
	const bool bChapelDoorOpen = !bRequireChapelDoorOpen
		|| (Day ? Day->Doors.ChapelFront : !bAutoFollowGameplay);
	const bool bChapelVisible = ChapelBrazierSource.IsValid() && ChapelBrazierSource->IsVisible()
		&& bChapelDoorOpen
		&& (!bAutoFollowGameplay || !Day || Day->Braziers.Chapel > 0.0);

	if (!Budget.bChapelBeam)
	{
		if (ChapelBrazierBeam)
		{
			ChapelBrazierBeam->SetVisibility(false);
		}
	}
	else
	{
		UpdateBeam(
			ChapelBrazierBeam,
			ChapelBrazierSource.Get(),
			bChapelVisible,
			Budget.ChapelBeamIntensity,
			Budget.ChapelBeamRadius,
			Budget.ChapelBeamVolumetric,
			PracticalAmount,
			ChapelBrazierLocation,
			ChapelDoorTarget);
	}

	const bool bLampVisible = WallLampSource.IsValid() && WallLampSource->IsVisible()
		&& (!bAutoFollowGameplay || !Day || Day->LampBurn > 0.0);
	const bool bSideVisible = SideBrazierSource.IsValid() && SideBrazierSource->IsVisible()
		&& (!bAutoFollowGameplay || !Day || Day->Braziers.Side > 0.0);

	if (!Budget.bWallBeam)
	{
		if (WallLampBeam)
		{
			WallLampBeam->SetVisibility(false);
		}
	}
	else
	{
		UpdateBeam(
			WallLampBeam,
			WallLampSource.Get(),
			bLampVisible,
			Budget.WallBeamIntensity,
			Budget.WallBeamRadius,
			Budget.WallBeamVolumetric,
			PracticalAmount,
			WallLampLocation,
			WallLampTarget);
	}

	if (!Budget.bSideBrazierBeam)
	{
		if (SideBrazierBeam)
		{
			SideBrazierBeam->SetVisibility(false);
		}
	}
	else
	{
		UpdateBeam(
			SideBrazierBeam,
			SideBrazierSource.Get(),
			bSideVisible,
			Budget.SideBeamIntensity,
			Budget.SideBeamRadius,
			Budget.SideBeamVolumetric,
			PracticalAmount,
			SideBrazierLocation,
			SideBrazierTarget);
	}

	if (!Budget.bHeldLanternBeam)
	{
		if (HeldLanternBeam)
		{
			HeldLanternBeam->SetVisibility(false);
		}
	}
	else
	{
		const bool bHeldVisible = HeldLanternSource.IsValid() && HeldLanternSource->IsVisible()
			&& (!bAutoFollowGameplay || !Day || (Day->HasLantern && Day->LanternOn));
		if (!bHeldVisible)
		{
			HeldLanternBeam->SetVisibility(false);
		}
		else
		{
			UpdateHeldLanternBeam(
				Budget.HeldBeamIntensity,
				Budget.HeldBeamRadius,
				Budget.HeldBeamVolumetric,
				PracticalAmount);
		}
	}
}

float AAshCinematicLightingRig::GetVolumetricFogScale() const
{
	if (!bRigEnabled)
	{
		return 1.0f;
	}
	return MakeBudget(EffectiveQuality).VolumetricScale;
}

float AAshCinematicLightingRig::GetVolumetricFogDistance() const
{
	if (!bRigEnabled)
	{
		return 18000.0f;
	}
	return MakeBudget(EffectiveQuality).VolumetricDistance;
}

float AAshCinematicLightingRig::GetVolumetricFogStartDistance() const
{
	if (!bRigEnabled)
	{
		return 500.0f;
	}
	return MakeBudget(EffectiveQuality).VolumetricStartDistance;
}

void AAshCinematicLightingRig::UpdateDiagnostics()
{
	if (!bShowDiagnostics || Elapsed < NextDiagnostics || !GEngine)
	{
		return;
	}
	NextDiagnostics = Elapsed + 1.0;
	GEngine->AddOnScreenDebugMessage(
		static_cast<int32>(GetTypeHash(this)),
		1.1f,
		FColor::Cyan,
		GetCapabilityReport(),
		false,
		FVector2D(1.0f, 1.0f));
}

FString AAshCinematicLightingRig::QualityName(const EAshCinematicLightingQuality InQuality) const
{
	switch (InQuality)
	{
	case EAshCinematicLightingQuality::Off: return TEXT("Off");
	case EAshCinematicLightingQuality::Low: return TEXT("Low");
	case EAshCinematicLightingQuality::Medium: return TEXT("Medium");
	case EAshCinematicLightingQuality::High: return TEXT("High");
	case EAshCinematicLightingQuality::Cinematic: return TEXT("Cinematic");
	case EAshCinematicLightingQuality::Auto:
	default: return TEXT("Auto");
	}
}

FString AAshCinematicLightingRig::GetCapabilityReport() const
{
	const int32 ProjectRayTracing = GetCVarInt(CVars().RayTracing, 0);
	const int32 PlatformRayTracing = RHISupportsRayTracing(GMaxRHIShaderPlatform) ? 1 : 0;
	const int32 RuntimeRayTracing = IsRayTracingEnabled(GMaxRHIShaderPlatform) ? 1 : 0;
	const int32 ShaderRayTracing = GRHISupportsRayTracingShaders ? 1 : 0;
	const int32 InlineRayTracing = GRHISupportsInlineRayTracing ? 1 : 0;
	const int32 LumenGI = GetCVarInt(CVars().DynamicGlobalIlluminationMethod, 0) == 1
		&& GetCVarInt(CVars().LumenDiffuseIndirectAllow, 1) != 0;
	const int32 LumenReflections = bLumenReflectionActive ? 1 : 0;
	const int32 LumenHwRt = GetCVarInt(CVars().LumenHardwareRayTracing, 1);
	const int32 VolumetricFog = GetCVarInt(CVars().VolumetricFog, 1);
	const int32 VSM = GetCVarInt(CVars().ShadowVirtualEnable, 1);
	const int32 NonNaniteCoarse = GetCVarInt(CVars().ShadowVirtualNonNaniteIncludeInCoarsePages, 1);
	const int32 DistanceFields = IsDistanceFieldShadowAvailable() ? 1 : 0;
	const AAshAtmosphereDirector* Director = Cast<AAshAtmosphereDirector>(GetOwner());
	const float DuskSkyFillEV = Director ? Director->GetAppliedDuskSkyFillEV() : 0.0f;
	const int32 DuskSkyFill = DuskSkyFillEV > 0.01f ? 1 : 0;
	const int32 ChapelSource = ChapelBrazierSource.IsValid() && ChapelBrazierSource->IsVisible() ? 1 : 0;
	const int32 WallSource = WallLampSource.IsValid() && WallLampSource->IsVisible() ? 1 : 0;
	const int32 SideSource = SideBrazierSource.IsValid() && SideBrazierSource->IsVisible() ? 1 : 0;
	const int32 HeldSource = HeldLanternSource.IsValid() && HeldLanternSource->IsVisible() ? 1 : 0;

	return FString::Printf(
		TEXT("AshCinematicLighting quality=%s effective=%s phase=%d practical=%.2f "
			"RT[project=%d runtime=%d platform=%d shader=%d inline=%d] "
			"Lumen[gi=%d reflections=%d hwrtCfg=%d] VSM[on=%d nonNaniteCoarse=%d] DF=%d "
			"chapelShadowCfg=%d dfChapelShadowCfg=%d "
			"volumetric=%d fogScale=%.2f duskSkyFill=%d ev=%.2f "
			"sources[chapel=%d wall=%d side=%d held=%d]"),
		*QualityName(Quality),
		*QualityName(EffectiveQuality),
		static_cast<int32>(AtmospherePhase),
		GetPracticalAmount(),
		ProjectRayTracing,
		RuntimeRayTracing,
		PlatformRayTracing,
		ShaderRayTracing,
		InlineRayTracing,
		LumenGI ? 1 : 0,
		LumenReflections,
		LumenHwRt,
		VSM,
		NonNaniteCoarse,
		DistanceFields,
		bChapelShadowActive ? 1 : 0,
		bDistanceFieldChapelShadowActive ? 1 : 0,
		VolumetricFog,
		GetVolumetricFogScale(),
		DuskSkyFill,
		DuskSkyFillEV,
		ChapelSource,
		WallSource,
		SideSource,
		HeldSource);
}

void AAshCinematicLightingRig::LogCapabilityReport()
{
	UE_LOG(LogTemp, Display, TEXT("AshCinematicLighting: %s"), *GetCapabilityReport());
}

#if !UE_BUILD_SHIPPING
namespace
{
AAshCinematicLightingRig* FindConsoleRig()
{
	if (!GEngine)
	{
		return nullptr;
	}
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		UWorld* World = Context.World();
		if (!World)
		{
			continue;
		}
		TActorIterator<AAshCinematicLightingRig> ExistingRig(World);
		if (ExistingRig)
		{
			return *ExistingRig;
		}
	}
	return nullptr;
}

void ConsoleReport()
{
	if (AAshCinematicLightingRig* Rig = FindConsoleRig())
	{
		Rig->LogCapabilityReport();
	}
}

void ConsoleQuality(const TArray<FString>& Args)
{
	AAshCinematicLightingRig* Rig = FindConsoleRig();
	if (!Rig)
	{
		return;
	}
	if (Args.IsEmpty())
	{
		UE_LOG(LogTemp, Display, TEXT("Ash.CinematicLighting.Quality expects 0..5 (0 Auto, 1 Off, 2 Low, 3 Medium, 4 High, 5 Cinematic)"));
		return;
	}
	const int32 Value = FMath::Clamp(FCString::Atoi(*Args[0]), 0, 5);
	Rig->SetQuality(static_cast<EAshCinematicLightingQuality>(Value));
}

void ConsoleDebug(const TArray<FString>& Args)
{
	AAshCinematicLightingRig* Rig = FindConsoleRig();
	if (!Rig)
	{
		return;
	}
	const bool bEnable = Args.IsEmpty() || FCString::Atoi(*Args[0]) != 0;
	Rig->SetDiagnosticsEnabled(bEnable);
}

void ConsoleRTShadows(const TArray<FString>& Args)
{
	AAshCinematicLightingRig* Rig = FindConsoleRig();
	if (!Rig)
	{
		return;
	}
	const bool bEnable = Args.IsEmpty() || FCString::Atoi(*Args[0]) != 0;
	Rig->SetOptionalHardwareRayTracedShadows(bEnable);
}

FAutoConsoleCommand CinematicLightingReportCommand(
	TEXT("Ash.CinematicLighting.Report"),
	TEXT("Logs the current Ash cinematic lighting quality, renderer capability and source binding state."),
	FConsoleCommandDelegate::CreateStatic(&ConsoleReport));

FAutoConsoleCommand CinematicLightingQualityCommand(
	TEXT("Ash.CinematicLighting.Quality"),
	TEXT("Sets Ash cinematic lighting quality: 0 Auto, 1 Off, 2 Low, 3 Medium, 4 High, 5 Cinematic."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&ConsoleQuality));

FAutoConsoleCommand CinematicLightingDebugCommand(
	TEXT("Ash.CinematicLighting.Debug"),
	TEXT("Toggles the on-screen Ash cinematic lighting capability report."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&ConsoleDebug));

FAutoConsoleCommand CinematicLightingRTShadowsCommand(
	TEXT("Ash.CinematicLighting.RTShadows"),
	TEXT("Opts the chapel threshold beam into hardware RT shadows when the current process already has RT active."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&ConsoleRTShadows));
}
#endif
