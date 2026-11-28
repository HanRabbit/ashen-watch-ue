#include "AshWoolMaterialBridge.h"

#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpression.h"
#include "Materials/MaterialExpressionScalarParameter.h"

UMaterialExpression* UAshWoolMaterialBridge::EnsureCustomData0Scalar(
	UMaterial* Material,
	const FName ParameterName,
	const float DefaultValue,
	const int32 NodePosX,
	const int32 NodePosY)
{
	if (!Material)
	{
		return nullptr;
	}

	UMaterialExpression* Existing = UMaterialEditingLibrary::GetMaterialPropertyInputNode(Material, MP_CustomData0);
	UMaterialExpressionScalarParameter* Scalar = Cast<UMaterialExpressionScalarParameter>(Existing);
	if (!Scalar)
	{
		Scalar = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(
			Material,
			UMaterialExpressionScalarParameter::StaticClass(),
			NodePosX,
			NodePosY));
	}
	if (!Scalar)
	{
		UE_LOG(LogTemp, Error, TEXT("AshWoolMaterialBridge: could not create MP_CustomData0 scalar expression"));
		return nullptr;
	}

	Scalar->ParameterName = ParameterName;
	Scalar->DefaultValue = DefaultValue;
	if (!UMaterialEditingLibrary::ConnectMaterialProperty(Scalar, FString(), MP_CustomData0))
	{
		UE_LOG(LogTemp, Error, TEXT("AshWoolMaterialBridge: could not connect %s to MP_CustomData0"), *ParameterName.ToString());
		return nullptr;
	}

	UE_LOG(LogTemp, Display, TEXT("AshWoolMaterialBridge: MP_CustomData0 <- %s (%s=%.4f, reused=%s)"),
		*ParameterName.ToString(), *Scalar->GetName(), Scalar->DefaultValue, Existing ? TEXT("true") : TEXT("false"));
	return Scalar;
}

bool UAshWoolMaterialBridge::ConnectCustomData0(
	UMaterial* Material,
	UMaterialExpression* Expression,
	const FString OutputName)
{
	if (!Material || !Expression)
	{
		return false;
	}
	const bool bConnected = UMaterialEditingLibrary::ConnectMaterialProperty(Expression, OutputName, MP_CustomData0);
	UE_LOG(LogTemp, Display, TEXT("AshWoolMaterialBridge: connect MP_CustomData0 %s (%s)"),
		bConnected ? TEXT("ok") : TEXT("failed"), *Expression->GetName());
	return bConnected;
}

UMaterialExpression* UAshWoolMaterialBridge::GetCustomData0InputNode(UMaterial* Material)
{
	return Material
		? UMaterialEditingLibrary::GetMaterialPropertyInputNode(Material, MP_CustomData0)
		: nullptr;
}

bool UAshWoolMaterialBridge::HasCustomData0Input(UMaterial* Material)
{
	return GetCustomData0InputNode(Material) != nullptr;
}
