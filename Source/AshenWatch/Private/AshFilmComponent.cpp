#include "AshFilmComponent.h"

#include "AshAtmosphereDirector.h"
#include "AshAtmosphereWorldSubsystem.h"
#include "Camera/CameraComponent.h"
#include "Components/PostProcessComponent.h"
#include "Engine/Scene.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "RHI.h"

namespace
{
constexpr uint32 FieldColorSaturation = 1u << 0;
constexpr uint32 FieldColorContrast = 1u << 1;
constexpr uint32 FieldColorGradingIntensity = 1u << 2;
constexpr uint32 FieldColorGradingLUT = 1u << 3;
constexpr uint32 FieldBloomIntensity = 1u << 4;
constexpr uint32 FieldBloomThreshold = 1u << 5;
constexpr uint32 FieldVignetteIntensity = 1u << 6;
constexpr uint32 FieldFilmGrainIntensity = 1u << 7;
constexpr uint32 FieldFilmGrainBands = 1u << 8;
constexpr uint32 FieldFilmGrainThresholds = 1u << 9;
constexpr uint32 FieldFilmGrainScale = 1u << 10;
constexpr uint32 FieldFilmGrainTexture = 1u << 11;
constexpr uint32 FieldReflectionMethod = 1u << 12;
constexpr uint32 FieldSsrIntensity = 1u << 13;
constexpr uint32 FieldSsrQuality = 1u << 14;
constexpr uint32 FieldSsrMaxRoughness = 1u << 15;
constexpr uint32 FieldCameraBlendWeight = 1u << 16;
constexpr uint32 FieldPostProcessEnabled = 1u << 17;
constexpr uint32 FieldPostProcessBlendWeight = 1u << 18;
constexpr uint32 FieldPostProcessPriority = 1u << 19;

const FVector4 NeutralColor(1.0f, 1.0f, 1.0f, 1.0f);
}

UAshFilmComponent::UAshFilmComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;

	FilmGrainTexture = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(
		TEXT("/Game/ThreePlayable/Film/Textures/T_AshFilmGrain.T_AshFilmGrain")));
	CurrentFrame = []()
	{
		const FAshFilmPreset& P = AshFilm::GetPhasePreset(EAshAtmospherePhase::Morning);
		FAshFilmFrame Frame;
		Frame.Grade = P.Grade;
		Frame.BloomIntensity = P.BloomIntensity;
		Frame.BloomThreshold = P.BloomThreshold;
		Frame.BloomRadius = P.BloomRadius;
		Frame.VignetteIntensity = P.VignetteIntensity;
		Frame.GrainIntensity = P.GrainIntensity;
		Frame.Highlight = P.Highlight;
		Frame.NightAmount = 0.0f;
		return Frame;
	}();
}

void UAshFilmComponent::BeginPlay()
{
	Super::BeginPlay();
	ResolveBinding();
	if (ResolveAtmosphereDirector())
	{
		SyncFromAtmosphere(AtmosphereDirector.Get());
	}
	else
	{
		ApplyCurrentFrame(true);
	}
}

void UAshFilmComponent::TickComponent(
	const float DeltaTime,
	const ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bAutoFollowAtmosphereDirector)
	{
		return;
	}

	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (Now < NextAutoSyncTime)
	{
		return;
	}
	const float Rate = FMath::Max(AutoSyncHz, 1.0f);
	NextAutoSyncTime = Now + 1.0 / Rate;

	if (!AtmosphereDirector.IsValid())
	{
		ResolveAtmosphereDirector();
	}
	if (AAshAtmosphereDirector* Director = AtmosphereDirector.Get())
	{
		SyncFromAtmosphere(Director);
	}
}

void UAshFilmComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RestoreOwnedSettings();
	Super::EndPlay(EndPlayReason);
}

void UAshFilmComponent::OnUnregister()
{
	RestoreOwnedSettings();
	Super::OnUnregister();
}

