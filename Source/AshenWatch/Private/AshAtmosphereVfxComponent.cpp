#include "AshAtmosphereVfxComponent.h"

#include "AshAtmosphereTypes.h"
#include "AshGhost.h"
#include "AshTripoShade.h"
#include "Components/PointLightComponent.h"
#include "AshNight.h"
#include "AshPlayPawn.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
const FVector HearthBase(-272.0f, 440.0f, 36.0f);
const FVector WallLampBase(-500.0f, -2880.0f, 233.0f);
const FVector ChapelBase(2700.0f, -1850.0f, 135.0f);
const FVector SideBase(-920.0f, -1400.0f, 490.0f);
const FVector ChimneySmokeBase(-272.0f, 440.0f, 350.0f);
const FVector MealSteamBase(-205.0f, 255.0f, 62.0f);

const FTransform HiddenTransform(FRotator::ZeroRotator, FVector(0.0f, 0.0f, -100000.0f), FVector(0.001f));

FVector2D ScaleCm(const float WidthCm, const float HeightCm)
{
	return FVector2D(WidthCm, HeightCm);
}

FRotator PlaneRotationForCard(const int32 CardIndex)
{
	// Engine/BasicShapes/Plane maps U to +X and V to +Y. The bottom of the flame
    // texture is V=1, so local +Y must point DOWN in world, not along the hearth.
    return FRotationMatrix::MakeFromXY((CardIndex % 2) == 0 ? FVector::ForwardVector : FVector::RightVector,
        -FVector::UpVector).Rotator();
}

FVector ToUe(const double X, const double Y, const double Z)
{
	return FVector(X * 100.0, -Z * 100.0, Y * 100.0);
}
}

UAshAtmosphereVfxComponent::UAshAtmosphereVfxComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	Random.Initialize(0xA57E);

	ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(
		TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (Plane.Succeeded())
	{
		PlaneMesh = Plane.Object;
	}

	ConstructorHelpers::FObjectFinder<UMaterialInterface> Flame(
		TEXT("/Game/ThreePlayable/Atmosphere/Materials/M_AshAtmosphereFlame.M_AshAtmosphereFlame"));
	if (Flame.Succeeded())
	{
		FlameMaterialBase = Flame.Object;
	}
	ConstructorHelpers::FObjectFinder<UMaterialInterface> Smoke(
		TEXT("/Game/ThreePlayable/Atmosphere/Materials/M_AshAtmosphereSmoke.M_AshAtmosphereSmoke"));
	if (Smoke.Succeeded())
	{
		SmokeMaterialBase = Smoke.Object;
	}
	ConstructorHelpers::FObjectFinder<UMaterialInterface> Glow(
		TEXT("/Game/ThreePlayable/Atmosphere/Materials/M_AshAtmosphereGlow.M_AshAtmosphereGlow"));
	if (Glow.Succeeded())
	{
		GlowMaterialBase = Glow.Object;
	}
}

void UAshAtmosphereVfxComponent::BeginPlay()
{
	Super::BeginPlay();
	BuildVisuals();
}

void UAshAtmosphereVfxComponent::TickComponent(
	const float DeltaTime,
	const ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bVisualsBuilt)
	{
		BuildVisuals();
	}
	if (!bVisualsBuilt)
	{
		return;
	}

	const float Dt = FMath::Clamp(DeltaTime, 0.0f, 0.1f);
	VfxTime += Dt;
	if (bAutoFollowAshPlayPawn)
	{
		AutoSampleAshPlayPawn(Dt);
	}

	const float InterpSpeed = 5.5f;
	for (int32 Fire = 0; Fire < FireCount; ++Fire)
	{
		FireCurrent[Fire] = FMath::FInterpTo(FireCurrent[Fire], FireTargets[Fire], Dt, InterpSpeed);
		if (FireCurrent[Fire] < 0.002f)
		{
			FireCurrent[Fire] = 0.0f;
		}
	}

	const FRotator Billboard = GetCameraBillboardRotation();
	UpdateFireVisuals(Dt, Billboard);
	UpdateEmbers(Dt, Billboard);
	UpdateChimneySmoke(Dt, Billboard);
	UpdateMealSteam(Dt, Billboard);
	UpdateLanternHalo(Billboard);
	UpdateShadeParticles(Dt,Billboard);
    UpdateWristTraces(Dt,Billboard);
}

void UAshAtmosphereVfxComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	HearthCards.Reset();
	LampCards.Reset();
	ChapelCards.Reset();
	SideCards.Reset();
	Embers.Reset();
	for(auto& P:ShadePools)P.Reset();
	Super::EndPlay(EndPlayReason);
}

void UAshAtmosphereVfxComponent::SetFireIntensities(
	const float Hearth,
	const float WallLamp,
	const float ChapelBrazier,
	const float SideBrazier)
{
	FireTargets[FireHearth] = FMath::Clamp(Hearth, 0.0f, 1.0f);
	FireTargets[FireWallLamp] = FMath::Clamp(WallLamp, 0.0f, 1.0f);
	FireTargets[FireChapel] = FMath::Clamp(ChapelBrazier, 0.0f, 1.0f);
	FireTargets[FireSide] = FMath::Clamp(SideBrazier, 0.0f, 1.0f);
}

void UAshAtmosphereVfxComponent::SetMealSteamVisible(const bool bShowSteam)
{
	bMealVisible = bShowSteam;
}

void UAshAtmosphereVfxComponent::SetLanternHaloState(
	const bool bShowHalo,
	const FVector WorldLocation,
	const bool bRaised)
{
	bHaloVisible = bShowHalo;
	HaloLocation = WorldLocation;
	bHaloRaised = bRaised;
}

void UAshAtmosphereVfxComponent::SetGhostReaction(
	const int32 Index,
	const FVector WorldLocation,
	const bool bRepel,
	const bool bDissolve,
	const float Strength)
{
	if (Index < 0 || Index >= 2)
	{
		return;
	}
	FGhostReaction& Reaction = Ghosts[Index];
	Reaction.Location = WorldLocation;
	Reaction.Repel = bRepel ? FMath::Clamp(Strength, 0.0f, 1.0f) : 0.0f;
	Reaction.Dissolve = bDissolve ? FMath::Clamp(Strength, 0.0f, 1.0f) : 0.0f;
	Reaction.bValid = Reaction.Repel > 0.0f || Reaction.Dissolve > 0.0f;
    Reaction.Beat=int32(bDissolve?Ashen::EGhostMode::Dissolve:Ashen::EGhostMode::Recoil);
}

