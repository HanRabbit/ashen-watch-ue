#include "AshAtmosphereDirector.h"
#include "AshAshFall.h"
#include "AshCinematicLighting.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/LocalFogVolumeComponent.h"
#include "Engine/World.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "HAL/IConsoleManager.h"

namespace
{
// Feather each aperture across its actual wall plane, not the player's (unbounded) audio region.
float RoomWeight(const FVector& P, const FVector& Lo, const FVector& Hi, double Feather)
{
    const FVector D = (P - Lo).ComponentMin(Hi - P);
    return static_cast<float>(FMath::SmoothStep(-Feather, Feather, D.GetMin()));
}
// Fixed walkway air fields, ordered after the two existing arcade mouths.
// The gatehouse-to-court field uses the ordinary outward view; the west field
// sits at eye height above the -920/-1400 side walkway so its practical light
// reads as backlit suspended dust. None of these fields reaches an interior.
struct FGroundBank { FVector Center, Span; float Yaw, Extinction; };
const FGroundBank GroundBanks[] = {
    {{868,-1648,82}, {728,360,166}, 168.f, .315f},
    {{128,-2620,68}, {400,288,140}, 78.f, .226f},
    {{0,-760,140}, {720,1500,280}, 0.f, .18f},
    {{-920,-1400,550}, {560,1000,300}, 0.f, .24f}};
struct FVale { FVector Center; float Radius, Radial, Height, Offset; };
// From the rampart looking east: a hollow behind the first firs, the saddle BELOW the keep,
// and the far notch before the greywacke crest. All radii clear every walkable courtyard.
const FVale Vales[] = {
    {{6900, 3460, 60}, 2990, .038f, .092f, -.22f},
    {{11520, 7500, 1130}, 4520, .057f, .115f, -.15f},
    {{26300, 5900, 2340}, 6600, .075f, .14f, -.18f}};
}

float AshAtmosphere::ShelterMeterTarget(const FVector& EyeCm, const float Night)
{
    const float N = SmoothStep01(Night);
    const float Exterior = FMath::Lerp(.45f, .43f, N);
    const float Gate = RoomWeight(EyeCm, {-310, -37, -30}, {310, 820, 491}, 92.);
    const float Nave = RoomWeight(EyeCm, {1330,-2230,20}, {3090,-1070,1250}, 125.);
    const float Cellar = RoomWeight(EyeCm, {214,-1560,-340}, {1095,-609,-48}, 48.);
    const float Passage = RoomWeight(EyeCm, {1040,-1310,-340}, {1410,-895,-48}, 48.);
    const float Store = RoomWeight(EyeCm, {1295,-2190,-340}, {2400,-1140,-48}, 48.);
    // The high glazed nave has a daylight reference; adapting as far as the low, shuttered
    // gatehouse bleaches its limestone. At night do not meter its unlit aisles as if they were a sealed cellar.
    const float NaveFloor = FMath::Lerp(.143f, .130f, FMath::SmoothStep(.015f,.78f,Night));
    return Exterior - FMath::Max3(Gate*(Exterior-FMath::Lerp(.081f,.056f,N)), Nave*(Exterior-NaveFloor),
                                   FMath::Max3(Cellar,Passage,Store)*(Exterior-FMath::Lerp(.068f,.050f,N)));
}

// Approximate the part of the central field occupied by a gatehouse opening. Feather the
// visual angle so the iris can settle while panning across a narrow lancet or an opening leaf.
float AshAtmosphere::GatehouseExteriorView(const FVector& Eye, const FVector& Forward, const float OpenLeaf)
{
    const float Inside = RoomWeight(Eye, {-313,-33,-35}, {313,823,490}, 62.);
    if (Inside <= 0.f) return 0.f;
    auto Aperture = [&](const FVector& Center, double Radius, double OutwardY) -> float
    {
        const FVector To = Center - Eye;
        if (To.Y * OutwardY < 0.) return 0.f;
        const double Along = FVector::DotProduct(To, Forward);
        if (Along <= 0.) return 0.f;
        const double Miss = (To - Forward * Along).Length();
        // Extend the apparent disk by the softly weighted centre of the player's field of view.
        return 1.f - float(FMath::SmoothStep(Radius * .55 + Along * .10, Radius + Along * .50, Miss));
    };
    return Inside * FMath::Max3(Aperture({-200,0,209},55.,-1.), Aperture({60,799,213},58.,1.),
                                Aperture({0,-48,137},92.,-1.) * FMath::SmoothStep(.06f,.80f,OpenLeaf));
}

