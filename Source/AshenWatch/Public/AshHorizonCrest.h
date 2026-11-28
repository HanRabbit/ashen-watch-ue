#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
 * Map-scoped, read-only assembly entry for the independent GreywackeCrest.
 * The caller owns invocation; this function never saves a map.
 */
ASHENWATCH_API bool AshAssembleHorizonCrest(UWorld& World);
