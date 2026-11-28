#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "AshAtmosphereTypes.h"
#include "AshAtmosphereWorldSubsystem.generated.h"

class AAshAtmosphereDirector;
class UObject;

/**
 * Runtime-only convenience hook. On /Game/Maps/ThreePlayable (including PIE),
 * it spawns one AAshAtmosphereDirector if the map does not already contain one.
 * No level package is modified or saved.
 */
UCLASS()
class ASHENWATCH_API UAshAtmosphereWorldSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	UFUNCTION(BlueprintPure, Category = "Ash Atmosphere")
	AAshAtmosphereDirector* GetDirector() const { return Director.Get(); }

private:
	TWeakObjectPtr<AAshAtmosphereDirector> Director;
};

/** Minimal Blueprint bridge for gameplay event owners that do not hold the director. */
UCLASS()
class ASHENWATCH_API UAshAtmosphereFunctionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category = "Ash Atmosphere", meta = (WorldContext = "WorldContextObject"))
	static AAshAtmosphereDirector* GetAshAtmosphereDirector(const UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere|Audio", meta = (WorldContext = "WorldContextObject"))
	static bool PlayAshAtmosphereCue(
		const UObject* WorldContextObject,
		FName CueId,
		bool bPositional,
		FVector Location,
		bool bAudible = true,
		float VolumeScale = 1.0f);

	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere|Audio", meta = (WorldContext = "WorldContextObject"))
	static bool PlayAshWindChainCue(
		const UObject* WorldContextObject,
		EAshWindChainCue Cue,
		bool bAudible = true);

	UFUNCTION(BlueprintCallable, Category = "Ash Atmosphere|Fire", meta = (WorldContext = "WorldContextObject"))
	static void RegisterAshFireLight(const UObject* WorldContextObject, class UPointLightComponent* Light);
};
