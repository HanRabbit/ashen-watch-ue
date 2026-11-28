#include "AshAtmosphereDirector.h"
#include "AshCinematicLighting.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/LocalFogVolumeComponent.h"
#include "Engine/World.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
// Feather each aperture across its actual wall plane, not the player's (unbounded) audio region.
float RoomWeight(const FVector& P, const FVector& Lo, const FVector& Hi, double Feather)
{
    const FVector D = (P - Lo).ComponentMin(Hi - P);
    return static_cast<float>(FMath::SmoothStep(-Feather, Feather, D.GetMin()));
}
// Mouths of the east ground-floor arcade and the north arch; each bank is
// below waist height over most of its length. Neither reaches into an interior.
struct FGroundBank { FVector Center, Span; float Yaw, Extinction; };
const FGroundBank GroundBanks[] = {
    {{868,-1648,71}, {728,360,144}, 168.f, .245f},
    {{128,-2620,60}, {400,288,124}, 78.f, .18f}};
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
    // gatehouse bleaches its limestone. Fade back to the existing night floor as stars emerge.
    const float NaveFloor = FMath::Lerp(.143f, .064f, FMath::SmoothStep(.015f,.78f,Night));
    return Exterior - FMath::Max3(Gate*(Exterior-FMath::Lerp(.081f,.056f,N)), Nave*(Exterior-NaveFloor),
                                   FMath::Max3(Cellar,Passage,Store)*(Exterior-FMath::Lerp(.068f,.050f,N)));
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
    return CurrentSky.ExposureBias-1.84f*N + AdaptedShelter()*FMath::Lerp(.18f,.92f,N);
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
    if (Volume && Cube)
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
    // Vanishes as the evening key gives way to fire and moon. On Low there is
    // no draw; animation is in the volume material, not per-frame component motion.
    const float Arc = Fog ? 1.f-FMath::SmoothStep(.015f,.17f,CurrentSky.StarIntensity) : 0.f;
    if (!FMath::IsNearlyEqual(Arc,LastArcadeStrength,.002f) || (Arc==0.f && LastArcadeStrength!=0.f))
    {
        for (int32 I=0; I<ArcadeVolumes.Num(); ++I)
        {
            ArcadeMedia[I]->SetScalarParameterValue(TEXT("AirDensity"),GroundBanks[I].Extinction*Arc);
            ArcadeVolumes[I]->SetVisibility(Arc>.001f);
        }
        LastArcadeStrength=Arc;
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
