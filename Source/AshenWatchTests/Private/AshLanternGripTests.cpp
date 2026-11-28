#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "AshCheckpoint.h"
#include "AshCharactersCameraComponent.h"
#include "AshCharactersPresentationComponent.h"
#include "AshDay.h"
#include "AshPlayPawn.h"
#include "Camera/CameraActor.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "Misc/Char.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Tests/AutomationEditorCommon.h"
#include "UnrealClient.h"

namespace
{
const TCHAR* LanternStageName(const int32 Stage)
{
	static const TCHAR* Names[] = {
		TEXT("on_idle"),
		TEXT("f_off"),
		TEXT("f_on"),
		TEXT("rmb_raised"),
		TEXT("walk_raised"),
		TEXT("rmb_release"),
		TEXT("f_off_final"),
	};
	return Names[FMath::Clamp(Stage - 1, 0, UE_ARRAY_COUNT(Names) - 1)];
}

constexpr double LanternStageDuration[] = {
	0.80, 0.80, 0.90, 1.10, 1.30, 0.75, 0.75,
};

template <typename T>
T* FindComponentStartingWith(AActor* Owner, const TCHAR* Prefix)
{
	if (!Owner)
	{
		return nullptr;
	}
	TArray<T*> Components;
	Owner->GetComponents<T>(Components);
	for (T* Component : Components)
	{
		if (Component && Component->GetName().StartsWith(Prefix, ESearchCase::IgnoreCase))
		{
			return Component;
		}
	}
	return nullptr;
}

FString BoneTokenWithoutExportSuffix(const FString& BoneName)
{
	FString Leaf = BoneName;
	int32 Separator = INDEX_NONE;
	for (const TCHAR Delimiter : {TEXT(':'), TEXT('|'), TEXT('/')})
	{
		int32 Candidate = INDEX_NONE;
		if (Leaf.FindLastChar(Delimiter, Candidate) && Candidate > Separator)
		{
			Separator = Candidate;
		}
	}
	if (Separator != INDEX_NONE)
	{
		Leaf = Leaf.Mid(Separator + 1);
	}
	if (Leaf.StartsWith(TEXT("mixamorig_"), ESearchCase::IgnoreCase))
	{
		Leaf.RightChopInline(10);
	}

	// The Hunter export appends stable numeric suffixes such as _035 and _044.
	// Strip only an all-digit suffix; names such as R_Hand remain unchanged.
	int32 Underscore = INDEX_NONE;
	if (Leaf.FindLastChar(TEXT('_'), Underscore) && Underscore > 0 && Underscore + 1 < Leaf.Len())
	{
		bool bDigitSuffix = true;
		for (int32 Index = Underscore + 1; Index < Leaf.Len(); ++Index)
		{
			if (!FChar::IsDigit(Leaf[Index]))
			{
				bDigitSuffix = false;
				break;
			}
		}
		if (bDigitSuffix)
		{
			Leaf = Leaf.Left(Underscore);
		}
	}
	return Leaf;
}

FName FindBoneToken(USkeletalMeshComponent* Mesh, const TCHAR* Token)
{
	if (!Mesh)
	{
		return NAME_None;
	}
	for (int32 BoneIndex = 0; BoneIndex < Mesh->GetNumBones(); ++BoneIndex)
	{
		const FName BoneName = Mesh->GetBoneName(BoneIndex);
		if (BoneTokenWithoutExportSuffix(BoneName.ToString()).Equals(Token, ESearchCase::IgnoreCase))
		{
			return BoneName;
		}
	}
	return NAME_None;
}

FName FindWatchmanRightHandWristBone(USkeletalMeshComponent* Mesh)
{
	FName Bone = FindBoneToken(Mesh, TEXT("RightHand"));
	if (Bone.IsNone())
	{
		Bone = FindBoneToken(Mesh, TEXT("handR"));
	}
	if (Bone.IsNone())
	{
		Bone = FindBoneToken(Mesh, TEXT("R_Hand"));
	}
	return Bone;
}

FName FindWatchmanShoulderBone(USkeletalMeshComponent* Mesh)
{
	FName Bone = FindBoneToken(Mesh, TEXT("RightArm"));
	if (Bone.IsNone())
	{
		Bone = FindBoneToken(Mesh, TEXT("UpperArm_R"));
	}
	return Bone;
}

FName FindWatchmanForearmBone(USkeletalMeshComponent* Mesh)
{
	FName Bone = FindBoneToken(Mesh, TEXT("RightForeArm"));
	if (Bone.IsNone())
	{
		Bone = FindBoneToken(Mesh, TEXT("LowerArm_R"));
	}
	return Bone;
}

bool GetLanternHandleWorld(UStaticMeshComponent* LanternMesh, FVector& OutWorld)
{
	if (!LanternMesh || !LanternMesh->GetStaticMesh())
	{
		return false;
	}
	const UStaticMesh* Lamp = LanternMesh->GetStaticMesh();
	FVector HandleLocal;
	if (Lamp->GetName().Contains(TEXT("WatchLantern"), ESearchCase::IgnoreCase))
	{
		// Authored high-poly SM_WatchLantern top-band grip, in the static mesh's
		// local centimetres. Transform it directly; do not call the runtime's
		// placement/attachment helper for this measurement.
		HandleLocal = FVector(-0.233876f, 1.160058f, 94.484298f);
	}
	else
	{
		// Legacy pickup mesh: retain its bounds-derived top handle for a fair
		// old-project comparison.
		const FBox Bounds = Lamp->GetBoundingBox();
		HandleLocal = FVector(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Max.Z);
	}
	OutWorld = LanternMesh->GetComponentTransform().TransformPosition(HandleLocal);
	return true;
}

/**
 * Narrow real-input lantern fixture.
 *
 * The checkpoint is the only state setup. The test then sends the normal
 * RightMouseButton hold/release, F, and W keys through PlayerController. It
 * reads the real skeletal RightHand wrist and RightHandMiddle1 bones, the
 * WatchmanLantern mesh handle, the actual HeldLantern light, and the actual
 * Day lantern state back out.
 * No bone, Actor transform, light, or animation is injected after PIE starts.
 */
class FAshLanternGripReview final : public IAutomationLatentCommand
{
public:
	FAshLanternGripReview(FAutomationTestBase& InTest, FString InDir)
		: Test(InTest), Dir(MoveTemp(InDir))
	{
	}