bool UAshFilmComponent::SetCameraTarget(UCameraComponent* NewTarget)
{
	if (NewTarget == CameraTarget && PostProcessTarget == nullptr)
	{
		return true;
	}
	RestoreOwnedSettings();
	CameraTarget = NewTarget;
	PostProcessTarget = nullptr;
	BoundCamera.Reset();
	BoundPostProcess.Reset();
	AppliedMode = EAppliedMode::None;
	ApplyCurrentFrame(true);
	return NewTarget != nullptr;
}

bool UAshFilmComponent::SetPostProcessTarget(UPostProcessComponent* NewTarget)
{
	if (NewTarget == PostProcessTarget && CameraTarget == nullptr)
	{
		return true;
	}
	RestoreOwnedSettings();
	PostProcessTarget = NewTarget;
	CameraTarget = nullptr;
	BoundCamera.Reset();
	BoundPostProcess.Reset();
	AppliedMode = EAppliedMode::None;
	ApplyCurrentFrame(true);
	return NewTarget != nullptr;
}

void UAshFilmComponent::ClearTarget()
{
	RestoreOwnedSettings();
	CameraTarget = nullptr;
	PostProcessTarget = nullptr;
	BoundCamera.Reset();
	BoundPostProcess.Reset();
	AppliedMode = EAppliedMode::None;
}

void UAshFilmComponent::SetPhaseState(
	const EAshAtmospherePhase Phase,
	const float PhaseClock,
	const float DawnAge)
{
	const FAshFilmPreset Preset = AshFilm::EvaluatePhasePreset(Phase, PhaseClock, DawnAge);
	const FAshAtmosphereSkyKey Key = AshAtmosphere::EvaluateSky(Phase, PhaseClock, DawnAge);
	SetFilmFrame(UAshFilmFunctionLibrary::MakeAshFilmFrameFromSkyKey(Key, Preset.GrainIntensity));
}

void UAshFilmComponent::SetFilmFrame(const FAshFilmFrame& Frame)
{
	CurrentFrame = Frame;
	CurrentFrame.NightAmount = FMath::Clamp(CurrentFrame.NightAmount, 0.0f, 1.0f);
	CurrentFrame.GrainIntensity = FMath::Max(0.0f, CurrentFrame.GrainIntensity);
	ApplyCurrentFrame(false);
}

bool UAshFilmComponent::SyncFromAtmosphere(AAshAtmosphereDirector* Atmosphere)
{
	if (!Atmosphere)
	{
		AtmosphereDirector.Reset();
		return false;
	}
	AtmosphereDirector = Atmosphere;

	// The key already contains the director's blended source grade, bloom and
	// vignette. Grain is not in the sky key; use the active phase's source value.
	const FAshFilmPreset PhasePreset = AshFilm::GetPhasePreset(Atmosphere->GetActivePhase());
	CurrentFrame = UAshFilmFunctionLibrary::MakeAshFilmFrameFromSkyKey(
		Atmosphere->GetCurrentSkyKey(),
		PhasePreset.GrainIntensity);
	ApplyCurrentFrame(false);
	return true;
}

void UAshFilmComponent::SetQualityTier(const EAshFilmQualityTier NewTier)
{
	QualityTier = NewTier;
	ApplyCurrentFrame(true);
}

void UAshFilmComponent::SetFilmEnabled(const bool bEnable)
{
	bFilmEnabled = bEnable;
	ApplyCurrentFrame(true);
}

void UAshFilmComponent::RefreshOwnedSettings()
{
	RestoreOwnedSettings();
	BoundCamera.Reset();
	BoundPostProcess.Reset();
	AppliedMode = EAppliedMode::None;
	LastLUTKey.Reset();
	bGrainWarningIssued = false;
	LoadedGrainTexture = nullptr;
	ApplyCurrentFrame(true);
}

void UAshFilmComponent::SetLUTOverride(UTexture* NewLUT)
{
	LUTOverride = NewLUT;
	LastLUTKey.Reset();
	ApplyCurrentFrame(true);
}

FAshFilmQualityProfile UAshFilmComponent::GetCurrentQualityProfile() const
{
	return AshFilm::GetQualityProfile(QualityTier);
}

UTexture* UAshFilmComponent::GetActiveLUT() const
{
	return LUTOverride ? LUTOverride.Get() : Cast<UTexture>(RuntimeLUT.Get());
}