void UAshAtmosphereVfxComponent::ClearGhostReactions()
{
	for (FGhostReaction& Ghost : Ghosts)
	{
		Ghost = FGhostReaction();
	}
}

int32 UAshAtmosphereVfxComponent::GetActiveParticleCount() const
{
	return CountActiveParticles();
}

void UAshAtmosphereVfxComponent::BuildVisuals()
{
	if (bVisualsBuilt)
	{
		return;
	}
	if (!PlaneMesh)
	{
		PlaneMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	}
	if (!FlameMaterialBase)
	{
		FlameMaterialBase = LoadObject<UMaterialInterface>(nullptr,
			TEXT("/Game/ThreePlayable/Atmosphere/Materials/M_AshAtmosphereFlame.M_AshAtmosphereFlame"));
	}
	if (!SmokeMaterialBase)
	{
		SmokeMaterialBase = LoadObject<UMaterialInterface>(nullptr,
			TEXT("/Game/ThreePlayable/Atmosphere/Materials/M_AshAtmosphereSmoke.M_AshAtmosphereSmoke"));
	}
	if (!GlowMaterialBase)
	{
		GlowMaterialBase = LoadObject<UMaterialInterface>(nullptr,
			TEXT("/Game/ThreePlayable/Atmosphere/Materials/M_AshAtmosphereGlow.M_AshAtmosphereGlow"));
	}
	if (!PlaneMesh)
	{
		if (!bHasLoggedMissingAssets)
		{
			UE_LOG(LogTemp, Warning, TEXT("AshAtmosphereVfx: missing /Engine/BasicShapes/Plane; visible atmosphere VFX disabled."));
			bHasLoggedMissingAssets = true;
		}
		return;
	}

	bVisualsBuilt = true;

	// Fire uses two perpendicular cards per tongue, matching props.ts.
	const TArray<FVector> HearthBases = {
		HearthBase + FVector(0.0f, -22.0f, 0.0f),
		HearthBase + FVector(0.0f, 22.0f, 0.0f),
	};
	const TArray<FVector2D> HearthSizes = {
		ScaleCm(34.0f, 47.0f),
		ScaleCm(36.0f, 54.0f),
	};
	AddFlameCards(HearthCards, TEXT("Flame_Hearth"), HearthBases, HearthSizes, 0.4f);
	AddFlameCards(LampCards, TEXT("Flame_Lamp"), { WallLampBase }, { ScaleCm(13.0f, 16.0f) }, 2.1f);
	AddFlameCards(ChapelCards, TEXT("Flame_Chapel"), { ChapelBase }, { ScaleCm(34.0f, 42.0f) }, 4.7f);
	AddFlameCards(SideCards, TEXT("Flame_Side"), { SideBase }, { ScaleCm(34.0f, 42.0f) }, 7.3f);

	if (FlameMaterialBase)
	{
		const FLinearColor White = FLinearColor::White;
		for (const TPair<FName, TObjectPtr<UMaterialInstanceDynamic>>& Pair : MaterialInstances)
		{
			if (Pair.Key.ToString().StartsWith(TEXT("Flame_")) && Pair.Value)
			{
				Pair.Value->SetVectorParameterValue(TEXT("Tint"), White);
				Pair.Value->SetScalarParameterValue(TEXT("Opacity"), 0.0f);
				Pair.Value->SetScalarParameterValue(TEXT("Intensity"), 0.0f);
			}
		}
	}

	UMaterialInstanceDynamic* EmberMid = MakeMaterial(TEXT("Glow_Embers"), GlowMaterialBase);
	EmberInstances = CreatePlaneInstances(TEXT("AshEmberInstances"), EmberMid ? EmberMid : GlowMaterialBase, 64);
	if (EmberMid)
	{
		EmberMid->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.0f, 0.30f, 0.035f));
		EmberMid->SetScalarParameterValue(TEXT("Intensity"), 2.4f);
		EmberMid->SetScalarParameterValue(TEXT("Opacity"), 0.9f);
	}
	Embers.SetNum(64);
	for (int32 i = 0; i < Embers.Num(); ++i)
	{
		Embers[i].Life = Random.FRand();
		Embers[i].Seed = Random.FRandRange(0.0f, 6.283f);
		Embers[i].JitterCm = FVector(Random.FRandRange(-14.0f, 14.0f), Random.FRandRange(-14.0f, 14.0f), 0.0f);
	}

	UMaterialInstanceDynamic* ChimneyMid = MakeMaterial(TEXT("Smoke_Chimney"), SmokeMaterialBase);
	ChimneySmokeInstances = CreatePlaneInstances(
		TEXT("AshChimneySmoke"), ChimneyMid ? ChimneyMid : SmokeMaterialBase, 3);
	if (ChimneyMid)
	{
		ChimneyMid->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.40f, 0.42f, 0.44f));
		ChimneyMid->SetScalarParameterValue(TEXT("Opacity"), 0.0f);
	}

	UMaterialInstanceDynamic* SteamMid = MakeMaterial(TEXT("Smoke_Steam"), SmokeMaterialBase);
	MealSteamInstances = CreatePlaneInstances(TEXT("AshMealSteam"), SteamMid ? SteamMid : SmokeMaterialBase, 2);
	if (SteamMid)
	{
		SteamMid->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.80f, 0.82f, 0.80f));
		SteamMid->SetScalarParameterValue(TEXT("Opacity"), 0.0f);
	}

    BuildShadeParticles();
	UMaterialInstanceDynamic* HaloCoreMid = MakeMaterial(TEXT("Glow_HaloCore"), GlowMaterialBase);
	UMaterialInstanceDynamic* HaloWingMid = MakeMaterial(TEXT("Glow_HaloWing"), GlowMaterialBase);
	if (UStaticMeshComponent* Core = CreatePlane(TEXT("AshLanternHaloCore"), HaloCoreMid ? HaloCoreMid : GlowMaterialBase))
	{
		HaloPlanes.Add(Core);
	}
	if (UStaticMeshComponent* Wing = CreatePlane(TEXT("AshLanternHaloWing"), HaloWingMid ? HaloWingMid : GlowMaterialBase))
	{
		HaloPlanes.Add(Wing);
	}
	if (HaloCoreMid)
	{
		HaloCoreMid->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.0f, 0.55f, 0.18f));
		HaloCoreMid->SetScalarParameterValue(TEXT("Intensity"), 2.8f);
		HaloCoreMid->SetScalarParameterValue(TEXT("Opacity"), 0.0f);
	}
	if (HaloWingMid)
	{
		HaloWingMid->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.0f, 0.38f, 0.08f));
		HaloWingMid->SetScalarParameterValue(TEXT("Intensity"), 0.85f);
		HaloWingMid->SetScalarParameterValue(TEXT("Opacity"), 0.0f);
	}

	if ((!FlameMaterialBase || !SmokeMaterialBase || !GlowMaterialBase) && !bHasLoggedMissingAssets)
	{
		UE_LOG(LogTemp, Warning, TEXT("AshAtmosphereVfx: one or more /Game/ThreePlayable/Atmosphere/Materials assets are missing."));
		bHasLoggedMissingAssets = true;
	}
}

