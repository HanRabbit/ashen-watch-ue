#include "AshLanternBoot.h"
#include "SLanternBoot.h"
#include "Containers/Ticker.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "PreLoadScreenBase.h"
#include "PreLoadScreenManager.h"
#include "RHI.h"
#include "UObject/UObjectGlobals.h"

namespace
{
class FLanternScreen final : public FPreLoadScreenBase
{
  public:
    explicit FLanternScreen(TSharedRef<FAshBootProgress> State) : Card(SNew(SLanternBoot, State, false))
    {
    }
    virtual TSharedPtr<SWidget> GetWidget() override
    {
        return Card;
    }
    virtual const TSharedPtr<const SWidget> GetWidget() const override
    {
        return Card;
    }

  private:
    TSharedPtr<SLanternBoot> Card;
};

bool IsPlayableMap(const FString& Name)
{
    return FPackageName::GetShortName(Name) == TEXT("ThreePlayable");
}

class FAshLanternBootModule final : public IModuleInterface
{
  public:
    virtual void StartupModule() override
    {
        if (GIsEditor || !FApp::CanEverRender() || GUsingNullRHI || IsRunningCommandlet() ||
            IsRunningDedicatedServer() || FParse::Param(FCommandLine::Get(), TEXT("NoLoadingScreen")))
            return;
        if (auto* Mgr = FPreLoadScreenManager::Get(); Mgr && FPreLoadScreenManager::ArePreLoadScreensEnabled())
        {
            bEnabled = true;
            Screen = MakeShared<FLanternScreen>(Progress);
            Mgr->RegisterPreLoadScreen(Screen);
            FCoreDelegates::GetOnPostEngineInit().AddRaw(this, &FAshLanternBootModule::EngineReady);
            FCoreUObjectDelegates::PreLoadMap.AddRaw(this, &FAshLanternBootModule::LoadingMap);
            FWorldDelegates::OnWorldInitializedActors.AddRaw(this, &FAshLanternBootModule::ActorsReady);
        }
    }
    virtual void ShutdownModule() override
    {
        FCoreDelegates::GetOnPostEngineInit().RemoveAll(this);
        FCoreUObjectDelegates::PreLoadMap.RemoveAll(this);
        FWorldDelegates::OnWorldInitializedActors.RemoveAll(this);
        FTSTicker::GetCoreTicker().RemoveTicker(FadeHandle);
        RemoveCard();
        if (Screen)
        {
            if (auto* Mgr = FPreLoadScreenManager::Get())
                Mgr->UnRegisterPreLoadScreen(Screen);
            Screen.Reset();
        }
    }
    void Reveal(UGameViewportClient* View)
    {
        if (!bEnabled || !IsValid(View) || !View->GetGameViewportWidget().IsValid() ||
            !FSlateApplication::IsInitialized() || bRevealed)
            return;
        bRevealed = true;
        ActiveViewport = View;
        Progress->Reach(4);
        Card = SNew(SLanternBoot, Progress, true);
        View->AddViewportWidgetContent(Card.ToSharedRef(), 10000);
        const double SafetyDeadline = FPlatformTime::Seconds() + 12.;
        FadeHandle =
            FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this, SafetyDeadline](float) {
                if (!ActiveViewport.IsValid() || !Card || Card->RevealFinished() ||
                    FPlatformTime::Seconds() > SafetyDeadline)
                {
                    RemoveCard();
                    UE_LOG(LogTemp, Display, TEXT("ASH_LANTERN_BOOT released"));
                    return false;
                }
                return true;
            }));
        UE_LOG(LogTemp, Display, TEXT("ASH_LANTERN_BOOT title-ready=100"));
    }

  private:
    void EngineReady()
    {
        Progress->Reach(1);
    }
    void LoadingMap(const FString& Name)
    {
        if (IsPlayableMap(Name))
            Progress->Reach(2);
    }
    void ActorsReady(const FActorsInitializedParams& P)
    {
        if (P.World && P.World->IsGameWorld() && IsPlayableMap(P.World->GetMapName()))
            Progress->Reach(3);
    }
    void RemoveCard()
    {
        if (Card && ActiveViewport.IsValid())
            ActiveViewport->RemoveViewportWidgetContent(Card.ToSharedRef());
        Card.Reset();
        ActiveViewport.Reset();
    }
    TSharedRef<FAshBootProgress> Progress = MakeShared<FAshBootProgress>();
    TSharedPtr<FLanternScreen> Screen;
    TSharedPtr<SLanternBoot> Card;
    TWeakObjectPtr<UGameViewportClient> ActiveViewport;
    FTSTicker::FDelegateHandle FadeHandle;
    bool bEnabled = false;
    bool bRevealed = false;
};
} // namespace
IMPLEMENT_MODULE(FAshLanternBootModule, AshLanternBoot)

void AshLanternBoot::RevealTitle(UGameViewportClient* Viewport)
{
    if (auto* Mod = FModuleManager::GetModulePtr<FAshLanternBootModule>(TEXT("AshLanternBoot")))
        Mod->Reveal(Viewport);
}
