#include "AshPlayPawn.h"
#include "AshMorningBell.h"
#include "AshReplyBell.h"
#include "AshCollision.h"
#include "AshNight.h"
#include "AshCourtDressing.h"
#include "AshInteriorFinish.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "AshCourtyardReview.h"
#include "AshCharactersPresentationComponent.h"
#include "AshCharactersCameraComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "EngineUtils.h"
#include "Engine/TextureLightProfile.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Misc/CoreDelegates.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "AshAtmosphereDirector.h"
#include "AshAtmosphereWorldSubsystem.h"
#include "AshAtmosphereAudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "AshMechanismWorldSubsystem.h"
#include "AshFilmComponent.h"
#include "AshYardWorldSubsystem.h"
#include "AshYardDetails.h"
#include "AshYardFootprintComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"

AAshPlayPawn::AAshPlayPawn()
{
    PrimaryActorTick.bCanEverTick = true;
    // GameMode spawns this pawn regardless of UE collision; TS geometry is authoritative.
    SpawnCollisionHandlingMethod = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto *Origin = CreateDefaultSubobject<USceneComponent>(TEXT("SimOrigin"));
    SetRootComponent(Origin);
    Characters = CreateDefaultSubobject<UAshCharactersPresentationComponent>(TEXT("WatchCharacters"));
    Characters->SetupAttachment(Origin);
    Film = CreateDefaultSubobject<UAshFilmComponent>(TEXT("WatchFilm"));
    Film->bAutoFindCameraOnOwner = false;
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("PlayerView"));
    Camera->SetupAttachment(Origin);
    Camera->SetRelativeLocation(FVector(0, 0, 162));
    Camera->FieldOfView =
        FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(27.5f)) * 16 / 9));
    Lantern = CreateDefaultSubobject<UPointLightComponent>(TEXT("HeldLantern"));
    Lantern->SetupAttachment(Origin);
    Lantern->SetRelativeLocation(FVector(12, 18, 115));
    Lantern->SetLightColor(FLinearColor(1.f, .63f, .31f));
    // Main light is the frosted lantern, not the pin-sized flame sprite.
    Lantern->SetSourceRadius(15.f);
    Lantern->SetSoftSourceRadius(19.f);
    Lantern->SetSourceLength(0.f); // A compact diffuse emitter, not a ten-centimetre tube.
    Lantern->SetSpecularScale(.23f);
    Lantern->SetVolumetricScatteringIntensity(.13f);
    // Give the shoulder-height wick enough diffuse reach to read the next few flags.
    Lantern->SetIntensity(1440.f);
    Lantern->SetAttenuationRadius(820.f);
    Lantern->SetVisibility(false);
}

