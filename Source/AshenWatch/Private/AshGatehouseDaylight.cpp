#include "AshGatehouseDaylight.h"
#include "AshAtmosphereDirector.h"
#include "AshCinematicLighting.h"
#include "AshPlayPawn.h"
#include "Components/RectLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "HAL/IConsoleManager.h"
#include "RenderUtils.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
#if PLATFORM_MAC && RHI_RAYTRACING
// Diffuse transmission through the west glazing, measured separately from the tracked sun patch.
TAutoConsoleVariable<float> CVarWestSkyCd(TEXT("ash.Light.WestWindowSkyCd"), 18.f,
    TEXT("Daytime diffuse sky contribution (cd) at the nave west transom in the inline Lumen scene."));
bool UsingHardwareLumen()
{
    static const auto* Enabled = IConsoleManager::Get().FindTConsoleVariableDataInt(TEXT("r.Lumen.HardwareRayTracing"));
    return IsRayTracingEnabled(GMaxRHIShaderPlatform) && Enabled && Enabled->GetValueOnGameThread() != 0;
}
#endif
// World centimetres. Glazing seats, reveal widths and the door hinge come from
// SourceArt/three/architecture.glb and doors/gatehouse. Only the daylight that
// scatters THROUGH an opening is approximated. Directional sun/shadows stay real.
struct FPortal
{
    const TCHAR* Name;
    FVector Center;
    float Yaw, Width, Height, Radius, Cd;
    FLinearColor Tint;
};
const FPortal PortalKeys[] = {
    {TEXT("GateCourtyardQuarries"), {-197.8, -11, 202}, 90, 49, 85, 625, 4.3f, {1, .86f, .69f}},
    {TEXT("GateRearQuarries"), {58.4, 806, 207}, -90, 51, 91, 540, 4.2f, {.78f, .87f, 1}},
    {TEXT("GateOpenThreshold"), {0, -58, 142}, 90, 103, 158, 620, 12.f, {.91f, .95f, 1}},
    // Broad first-bounce receivers. No fog, glint or further GI from these cards.
    // Return light *from* the stonework and rear flags, never from the camera.
    {TEXT("CourtWindowStoneReturn"), {-287, 109, 125}, 0, 150, 144, 670, 1.9f, {.90f, .83f, .74f}},
    {TEXT("RearWindowFlagReturn"), {57, 660, 8}, -90, 165, 130, 610, 1.75f, {.83f, .88f, .94f}},
    // Visible fire and west transom provide direction; these broad, diffuse-only sources
    // approximate transport from the firebox mouth / sky through stone, not a room light.
    {TEXT("HearthMouthReturn"), {-211,440,63}, 0, 88, 62, 780, 10.f, {1,.54f,.27f}},
    {TEXT("NaveWestSkyReturn"), {1375,-1650,1060}, 0, 180, 240, 2240, 22.f, {.70f,.80f,1}},
    // Diffuse sky admitted at the low end of the open courtyard stair, not a B1 ambient fill.
    {TEXT("CellarStairSky"), {940,-1055,-98}, -119, 133, 66, 810, 2.8f, {.72f,.80f,.90f}}};

// Width and height are wall-plane dimensions, in cm. The two gate panes use
// their source GLB bounds and spring heights. The threshold follows the real leaf.
struct FAirPocket
{
    FVector Mouth, Aim;
    double Width, Height, Reach;
    float Extinction;
    FLinearColor Profile; // Arch spring, edge feather, downstream spread, depth decay.
};
constexpr float GateApertureFog[] = {.17f, .14f, .09f};
constexpr int32 NumGateApertures = UE_ARRAY_COUNT(GateApertureFog);
constexpr int32 WestAir = NumGateApertures, StairAir = WestAir + 1;
const FAirPocket Air[] = {
    {{-197.8, 0, 209.35}, {0, 1, -.14}, 65, 119.3, 245, .042f, {.24f, .44f, .18f, 1.6f}},
    {{58.4, 793, 216.4}, {0, -1, -.18}, 69, 131.2, 215, .032f, {.31f, .43f, .16f, 1.85f}},
    {{0, 4, 145}, {0, 1, -.12}, 103, 158, 240, .023f, {.48f, .34f, .13f, 2.1f}},
    // The directional key and masonry resolve the tracery; use the bounds of
    // the great west aperture as an envelope, including the upper arch.
    {{1338.54, -1650, 1088.9}, {.75, .35, -.5}, 373.2, 581.9, 1240, .047f, {.45f, .46f, .20f, 1.18f}},
    // Cropped to the deep end of S1, never a continuous fog blanket under the courtyard.
    {{810,-929,-78}, {.75,.35,-.5}, 354, 104, 218, .102f, {-1.f,.55f,1.f,0.f}},
};
static_assert(UE_ARRAY_COUNT(Air) == StairAir + 1);

