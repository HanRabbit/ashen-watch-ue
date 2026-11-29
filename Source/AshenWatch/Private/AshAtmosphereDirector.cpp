#include "AshAtmosphereDirector.h"

#include "AshAtmosphereAudioComponent.h"
#include "AshAshFall.h"
#include "AshCinematicLighting.h"
#include "AshAtmosphereVfxComponent.h"
#include "AshDay.h"
#include "AshGatehouseDaylight.h"
#include "Camera/PlayerCameraManager.h"
#include "AshGhost.h"
#include "AshPlayPawn.h"
#include "AshTraversal.h"
#include "AshWindChain.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/TextureCube.h"
#include "HAL/IConsoleManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
FLinearColor LerpColor(const FLinearColor& A, const FLinearColor& B, const float T)
{
	return A + (B - A) * T;
}

FVector SimToUe(const double X, const double Y, const double Z)
{
	// Source sim metres: X east, Y up, Z north. UE: X east, Y south, Z up, cm.
	return FVector(X * 100.0, -Z * 100.0, Y * 100.0);
}

bool IsLikelyThreeActor(const AActor* Actor)
{
	return Actor && (Actor->GetActorNameOrLabel().Contains(TEXT("Three")) || Actor->GetName().Contains(TEXT("Three")));
}

bool IsNearKnownFire(const FVector& Location)
{
	static const FVector Anchors[] = {
		FVector(-272.0f, 440.0f, 58.0f),
		FVector(-500.0f, -2880.0f, 270.0f),
		FVector(2700.0f, -1850.0f, 145.0f),
		FVector(-920.0f, -1400.0f, 500.0f),
	};
	for (const FVector& Anchor : Anchors)
	{
		if (FVector::DistSquared(Location, Anchor) < FMath::Square(35.0f))
		{
			return true;
		}
	}
	return false;
}
}

AAshAtmosphereDirector::AAshAtmosphereDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	CreateDefaultSubobject<UAshGatehouseDaylight>(TEXT("GatehouseDaylight"));

	Audio = CreateDefaultSubobject<UAshAtmosphereAudioComponent>(TEXT("AshAtmosphereAudio"));

	Vfx = CreateDefaultSubobject<UAshAtmosphereVfxComponent>(TEXT("AshAtmosphereVfx"));
	Vfx->SetupAttachment(Root);

	HeightFog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("AshHeightFog"));
	HeightFog->SetupAttachment(Root);
	HeightFog->SetMobility(EComponentMobility::Movable);
	HeightFog->SetFogDensity(0.028f);
	HeightFog->SetFogHeightFalloff(0.18f);
	HeightFog->SetFogMaxOpacity(0.88f);
	HeightFog->SetStartDistance(600.0f);
	HeightFog->SetEndDistance(16000.0f);
	HeightFog->SetVolumetricFog(true);
	HeightFog->SetVolumetricFogScatteringDistribution(0.22f);
	HeightFog->SetVolumetricFogExtinctionScale(0.58f);
	HeightFog->SetVolumetricFogDistance(18000.0f);
	HeightFog->SetVolumetricFogStartDistance(500.0f);

	// Ground mist: a second, steep height layer. It pools in the court and under the
	// arcades without hazing the keep or the sky; the first layer keeps the distance.
	HeightFog->SecondFogData.FogDensity = 0.0f;
	HeightFog->SecondFogData.FogHeightFalloff = 1.6f;
	HeightFog->SecondFogData.FogHeightOffset = -40.0f;

	AshFall = CreateDefaultSubobject<UAshAshFallComponent>(TEXT("AshFall"));
	AshFall->SetupAttachment(Root);

	PostProcess = CreateDefaultSubobject<UPostProcessComponent>(TEXT("AshPostProcess"));
	PostProcess->SetupAttachment(Root);
	PostProcess->bUnbound = true;
	PostProcess->bEnabled = true;
	PostProcess->Priority = 100.0f;
	PostProcess->BlendWeight = 1.0f;

	StarDome = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AshStarDome"));
	StarDome->SetupAttachment(Root);
	StarDome->SetMobility(EComponentMobility::Movable);
	StarDome->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	StarDome->SetGenerateOverlapEvents(false);
	StarDome->SetCastShadow(false);
	StarDome->SetReceivesDecals(false);
	StarDome->bAffectDistanceFieldLighting = false;
	StarDome->bAffectDynamicIndirectLighting = false;
	StarDome->SetVisibleInRayTracing(false);
	StarDome->SetRelativeScale3D(FVector(30000.0f));
	StarDome->SetVisibility(false);

	ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMesh.Succeeded())
	{
		StarDome->SetStaticMesh(SphereMesh.Object);
	}
	ConstructorHelpers::FObjectFinder<UMaterialInterface> StarMaterial(
		TEXT("/Game/ThreePlayable/Atmosphere/Materials/M_AshWeatherSky.M_AshWeatherSky"));
	if (StarMaterial.Succeeded())
	{
		StarDome->SetMaterial(0, StarMaterial.Object);
	}

	OwnedSkyAtmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("AshSkyAtmosphereFallback"));
	OwnedSkyAtmosphere->SetupAttachment(Root);
	OwnedSkyAtmosphere->SetMobility(EComponentMobility::Movable);
	OwnedSkyAtmosphere->SetRayleighScatteringScale(0.0331f);
	OwnedSkyAtmosphere->SetMieScatteringScale(0.004f);
	OwnedSkyAtmosphere->SetMieAnisotropy(0.80f);
	OwnedSkyAtmosphere->SetVisibility(false);

	OwnedSkyKeyLight = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("AshSkyKeyFallback"));
	OwnedSkyKeyLight->SetupAttachment(Root);
	OwnedSkyKeyLight->SetMobility(EComponentMobility::Movable);
	OwnedSkyKeyLight->SetAtmosphereSunLight(true);
	OwnedSkyKeyLight->SetAtmosphereSunLightIndex(0);
	OwnedSkyKeyLight->SetIntensity(8.8f);
	OwnedSkyKeyLight->SetLightColor(FLinearColor(1.0f, 0.89f, 0.76f));
	OwnedSkyKeyLight->SetCastShadows(true);
	OwnedSkyKeyLight->SetVisibility(false);

	OwnedSkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("AshSkyLightFallback"));
	OwnedSkyLight->SetupAttachment(Root);
	OwnedSkyLight->SetMobility(EComponentMobility::Movable);
	OwnedSkyLight->bRealTimeCapture = true;
	OwnedSkyLight->bLowerHemisphereIsBlack = true;
	OwnedSkyLight->SetIntensity(1.65f);
	OwnedSkyLight->SetVisibility(false);
	ConstructorHelpers::FObjectFinder<UTextureCube> Probe(TEXT("/Game/ThreePlayable/Atmosphere/Textures/AshDayProbe.AshDayProbe"));
	DayEnvironment = Probe.Object;

	CurrentSky = AshAtmosphere::EvaluateSky(EAshAtmospherePhase::Morning, 0.0, 0.0);
	SmoothedFireBoost = FireBoost;
}