UObject* UAshFilmComponent::GetBoundTarget() const
{
	if (BoundPostProcess.IsValid())
	{
		return BoundPostProcess.Get();
	}
	if (BoundCamera.IsValid())
	{
		return BoundCamera.Get();
	}
	return nullptr;
}

bool UAshFilmComponent::ResolveBinding()
{
	UPostProcessComponent* DesiredPostProcess = PostProcessTarget.Get();
	UCameraComponent* DesiredCamera = CameraTarget.Get();
	if (!DesiredPostProcess && !DesiredCamera && bAutoFindCameraOnOwner)
	{
		if (AActor* Owner = GetOwner())
		{
			DesiredCamera = Owner->FindComponentByClass<UCameraComponent>();
		}
	}

	const bool bSamePostProcess = DesiredPostProcess && BoundPostProcess.Get() == DesiredPostProcess;
	const bool bSameCamera = !DesiredPostProcess && DesiredCamera && BoundCamera.Get() == DesiredCamera;
	if (bSamePostProcess || bSameCamera)
	{
		return true;
	}

	RestoreOwnedSettings();
	BoundCamera.Reset();
	BoundPostProcess.Reset();
	AppliedMode = EAppliedMode::None;

	if (DesiredPostProcess)
	{
		BoundPostProcess = DesiredPostProcess;
		return true;
	}
	if (DesiredCamera)
	{
		BoundCamera = DesiredCamera;
		return true;
	}
	return false;
}

bool UAshFilmComponent::ResolveAtmosphereDirector()
{
	if (AtmosphereDirector.IsValid())
	{
		return true;
	}
	if (const UObject* Context = GetOwner() ? static_cast<const UObject*>(GetOwner()) : static_cast<const UObject*>(this))
	{
		AtmosphereDirector = UAshAtmosphereFunctionLibrary::GetAshAtmosphereDirector(Context);
	}
	return AtmosphereDirector.IsValid();
}

FPostProcessSettings* UAshFilmComponent::GetBoundSettings() const
{
	if (BoundPostProcess.IsValid())
	{
		return &BoundPostProcess->Settings;
	}
	if (BoundCamera.IsValid())
	{
		return &BoundCamera->PostProcessSettings;
	}
	return nullptr;
}

