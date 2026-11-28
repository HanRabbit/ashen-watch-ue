#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "AshCheckpoint.h"
#include "AshCharactersPresentationComponent.h"
#include "AshCharactersTypes.h"
#include "AshDay.h"
#include "AshPlayPawn.h"
#include "AshTraversal.h"
#include "Components/SkeletalMeshComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Editor.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Tests/AutomationEditorCommon.h"
#include "UnrealClient.h"

namespace
{
const TCHAR* MotionStageName(const int32 Stage)
{
	static const TCHAR* Names[] = {
		TEXT("idle"),
		TEXT("walk"),
		TEXT("sprint"),
		TEXT("stop"),
		TEXT("strafe"),
		TEXT("back"),
		TEXT("settle"),
		TEXT("turn180"),
		TEXT("walk_after_turn"),
		TEXT("diag_forward_right"),
		TEXT("diag_stop"),
		TEXT("advance"), TEXT("reverse_on_move"), TEXT("reverse_stop"),
	};
	return Names[FMath::Clamp(Stage, 0, UE_ARRAY_COUNT(Names) - 1)];
}

float ReadMeshAxisYaw(const UAshCharactersPresentationComponent& Characters)
{
	if (const USkeletalMeshComponent* Mesh = Characters.GetWatchmanMeshComponent())
	{
		return FRotator::NormalizeAxis(Mesh->GetComponentRotation().Yaw - Characters.GetMeshForwardOffset());
	}
	return 0.0f;
}

constexpr double MotionStageDuration[] = {
	0.65, 1.85, 1.55, 0.65, 1.00, 0.90, 0.55,
	0.90, 1.20, 1.20, 0.65, 0.85, 1.45, 0.65,
};

/**
 * A second, independent real-input replay. It deliberately preserves the
 * existing MotionAndCourt stage prefix so old motion.csv captures remain
 * comparable, then adds an actual 180-degree control turn and diagonal input.
 *
 * W/A/S/D/Shift are delivered through PlayerController::InputKey. The 180
 * turn is a scripted control-rotation input, not a direct Actor, Walker or bone
 * mutation; the actor facing is read back from the Pawn each sample.
 */
class FAshMotionReplay final : public IAutomationLatentCommand
{
public:
	FAshMotionReplay(FAutomationTestBase& InTest, FString InDir, const bool bInCapture, const bool bInFilm)
		: Test(InTest), Dir(MoveTemp(InDir)), bCapture(bInCapture), bFilm(bInFilm)
	{
	}

	~FAshMotionReplay() override
	{
		if (UGameViewportClient* V = ReplayViewport.Get()) V->SetIgnoreInput(bIgnoredBeforeReplay);
		if (APlayerController* PC = ReplayController.Get()) PC->SetIgnoreLookInput(false);
	}

	bool Update() override
	{
		// The old single 180 s wall clock covered editor startup, shader warmup
		// and every capture. That made a slow stage steal time from later stages.
		// Give each stage its own wall-clock budget; the pre-PIE wait remains
		// bounded separately. The frozen input, bone samples and film frames are
		// unchanged.
		const bool bPreStageTimeout = Stage < 0 && FPlatformTime::Seconds() - Started > 90.0;
		const bool bStageTimeout = Stage >= 0 && StageWallStart > 0.0
			&& FPlatformTime::Seconds() - StageWallStart > 45.0;
		if (bPreStageTimeout || bStageTimeout)
		{
			SetInput(0, 0, false);
			Test.AddError(FString::Printf(TEXT("Motion replay timeout at stage %d"), Stage));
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
			// Only injected PlayerController keys and the scripted aim should enter this
			// review. Window focus/desktop mouse motion can otherwise spoil a matched A/B.
			ReplayController = PC;
			PC->SetIgnoreLookInput(true);
			if (UGameViewportClient* V = World->GetGameViewport())
			{
				ReplayViewport = V;
				bIgnoredBeforeReplay = V->IgnoreInput();
				V->SetIgnoreInput(true);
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
				Test.AddError(TEXT("Could not spawn motion witness camera"));
				return true;
			}
			Witness = Camera;
			UCameraComponent* CameraComponent = Camera->GetCameraComponent();
			CameraComponent->bConstrainAspectRatio = true;
			CameraComponent->AspectRatio = 16.0f / 9.0f;
			CameraComponent->FieldOfView = FMath::RadiansToDegrees(
				2.0f * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(55.0f * 0.5f)) * 16.0f / 9.0f));
			PC->SetViewTarget(Camera);
			FilmWarmupFrames = 3;
			FilmStageCaptured = -1;