void AAshAtmosphereDirector::BeginPlay()
{
	Super::BeginPlay();

	if (StarDome && StarDome->GetMaterial(0))
	{
		StarDomeMaterial = UMaterialInstanceDynamic::Create(StarDome->GetMaterial(0), this);
		if (StarDomeMaterial)
		{
			StarDome->SetMaterial(0, StarDomeMaterial);
		}
	}

	RefreshSceneBindings();
	EnsureCinematicLightingRig();
	MountWeatherPassage();
	if (bAutoBindFireLights)
	{
		AutoBindFireLights();
	}

	if (bAutoFollowAshDayPawn)
	{
		if (const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
		{
			if (const AAshPlayPawn* Pawn = Cast<AAshPlayPawn>(PC->GetPawn()))
			{
				ApplyDayState(Pawn->DayState(), 0.0f);
			}
		}
	}

	UpdateSky(0.0f);
	UpdateCinematicLighting(0.0f);
	UpdateAshFall();
	UpdateWeatherPassage();
	UpdateFog(0.0f);
	UpdatePostProcess();
	UpdateStarDome();
	UpdateFireLights(0.0f);
	SyncAudioFromPawnOrFallback(0.0f);
}

void AAshAtmosphereDirector::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Elapsed += DeltaSeconds;

	if (bAutoFollowAshDayPawn)
	{
		if (const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
		{
			if (const AAshPlayPawn* Pawn = Cast<AAshPlayPawn>(PC->GetPawn()))
			{
				ApplyDayState(Pawn->DayState(), DeltaSeconds);
			}
		}
	}
	else
	{
		ActivePhase = ManualPhase;
		ActiveClock = ManualPhaseClock;
		DawnAge = ManualDawnAge;
		if (ActivePhase == EAshAtmospherePhase::Dawn || ActivePhase == EAshAtmospherePhase::Ended)
		{
			DawnAge = FMath::Min(5.0f, DawnAge + DeltaSeconds);
		}
	}

	if (Elapsed >= NextSceneRefresh)
	{
		NextSceneRefresh = Elapsed + FMath::Max(0.1f, SceneRefreshInterval);
		if (bAutoBindScene && (!BoundSkyKeyLight.IsValid() || !BoundSkyAtmosphere.IsValid() || !BoundSkyLight.IsValid()))
		{
			RefreshSceneBindings();
		}
		if (bAutoBindFireLights)
		{
			AutoBindFireLights();
		}
	}

	UpdateSky(DeltaSeconds);
	UpdateCinematicLighting(DeltaSeconds);
	UpdateFog(DeltaSeconds);
	UpdateAshFall();
	UpdateWeatherPassage();
	// The active camera can clear a doorway before the walker's feet. Meter in
	// logarithmic luminance so a threshold is a gradual eye response, not a zone cut.
	if (auto* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		const FVector Eye = Camera->GetCameraLocation();
        const auto* Player = Cast<AAshPlayPawn>(UGameplayStatics::GetPlayerPawn(this, 0));
        const float Twilight = FMath::SmoothStep(.035f, .18f, CurrentSky.StarIntensity);
        const float Aperture = Twilight * AshAtmosphere::GatehouseExteriorView(Eye, Camera->GetCameraRotation().Vector(),
            Player ? Player->GatehouseLeafAmount() : 0.f);
        ExteriorViewWeight = FMath::Lerp(ExteriorViewWeight, Aperture, 1.f - FMath::Exp(-2.4f * DeltaSeconds));
        const float Room = AshAtmosphere::ShelterMeterTarget(Eye, CurrentSky.StarIntensity);
        const float Target = FMath::Lerp(Room, FMath::Max(Room, .205f), Aperture);
		MeterFloor = AshAtmosphere::ApproachMeter(MeterFloor, Target, DeltaSeconds);
	}
	UpdatePostProcess();
	UpdateStarDome();
	UpdateFireLights(DeltaSeconds);
	UpdateDampness();
	SyncAudioFromPawnOrFallback(DeltaSeconds);
}

void AAshAtmosphereDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ReleaseCloudReceiver();
	FireLights.Reset();
	if (CinematicLightingRig && CinematicLightingRig->GetOwner() == this)
	{
		CinematicLightingRig->Destroy();
	}
	CinematicLightingRig = nullptr;
	Super::EndPlay(EndPlayReason);
}

void AAshAtmosphereDirector::SetManualPhase(
	const EAshAtmospherePhase NewPhase,
	const float NewPhaseClock,
	const float NewDawnAge)
{
	bAutoFollowAshDayPawn = false;
	ManualPhase = NewPhase;
	ManualPhaseClock = NewPhaseClock;
	ManualDawnAge = NewDawnAge;
	ActivePhase = NewPhase;
	ActiveClock = NewPhaseClock;
	DawnAge = NewDawnAge;
	if (CinematicLightingRig)
	{
		CinematicLightingRig->bAutoFollowGameplay = false;
	}
}

void AAshAtmosphereDirector::SetAutoFollowAshDay(const bool bEnable)
{
	bAutoFollowAshDayPawn = bEnable;
	if (CinematicLightingRig)
	{
		CinematicLightingRig->bAutoFollowGameplay = bEnable;
	}
}

AAshCinematicLightingRig* AAshAtmosphereDirector::GetCinematicLightingRig() const
{
	return CinematicLightingRig.Get();
}

void AAshAtmosphereDirector::RefreshSceneBindings()
{
	BindAuthoredScene();
	ActivateBindings();
}