void UAshFilmComponent::SnapshotOwnedSettings()
{
	FPostProcessSettings* S = GetBoundSettings();
	if (!S)
	{
		Owned = FOwnedSettingsCache();
		SavedColorGradingLUT = nullptr;
		SavedFilmGrainTexture = nullptr;
		return;
	}

	Owned = FOwnedSettingsCache();
	Owned.bValid = true;
	Owned.bOverride_ColorSaturation = S->bOverride_ColorSaturation;
	Owned.ColorSaturation = S->ColorSaturation;
	Owned.bOverride_ColorContrast = S->bOverride_ColorContrast;
	Owned.ColorContrast = S->ColorContrast;
	Owned.bOverride_ColorGradingIntensity = S->bOverride_ColorGradingIntensity;
	Owned.ColorGradingIntensity = S->ColorGradingIntensity;
	Owned.bOverride_ColorGradingLUT = S->bOverride_ColorGradingLUT;
	SavedColorGradingLUT = S->ColorGradingLUT;
	Owned.bOverride_BloomIntensity = S->bOverride_BloomIntensity;
	Owned.BloomIntensity = S->BloomIntensity;
	Owned.bOverride_BloomThreshold = S->bOverride_BloomThreshold;
	Owned.BloomThreshold = S->BloomThreshold;
	Owned.bOverride_VignetteIntensity = S->bOverride_VignetteIntensity;
	Owned.VignetteIntensity = S->VignetteIntensity;
	Owned.bOverride_FilmGrainIntensity = S->bOverride_FilmGrainIntensity;
	Owned.FilmGrainIntensity = S->FilmGrainIntensity;
	Owned.bOverride_FilmGrainIntensityShadows = S->bOverride_FilmGrainIntensityShadows;
	Owned.FilmGrainIntensityShadows = S->FilmGrainIntensityShadows;
	Owned.bOverride_FilmGrainIntensityMidtones = S->bOverride_FilmGrainIntensityMidtones;
	Owned.FilmGrainIntensityMidtones = S->FilmGrainIntensityMidtones;
	Owned.bOverride_FilmGrainIntensityHighlights = S->bOverride_FilmGrainIntensityHighlights;
	Owned.FilmGrainIntensityHighlights = S->FilmGrainIntensityHighlights;
	Owned.bOverride_FilmGrainShadowsMax = S->bOverride_FilmGrainShadowsMax;
	Owned.FilmGrainShadowsMax = S->FilmGrainShadowsMax;
	Owned.bOverride_FilmGrainHighlightsMin = S->bOverride_FilmGrainHighlightsMin;
	Owned.FilmGrainHighlightsMin = S->FilmGrainHighlightsMin;
	Owned.bOverride_FilmGrainHighlightsMax = S->bOverride_FilmGrainHighlightsMax;
	Owned.FilmGrainHighlightsMax = S->FilmGrainHighlightsMax;
	Owned.bOverride_FilmGrainScale = S->bOverride_FilmGrainScale;
	Owned.FilmGrainScale = S->FilmGrainScale;
	Owned.bOverride_FilmGrainTexture = S->bOverride_FilmGrainTexture;
	SavedFilmGrainTexture = S->FilmGrainTexture;
	Owned.bOverride_ReflectionMethod = S->bOverride_ReflectionMethod;
	Owned.ReflectionMethod = static_cast<uint8>(S->ReflectionMethod.GetValue());
	Owned.bOverride_ScreenSpaceReflectionIntensity = S->bOverride_ScreenSpaceReflectionIntensity;
	Owned.ScreenSpaceReflectionIntensity = S->ScreenSpaceReflectionIntensity;
	Owned.bOverride_ScreenSpaceReflectionQuality = S->bOverride_ScreenSpaceReflectionQuality;
	Owned.ScreenSpaceReflectionQuality = S->ScreenSpaceReflectionQuality;
	Owned.bOverride_ScreenSpaceReflectionMaxRoughness = S->bOverride_ScreenSpaceReflectionMaxRoughness;
	Owned.ScreenSpaceReflectionMaxRoughness = S->ScreenSpaceReflectionMaxRoughness;

	if (BoundCamera.IsValid())
	{
		Owned.CameraBlendWeight = BoundCamera->PostProcessBlendWeight;
	}
	if (BoundPostProcess.IsValid())
	{
		Owned.bPostProcessEnabled = BoundPostProcess->bEnabled;
		Owned.PostProcessBlendWeight = BoundPostProcess->BlendWeight;
		Owned.PostProcessPriority = BoundPostProcess->Priority;
	}
}