float AshAtmosphere::ApproachMeter(float Current, float Target, float Dt)
{
    Current = FMath::Max(Current,.001f); Target = FMath::Max(Target,.001f);
    const float Speed = Target > Current ? 2.55f : 1.40f; // iris closes faster than it opens
    return FMath::Exp2(FMath::Lerp(FMath::Log2(Current), FMath::Log2(Target),
                                   1.f - FMath::Exp(-Speed * FMath::Max(Dt,0.f))));
}

// Read the already adapted meter, not a binary "inside" flag on the walker. A camera
// crossing an open doorway should not instantly change the print curve or ignore calibration.
float AAshAtmosphereDirector::AdaptedShelter() const
{
    const float N=AshAtmosphere::SmoothStep01(CurrentSky.StarIntensity);
    const float Outside=FMath::Lerp(.45f,.43f,N), Inside=FMath::Lerp(.081f,.056f,N);
    return FMath::Clamp(FMath::Log2(Outside/FMath::Max(.001f,MeterFloor))/FMath::Log2(Outside/Inside),0.f,1.f);
}

float AAshAtmosphereDirector::SceneExposureBias() const
{
    const float N=AshAtmosphere::SmoothStep01(CurrentSky.StarIntensity);
    // The detailed look carries a stronger moon key; a fifth of a stop of that comes back
    // as exposure so the night reads as moonlight rather than underexposure.
    return CurrentSky.ExposureBias-(IsLensDetailed() ? 1.62f : 1.84f)*N + AdaptedShelter()*FMath::Lerp(.18f,.92f,N) - ExteriorViewWeight*FMath::Lerp(.75f,1.05f,N);
}