void AAshAtmosphereDirector::EnsureCinematicLightingRig()
{
	if (!bEnableCinematicLightingRig)
	{
		if (CinematicLightingRig && CinematicLightingRig->IsRigEnabled())
		{
			CinematicLightingRig->SetRigEnabled(false);
		}
		return;
	}

	if (!IsValid(CinematicLightingRig))
	{
		CinematicLightingRig = nullptr;
	}
	if (CinematicLightingRig)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	TActorIterator<AAshCinematicLightingRig> ExistingRig(World);
	if (ExistingRig)
	{
		CinematicLightingRig = *ExistingRig;
		CinematicLightingRig->bAutoFollowGameplay = bAutoFollowAshDayPawn;
		return;
	}

	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;
	CinematicLightingRig = World->SpawnActor<AAshCinematicLightingRig>(
		AAshCinematicLightingRig::StaticClass(),
		GetActorTransform(),
		Params);

	if (CinematicLightingRig)
	{
		CinematicLightingRig->bAutoFollowGameplay = bAutoFollowAshDayPawn;
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("AshAtmosphereDirector: could not spawn AshCinematicLightingRig"));
	}
}

void AAshAtmosphereDirector::UpdateCinematicLighting(const float DeltaSeconds)
{
	(void)DeltaSeconds;
	if (!bEnableCinematicLightingRig)
	{
		if (CinematicLightingRig && CinematicLightingRig->IsRigEnabled())
		{
			CinematicLightingRig->SetRigEnabled(false);
		}
		return;
	}

	EnsureCinematicLightingRig();
	if (CinematicLightingRig)
	{
		if (!CinematicLightingRig->IsRigEnabled())
		{
			CinematicLightingRig->SetRigEnabled(true);
		}
		CinematicLightingRig->SetAtmosphereState(ActivePhase, CurrentSky);
	}
}

void AAshAtmosphereDirector::BindAuthoredScene()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (!BoundSkyKeyLight.IsValid())
	{
		UDirectionalLightComponent* Best = nullptr;
		for (TActorIterator<ADirectionalLight> It(World); It; ++It)
		{
			UDirectionalLightComponent* Candidate = It->FindComponentByClass<UDirectionalLightComponent>();
			if (!Candidate)
			{
				continue;
			}
			if (!Best || IsLikelyThreeActor(*It))
			{
				Best = Candidate;
			}
		}
		BoundSkyKeyLight = Best;
	}

	if (!BoundSkyAtmosphere.IsValid())
	{
		USkyAtmosphereComponent* Best = nullptr;
		for (TActorIterator<ASkyAtmosphere> It(World); It; ++It)
		{
			if (USkyAtmosphereComponent* Candidate = It->GetComponent())
			{
				if (!Best || IsLikelyThreeActor(*It))
				{
					Best = Candidate;
				}
			}
		}
		BoundSkyAtmosphere = Best;
	}

	if (!BoundSkyLight.IsValid())
	{
		USkyLightComponent* Best = nullptr;
		for (TActorIterator<ASkyLight> It(World); It; ++It)
		{
			if (USkyLightComponent* Candidate = It->GetLightComponent())
			{
				if (!Best || IsLikelyThreeActor(*It))
				{
					Best = Candidate;
				}
			}
		}
		BoundSkyLight = Best;
	}
}

void AAshAtmosphereDirector::ActivateBindings()
{
	UDirectionalLightComponent* Key = BoundSkyKeyLight.Get();
	if (!Key && bAllowOwnedLightingFallbacks)
	{
		Key = OwnedSkyKeyLight;
	}
	if (OwnedSkyKeyLight)
	{
		OwnedSkyKeyLight->SetVisibility(Key == OwnedSkyKeyLight);
	}

	USkyAtmosphereComponent* Atmosphere = BoundSkyAtmosphere.Get();
	if (!Atmosphere && bAllowOwnedLightingFallbacks)
	{
		Atmosphere = OwnedSkyAtmosphere;
	}
	if (OwnedSkyAtmosphere)
	{
		OwnedSkyAtmosphere->SetVisibility(Atmosphere == OwnedSkyAtmosphere);
	}

	USkyLightComponent* SkyLight = BoundSkyLight.Get();
	if (!SkyLight && bAllowOwnedLightingFallbacks)
	{
		SkyLight = OwnedSkyLight;
	}
	if (SkyLight && DayEnvironment && (SkyLight->SourceType != SLS_SpecifiedCubemap || SkyLight->Cubemap != DayEnvironment))
	{
		// SceneView captures a source-free overcast day once. Re-capturing the lit sunset disc
		// added a second warm key while the night lost virtually all broad sky fill.
		SkyLight->SetRealTimeCaptureEnabled(false);
		SkyLight->SourceType = SLS_SpecifiedCubemap;
		SkyLight->SetCubemap(DayEnvironment);
	}
	if (OwnedSkyLight)
	{
		OwnedSkyLight->SetVisibility(SkyLight == OwnedSkyLight);
	}

	if (HeightFog)
	{
		HeightFog->SetVisibility(bEnableRuntimeFog);
	}
}

void AAshAtmosphereDirector::ApplyDayState(const Ashen::FDayState& Day, const float DeltaSeconds)
{
	ActiveClock = static_cast<float>(Day.Clock);
	// Unshielding the wick trades oil for reach. Scale the bound gameplay light
	// inside its flicker update rather than racing a second setter in the pawn.
	const float Oil = Day.LanternOil < 16. ? FMath::Lerp(.65f, 1.f, float(FMath::Max(0., Day.LanternOil) / 16.)) : 1.f;
	const float TargetLamp = (Day.LanternRaised ? 2.25f : 1.f) * Oil;
	LanternOutputScale = DeltaSeconds > 0.f ? FMath::Lerp(LanternOutputScale, TargetLamp, 1.f - FMath::Exp(-7.f * DeltaSeconds)) : TargetLamp;
	switch (Day.Phase)
	{
	case Ashen::EDayPhase::Tutorial:
		ActivePhase = EAshAtmospherePhase::Morning;
		DawnAge = 0.0f;
		break;
	case Ashen::EDayPhase::Day:
		ActivePhase = EAshAtmospherePhase::Day;
		DawnAge = 0.0f;
		break;
	case Ashen::EDayPhase::Dusk:
		ActivePhase = EAshAtmospherePhase::Dusk;
		DawnAge = 0.0f;
		break;
	case Ashen::EDayPhase::Night:
		ActivePhase = EAshAtmospherePhase::Night;
		DawnAge = 0.0f;
		break;
	case Ashen::EDayPhase::Dawn:
		ActivePhase = EAshAtmospherePhase::Dawn;
		DawnAge = FMath::Min(5.0f, DawnAge + DeltaSeconds);
		break;
	case Ashen::EDayPhase::Ended:
		ActivePhase = EAshAtmospherePhase::Ended;
		DawnAge = FMath::Min(5.0f, DawnAge + DeltaSeconds);
		break;
	case Ashen::EDayPhase::Failed:
		ActivePhase = EAshAtmospherePhase::Failed;
		break;
	default:
		break;
	}

	bAudioHearthLit = Day.Hearth.Lit;
}