			SampleStart = Now;
			LastSampleTime = Now;
			LastWorld = Pawn->GetActorLocation();
			SetInput(0, 0, false);
			BeginStage(*PC, *Pawn, *Characters, 0, Now);
			return false;
		}

		ACameraActor* Camera = Witness.Get();
		if (!Camera || !Characters)
		{
			SetInput(0, 0, false);
			Test.AddError(TEXT("Missing motion witness camera or presentation component"));
			return true;
		}

		const FVector WorldLocation = Pawn->GetActorLocation();
		const FVector ActorForward = Pawn->GetActorForwardVector().GetSafeNormal2D();
		const FVector ActorRight = Pawn->GetActorRightVector().GetSafeNormal2D();
		const FVector Delta = WorldLocation - LastWorld;
		const double DeltaTime = FMath::Max(0.0, Now - LastSampleTime);
		const double PathSpeed = DeltaTime > 1.0e-5 ? Delta.Size2D() / 100.0 / DeltaTime : 0.0;
		const double ForwardSpeed = DeltaTime > 1.0e-5
			? FVector::DotProduct(Delta.GetSafeNormal2D(), ActorForward) * Delta.Size2D() / 100.0 / DeltaTime
			: 0.0;
		const double RightSpeed = DeltaTime > 1.0e-5
			? FVector::DotProduct(Delta.GetSafeNormal2D(), ActorRight) * Delta.Size2D() / 100.0 / DeltaTime
			: 0.0;
		const float ForwardDot = Delta.SizeSquared2D() > 1.0e-6
			? FVector::DotProduct(Delta.GetSafeNormal2D(), ActorForward)
			: 0.0f;
		const float YawError = FMath::Abs(FRotator::NormalizeAxis(
			Pawn->GetActorRotation().Yaw - PC->GetControlRotation().Yaw));
		// The scripted 180-degree aim command has one intentional transition
		// frame. Check steady-facing stages, not that transient.
		if (Stage != 7 || Now - StageStart > 0.25)
		{
			MaxActorControlYawError = FMath::Max(MaxActorControlYawError, YawError);
		}

		const Ashen::FWalker& Pose = Pawn->Pose();
		const FString StageName(MotionStageName(Stage));
		const float ActorYaw = Pawn->GetActorRotation().Yaw;
		USkeletalMeshComponent* WatchmanMesh = Characters->GetWatchmanMeshComponent();
		const float MeshWorldYaw = WatchmanMesh ? WatchmanMesh->GetComponentRotation().Yaw : ActorYaw;
		const float MeshAxisYaw = FRotator::NormalizeAxis(MeshWorldYaw - Characters->GetMeshForwardOffset());
		const float MeshAxisStageDelta = FRotator::NormalizeAxis(MeshAxisYaw - StageStartMeshAxisYaw);
		const float MeshAxisToActor = FRotator::NormalizeAxis(MeshAxisYaw - ActorYaw);
		if (Stage == 7)
		{
			FinalTurnMeshAxisError = MeshAxisToActor;
			FinalTurnMeshAxisDelta = MeshAxisStageDelta;
			if (Now - StageStart >= 0.55)
			{
				MaxSteadyTurnMeshError = FMath::Max(MaxSteadyTurnMeshError, FMath::Abs(MeshAxisToActor));
			}
		}
		FVector LeftFoot = FVector::ZeroVector;
		FVector RightFoot = FVector::ZeroVector;
		Characters->GetWatchmanFootWorldLocation(EAshCharactersFoot::Left, LeftFoot);
		Characters->GetWatchmanFootWorldLocation(EAshCharactersFoot::Right, RightFoot);