void UAshFilmComponent::RestoreOwnedSettings()
{
	if (!Owned.bValid)
	{
		Owned = FOwnedSettingsCache();
		SavedColorGradingLUT = nullptr;
		SavedFilmGrainTexture = nullptr;
		return;
	}

	FPostProcessSettings* S = GetBoundSettings();
	if (S)
	{
		if (Owned.Touched & FieldColorSaturation)
		{
			S->bOverride_ColorSaturation = Owned.bOverride_ColorSaturation;
			S->ColorSaturation = Owned.ColorSaturation;
		}
		if (Owned.Touched & FieldColorContrast)
		{
			S->bOverride_ColorContrast = Owned.bOverride_ColorContrast;
			S->ColorContrast = Owned.ColorContrast;
		}
		if (Owned.Touched & FieldColorGradingIntensity)
		{
			S->bOverride_ColorGradingIntensity = Owned.bOverride_ColorGradingIntensity;
			S->ColorGradingIntensity = Owned.ColorGradingIntensity;
		}
		if (Owned.Touched & FieldColorGradingLUT)
		{
			S->bOverride_ColorGradingLUT = Owned.bOverride_ColorGradingLUT;
			S->ColorGradingLUT = SavedColorGradingLUT;
		}
		if (Owned.Touched & FieldBloomIntensity)
		{
			S->bOverride_BloomIntensity = Owned.bOverride_BloomIntensity;
			S->BloomIntensity = Owned.BloomIntensity;
		}
		if (Owned.Touched & FieldBloomThreshold)
		{
			S->bOverride_BloomThreshold = Owned.bOverride_BloomThreshold;
			S->BloomThreshold = Owned.BloomThreshold;
		}
		if (Owned.Touched & FieldVignetteIntensity)
		{
			S->bOverride_VignetteIntensity = Owned.bOverride_VignetteIntensity;
			S->VignetteIntensity = Owned.VignetteIntensity;
		}
		if (Owned.Touched & FieldFilmGrainIntensity)
		{
			S->bOverride_FilmGrainIntensity = Owned.bOverride_FilmGrainIntensity;
			S->FilmGrainIntensity = Owned.FilmGrainIntensity;
		}
		if (Owned.Touched & FieldFilmGrainBands)
		{
			S->bOverride_FilmGrainIntensityShadows = Owned.bOverride_FilmGrainIntensityShadows;
			S->FilmGrainIntensityShadows = Owned.FilmGrainIntensityShadows;
			S->bOverride_FilmGrainIntensityMidtones = Owned.bOverride_FilmGrainIntensityMidtones;
			S->FilmGrainIntensityMidtones = Owned.FilmGrainIntensityMidtones;
			S->bOverride_FilmGrainIntensityHighlights = Owned.bOverride_FilmGrainIntensityHighlights;
			S->FilmGrainIntensityHighlights = Owned.FilmGrainIntensityHighlights;
		}
		if (Owned.Touched & FieldFilmGrainThresholds)
		{
			S->bOverride_FilmGrainShadowsMax = Owned.bOverride_FilmGrainShadowsMax;
			S->FilmGrainShadowsMax = Owned.FilmGrainShadowsMax;
			S->bOverride_FilmGrainHighlightsMin = Owned.bOverride_FilmGrainHighlightsMin;
			S->FilmGrainHighlightsMin = Owned.FilmGrainHighlightsMin;
			S->bOverride_FilmGrainHighlightsMax = Owned.bOverride_FilmGrainHighlightsMax;
			S->FilmGrainHighlightsMax = Owned.FilmGrainHighlightsMax;
		}
		if (Owned.Touched & FieldFilmGrainScale)
		{
			S->bOverride_FilmGrainScale = Owned.bOverride_FilmGrainScale;
			S->FilmGrainScale = Owned.FilmGrainScale;
		}
		if (Owned.Touched & FieldFilmGrainTexture)
		{
			S->bOverride_FilmGrainTexture = Owned.bOverride_FilmGrainTexture;
			S->FilmGrainTexture = SavedFilmGrainTexture;
		}
		if (Owned.Touched & FieldReflectionMethod)
		{
			S->bOverride_ReflectionMethod = Owned.bOverride_ReflectionMethod;
			S->ReflectionMethod = static_cast<EReflectionMethod::Type>(Owned.ReflectionMethod);
		}
		if (Owned.Touched & FieldSsrIntensity)
		{
			S->bOverride_ScreenSpaceReflectionIntensity = Owned.bOverride_ScreenSpaceReflectionIntensity;
			S->ScreenSpaceReflectionIntensity = Owned.ScreenSpaceReflectionIntensity;
		}
		if (Owned.Touched & FieldSsrQuality)
		{
			S->bOverride_ScreenSpaceReflectionQuality = Owned.bOverride_ScreenSpaceReflectionQuality;
			S->ScreenSpaceReflectionQuality = Owned.ScreenSpaceReflectionQuality;
		}
		if (Owned.Touched & FieldSsrMaxRoughness)
		{
			S->bOverride_ScreenSpaceReflectionMaxRoughness = Owned.bOverride_ScreenSpaceReflectionMaxRoughness;
			S->ScreenSpaceReflectionMaxRoughness = Owned.ScreenSpaceReflectionMaxRoughness;
		}
	}

	if (BoundCamera.IsValid() && (Owned.Touched & FieldCameraBlendWeight))
	{
		BoundCamera->PostProcessBlendWeight = Owned.CameraBlendWeight;
	}
	if (BoundPostProcess.IsValid())
	{
		if (Owned.Touched & FieldPostProcessEnabled)
		{
			BoundPostProcess->bEnabled = Owned.bPostProcessEnabled;
		}
		if (Owned.Touched & FieldPostProcessBlendWeight)
		{
			BoundPostProcess->BlendWeight = Owned.PostProcessBlendWeight;
		}
		if (Owned.Touched & FieldPostProcessPriority)
		{
			BoundPostProcess->Priority = Owned.PostProcessPriority;
		}
	}

	Owned = FOwnedSettingsCache();
	SavedColorGradingLUT = nullptr;
	SavedFilmGrainTexture = nullptr;
}