void AAshAtmosphereDirector::UpdateSky(const float DeltaSeconds)
{
	AppliedDuskSkyFillEV = 0.0f;
	FAshAtmosphereSkyKey Target = AshAtmosphere::EvaluateSky(ActivePhase, ActiveClock, DawnAge);
	if (!bHasAppliedSky || DeltaSeconds <= 0.0f)
	{
		CurrentSky = Target;
		bHasAppliedSky = true;
	}
	else
	{
		const float Alpha = 1.0f - FMath::Exp(-7.0f * DeltaSeconds);
		const float Presence = Target.KeyPresence;
		CurrentSky = AshAtmosphere::BlendSkyKeys(CurrentSky, Target, Alpha, false);
		CurrentSky.KeyPresence = Presence;
	}

	UDirectionalLightComponent* Key = BoundSkyKeyLight.Get();
	if (!Key && bAllowOwnedLightingFallbacks)
	{
		Key = OwnedSkyKeyLight;
	}
	if (Key)
	{
		const FVector TowardSource = CurrentSky.SunDirection.GetSafeNormal();
		const FRotator Rotation = FRotationMatrix::MakeFromX(-TowardSource).Rotator();
		Key->SetWorldRotation(Rotation);
		// The authored light is the colour at the receiver; the new dome already draws the disc.
		// Applying extraterrestrial-to-ground transmittance a second time made stone glow orange.
		Key->SetAtmosphereSunLight(false);
		Key->SetAtmosphereSunLightIndex(0);
		// Stored UE sky keys use the original 10x preview-lux convention. When the sky is
		// source-linear radiance, use the Web direct/indirect ratio rather than baking in that gain.
		// KeyGain is the UE look layer: a key that actually out-weighs the sky fill, so
		// stone reads as lit planes and cast shadows instead of an even grey wash.
		const float LookKey = IsLensDetailed() ? FMath::Max(1.0f, CurrentSky.KeyGain) : 1.0f;
		Key->SetIntensity(FMath::Max(0.0f, CurrentSky.SunIntensity) * .1f * LookKey);
		Key->SetLightColor(CurrentSky.SunColor);
		ApplyKeyDetail(Key);
		Key->SetLightSourceAngle(FMath::Max(0.1f, CurrentSky.LightSourceAngle));
		// The air should not take the whole key gain, or every window becomes a searchlight:
		// shafts brighten by about a third of the extra key.
		Key->SetVolumetricScatteringIntensity(FMath::Max(0.0f, CurrentSky.VolumetricScattering) * (1.0f + (LookKey - 1.0f) * 0.32f) / LookKey);
		Key->SetVisibility(CurrentSky.SunIntensity > 0.01f);
	}

	USkyAtmosphereComponent* Atmosphere = BoundSkyAtmosphere.Get();
	if (!Atmosphere && bAllowOwnedLightingFallbacks)
	{
		Atmosphere = OwnedSkyAtmosphere;
	}
	if (Atmosphere)
	{
		Atmosphere->SetRayleighScatteringScale(CurrentSky.RayleighScale);
		Atmosphere->SetMieScatteringScale(CurrentSky.MieScale);
		Atmosphere->SetMieAnisotropy(CurrentSky.MieAnisotropy);
		Atmosphere->SetSkyLuminanceFactor(FLinearColor(
			CurrentSky.SkyLuminanceScale,
			CurrentSky.SkyLuminanceScale,
			CurrentSky.SkyLuminanceScale,
			1.0f));
		Atmosphere->SetSkyAndAerialPerspectiveLuminanceFactor(FLinearColor(
			CurrentSky.SkyLuminanceScale,
			CurrentSky.SkyLuminanceScale,
			CurrentSky.SkyLuminanceScale,
			1.0f));
		Atmosphere->SetAerialPespectiveViewDistanceScale(CurrentSky.AerialPerspectiveScale);
		Atmosphere->SetHeightFogContribution(0.6f);
	}

	USkyLightComponent* SkyLight = BoundSkyLight.Get();
	if (!SkyLight && bAllowOwnedLightingFallbacks)
	{
		SkyLight = OwnedSkyLight;
	}
	if (SkyLight)
	{
		// Web supplies a hemisphere irradiance term in addition to the neutral PMREM.
		// Convert the diffuse level of the grey probe (~0.42) to a unit-irradiance source.
		const float BaseSkyIntensity = CurrentSky.SkyLightIntensity * (DayEnvironment ? 2.35f : 1.f);
		float DuskSkyFillAmount = 0.0f;
		if (ActivePhase == EAshAtmospherePhase::Dusk)
		{
			DuskSkyFillAmount = 1.0f - AshAtmosphere::SmoothStep01(
				(CurrentSky.StarIntensity - 0.82f) / 0.175f);
		}
		else if (ActivePhase == EAshAtmospherePhase::Day)
		{
			DuskSkyFillAmount = AshAtmosphere::SmoothStep01((CurrentSky.StarIntensity - 0.005f) / 0.175f);
		}

		float DuskQualityScale = 0.0f;
		if (CinematicLightingRig && bEnableCinematicLightingRig)
		{
			switch (CinematicLightingRig->GetEffectiveQuality())
			{
			case EAshCinematicLightingQuality::Low: DuskQualityScale = 0.50f; break;
			case EAshCinematicLightingQuality::Medium: DuskQualityScale = 0.75f; break;
			case EAshCinematicLightingQuality::High: DuskQualityScale = 1.0f; break;
			case EAshCinematicLightingQuality::Cinematic: DuskQualityScale = 1.15f; break;
			case EAshCinematicLightingQuality::Auto:
			case EAshCinematicLightingQuality::Off:
			default: break;
			}
		}
		const float TargetDuskSkyFillEV = bEnableDuskSkyFill
			? FMath::Clamp(this->DuskSkyFillEV, 0.0f, 1.5f) * DuskQualityScale * DuskSkyFillAmount
			: 0.0f;
		AppliedDuskSkyFillEV = TargetDuskSkyFillEV;
		const float LookFill = IsLensDetailed() ? FMath::Clamp(CurrentSky.FillGain, 0.2f, 1.0f) : 1.0f;
		SkyLight->SetIntensity(BaseSkyIntensity * LookFill * FMath::Pow(2.0f, TargetDuskSkyFillEV) * FMath::Lerp(1.f,.64f, AshAtmosphere::SmoothStep01(CurrentSky.StarIntensity)));
		SkyLight->SetLightColor(CurrentSky.HemisphereSkyColor);
		SkyLight->SetLowerHemisphereColor(CurrentSky.HemisphereGroundColor);
	}
}