void AAshPlayPawn::CalcCamera(float Dt, FMinimalViewInfo &Out)
{
    if (Characters && Characters->GetOverShoulderCamera())
    {
        Characters->GetOverShoulderCamera()->GetCameraView(Dt, Out);
        // Add the skill grade to this view only. Do not accumulate changes in the persistent grade,
        // change exposure, blur the warning silhouette, or reveal threats behind the camera.
        if (!MenuOpen() && Quality>0 && SpectralSilver+SpectralSoot>.002f)
        {
            auto& PP=Out.PostProcessSettings; PP.bOverride_ColorGainShadows=true;
            PP.ColorGainShadows=FVector4(1-.034f*SpectralSilver+.024f*SpectralSoot,1+.013f*SpectralSilver-.017f*SpectralSoot,1+.068f*SpectralSilver-.041f*SpectralSoot,1);
            PP.bOverride_BloomThreshold=true; PP.BloomThreshold=1.10f-.20f*FMath::Max(SpectralSilver,SpectralSoot);
        }
        // Vitals read through the lens, not only the HUD: cold drains colour and
        // closes the frame edge, a ghost strike flashes and smears, low health narrows
        // the view. Additive to this view only; no exposure change, no gameplay effect.
        // Survival feedback, so it stays on at every quality tier; only the smear follows the comfort toggle.
        if (!MenuOpen() && !IsTitleScene())
        {
            auto& PP=Out.PostProcessSettings;
            const float Chill=VitalsCold, Strike=VitalsHurt, Weak=VitalsWeak;
            if (Chill+Strike+Weak>.002f)
            {
                PP.bOverride_ColorSaturation=true;
                const float Sat=(1.f-.42f*Chill)*(1.f-.30f*Weak);
                PP.ColorSaturation=FVector4(PP.ColorSaturation.X*Sat,PP.ColorSaturation.Y*Sat*(1.f+.02f*Chill),
                                            PP.ColorSaturation.Z*Sat*(1.f+.06f*Chill),PP.ColorSaturation.W);
                PP.bOverride_ColorGainMidtones=true;
                PP.ColorGainMidtones=FVector4(1.f-.05f*Chill+.10f*Strike,1.f-.01f*Chill-.04f*Strike,1.f+.07f*Chill-.06f*Strike,1.f);
                PP.bOverride_VignetteIntensity=true;
                PP.VignetteIntensity=FMath::Min(1.2f,PP.VignetteIntensity+.38f*Chill+.55f*Weak+.30f*Strike);
                if (bCameraShake)
                {
                    PP.bOverride_SceneFringeIntensity=true;
                    PP.SceneFringeIntensity=PP.SceneFringeIntensity+2.4f*Strike;
                    PP.bOverride_MotionBlurAmount=true;
                    PP.MotionBlurAmount=PP.MotionBlurAmount+.45f*Strike;
                }
            }
        }
        if (IsTitleScene())
        {
            Out.Location = FVector(-750, -250, 520);
            Out.Rotation = (FVector(1100, -2200, 420) - Out.Location).Rotation();
        }
        return;
    }
    Super::CalcCamera(Dt, Out);
}
void AAshPlayPawn::BeginPlay()
{
    Super::BeginPlay();
    Characters->BindGameplayLantern(Lantern);
    if (auto* Cam = Characters->GetOverShoulderCamera()) Film->SetCameraTarget(Cam);
    FString SavePath = AshCheckpoint::DefaultSavePath(), Override;
    if (FParse::Value(FCommandLine::Get(), TEXT("AshProfile="), Override))
        SavePath = FPaths::Combine(Override, TEXT("checkpoint.json"));
    SettingsPath = FPaths::Combine(FPaths::GetPath(SavePath), TEXT("preferences.ini"));
    Session = MakeUnique<AshCheckpoint::FSession>(SavePath);
    LoadPreferences();
    // Apply the actual selected tier even on first boot: host defaults may be High
    // while the menu says Cinematic. ApplyPreferences leaves editor scalability alone.
    ApplyPreferences(true);
    Day = Ashen::NewDayState();
    StorageNote = Session->GetLastLoadResult().Message;
    ChangePage(TEXT("Title"));
    FCoreDelegates::ApplicationWillDeactivateDelegate.AddUObject(this, &AAshPlayPawn::FocusLost);

    // Angular transmission of frosted glass. The metal base and cap obstruct light gradually;
    // the horizon remains open. Keep the gameplay/fuel-controlled brightness, not lumens from a file.
    auto* ChimneyProfile=LoadObject<UTextureLightProfile>(nullptr,TEXT("/Game/ThreePlayable/InteriorFinish/IES_FrostedChimney.IES_FrostedChimney"));
    auto FitChimney=[ChimneyProfile](UPointLightComponent* L)
    {
        if (!ChimneyProfile) return;
        L->SetWorldRotation(FRotator(-90,0,0));
        L->SetIESTexture(ChimneyProfile);
        L->SetUseIESBrightness(false);
    };
    FitChimney(Lantern);
    // Source positions live in the sim frame (+Z north), not UE world space.
    for (const FVector &Location :
         {FVector(-272, 440, 58), FVector(-500, -2880, 270), FVector(2700, -1850, 145), FVector(-920, -1400, 500)})
    {
        auto *L = NewObject<UPointLightComponent>(this);
        L->SetMobility(EComponentMobility::Movable);
        L->SetLightColor(FLinearColor(1, .55f, .26f));
        L->SetAttenuationRadius(800);
        const int32 Index=FixedLights.Num(); // hearth, wall oil lamp, chapel and yard braziers
        const float Radii[]={37.f,16.f,22.f,25.f}, Soft[]={43.f,21.f,29.f,32.f};
        L->SetSourceRadius(Radii[Index]); L->SetSoftSourceRadius(Soft[Index]);
        L->SetSourceLength(Index==0 ? 36.f : Index==1 ? 14.f : 7.f); L->SetSpecularScale(Index==0 ? .21f : Index==1 ? .25f : .55f);
        L->SetIntensity(Index==0 ? 635.f : Index==1 ? 710.f : 1000.f);
        L->SetVisibility(false);
        L->RegisterComponent();
        L->SetWorldLocation(Location);
        if(Index==0) L->SetWorldRotation(FRotationMatrix::MakeFromZ(FVector::RightVector).Rotator());
        if(Index==1) FitChimney(L);
        FixedLights.Add(L);
    }
    UE_LOG(LogTemp,Display,TEXT("ASH_SOFT_PRACTICALS lantern=%.1f/%.1f hearth=%.1f/%.1f"),Lantern->SourceRadius,Lantern->SoftSourceRadius,FixedLights[0]->SourceRadius,FixedLights[0]->SoftSourceRadius);
    if (ChimneyProfile) UE_LOG(LogTemp,Display,TEXT("ASH_CHIMNEY_GLASS_PROFILE held=1 wall=1 absolute_ies_power=0"));
    LocateSceneParts();
    if (GetWorld()->GetMapName().Contains(TEXT("ThreePlayable")))
    {
        MorningBell=GetWorld()->SpawnActor<AAshMorningBell>(AAshMorningBell::GetAuthoredPivotWorldCm(),FRotator::ZeroRotator);
        // The riveted foot seats on the parapet rail at Z=498; outside the battlement walking lane.
        ReplyBell=GetWorld()->SpawnActor<AAshReplyBell>(FVector(27,-2880,498),FRotator::ZeroRotator);
        // Day-prop meshes have world coordinates baked into their vertices.
        // Seat the bowl on the 30 cm prep stone and the supplies on the 111.765 cm rack plank.
        if (AActor* MealBowl = Props.FindRef(TEXT("AW_Prop_mealBowl")).Get())
            MealBowl->SetActorLocation(FVector(-40.0, 0.0, -2.05));
        if (AActor* ShelfItems = Props.FindRef(TEXT("AW_Prop_shelfItems")).Get())
            ShelfItems->SetActorLocation(FVector(0.0, 0.0, -0.30));
        // Set only the loose board against the crate's far rim, with its foot on the 55 cm sill.
        if (AActor* CrateLid = Props.FindRef(TEXT("AW_Prop_crateLid")).Get())
            CrateLid->SetActorLocation(FVector(22.65, 0.0, -0.46));

        AshMountInteriorHistory(*GetWorld());
        FuelBed=AshBindFuelBed(Props.FindRef(TEXT("AW_Prop_hearthCoals")).Get());
    }
    Present(1, 0);
}

