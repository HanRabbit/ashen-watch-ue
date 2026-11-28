#pragma once
#include "Commandlets/Commandlet.h"
#include "AshSurfaceOwnershipCommandlet.generated.h"

/** Audit or trim coincident faces on the active ThreePlayable render assets only. */
UCLASS()
class UAshSurfaceOwnershipCommandlet final : public UCommandlet
{
    GENERATED_BODY()
public:
    UAshSurfaceOwnershipCommandlet();
    virtual int32 Main(const FString& Params) override;
};
