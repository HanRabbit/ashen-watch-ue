#include "AshAtmosphereAudioComponent.h"

#include "AshDay.h"
#include "AshPlayPawn.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundWave.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
const TCHAR* const AudioRoot = TEXT("/Game/ThreePlayable/Atmosphere/Audio/");

bool ReadSound(TObjectPtr<USoundBase>& OutSound, const TCHAR* AssetName)
{
	const FString Path = FString::Printf(TEXT("%s%s.%s"), AudioRoot, AssetName, AssetName);
	ConstructorHelpers::FObjectFinder<USoundBase> Finder(*Path);
	if (Finder.Succeeded())
	{
		OutSound = Finder.Object;
		return true;
	}
	return false;
}

void AddCue(
	TMap<FName, TObjectPtr<USoundBase>>& Map,
	const FName Id,
	const TCHAR* AssetName)
{
	TObjectPtr<USoundBase> Sound;
	if (ReadSound(Sound, AssetName))
	{
		Map.Add(Id, Sound);
	}
}

float Pulse(const double Time, const float Rate, const float Phase)
{
	return 0.5f + 0.5f * FMath::Sin(static_cast<float>(Time) * Rate + Phase);
}
}

UAshAtmosphereAudioComponent::UAshAtmosphereAudioComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;

	// Long-form, hand-baked sound beds. They are deliberately real wave assets,
	// not a runtime synthesizer, and are cooked by the CDO references.
	AddCue(LoopCues, TEXT("wind"), TEXT("AMB_Wind"));
	AddCue(LoopCues, TEXT("fire"), TEXT("AMB_Fire"));
	AddCue(LoopCues, TEXT("chapel"), TEXT("AMB_Chapel"));
	AddCue(LoopCues, TEXT("tension"), TEXT("AMB_Tension"));
	AddCue(LoopCues, TEXT("grey"), TEXT("AMB_GreyDrone"));
	AddCue(LoopCues, TEXT("wraith"), TEXT("AMB_WraithScrape"));

	AddCue(SfxCues, TEXT("pickup"), TEXT("SFX_Pickup"));
	AddCue(SfxCues, TEXT("deny"), TEXT("SFX_Deny"));
	AddCue(SfxCues, TEXT("repair"), TEXT("SFX_Repair"));
	AddCue(SfxCues, TEXT("door"), TEXT("SFX_Door"));
	AddCue(SfxCues, TEXT("gate"), TEXT("SFX_Gate"));
	AddCue(SfxCues, TEXT("bolt"), TEXT("SFX_Bolt"));
	AddCue(SfxCues, TEXT("pour"), TEXT("SFX_Pour"));
	AddCue(SfxCues, TEXT("light"), TEXT("SFX_Light"));
	AddCue(SfxCues, TEXT("snuff"), TEXT("SFX_Snuff"));
	AddCue(SfxCues, TEXT("eat"), TEXT("SFX_Eat"));
	AddCue(SfxCues, TEXT("chest"), TEXT("SFX_Chest"));
	AddCue(SfxCues, TEXT("duskWarn"), TEXT("SFX_DuskWarn"));
	AddCue(SfxCues, TEXT("ring"), TEXT("SFX_Ring"));
	AddCue(SfxCues, TEXT("bell"), TEXT("SFX_Bell"));
	AddCue(SfxCues, TEXT("greyAlert"), TEXT("SFX_GreyAlert"));
	AddCue(SfxCues, TEXT("greyWindup"), TEXT("SFX_GreyWindup"));
	AddCue(SfxCues, TEXT("greyStrike"), TEXT("SFX_GreyStrike"));
	AddCue(SfxCues, TEXT("wraithAlert"), TEXT("SFX_WraithAlert"));
	AddCue(SfxCues, TEXT("wraithWindup"), TEXT("SFX_WraithWindup"));
	AddCue(SfxCues, TEXT("wraithStrike"), TEXT("SFX_WraithStrike"));
	AddCue(SfxCues, TEXT("recoil"), TEXT("SFX_Recoil"));
	AddCue(SfxCues, TEXT("bang"), TEXT("SFX_Bang"));
	AddCue(SfxCues, TEXT("doorBurst"), TEXT("SFX_DoorBurst"));
	AddCue(SfxCues, TEXT("hurt"), TEXT("SFX_Hurt"));

	AddCue(SfxCues, TEXT("wind-chain-rattle"), TEXT("SFX_WindChain_Rattle"));
	AddCue(SfxCues, TEXT("wind-chain-gust"), TEXT("SFX_WindChain_Gust"));
	AddCue(SfxCues, TEXT("wind-chain-hook"), TEXT("SFX_WindChain_Hook"));

	AddCue(SfxCues, TEXT("footstep-mud-1"), TEXT("SFX_Footstep_Mud_01"));
	AddCue(SfxCues, TEXT("footstep-mud-2"), TEXT("SFX_Footstep_Mud_02"));
	AddCue(SfxCues, TEXT("footstep-mud-3"), TEXT("SFX_Footstep_Mud_03"));
	AddCue(SfxCues, TEXT("footstep-stone-1"), TEXT("SFX_Footstep_Stone_01"));
	AddCue(SfxCues, TEXT("footstep-stone-2"), TEXT("SFX_Footstep_Stone_02"));
	AddCue(SfxCues, TEXT("footstep-stone-3"), TEXT("SFX_Footstep_Stone_03"));
	AddCue(SfxCues, TEXT("footstep-wood-1"), TEXT("SFX_Footstep_Wood_01"));
	AddCue(SfxCues, TEXT("footstep-wood-2"), TEXT("SFX_Footstep_Wood_02"));
	AddCue(SfxCues, TEXT("footstep-wood-3"), TEXT("SFX_Footstep_Wood_03"));
}