void AAshPlayPawn::LocateSceneParts()
{
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        AActor *A = *It;
        int Index = INDEX_NONE;
        double Delta = 0;
        for (const FName &Tag : A->Tags)
        {
            if (Tag == TEXT("AW_Door_gatehouse"))
                Index = 0;
            else if (Tag == TEXT("AW_Door_gate"))
                Index = 1;
            else if (Tag == TEXT("AW_Door_chapelFrontL") || Tag == TEXT("AW_Door_chapelFrontR"))
                Index = 2;
            else if (Tag.ToString().StartsWith(TEXT("AW_OpenYaw=")))
                Delta = FCString::Atod(*Tag.ToString().RightChop(11));
            else if (Tag.ToString().StartsWith(TEXT("AW_Prop_")))
            {
                Props.Add(Tag, A);
                if (Tag == TEXT("AW_Prop_taskBoard"))
                {
                    // Replace only the existing sheet. A second coincident decal would shimmer at the door.
                    auto* Mesh=A->FindComponentByClass<UStaticMeshComponent>();
                    if (Mesh && Mesh->GetNumMaterials()>=2)
                        if (auto* Paper=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/ThreePlayable/DutyNotice/M_DutyNotice.M_DutyNotice")))
                            Mesh->SetMaterial(1,Paper);
                }
            }
        }
        if (Index != INDEX_NONE)
        {
            Leaves.Add({A, A->GetActorRotation(), Delta, 0., Index});
            if (auto* Cam=Characters->GetOverShoulderCamera())
                Cam->RegisterDoorLeaf(A->FindComponentByClass<UStaticMeshComponent>());
        }
    }
}

void AAshPlayPawn::EndPlay(const EEndPlayReason::Type Reason)
{
    if (IsValid(MorningBell) && Reason==EEndPlayReason::Destroyed) MorningBell->Destroy();
    if (IsValid(ReplyBell) && Reason==EEndPlayReason::Destroyed) ReplyBell->Destroy();
    FCoreDelegates::ApplicationWillDeactivateDelegate.RemoveAll(this);
    Super::EndPlay(Reason);
}
void AAshPlayPawn::ResetSession(bool Restore, bool Retry)
{
    AshCheckpoint::FSnapshot Snap;
    if (Restore && !(Retry ? Session->RetryNight(Snap, Day.Played) : Session->ContinueDusk(Snap)))
    {
        Toast = TEXT("尚无可用的黄昏存档");
        ToastSeconds = 3;
        return;
    }
    Day = Ashen::NewDayState();
    Walker = {};
    Ghosts = {};
    Ember.Reset();
    Parents.Reset();
    WindFacts.Reset();
    bSawChain = false;
    BellAge = 100;
    if (MorningBell) MorningBell->ResetToRest();
    if (ReplyBell) ReplyBell->ResetToRest();
    ResetPresentation();
    if (Restore)
    {
        // Checkpoint JSON follows Three.js (positive pitch looks down); UE controls are positive up.
        double SourcePitch = 0;
        AshCheckpoint::ApplyDusk(Snap, Day, Walker, Yaw, SourcePitch);
        Pitch = FMath::Clamp(-SourcePitch, -UE_PI * 55. / 180., UE_PI * 55. / 180.);
    }
    else
    {
        Day.Difficulty = PendingDifficulty;
        Day.Relief.Chapter = Ashen::EReliefChapter::FirstBell;
        const auto Cleared = Session->NewGame();
        StorageNote = Cleared.bPersisted ? FString() : Cleared.Message;
        Yaw = 0;
        Pitch = -.12;
        Day.WindChain = Ashen::NewWindChain(GetTypeHash(FGuid::NewGuid()), !bWatchStarted);
        bWatchStarted = true;
        WritePreferences();
    }
    Day.bPlayableHoldInput = true; // Old one-watch saves also use the current controls.
    Steering.Reset(Yaw);
    Previous = Walker;
    ChangePage({});
    if (auto *Cam = Characters->GetOverShoulderCamera())
        Cam->ResetCamera();
    Day.SnapshotUser = this;
    Day.OnDuskSnapshot = [](void *User, const Ashen::FDayState &S)
    { static_cast<AAshPlayPawn *>(User)->SaveDusk(S); };
    UE_LOG(LogTemp, Display, TEXT("AshWatch session: %s; retries=%d"),
           Restore ? TEXT("restored dusk") : TEXT("new watch"), RetryCount());
}
void AAshPlayPawn::ResetPresentation()
{
    for(auto& Position:PreviousShadeLocations)Position.Reset();
    Queued.Reset();
    Toast.Reset();
    Subtitle.Reset();
    ToastSeconds = SubtitleTime = Threat = StepDist = 0;
    SpectralSoot=SpectralSilver=0;
    VitalsCold=VitalsHurt=VitalsWeak=0;
    bNextLeft = true;
    if (auto* Yard = UAshYardFunctionLibrary::GetAshYardDetails(this))
        Yard->GetFootprintComponent()->ClearFootprints();
    bAwaitAim = true;
}
void AAshPlayPawn::CaptureEmber()
{
    // Only a calm hearth makes a fair restart point: no shade mid-strike or inside the gatehouse.
    for (const auto& G : Ghosts.Ghosts)
        if (Ashen::GhostThreatens(G)) return;
    if (!Ember) Ember = MakeUnique<FEmber>();
    Ember->Day = Day;
    Ember->Day.PendingEvents.Reset();
    Ember->Day.PendingNoises.Reset();
    Ember->Day.LastToast.Reset();
    Ember->Day.BoardOpen = false;
    Ember->Day.OpenRepair = Ashen::ERepairId::None;
    Ember->Day.HurtFlash = 0;
    Ember->Walker = Walker;
    Ember->Ghosts = Ghosts;
    Ember->Ghosts.Events.Reset();
    Ember->Ghosts.Noises.Reset();
    Ember->Yaw = Yaw;
    Ember->Pitch = Pitch;
    EmberStamp = Day.Played;
}
double AAshPlayPawn::EmberAge() const
{
    return Ember ? FMath::Max(0., Day.Played - EmberStamp) : 0.;
}
void AAshPlayPawn::RestoreEmber()
{
    if (!Ember) return;
    const double Played = FMath::Max(Day.Played, Ember->Day.Played);
    Day = Ember->Day;
    Day.Played = Played;
    Day.Relief.Hold = Ashen::EWatchHold::None;
    Day.bExternalPause = false;
    Walker = Ember->Walker;
    Ghosts = Ember->Ghosts;
    Ghosts.bInvalidatePathsRequested = true;
    Yaw = Ember->Yaw;
    Pitch = Ember->Pitch;
    Previous = Walker;
    Steering.Reset(Yaw);
    ResetPresentation();
    ChangePage({});
    if (auto *Cam = Characters->GetOverShoulderCamera())
        Cam->ResetCamera();
    Day.SnapshotUser = this;
    Day.OnDuskSnapshot = [](void *User, const Ashen::FDayState &S)
    { static_cast<AAshPlayPawn *>(User)->SaveDusk(S); };
    Toast = TEXT("回到炉边的余烬：炉火、物资与幽影都退回到那一刻");
    ToastSeconds = 3.5;
    EmberStamp = Day.Played;
}
bool AAshPlayPawn::IsMakingNoise() const
{
    return Day.Phase == Ashen::EDayPhase::Night && bSprinting && (MoveForward != 0 || MoveSide != 0) && !Day.IsUiPaused();
}
void AAshPlayPawn::SaveDusk(const Ashen::FDayState &S)
{
    const auto R = Session->SaveDusk(AshCheckpoint::CaptureDusk(S, Walker, Yaw, -Pitch));
    StorageNote = R.bPersisted ? FString() : TEXT("黄昏仅存于本次运行；写盘失败");
    UE_LOG(LogTemp, Display, TEXT("AshWatch checkpoint: accepted=%d persisted=%d"), int(R.bAccepted),
           int(R.bPersisted));
}
void AAshPlayPawn::PresentFootstep(const FVector& Direction, bool Sprint)
{
    const FVector Center(Walker.X * 100, -Walker.Z * 100, Walker.Y * 100);
    FVector Sole = Center + FVector::CrossProduct(FVector::UpVector, Direction) * (bNextLeft ? -10. : 10.);
    FVector Foot;
    if (Characters->GetWatchmanFootWorldLocation(bNextLeft ? EAshCharactersFoot::Left : EAshCharactersFoot::Right, Foot)
        && FVector::Dist2D(Foot, Center) <= 90.) { Sole.X = Foot.X; Sole.Y = Foot.Y; }
    const bool Ground = Walker.Floor == Ashen::EFloor::F1;
    const bool Wood = Ground && Ashen::RegionAt(Sole.X / 100., -Sole.Y / 100.) == Ashen::ERegion::Gatehouse;
    const bool Mud = Ground && !Wood && UAshYardFunctionLibrary::IsAshYardMud(this, Sole);
    if (Mud)
        if (auto* Yard = UAshYardFunctionLibrary::GetAshYardDetails(this))
            Yard->GetFootprintComponent()->NotifyFootstep(Sole, Direction, bNextLeft, Sprint ? 1.f : .82f);
    if (auto* Director = UAshAtmosphereFunctionLibrary::GetAshAtmosphereDirector(this))
        if (auto* Audio = Director->GetAudioComponent()) Audio->PlayFootstep(Wood, Sprint, Mud);
    bNextLeft = !bNextLeft;
}
void AAshPlayPawn::SetSubtitle(const FString &Text, bool Located, double X, double Z)
{
    Subtitle = Text;
    // Reading time grows with the line: about seven CJK glyphs a second, never under 3.5 s.
    SubtitleTime = FMath::Clamp(1.6 + Text.Len() / 7.0, 3.5, 8.0);
    if (Located)
    {
        double Dx = X - Walker.X, Dz = Z - Walker.Z, Dist = FMath::Sqrt(Dx * Dx + Dz * Dz);
        const TCHAR *Dirs[] = {TEXT("前"), TEXT("右前"), TEXT("右"), TEXT("右后"),
                               TEXT("后"), TEXT("左后"), TEXT("左"), TEXT("左前")};
        if (Dist > 1.5)
            Subtitle += FString::Printf(
                TEXT("  ·  %s %d 米"),
                Dirs[(FMath::RoundToInt(FMath::UnwindRadians(FMath::Atan2(Dx, Dz) - Yaw) / (UE_PI / 4)) + 8) % 8],
                FMath::RoundToInt(Dist));
    }
}
void AAshPlayPawn::PresentEvents()
{
    auto *Director = UAshAtmosphereFunctionLibrary::GetAshAtmosphereDirector(this);
    for (const auto &E : Day.PendingEvents)
    {
        if(E.Kind==Ashen::EDayEventKind::Sfx && E.Id.StartsWith(TEXT("wind-chain-")))
        {
            if (auto* Mechanisms=UAshMechanismWorldSubsystem::Get(this))
                Mechanisms->NotifyWindChainEvent(FName(*E.Id));
        }
        if (Director)
            Director->PlayDayEvent(E, Day, Walker);
        if (E.Kind == Ashen::EDayEventKind::Toast)
        {
            Toast = E.Text;
            ToastSeconds = FMath::Clamp(1.4 + E.Text.Len() / 9.0, 2.5, 6.0);
            // Tending the gatehouse fire at night, or bringing the clapper home, banks an ember.
            if (Day.Phase == Ashen::EDayPhase::Night &&
                (E.Text.StartsWith(TEXT("添了柴")) || E.Text.StartsWith(TEXT("钟舌带回了门房"))))
            {
                const bool bHad = HasEmber();
                CaptureEmber();
                if (HasEmber())
                    Toast += bHad ? TEXT("  ·  余烬已更新") : TEXT("  ·  炉边留下余烬：倒下可从此处再起");
            }
            if (!StorageNote.IsEmpty() && Toast.Contains(TEXT("自动存档")))
                Toast = StorageNote;
        }
        if (E.Kind == Ashen::EDayEventKind::Subtitle)
        {
            bool Wind = E.Id.StartsWith(TEXT("wind-chain-"));
            SetSubtitle(E.Text, Wind, Ashen::WindStandX, Ashen::WindSourceZ);
            if (Wind && (Day.Phase == Ashen::EDayPhase::Day || Day.Phase == Ashen::EDayPhase::Dusk))
                WindFacts.AddUnique(FString(Day.Phase == Ashen::EDayPhase::Day ? TEXT("白天") : TEXT("黄昏")) +
                                    (E.Id.EndsWith(TEXT("rattle"))
                                         ? TEXT("在北拱听到铁碰石的声音。")
                                         : TEXT("在北拱听到风掠过的声音，铁链没有敲响。")));
        }
        if (E.Kind == Ashen::EDayEventKind::Sfx && E.Id == TEXT("bell"))
        {
            BellAge = 0.;
            if (MorningBell) MorningBell->RingBell();
        }
        if (ReplyBell && E.Kind == Ashen::EDayEventKind::Quest && E.Id == TEXT("signal-ack"))
            ReplyBell->Acknowledge();
        if (E.Kind == Ashen::EDayEventKind::Phase && (E.Id == TEXT("dawn") || E.Id == TEXT("night")))
            Ember.Reset();
        if (E.Kind == Ashen::EDayEventKind::Phase && E.Id == TEXT("ended"))
        {
            Session->Complete();
        }
    }
    Day.PendingEvents.Reset();
    Day.DuskSnapshotPending = false;
    for (const auto &E : Ghosts.Events)
    {
        if (Director)
            Director->PlayGhostEvent(E);
        if (E.Kind == Ashen::EGhostEventKind::Subtitle)
            SetSubtitle(E.Text, true, E.X, E.Z);
        if (E.Kind == Ashen::EGhostEventKind::Hurt)
        {
            if (Director)
                Director->PlaySfx2D(TEXT("hurt"));
            if (auto *Cam = Characters->GetOverShoulderCamera(); Cam && bCameraShake)
                Cam->AddHitKick();
        }
        if (E.Kind == Ashen::EGhostEventKind::Toast || E.Kind == Ashen::EGhostEventKind::Hurt)
        {
            Toast = E.Text;
            ToastSeconds = 2.5;
        }
    }
    Ghosts.Events.Reset();
}
void AAshPlayPawn::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    auto *PC = Cast<APlayerController>(Controller);
    if (!PC || !PC->IsLocalController() || !Session)
        return;
#if PLATFORM_MAC
    UpdateFogBudget(*PC, DeltaSeconds);
#endif
    AshCourtyardReview::Tick(*this,*PC);
    SyncCursor();
    if (bAwaitAim)
    {
        PC->SetControlRotation(FRotator(FMath::RadiansToDegrees(Pitch), FMath::RadiansToDegrees(Yaw) - 90., 0));
        bAwaitAim = false;
    }
    if (!Day.IsUiPaused() && !Day.IsTerminal())
    {
        float DX = 0, DY = 0;
        // Raw polling must respect the controller's look lock (cutscenes and isolated input replays).
        if (!PC->IsLookInputIgnored()) PC->GetInputMouseDelta(DX, DY);
        auto Aim = PC->GetControlRotation();
        Yaw = FMath::UnwindRadians(FMath::DegreesToRadians(Aim.Yaw + 90.) + DX * .0023 * Sensitivity);
        Pitch = FMath::Clamp(FMath::DegreesToRadians(FRotator::NormalizeAxis(Aim.Pitch)) + DY * .0023 * Sensitivity, -UE_PI * 55. / 180.,
                             UE_PI * 55. / 180.);
        PC->SetControlRotation(FRotator(FMath::RadiansToDegrees(Pitch), FMath::RadiansToDegrees(Yaw) - 90., 0));
    }
    double Dt = FMath::Clamp(double(DeltaSeconds), 0., .2);
    ToastSeconds -= Dt;
    SubtitleTime -= Dt;
    BellAge += Dt;
    Ashen::FRunInput I;
    I.Yaw = Yaw;
    I.ExtraPlayerBoxes = AshCourtDressingPlayerBoxes(this);
    auto Down = [&](int Id) { return Binds.IsValidIndex(Id) && PC->IsInputKeyDown(Binds[Id]); };
    I.Forward = bMouseOnly && PC->IsInputKeyDown(EKeys::LeftMouseButton) ? 1 : int(Down(0)) - int(Down(1));
    I.Strafe = int(Down(3)) - int(Down(2));
    I.Sprint = Down(4) || (Binds[4] == EKeys::LeftShift && PC->IsInputKeyDown(EKeys::RightShift)) || bSprintLock;
    I.Raise = RightSince >= 0 && (!bMouseOnly || FPlatformTime::Seconds() - RightSince >= .25);
    I.UseHeld = Down(5);
    if (bMouseHoldingTask && RightSince>=0.)
    { I.UseHeld=true; I.Raise=false; }
    if (bIgnoreHeld)
    {
        if (I.Forward == 0 && I.Strafe == 0 && !I.Raise && !I.UseHeld)
            bIgnoreHeld = false;
        I.Forward = I.Strafe = 0;
        I.Raise = I.UseHeld = false;
    }
    auto *Director = UAshAtmosphereFunctionLibrary::GetAshAtmosphereDirector(this);
    if (Director && Director->GetAudioComponent())
    {
        Director->GetAudioComponent()->MasterVolume = Volume;
        Director->GetAudioComponent()->AmbienceVolume = Ambience;
        Director->GetAudioComponent()->SetPaused(Day.IsUiPaused() || Day.IsTerminal());
    }
    Accum += Dt;
    while (Accum >= Ashen::FixedDt)
    {
        Accum -= Ashen::FixedDt;
        Previous = Walker;
        I.Actions = MoveTemp(Queued);
        Queued.Reset();
        Ashen::FRunInput Driven = I;
        if (!Day.IsUiPaused() && !Day.IsTerminal())
            Steering.Step(Yaw,I.Forward,I.Strafe,I.Sprint,Ashen::FixedDt,Driven.Forward,Driven.Strafe);
        else { Steering.Speed=Steering.AngularSpeed=0.; Steering.PreviousHeading=Steering.Heading; }
        for(auto& Position:PreviousShadeLocations)Position.Reset();
        for(const auto& G:Ghosts.Ghosts) if(G.Mode!=Ashen::EGhostMode::Gone)
            PreviousShadeLocations[int(G.Kind==Ashen::EGhostKind::Wraith)]=FVector(G.X,G.Y,G.Z);
        Ashen::StepRun(Day, Walker, Ghosts, Driven);
        PresentEvents();
        const double D = FMath::Sqrt(FMath::Square(Walker.X - Previous.X) + FMath::Square(Walker.Z - Previous.Z));
        const double Stride = I.Sprint ? 1.25 : .8;
        const auto* Mesh = Characters->GetWatchmanMeshComponent();
        if ((Mesh && Mesh->GetSkeletalMeshAsset()) || Day.IsUiPaused() || Day.IsTerminal() || D > 1.2) StepDist = 0;
        else StepDist += D;
        if (StepDist >= Stride && D > 0)
        {
            StepDist = FMath::Fmod(StepDist, Stride);
            PresentFootstep(FVector(Walker.X - Previous.X, Previous.Z - Walker.Z, 0).GetSafeNormal(), I.Sprint);
        }
    }
    if (!MenuOpen() &&
        (Day.Phase == Ashen::EDayPhase::Failed || (Day.Phase == Ashen::EDayPhase::Ended && BellAge > 4.5)))
        ChangePage(Day.Rung ? TEXT("Ended") : TEXT("Failed"));
    float Grade[2]={};
    float Grey = 0, Wraith = 0;
    double Danger = 0;
    for (const auto &G : Ghosts.Ghosts)
    {
        if (G.Mode == Ashen::EGhostMode::Dissolve || G.Mode == Ashen::EGhostMode::Gone)
            continue;
        float Near =
            FMath::Max(0., 1. - FMath::Sqrt(FMath::Square(G.X - Walker.X) + FMath::Square(G.Z - Walker.Z)) / 16.);
        if (G.Kind == Ashen::EGhostKind::Grey)
            Grey = G.Floor == Walker.Floor ? Near : 0.f;
        else if (G.Mode != Ashen::EGhostMode::Windup && G.Mode != Ashen::EGhostMode::Alert)
            Wraith = G.Floor == Walker.Floor ? Near : 0.f;
        const float Envelope=G.Mode==Ashen::EGhostMode::Windup?FMath::SmoothStep(0.f,.45f,float(G.T)):
            G.Mode==Ashen::EGhostMode::Recover?1.f-FMath::SmoothStep(.05f,.55f,float(G.T)):
            G.Mode==Ashen::EGhostMode::Recoil?.62f:0.f;
        if(Envelope>0 && G.Floor==Walker.Floor && Quality>0){
            const FVector2D Offset(G.X-Walker.X,G.Z-Walker.Z);const float D=Offset.Size();
            const float Facing=FVector2D::DotProduct(Offset.GetSafeNormal(),FVector2D(FMath::Sin(Yaw),FMath::Cos(Yaw)));
            if(D<7 && Facing>.22f && Ashen::HasLineOfSight(Walker.X,Walker.Y+1.5,Walker.Z,G.X,G.Y+1.25,G.Z,Day.Doors))
                Grade[int(G.Kind==Ashen::EGhostKind::Wraith)]=Envelope*(1-FMath::SmoothStep(3.f,7.f,D))*FMath::SmoothStep(.22f,.84f,Facing);
        }
        if (Ashen::GhostThreatens(G))
            Danger = 1;
    }
    SpectralSilver=FMath::Lerp(SpectralSilver,Grade[0],1-FMath::Exp(-Dt*(Grade[0]>SpectralSilver?5.:3.)));
    SpectralSoot=FMath::Lerp(SpectralSoot,Grade[1],1-FMath::Exp(-Dt*(Grade[1]>SpectralSoot?7.:3.)));
    Threat = FMath::Lerp(Threat, Danger, FMath::Min(1., Dt * 3.));
    {
        // Smooth the sim's vitals for the lens: the strike snaps in, everything eases out.
        const float ColdT=FMath::SmoothStep(.55f,1.f,float(Day.Cold/Ashen::HearthColdThreshold));
        const float HurtT=FMath::Clamp(float(Day.HurtFlash/Ashen::GhostHitFlashSeconds),0.f,1.f);
        const float WeakT=1.f-FMath::SmoothStep(15.f,55.f,float(Day.Health));
        VitalsCold=FMath::Lerp(VitalsCold,ColdT,float(1-FMath::Exp(-Dt*1.2)));
        VitalsHurt=HurtT>VitalsHurt?HurtT:FMath::Lerp(VitalsHurt,HurtT,float(1-FMath::Exp(-Dt*6.)));
        VitalsWeak=FMath::Lerp(VitalsWeak,WeakT,float(1-FMath::Exp(-Dt*2.)));
    }
    if (Director)
        Director->SetDanger(Threat, Grey, Wraith);
    if (Day.WindChain.Active && !bSawChain && Walker.Floor == Ashen::EFloor::F1 &&
        FMath::Abs(Walker.Z - Ashen::WindSourceZ) < 2)
    {
        const auto Target = Ashen::PickDayTarget(Day, Walker.X, Walker.Y, Walker.Z, Walker.Floor, Yaw).Id;
        bSawChain = Target == Ashen::EInteractId::WindChainHook || Target == Ashen::EInteractId::WindChainPull;
    }
    if (Director)
    {
        // Unlike the Web fixed exposure, UE eye adaptation can lift moonlit stone back to daylight grey.
        Camera->PostProcessSettings.AutoExposureBias = Director->SceneExposureBias() + FMath::Log2(Brightness);
    }
    MoveForward = Day.IsUiPaused() || Day.IsTerminal() ? 0 : I.Forward;
    MoveSide = Day.IsUiPaused() || Day.IsTerminal() ? 0 : I.Strafe;
    bSprinting = I.Sprint;
    Present(Accum / Ashen::FixedDt, Dt);
}
void AAshPlayPawn::Present(double Alpha, double Dt)
{
    const FVector From(Previous.X, -Previous.Z, Previous.Y), To(Walker.X, -Walker.Z, Walker.Y);
    SetActorLocationAndRotation(FMath::Lerp(From, To, Alpha) * 100.,
                                FRotator(0, FMath::RadiansToDegrees(Yaw) - 90, 0), false);
    Camera->SetRelativeRotation(FRotator(FMath::RadiansToDegrees(Pitch), 0, 0));
    PresentReliefStation();
    // Camera and models follow interpolated display pose only; interaction yaw stays authoritative.
    const auto Interp = FMath::Lerp(From, To, Alpha);
    const Ashen::FWalker RenderPose{Interp.X, Interp.Z, -Interp.Y, Walker.Floor};
    TArray<FAshGhostObservation> Observations;
    for (const auto &G : Ghosts.Ghosts)
    {
        auto &O = Observations.Emplace_GetRef();
        O.Kind = G.Kind == Ashen::EGhostKind::Grey ? EAshGhostKind::Grey : EAshGhostKind::Wraith;
        static_assert(int(EAshGhostMode::Gone) == int(Ashen::EGhostMode::Gone) + 1);
        O.Mode = static_cast<EAshGhostMode>(int(G.Mode) + 1);
        O.LocationMeters = FVector(G.X, G.Y, G.Z);
        const auto& Prev=PreviousShadeLocations[int(G.Kind==Ashen::EGhostKind::Wraith)];
        if(Prev.IsSet() && FVector::DistSquared(Prev.GetValue(),O.LocationMeters)<1.)
            O.LocationMeters=FMath::Lerp(Prev.GetValue(),O.LocationMeters,Alpha);
        O.YawRadians = G.Yaw;
        O.ModeSeconds = G.T;
        const auto& Config=Ashen::GetGhostConfig();
        const auto& GhostRole=G.Kind==Ashen::EGhostKind::Grey?Config.Grey:Config.Wraith;
        O.RecoverySeconds=GhostRole.Recover;
        O.bWaitingForAttack=G.bWaiting;
        O.WarningSeconds=GhostRole.Windup*Ashen::WatchRules(Day.Difficulty).StrikeWarning;
        O.Opacity = Ashen::GhostDissolveAlpha(G);
        O.bVisible = O.Opacity > 0;
    }
    const int32 Left = Characters->GetFootPlantCount(EAshCharactersFoot::Left);
    const int32 Right = Characters->GetFootPlantCount(EAshCharactersFoot::Right);
    Characters->SetLocomotionHeading(Steering.Interpolated(Alpha));
    // Camera clearance must see the leaf transform that this very frame will render.
    for (FLeaf &Leaf : Leaves)
    {
        AActor *A = Leaf.Actor.Get();
        if (!A)
            continue;
        const bool Open = Leaf.Door == 0   ? Day.Doors.Gatehouse
                          : Leaf.Door == 1 ? Day.Doors.Gate
                                           : Day.Doors.ChapelFront;
        Leaf.Amount = FMath::Lerp(Leaf.Amount, double(Open), FMath::Clamp(Dt * 3.2, 0., 1.));
        FRotator Rot = Leaf.Closed;
        Rot.Yaw += Leaf.Amount * Leaf.OpenYaw;
        A->SetActorRotation(Rot);
    }
    Characters->TickPerformance(RenderPose, Day, Observations, Yaw, Pitch, MoveForward, MoveSide, bSprinting, Dt);
    if (!Day.IsUiPaused() && !Day.IsTerminal() && Characters->GetWatchmanMeshComponent() && Characters->GetWatchmanMeshComponent()->GetSkeletalMeshAsset())
    {
        FVector Travel(Walker.X - Previous.X, Previous.Z - Walker.Z, 0);
        if (!Travel.Normalize()) Travel = GetActorForwardVector();
        if (Characters->GetFootPlantCount(EAshCharactersFoot::Left) != Left) { bNextLeft = true; PresentFootstep(Travel, bSprinting); }
        if (Characters->GetFootPlantCount(EAshCharactersFoot::Right) != Right) { bNextLeft = false; PresentFootstep(Travel, bSprinting); }
    }
    if (auto *Cam = Characters->GetOverShoulderCamera())
    {
        Cam->PostProcessSettings.bOverride_AutoExposureBias = true;
        Cam->PostProcessSettings.AutoExposureBias = Camera->PostProcessSettings.AutoExposureBias;
    }
    if (Day.HasLantern && Characters->IsPresentationEnabled()) Lantern->SetWorldLocation(Characters->GetLanternEmitterWorld());
    Lantern->SetVisibility(Day.HasLantern && Day.LanternOn && Day.LanternOil > 0.);
    if (FuelBed)
    {
        const float Heat=!Day.Hearth.Lit ? 0.f : Day.Phase!=Ashen::EDayPhase::Night ? 1.f :
            (.45f + .55f * FMath::Clamp(float(Day.Hearth.Burn / (Ashen::HearthNightBurn*.5)),0.f,1.f)) * FMath::SmoothStep(0.f,6.f,float(Day.Hearth.Burn));
        if (!FMath::IsNearlyEqual(Heat,FuelHeat,.001f)) { FuelBed->SetScalarParameterValue(TEXT("Burn"),Heat); FuelHeat=Heat; }
    }
    const bool Lit[] = {Day.Hearth.Lit, Day.LampBurn > 0, Day.Braziers.Chapel > 0, Day.Braziers.Side > 0};
    for (int I = 0; I < FixedLights.Num(); ++I)
        FixedLights[I]->SetVisibility(Lit[I]);
    const auto Show = [this](FName Tag, bool Visible)
    {
        if (auto *P = Props.Find(Tag); P && P->IsValid())
            P->Get()->SetActorHiddenInGame(!Visible);
    };
    Show(TEXT("AW_Prop_pickLantern"), !Day.HasLantern);
    Show(TEXT("AW_Prop_shelfItems"), !Day.Taken.Shelf);
    Show(TEXT("AW_Prop_crateItems"), !Day.Taken.Crate);
    Show(TEXT("AW_Prop_flask"), !Day.Taken.Flask && Walker.Floor == Ashen::EFloor::B1);
    Show(TEXT("AW_Prop_food"), !Day.Taken.Food);
    Show(TEXT("AW_Prop_mealBowl"), Day.Inv.Meal > 0);
    Show(TEXT("AW_Prop_lampArm"), Day.Repairs.Lamp);
    Show(TEXT("AW_Prop_lampStub"), !Day.Repairs.Lamp);
    const bool Unlocked = Day.Phase == Ashen::EDayPhase::Night || Day.Phase == Ashen::EDayPhase::Dawn;
    Show(TEXT("AW_Prop_chestLock"), !Unlocked && !Day.ChestTaken);
    Show(TEXT("AW_Prop_chestClapper"), Unlocked && !Day.ChestTaken);
    if (MorningBell && MorningBell->IsClapperInstalled()!=Day.Installed) MorningBell->SetClapperInstalled(Day.Installed);

}

float AAshPlayPawn::GatehouseLeafAmount() const
{
    for (const FLeaf& Leaf : Leaves)
        if (Leaf.Door == 0 && Leaf.Actor.IsValid()) return static_cast<float>(Leaf.Amount);
    return 0.f;
}

FString AAshPlayPawn::Prompt() const
{
    if (Day.BoardOpen)
        return TEXT("任务板：白天备油、收集木铁并抢修；入夜去礼拜堂取钟舌。  [E] 收起");
    if (Day.OpenRepair != Ashen::ERepairId::None)
        return FString::Printf(TEXT("修复%s：%d 木、%d 铁    [E] 确认    [Q] 取消"),
                               *Ashen::RepairName(Day.OpenRepair), Ashen::RepairWoodCost(Day.OpenRepair),
                               Ashen::RepairIronCost(Day.OpenRepair));
    if (Page == TEXT("Title") && !StorageNote.IsEmpty())
        return StorageNote;
    if (ToastSeconds > 0 && !Toast.IsEmpty())
        return Toast;
    return Ashen::TargetPrompt(Day, Walker.X, Walker.Y, Walker.Z, Walker.Floor, Yaw);
}
FString AAshPlayPawn::StatusLine() const
{
    const TCHAR *Floor = Walker.Floor == Ashen::EFloor::B1   ? TEXT("B1")
                         : Walker.Floor == Ashen::EFloor::F2 ? TEXT("2F")
                                                             : TEXT("1F");
    return FString::Printf(TEXT("%s   ·   %s   |   木 %d   铁 %d   油 %d   热食 %d   |   提灯 %ds"), Floor,
                           *Ashen::DayObjective(Day), Day.Inv.Wood, Day.Inv.Iron, Day.Inv.Oil, Day.Inv.Meal,
                           FMath::CeilToInt(Ashen::WickSeconds(Day.LanternOil,Day.Difficulty,Day.LanternRaised)));
}

FString AAshPlayPawn::WindNote() const
{
    if (!Day.WindChain.Active)
        return {};
    auto Facts = WindFacts;
    if (Day.WindChain.Omen &&
        !Facts.ContainsByPredicate([](const FString &S) { return S.StartsWith(TEXT("白天")); }))
        Facts.Insert(TEXT("白天留意到了北拱的风链。"), 0);
    if (Day.WindChain.Night == Ashen::EWindResult::Rattled)
        Facts.Add(TEXT("夜里在北拱听到铁碰石的声音。"));
    if (Day.WindChain.Night == Ashen::EWindResult::Muffled)
        Facts.Add(TEXT("夜里在北拱听到风掠过的声音，铁链没有敲响。"));
    if (Day.WindChain.Hooked || bSawChain)
        Facts.Add(Day.WindChain.Hooked ? TEXT("晨曦时，北拱的风链挂在铁钩上。")
                                       : TEXT("晨曦时，北拱的风链垂着。"));
    return FString::Join(Facts, TEXT(""));
}