UAshFilmComponent::EAppliedMode UAshFilmComponent::GetDesiredMode() const
{
	if (!bFilmEnabled)
	{
		return EAppliedMode::Disabled;
	}
	const FAshFilmQualityProfile& Profile = AshFilm::GetQualityProfile(QualityTier);
	if (!Profile.bPostProcessChain)
	{
		return bSuppressPostProcessOnLow ? EAppliedMode::LowSuppressed : EAppliedMode::Disabled;
	}
	return EAppliedMode::Film;
}

bool UAshFilmComponent::EnsureRuntimeLUT()
{
	if (LUTOverride)
	{
		return true;
	}
	if (RuntimeLUT)
	{
		return true;
	}

	TArray<uint8> Bytes;
	AshFilm::GenerateLUTBGRA(CurrentFrame.Grade, Bytes);
	RuntimeLUT = UTexture2D::CreateTransient(
		AshFilm::LutWidth,
		AshFilm::LutHeight,
		PF_B8G8R8A8,
		FName(TEXT("T_AshFilmLUT_Runtime")),
		TConstArrayView64<uint8>(Bytes.GetData(), Bytes.Num()));
	if (!RuntimeLUT)
	{
		return false;
	}

	RuntimeLUT->SRGB = false;
	RuntimeLUT->Filter = TF_Bilinear;
	RuntimeLUT->AddressX = TA_Clamp;
	RuntimeLUT->AddressY = TA_Clamp;
	RuntimeLUT->LODGroup = TEXTUREGROUP_ColorLookupTable;
	RuntimeLUT->CompressionSettings = TC_Default;
	RuntimeLUT->NeverStream = true;
	RuntimeLUT->VirtualTextureStreaming = false;
	RuntimeLUT->UpdateResource();
	LastLUTKey = AshFilm::MakeLUTCacheKey(CurrentFrame.Grade);
	return true;
}

bool UAshFilmComponent::UpdateRuntimeLUT(const bool bForce)
{
	if (LUTOverride)
	{
		return true;
	}
	if (!EnsureRuntimeLUT())
	{
		return false;
	}

	const FString Key = AshFilm::MakeLUTCacheKey(CurrentFrame.Grade);
	if (!bForce && Key == LastLUTKey)
	{
		return true;
	}

	if (!RuntimeLUT->GetResource())
	{
		return false;
	}

	TArray<uint8> Bytes;
	AshFilm::GenerateLUTBGRA(CurrentFrame.Grade, Bytes);
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(
		0, 0, 0, 0,
		static_cast<uint32>(AshFilm::LutWidth),
		static_cast<uint32>(AshFilm::LutHeight));
	uint8* Data = new uint8[Bytes.Num()];
	FMemory::Memcpy(Data, Bytes.GetData(), Bytes.Num());
	RuntimeLUT->UpdateTextureRegions(
		0,
		1,
		Region,
		static_cast<uint32>(AshFilm::LutWidth * 4),
		4,
		Data,
		[](uint8* InData, const FUpdateTextureRegion2D* InRegions)
		{
			delete[] InData;
			delete InRegions;
		});
	LastLUTKey = Key;
	return true;
}

bool UAshFilmComponent::EnsureGrainTexture()
{
	if (!LoadedGrainTexture && !FilmGrainTexture.IsNull())
	{
		LoadedGrainTexture = FilmGrainTexture.LoadSynchronous();
	}
	if (!LoadedGrainTexture && !bGrainWarningIssued)
	{
		bGrainWarningIssued = true;
		UE_LOG(LogTemp, Warning,
			TEXT("AshFilm: FilmGrainTexture could not be loaded; grain is disabled. Expected %s"),
			*FilmGrainTexture.ToString());
	}
	return LoadedGrainTexture != nullptr;
}