void AAshAtmosphereDirector::UpdateFog(const float DeltaSeconds)
{
	if (!HeightFog || !bEnableRuntimeFog)
	{
		return;
	}
	(void)DeltaSeconds;

	// Slow two-frequency breathing keeps the ground mist alive without a
	// per-frame random walk. Threat pulls it slightly denser before combat.
	const float Breath = 0.94f
		+ 0.045f * FMath::Sin(static_cast<float>(Elapsed) * 0.19f)
		+ 0.025f * FMath::Sin(static_cast<float>(Elapsed) * 0.47f + 1.3f);
	const float ThreatDensity = 1.0f + Threat * 0.06f;
	const float Density = FMath::Max(0.0f, CurrentSky.FogDensity * Breath * ThreatDensity);

	HeightFog->SetFogDensity(Density);
	HeightFog->SetFogHeightFalloff(CurrentSky.FogHeightFalloff);
	HeightFog->SetFogMaxOpacity(FMath::Clamp(CurrentSky.FogMaxOpacity, 0.0f, 1.0f));
	HeightFog->SetFogInscatteringColor(CurrentSky.FogColor * FMath::Lerp(1.f,.79f,CurrentSky.StarIntensity));
	HeightFog->SetDirectionalInscatteringColor(CurrentSky.SunColor);
	HeightFog->SetDirectionalInscatteringExponent(2.0f + CurrentSky.AirForwardScatter * 8.0f);
	HeightFog->SetDirectionalInscatteringStartDistance(450.0f);
	HeightFog->SetStartDistance(CurrentSky.FogStartDistance);
	HeightFog->SetEndDistance(FMath::Max(CurrentSky.FogStartDistance + 100.0f, CurrentSky.FogEndDistance));
	HeightFog->SetVolumetricFog(true);
	const bool bLook = IsLensDetailed();
	// Ground mist as a second steep layer, breathing with the first. Low tier keeps the
	// original single layer so its cost and look are unchanged.
	FExponentialHeightFogData Mist = HeightFog->SecondFogData;
	Mist.FogDensity = bLook ? FMath::Max(0.0f, CurrentSky.GroundMist * Breath * ThreatDensity) : 0.0f;
	Mist.FogHeightFalloff = FMath::Clamp(CurrentSky.MistHeightFalloff, 0.2f, 2.0f);
	Mist.FogHeightOffset = -40.0f;
	HeightFog->SetSecondFogData(Mist);
	// A forward-scattering phase makes the air glow toward the key (sun shafts, moon halo)
	// rather than lifting every direction equally, which is what read as flat haze.
	HeightFog->SetVolumetricFogScatteringDistribution(bLook
		? FMath::Clamp(CurrentSky.ShaftForward, 0.0f, 0.9f)
		: 0.18f + CurrentSky.AirForwardScatter * 0.15f);
	if (bLook)
	{
		const FLinearColor Albedo = FMath::Lerp(FLinearColor(.86f,.88f,.90f), FLinearColor(.70f,.76f,.86f), CurrentSky.StarIntensity);
		HeightFog->SetVolumetricFogAlbedo(Albedo.ToFColor(true));
	}
	const float CinematicFogScale = CinematicLightingRig && bEnableCinematicLightingRig
		? CinematicLightingRig->GetVolumetricFogScale()
		: 1.0f;
	HeightFog->SetVolumetricFogExtinctionScale(
		FMath::Lerp(0.52f, 0.70f, CurrentSky.StarIntensity) * CinematicFogScale);
	if (CinematicLightingRig && bEnableCinematicLightingRig)
	{
		// The exterior froxel budget used to begin 4–7 m from the eye, behind
        // the room's dust. Transition the near plane with the VIEW, not the pawn
        // region (shoulder cameras can cross the threshold before the feet).
        float NearAir=0.f;
        if (auto* Camera=UGameplayStatics::GetPlayerCameraManager(this,0)) {
            const FVector Eye=Camera->GetCameraLocation();
            const FBox Gate(FVector(-296,4,12),FVector(296,794,410));
            const FBox WestNave(FVector(1360,-1880,90),FVector(2330,-1255,1210));
            const FBox OpenStair(FVector(638,-1105,-300),FVector(1060,-722,-58));
            // The low courtyard ceiling used to leave the complete stair beam in the blind
            // first 4–7 m of the outdoor grid. Admit near air only here, not castle-wide.
            const float Dist=FMath::Sqrt(FMath::Min3(Gate.ComputeSquaredDistanceToPoint(Eye),
                WestNave.ComputeSquaredDistanceToPoint(Eye),OpenStair.ComputeSquaredDistanceToPoint(Eye)));
            NearAir=(1.f-FMath::SmoothStep(0.f,190.f,Dist))*(1.f-FMath::SmoothStep(.005f,.17f,CurrentSky.StarIntensity));
            // At night the old 4–7 m near limit clipped the dust between the shoulder
            // and the wick. Admit the existing practical light into the grid, rather than
            // moving an extra fog mesh with the player. Do not alter the distant gallery camera.
            float LampWeight = 0.f;
            if (bLook && GetSuspendedDustStrength() > .001f)
                if (const auto* Player=Cast<AAshPlayPawn>(UGameplayStatics::GetPlayerPawn(this,0)))
                {
                    const auto& State=Player->DayState();
                    if (State.HasLantern && State.LanternOn && State.LanternOil > 0.)
                        LampWeight=(1.f-FMath::SmoothStep(350.f,820.f,float(FVector::Distance(Eye,Player->GetActorLocation())))) *
                                   FMath::SmoothStep(.30f,.65f,CurrentSky.StarIntensity) *
                                   (1.f-FMath::SmoothStep(0.f,210.f,Dist));
                }
            LensPracticalAir=FMath::Lerp(LensPracticalAir,LampWeight,1.f-FMath::Exp(-4.f*DeltaSeconds));
            NearAir=FMath::Max(NearAir,.94f*LensPracticalAir);
        }
        HeightFog->SetVolumetricFogDistance(CinematicLightingRig->GetVolumetricFogDistance());
        HeightFog->SetVolumetricFogStartDistance(FMath::Lerp(CinematicLightingRig->GetVolumetricFogStartDistance(),32.f,NearAir));
	}
}

