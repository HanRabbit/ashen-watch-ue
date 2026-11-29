#pragma once
#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "AshAshFall.generated.h"

class UMaterialInterface;

/** Sky-driven strength for the existing aperture/arcade air media.
 * The component owns no render primitive: it only gates the authored volume
 * fields so ordinary exterior walkways keep a thin, non-particle dust layer. */
UCLASS(ClassGroup=(AshenWatch))
class ASHENWATCH_API UAshAshFallComponent : public USceneComponent
{
    GENERATED_BODY()
public:
    UAshAshFallComponent();
    virtual void BeginPlay() override;
    void SetAmount(float Amount, bool bDetailed = true);
    float GetStrength() const { return Strength; }
    /** Cook-visible fallback surface asset used by the fixed walkway banks. */
    UMaterialInterface* GetFallbackMaterial() const { return FallbackMaterial.Get(); }
private:
    UPROPERTY(EditDefaultsOnly, Category = "Ash Atmosphere")
    TObjectPtr<UMaterialInterface> FallbackMaterial;
    float Strength = 0.f;
};