void UAshFilmComponent::ApplyCurrentFrame(bool bForceLUT)
{
	if (!ResolveBinding())
	{
		return;
	}

	const EAppliedMode DesiredMode = GetDesiredMode();
	if (DesiredMode == EAppliedMode::Disabled)
	{
		if (AppliedMode != EAppliedMode::Disabled)
		{
			RestoreOwnedSettings();
			AppliedMode = EAppliedMode::Disabled;
		}
		return;
	}

	if (!Owned.bValid || DesiredMode != AppliedMode)
	{
		if (Owned.bValid)
		{
			RestoreOwnedSettings();
		}
		SnapshotOwnedSettings();
		Owned.Touched |= FieldCameraBlendWeight;
		Owned.Touched |= FieldPostProcessEnabled;
		Owned.Touched |= FieldPostProcessBlendWeight;
		Owned.Touched |= FieldPostProcessPriority;
		if (BoundCamera.IsValid())
		{
			BoundCamera->PostProcessBlendWeight = 1.0f;
		}
		if (BoundPostProcess.IsValid())
		{
			BoundPostProcess->bEnabled = true;
			BoundPostProcess->BlendWeight = 1.0f;
			BoundPostProcess->Priority = FMath::Max(BoundPostProcess->Priority, PostProcessPriority);
		}
		AppliedMode = DesiredMode;
		bForceLUT = true;
	}

	FPostProcessSettings* S = GetBoundSettings();
	if (!S || !Owned.bValid)
	{
		return;
	}

	if (DesiredMode == EAppliedMode::LowSuppressed)
	{
		Owned.Touched |= FieldColorSaturation;
		Owned.Touched |= FieldColorContrast;
		S->bOverride_ColorSaturation = true;
		S->ColorSaturation = NeutralColor;
		S->bOverride_ColorContrast = true;
		S->ColorContrast = NeutralColor;

		Owned.Touched |= FieldColorGradingIntensity;
		S->bOverride_ColorGradingIntensity = true;
		S->ColorGradingIntensity = 0.0f;

		Owned.Touched |= FieldBloomIntensity;
		S->bOverride_BloomIntensity = true;
		S->BloomIntensity = 0.0f;

		Owned.Touched |= FieldVignetteIntensity;
		S->bOverride_VignetteIntensity = true;
		S->VignetteIntensity = 0.0f;

		Owned.Touched |= FieldFilmGrainIntensity;
		Owned.Touched |= FieldFilmGrainBands;
		S->bOverride_FilmGrainIntensity = true;
		S->FilmGrainIntensity = 0.0f;
		S->bOverride_FilmGrainIntensityShadows = true;
		S->FilmGrainIntensityShadows = 0.0f;
		S->bOverride_FilmGrainIntensityMidtones = true;
		S->FilmGrainIntensityMidtones = 0.0f;
		S->bOverride_FilmGrainIntensityHighlights = true;
		S->FilmGrainIntensityHighlights = 0.0f;

		if (bApplyStockSsrApproximation)
		{
			Owned.Touched |= FieldSsrIntensity;
			Owned.Touched |= FieldSsrQuality;
			S->bOverride_ScreenSpaceReflectionIntensity = true;
			S->ScreenSpaceReflectionIntensity = 0.0f;
			S->bOverride_ScreenSpaceReflectionQuality = true;
			S->ScreenSpaceReflectionQuality = 0.0f;
		}
		return;
	}

	const bool bLUTReady = LUTOverride || UpdateRuntimeLUT(bForceLUT);
	if (bLUTReady)
	{
		Owned.Touched |= FieldColorGradingLUT;
		Owned.Touched |= FieldColorGradingIntensity;
		S->bOverride_ColorGradingLUT = true;
		S->ColorGradingLUT = GetActiveLUT();
		S->bOverride_ColorGradingIntensity = true;
		S->ColorGradingIntensity = 1.0f;

		if (bNeutralizeAtmosphereSaturationAndContrast)
		{
			Owned.Touched |= FieldColorSaturation;
			Owned.Touched |= FieldColorContrast;
			S->bOverride_ColorSaturation = true;
			S->ColorSaturation = NeutralColor;
			S->bOverride_ColorContrast = true;
			S->ColorContrast = NeutralColor;
		}
	}

	if (bApplySourceBloomThreshold)
	{
		Owned.Touched |= FieldBloomThreshold;
		S->bOverride_BloomThreshold = true;
		S->BloomThreshold = CurrentFrame.BloomThreshold;
	}
	if (bOwnBloomIntensity)
	{
		Owned.Touched |= FieldBloomIntensity;
		S->bOverride_BloomIntensity = true;
		S->BloomIntensity = CurrentFrame.BloomIntensity;
	}
	if (bOwnVignetteIntensity)
	{
		Owned.Touched |= FieldVignetteIntensity;
		S->bOverride_VignetteIntensity = true;
		S->VignetteIntensity = CurrentFrame.VignetteIntensity;
	}

	const bool bGrainReady = bApplyFilmGrain && EnsureGrainTexture();
	const float Grain = bGrainReady ? FMath::Max(0.0f, CurrentFrame.GrainIntensity) : 0.0f;
	Owned.Touched |= FieldFilmGrainIntensity;
	Owned.Touched |= FieldFilmGrainBands;
	Owned.Touched |= FieldFilmGrainThresholds;
	Owned.Touched |= FieldFilmGrainScale;
	Owned.Touched |= FieldFilmGrainTexture;
	S->bOverride_FilmGrainIntensity = true;
	S->FilmGrainIntensity = Grain;
	S->bOverride_FilmGrainIntensityShadows = true;
	S->FilmGrainIntensityShadows = 0.18f;
	S->bOverride_FilmGrainIntensityMidtones = true;
	S->FilmGrainIntensityMidtones = 1.0f;
	S->bOverride_FilmGrainIntensityHighlights = true;
	S->FilmGrainIntensityHighlights = 0.35f;
	S->bOverride_FilmGrainShadowsMax = true;
	S->FilmGrainShadowsMax = 0.23f;
	S->bOverride_FilmGrainHighlightsMin = true;
	S->FilmGrainHighlightsMin = 0.60f;
	S->bOverride_FilmGrainHighlightsMax = true;
	S->FilmGrainHighlightsMax = 0.96f;
	S->bOverride_FilmGrainScale = true;
	S->FilmGrainScale = FVector2f(1.0f, 1.0f);
	if (bGrainReady)
	{
		S->bOverride_FilmGrainTexture = true;
		S->FilmGrainTexture = LoadedGrainTexture;
	}

	if (bApplyStockSsrApproximation)
	{
		const FAshFilmQualityProfile& Profile = AshFilm::GetQualityProfile(QualityTier);
		Owned.Touched |= FieldSsrIntensity;
		Owned.Touched |= FieldSsrQuality;
		Owned.Touched |= FieldSsrMaxRoughness;
		S->bOverride_ScreenSpaceReflectionIntensity = true;
		S->bOverride_ScreenSpaceReflectionQuality = true;
		S->bOverride_ScreenSpaceReflectionMaxRoughness = true;
		if (Profile.bScreenSpaceReflections)
		{
			Owned.Touched |= FieldReflectionMethod;
			S->bOverride_ReflectionMethod = true;
			S->ReflectionMethod = EReflectionMethod::ScreenSpace;
			S->ScreenSpaceReflectionIntensity = FMath::Lerp(
				Profile.SsrOpacityDay * 100.0f,
				Profile.SsrOpacityNight * 100.0f,
				CurrentFrame.NightAmount);
			// UE quality is 0..100, not a step count. Expose the source step
			// budget as a conservative scalar rather than claiming a 1:1 port.
			S->ScreenSpaceReflectionQuality = FMath::Clamp(
				static_cast<float>(Profile.SsrGlossySteps),
				0.0f,
				100.0f);
			S->ScreenSpaceReflectionMaxRoughness = 0.52f;
		}
		else
		{
			S->ScreenSpaceReflectionIntensity = 0.0f;
			S->ScreenSpaceReflectionQuality = 0.0f;
			S->ScreenSpaceReflectionMaxRoughness = 0.52f;
		}
	}
}