void UAshAtmosphereVfxComponent::AutoSampleAshPlayPawn(const float DeltaSeconds)
{
	(void)DeltaSeconds;
	const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	const AAshPlayPawn* Pawn = PC ? Cast<AAshPlayPawn>(PC->GetPawn()) : nullptr;
	if (!Pawn)
	{
		SetFireIntensities(0.0f, 0.0f, 0.0f, 0.0f);
		bMealVisible = false;
		bHaloVisible = false;
		ClearGhostReactions();
		return;
	}

	const Ashen::FDayState& Day = Pawn->DayState();
	float Hearth = 0.0f;
	if (Day.Hearth.Lit)
	{
		if (Day.Phase == Ashen::EDayPhase::Night)
		{
			const float Burn = FMath::Clamp(
				static_cast<float>(Day.Hearth.Burn / (Ashen::HearthNightBurn * 0.5)),
				0.0f,
				1.0f);
			Hearth = (0.45f + 0.55f * Burn) * FMath::SmoothStep(0.0f, 6.0f, static_cast<float>(Day.Hearth.Burn));
		}
		else
		{
			Hearth = 1.0f;
		}
	}
	const float Lamp = Day.Repairs.Lamp && Day.LampBurn > 0.0
		? FMath::Clamp(static_cast<float>(Day.LampBurn / 12.0), 0.0f, 1.0f)
		: 0.0f;
	const float Chapel = FMath::Clamp(static_cast<float>(Day.Braziers.Chapel / 12.0), 0.0f, 1.0f);
	const float Side = FMath::Clamp(static_cast<float>(Day.Braziers.Side / 12.0), 0.0f, 1.0f);
	SetFireIntensities(Hearth, Lamp, Chapel, Side);
	bMealVisible = Day.Inv.Meal > 0;

	if (!HeldLanternLight.IsValid())
	{
		TArray<UPointLightComponent*> Lights;
		const_cast<AAshPlayPawn*>(Pawn)->GetComponents<UPointLightComponent>(Lights);
		for (UPointLightComponent* Light : Lights)
		{
			if (Light && Light->GetName().Contains(TEXT("HeldLantern")))
			{
				HeldLanternLight = Light;
				break;
			}
		}
	}
	const FVector LanternWorld = HeldLanternLight.IsValid()
		? HeldLanternLight->GetComponentLocation()
		: Pawn->GetActorLocation() + FVector(12.0f, 18.0f, 115.0f);
	const bool bLanternLit = Day.HasLantern && Day.LanternOn && Day.LanternOil > 0.0;
	const bool bRaised = bLanternLit && Day.LanternRaised && Day.LanternOil > 0.0;
	SetLanternHaloState(bLanternLit, LanternWorld, bRaised);

	ClearGhostReactions();
	const Ashen::FGhostWorld& GhostWorld = Pawn->GhostState();
	const Ashen::FWalker& Walker = Pawn->Pose();
	const Ashen::FGhostConfig& Config = Ashen::GetGhostConfig();
	const FVector ViewForward = PC->GetControlRotation().Vector();
	const double PlanarLength = FMath::Sqrt(ViewForward.X * ViewForward.X + ViewForward.Y * ViewForward.Y);
	const double ForwardX = PlanarLength > 0.001 ? ViewForward.X / PlanarLength : 1.0;
	const double ForwardZ = PlanarLength > 0.001 ? -ViewForward.Y / PlanarLength : 0.0;
	for (int32 i = 0; i < GhostWorld.Ghosts.Num() && i < 2; ++i)
	{
		const Ashen::FGhostState& Ghost = GhostWorld.Ghosts[i];
		if (Ghost.Mode == Ashen::EGhostMode::Gone)
		{
			continue;
		}
		const FVector Chest = ToUe(Ghost.X, Ghost.Y + (Ghost.Kind == Ashen::EGhostKind::Grey ? 1.68 : 1.2), Ghost.Z);
		float Repel = 0.0f;
		float Dissolve = 0.0f;
		if (Ghost.Mode == Ashen::EGhostMode::Dissolve)
		{
			Dissolve = 1.0f - FMath::Clamp(static_cast<float>(Ashen::GhostDissolveAlpha(Ghost)), 0.0f, 1.0f);
		}
		else if (bRaised && Ghost.Floor == Walker.Floor)
		{
			const double DX = Ghost.X - Walker.X;
			const double DZ = Ghost.Z - Walker.Z;
			const double Distance = FMath::Sqrt(DX * DX + DZ * DZ);
			const double Range = Ghost.Kind == Ashen::EGhostKind::Grey ? Config.Grey.RepelRange : Config.Wraith.RepelRange;
			const double Facing = Distance > 0.01
				? (DX * ForwardX + DZ * ForwardZ) / Distance
				: 1.0;
			const bool bCowed = Ghost.Mode == Ashen::EGhostMode::Recoil || Ghost.Mode == Ashen::EGhostMode::Flee;
			if (bCowed || (Distance < Range && Facing > 0.25))
			{
				const float Near = FMath::Clamp(1.0f - static_cast<float>(Distance / FMath::Max(0.1, Range)), 0.18f, 1.0f);
				const float FacingBoost = bCowed ? 1.0f : FMath::Clamp(0.45f + 0.55f * static_cast<float>(Facing), 0.0f, 1.0f);
				Repel = Near * FacingBoost;
			}
		}
		const int Cast=Ghost.Kind==Ashen::EGhostKind::Grey?0:1;
        if(FVector::DistSquared2D(Chest,ToUe(Walker.X,Walker.Y,Walker.Z))>FMath::Square(2800.)) continue;
        SetGhostReaction(Cast,Chest,Repel>0,Dissolve>0,FMath::Max(Repel,Dissolve));
        auto& V=Ghosts[Cast];V.bValid=true;V.Beat=int32(Ghost.Mode);V.Forward=FVector(FMath::Sin(Ghost.Yaw),-FMath::Cos(Ghost.Yaw),0);
        if(!LiveSkins[Cast].IsValid()){TInlineComponentArray<UAshTripoShade*> Skins(Pawn);for(auto* Skin:Skins)if(Skin->IsDarkShade()==bool(Cast))LiveSkins[Cast]=Skin;}
        if(auto* Skin=LiveSkins[Cast].Get(); Skin && Skin->IsVisible()) {
            V.bHands=Skin->HandAnchors(V.Hand[0],V.Hand[1]);
            // The drifting robe may be high above the navigation anchor. Release ash
            // from the posed chest, not an invisible body standing on the ground.
            if (Cast==0) Skin->ChestAnchor(V.Location);
        }
	}
}