void AAshAtmosphereDirector::MountWeatherPassage()
{
    if (!GetWorld() || !GetWorld()->GetMapName().Contains(TEXT("ThreePlayable")) || IsRunningDedicatedServer()) return;
    for (const FVale& V : Vales)
    {
        auto* F = NewObject<ULocalFogVolumeComponent>(this);
        AddInstanceComponent(F);
        F->SetupAttachment(GetRootComponent());
        F->SetRelativeLocation(V.Center);
        F->SetRelativeScale3D(FVector(V.Radius / ULocalFogVolumeComponent::GetBaseVolumeSize()));
        F->SetRadialFogExtinction(V.Radial); F->SetHeightFogExtinction(V.Height);
        F->SetHeightFogFalloff(315.f); F->SetHeightFogOffset(V.Offset);
        F->SetFogAlbedo({.71f,.78f,.85f}); F->SetFogPhaseG(.30f);
        F->SetVisibility(false); F->RegisterComponent(); ValeMist.Add(F);
    }
    auto* Volume = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/ThreePlayable/Atmosphere/Materials/M_AW_ArcadeAir.M_AW_ArcadeAir"));
    auto* Cube = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* FallbackMesh = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    if (Volume && Cube)
    {
        for (const FGroundBank& B : GroundBanks)
        {
            auto* C = NewObject<UStaticMeshComponent>(this); AddInstanceComponent(C);
            C->SetMobility(EComponentMobility::Movable); C->SetupAttachment(GetRootComponent()); C->SetStaticMesh(Cube);
            C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetCanEverAffectNavigation(false);
            C->SetGenerateOverlapEvents(false); C->SetCastShadow(false); C->SetReceivesDecals(false);
            C->SetVisibleInRayTracing(false); C->bAffectDistanceFieldLighting=false; C->SetAffectDynamicIndirectLighting(false);
            C->SetWorldTransform(FTransform(FRotator(0,B.Yaw,0), B.Center, B.Span/100.));
            C->SetCullDistance(3900.f); C->SetVisibility(false);
            auto* M=UMaterialInstanceDynamic::Create(Volume,this); C->SetMaterial(0,M);
            C->RegisterComponent(); ArcadeVolumes.Add(C); ArcadeMedia.Add(M);
        }

        // At normal/Low quality volumetric fog is disabled by scalability. Keep
        // the same authored bounds and use one soft translucent sphere per bank
        // instead of spawning flakes. The fallback never ticks and its radial
        // material fade has no square/cube edge in frame.
        UMaterialInterface* Veil = AshFall ? AshFall->GetFallbackMaterial() : nullptr;
        if (!Veil)
            Veil = LoadObject<UMaterialInterface>(nullptr,
                TEXT("/Game/ThreePlayable/Atmosphere/Materials/M_AshAtmosphereSmoke.M_AshAtmosphereSmoke"));
        if (Veil)
        {
            for (const FGroundBank& B : GroundBanks)
            {
                auto* C = NewObject<UStaticMeshComponent>(this,
                    *FString::Printf(TEXT("ArcadeAirVeil_%d"), ArcadeVolumes.Num()));
                AddInstanceComponent(C);
                C->SetMobility(EComponentMobility::Movable); C->SetupAttachment(GetRootComponent());
                C->SetStaticMesh(FallbackMesh ? FallbackMesh : Cube);
                C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetCanEverAffectNavigation(false);
                C->SetGenerateOverlapEvents(false); C->SetCastShadow(false); C->SetReceivesDecals(false);
                C->SetVisibleInRayTracing(false); C->bAffectDistanceFieldLighting=false; C->SetAffectDynamicIndirectLighting(false);
                C->SetWorldTransform(FTransform(FRotator(0,B.Yaw,0), B.Center, B.Span/100.));
                C->SetCullDistance(3900.f); C->SetVisibility(false);
                auto* M=UMaterialInstanceDynamic::Create(Veil,C); C->SetMaterial(0,M);
                const bool bWestBank = B.Center.Z > 400.f;
                M->SetVectorParameterValue(TEXT("Tint"),
                    bWestBank ? FLinearColor(.44f,.35f,.28f) : FLinearColor(.30f,.31f,.33f));
                C->ComponentTags.Add(FName(TEXT("AirVeil")));
                C->RegisterComponent(); ArcadeVolumes.Add(C); ArcadeMedia.Add(M);
            }
        }
    }
    if (auto* Material = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/ThreePlayable/Atmosphere/Materials/M_AW_CloudPassage.M_AW_CloudPassage")))
        CloudPassage = UMaterialInstanceDynamic::Create(Material, this);
}

void AAshAtmosphereDirector::ReleaseCloudReceiver()
{
    if (auto* L = CloudReceiver.Get(); L && L->LightFunctionMaterial == CloudPassage)
    {
        L->SetLightFunctionMaterial(nullptr);
        L->SetLightFunctionFadeDistance(PreviousCloudFade);
        L->SetLightFunctionDisabledBrightness(PreviousDisabledBrightness);
    }
    CloudReceiver.Reset();
}

void AAshAtmosphereDirector::UpdateWeatherPassage()
{
    if (ValeMist.IsEmpty()) return;
    const bool Detailed = CinematicLightingRig && bEnableCinematicLightingRig &&
        CinematicLightingRig->GetEffectiveQuality() >= EAshCinematicLightingQuality::Medium;
    const bool Fog = Detailed && bEnableRuntimeFog;
    auto* Key = BoundSkyKeyLight.Get();
    if (!Key && bAllowOwnedLightingFallbacks) Key = OwnedSkyKeyLight;
    const float Strength = 1.f-FMath::SmoothStep(.12f,.70f,CurrentSky.StarIntensity);
    // These are the authored courtyard air fields, not a camera-facing dust
    // sprite. Keep fixed volume draws at night and at normal quality; only the
    // shared density changes. The normal-quality path is deliberately cheaper:
    // same bounds and material, lower density budget.
    const float Dust = FMath::Max(0.f, GetSuspendedDustStrength());
    const float Night = FMath::SmoothStep(.35f,.92f,CurrentSky.StarIntensity);
    const float Air = FMath::Lerp(1.f,.72f,Night);
    const float Quality = Detailed ? 1.f : .68f;
    const bool ShowArcade = bEnableRuntimeFog && Dust > .001f;
    // Retain sky variation without turning a fractional user scale into nearly full-strength fog.
    const float NormalizedSky = FMath::Clamp(CurrentSky.AshFall,.02f,1.25f);
    const float Arc = ShowArcade ? Air*Quality*FMath::Lerp(.78f,1.f,NormalizedSky)*(Dust/NormalizedSky) : 0.f;
    static const auto* VolumetricFog = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricFog"));
    const bool bVolumetric = !VolumetricFog || VolumetricFog->GetInt() != 0;
    const bool bUseVolumes = Detailed && bVolumetric;
    const bool bUseFallback = ShowArcade && !bUseVolumes;
    // Include the path selection in the cache key so toggling volumetric fog
    // swaps the fixed volume and the cheap veil even when density is unchanged.
    const float ArcState = Arc + (bUseVolumes ? 0.f : 4.f) + (bUseFallback ? 8.f : 0.f);
    if (!FMath::IsNearlyEqual(ArcState,LastArcadeStrength,.002f) || (ArcState==0.f && LastArcadeStrength!=0.f))
    {
        const int32 BankCount = UE_ARRAY_COUNT(GroundBanks);
        const int32 VolumeCount = FMath::Min(BankCount, ArcadeVolumes.Num());
        for (int32 I=0; I<ArcadeVolumes.Num(); ++I)
        {
            const bool bVolume = I < VolumeCount;
            if (bVolume)
            {
                const float Density=GroundBanks[I].Extinction*Arc;
                ArcadeMedia[I]->SetScalarParameterValue(TEXT("AirDensity"),Density);
                ArcadeVolumes[I]->SetVisibility(bUseVolumes && Density>.0005f);
            }
            else
            {
                const int32 Bank = I - BankCount;
                const bool bWestBank = GroundBanks[Bank].Center.Z > 400.f;
                const float Fallback = FMath::Clamp(Arc*(bWestBank ? 1.55f : 1.25f),0.f,1.f);
                const bool bAirVeil = ArcadeVolumes[I]->ComponentTags.Contains(FName(TEXT("AirVeil")));
                if (bAirVeil)
                {
                    ArcadeMedia[I]->SetScalarParameterValue(TEXT("AirDensity"),Fallback);
                }
                else
                {
                    ArcadeMedia[I]->SetScalarParameterValue(TEXT("Opacity"),Fallback*.075f);
                }
                ArcadeVolumes[I]->SetVisibility(bUseFallback);
            }
        }
        LastArcadeStrength=ArcState;
    }
    const bool Project = Detailed && Key && CloudPassage && Strength > .001f;
    if (CloudReceiver.IsValid() && (!Project || CloudReceiver.Get() != Key)) ReleaseCloudReceiver();
    if (Project && !CloudReceiver.IsValid() && !Key->LightFunctionMaterial)
    {
        PreviousCloudFade=Key->LightFunctionFadeDistance; PreviousDisabledBrightness=Key->DisabledBrightness;
        Key->SetLightFunctionFadeDistance(65000.f); Key->SetLightFunctionDisabledBrightness(1.f);
        Key->SetLightFunctionMaterial(CloudPassage); CloudReceiver=Key;
    }
    if (CloudReceiver.IsValid())
    {
        CloudPassage->SetVectorParameterValue(TEXT("KeyDir"),FLinearColor(CurrentSky.SunDirection));
        CloudPassage->SetScalarParameterValue(TEXT("Cover"),CurrentSky.CloudCover);
        CloudPassage->SetScalarParameterValue(TEXT("Strength"),Strength);
    }
    const int32 State = (Fog ? 1 : 0) | (CloudReceiver.IsValid() ? 2 : 0);
    if (State != LastWeatherState)
    {
        for (ULocalFogVolumeComponent* F : ValeMist) F->SetVisibility(Fog);
        UE_LOG(LogTemp,Display,TEXT("ASH_WEATHER_PASSAGE valleys=%d direct_cloud=%d meter=camera arcade_cells=%d"),
               Fog ? ValeMist.Num() : 0, CloudReceiver.IsValid() ? 1 : 0, ArcadeVolumes.Num());
        LastWeatherState=State;
    }
}
