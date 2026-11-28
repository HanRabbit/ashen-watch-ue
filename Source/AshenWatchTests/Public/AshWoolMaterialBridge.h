#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "AshWoolMaterialBridge.generated.h"

class UMaterial;
class UMaterialExpression;

/**
 * Editor-only bridge for the wool material candidate.
 *
 * MP_CustomData0 is present in EMaterialProperty but is marked Hidden in the
 * reflected enum, so Unreal Python cannot name it. This helper keeps the
 * native property connection in C++ while allowing the Python candidate builder
 * to create/update the scalar parameter node and verify the existing WPO and
 * texture graph.
 */
UCLASS(BlueprintType)
class ASHENWATCHTESTS_API UAshWoolMaterialBridge : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Create or reuse a scalar parameter and connect it to MP_CustomData0. */
	UFUNCTION(BlueprintCallable, Category = "Ash|Wool")
	static UMaterialExpression* EnsureCustomData0Scalar(
		UMaterial* Material,
		FName ParameterName,
		float DefaultValue,
		int32 NodePosX,
		int32 NodePosY);

	/** Connect an existing expression to MP_CustomData0. */
	UFUNCTION(BlueprintCallable, Category = "Ash|Wool")
	static bool ConnectCustomData0(UMaterial* Material, UMaterialExpression* Expression, FString OutputName);

	/** Read back the hidden MP_CustomData0 input node without Python enum access. */
	UFUNCTION(BlueprintPure, Category = "Ash|Wool")
	static UMaterialExpression* GetCustomData0InputNode(UMaterial* Material);

	UFUNCTION(BlueprintPure, Category = "Ash|Wool")
	static bool HasCustomData0Input(UMaterial* Material);
};
