#include "AshAtmosphereVfxComponent.h"
#include "AshGhost.h"
#include "AshSuspendedDust.h"
#include "AshTripoShade.h"
#include "Components/StaticMeshComponent.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace {
TAutoConsoleVariable<float> GreyDustScale(TEXT("ash.GreyDust.Scale"), 1.f,
    TEXT("Density of Grey's suspended ash only. Zero does not hide attack cues."));
}

void UAshAtmosphereVfxComponent::BuildGreyBodyAsh()
{
    if (GreyAshBody) return;
    UMaterialInstanceDynamic *Body = nullptr;
    GreyAshBody = AshSuspendedDust::Create(GetOwner(), TEXT("GreySuspendedAir"), Body);
    GreyBodyAir = Body;
    UE_LOG(LogTemp, Display, TEXT("ASH_GREY_DUST media=%d ambient_cards=0 lobes=2"), int32(Body != nullptr));
}

bool UAshAtmosphereVfxComponent::UpdateGreyBodyAsh(float Dt)
{
    using M = Ashen::EGhostMode;
    const auto &G = Ghosts[0];
    const auto Mode = static_cast<M>(G.Beat);
    const auto *Skin = LiveSkins[0].Get();
    const float Scale = FMath::Clamp(EffectIntensity * GreyDustScale.GetValueOnGameThread(), 0.f, 2.f);
    FAshGreyAshPose P;
    if (!GreyAshBody || !GreyBodyAir || !G.bValid || Mode == M::Gone ||
        (Mode == M::Dissolve && !bEnableGhostDissolve) || Scale <= .001f ||
        !Skin || !Skin->SampleGreyAshPose(P) || P.Presence <= .001f)
    {
        if (bGreyAshHadPose)
        {
            AshSuspendedDust::SetDensity(GreyAshBody, GreyBodyAir, 0.f);
            bGreyAshHadPose = false;
        }
        return false;
    }
    const FVector Body = FMath::Lerp(P.Pelvis, P.Chest, .52);
    const FVector Wake = FMath::Lerp(P.Feet, P.Pelvis, .70) - P.Forward * (30. * P.Scale);
    const bool Snap = !bGreyAshHadPose || GreyAshSource.Get() != Skin || GreyAshEpoch != P.Epoch ||
                      FVector::DistSquared(GreyAshBody->GetComponentLocation(), Body) > FMath::Square(200.);
    // A short, slower hem wake suggests drift. Never draw a trail across a teleport or a reset.
    GreyWakeCenter = Snap ? Wake : FMath::Lerp(GreyWakeCenter, Wake, 1. - FMath::Exp(-6. * Dt));
    // Two overlapping lobes, ONE compact voxelization draw. Keep the hem inside the
    // proxy; the wake never enlarges its bounds, even on a fast change of direction.
    const FVector Size = FVector(1.96, 1.96, 2.72) * P.Scale;
    const FTransform Proxy(FQuat::Identity, Body, Size);
    if (Snap || !GreyAshBody->GetComponentTransform().Equals(Proxy, .65f)) GreyAshBody->SetWorldTransform(Proxy);
    const FVector WakeLocal = ((GreyWakeCenter - Body) / Size / 50.).BoundToBox(FVector(-.62), FVector(.62));
    if (Snap || !LastWakeInVolume.Equals(WakeLocal, .025))
    {
        GreyBodyAir->SetVectorParameterValue(TEXT("HemOffset"), FLinearColor(WakeLocal.X, WakeLocal.Y, WakeLocal.Z));
        LastWakeInVolume = WakeLocal;
    }
    const float Strength = Scale * P.Presence * (1.f + (Mode == M::Windup ? .15f : .12f * G.Repel));
    AshSuspendedDust::SetDensity(GreyAshBody, GreyBodyAir, .24f * Strength);
    GreyAshSource = LiveSkins[0]; GreyAshEpoch = P.Epoch; bGreyAshHadPose = true;
    return true;
}