FTransform AirPath(const FAirPocket& Pocket, const FVector& Ray, bool bWest, FLinearColor& Projection)
{
    const FVector WallNormal = bWest ? FVector::ForwardVector : FVector::RightVector;
    const FVector WallSide = bWest ? FVector::RightVector : FVector::ForwardVector;
    const FRotator Rotation = Ray.Rotation();
    const FVector Across = Rotation.RotateVector(FVector::RightVector);
    const FVector Up = Rotation.RotateVector(FVector::UpVector);
    const double ToWall = 1. / FVector::DotProduct(Ray, WallNormal);
    const FVector AcrossAtWall = Across - Ray * (FVector::DotProduct(Across, WallNormal) * ToWall);
    const FVector UpAtWall = Up - Ray * (FVector::DotProduct(Up, WallNormal) * ToWall);

    // Project a padded wall rectangle onto the beam cross-section. The float3
    // maps back into the original aperture, keeping its arch upright at oblique angles.
    constexpr double Rim = 1.16;
    const double Width = Rim * FMath::Abs(FVector::DotProduct(Across, WallSide)) * Pocket.Width;
    const double Height = Rim * (FMath::Abs(FVector::DotProduct(Up, WallSide)) * Pocket.Width + Up.Z * Pocket.Height);
    Projection = FLinearColor(
        float(FVector::DotProduct(AcrossAtWall, WallSide) * Width / Pocket.Width),
        float(AcrossAtWall.Z * Width / Pocket.Height), float(UpAtWall.Z * Height / Pocket.Height), 0.f);

    // At the west reveal, let the near end overlap the inner face so the angled
    // path starts inside the opening. The existing masonry shadows clip the light.
    const double Start = bWest ? (1356. - Pocket.Mouth.X) * ToWall - 60. : 0.;
    const FVector Entrance = Pocket.Mouth + Ray * Start;
    double Depth = Pocket.Reach;
    if (bWest)
    {
        // Clip the center path to the nave's flagstones and side walls.
        Depth = FMath::Min(Depth, (65. - Entrance.Z) / Ray.Z);
        if (Ray.Y > .01) Depth = FMath::Min(Depth, (-1138. - Entrance.Y) / Ray.Y);
        if (Ray.Y < -.01) Depth = FMath::Min(Depth, (-2165. - Entrance.Y) / Ray.Y);
    }
    return FTransform(Rotation, Entrance + Ray * (Depth * .5), FVector(Depth, Width, Height) / 100.);
}

// The stair opens horizontally, unlike the window reveals. Sweep a soft horizontal slit
// from the measured clear edge of S1 along the current key, cropping to the B1 east wall.
// Projection carries its shear; profile.zw undoes that crop in the material's coordinates.
FTransform StairPath(const FVector& Ray,FLinearColor& Projection,FLinearColor& Profile)
{
    const auto& P=Air[StairAir];
    const FVector Shift=Ray*(P.Reach/FMath::Max(.25,-Ray.Z));
    const FVector FullSize(P.Width+FMath::Abs(Shift.X),P.Height+FMath::Abs(Shift.Y),P.Reach);
    const FVector FullMid=P.Mouth+FVector(.5*Shift.X,.5*Shift.Y,-.5*P.Reach);
    FVector Size=FullSize, Mid=FullMid;
    const double Trim=FMath::Clamp(FullMid.X+.5*Size.X-1060.,0.,.72*Size.X);
    Size.X-=Trim; Mid.X-=.5*Trim;
    Projection=FLinearColor(Shift.X/FullSize.X,Shift.Y/FullSize.Y,0,0);
    Profile=P.Profile; Profile.B=Size.X/FullSize.X; Profile.A=-Trim/FullSize.X;
    return FTransform(FRotator::ZeroRotator,Mid,Size/100.);
}