void UAshAtmosphereVfxComponent::UpdateFireVisuals(const float DeltaSeconds, const FRotator& BillboardRotation)
{
	(void)DeltaSeconds;
	(void)BillboardRotation;
	TArray<FAshFlameCard>* CardSets[FireCount] = { &HearthCards, &LampCards, &ChapelCards, &SideCards };
	const FName MidKeys[FireCount] = {
		TEXT("Flame_Hearth"),
		TEXT("Flame_Lamp"),
		TEXT("Flame_Chapel"),
		TEXT("Flame_Side"),
	};

	bool bAnyFire = false;
	for (int32 Fire = 0; Fire < FireCount; ++Fire)
	{
		bAnyFire |= FireCurrent[Fire] > 0.01f;
	}
	if (!bEnableFireCards || !bAnyFire)
	{
		for (int32 Fire = 0; Fire < FireCount; ++Fire)
		{
			for (const FAshFlameCard& Card : *CardSets[Fire])
			{
				if (Card.Component)
				{
					Card.Component->SetVisibility(false);
				}
			}
			if (UMaterialInstanceDynamic* Mid = MaterialInstances.FindRef(MidKeys[Fire]))
			{
				Mid->SetScalarParameterValue(TEXT("Opacity"), 0.0f);
				Mid->SetScalarParameterValue(TEXT("Intensity"), 0.0f);
			}
		}
		return;
	}

	for (int32 Fire = 0; Fire < FireCount; ++Fire)
	{
		TArray<FAshFlameCard>& Cards = *CardSets[Fire];
		const float Strength = bEnableFireCards ? FireCurrent[Fire] : 0.0f;
		UMaterialInstanceDynamic* Mid = MaterialInstances.FindRef(MidKeys[Fire]);
		const FAshAtmosphereFireSample Sample = AshAtmosphere::EvaluateFire(VfxTime + FireSeeds[Fire], 1100 + Fire * 97);
		if (Mid)
		{
			Mid->SetScalarParameterValue(TEXT("Opacity"), FMath::Clamp(0.92f * Strength * Sample.IntensityScale, 0.0f, 1.5f));
			Mid->SetScalarParameterValue(TEXT("Intensity"), FMath::Clamp(1.1f * Strength * Sample.IntensityScale * EffectIntensity, 0.0f, 3.0f));
		}
		for (int32 Index = 0; Index < Cards.Num(); ++Index)
		{
			FAshFlameCard& Card = Cards[Index];
			if (!Card.Component)
			{
				continue;
			}
			const bool bEffectVisible = Strength > 0.01f;
			Card.Component->SetVisibility(bEffectVisible);
			if (!bEffectVisible)
			{
				continue;
			}
			const float Phase = Card.Phase + Index * 0.37f;
			const float Flicker = 0.86f + 0.14f * FMath::Sin(VfxTime * (7.0f + (Index % 3) * 1.7f) + Phase);
			const float WidthCm = Card.SizeCm.X * Strength * Flicker;
			const float HeightCm = Card.SizeCm.Y * Strength * (0.82f + 0.24f * Sample.IntensityScale);
			const FVector Location = Card.Base + FVector(0.0f, 0.0f, HeightCm * 0.5f + FMath::Sin(VfxTime * 5.3f + Phase) * 1.5f);
			Card.Component->SetWorldLocationAndRotation(Location, PlaneRotationForCard(Index));
			Card.Component->SetWorldScale3D(FVector(WidthCm / 100.0f, HeightCm / 100.0f, 1.0f));
		}
	}
}

void UAshAtmosphereVfxComponent::UpdateEmbers(const float DeltaSeconds, const FRotator& BillboardRotation)
{
	if (!EmberInstances)
	{
		return;
	}
	const bool bAnyFire = bEnableEmbers && (
		FireCurrent[FireHearth] > 0.01f ||
		FireCurrent[FireWallLamp] > 0.01f ||
		FireCurrent[FireChapel] > 0.01f ||
		FireCurrent[FireSide] > 0.01f);
	EmberInstances->SetVisibility(bAnyFire);
	if (!bAnyFire)
	{
		return;
	}

	for (int32 i = 0; i < Embers.Num(); ++i)
	{
		const int32 Fire = i < 22 ? FireHearth : i < 32 ? FireWallLamp : i < 48 ? FireChapel : FireSide;
		const float Strength = FireCurrent[Fire];
		FAshEmber& Ember = Embers[i];
		if (Strength <= 0.01f)
		{
			EmberInstances->UpdateInstanceTransform(i, HiddenTransform, true, false, true);
			continue;
		}

		Ember.Life += DeltaSeconds * (0.50f + (i % 5) * 0.12f) * EmberRateScale;
		if (Ember.Life >= 1.0f)
		{
			Ember.Life = 0.0f;
			Ember.JitterCm = FVector(Random.FRandRange(-14.0f, 14.0f), Random.FRandRange(-14.0f, 14.0f), 0.0f);
		}

		const float Height = Fire == FireHearth ? 150.0f : Fire == FireWallLamp ? 15.0f : 110.0f;
		const float SizeCm = Fire == FireWallLamp ? 3.2f : Fire == FireHearth ? 1.25f : 4.4f;
		FVector Base = GetFireBase(static_cast<EAshFireVfx>(Fire));
		if (Fire == FireHearth)
		{
			Base.Z += 14.0f;
		}
		const FVector Location = Base
			+ Ember.JitterCm * (1.0f - Ember.Life)
			+ FVector(
				FMath::Sin(VfxTime * 2.0f + Ember.Seed) * Ember.Life * 10.0f,
				FMath::Cos(VfxTime * 1.7f + Ember.Seed) * Ember.Life * 8.0f,
				Ember.Life * Height);
		const float Fade = Strength * (1.0f - Ember.Life * 0.72f);
		const float Scale = FMath::Max(0.001f, SizeCm * Fade / 100.0f);
		const FTransform Transform(BillboardRotation, Location, FVector(Scale, Scale, 1.0f));
		EmberInstances->UpdateInstanceTransform(i, Transform, true, false, true);
	}
	EmberInstances->MarkRenderStateDirty();
}

