#include "AshFieldMixReview.h"
#if !UE_BUILD_SHIPPING
#include "Audio.h"
#include "AudioDeviceManager.h"
#include "AudioMixerDevice.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

// Called only by the isolated packaged route. Record the actual main submix (never a
// microphone). Stop synchronously before the route requests process teardown.
void AshFieldMixReview::Tick(UWorld& World, const FString& Directory, bool bFinishing)
{
    static bool Recording = false, Done = false;
    static double Started = 0.;
    if (Done) return;
    auto* Mixer = FAudioDeviceManager::GetAudioMixerDeviceFromWorldContext(&World);
    if (!Mixer) return;
    if (!Recording)
    {
        Mixer->StartRecording(nullptr, 25.f);
        Recording = true;
        Started = FPlatformTime::Seconds();
    }
    if (!bFinishing && FPlatformTime::Seconds() - Started < 90.) return;
    float Channels = 0, Rate = 0;
    const auto& Samples = Mixer->StopRecording(nullptr, Channels, Rate);
    if (Samples.Num() && Channels >= 1 && Rate > 0)
    {
        TArray<int16> PCM;
        PCM.SetNumUninitialized(Samples.Num());
        for (int32 I = 0; I < PCM.Num(); ++I)
            PCM[I] = int16(FMath::RoundToInt(32767.f * FMath::Clamp(Samples[I], -1.f, 1.f)));
        TArray<uint8> Wave;
        SerializeWaveFile(Wave, reinterpret_cast<const uint8*>(PCM.GetData()), PCM.Num()*sizeof(int16), int32(Channels), int32(Rate));
        FFileHelper::SaveArrayToFile(Wave, *(Directory / TEXT("game-mix.wav")));
    }
    Done = true;
}
#endif