// Large castle-wide sections give the software Lumen scene little useful interior
// thickness. Register room-scale solids for *indirect* rays only. No visible art,
// direct shadows, collision, nav, or virtual shadow map geometry is replaced.
int32 AddOccluders(AActor* Owner)
{
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Stone = LoadObject<UMaterialInterface>(
        nullptr,
        TEXT("/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Arch07_RoughStone.MI_AW_Scene_Arch07_RoughStone"));
    if (!Cube || !Stone)
        return 0;
    int32 Count = 0;
    auto Solid = [&](FVector Center, FVector Size, FRotator Rot = FRotator::ZeroRotator) {
        auto* C = NewObject<UStaticMeshComponent>(Owner);
        Owner->AddInstanceComponent(C);
        C->SetMobility(EComponentMobility::Static);
        C->SetStaticMesh(Cube);
        C->SetMaterial(0, Stone);
        C->SetWorldTransform(FTransform(Rot, Center, Size / 100.));
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetGenerateOverlapEvents(false);
        C->SetCanEverAffectNavigation(false);
        C->SetReceivesDecals(false);
        C->SetCastShadow(true);
        C->SetCastHiddenShadow(false);
        C->bAffectDistanceFieldLighting = true;
        C->SetAffectDynamicIndirectLighting(true);
        C->SetAffectIndirectLightingWhileHidden(true);
        // The coarse software-GI solid is not the visible receiver for a direct shadow ray.
        C->SetVisibleInRayTracing(false);
        C->SetHiddenInGame(true);
        C->RegisterComponent();
        ++Count;
    };
    auto Wall = [&](float L, float R, float Y, float B, float T) {
        Solid({(L + R) * .5, Y, (B + T) * .5}, {R - L, 44, T - B});
    };
    for (float X : {-325.f, 325.f})
        Solid({X, 398, 180}, {46, 884, 360});
    Solid({0, 400, -17}, {677, 861, 32});
    // Preserve the full reveal, including both deep window heads and the gate leaf.
    Wall(-348, -244, -25, 0, 420);
    Wall(-156, -81, -25, 0, 420);
    Wall(81, 348, -25, 0, 420);
    Wall(-244, -156, -25, 0, 142);
    Wall(-244, -156, -25, 284, 420);
    Wall(-81, 81, -25, 262, 420);
    Wall(-348, 16, 824, 0, 360);
    Wall(104, 348, 824, 0, 360);
    Wall(16, 104, 824, 0, 145);
    Wall(16, 104, 824, 297, 360);
    // Two continuous pitched planes inside the depth of the slate/oak roof.
    for (float Sign : {-1.f, 1.f})
        Solid({Sign * 185, 400, 468}, {419, 900, 18}, FRotator(-Sign * 27.f, 0, 0));
    // Gables step IN under the slopes; no cap below the beams/above the windows.
    for (float Y : {-24.f, 824.f})
        for (int I = 0; I < 4; ++I)
        {
            float Bottom = (Y < 0 ? 420 : 360) + 36 * I;
            if (Bottom >= 550)
                break;
            float Half = FMath::Max(18.f, (560 - Bottom - 26) * 1.85f);
            Wall(-Half, Half, Y, Bottom, Bottom + 36);
        }
    return Count;
}
} // namespace