void UAshAtmosphereAudioComponent::BeginPlay()
{
	Super::BeginPlay();
	CreateAttenuation();

	// Authored loops are plain SoundWaves so the package has no cue graph/editor
	// dependency. Marking them here is safe because each wave is dedicated to looping.
	for (const TPair<FName, TObjectPtr<USoundBase>>& Pair : LoopCues)
	{
		if (USoundWave* Wave = Cast<USoundWave>(Pair.Value))
		{
			Wave->bLooping = true;
		}
	}
	EnsureLoopPlayers();
	AutoSampleAshDay();
	ApplyLoopTargets();
}

void UAshAtmosphereAudioComponent::TickComponent(
	const float DeltaTime,
	const ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (bPaused)
	{
		return;
	}
	AmbientPulseTime += DeltaTime;
	if (bAutoTrackAshDay)
	{
		AutoSampleAshDay();
	}
	ApplyLoopTargets();

	for (const TPair<FName, TObjectPtr<UAudioComponent>>& Pair : LoopPlayers)
	{
		if (!Pair.Value)
		{
			continue;
		}
		const float Current = CurrentLoopVolumes.FindRef(Pair.Key);
		const float Target = TargetLoopVolumes.FindRef(Pair.Key);
		const float Next = FMath::FInterpTo(Current, Target, DeltaTime, GainInterpSpeed);
		CurrentLoopVolumes.Add(Pair.Key, Next);
		Pair.Value->SetVolumeMultiplier(Next);
	}
}

void UAshAtmosphereAudioComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (const TPair<FName, TObjectPtr<UAudioComponent>>& Pair : LoopPlayers)
	{
		if (Pair.Value)
		{
			Pair.Value->Stop();
		}
	}
	LoopPlayers.Reset();
	CurrentLoopVolumes.Reset();
	TargetLoopVolumes.Reset();
	Super::EndPlay(EndPlayReason);
}

void UAshAtmosphereAudioComponent::SetAmbientState(
	const EAshAtmosphereZone NewZone,
	const bool bNewNight,
	const bool bNewHearthLit)
{
	Zone = NewZone;
	bNight = bNewNight;
	bHearthLit = bNewHearthLit;
}

void UAshAtmosphereAudioComponent::SetNightAmount(const float NewNightAmount)
{
	NightAmount = FMath::Clamp(NewNightAmount, 0.0f, 1.0f);
}

void UAshAtmosphereAudioComponent::SetThreat(const float NewThreat)
{
	Threat = FMath::Clamp(NewThreat, 0.0f, 1.0f);
}

void UAshAtmosphereAudioComponent::SetGhostProximity(const float NewGreyNear, const float NewWraithNear)
{
	GreyNear = FMath::Clamp(NewGreyNear, 0.0f, 1.0f);
	WraithNear = FMath::Clamp(NewWraithNear, 0.0f, 1.0f);
}

