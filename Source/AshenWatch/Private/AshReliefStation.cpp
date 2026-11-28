#include "AshPlayPawn.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

void AAshPlayPawn::PresentReliefStation()
{
    const int32 Stage = Day.Relief.Chapter == Ashen::EReliefChapter::Relief ? Day.Relief.Signal : -1;
    const int32 Knock = Day.Relief.Ledger == 1 ? FMath::Clamp(int32(Day.Relief.Listen / 1.5),0,3) : 0;
    const int32 Appearance = Stage < 0 ? -1 : (Stage*16 + Day.Relief.Ledger*4 + Knock);
    if (Appearance == ReliefDisplay) return;
    ReliefDisplay = Appearance;
    if (Stage < 0)
    {
        if (ReliefCage) ReliefCage->SetVisibility(false);
        if (ReliefGrille) ReliefGrille->SetVisibility(false);
        if (ReliefLetter) ReliefLetter->SetVisibility(false);
        if (ReliefHatchGlow) ReliefHatchGlow->SetVisibility(false);
        if (ReliefGlow) ReliefGlow->SetVisibility(false);
        for (UStaticMeshComponent* Wick : ReliefWicks) Wick->SetVisibility(false);
        return;
    }
    if (!ReliefCage && GetWorld()->GetMapName().EndsWith(TEXT("ThreePlayable")))
    {
        auto* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/ThreePlayable/CinematicDressing/SM_WatchLantern.SM_WatchLantern"));
        if (!Mesh) return;
        const auto Piece = [&](UStaticMesh* Shape) {
            auto* C = NewObject<UStaticMeshComponent>(this);
            C->SetAbsolute(true,true,true); C->SetupAttachment(GetRootComponent());
            C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetCanEverAffectNavigation(false);
            C->SetGenerateOverlapEvents(false); C->SetCastShadow(false); C->SetStaticMesh(Shape);
            C->RegisterComponent(); return C;
        };
        const FVector Foot(100.*Ashen::SignalX,-100.*(Ashen::SignalZ+.53),400.);
        const auto Box = Mesh->GetBoundingBox();
        const double K = 58. / FMath::Max(1., Box.GetSize().Z);
        ReliefCage = Piece(Mesh); ReliefCage->SetWorldScale3D(FVector(K));
        ReliefCage->SetWorldLocation(Foot - K*FVector(Box.GetCenter().X,Box.GetCenter().Y,Box.Min.Z));
        ReliefGlow = NewObject<UPointLightComponent>(this);
        ReliefGlow->SetupAttachment(GetRootComponent()); ReliefGlow->SetAbsolute(true,true,true);
        ReliefGlow->SetCastShadows(false); ReliefGlow->SetSourceRadius(11.f); ReliefGlow->SetSpecularScale(.19f);
        ReliefGlow->SetAttenuationRadius(270.f); ReliefGlow->SetLightColor(FLinearColor(1.f,.56f,.23f));
        ReliefGlow->RegisterComponent(); ReliefGlow->SetWorldLocation(Foot+FVector(0,0,23));
        auto* Plane=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane.Plane"));
        auto* Flame=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/ThreePlayable/Atmosphere/Materials/M_AshAtmosphereFlame.M_AshAtmosphereFlame"));
        // Place the transfer slot on the player-facing side of the old sealed stone arch (z=6.55m).
        // Source day props have world-baked vertices; recenter the bounds before placing the grille.
        if (auto* Grate = LoadObject<UStaticMesh>(nullptr,TEXT("/Game/ThreePlayable/DayProps/StaticMeshes/SM_AW_Prop_blockedSouthGrille.SM_AW_Prop_blockedSouthGrille")))
        {
            const auto B=Grate->GetBoundingBox(); const double Scale=64./FMath::Max(1.,B.GetSize().Z);
            ReliefGrille=Piece(Grate); ReliefGrille->SetWorldScale3D(FVector(Scale));
            ReliefGrille->SetWorldLocation(FVector(590,-662,-173)-Scale*B.GetCenter());
        }
        ReliefHatchGlow=NewObject<UPointLightComponent>(this);
        ReliefHatchGlow->SetupAttachment(GetRootComponent()); ReliefHatchGlow->SetAbsolute(true,true,true);
        ReliefHatchGlow->SetCastShadows(false); ReliefHatchGlow->SetSourceRadius(5.f); ReliefHatchGlow->SetSpecularScale(.12f);
        ReliefHatchGlow->SetAttenuationRadius(83.f); ReliefHatchGlow->SetLightColor(FLinearColor(1.f,.52f,.26f));
        ReliefHatchGlow->RegisterComponent(); ReliefHatchGlow->SetWorldLocation(FVector(595,-684,-174));
        if (Plane) if (auto* Paper=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/ThreePlayable/DutyNotice/M_DutyNotice.M_DutyNotice")))
        {
            ReliefLetter=Piece(Plane); ReliefLetter->SetMaterial(0,Paper);
            const auto Facing=FRotationMatrix::MakeFromXZ(FVector(1,.03,-.08),FVector(0,-1,.24)).Rotator();
            ReliefLetter->SetWorldTransform(FTransform(Facing,FVector(591,-669,-183),FVector(.16,.22,1.)));
        }
        if (Plane && Flame) for (int32 Axis=0; Axis<2; ++Axis)
        {
            auto* C=Piece(Plane); C->SetMaterial(0,Flame); C->bVisibleInRayTracing=false;
            C->SetWorldTransform(FTransform(FRotator(90.f,90.f*Axis,0),Foot+FVector(0,0,23),FVector(.08,.05,1)));
            ReliefWicks.Add(C);
        }
    }
    if (!ReliefCage) return;
    if (ReliefGrille) ReliefGrille->SetVisibility(true);
    if (ReliefLetter) ReliefLetter->SetVisibility(Knock==3);
    if (ReliefHatchGlow)
    {
        ReliefHatchGlow->SetVisibility(Day.Relief.Ledger < 2);
        ReliefHatchGlow->SetIntensity(Day.Relief.Ledger == 1 ? 9.f+3.f*Knock : 3.f);
    }
    ReliefCage->SetVisibility(true);
    // A low pilot reveals the post. Two successive acknowledgements brighten the chimney.
    ReliefGlow->SetVisibility(true); ReliefGlow->SetIntensity(Stage < 2 ? 36.f : Stage == 2 ? 75.f : 115.f);
    for (UStaticMeshComponent* Wick : ReliefWicks) Wick->SetVisibility(true);
}