void AAshAtmosphereDirector::UpdatePostProcess() const
{
	if (!PostProcess || !bEnablePostProcess)
	{
		return;
	}
	FPostProcessSettings& S = PostProcess->Settings;
	S.bOverride_AutoExposureBias = true;
	S.AutoExposureBias = SceneExposureBias();
	static const auto* Extended = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DefaultFeature.AutoExposure.ExtendDefaultLuminanceRange"));
	S.bOverride_AutoExposureMinBrightness = true;
	S.AutoExposureMinBrightness = Extended && Extended->GetInt() ? FMath::Log2(MeterFloor) : MeterFloor;
	S.bOverride_BloomIntensity = true;
	S.BloomIntensity = CurrentSky.BloomIntensity;
	S.bOverride_BloomThreshold = true;
	S.BloomThreshold = 0.9f;
	S.bOverride_VignetteIntensity = true;
	const float Shelter=AdaptedShelter(), Night=AshAtmosphere::SmoothStep01(CurrentSky.StarIntensity);
    S.VignetteIntensity = CurrentSky.VignetteIntensity * FMath::Lerp(1.f,.70f,Shelter);
    // Shape light in scene-linear space before the display LUT. Lower the wick peak rather
    // than fogging the nave with a giant bloom kernel. No blur/colour fringing on HUD or turns.
    const bool Lens=bEnableCinematicLightingRig && CinematicLightingRig &&
        CinematicLightingRig->GetEffectiveQuality()>=EAshCinematicLightingQuality::Medium;
    S.bOverride_LocalExposureHighlightContrastScale=Lens; S.LocalExposureHighlightContrastScale=.82f;
    // At night open shade is mostly below the display toe; compress shadow contrast
    // locally so moonlit stone keeps its texture without raising the sky or the fires.
    S.bOverride_LocalExposureShadowContrastScale=Lens; S.LocalExposureShadowContrastScale=FMath::Lerp(FMath::Lerp(.97f,.80f,Night),.84f,Shelter);
    S.bOverride_LocalExposureDetailStrength=Lens; S.LocalExposureDetailStrength=1.04f;
    S.bOverride_LocalExposureBlurredLuminanceBlend=Lens; S.LocalExposureBlurredLuminanceBlend=.46f;
    S.bOverride_FilmShoulder=Lens; S.FilmShoulder=.30f;
    S.bOverride_FilmToe=Lens; S.FilmToe=FMath::Lerp(.54f+.025f*Night,.51f,Shelter);
    S.bOverride_BloomSizeScale=Lens; S.BloomSizeScale=3.4f;
    S.bOverride_Bloom2Tint=Lens; S.Bloom2Tint=FLinearColor(.165f,.151f,.143f);
    S.bOverride_Bloom5Tint=Lens; S.Bloom5Tint=FLinearColor(.045f,.043f,.041f);
    S.bOverride_Bloom6Tint=Lens; S.Bloom6Tint=FLinearColor(.025f,.024f,.023f);
    // A real lens: faint lateral fringing only toward the frame edge, and a little
    // sharpening back after TSR so stone grain and timber read at 1080p and below.
    S.bOverride_SceneFringeIntensity=Lens; S.SceneFringeIntensity=.32f;
    S.bOverride_ChromaticAberrationStartOffset=Lens; S.ChromaticAberrationStartOffset=.58f;
    S.bOverride_Sharpen=Lens; S.Sharpen=.42f;
    // Shadows desaturate and cool slightly, highlights keep their colour. This is
    // the split that separates lit planes from open shade (cf. the LUT's tints).
    S.bOverride_ColorSaturationShadows=Lens; S.ColorSaturationShadows=FVector4(.86f,.88f,.94f,1.f);
    S.bOverride_ColorGainHighlights=Lens;
    S.ColorGainHighlights=FVector4(FMath::Lerp(1.035f,1.0f,Night),1.0f,FMath::Lerp(.965f,1.02f,Night),1.f);
	// The Web final grade leaves detail in cold outdoor shadows at dusk. Preserve
    // the toe without raising exposure on sunlit stone or the night/firelight rig.
    S.bOverride_ColorOffsetShadows = true;
    const float DuskToe = ActivePhase == EAshAtmospherePhase::Dusk ? (1.f-CurrentSky.StarIntensity) : 0.f;
    S.ColorOffsetShadows = FVector4(.004f*DuskToe,.005f*DuskToe,.007f*DuskToe,0.f);
	S.bOverride_ColorSaturation = true;
	S.ColorSaturation = FVector4(CurrentSky.Saturation, CurrentSky.Saturation, CurrentSky.Saturation, 1.0f);
	S.bOverride_ColorContrast = true;
	S.ColorContrast = FVector4(CurrentSky.Contrast, CurrentSky.Contrast, CurrentSky.Contrast, 1.0f);
}

void AAshAtmosphereDirector::UpdateStarDome()
{
	if (!StarDome || !bEnableStarDome || !StarDomeMaterial)
	{
		if (StarDome)
		{
			StarDome->SetVisibility(false);
		}
		return;
	}

	// The skydome is visible in daytime too. It is the sky background, not a layer of additive stars.
	StarDomeMaterial->SetVectorParameterValue(TEXT("Zenith"), CurrentSky.ZenithColor);
	StarDomeMaterial->SetVectorParameterValue(TEXT("Horizon"), CurrentSky.HorizonColor);
	StarDomeMaterial->SetVectorParameterValue(TEXT("Ground"), CurrentSky.GroundColor);
	StarDomeMaterial->SetVectorParameterValue(TEXT("Lit"), CurrentSky.CloudLitColor);
	StarDomeMaterial->SetVectorParameterValue(TEXT("Dark"), CurrentSky.CloudDarkColor);
	StarDomeMaterial->SetVectorParameterValue(TEXT("KeyColor"), CurrentSky.SunColor);
	StarDomeMaterial->SetVectorParameterValue(TEXT("KeyDirection"), FLinearColor(CurrentSky.SunDirection));
	StarDomeMaterial->SetVectorParameterValue(TEXT("Weather"), FLinearColor(CurrentSky.CloudCover,CurrentSky.CloudRim,CurrentSky.StarIntensity));
	StarDomeMaterial->SetVectorParameterValue(TEXT("Disc"), FLinearColor(CurrentSky.Disc));
	StarDome->SetVisibility(true);

	FVector CameraLocation = FVector::ZeroVector;
	FRotator CameraRotation = FRotator::ZeroRotator;
	if (const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		PC->GetPlayerViewPoint(CameraLocation, CameraRotation);
	}
	else
	{
		CameraLocation = GetActorLocation() + FVector(0.0f, 0.0f, 150.0f);
	}
	StarDome->SetWorldLocation(CameraLocation);
}

