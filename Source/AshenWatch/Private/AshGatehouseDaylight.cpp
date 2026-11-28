#include "AshGatehouseDaylight.h"
#include "AshAtmosphereDirector.h"
#include "AshCinematicLighting.h"
#include "AshPlayPawn.h"
#include "Components/RectLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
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
const FPortal Keys[] = {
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
    {TEXT("NaveWestSkyReturn"), {1375,-1650,1060}, 0, 180, 240, 2240, 22.f, {.70f,.80f,1}}};

// Small non-emissive participating media. Local X points into the room. The
// bounds are only a voxelization container; they have no surface in the framebuffer.
struct FAirPocket
{
    FVector Mouth, End;
    float Width, Height, Extinction;
};
const FAirPocket Air[] = {{{-197, 2, 210}, {-125, 327, 112}, 155, 157, .032f},
                          {{58, 791, 210}, {52, 541, 121}, 143, 151, .022f},
                          {{0, 2, 154}, {66, 355, 77}, 210, 185, .035f},
                          // West window: a broad reservoir of dusty air. The existing, shadowed sun
                          // through the lead and mullions (not a new chapel light) picks out the rays.
                          {{1360, -1650, 1088.9}, {2210, -1280, 544}, 412, 470, .080f}};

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
    for (int32 I = 0; I < UE_ARRAY_COUNT(Keys); ++I)
    {
        const auto& K = Keys[I];
        auto* L = NewObject<URectLightComponent>(GetOwner(), FName(K.Name));
        GetOwner()->AddInstanceComponent(L);
        L->SetMobility(EComponentMobility::Movable);
        L->SetWorldLocationAndRotation(K.Center, FRotator(I == 4 ? 62.f : I == 5 ? 12.f : I == 6 ? -38.f : 0.f, K.Yaw, 0));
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
        L->SetCastVolumetricShadow(I < 3);
        L->SetVolumetricScatteringIntensity(I < 3 ? .32f : 0.f);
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
        for (const FAirPocket& A : Air)
        {
            auto* C = NewObject<UStaticMeshComponent>(GetOwner());
            GetOwner()->AddInstanceComponent(C);
            C->SetMobility(EComponentMobility::Movable);
            C->SetStaticMesh(Cube);
            C->SetCullDistance(AirBounds.Num() == 3 ? 4200.f : 2200.f);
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
            const FVector D = A.End - A.Mouth;
            C->SetWorldTransform(
                FTransform(D.Rotation(), (A.End + A.Mouth) * .5, FVector(D.Size(), A.Width, A.Height) / 100.));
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
    if (!Director.IsValid() || Portals.Num() != UE_ARRAY_COUNT(Keys))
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
    // The volume is a reservoir of scattering dust, not an emissive cone. Track the
    // actual west-window light path (and stop at the north wall or flags). At dusk the
    // key swings behind this wall: remove the pocket rather than lighting empty air.
    if (AirBounds.IsValidIndex(3))
    {
        constexpr int32 West = 3;
        const FVector Ray = -Sky.SunDirection.GetSafeNormal();
        const FAirPocket& Pocket = Air[West];
        const FVector Mouth = Pocket.Mouth;
        const float IntoRoom = FMath::SmoothStep(.12f, .48f, float(Ray.X));
        const float BelowHead = FMath::SmoothStep(.04f, .32f, float(-Ray.Z));
        const float Density = Pocket.Extinction * Day * IntoRoom * BelowHead * Sky.KeyPresence;
        auto* Bounds = AirBounds[West].Get();
        if (Density > .001f)
        {
            double Length = FMath::Min(1470., (65.-Mouth.Z) / Ray.Z);
            if (Ray.Y > .01) Length = FMath::Min(Length, (-1138.-Mouth.Y) / Ray.Y);
            if (Ray.Y < -.01) Length = FMath::Min(Length, (-2165.-Mouth.Y) / Ray.Y);
            const FTransform Path(Ray.Rotation(), Mouth + Ray * (.5 * Length), FVector(Length, Pocket.Width, Pocket.Height) / 100.);
            if (!Bounds->GetComponentTransform().Equals(Path, .01)) Bounds->SetWorldTransform(Path);
            AirMaterials[West]->SetScalarParameterValue(TEXT("AirDensity"), Density);
        }
        if (Bounds->IsVisible() != (Density > .001f)) Bounds->SetVisibility(Density > .001f);
    }
    const float Threshold = Pawn.IsValid() ? Pawn->GatehouseLeafAmount() : 0.f;
    if (!FMath::IsNearlyEqual(LastDay, Day, .003f) || !FMath::IsNearlyEqual(LastThreshold, Threshold, .003f) ||
        (Day == 0 && LastDay != 0) || (Threshold == 0 && LastThreshold != 0))
    {
        for (int32 I = 0; I < FMath::Min(3, AirBounds.Num()); ++I)
        {
            const float Strength = Day * (I == 2 ? Threshold : 1.f);
            AirMaterials[I]->SetScalarParameterValue(TEXT("AirDensity"), Air[I].Extinction * Strength);
            AirBounds[I]->SetVisibility(Strength > .003f);
        }
        LastDay = Day;
        LastThreshold = Threshold;
    }
    for (int32 I = 0; I < Portals.Num(); ++I)
    {
        const float Open = I == 2 ? Threshold : 1.f;
        const float Night=FMath::SmoothStep(.14f,.94f,Sky.StarIntensity);
        float Level=(Day+Night*(I<2 ? .23f : I==2 ? .11f : .13f))*Open;
        if(I==5) {
            const auto* D=Pawn.IsValid() ? &Pawn->DayState() : nullptr;
            const float Fuel=(!D||!D->Hearth.Lit) ? 0.f : D->Phase==Ashen::EDayPhase::Night ?
                FMath::SmoothStep(0.f,6.f,float(D->Hearth.Burn))*(.45f+.55f*FMath::Clamp(float(D->Hearth.Burn/120.),0.f,1.f)) : 1.f;
            Level=Fuel*FMath::Lerp(.47f,1.f,Night);
        } else if (I == 6) {
            // Sunlit glass already models a daylight path. Reserve the wide blue return
            // for moonlight rather than lighting every pew from a second daytime sky.
            Level = FMath::Lerp(.10f, 1.f, Night);
        }
        const float Cd = Keys[I].Cd * Level;
        auto* L = Portals[I].Get();
        if (!FMath::IsNearlyEqual(L->Intensity, Cd, .002f))
            L->SetIntensity(Cd);
        if (L->IsVisible() != (Cd > .005f))
            L->SetVisibility(Cd > .005f);
    }
}