void UAshAtmosphereVfxComponent::UpdateChimneySmoke(const float DeltaSeconds, const FRotator& BillboardRotation)
{
	(void)DeltaSeconds;
	if (!ChimneySmokeInstances)
	{
		return;
	}
	const bool bEffectVisible = bEnableSmoke && FireCurrent[FireHearth] > 0.01f;
	ChimneySmokeInstances->SetVisibility(bEffectVisible);
	UMaterialInstanceDynamic* Mid = MaterialInstances.FindRef(TEXT("Smoke_Chimney"));
	if (Mid)
	{
		Mid->SetScalarParameterValue(TEXT("Opacity"), bEffectVisible ? FMath::Clamp(0.13f * FireCurrent[FireHearth] * EffectIntensity, 0.0f, 1.0f) : 0.0f);
	}
	if (!bEffectVisible)
	{
		return;
	}

	for (int32 i = 0; i < 3; ++i)
	{
		const float Phase = FMath::Fmod(VfxTime * 0.4f + i * 0.6f + 0.15f * i, 2.2f);
		const float T = Phase / 2.2f;
		const FVector Location = ChimneySmokeBase + FVector(
			FMath::Sin(VfxTime * 0.5f + i * 1.7f) * 20.0f,
			FMath::Cos(VfxTime * 0.43f + i * 1.3f) * 14.0f,
			Phase * 100.0f);
		const float SizeCm = (70.0f + Phase * 50.0f) * FMath::Clamp(FireCurrent[FireHearth], 0.0f, 1.0f);
		const float Fade = FMath::Sin(UE_PI * FMath::Clamp(T, 0.0f, 1.0f));
		const float Scale = FMath::Max(0.001f, SizeCm * Fade * 0.75f / 100.0f);
		const FTransform Transform(BillboardRotation, Location, FVector(Scale, Scale, 1.0f));
		ChimneySmokeInstances->UpdateInstanceTransform(i, Transform, true, false, true);
	}
	ChimneySmokeInstances->MarkRenderStateDirty();
}

void UAshAtmosphereVfxComponent::UpdateMealSteam(const float DeltaSeconds, const FRotator& BillboardRotation)
{
	(void)DeltaSeconds;
	if (!MealSteamInstances)
	{
		return;
	}
	const bool bEffectVisible = bEnableMealSteam && bMealVisible;
	MealSteamInstances->SetVisibility(bEffectVisible);
	UMaterialInstanceDynamic* Mid = MaterialInstances.FindRef(TEXT("Smoke_Steam"));
	if (Mid)
	{
		Mid->SetScalarParameterValue(TEXT("Opacity"), bEffectVisible ? FMath::Clamp(0.20f * EffectIntensity, 0.0f, 1.0f) : 0.0f);
	}
	if (!bEffectVisible)
	{
		return;
	}

	for (int32 i = 0; i < 2; ++i)
	{
		const float Phase = FMath::Fmod(VfxTime + i * 0.72f, 1.5f);
		const float T = Phase / 1.5f;
		const FVector Location = MealSteamBase + FVector(
			FMath::Sin(VfxTime * 1.8f + i * 2.1f) * 3.0f,
			FMath::Cos(VfxTime * 1.4f + i * 1.2f) * 2.5f,
			Phase * 12.0f);
		const float SizeCm = 10.0f + T * 12.0f;
		const float Fade = FMath::Sin(UE_PI * FMath::Clamp(T, 0.0f, 1.0f));
		const float Scale = FMath::Max(0.001f, SizeCm * Fade / 100.0f);
		const FTransform Transform(BillboardRotation, Location, FVector(Scale, Scale * 1.5f, 1.0f));
		MealSteamInstances->UpdateInstanceTransform(i, Transform, true, false, true);
	}
	MealSteamInstances->MarkRenderStateDirty();
}

void UAshAtmosphereVfxComponent::UpdateLanternHalo(const FRotator& BillboardRotation)
{
	if (HaloPlanes.Num() < 2)
	{
		return;
	}
	const bool bEffectVisible = bEnableLanternHalo && bHaloVisible;
	for (UStaticMeshComponent* Plane : HaloPlanes)
	{
		if (Plane)
		{
			Plane->SetVisibility(bEffectVisible);
		}
	}
	UMaterialInstanceDynamic* CoreMid = MaterialInstances.FindRef(TEXT("Glow_HaloCore"));
	UMaterialInstanceDynamic* WingMid = MaterialInstances.FindRef(TEXT("Glow_HaloWing"));
	if (CoreMid)
	{
		CoreMid->SetScalarParameterValue(TEXT("Opacity"), bEffectVisible ? (bHaloRaised ? 0.30f : 0.22f) * EffectIntensity : 0.0f);
		CoreMid->SetScalarParameterValue(TEXT("Intensity"), bEffectVisible ? (bHaloRaised ? 3.5f : 2.5f) : 0.0f);
	}
	if (WingMid)
	{
		WingMid->SetScalarParameterValue(TEXT("Opacity"), bEffectVisible ? (bHaloRaised ? 0.095f : 0.070f) * EffectIntensity : 0.0f);
		WingMid->SetScalarParameterValue(TEXT("Intensity"), bEffectVisible ? (bHaloRaised ? 1.15f : 0.8f) : 0.0f);
	}
	if (!bEffectVisible)
	{
		return;
	}

	const float CoreSize = (bHaloRaised ? 11.0f : 8.0f) * LanternHaloScale;
	const float WingSize = (bHaloRaised ? 38.0f : 24.0f) * LanternHaloScale;
	if (HaloPlanes[0])
	{
		HaloPlanes[0]->SetWorldLocationAndRotation(HaloLocation, BillboardRotation);
		HaloPlanes[0]->SetWorldScale3D(FVector(CoreSize / 100.0f, CoreSize / 100.0f, 1.0f));
	}
	if (HaloPlanes[1])
	{
		HaloPlanes[1]->SetWorldLocationAndRotation(HaloLocation, BillboardRotation);
		HaloPlanes[1]->SetWorldScale3D(FVector(WingSize / 100.0f, WingSize / 100.0f, 1.0f));
	}
}