void AAshAtmosphereDirector::RegisterFireLight(UPointLightComponent* Light)
{
	if (!Light)
	{
		return;
	}
	for (const FFireBinding& Binding : FireLights)
	{
		if (Binding.Light.Get() == Light)
		{
			return;
		}
	}

	FFireBinding Binding;
	Binding.Light = Light;
	Binding.BaseIntensity = Light->Intensity;
	Binding.BaseRadius = Light->AttenuationRadius;
	Binding.BaseColor = Light->GetLightColor();
	Binding.Seed = GetTypeHash(Light->GetFName()) & 0x7fffffff;
	Binding.bGameplayLantern = Light->GetFName() == FName(TEXT("HeldLantern"));
	FireLights.Add(Binding);
}

void AAshAtmosphereDirector::UnregisterFireLight(UPointLightComponent* Light)
{
	FireLights.RemoveAll([Light](const FFireBinding& Binding)
	{
		return !Binding.Light.IsValid() || Binding.Light.Get() == Light;
	});
}

void AAshAtmosphereDirector::SetFireBoost(const float NewFireBoost)
{
	FireBoost = FMath::Clamp(NewFireBoost, 0.0f, 3.0f);
}

void AAshAtmosphereDirector::AutoBindFireLights()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		TArray<UPointLightComponent*> Lights;
		It->GetComponents<UPointLightComponent>(Lights);
		for (UPointLightComponent* Light : Lights)
		{
			if (!Light || Light->ComponentHasTag(TEXT("AshCinematicLighting.IgnoreAutoFire")))
			{
				continue;
			}
			const FString Name = Light->GetName();
			const bool bTagged = Light->ComponentHasTag(TEXT("AshAtmosphere.Fire"));
			const bool bNamedFire = Name.Contains(TEXT("HeldLantern"))
				|| Name.Contains(TEXT("flame"))
				|| Name.Contains(TEXT("Flame"))
				|| Name.Contains(TEXT("hearth"))
				|| Name.Contains(TEXT("Hearth"))
				|| Name.Contains(TEXT("Lantern"));
			if (bTagged || bNamedFire || IsNearKnownFire(Light->GetComponentLocation()))
			{
				RegisterFireLight(Light);
			}
		}
	}
}

void AAshAtmosphereDirector::UpdateFireLights(const float DeltaSeconds)
{
	SmoothedFireBoost = FMath::FInterpTo(SmoothedFireBoost, FireBoost, DeltaSeconds, 4.0f);
	const float NightBoost = FMath::Lerp(0.93f, 1.14f, CurrentSky.StarIntensity);

	for (int32 Index = FireLights.Num() - 1; Index >= 0; --Index)
	{
		FFireBinding& Binding = FireLights[Index];
		UPointLightComponent* Light = Binding.Light.Get();
		if (!Light)
		{
			FireLights.RemoveAtSwap(Index);
			continue;
		}
		if (!Light->IsVisible())
		{
			continue;
		}

		const FAshAtmosphereFireSample Sample = AshAtmosphere::EvaluateFire(static_cast<float>(Elapsed), Binding.Seed);
		const float IntensityScale = 1.0f + (Sample.IntensityScale - 1.0f) * FireFlickerStrength;
		Light->SetIntensity(FMath::Max(0.0f, Binding.BaseIntensity * (Binding.bGameplayLantern ? LanternOutputScale : 1.f) * IntensityScale * SmoothedFireBoost * NightBoost));
		Light->SetLightColor(LerpColor(Binding.BaseColor, Sample.Color, 0.35f * FireFlickerStrength));
		Light->SetAttenuationRadius(FMath::Max(1.0f, Binding.BaseRadius * FMath::Lerp(1.0f, Sample.RadiusScale, FireFlickerStrength)));
	}
}

void AAshAtmosphereDirector::SetDanger(
	const float NewThreat,
	const float NewGreyNear,
	const float NewWraithNear)
{
	Threat = FMath::Clamp(NewThreat, 0.0f, 1.0f);
	GreyNear = FMath::Clamp(NewGreyNear, 0.0f, 1.0f);
	WraithNear = FMath::Clamp(NewWraithNear, 0.0f, 1.0f);
}

void AAshAtmosphereDirector::SetAudioContext(const EAshAtmosphereZone NewZone, const bool bNewHearthLit)
{
	AudioZone = NewZone;
	bAudioHearthLit = bNewHearthLit;
}

FAshAtmosphereSkyKey AAshAtmosphereDirector::GetTargetSkyKey() const
{
	return AshAtmosphere::EvaluateSky(ActivePhase, ActiveClock, DawnAge);
}

EAshAtmosphereZone AAshAtmosphereDirector::ResolvePlayerZone(const Ashen::FWalker& Walker) const
{
	if (Walker.Floor == Ashen::EFloor::B1) return EAshAtmosphereZone::Cellar;
	const Ashen::ERegion Region = Ashen::RegionAt3(Walker.X, Walker.Z, Walker.Floor);
	if (Region == Ashen::ERegion::Gatehouse)
	{
		return EAshAtmosphereZone::Gatehouse;
	}
	if (Region == Ashen::ERegion::Chapel)
	{
		return EAshAtmosphereZone::Chapel;
	}
	return EAshAtmosphereZone::Courtyard;
}

