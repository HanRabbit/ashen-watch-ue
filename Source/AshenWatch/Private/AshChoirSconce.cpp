#include "AshChoirSconce.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

static void SeatVotive(UWorld &W, bool bCrypt) {
  // A visible, small non-interactive votive. It is not a quest brazier or a
  // gameplay safe zone.
  auto *Mesh = LoadObject<UStaticMesh>(
      nullptr, TEXT("/Game/ThreePlayable/CinematicDressing/"
                    "SM_ChoirSconce.SM_ChoirSconce"));
  auto *Flame = LoadObject<UMaterialInterface>(
      nullptr, TEXT("/Game/ThreePlayable/Atmosphere/Materials/"
                    "M_AshAtmosphereFlame.M_AshAtmosphereFlame"));
  auto *Plane =
      LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
  if (!Mesh || !Mesh->GetMaterial(0) || !Flame || !Plane) {
    UE_LOG(LogTemp, Warning,
           TEXT("AshChoirSconce: missing art; local light not spawned"));
    return;
  }
  const auto B = Mesh->GetBoundingBox();
  if (!B.IsValid || B.GetSize().Z < 1.)
    return;
  // GLB X/Y/Z (Y up) is imported as UE X/Z/Y. Source faces +Y; align to the
  // inside east wall facing west.
  const double Height = bCrypt ? 44. : 55., InnerWallX = bCrypt ? 2400. : 3050.,
               MiddleY = bCrypt ? -1858. : -1452., BottomZ = bCrypt ? -162. : 181.;
  const double K = Height / B.GetSize().Z;
  const FTransform Xf(FRotator(0, 90, 0),
                      FVector(InnerWallX - .1 + B.Min.Y * K,
                              MiddleY - B.GetCenter().X * K,
                              BottomZ - B.Min.Z * K),
                      FVector(K));
  FActorSpawnParameters Sp;
  Sp.ObjectFlags |= RF_Transient;
  Sp.bDeferConstruction = true;
  Sp.SpawnCollisionHandlingOverride =
      ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
  auto *A =
      W.SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Xf, Sp);
  if (!A)
    return;
  auto *Root = A->GetStaticMeshComponent();
  if (!Root->SetStaticMesh(Mesh)) {
    A->Destroy();
    return;
  }
  Root->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  Root->SetGenerateOverlapEvents(false);
  Root->SetReceivesDecals(false); // mineral deposits and soot belong to the masonry behind the bracket
  Root->SetCanEverAffectNavigation(false);
  A->Tags.Add(bCrypt ? TEXT("AshCryptVotive") : TEXT("AshChoirVotive"));
  A->FinishSpawning(Xf);
  // Tip positions read from the three candle crowns on the authored model
  // (local UE centimetres).
  const FVector Tips[] = {
      {-40.1, 6.5, 35.75}, {.64, 13.36, 58.96}, {35.72, 12.05, 36.84}};
  const FVector WickMean =
      (Xf.TransformPosition(Tips[0]) + Xf.TransformPosition(Tips[1]) +
       Xf.TransformPosition(Tips[2])) /
      3.;
  auto *Fire = UMaterialInstanceDynamic::Create(Flame, A);
  Fire->SetScalarParameterValue(TEXT("Intensity"), 2.25f);
  Fire->SetScalarParameterValue(TEXT("Opacity"), .9f);
  // Shared existing fire texture; tiny crossed cards sit on real measured wicks
  // rather than a floating glow. The ironwork, wax, drip pan and plate are the
  // 155k-triangle Rodin mesh, not procedural geometry.
  for (int32 I = 0; I < 3; ++I)
    for (int32 Axis = 0; Axis < 2; ++Axis) {
      const double H = I == 1 ? 3.8 : 3.1;
      auto *C = NewObject<UStaticMeshComponent>(A);
      A->AddInstanceComponent(C);
      C->SetupAttachment(Root);
      C->SetStaticMesh(Plane);
      C->SetMaterial(0, Fire);
      C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
      C->SetCanEverAffectNavigation(false);
      C->SetGenerateOverlapEvents(false);
      C->SetCastShadow(false);
      C->bAffectDistanceFieldLighting = false;
      C->bVisibleInRayTracing = false;
      C->SetWorldTransform(
          FTransform(FRotationMatrix::MakeFromXY(Axis ? FVector::ForwardVector
                                                      : FVector::RightVector,
                                                 -FVector::UpVector)
                         .Rotator(),
                     Xf.TransformPosition(Tips[I]) + FVector(0, 0, H * .5 - .2),
                     FVector(.021, H / 100., 1)));
      C->RegisterComponent();
    }
  // One bounded inverse-square source for three adjacent candles. Retain
  // occlusion on the adjacent wall and book.
  auto *L = NewObject<UPointLightComponent>(A, TEXT("ChoirVotiveLocal"));
  A->AddInstanceComponent(L);
  L->SetupAttachment(Root);
  L->SetMobility(EComponentMobility::Movable);
  // Place the shared photometric origin above the tallest wick, not inside the taller wax pillar.
  L->SetWorldLocation(FVector(WickMean.X - 12.0, WickMean.Y, Xf.TransformPosition(Tips[1]).Z + 5.5));
  L->SetIntensityUnits(ELightUnits::Candelas);
  L->SetIntensity(bCrypt ? .31f : .69f); // retain wax relief under the more sensitive indoor exposure
  L->SetUseTemperature(true);
  L->SetTemperature(2330.f);
  // Three wicks span the wall laterally. Extend along that row, not into the stone.
  L->SetWorldRotation(FRotationMatrix::MakeFromZ(FVector::RightVector).Rotator());
  L->SetSourceLength(18.f);
  L->SetSourceRadius(bCrypt ? 12.f : 9.f);
  L->SetSoftSourceRadius(14.f);
  L->SetSpecularScale(.34f);
  L->SetAttenuationRadius(bCrypt ? 285.f : 245.f);
  L->SetCastShadows(true);
#if PLATFORM_MAC && RHI_RAYTRACING
  // Per-light opt-in, not r.RayTracing.Shadows=1. Unsupported/low tiers
  // fall back to ordinary dynamic shadows. The rest of the map stays on VSM.
  if (!GIsEditor && !bCrypt)
    L->SetCastRaytracedShadows(ECastRayTracedShadow::Enabled);
#endif
  L->SetVolumetricScatteringIntensity(.12f);
  L->MaxDrawDistance = 1350.f;
  L->MaxDistanceFadeRange = 210.f;
  L->RegisterComponent();
  UE_LOG(LogTemp, Display,
         TEXT("%s tris=%d wicks=3 height_cm=%.1f "
              "world_light=%s intensity_cd=%.1f radius_cm=%.1f"),
         bCrypt ? TEXT("ASH_CRYPT_VOTIVE_MOUNTED") : TEXT("ASH_CHOIR_VOTIVE_MOUNTED"), Mesh->GetNumTriangles(0), Height,
         *L->GetComponentLocation().ToCompactString(), L->Intensity,
         L->AttenuationRadius);
}

void AshMountChoirSconce(UWorld &W)
{
  SeatVotive(W,false);
  SeatVotive(W,true);
}