void UAshAtmosphereVfxComponent::BuildShadeParticles()
{
    auto *M =
        LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/ThreePlayable/TwoShades/M_CinderVeil.M_CinderVeil"));
    if (!M)
    {
        UE_LOG(LogTemp, Error, TEXT("Missing shade filament material"));
        return;
    }
    for (int I = 0; I < 4; ++I)
    {
        const bool Soot = I >= 2, Spark = I % 2;
        const int Capacity = Spark ? 72 : 40;
        const FName Name(*FString::Printf(TEXT("ShadeVeil%d"), I));
        auto *Mid = MakeMaterial(Name, M);
        Mid->SetScalarParameterValue(TEXT("Layer"), Spark ? 1 : 0);
        Mid->SetScalarParameterValue(TEXT("Opacity"), Spark ? .90f : .64f);
        Mid->SetVectorParameterValue(
            TEXT("Tint"), Soot ? (Spark ? FLinearColor(1.13f, .57f, .27f) : FLinearColor(.26f, .17f, .14f))
                               : (Spark ? FLinearColor(.74f, 1.01f, 1.16f) : FLinearColor(.40f, .52f, .58f)));
        auto *Batch = CreatePlaneInstances(Name, Mid, Capacity);
        ShadeBatches.Add(Batch);
        if (Batch)
            Batch->SetNumCustomDataFloats(1);
        ShadePools[I].SetNum(Capacity);
    }
    for (int I = 0; I < 2; ++I)
    {
        const FName Name(I ? TEXT("SootWake") : TEXT("SilverWake"));
        auto *Mid = MakeMaterial(Name, M);
        Mid->SetScalarParameterValue(TEXT("Layer"), 2);
        Mid->SetScalarParameterValue(TEXT("Opacity"), .78f);
        Mid->SetVectorParameterValue(TEXT("Tint"),
                                     I ? FLinearColor(1.48f, .68f, .29f) : FLinearColor(.86f, 1.13f, 1.27f));
        auto *B = CreatePlaneInstances(Name, Mid, 16);
        TraceBatches.Add(B);
        if (B)
            B->SetNumCustomDataFloats(1);
    }
}

void UAshAtmosphereVfxComponent::UpdateWristTraces(float Dt, const FRotator &Bill)
{
    if (TraceBatches.Num() != 2)
        return;
    for (int I = 0; I < 2; ++I)
    {
        const auto &G = Ghosts[I];
        auto *B = TraceBatches[I].Get();
        if (!B)
            continue;
        const FVector CamNormal = Bill.Quaternion().GetAxisZ();
        const bool Trace = G.bValid && G.bHands &&
                           (G.Beat == int(Ashen::EGhostMode::Windup) ||
                            G.Beat == int(Ashen::EGhostMode::Recover) || G.Repel > .01f) &&
                           EffectIntensity > .001f;
        auto &H = TraceHistory[I];
        H.Credit += Dt;
        if (Trace && H.Credit >= 1.f / 48.f)
        {
            H.Credit = FMath::Fmod(H.Credit, 1.f / 48.f);
            // A small fan of two offset silk edges along the *actual* striking wrist;
            // never span a teleport, a re-appearance, or two different hands.
            const FVector Hand = G.Hand[I ? 0 : 1];
            const FVector D = Hand - H.Last;
            if (H.Was && D.SizeSquared() > 1.5 && D.SizeSquared() < FMath::Square(96.))
            {
                auto &Seg = H.Samples[H.Cursor];
                H.Cursor = (H.Cursor + 1) % UE_ARRAY_COUNT(H.Samples);
                Seg.From = H.Last;
                Seg.To = Hand;
                Seg.Age = 0;
                Seg.Live = true;
            }
            H.Last = Hand;
            H.Was = true;
        }
        else if (!Trace)
        {
            H.Was = false;
            H.Credit = 0;
        }
        bool Alive = false, Changed = false;
        for (int J = 0; J < UE_ARRAY_COUNT(H.Samples); ++J)
        {
            auto &S = H.Samples[J];
            if (!S.Live)
                continue;
            Changed = true;
            S.Age += Dt;
            const float U = S.Age / (I ? .23f : .32f);
            if (U >= 1.f)
            {
                S.Live = false;
                B->UpdateInstanceTransform(J, HiddenTransform, true, false, true);
                continue;
            }
            Alive = true;
            const FVector Tangent = (S.To - S.From).GetSafeNormal();
            FVector Width = FVector::CrossProduct(Tangent, CamNormal).GetSafeNormal();
            if (Width.IsNearlyZero())
                Width = Bill.Quaternion().GetAxisX();
            const float WidthCm = (I ? 9.5f : 12.f) * (1 - .62f * U);
            const FQuat Rot = FRotationMatrix::MakeFromYX(Tangent, Width).ToQuat();
            B->UpdateInstanceTransform(
                J,
                FTransform(Rot, (S.From + S.To) * .5 + FVector(0, 0, U * (I ? -1.8f : 2.4f)),
                           FVector(WidthCm / 100.f, (FVector::Distance(S.To, S.From) + 1.25f) / 100.f, 1)),
                true, false, true);
            B->SetCustomDataValue(J, 0, (1 - U) * (1 - U) * FMath::Min(EffectIntensity, 1.f), false);
        }
        if (Changed)
            B->MarkRenderInstancesDirty();
        if (B->IsVisible() != Alive)
            B->SetVisibility(Alive);
    }
}