void AAshAtmosphereDirector::SyncAudioFromPawnOrFallback(const float DeltaSeconds)
{
	if (!Audio)
	{
		return;
	}
	(void)DeltaSeconds;

	if (bAutoFollowAshDayPawn)
	{
		if (const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
		{
			if (const AAshPlayPawn* Pawn = Cast<AAshPlayPawn>(PC->GetPawn()))
			{
				AudioZone = ResolvePlayerZone(Pawn->Pose());
				bAudioHearthLit = Pawn->DayState().Hearth.Lit;
			}
			else
			{
				AudioZone = EAshAtmosphereZone::None;
				bAudioHearthLit = false;
			}
		}
	}

	Audio->SetAmbientState(AudioZone, CurrentSky.StarIntensity >= 0.55f, bAudioHearthLit);
	Audio->SetNightAmount(CurrentSky.StarIntensity);
	Audio->SetThreat(Threat);
	Audio->SetGhostProximity(GreyNear, WraithNear);
}

bool AAshAtmosphereDirector::PlaySfx2D(const FName CueId, const bool bAudible, const float VolumeScale)
{
	return Audio && Audio->PlaySfx2D(CueId, bAudible, VolumeScale);
}

bool AAshAtmosphereDirector::PlaySfxAt(
	const FName CueId,
	const FVector Location,
	const bool bAudible,
	const float VolumeScale)
{
	return Audio && Audio->PlaySfxAt(CueId, Location, bAudible, VolumeScale);
}

bool AAshAtmosphereDirector::PlayWindChainCue(const EAshWindChainCue Cue, const bool bAudible)
{
	return Audio && Audio->PlayWindChain(Cue, bAudible);
}

bool AAshAtmosphereDirector::PlayDayEvent(
	const Ashen::FDayEvent& Event,
	const Ashen::FDayState& Day,
	const Ashen::FWalker& Walker)
{
	if (!Audio || Event.Kind != Ashen::EDayEventKind::Sfx || Event.Id.IsEmpty())
	{
		return false;
	}

	if (Event.Id.StartsWith(TEXT("wind-chain-")))
	{
		EAshWindChainCue Cue = EAshWindChainCue::Rattle;
		if (Event.Id.EndsWith(TEXT("gust")))
		{
			Cue = EAshWindChainCue::Gust;
		}
		else if (Event.Id.EndsWith(TEXT("hook")))
		{
			Cue = EAshWindChainCue::Hook;
		}
		const bool bAudible = Ashen::WindChainCanHear(
			Day.Doors,
			Walker.X,
			Walker.Y,
			Walker.Z,
			Walker.Floor,
			16.0);
		return Audio->PlayWindChain(Cue, bAudible);
	}

	Ashen::FCollisionBox Box;
	if (Event.DoorSource != Ashen::EDoorId::None && Ashen::TryGetDoorBox(Event.DoorSource, Box))
	{
		return Audio->PlaySfxAt(FName(*Event.Id), SimToUe((Box.X0 + Box.X1) * .5,
			(Box.Y0 + Box.H) * .5, (Box.Z0 + Box.Z1) * .5), true, 1.f);
	}
	return Audio->PlaySfx2D(FName(*Event.Id), true, 1.0f);
}

bool AAshAtmosphereDirector::PlayGhostEvent(const Ashen::FGhostEvent& Event)
{
	if (!Audio || Event.Kind != Ashen::EGhostEventKind::Sfx || Event.Id.IsEmpty())
	{
		return false;
	}
	return Audio->PlaySfxAt(
		FName(*Event.Id),
		SimToUe(Event.X, Event.Y, Event.Z),
		true,
		0.95f);
}

bool AAshAtmosphereDirector::IsLensDetailed() const
{
	return bEnableCinematicLightingRig && CinematicLightingRig &&
		CinematicLightingRig->GetEffectiveQuality() >= EAshCinematicLightingQuality::Medium;
}

void AAshAtmosphereDirector::ApplyKeyDetail(UDirectionalLightComponent* Key)
{
	if (!Key)
	{
		return;
	}
	const bool bLook = IsLensDetailed();
	if (DetailedKey.Get() != Key)
	{
		DetailedKey = Key;
		// Screen-space contact shadows close the gap VSM leaves under thin props, roots
		// and pavers at grazing sun. World-space length so it does not grow with distance.
		Key->ContactShadowLength = bLook ? 0.06f : 0.0f;
		Key->ContactShadowCastingIntensity = 1.0f;
		Key->ContactShadowNonCastingIntensity = 0.0f;
		Key->MarkRenderStateDirty();
	}
	// Key-light shafts: the occlusion pass is screen-space and only fires when the
	// sun/moon is on screen, so it costs nothing while looking at the ground.
	const float Shaft = bLook ? FMath::Max(0.0f, CurrentSky.ShaftBloom) : 0.0f;
	const bool bShaft = Shaft > 0.01f;
	if (Key->bEnableLightShaftBloom != bShaft)
	{
		Key->SetEnableLightShaftBloom(bShaft);
	}
	if (bShaft)
	{
		Key->SetBloomScale(Shaft);
		Key->SetBloomThreshold(0.55f);
		Key->SetBloomMaxBrightness(6.0f);
		Key->SetBloomTint(FLinearColor(CurrentSky.SunColor).ToFColor(true));
	}
}

float AAshAtmosphereDirector::GetSuspendedDustStrength() const
{
    return AshFall ? AshFall->GetStrength() : 0.f;
}

void AAshAtmosphereDirector::UpdateAshFall()
{
    // Keep the same fixed arcade volumes on normal quality: this is one shared
    // density update, not a spawned particle system or a per-frame draw budget.
    if (AshFall) AshFall->SetAmount(CurrentSky.AshFall, IsLensDetailed());
}

void AAshAtmosphereDirector::UpdateDampness()
{
	static UMaterialParameterCollection* const Weather = LoadObject<UMaterialParameterCollection>(
		nullptr, TEXT("/Game/ThreePlayable/Atmosphere/MPC_AW_Weather.MPC_AW_Weather"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Weather || !GetWorld())
	{
		return;
	}
	// Dew collects overnight and burns off through the day; the low tier keeps dry stone.
	const float Damp = IsLensDetailed() ? FMath::Clamp(CurrentSky.Damp, 0.f, 1.f) : 0.f;
	if (FMath::IsNearlyEqual(Damp, LastDampness, .002f))
	{
		return;
	}
	if (UMaterialParameterCollectionInstance* Instance = GetWorld()->GetParameterCollectionInstance(Weather))
	{
		Instance->SetScalarParameterValue(TEXT("Damp"), Damp);
		if (LastDampness < 0.f)
		{
			UE_LOG(LogTemp, Display, TEXT("ASH_DAMP_WEATHER bound=1 damp=%.2f"), Damp);
		}
		LastDampness = Damp;
	}
}
