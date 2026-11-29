#pragma once
#include "Commandlets/Commandlet.h"
#include "AshSeatChapelCommandlet.generated.h"

/** By default, verifies the saved render LOD. -Apply explicitly enables a measured repair. */
UCLASS()
class UAshSeatChapelCommandlet final : public UCommandlet
{
    GENERATED_BODY()
public:
    UAshSeatChapelCommandlet();
    virtual int32 Main(const FString& Params) override;
};