		TArray<FString> Fields;
		Fields.Reserve(52);
		auto AddInt = [&Fields](const int32 Value) { Fields.Add(FString::FromInt(Value)); };
		auto AddF5 = [&Fields](const double Value) { Fields.Add(FString::Printf(TEXT("%.5f"), Value)); };
		auto AddF4 = [&Fields](const double Value) { Fields.Add(FString::Printf(TEXT("%.4f"), Value)); };
		AddInt(Frame);
		AddF5(Now - SampleStart);
		Fields.Add(StageName);
		AddInt(CmdForward);
		AddInt(CmdStrafe);
		AddInt(CmdSprint ? 1 : 0);
		AddF4(Pose.X);
		AddF4(Pose.Y);
		AddF4(Pose.Z);
		AddInt(static_cast<int32>(Pose.Floor));
		AddF4(WorldLocation.X);
		AddF4(WorldLocation.Y);
		AddF4(WorldLocation.Z);
		AddF4(ActorYaw);
		AddF4(MeshWorldYaw);
		AddF4(MeshAxisYaw);
		AddF4(MeshAxisStageDelta);
		AddF4(MeshAxisToActor);
		AddF4(ActorForward.X);
		AddF4(ActorForward.Y);
		AddF4(ActorRight.X);
		AddF4(ActorRight.Y);
		AddF4(PC->GetControlRotation().Yaw);
		AddF4(Delta.X);
		AddF4(Delta.Y);
		AddF4(Delta.Size2D());
		AddF4(PathSpeed);
		AddF4(ForwardSpeed);
		AddF4(RightSpeed);
		AddF4(ForwardDot);
		AddInt(static_cast<int32>(Characters->GetWatchmanGaitState()));
		AddF4(Characters->GetWatchmanGaitPhase());
		AddF4(Characters->GetWatchmanCadenceHz());
		AddF4(Characters->GetWatchmanStrideMeters());
		AddF4(Characters->GetWatchmanMeasuredSpeed());
		AddInt(Characters->IsWatchmanFootPlanted(EAshCharactersFoot::Left) ? 1 : 0);
		AddInt(Characters->IsWatchmanFootPlanted(EAshCharactersFoot::Right) ? 1 : 0);
		AddInt(Characters->GetFootPlantCount(EAshCharactersFoot::Left));
		AddInt(Characters->GetFootPlantCount(EAshCharactersFoot::Right));
		AddF4(LeftFoot.X);
		AddF4(LeftFoot.Y);
		AddF4(LeftFoot.Z);
		AddF4(RightFoot.X);
		AddF4(RightFoot.Y);
		AddF4(RightFoot.Z);
		AddInt(Characters->UsesWarden()?1:0);
		for (const FName Toe : {FName(TEXT("LeftToeBase")), FName(TEXT("RightToeBase"))})
		{
			const FVector Position = WatchmanMesh && WatchmanMesh->GetBoneIndex(Toe) != INDEX_NONE ? WatchmanMesh->GetSocketLocation(Toe) : FVector::ZeroVector;
			AddF4(Position.X); AddF4(Position.Y); AddF4(Position.Z);
		}
		Csv += FString::Join(Fields, TEXT(","));
		Csv += TEXT("\n");

		StageTravelCm += Delta.Size2D();
		StageForwardCm += FVector::DotProduct(Delta, ActorForward);
		StageRightCm += FVector::DotProduct(Delta, ActorRight);
		LastWorld = WorldLocation;
		LastSampleTime = Now;

		const FVector Eye = WorldLocation + FVector(245.0f, -42.0f, 105.0f);
		const FVector Target = WorldLocation + FVector(0.0f, 0.0f, 95.0f);
		Camera->SetActorLocationAndRotation(Eye, (Target - Eye).Rotation());

