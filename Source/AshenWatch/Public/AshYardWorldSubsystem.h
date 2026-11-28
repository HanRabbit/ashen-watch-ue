#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Subsystems/WorldSubsystem.h"
#include "AshYardWorldSubsystem.generated.h"

class AAshYardDetails;
class UObject;

/**
 * Runtime-only assembly hook. On /Game/Maps/ThreePlayable (including PIE) it
 * spawns one transient AAshYardDetails when the map does not already contain
 * one. It never saves or modifies the level package.
 */
UCLASS()
class ASHENWATCH_API UAshYardWorldSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	UFUNCTION(BlueprintPure, Category = "Ash Yard")
	AAshYardDetails* GetYardDetails() const { return YardDetails.Get(); }

private:
	TWeakObjectPtr<AAshYardDetails> YardDetails;
};

/** Blueprint bridge for audio/footstep owners that do not hold the actor. */
UCLASS()
class ASHENWATCH_API UAshYardFunctionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category = "Ash Yard", meta = (WorldContext = "WorldContextObject"))
	static AAshYardDetails* GetAshYardDetails(const UObject* WorldContextObject);

	/** Direct sound hook: true only on exposed 1F yard mud. */
	UFUNCTION(BlueprintPure, Category = "Ash Yard|Surface", meta = (WorldContext = "WorldContextObject"))
	static bool IsAshYardMud(const UObject* WorldContextObject, FVector WorldLocation);
};