bool UAshAtmosphereAudioComponent::PlaySfxAt(
	const FName CueId,
	const FVector Location,
	const bool bAudible,
	const float VolumeScale)
{
	if (!bEnableOneShots || !AshAtmosphere::ShouldEmitCue(bAudible, CueId))
	{
		return false;
	}
	const TObjectPtr<USoundBase>* Sound = SfxCues.Find(CueId);
	if (!Sound || !*Sound)
	{
		return false;
	}
	UGameplayStatics::SpawnSoundAtLocation(
		this,
		*Sound,
		Location,
		FRotator::ZeroRotator,
		MasterVolume * FMath::Max(0.0f, VolumeScale),
		FMath::FRandRange(0.97f, 1.03f),
		0.0f,
		SpatialAttenuation,
		nullptr,
		true);
	return true;
}

bool UAshAtmosphereAudioComponent::PlaySfx2D(
	const FName CueId,
	const bool bAudible,
	const float VolumeScale)
{
	if (!bEnableOneShots || !AshAtmosphere::ShouldEmitCue(bAudible, CueId))
	{
		return false;
	}
	const TObjectPtr<USoundBase>* Sound = SfxCues.Find(CueId);
	if (!Sound || !*Sound)
	{
		return false;
	}
	UGameplayStatics::SpawnSound2D(
		this,
		*Sound,
		MasterVolume * FMath::Max(0.0f, VolumeScale),
		FMath::FRandRange(0.98f, 1.02f),
		0.0f,
		nullptr,
		false,
		true);
	return true;
}

bool UAshAtmosphereAudioComponent::PlayWindChain(
	const EAshWindChainCue Cue,
	const bool bAudible)
{
	return PlaySfxAt(
		AshAtmosphere::WindChainCueId(Cue),
		AshAtmosphere::WindChainSourceUe(),
		bAudible,
		0.92f);
}

bool UAshAtmosphereAudioComponent::PlayFootstep(const bool bWood, const bool bSprint, const bool bMud)
{
	const int32 Variant = FootstepIndex++ % 3 + 1;
	const TCHAR* Surface = bMud ? TEXT("mud") : bWood ? TEXT("wood") : TEXT("stone");
	const FName CueId(*FString::Printf(TEXT("footstep-%s-%d"), Surface, Variant));
	const float Level = (bSprint ? 0.62f : 0.36f) * (bMud ? 1.08f : 1.0f);
	return PlaySfx2D(CueId, true, Level * FMath::FRandRange(0.92f, 1.08f));
}

void UAshAtmosphereAudioComponent::SetPaused(const bool bNewPaused)
{
	if (bPaused == bNewPaused)
	{
		return;
	}
	bPaused = bNewPaused;
	for (const TPair<FName, TObjectPtr<UAudioComponent>>& Pair : LoopPlayers)
	{
		if (Pair.Value)
		{
			Pair.Value->SetPaused(bPaused);
		}
	}
}

int32 UAshAtmosphereAudioComponent::GetLoadedCueCount() const
{
	return SfxCues.Num() + LoopCues.Num();
}

void UAshAtmosphereAudioComponent::EnsureLoopPlayers()
{
	if (!bEnableAmbientLoops)
	{
		return;
	}
	for (const TPair<FName, TObjectPtr<USoundBase>>& Pair : LoopCues)
	{
		if (!Pair.Value || LoopPlayers.Contains(Pair.Key))
		{
			continue;
		}
		if (UAudioComponent* Player = CreateLoopPlayer(Pair.Key, Pair.Value))
		{
			LoopPlayers.Add(Pair.Key, Player);
			CurrentLoopVolumes.Add(Pair.Key, 0.0f);
			TargetLoopVolumes.Add(Pair.Key, 0.0f);
		}
	}
}

void UAshAtmosphereAudioComponent::ApplyLoopTargets()
{
	const float Duck = 1.0f - ThreatDuck * Threat;
	const float Night = FMath::Max(NightAmount, bNight ? 1.0f : 0.0f);
	const float Wind =
		Zone == EAshAtmosphereZone::None ? 0.0f
		: Zone == EAshAtmosphereZone::Courtyard ? FMath::Lerp(0.40f, 0.56f, Night)
		: FMath::Lerp(0.10f, 0.15f, Night);
	const float Fire = Zone == EAshAtmosphereZone::Gatehouse && bHearthLit ? FMath::Lerp(0.14f, 0.23f, Night) : 0.0f;
	const float Chapel = Zone == EAshAtmosphereZone::Chapel ? 0.30f : 0.0f;
	const float Tension = Threat * 0.36f;
	const float Grey = GreyNear * FMath::Lerp(0.30f, 0.48f, Night);
	const float Wraith = WraithNear * (0.08f + 0.08f * Pulse(AmbientPulseTime, 7.0f, 0.0f));

	TargetLoopVolumes.Add(TEXT("wind"), Wind * Duck * MasterVolume);
	TargetLoopVolumes.Add(TEXT("fire"), Fire * Duck * MasterVolume);
	TargetLoopVolumes.Add(TEXT("chapel"), Chapel * Duck * MasterVolume);
	TargetLoopVolumes.Add(TEXT("tension"), Tension * MasterVolume);
	TargetLoopVolumes.Add(TEXT("grey"), Grey * MasterVolume);
	TargetLoopVolumes.Add(TEXT("wraith"), Wraith * Duck * MasterVolume);
}

void UAshAtmosphereAudioComponent::AutoSampleAshDay()
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0);
	const AAshPlayPawn* Pawn = PC ? Cast<AAshPlayPawn>(PC->GetPawn()) : nullptr;
	if (!Pawn)
	{
		Zone = EAshAtmosphereZone::None;
		return;
	}

	const Ashen::FDayState& Day = Pawn->DayState();
	const Ashen::FWalker& Walker = Pawn->Pose();
	const Ashen::ERegion Region = Ashen::RegionAt3(Walker.X, Walker.Z, Walker.Floor);
	Zone = Region == Ashen::ERegion::Gatehouse
		? EAshAtmosphereZone::Gatehouse
		: Region == Ashen::ERegion::Chapel
			? EAshAtmosphereZone::Chapel
			: EAshAtmosphereZone::Courtyard;
	bNight = Day.Phase == Ashen::EDayPhase::Night;
	bHearthLit = Day.Hearth.Lit;
	if (Day.Phase != Ashen::EDayPhase::Night)
	{
		NightAmount = Day.Phase == Ashen::EDayPhase::Dusk
			? FMath::Clamp(static_cast<float>(Day.Clock / Ashen::DuskLength), 0.0f, 1.0f)
			: 0.0f;
	}
	else
	{
		NightAmount = 1.0f;
	}
}

void UAshAtmosphereAudioComponent::SetLoopVolume(const FName CueId, const float Target01) const
{
	if (const TObjectPtr<UAudioComponent>* Player = LoopPlayers.Find(CueId))
	{
		if (*Player)
		{
			(*Player)->SetVolumeMultiplier(FMath::Clamp(Target01, 0.0f, 1.0f));
		}
	}
}

UAudioComponent* UAshAtmosphereAudioComponent::CreateLoopPlayer(const FName CueId, USoundBase* Sound)
{
	AActor* Owner = GetOwner();
	if (!Owner || !Sound)
	{
		return nullptr;
	}
	UAudioComponent* Player = NewObject<UAudioComponent>(Owner, FName(*FString::Printf(TEXT("AshAmbient_%s"), *CueId.ToString())));
	if (!Player)
	{
		return nullptr;
	}
	Player->bAutoActivate = false;
	Player->bAllowSpatialization = false;
	Player->bIsUISound = false;
	Player->SetSound(Sound);
	Owner->AddInstanceComponent(Player);
	Player->RegisterComponent();
	Player->SetVolumeMultiplier(0.0f);
	Player->Play(0.0f);
	return Player;
}

void UAshAtmosphereAudioComponent::CreateAttenuation()
{
	if (SpatialAttenuation)
	{
		return;
	}
	SpatialAttenuation = NewObject<USoundAttenuation>(this);
	FSoundAttenuationSettings& Settings = SpatialAttenuation->Attenuation;
	Settings.bAttenuate = true;
	Settings.bSpatialize = true;
	Settings.bAttenuateWithLPF = true;
	Settings.DistanceAlgorithm = EAttenuationDistanceModel::Linear;
	Settings.AttenuationShape = EAttenuationShape::Sphere;
	Settings.AttenuationShapeExtents = FVector(150.0f, 0.0f, 0.0f);
	Settings.FalloffDistance = 1600.0f;
	Settings.dBAttenuationAtMax = -60.0f;
}