	bool Update() override
	{
		if (FPlatformTime::Seconds() - Started > 180.0)
		{
			ReleaseAll();
			Test.AddError(FString::Printf(TEXT("Lantern grip review timeout at stage %d"), Stage));
			return true;
		}

		UWorld* World = GEditor ? GEditor->PlayWorld.Get() : nullptr;
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		AAshPlayPawn* Pawn = PC ? Cast<AAshPlayPawn>(PC->GetPawn()) : nullptr;
		if (!PC || !Pawn)
		{
			return false;
		}
		auto* Characters = Pawn->FindComponentByClass<UAshCharactersPresentationComponent>();
		const double Now = World->GetTimeSeconds();

		if (Stage == -2)
		{
			if (Now < 1.0)
			{
				return false;
			}
			SendKey(PC, EKeys::Enter, IE_Pressed);
			Stage = -1;
			return false;
		}

		if (Stage == -1)
		{
			if (Pawn->MenuOpen() || !Characters)
			{
				return false;
			}
			SendKey(PC, EKeys::Enter, IE_Released);
			PC->SetControlRotation(FRotator(0.0f, -90.0f, 0.0f));
			if (PC->GetHUD())
			{
				PC->GetHUD()->bShowHUD = false;
			}
			ACameraActor* Camera = World->SpawnActor<ACameraActor>();
			if (!Camera)
			{
				Test.AddError(TEXT("Could not spawn lantern witness camera"));
				return true;
			}
			Witness = Camera;
			UCameraComponent* CameraComponent = Camera->GetCameraComponent();
			CameraComponent->bConstrainAspectRatio = true;
			CameraComponent->AspectRatio = 16.0f / 9.0f;
			CameraComponent->FieldOfView = 50.0f;
			PC->SetViewTarget(Camera);
			SampleStart = Now;
			LastSampleTime = Now;
			LastWorld = Pawn->GetActorLocation();
			Stage = 0;
			StageStart = Now;
			return false;
		}

		ACameraActor* Camera = Witness.Get();
		USkeletalMeshComponent* WatchmanMesh = Characters ? Characters->GetWatchmanMeshComponent() : nullptr;
		UStaticMeshComponent* LanternMesh = FindComponentStartingWith<UStaticMeshComponent>(Pawn, TEXT("WatchmanLantern"));
		UPointLightComponent* HeldLight = FindComponentStartingWith<UPointLightComponent>(Pawn, TEXT("HeldLantern"));
		UPointLightComponent* CharacterLight = FindComponentStartingWith<UPointLightComponent>(Pawn, TEXT("WatchmanLanternLight"));

		if (!Camera || !Characters || !WatchmanMesh)
		{
			Test.AddError(TEXT("Missing lantern review camera or watchman skeletal mesh"));
			return true;
		}

		const FName RightHandBone = FindWatchmanRightHandWristBone(WatchmanMesh);
		const FName RightHandMiddleBone = FindBoneToken(WatchmanMesh, TEXT("RightHandMiddle1"));
		const FName ShoulderBone = FindWatchmanShoulderBone(WatchmanMesh);
		const FName ForearmBone = FindWatchmanForearmBone(WatchmanMesh);
		FVector WristWorld = FVector::ZeroVector;
		FVector MiddleWorld = FVector::ZeroVector;
		FVector GripWorld = FVector::ZeroVector;
		FVector HandleWorld = FVector::ZeroVector;
		FVector ShoulderWorld = FVector::ZeroVector;
		FVector ForearmWorld = FVector::ZeroVector;
		const bool bHandReady = !RightHandBone.IsNone();
		const bool bMiddleReady = !RightHandMiddleBone.IsNone();
		const bool bShoulderReady = !ShoulderBone.IsNone();
		const bool bForearmReady = !ForearmBone.IsNone();
		const bool bHandleReady = GetLanternHandleWorld(LanternMesh, HandleWorld);
		if (bHandReady)
		{
			WristWorld = WatchmanMesh->GetBoneLocation(RightHandBone);
			GripWorld = WristWorld - FVector(0.0f, 0.0f, 1.0f);
		}
		if (bMiddleReady)
		{
			MiddleWorld = WatchmanMesh->GetBoneLocation(RightHandMiddleBone);
		}
		if (bHandReady && bMiddleReady)
		{
			// Real palm/grip point: 75% from the wrist toward the first middle
			// phalanx, then 1 cm down. Do not use the wrist bone center as the grip.
			GripWorld = FMath::Lerp(WristWorld, MiddleWorld, 0.75f) - FVector(0.0f, 0.0f, 1.0f);
		}
		if (bShoulderReady)
		{
			ShoulderWorld = WatchmanMesh->GetBoneLocation(ShoulderBone);
		}
		if (bForearmReady)
		{
			ForearmWorld = WatchmanMesh->GetBoneLocation(ForearmBone);
		}

		if (Stage == 0)
		{
			const bool bReady = bHandReady && bHandleReady && LanternMesh && HeldLight
				&& Characters->GetOverShoulderCamera() && Pawn->DayState().HasLantern;
			if (!bReady)
			{
				return false;
			}
			if (Now - StageStart < 0.35)
			{
				return false;
			}
			BeginStage(PC, 1, Now);
			return false;
		}

		if (!bHandReady || !bHandleReady || !LanternMesh || !HeldLight)
		{
			if (Now - StageStart > 5.0)
			{
				Test.AddError(TEXT("Lantern/right-hand components did not resolve"));
				ReleaseAll();
				return true;
			}
			return false;
		}

		if (Now - StageStart > .25 && LanternMesh->IsVisible())
        {
            const bool bEmitting=Pawn->DayState().LanternOn && Pawn->DayState().LanternOil>0.;
            Test.TestTrue(TEXT("Lit cage is not a shadow stencil; extinguished cage casts again"), bool(LanternMesh->CastShadow)!=bEmitting);
            Test.TestTrue(TEXT("Diffuse wick still casts shadows from the world and the carrier"), HeldLight->CastShadows && WatchmanMesh->CastShadow && HeldLight->SourceRadius>0.f && HeldLight->SourceLength==0.f);
        }
        // Keep the witness camera on the computed palm/grip point. The target is
		// the midpoint between that point and the actual top handle, not a
		// hand-authored actor offset.
		const FVector GripMid = (GripWorld + HandleWorld) * 0.5f;
		const FVector ActorForward = Pawn->GetActorForwardVector().GetSafeNormal2D();
		const FVector ActorRight = Pawn->GetActorRightVector().GetSafeNormal2D();
		FVector Look = GripMid;
		FVector Eye = GripMid + ActorRight * 165.0f - ActorForward * 170.0f + FVector(0.0f, 0.0f, 55.0f);
		if (Pawn->DayState().LanternRaised && FParse::Param(FCommandLine::Get(), TEXT("AshLanternFront")))
		{
			// Broad front three-quarter: keep the entire hood opening AND the approaching flame in shot.
			const FRotator Facing(0.f,WatchmanMesh->GetComponentRotation().Yaw-Characters->GetMeshForwardOffset(),0.f);
			Look=Pawn->GetActorLocation()+Facing.RotateVector(FVector(4.,10.,140.));
			Eye=Look+Facing.RotateVector(FVector(158.,70.,12.));
		}
		Camera->SetActorLocationAndRotation(Eye, (Look - Eye).Rotation());
		UCameraComponent* CameraComponent = Camera->GetCameraComponent();
		if (const auto* OverShoulder = Characters->GetOverShoulderCamera())
		{
			CameraComponent->PostProcessSettings = OverShoulder->PostProcessSettings;
		}

		const double DeltaTime = FMath::Max(0.0, Now - LastSampleTime);
		const FVector WorldLocation = Pawn->GetActorLocation();
		const FVector Delta = WorldLocation - LastWorld;
		const double PathSpeed = DeltaTime > 1.0e-5 ? Delta.Size2D() / 100.0 / DeltaTime : 0.0;
		const Ashen::FDayState& Day = Pawn->DayState();
		const float WristToHandleGapCm = FVector::Dist(WristWorld, HandleWorld);
		const float GripGapCm = FVector::Dist(GripWorld, HandleWorld);
		const float GripHeightCm = GripWorld.Z - WorldLocation.Z;
		const float WristHeightCm = WristWorld.Z - WorldLocation.Z;
		const float ShoulderHeightCm = ShoulderWorld.Z - WorldLocation.Z;
		const float HeldIntensity = HeldLight ? HeldLight->Intensity : 0.0f;
		const float CharacterIntensity = CharacterLight ? CharacterLight->Intensity : 0.0f;
		const bool bHeldVisible = HeldLight && HeldLight->IsVisible();
		const bool bCharacterVisible = CharacterLight && CharacterLight->IsVisible();

		HandSeen |= bHandReady;
		MiddleSeen |= bMiddleReady;
		ShoulderSeen |= bShoulderReady;
		ForearmSeen |= bForearmReady;
		HandleSeen |= bHandleReady;
		MeshSeen |= LanternMesh && LanternMesh->IsVisible();
		HeldLightSeen |= bHeldVisible;

		TArray<FString> Fields;
		auto AddInt = [&Fields](const int32 Value) { Fields.Add(FString::FromInt(Value)); };
		auto AddF4 = [&Fields](const double Value) { Fields.Add(FString::Printf(TEXT("%.4f"), Value)); };
		auto AddString = [&Fields](const FString& Value) { Fields.Add(Value); };
		AddInt(Frame);
		AddF4(Now - SampleStart);
		AddString(LanternStageName(Stage));
		AddInt(PC->IsInputKeyDown(EKeys::W) ? 1 : 0);
		AddInt(PC->IsInputKeyDown(EKeys::RightMouseButton) ? 1 : 0);
		AddInt(FToggleCount);
		AddInt(Day.HasLantern ? 1 : 0);
		AddInt(Day.LanternOn ? 1 : 0);
		AddInt(Day.LanternRaised ? 1 : 0);
		AddF4(Day.LanternOil);
		AddString(RightHandBone.ToString());
		AddString(RightHandMiddleBone.ToString());
		AddString(bMiddleReady ? TEXT("wristmiddle1_lerp_0.75_minus_1cm_z") : TEXT("wrist_fallback_minus_1cm_z"));
		AddF4(WristWorld.X);
		AddF4(WristWorld.Y);
		AddF4(WristWorld.Z);
		AddF4(WristToHandleGapCm);
		AddF4(GripWorld.X);
		AddF4(GripWorld.Y);
		AddF4(GripWorld.Z);
		AddF4(GripGapCm);
		AddF4(GripHeightCm);
		AddF4(HandleWorld.X);
		AddF4(HandleWorld.Y);
		AddF4(HandleWorld.Z);
		AddInt(LanternMesh && LanternMesh->IsVisible() ? 1 : 0);
		AddInt(bHeldVisible ? 1 : 0);
		AddF4(HeldIntensity);
		AddF4(HeldLight ? HeldLight->AttenuationRadius : 0.0f);
		AddInt(bCharacterVisible ? 1 : 0);
		AddF4(CharacterIntensity);
		AddF4(WorldLocation.X);
		AddF4(WorldLocation.Y);
		AddF4(WorldLocation.Z);
		AddInt(static_cast<int32>(Characters->GetWatchmanGaitState()));
		AddF4(PathSpeed);
		AddString(ShoulderBone.ToString());
		AddF4(ShoulderWorld.X);
		AddF4(ShoulderWorld.Y);
		AddF4(ShoulderWorld.Z);
		AddF4(ShoulderHeightCm);
		AddF4(WristHeightCm);
		AddString(ForearmBone.ToString());
		AddF4(ForearmWorld.X);
		AddF4(ForearmWorld.Y);
		AddF4(ForearmWorld.Z);
		Csv += FString::Join(Fields, TEXT(","));
		Csv += TEXT("\n");
		++Frame;

		LastWorld = WorldLocation;
		LastSampleTime = Now;

		if (Now - StageStart < LanternStageDuration[Stage - 1])
		{
			return false;
		}

		const FString StillName = FString::Printf(
			TEXT("stills/%02d_%s.png"), Stage, LanternStageName(Stage));
		if (!Capture(World, StillName))
		{
			ReleaseAll();
			return true;
		}

		if (Stage == 1)
		{
			Test.TestTrue(TEXT("checkpoint restores a lit held lantern"), bHeldVisible && Day.LanternOn);
			OilAtOn = Day.LanternOil;
		}
		else if (Stage == 2)
		{
			Test.TestTrue(TEXT("F turns the actual held light off"), !bHeldVisible && !Day.LanternOn);
			SawOff = !bHeldVisible && !Day.LanternOn;
		}
		else if (Stage == 3)
		{
			Test.TestTrue(TEXT("F relights the actual held light"), bHeldVisible && Day.LanternOn);
			SawOnAndOff = SawOff && bHeldVisible && Day.LanternOn;
			OilBeforeRaise = Day.LanternOil;
		}
		else if (Stage == 4)
		{
			Test.TestTrue(TEXT("RMB hold raises the lantern"), Day.LanternRaised && bHeldVisible);
			OilDuringRaise = Day.LanternOil;
		}
		else if (Stage == 5)
		{
			Test.TestTrue(TEXT("W moves while RMB remains held"), (WorldLocation - WalkStart).Size2D() > 80.0);
			Test.TestTrue(TEXT("raised state persists while walking"), Day.LanternRaised && bHeldVisible);
			OilAfterWalk = Day.LanternOil;
		}
		else if (Stage == 6)
		{
			Test.TestTrue(TEXT("RMB release lowers the lantern"), !Day.LanternRaised);
			Test.TestTrue(TEXT("releasing RMB keeps the lit lantern visible"), bHeldVisible && Day.LanternOn);
		}
		else if (Stage == 7)
		{
			Test.TestTrue(TEXT("F turns the held lantern off at the end"), !bHeldVisible && !Day.LanternOn);
		}

		if (Stage == 7)
		{
			ReleaseAll();
			const bool bCsvSaved = FFileHelper::SaveStringToFile(
				Csv,
				*FPaths::Combine(Dir, TEXT("lantern_review.csv")),
				FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
			Test.TestTrue(TEXT("wrote lantern review CSV"), bCsvSaved);
			Test.TestTrue(TEXT("read the real right-hand wrist bone"), HandSeen);
			Test.TestTrue(TEXT("read the real RightHandMiddle1 bone"), MiddleSeen);
			Test.TestTrue(TEXT("read the real shoulder carry bone"), ShoulderSeen);
			Test.TestTrue(TEXT("read the real RightForeArm bone"), ForearmSeen);
			Test.TestTrue(TEXT("read the real WatchmanLantern handle"), HandleSeen);
			Test.TestTrue(TEXT("read the actual HeldLantern light"), HeldLightSeen);
			Test.TestTrue(TEXT("observed the actual lantern mesh during the fixture"), MeshSeen);
			Test.TestTrue(TEXT("F switched the actual held light off and back on"), SawOnAndOff);
			Test.TestTrue(TEXT("lit checkpoint retained oil"), OilAtOn > 0.0);
			Test.TestTrue(TEXT("raised hold consumed oil"), OilDuringRaise <= OilBeforeRaise && OilAfterWalk < OilDuringRaise);
			return true;
		}

		BeginStage(PC, Stage + 1, Now);
		return false;
	}

private:
	FAutomationTestBase& Test;
	FString Dir;
	FString Csv = TEXT(
		"frame,time,stage,w_down,rmb_down,f_toggle_count,day_has_lantern,day_lantern_on,"
		"day_lantern_raised,lantern_oil,wrist_bone,middle_bone,grip_mode,wrist_x_cm,wrist_y_cm,"
		"wrist_z_cm,wrist_to_handle_gap_cm,grip_x_cm,grip_y_cm,grip_z_cm,grip_gap_cm,grip_height_cm,"
		"handle_x_cm,handle_y_cm,handle_z_cm,lantern_mesh_visible,"
		"held_light_visible,held_light_intensity,held_light_radius_cm,character_light_visible,"
		"character_light_intensity,world_x_cm,world_y_cm,world_z_cm,gait,path_speed_mps,"
		"shoulder_bone,shoulder_x_cm,shoulder_y_cm,shoulder_z_cm,shoulder_height_cm,wrist_height_cm,"
		"forearm_bone,forearm_x_cm,forearm_y_cm,forearm_z_cm\n");
	TWeakObjectPtr<ACameraActor> Witness;
	int32 Stage = -2;
	int32 Frame = 0;
	int32 FToggleCount = 0;
	bool bWHeld = false;
	bool bRMBHeld = false;
	bool HandSeen = false;
	bool MiddleSeen = false;
	bool ShoulderSeen = false;
	bool ForearmSeen = false;
	bool HandleSeen = false;
	bool MeshSeen = false;
	bool HeldLightSeen = false;
	bool SawOff = false;
	bool SawOnAndOff = false;
	double Started = FPlatformTime::Seconds();
	double StageStart = 0.0;
	double SampleStart = 0.0;
	double LastSampleTime = 0.0;
	double OilAtOn = 0.0;
	double OilBeforeRaise = 0.0;
	double OilDuringRaise = 0.0;
	double OilAfterWalk = 0.0;
	FVector LastWorld = FVector::ZeroVector;
	FVector WalkStart = FVector::ZeroVector;

	void SendKey(APlayerController* PC, const FKey& Key, const EInputEvent Event)
	{
		if (PC)
		{
			PC->InputKey(FInputKeyEventArgs(
				nullptr,
				FInputDeviceId::CreateFromInternalId(0),
				Key,
				Event,
				FPlatformTime::Cycles64()));
		}
	}

	void SetHeldKey(APlayerController* PC, const FKey& Key, bool& bCurrent, const bool bDesired)
	{
		if (bCurrent != bDesired)
		{
			SendKey(PC, Key, bDesired ? IE_Pressed : IE_Released);
			bCurrent = bDesired;
		}
	}

	void ToggleLantern(APlayerController* PC)
	{
		SendKey(PC, EKeys::F, IE_Pressed);
		SendKey(PC, EKeys::F, IE_Released);
		++FToggleCount;
	}

	void ReleaseAll()
	{
		UWorld* World = GEditor ? GEditor->PlayWorld.Get() : nullptr;
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		SetHeldKey(PC, EKeys::W, bWHeld, false);
		SetHeldKey(PC, EKeys::RightMouseButton, bRMBHeld, false);
	}

	void BeginStage(APlayerController* PC, const int32 NewStage, const double Now)
	{
		Stage = NewStage;
		StageStart = Now;
		switch (Stage)
		{
		case 2:
			ToggleLantern(PC);
			break;
		case 3:
			ToggleLantern(PC);
			break;
		case 4:
			SetHeldKey(PC, EKeys::RightMouseButton, bRMBHeld, true);
			break;
		case 5:
			WalkStart = PC && PC->GetPawn() ? PC->GetPawn()->GetActorLocation() : FVector::ZeroVector;
			SetHeldKey(PC, EKeys::W, bWHeld, true);
			break;
		case 6:
			SetHeldKey(PC, EKeys::W, bWHeld, false);
			SetHeldKey(PC, EKeys::RightMouseButton, bRMBHeld, false);
			break;
		case 7:
			ToggleLantern(PC);
			break;
		default:
			break;
		}
	}

	bool Capture(UWorld* World, const FString& RelativePath)
	{
		UGameViewportClient* Client = World ? World->GetGameViewport() : nullptr;
		FViewport* Viewport = Client ? Client->Viewport : nullptr;
		TArray<FColor> Pixels;
		TArray64<uint8> Png;
		if (Viewport && Viewport->ReadPixels(Pixels))
		{
			const FIntPoint Size = Viewport->GetSizeXY();
			for (FColor& Pixel : Pixels)
			{
				Pixel.A = 255;
			}
			FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, Png);
		}
		return Test.TestTrue(
			TEXT("Saved lantern review still"),
				!Png.IsEmpty() && FFileHelper::SaveArrayToFile(Png, *FPaths::Combine(Dir, RelativePath)));
	}
};
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshLanternGripPIE,
	"Ashen.Presentation.LanternGrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshLanternGripPIE::RunTest(const FString&)
{
	FString Dir;
	FString Profile;
	if (!FParse::Value(FCommandLine::Get(), TEXT("AshLanternReview="), Dir) ||
		!FParse::Param(FCommandLine::Get(), TEXT("AshIsolatedTest")) ||
		!FParse::Value(FCommandLine::Get(), TEXT("AshProfile="), Profile))
	{
		AddInfo(TEXT("Opt-in real-input lantern grip review; run Tools/lantern_review/run_baseline_mac.sh"));
		return true;
	}

	IFileManager::Get().MakeDirectory(*FPaths::Combine(Dir, TEXT("stills")), true);
	IFileManager::Get().MakeDirectory(*Profile, true);
	const FString CheckpointPath = FPaths::Combine(Profile, TEXT("checkpoint.json"));
	if (IFileManager::Get().FileExists(*CheckpointPath))
	{
		AddError(TEXT("Refusing to overwrite an existing lantern review checkpoint"));
		return false;
	}

	Ashen::FDayState State = Ashen::NewDayState();
	State.Phase = Ashen::EDayPhase::Dusk;
	State.HasLantern = true;
	State.LanternOn = true;
	State.LanternRaised = false;
	State.LanternOil = 100.0;
	State.BoardRead = true;
	State.Doors.Gatehouse = true;
	State.WindChain = Ashen::NewWindChain(7, true);

	AshCheckpoint::FSession Setup(CheckpointPath);
	if (!TestTrue(
			TEXT("Seeded temporary lit-lantern checkpoint"),
			Setup.SaveDusk(AshCheckpoint::CaptureDusk(
				State,
				{-.35, 0.0, 4.5, Ashen::EFloor::F1},
				0.0,
				0.0)).bPersisted))
	{
		return false;
	}

	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/Maps/ThreePlayable")));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FAshLanternGripReview(*this, Dir));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif
