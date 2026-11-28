#include "AshSurfaceOwnershipCommandlet.h"
#include "Engine/StaticMesh.h"
#include "MeshDescription.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "UObject/SavePackage.h"
#include "StaticMeshCompiler.h"

UAshSurfaceOwnershipCommandlet::UAshSurfaceOwnershipCommandlet()
{
    IsEditor=true; IsClient=false; IsServer=false; LogToConsole=true;
}
int32 UAshSurfaceOwnershipCommandlet::Main(const FString& Params)
{
    const auto Out=FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("SurfaceOwnership"));
    IFileManager::Get().MakeDirectory(*Out,true);
    const bool Apply=FParse::Param(*Params,TEXT("Apply"));
    for (const TCHAR* Suffix : {TEXT("Architecture_OpaqueNanite"),TEXT("Floors_OpaqueNanite"),TEXT("Furniture_OpaqueNanite"),TEXT("Landmarks_OpaqueNanite"),TEXT("Architecture_NonOpaque"),TEXT("Furniture_NonOpaque"),TEXT("Landmarks_NonOpaque")})
    {
        const FString Path=FString(TEXT("/Game/ThreePlayable/Scene/Nanite/SM_AW_Scene_"))+Suffix;
        auto* Mesh=LoadObject<UStaticMesh>(nullptr,*Path);
        if (!Mesh || !Mesh->GetMeshDescription(0)) return 1;
        auto& Desc=*Mesh->GetMeshDescription(0);
        const auto Positions=Desc.GetVertexPositions();
        TArray<uint8> Buf; const int32 Count=Desc.Triangles().Num(); Buf.Reserve(44*Count);
        for (const FTriangleID Id : Desc.Triangles().GetElementIDs())
        {
            int32 Header[]={Id.GetValue(),Desc.GetTrianglePolygonGroup(Id).GetValue()}; Buf.Append(reinterpret_cast<uint8*>(Header),8);
            for (FVertexID V : Desc.GetTriangleVertices(Id)) {FVector3f P=Positions[V]; Buf.Append(reinterpret_cast<uint8*>(&P),12);}
        }
        const FString Base=FPaths::Combine(Out,Suffix);
        if (!Apply) {if (!FFileHelper::SaveArrayToFile(Buf,*(Base+TEXT(".faces")))) return 1; continue;}
        TArray<FString> Lines;
        if (!FFileHelper::LoadFileToStringArray(Lines,*(Base+TEXT(".trim"))) || Lines.IsEmpty()) return 2;
        const FString Hash=FMD5::HashBytes(Buf.GetData(),Buf.Num());
        if (!Lines[0].Equals(Hash,ESearchCase::IgnoreCase)) { UE_LOG(LogTemp,Error,TEXT("Stale geometry plan: %s"),Suffix); return 2; }
        TArray<FTriangleID> Remove;
        for (int I=1;I<Lines.Num();++I) {int32 Value=INDEX_NONE; if (!LexTryParseString(Value,*Lines[I]) || !Desc.IsTriangleValid(FTriangleID(Value))) return 2; Remove.Emplace(Value);}
        if (Remove.IsEmpty()) continue;
        if (Remove.Num()>=Count/2) return 2;
        const auto OldBounds=Mesh->GetBoundingBox(); const auto Slots=Mesh->GetStaticMaterials().Num();
        Mesh->Modify(); Desc.DeleteTriangles(Remove); FElementIDRemappings Map; Desc.Compact(Map); Mesh->CommitMeshDescription(0); Mesh->Build(true);
        FStaticMeshCompilingManager::Get().FinishAllCompilation();
        const auto* Built=Mesh->GetMeshDescription(0);
        if (!Built || Built->Triangles().Num()!=Count-Remove.Num() || Mesh->GetStaticMaterials().Num()!=Slots || !OldBounds.Min.Equals(Mesh->GetBoundingBox().Min,.2f) || !OldBounds.Max.Equals(Mesh->GetBoundingBox().Max,.2f)) return 3;
        FSavePackageArgs Save; Save.TopLevelFlags=RF_Public | RF_Standalone;
        if (!UPackage::SavePackage(Mesh->GetOutermost(),Mesh,*FPackageName::LongPackageNameToFilename(Path,FPackageName::GetAssetPackageExtension()),Save)) return 4;
        UE_LOG(LogTemp,Display,TEXT("ASH_SINGLE_SURFACE %s removed=%d remaining=%d"),Suffix,Remove.Num(),Count-Remove.Num());
    }
    return 0;
}