int32 UAshAtmosphereVfxComponent::GetShadeParticleCount() const
{
    int32 N = 0;
    for (const auto &Pool : ShadePools)
        for (const auto &P : Pool)
            N += P.Active;
    return N;
}

void UAshAtmosphereVfxComponent::UpdateShadeParticles(float Dt, const FRotator &Bill)
{
    if (ShadeBatches.Num() != 4)
        return;
    using M = Ashen::EGhostMode;
    for (int I = 0; I < 4; ++I)
    {
        auto *Batch = ShadeBatches[I].Get();
        if (!Batch)
            continue;
        const int Cast = I / 2;
        const bool Spark = I % 2, Soot = Cast != 0;
        auto &G = Ghosts[Cast];
        auto &Pool = ShadePools[I];
        const auto Mode = static_cast<M>(G.Beat);
        const bool Pull = Mode == M::Windup, Burst = Mode == M::Recover,
                   Hit = G.Repel > .01f && bEnableGhostRepel, Death = Mode == M::Dissolve && bEnableGhostDissolve;
        const bool Lasting =
            G.bValid && Mode != M::Gone && (Mode != M::Dissolve || Death) && EffectIntensity > .001f;
        const float Rate = !Lasting ? 0
                                    : (Spark ? (Death              ? 44.f
                                                : Hit              ? 40.f
                                                : Pull             ? 35.f
                                                : Burst            ? 23.f
                                                : Mode == M::Chase ? 14.f
                                                                   : 5.f)
                                             : (Death   ? 20.f
                                                : Hit   ? 16.f
                                                : Pull  ? 19.f
                                                : Burst ? 11.f
                                                        : 8.f));
        if (!Lasting)
            SpawnCredit[I] = 0;
        else
            SpawnCredit[I] += Dt * Rate * FMath::Clamp(EffectIntensity, 0.f, 1.35f);
        // One accent only on the transition, not one explosion per frame in Recover.
        if (Lasting && Burst && LastBeat[I] == int(M::Windup))
            SpawnCredit[I] += Spark ? 15.f : 5.f;
        int Want = FMath::Min(30, FMath::FloorToInt(SpawnCredit[I]));
        SpawnCredit[I] -= Want;
        LastBeat[I] = Lasting ? G.Beat : -1;
        const FVector Front = G.Forward, Side = Front.RotateAngleAxis(90, FVector::UpVector);
        bool Changed = false, Alive = false;
        for (int J = 0; J < Pool.Num(); ++J)
        {
            auto &P = Pool[J];
            if (!P.Active && Want > 0)
            {
                --Want;
                P.Active = true;
                P.T = 0;
                P.Seed = Random.FRandRange(0, 2 * PI);
                const float A = P.Seed, Rand = Random.FRand();
                const FVector Rad = Front * FMath::Cos(A) + Side * FMath::Sin(A);
                // Grey casts with the leading right hand; don't read as a two-handed wave.
                const int SourceHand=(!Soot && (Pull || Burst)) ? 1 : (J + Cast) % 2;
                const FVector Hand = (G.bHands ? G.Hand[SourceHand] : G.Location + Side * (J % 2 ? 27 : -27));
                P.Life = Random.FRandRange(Spark ? .44f : .85f, Spark ? 1.15f : 1.55f);
                P.Size = Random.FRandRange(Spark ? 2.4f : 18.f, Spark ? 6.f : 34.f);
                P.Spin = Random.FRandRange(-.7f, .7f);
                P.Angle = Random.FRandRange(-.46f, .46f);
                P.Gravity = Spark ? (Soot ? -20.f : 6.f) : 5.f;
                P.Attract = 0;
                if (Death || Hit)
                {
                    P.Pos = FMath::Lerp(G.Location, Hand, Rand) + Rad * Random.FRandRange(5, 38) +
                            FVector(0, 0, Random.FRandRange(-65, 45));
                    P.Vel = Rad * Random.FRandRange(12, 52) + (Hit ? -Front * 34 : FVector::ZeroVector) +
                            FVector(0, 0, Random.FRandRange(24, 83));
                }
                else if (Pull)
                {
                    P.Goal = Hand;
                    P.Pos = Hand + Rad * Random.FRandRange(34, 80) + FVector(0, 0, Random.FRandRange(-46, 29));
                    P.Vel = Rad.RotateAngleAxis(Soot ? -90 : 90, FVector::UpVector) * Random.FRandRange(24, 58);
                    P.Attract = 4.6f;
                }
                else if (Burst)
                {
                    P.Pos = Hand + Rad * Random.FRandRange(4, 16);
                    P.Vel = Front * Random.FRandRange(53, 146) + Side * Random.FRandRange(-46, 46) +
                            FVector(0, 0, Random.FRandRange(-31, 34));
                    P.Life *= .8f;
                }
                else
                {
                    P.Pos = (Soot ? G.Location + FVector(0, 0, -83) : Hand) + Rad * Random.FRandRange(6, 25);
                    P.Vel = -Front * Random.FRandRange(4, 27) + Rad * Random.FRandRange(4, 15) +
                            FVector(0, 0, Random.FRandRange(9, 37));
                }
            }
            if (!P.Active)
                continue;
            Changed = true;
            P.T += Dt;
            const float U = P.T / P.Life;
            if (U >= 1)
            {
                P.Active = false;
                Batch->UpdateInstanceTransform(J, HiddenTransform, true, false, true);
                continue;
            }
            Alive = true;
            const float Ease = FMath::SmoothStep(0.f, .15f, U) * (1 - FMath::SmoothStep(.42f, 1.f, U));
            if (P.Attract > 0)
            {
                if (!Soot && G.bHands && Pull) P.Goal=G.Hand[1];
                if (!Soot && !Pull) P.Attract*=FMath::Exp(-9.f*Dt);
                P.Vel += ((P.Goal - P.Pos) * P.Attract - P.Vel * .85f) * Dt;
            }
            P.Vel.Z += P.Gravity * Dt;
            P.Pos += Dt * (P.Vel + FVector(FMath::Sin(4 * U + P.Seed) * 7, FMath::Cos(3 * U + P.Seed) * 8, 0));
            const float Size = P.Size * (Spark ? 1 - .3f * U : .8f + .62f * U) / 100.f;
            const FQuat Spin(FVector::UpVector, P.Angle + P.Spin * U);
            Batch->UpdateInstanceTransform(
                J,
                FTransform(Bill.Quaternion() * Spin, P.Pos,
                           FVector(Size * (Spark ? .62f : .74f), Size * (Spark ? 1.3f : 1.78f), 1)),
                true, false, true);
            Batch->SetCustomDataValue(J, 0, Ease, false);
        }
        if (Changed)
            Batch->MarkRenderInstancesDirty();
        if (Batch->IsVisible() != Alive)
            Batch->SetVisibility(Alive);
    }
}

UStaticMeshComponent* UAshAtmosphereVfxComponent::CreatePlane(const FName Name, UMaterialInterface* Material)
{
	AActor* Owner = GetOwner();
	if (!Owner || !PlaneMesh)
	{
		return nullptr;
	}
	UStaticMeshComponent* Plane = NewObject<UStaticMeshComponent>(Owner, Name);
	Plane->SetMobility(EComponentMobility::Movable);
	Plane->SetStaticMesh(PlaneMesh);
	Plane->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Plane->SetGenerateOverlapEvents(false);
	Plane->SetCastShadow(false);
	Plane->SetReceivesDecals(false);
	Plane->SetCanEverAffectNavigation(false);
	Plane->SetMaterial(0, Material);
	Plane->SetupAttachment(this);
	Owner->AddInstanceComponent(Plane);
	Plane->RegisterComponent();
	Plane->SetVisibility(false);
	OwnedPlanes.Add(Plane);
	return Plane;
}

UInstancedStaticMeshComponent* UAshAtmosphereVfxComponent::CreatePlaneInstances(
	const FName Name,
	UMaterialInterface* Material,
	const int32 Count)
{
	AActor* Owner = GetOwner();
	if (!Owner || !PlaneMesh)
	{
		return nullptr;
	}
	UInstancedStaticMeshComponent* Instances = NewObject<UInstancedStaticMeshComponent>(Owner, Name);
	Instances->SetMobility(EComponentMobility::Movable);
	Instances->SetStaticMesh(PlaneMesh);
	Instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Instances->SetGenerateOverlapEvents(false);
	Instances->SetCastShadow(false);
	Instances->SetReceivesDecals(false);
	Instances->SetCanEverAffectNavigation(false);
	Instances->SetMaterial(0, Material);
	Instances->SetupAttachment(this);
	Owner->AddInstanceComponent(Instances);
	Instances->RegisterComponent();
	for (int32 i = 0; i < Count; ++i)
	{
		Instances->AddInstance(HiddenTransform, false);
	}
	Instances->SetVisibility(false);
	return Instances;
}

UMaterialInstanceDynamic* UAshAtmosphereVfxComponent::MakeMaterial(const FName Key, UMaterialInterface* Base)
{
	if (!Base)
	{
		return nullptr;
	}
	UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, this);
	if (Mid)
	{
		MaterialInstances.Add(Key, Mid);
	}
	return Mid;
}

void UAshAtmosphereVfxComponent::AddFlameCards(
	TArray<FAshFlameCard>& Cards,
	const FName MidKey,
	const TArray<FVector>& Bases,
	const TArray<FVector2D>& Sizes,
	const float PhaseBase)
{
	UMaterialInterface* BaseMat=FlameMaterialBase;
    if (MidKey==TEXT("Flame_Hearth"))
    {
        if (auto* Draft=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/ThreePlayable/InteriorFinish/M_AW_DraftFlame.M_AW_DraftFlame"))) BaseMat=Draft;
    }
    UMaterialInstanceDynamic* Mid = MakeMaterial(MidKey, BaseMat);
	for (int32 BaseIndex = 0; BaseIndex < Bases.Num(); ++BaseIndex)
	{
		const FVector2D Size = Sizes.IsValidIndex(BaseIndex) ? Sizes[BaseIndex] : ScaleCm(30.0f, 40.0f);
		for (int32 Axis = 0; Axis < 2; ++Axis)
		{
			const FName Name(*FString::Printf(TEXT("%s_%d_%d"), *MidKey.ToString(), BaseIndex, Axis));
			UStaticMeshComponent* Plane = CreatePlane(Name, Mid ? Mid : FlameMaterialBase);
			if (!Plane)
			{
				continue;
			}
			FAshFlameCard Card;
			Card.Component = Plane;
			Card.Base = Bases[BaseIndex];
			Card.SizeCm = Size;
			Card.Phase = PhaseBase + BaseIndex * 1.7f + Axis * 0.9f;
			Cards.Add(Card);
			Plane->SetWorldLocationAndRotation(
				Card.Base + FVector(0.0f, 0.0f, Size.Y * 0.5f),
				PlaneRotationForCard(Axis));
			Plane->SetWorldScale3D(FVector(Size.X / 100.0f, Size.Y / 100.0f, 1.0f));
		}
	}
}

FRotator UAshAtmosphereVfxComponent::GetCameraBillboardRotation() const
{
	FVector CameraLocation = FVector::ZeroVector;
	FRotator CameraRotation = FRotator::ZeroRotator;
	if (const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		PC->GetPlayerViewPoint(CameraLocation, CameraRotation);
	}
	else
	{
		CameraRotation = FRotator::ZeroRotator;
	}
	(void)CameraLocation;
	
	const FMatrix CameraMatrix = FRotationMatrix(CameraRotation);
	const FVector Right = CameraMatrix.GetUnitAxis(EAxis::Y);
	const FVector Up = CameraMatrix.GetUnitAxis(EAxis::Z);
	return FRotationMatrix::MakeFromXY(Right, -Up).Rotator();
}

FVector UAshAtmosphereVfxComponent::GetFireBase(const EAshFireVfx Fire) const
{
	switch (Fire)
	{
	case FireHearth: return HearthBase;
	case FireWallLamp: return WallLampBase;
	case FireChapel: return ChapelBase;
	case FireSide: return SideBase;
	default: return FVector::ZeroVector;
	}
}

int32 UAshAtmosphereVfxComponent::CountActiveParticles() const
{
    int32 Count=GetShadeParticleCount();
	if (bEnableEmbers)
	{
		for (int32 i = 0; i < Embers.Num(); ++i)
		{
			const int32 Fire = i < 22 ? FireHearth : i < 32 ? FireWallLamp : i < 48 ? FireChapel : FireSide;
			Count += FireCurrent[Fire] > 0.01f ? 1 : 0;
		}
	}
	return Count;
}