		const bool bShotPoseStable = IsPoseStableForFilm(*Characters, Now);
		if (bCapture && bShotPoseStable && CapturedStage != Stage)
		{
			CapturedStage = Stage;
			const FString ShotPath = FString::Printf(TEXT("shots/%02d_"), Stage)
				+ FString(MotionStageName(Stage)) + TEXT(".png");
			if (!Capture(World, ShotPath))
			{
				return true;
			}
		}

		if (bFilm)
		{
			// Film is deliberately action-agnostic after one global warmup. Do
			// not filter turn/stop transition frames; only the authored stills
			// use the stable-pose window above.
			if (FilmWarmupFrames > 0)
			{
				--FilmWarmupFrames;
			}
			else
			{
				const FString FilmPath = FString::Printf(TEXT("film/frames/%04d.png"), FilmFrame);
				if (!Capture(World, FilmPath))
				{
					return true;
				}
				if (FilmStageCaptured != Stage)
				{
					FilmStageCaptured = Stage;
					const FString StagePath = FString::Printf(TEXT("film/stages/%02d_"), Stage)
						+ FString(MotionStageName(Stage)) + TEXT(".png");
					if (!Capture(World, StagePath))
					{
						return true;
					}
				}
				FilmCsv += FString::Printf(
					TEXT("%d,%d,%.5f,%s,%.4f,%.4f\n"),
					FilmFrame,
					Frame,
					Now - SampleStart,
					*StageName,
					PathSpeed,
					MeshAxisYaw);
				++FilmFrame;
			}
		}

		++Frame;
		if (Now - StageStart < MotionStageDuration[Stage])
		{
			return false;
		}

		const double StageSeconds = FMath::Max(0.01, Now - StageStart);
		const double StageAverageSpeed = StageTravelCm / 100.0 / StageSeconds;
		if (Stage == 1)
		{
			WalkAverageSpeed = StageAverageSpeed;
			Test.TestTrue(TEXT("walk input produces forward travel"), StageTravelCm > 140.0 && StageForwardCm > 120.0);
			Test.TestTrue(TEXT("walk settles near authored 1.8 m/s"), StageAverageSpeed > 1.15 && StageAverageSpeed < 2.5);
		}
		else if (Stage == 2)
		{
			SprintAverageSpeed = StageAverageSpeed;
			if (Characters->UsesWarden())
			{
				const float StepsPerMinute = 120.f * Characters->GetWatchmanCadenceHz();
				Test.TestTrue(TEXT("Warden settles to the field-run cadence at full travel speed"), StepsPerMinute > 165.f && StepsPerMinute < 187.f);
			}
			Test.TestTrue(TEXT("walk-to-run transition is faster than walk"), StageAverageSpeed > WalkAverageSpeed * 1.35);
			Test.TestTrue(TEXT("run reaches authored sprint pace"), SprintAverageSpeed > 2.2f);
			Test.TestTrue(TEXT("sprint input advances more than walk over its stage"), StageTravelCm > 250.0);
		}
		else if (Stage == 12 && Characters->UsesWarden())
		{
			Test.TestTrue(TEXT("W straight into S completes a physical half-turn"), FMath::Abs(MeshAxisStageDelta)>174.f && StageForwardCm < -80.0);
		}
		else if (Stage == 3 || Stage == 10 || Stage == 13)
		{
			Test.TestTrue(TEXT("release input decays measured speed"), Characters->GetWatchmanMeasuredSpeed() < 0.35f);
			Test.TestTrue(TEXT("release input returns the presentation to idle"), static_cast<int32>(Characters->GetWatchmanGaitState()) == 0);
		}
		else if (Stage == 4)
		{
			if (Characters->UsesWarden()) Test.TestTrue(TEXT("D turns body toward the right travel vector"), FMath::Abs(FRotator::NormalizeAxis(MeshAxisToActor-90.f))<2.f);
			Test.TestTrue(TEXT("strafe travels right of the actor"), StageRightCm > 100.0);
			Test.TestTrue(TEXT("strafe does not masquerade as forward travel"), FMath::Abs(StageForwardCm) < 35.0);
		}
		else if (Stage == 5)
		{
			if (Characters->UsesWarden()) Test.TestTrue(TEXT("S turns body toward reverse travel"), FMath::Abs(FMath::Abs(MeshAxisToActor)-180.f)<2.f);
			Test.TestTrue(TEXT("back input travels opposite the actor forward"), StageForwardCm < -100.0);
		}
		else if (Stage == 7)
		{
			const float YawDelta = FMath::Abs(FRotator::NormalizeAxis(Pawn->GetActorRotation().Yaw - TurnFromYaw));
			const float MeshYawDelta = FMath::Abs(FinalTurnMeshAxisDelta);
			Test.TestTrue(TEXT("180 turn changes actor facing by about 180 degrees"), YawDelta > 160.0f);
			if (Characters->UsesWarden()) Test.TestTrue(TEXT("Free look preserves planted Warden orientation"), MeshYawDelta<2.f);
			else Test.TestTrue(TEXT("180 turn changes corrected mesh axis by about 180 degrees"), MeshYawDelta > 160.0f);
			Test.TestTrue(TEXT("180 turn reaches a steady mesh-facing tail"), MaxSteadyTurnMeshError < 5.0f);
			Test.TestTrue(TEXT("180 turn final mesh facing is not left wrong"), FMath::Abs(FinalTurnMeshAxisError) < 2.0f);
			Test.TestTrue(TEXT("stationary turn does not translate the actor"), StageTravelCm < 20.0);
		}
		else if (Stage == 8)
		{
			const float ForwardFraction = StageTravelCm > 1.0 ? static_cast<float>(StageForwardCm / StageTravelCm) : 0.0f;
			Test.TestTrue(TEXT("post-turn walk follows the new actor forward axis"), ForwardFraction > 0.85f);
		}
		else if (Stage == 9)
		{
			Test.TestTrue(TEXT("diagonal input has meaningful forward and right travel"), StageForwardCm > 50.0 && StageRightCm > 50.0);
		}

		const int32 NextStage = Stage + 1;
		if (NextStage >= UE_ARRAY_COUNT(MotionStageDuration))
		{
			SetInput(0, 0, false);
			Test.TestTrue(TEXT("actor facing tracks controller facing across replay"), MaxActorControlYawError < 5.0f);
			Test.TestTrue(TEXT("turn mesh steady tail and final facing"), MaxSteadyTurnMeshError < 5.0f && FMath::Abs(FinalTurnMeshAxisError) < 2.0f);
			Test.TestTrue(TEXT("motion replay produced samples"), Frame > 120);
			Test.TestTrue(TEXT("wrote replay CSV"), FFileHelper::SaveStringToFile(
				Csv, *FPaths::Combine(Dir, TEXT("motion_review.csv")),
				FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
			if (bFilm)
			{
				Test.TestTrue(TEXT("wrote film frame index"), FFileHelper::SaveStringToFile(
					FilmCsv, *FPaths::Combine(Dir, TEXT("film/index.csv")),
					FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
			}
			return true;
		}

		BeginStage(*PC, *Pawn, *Characters, NextStage, Now);
		return false;
	}

private:
	FAutomationTestBase& Test;
	FString Dir;
	FString Csv = TEXT(
		"frame,time,stage,cmd_forward,cmd_strafe,cmd_sprint,sim_x_m,sim_y_m,sim_z_m,floor,"
		"world_x_cm,world_y_cm,world_z_cm,actor_yaw_deg,mesh_world_yaw_deg,mesh_axis_yaw_deg,"
		"mesh_axis_yaw_stage_delta_deg,mesh_axis_to_actor_deg,actor_forward_x,actor_forward_y,"
		"actor_right_x,actor_right_y,control_yaw_deg,delta_x_cm,delta_y_cm,delta_cm,path_speed_mps,"
		"forward_speed_mps,right_speed_mps,forward_dot,gait,gait_phase,cadence_hz,stride_m,measured_speed_mps,"
		"left_planted,right_planted,left_plants,right_plants,left_foot_x,left_foot_y,left_foot_z,"
		"right_foot_x,right_foot_y,right_foot_z,travel_facing,left_ball_x,left_ball_y,left_ball_z,right_ball_x,right_ball_y,right_ball_z\n");
	FString FilmCsv = TEXT("film_frame,csv_frame,time,stage,path_speed_mps,mesh_axis_yaw_deg\n");
	TWeakObjectPtr<ACameraActor> Witness;
	TWeakObjectPtr<UGameViewportClient> ReplayViewport;
	TWeakObjectPtr<APlayerController> ReplayController;
	bool bIgnoredBeforeReplay=false;
	int32 Stage = -2;
	int32 Frame = 0;
	int32 CapturedStage = -1;
	int32 FilmStageCaptured = -1;
	int32 FilmWarmupFrames = 3;
	int32 FilmFrame = 0;
	int32 CmdForward = 0;
	int32 CmdStrafe = 0;
	bool CmdSprint = false;
	bool bWDown = false;
	bool bSDown = false;
	bool bADown = false;
	bool bDDown = false;
	bool bShiftDown = false;
	bool bCapture = false;
	bool bFilm = false;
	double Started = FPlatformTime::Seconds();
	double StageStart = 0.0;
	double StageWallStart = 0.0;
	double SampleStart = 0.0;
	double LastSampleTime = 0.0;
	FVector LastWorld = FVector::ZeroVector;
	double StageTravelCm = 0.0;
	double StageForwardCm = 0.0;
	double StageRightCm = 0.0;
	float TurnFromYaw = 0.0f;
	float WalkAverageSpeed = 0.0f;
	float SprintAverageSpeed = 0.0f;
	float MaxActorControlYawError = 0.0f;
	float MaxSteadyTurnMeshError = 0.0f;
	float FinalTurnMeshAxisError = 0.0f;
	float FinalTurnMeshAxisDelta = 0.0f;
	float StageStartMeshAxisYaw = 0.0f;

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

	void SetInput(const int32 Forward, const int32 Strafe, const bool bSprint)
	{
		UWorld* World = GEditor ? GEditor->PlayWorld.Get() : nullptr;
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (!PC)
		{
			return;
		}
		auto SetKey = [&](const FKey& Key, const bool bDesired, bool& bCurrent)
		{
			if (bDesired != bCurrent)
			{
				SendKey(PC, Key, bDesired ? IE_Pressed : IE_Released);
				bCurrent = bDesired;
			}
		};
		SetKey(EKeys::W, Forward > 0, bWDown);
		SetKey(EKeys::S, Forward < 0, bSDown);
		SetKey(EKeys::D, Strafe > 0, bDDown);
		SetKey(EKeys::A, Strafe < 0, bADown);
		SetKey(EKeys::LeftShift, bSprint, bShiftDown);
		CmdForward = Forward;
		CmdStrafe = Strafe;
		CmdSprint = bSprint;
	}

	bool IsPoseStableForFilm(
		const UAshCharactersPresentationComponent& Characters,
		const double Now) const
	{
		const double Age = Now - StageStart;
		const float Speed = Characters.GetWatchmanMeasuredSpeed();
		const EAshCharactersGaitState Gait = Characters.GetWatchmanGaitState();
		if (Stage == 0 || Stage == 3 || Stage == 6 || Stage == 10)
		{
			return Age > 0.20 && Speed < 0.12f && Gait == EAshCharactersGaitState::Idle;
		}
		if (Stage == 7)
		{
			return Age > 0.55 && Speed < 0.15f;
		}
		if (Stage == 1 || Stage == 8)
		{
			return Age > 0.30 && Speed > 0.65f && Gait == EAshCharactersGaitState::Walk;
		}
		if (Stage == 2)
		{
			return Age > 0.30 && Speed > 2.15f && Gait == EAshCharactersGaitState::Sprint;
		}
		if (Stage == 4 || Stage == 5 || Stage == 9)
		{
			return Age > 0.25 && Speed > 0.65f && Gait != EAshCharactersGaitState::Idle;
		}
		return false;
	}

	void BeginStage(
		APlayerController& PC,
		AAshPlayPawn& Pawn,
		UAshCharactersPresentationComponent& Characters,
		const int32 NewStage,
		const double Now)
	{
		Stage = NewStage;
		StageStart = Now;
		StageWallStart = FPlatformTime::Seconds();
		CapturedStage = -1;
		FilmStageCaptured = -1;
		StageStartMeshAxisYaw = ReadMeshAxisYaw(Characters);
		StageTravelCm = 0.0;
		StageForwardCm = 0.0;
		StageRightCm = 0.0;

		switch (Stage)
		{
		case 1: SetInput(1, 0, false); break;
		case 2: SetInput(1, 0, true); break;
		case 3: SetInput(0, 0, false); break;
		case 4: SetInput(0, 1, false); break;
		case 5: SetInput(-1, 0, false); break;
		case 6: SetInput(0, 0, false); break;
		case 7:
			SetInput(0, 0, false);
			TurnFromYaw = Pawn.GetActorRotation().Yaw;
			{
				FRotator Turn = PC.GetControlRotation();
				Turn.Pitch = 0.0f;
				Turn.Yaw = FRotator::NormalizeAxis(Turn.Yaw + 180.0f);
				PC.SetControlRotation(Turn);
			}
			break;
		case 8: SetInput(1, 0, false); break;
		case 9: SetInput(1, 1, false); break;
		case 11: SetInput(1, 0, false); break;
		case 12: SetInput(-1, 0, false); break;
		case 10: case 13: SetInput(0, 0, false); break;
		default: SetInput(0, 0, false); break;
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
			TEXT("Saved motion-review viewport"),
			!Png.IsEmpty() && FFileHelper::SaveArrayToFile(Png, *FPaths::Combine(Dir, RelativePath)));
	}
};
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAshMotionReplayPIE,
	"Ashen.Presentation.MotionReplay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAshMotionReplayPIE::RunTest(const FString&)
{
	FString Dir;
	FString Profile;
	if (!FParse::Value(FCommandLine::Get(), TEXT("AshMotionReplay="), Dir) ||
		!FParse::Param(FCommandLine::Get(), TEXT("AshIsolatedTest")) ||
		!FParse::Value(FCommandLine::Get(), TEXT("AshProfile="), Profile))
	{
		AddInfo(TEXT("Opt-in real-input motion replay; run Tools/motion_review/run_mac.sh"));
		return true;
	}

	IFileManager::Get().MakeDirectory(*FPaths::Combine(Dir, TEXT("shots")), true);
	const bool bFilm = FParse::Param(FCommandLine::Get(), TEXT("AshMotionFilm"));
	if (bFilm)
	{
		IFileManager::Get().MakeDirectory(*FPaths::Combine(Dir, TEXT("film/frames")), true);
		IFileManager::Get().MakeDirectory(*FPaths::Combine(Dir, TEXT("film/stages")), true);
	}
	const FString CheckpointPath = FPaths::Combine(Profile, TEXT("checkpoint.json"));
	if (IFileManager::Get().FileExists(*CheckpointPath))
	{
		AddError(TEXT("Refusing to overwrite an existing motion replay checkpoint"));
		return false;
	}

	Ashen::FDayState State = Ashen::NewDayState();
	State.Phase = Ashen::EDayPhase::Dusk;
	State.HasLantern = true;
	State.BoardRead = true;
	State.Doors.Gatehouse = true;
	State.LanternOn = false;
	State.WindChain = Ashen::NewWindChain(7, true);

	AshCheckpoint::FSession Setup(CheckpointPath);
	if (!TestTrue(
			TEXT("Seeded motion replay checkpoint"),
			Setup.SaveDusk(AshCheckpoint::CaptureDusk(
				State,
				{ -4.0, 0.0, 13.2, Ashen::EFloor::F1 },
				0.0,
				0.0)).bPersisted))
	{
		return false;
	}

	const bool bCapture = FParse::Param(FCommandLine::Get(), TEXT("AshMotionCapture"));
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/Maps/ThreePlayable")));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FAshMotionReplay(*this, Dir, bCapture, bFilm));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif
