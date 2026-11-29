#pragma once

#include "CoreMinimal.h"
#include "AshDay.h"
#include "AshTraversal.h"
#include "AshCharactersTypes.generated.h"

/** Which original watchman presentation asset to use. Hunter is the default Web build. */
UENUM(BlueprintType)
enum class EAshCharactersWatchmanModel : uint8
{
    OriginalHunter UMETA(DisplayName = "Original Hunter"),
    TripoWatchkeeper UMETA(DisplayName = "Tripo Watchkeeper (optional)"),
    HyperWarden UMETA(DisplayName = "Night Watchman (Hyper3D)"),
};

UENUM(BlueprintType)
enum class EAshCharactersFloor : uint8
{
    B1 = 0,
    F1 = 1,
    F2 = 2,
};

UENUM(BlueprintType)
enum class EAshCharactersFoot : uint8
{
    Left = 0,
    Right = 1,
};

UENUM(BlueprintType)
enum class EAshCharactersGaitState : uint8
{
    Idle = 0,
    Walk,
    Jog,
    Sprint,
};

UENUM(BlueprintType)
enum class EAshGhostKind : uint8
{
    Grey = 0,
    Wraith = 1,
};

/** Mirrors the public presentation states in src/sim/state.ts. */
UENUM(BlueprintType)
enum class EAshGhostMode : uint8
{
    Idle = 0,
    Patrol,
    Investigate,
    Alert,
    Chase,
    Windup,
    Recover,
    Recoil,
    Flee,
    Bang,
    Dissolve,
    Gone,
};

/**
 * Render-facing walk snapshot. Coordinates are original Three.js simulation metres:
 * X east, Y up, Z north. All angles are radians. ViewPitch is positive up, matching
 * UE control rotation; the camera component converts it to the original camera math.
 */
USTRUCT(BlueprintType)
struct ASHENWATCH_API FAshCharactersWalkState
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Walk")
    FVector LocationMeters = FVector(0.0, 0.0, -5.5);

    /** Movement/body heading. Zero faces simulation +Z (north). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Walk")
    float FacingYawRadians = 0.0f;

    /** Camera yaw in the same simulation convention. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Walk")
    float ViewYawRadians = 0.0f;

    /** Positive looks up (UE convention). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Walk")
    float ViewPitchRadians = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Walk")
    float ForwardInput = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Walk")
    float StrafeInput = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Walk")
    float SpeedMetersPerSecond = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Walk")
    bool bSprint = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Walk")
    bool bMoving = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Walk")
    EAshCharactersFloor Floor = EAshCharactersFloor::F1;
};

/** Presentation-only projection of Ashen::FDayState; no simulation state is owned here. */
USTRUCT(BlueprintType)
struct ASHENWATCH_API FAshCharactersDayObservation
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day")
    uint8 Phase = 1;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day")
    bool bUiPaused = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day")
    bool bHasLantern = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day")
    bool bLanternOn = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day")
    bool bLanternRaised = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day")
    float LanternOil = 60.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day")
    float Health = 100.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day")
    float Cold = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day")
    bool bGatehouseDoorOpen = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day")
    bool bGateDoorOpen = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Day")
    bool bChapelFrontDoorOpen = false;

};

/** Project the pure Ashen simulation state without retaining a reference to it. */
ASHENWATCH_API FAshCharactersDayObservation AshCharactersDayFromState(const Ashen::FDayState& Day);

/** Everything the performance needs to know about one ghost. */
USTRUCT(BlueprintType)
struct ASHENWATCH_API FAshGhostObservation
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ghost")
    EAshGhostKind Kind = EAshGhostKind::Grey;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ghost")
    EAshGhostMode Mode = EAshGhostMode::Idle;

    /** Foot position in simulation metres. Y is the ghost's continuous floor height. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ghost")
    FVector LocationMeters = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ghost")
    float YawRadians = 0.0f;

    /** Time spent in the current mode. Used for windup/recover/bang beats. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ghost")
    float ModeSeconds = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ghost")
    float WarningSeconds=1.2f;

    /** Actual no-reattack window, not the duration of a pose. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ghost")
    float RecoverySeconds=1.6f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ghost")
    bool bWaitingForAttack=false;

    /** 1 opaque, 0 gone. Dissolve keeps the mesh alive until this reaches zero. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ghost")
    float Opacity = 1.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ghost")
    bool bVisible = true;
};

inline EAshCharactersFloor AshCharactersFloorFromSim(const Ashen::EFloor Floor)
{
    switch (Floor)
    {
    case Ashen::EFloor::B1: return EAshCharactersFloor::B1;
    case Ashen::EFloor::F2: return EAshCharactersFloor::F2;
    case Ashen::EFloor::F1:
    default: return EAshCharactersFloor::F1;
    }
}

inline Ashen::EFloor AshCharactersFloorToSim(const EAshCharactersFloor Floor)
{
    switch (Floor)
    {
    case EAshCharactersFloor::B1: return Ashen::EFloor::B1;
    case EAshCharactersFloor::F2: return Ashen::EFloor::F2;
    case EAshCharactersFloor::F1:
    default: return Ashen::EFloor::F1;
    }
}

/** Original world mapping: Three (x,y,z) metres -> UE (100x,-100z,100y) centimetres. */
inline FVector AshCharactersSimToWorld(const FVector& Meters)
{
    return FVector(Meters.X * 100.0, -Meters.Z * 100.0, Meters.Y * 100.0);
}

/** Zero yaw faces simulation +Z, which is UE -Y. The actor's local +X is visual forward. */
inline FRotator AshCharactersYawToWorld(const float YawRadians)
{
    return FRotator(0.0f, FMath::RadiansToDegrees(YawRadians) - 90.0f, 0.0f);
}
