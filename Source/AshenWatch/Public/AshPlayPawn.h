#pragma once
#include "GameFramework/Pawn.h"
#include "AshRun.h"
#include "AshCheckpoint.h"
#include "AshWardenSteering.h"
#include "InputCoreTypes.h"
#include "AshPlayPawn.generated.h"
class UCameraComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UAshFilmComponent;
class UAshCharactersPresentationComponent;
class AAshAtmosphereDirector;
class AAshMorningBell;
class AAshReplyBell;
UCLASS()
class ASHENWATCH_API AAshPlayPawn : public APawn
{
    GENERATED_BODY()
  public:
    AAshPlayPawn();
    virtual void CalcCamera(float Dt, FMinimalViewInfo &Out) override;
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;
    virtual void SetupPlayerInputComponent(UInputComponent *Input) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    const Ashen::FWalker &Pose() const { return Walker; }
    const Ashen::FDayState &DayState() const { return Day; }
    const Ashen::FGhostWorld &GhostState() const { return Ghosts; }
    float GatehouseLeafAmount() const;
    FString Prompt() const;
    FString StatusLine() const;
    bool MenuOpen() const { return !Page.IsEmpty(); }
    FString MenuPage() const { return Page; }
    int32 MenuIndex() const { return Selection; }
    int32 MenuItemCount() const;
    static const TCHAR* DifficultyName(Ashen::EWatchDifficulty Value);
    Ashen::EWatchDifficulty GetPendingDifficulty() const { return PendingDifficulty; }
    FString MenuItem(int32 I) const;
    int32 RetryCount() const { return Session ? Session->GetRetries() : 0; }
    bool HasCheckpoint() const { return Session && Session->HasSnapshot(); }
    FString StorageMessage() const { return StorageNote; }
    FString SubtitleText() const { return SubtitleTime > 0 ? Subtitle : FString(); }
    double ThreatAmount() const { return Threat; }
    FString BindingName(int32 I) const;
    float GetBrightnessSetting() const { return Brightness; }
    bool MouseOnly() const { return bMouseOnly; }
    FString WindNote() const;
    double ViewYaw() const { return Yaw; }
    float GetUiScaleSetting() const { return UiScale; }
    bool ShowsThreatCues() const { return bThreatCues; }
    /** Sprinting at night: the footfalls carry (sim noise radius 9 m). */
    bool IsMakingNoise() const;
    /** A night ember (in-memory mid-night checkpoint) exists for this watch. */
    bool HasEmber() const { return Ember.IsValid(); }
    double EmberAge() const;

  private:
#if !UE_BUILD_SHIPPING
    friend struct FAshShadeReview;
#endif
    float SpectralSilver=0.f,SpectralSoot=0.f;
    float VitalsCold=0.f,VitalsHurt=0.f,VitalsWeak=0.f;
    UPROPERTY() TObjectPtr<UAshCharactersPresentationComponent> Characters;
    UPROPERTY() TObjectPtr<UCameraComponent> Camera;
    UPROPERTY() TObjectPtr<UAshFilmComponent> Film;
    UPROPERTY() TObjectPtr<UPointLightComponent> Lantern;
    UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> FixedLights;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> FuelBed;
    float FuelHeat = -1.f;
    struct FLeaf
    {
        TWeakObjectPtr<AActor> Actor;
        FRotator Closed;
        double OpenYaw;
        double Amount;
        int Door;
    };
    TArray<FLeaf> Leaves;
    TMap<FName, TWeakObjectPtr<AActor>> Props;
    Ashen::FWalker Walker, Previous;
    TOptional<FVector> PreviousShadeLocations[2];
    FAshWardenSteering Steering;
    Ashen::FDayState Day;
    Ashen::EWatchDifficulty PendingDifficulty=Ashen::EWatchDifficulty::Watchman;
    Ashen::FGhostWorld Ghosts;
    TUniquePtr<AshCheckpoint::FSession> Session;
    TArray<Ashen::ERunAction> Queued;
    TArray<FKey> Binds;
    FString Page, SettingsPath, Toast, Subtitle, StorageNote;
    TArray<FString> Parents, WindFacts;
    int32 Selection = 0, Rebind = INDEX_NONE, Quality = 2, SceneSampling = 0;
    bool bMouseOnly = false, bMouseHoldingTask = false, bSprintLock = false, bSawChain = false, bAwaitAim = true, bIgnoreHeld = false,
         bWatchStarted = false;
    double Yaw = 0, Pitch = -.12, Accum = 0, RightSince = -1, ToastSeconds = 0, SubtitleTime = 0, Threat = 0,
           StepDist = 0, BellAge = 100;
    float MoveForward = 0, MoveSide = 0;
    bool bSprinting = false, bNextLeft = true;
    int32 AppliedCursorMode = -1;
    bool bBrightnessDrag = false;
    TOptional<FVector2D> LastMenuPointer;
    void SyncCursor();
    bool IsTitleScene() const;
    void PresentFootstep(const FVector& TravelDir, bool bSprint);
    float Sensitivity = 1.f, Brightness = 1.f, Volume = .7f, Ambience = 1.f, UiScale = 1.f;
    bool bCameraShake = true, bThreatCues = true;
    /** Mid-night checkpoint taken when the warden tends the gatehouse hearth. Session only. */
    struct FEmber
    {
        Ashen::FDayState Day;
        Ashen::FWalker Walker;
        Ashen::FGhostWorld Ghosts;
        double Yaw = 0, Pitch = 0;
    };
    TUniquePtr<FEmber> Ember;
    double EmberStamp = 0;
    void CaptureEmber();
    void RestoreEmber();
    void ResetPresentation();
    UPROPERTY(Transient) TObjectPtr<AAshMorningBell> MorningBell;
    UPROPERTY(Transient) TObjectPtr<AAshReplyBell> ReplyBell;
    void LocateSceneParts();
    void Present(double Alpha, double Dt);
    void PresentEvents();
    // Lazily assembled in second watch only; both pieces have absolute world transforms.
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ReliefCage;
    UPROPERTY(Transient) TObjectPtr<UPointLightComponent> ReliefGlow;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> ReliefWicks;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ReliefGrille;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ReliefLetter;
    UPROPERTY(Transient) TObjectPtr<UPointLightComponent> ReliefHatchGlow;
    int32 ReliefDisplay = -1;
    void PresentReliefStation();
    void KeyDown(FKey K);
    void KeyUp(FKey K);
    void FocusLost();
    void ChangePage(FString NewPage);
    void PushPage(const FString &NewPage);
    void Back();
    void Select(int Direction = 0);
    void ResetSession(bool bRestore, bool bRetry = false);
    void SaveDusk(const Ashen::FDayState &Snapshot);
    void LoadPreferences();
    void WritePreferences();
    void ApplyPreferences(bool bQualityChanged = false);
#if PLATFORM_MAC
    float FogBudgetCheckSeconds = 0.f;
    void UpdateFogBudget(APlayerController& Controller, float DeltaSeconds);
#endif
    void SetSubtitle(const FString &Text, bool Located = false, double X = 0, double Z = 0);
};