UAshGatehouseDaylight::UAshGatehouseDaylight()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
    PrimaryComponentTick.TickInterval = .08f;
}
void UAshGatehouseDaylight::BeginPlay()
{
    Super::BeginPlay();
    Director = Cast<AAshAtmosphereDirector>(GetOwner());
    if (!Director.IsValid() || !GetWorld()->GetMapName().Contains(TEXT("ThreePlayable")))
    {
        SetComponentTickEnabled(false);
        return;
    }
    // The rectangular wall cut otherwise shows two pinpricks of open sky BESIDE
    // the pointed crown when viewed obliquely. This 14 mm mortar backing follows
    // the actual two glass contours inside their rebates, never across a quarry.
    if (auto* Seal = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/ThreePlayable/Gatehouse/SM_GateWindowShoulders.SM_GateWindowShoulders")))
    {
        auto* C = NewObject<UStaticMeshComponent>(GetOwner(), TEXT("GateWindowMasonrySeats"));
        GetOwner()->AddInstanceComponent(C);
        C->SetMobility(EComponentMobility::Static);
        C->SetStaticMesh(Seal);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetCanEverAffectNavigation(false);
        C->SetGenerateOverlapEvents(false);
        C->RegisterComponent();
    }
    const int32 Count = AddOccluders(GetOwner());
#if !UE_BUILD_SHIPPING
    if (FParse::Param(FCommandLine::Get(), TEXT("AshIsolatedTest")) &&
        FParse::Param(FCommandLine::Get(), TEXT("AshReviewShellOnly")))
    {
        SetComponentTickEnabled(false);
        return;
    }
#endif
    for (int32 I = 0; I < UE_ARRAY_COUNT(PortalKeys); ++I)
    {
        const auto& K = PortalKeys[I];
        auto* L = NewObject<URectLightComponent>(GetOwner(), FName(K.Name));
        GetOwner()->AddInstanceComponent(L);
        L->SetMobility(EComponentMobility::Movable);
        L->SetWorldLocationAndRotation(K.Center, FRotator(I == 4 ? 62.f : I == 5 ? 12.f : I == 6 ? -38.f : I == 7 ? -22.f : 0.f, K.Yaw, 0));
        L->SetIntensityUnits(ELightUnits::Candelas);
        L->SetIntensity(0);
        L->SetVisibility(false);
        L->SetSourceWidth(K.Width);
        L->SetSourceHeight(K.Height);
        L->SetAttenuationRadius(K.Radius);
        L->SetBarnDoorLength(24);
        L->SetBarnDoorAngle(52);
        L->SetLightColor(K.Tint);
        L->SetCastShadows(true);
        // The courtyard-facing quarry is a real 49 x 85 cm emitter. Resolve its
        // penumbra on the stones/trestles with inline shadow rays on the cooked
        // Metal cinematic path; the opposite window, bounce cards and sun stay VSM.
#if PLATFORM_MAC && RHI_RAYTRACING
        if (I == 0 && !GIsEditor)
            L->SetCastRaytracedShadows(ECastRayTracedShadow::Enabled);
#endif
        L->SetCastVolumetricShadow(I < NumGateApertures || I == 7);
        L->SetVolumetricScatteringIntensity(I == 7 ? .70f : 0.f);
        L->SetIndirectLightingIntensity(I < 3 ? .85f : 0.f);
        // The open doorway term in the web scene integrates diffuse aperture
        // transport. This UE rect represents that transport, not a visible panel.
        const bool bDoorwayFill = I == 2;
        L->SetSpecularScale(I < 2 ? .32f : 0.f);
        if (bDoorwayFill || I>=5) L->SetAffectReflection(false);
        if (I>=5) L->SetAffectGlobalIllumination(false);
        L->MaxDrawDistance = I==6 ? 3200 : 2100;
        L->MaxDistanceFadeRange = 400;
        L->RegisterComponent();
        Portals.Add(L);
    }
    // A broad diffuse return from the masonry actually struck by west-window light.
    // It cannot create a glint, new shaft, reflection, or second light bounce.
    NaveStoneReturn = NewObject<URectLightComponent>(GetOwner(), TEXT("NaveStoneReturn"));
    GetOwner()->AddInstanceComponent(NaveStoneReturn);
    auto* R = NaveStoneReturn.Get();
    R->SetMobility(EComponentMobility::Movable); R->SetIntensityUnits(ELightUnits::Candelas);
    R->SetSourceWidth(245); R->SetSourceHeight(158); R->SetAttenuationRadius(785);
    R->SetWorldRotation(FRotator(-9,-90,0)); R->SetLightColor({.90f,.84f,.73f});
    R->SetSpecularScale(0); R->SetVolumetricScatteringIntensity(0); R->SetIndirectLightingIntensity(0);
    R->SetAffectReflection(false); R->SetAffectGlobalIllumination(false); R->SetCastShadows(true);
    R->MaxDrawDistance=2050; R->MaxDistanceFadeRange=390; R->SetIntensity(0); R->SetVisibility(false);
    R->RegisterComponent();
    bool bMakeAir = true;
#if !UE_BUILD_SHIPPING
    bMakeAir = !(FParse::Param(FCommandLine::Get(), TEXT("AshIsolatedTest")) &&
                 FParse::Param(FCommandLine::Get(), TEXT("AshReviewNoWindowAir")));
#endif
    auto* Volume = LoadObject<UMaterialInterface>(
        nullptr, TEXT("/Game/ThreePlayable/Atmosphere/Materials/M_AW_ApertureAir.M_AW_ApertureAir"));
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (bMakeAir && Volume && Cube)
        for (int32 I = 0; I < UE_ARRAY_COUNT(Air); ++I)
        {
            const FAirPocket& Pocket = Air[I];
            const bool bWest = I == WestAir;
            auto* C = NewObject<UStaticMeshComponent>(GetOwner());
            GetOwner()->AddInstanceComponent(C);
            C->SetMobility(EComponentMobility::Movable);
            C->SetStaticMesh(Cube);
            C->SetCullDistance(bWest ? 4200.f : I == StairAir ? 1220.f : 2200.f);
            C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            C->SetCanEverAffectNavigation(false);
            C->SetGenerateOverlapEvents(false);
            C->SetCastShadow(false);
            C->SetReceivesDecals(false);
            C->SetVisibleInRayTracing(false);
            C->bAffectDistanceFieldLighting = false;
            C->SetAffectDynamicIndirectLighting(false);
            auto* M = UMaterialInstanceDynamic::Create(Volume, C);
            C->SetMaterial(0, M);
            C->SetVisibility(false);
            FLinearColor Projection, Profile=Pocket.Profile;
            C->SetWorldTransform(I==StairAir ? StairPath(Pocket.Aim.GetSafeNormal(),Projection,Profile)
                : AirPath(Pocket,Pocket.Aim.GetSafeNormal(),bWest,Projection));
            M->SetVectorParameterValue(TEXT("AirProjection"),Projection);
            M->SetVectorParameterValue(TEXT("AirProfile"),Profile);
            C->RegisterComponent();
            AirMaterials.Add(M);
            AirBounds.Add(C);
        }
    UE_LOG(LogTemp, Display,
           TEXT("ASH_GATE_DAYLIGHT indirect_solids=%d window_rects=2 threshold_rect=1 air_pockets=%d"), Count,
           AirBounds.Num());
}
void UAshGatehouseDaylight::TickComponent(float Dt, ELevelTick Tick, FActorComponentTickFunction* Fn)
{
    Super::TickComponent(Dt, Tick, Fn);
    if (!Director.IsValid() || Portals.Num() != UE_ARRAY_COUNT(PortalKeys))
        return;
    if (!Pawn.IsValid())
        Pawn = Cast<AAshPlayPawn>(UGameplayStatics::GetPlayerPawn(this, 0));
    const auto Sky = Director->GetCurrentSkyKey();
    // Dusk window light follows the authored daylight sky, NOT the moon key's intensity.
    const float Day = (1.f - FMath::SmoothStep(.005f, .17f, Sky.StarIntensity)) *
                      FMath::Clamp(Sky.SkyLightIntensity / 1.65f, 0.f, 1.22f);
    if (auto* R = NaveStoneReturn.Get())
    {
        // Measured aperture and inner face of the side wall (window-rays audit).
        // Reject grazing rays and intersections outside that wall instead of pinning a fake pool to its edge.
        const FVector Incoming = -Sky.SunDirection.GetSafeNormal();
        const FVector Opening(1338.54,-1650.,1088.90);
        const double T = Incoming.Y > .12 ? (-1124.-Opening.Y)/Incoming.Y : -1.;
        const FVector Hit = Opening+Incoming*T;
        const auto* Rig = Director->GetCinematicLightingRig();
        const float Footprint = FMath::SmoothStep(1450.,1770.,Hit.X)*(1.-FMath::SmoothStep(2850.,3040.,Hit.X))*
            FMath::SmoothStep(80.,230.,Hit.Z)*(1.-FMath::SmoothStep(920.,1190.,Hit.Z));
        const float Cd = (Rig && Rig->GetEffectiveQuality() >= EAshCinematicLightingQuality::Medium && T>0.) ?
            13.5f * Day * Footprint * FMath::SmoothStep(.20,.75,Incoming.X)*Sky.KeyPresence : 0.f;
        if (Cd>.015f && !R->GetComponentLocation().Equals(Hit,2.)) R->SetWorldLocation(Hit);
        if (!FMath::IsNearlyEqual(R->Intensity,Cd,.008f)) R->SetIntensity(Cd);
        if (R->IsVisible() != (Cd>.015f)) R->SetVisibility(Cd>.015f);
    }
    const float Dust = FMath::Clamp(Director->GetSuspendedDustStrength(), 0.f, 1.f);
    const float FogDay = 1.f - FMath::SmoothStep(.025f, .15f, Sky.StarIntensity);
    const float AirDay = Day * FogDay;
    const float Threshold = Pawn.IsValid() ? Pawn->GatehouseLeafAmount() : 0.f;
    if (AirBounds.IsValidIndex(WestAir))
    {
        const FAirPocket& Pocket = Air[WestAir];
        const FVector Ray = -Sky.SunDirection.GetSafeNormal();
        const float IntoRoom = FMath::SmoothStep(.24f, .53f, float(Ray.X));
        const float Downward = FMath::SmoothStep(.10f, .33f, float(-Ray.Z));
        const float Density = Pocket.Extinction * AirDay * IntoRoom * Downward * Sky.KeyPresence * (1.f + .85f * Dust);
        auto* Bounds = AirBounds[WestAir].Get();
        auto* Material = AirMaterials[WestAir].Get();
        const bool bVisible = Density > .001f;
        if (bVisible)
        {
            FLinearColor Projection;
            const FTransform Path = AirPath(Pocket, Ray, true, Projection);
            const FTransform& Prev = Bounds->GetComponentTransform();
            if (!Prev.GetLocation().Equals(Path.GetLocation(), 1.0) || !Prev.GetScale3D().Equals(Path.GetScale3D(), .015) ||
                !Prev.GetRotation().Equals(Path.GetRotation(), .001))
            {
                Bounds->SetWorldTransform(Path);
                Material->SetVectorParameterValue(TEXT("AirProjection"), Projection);
            }
        }
        const float AppliedDensity = bVisible ? Density : 0.f;
        if (!FMath::IsNearlyEqual(LastWestDensity, AppliedDensity, .001f) || Bounds->IsVisible() != bVisible)
        {
            Material->SetScalarParameterValue(TEXT("AirDensity"), AppliedDensity);
            LastWestDensity = AppliedDensity;
        }
        if (Bounds->IsVisible() != bVisible) Bounds->SetVisibility(bVisible);
    }
    if (AirBounds.IsValidIndex(StairAir) && AirDay>.001f)
    {
        const FVector Ray=-Sky.SunDirection.GetSafeNormal();
        if (Ray.Z<-.25)
        {
            FLinearColor Projection,Profile;
            const FTransform Path=StairPath(Ray,Projection,Profile);
            auto* C=AirBounds[StairAir].Get();
            if(!C->GetComponentLocation().Equals(Path.GetLocation(),.45) ||
               !C->GetComponentScale().Equals(Path.GetScale3D(),.008))
            {
                C->SetWorldTransform(Path);
                AirMaterials[StairAir]->SetVectorParameterValue(TEXT("AirProjection"),Projection);
                AirMaterials[StairAir]->SetVectorParameterValue(TEXT("AirProfile"),Profile);
            }
        }
    }
    if (!FMath::IsNearlyEqual(LastDust, Dust, .003f) || !FMath::IsNearlyEqual(LastDay, AirDay, .003f) ||
        !FMath::IsNearlyEqual(LastThreshold, Threshold, .003f) ||
        (AirDay == 0 && LastDay != 0) || (Threshold == 0 && LastThreshold != 0))
    {
        for (int32 I = 0; I < FMath::Min(NumGateApertures, AirBounds.Num()); ++I)
        {
            const float Strength = AirDay * (I == 2 ? Threshold : 1.f);
            const float Density = Air[I].Extinction * Strength * (1.f + .65f * Dust);
            const bool bVisible = Density > .0005f;
            AirMaterials[I]->SetScalarParameterValue(TEXT("AirDensity"), bVisible ? Density : 0.f);
            if (AirBounds[I]->IsVisible() != bVisible) AirBounds[I]->SetVisibility(bVisible);
        }
        if (AirBounds.IsValidIndex(StairAir))
        {
            const float Density=Air[StairAir].Extinction*AirDay*(.90f+.30f*Dust);
            const bool Show=Density>.0005f;
            AirMaterials[StairAir]->SetScalarParameterValue(TEXT("AirDensity"),Show ? Density : 0.f);
            AirBounds[StairAir]->SetVisibility(Show);
        }
        LastDay = AirDay;
        LastThreshold = Threshold;
        LastDust = Dust;
    }
    // These rects also light the base fog beyond the aperture media. Fade that
    // contribution independently of the rects' diffuse lighting after sunset.
    for (int32 I = 0; I < Portals.Num(); ++I)
    {
        const float Open = I == 2 ? Threshold : 1.f;
        const float Night=FMath::SmoothStep(.14f,.94f,Sky.StarIntensity);
        float Level=(Day+Night*(I<2 ? .23f : I==2 ? .11f : .13f))*Open;
        if(I==7) Level=AirDay; // no artificial skylight at night
        else if(I==5) {
            const auto* D=Pawn.IsValid() ? &Pawn->DayState() : nullptr;
            const float Fuel=(!D||!D->Hearth.Lit) ? 0.f : D->Phase==Ashen::EDayPhase::Night ?
                FMath::SmoothStep(0.f,6.f,float(D->Hearth.Burn))*(.45f+.55f*FMath::Clamp(float(D->Hearth.Burn/120.),0.f,1.f)) : 1.f;
            Level=Fuel*FMath::Lerp(.47f,1.f,Night);
        } else if (I == 6) {
            // Sunlit glass already models a daylight path. Reserve the wide blue return
            // for moonlight rather than lighting every pew from a second daytime sky.
            Level = FMath::Lerp(.10f, 1.f, Night);
#if PLATFORM_MAC && RHI_RAYTRACING
            if (UsingHardwareLumen())
            {
                // A DF shell bleeds some sky into the room; a triangle wall does not. Admit
                // the missing diffuse sky only through this measured opening, with its own
                // soft shadows. No EV, specular, fog, night or sun-patch boost.
                const float SkyCd = FMath::Clamp(CVarWestSkyCd.GetValueOnGameThread(), 0.f, 300.f);
                Level = FMath::Lerp(Day * SkyCd / PortalKeys[I].Cd, 1.f, Night);
            }
#endif
        }
        const float Cd = PortalKeys[I].Cd * Level;
        auto* L = Portals[I].Get();
        if (I < NumGateApertures)
        {
            const float Fog = GateApertureFog[I] * FogDay;
            if (!FMath::IsNearlyEqual(L->VolumetricScatteringIntensity, Fog, .001f) ||
                (Fog == 0.f && L->VolumetricScatteringIntensity != 0.f))
                L->SetVolumetricScatteringIntensity(Fog);
        }
        if (!FMath::IsNearlyEqual(L->Intensity, Cd, .002f))
            L->SetIntensity(Cd);
        if (L->IsVisible() != (Cd > .005f))
            L->SetVisibility(Cd > .005f);
    }
}
