#include "AshSeatChapelCommandlet.h"
#include "Engine/StaticMesh.h"
#include "MeshDescription.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "StaticMeshCompiler.h"
#include "UObject/SavePackage.h"

namespace {
struct FSeat { FVector3f From, To; int32 Original = 0, Seated = 0; };
struct FPlan
{
    FString Path;
    UStaticMesh* Mesh = nullptr;
    TArray<FSeat> Seats;
    TMap<FVertexID, FVector3f> Moves;
};
}
UAshSeatChapelCommandlet::UAshSeatChapelCommandlet()
{
    IsEditor = true; IsClient = false; IsServer = false; LogToConsole = true;
}
int32 UAshSeatChapelCommandlet::Main(const FString& Params)
{
    const bool Apply = FParse::Param(*Params, TEXT("Apply"));
    const FString File = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("ChapelAsh/vertex-pairs.csv"));
    TArray<FString> Rows;
    if (!FFileHelper::LoadFileToStringArray(Rows, *File)) { UE_LOG(LogTemp, Error, TEXT("Run seat_portal.py first")); return 1; }
    FPlan Plans[2];
    for (const FString& Row : Rows)
    {
        TArray<FString> Fields; Row.ParseIntoArray(Fields, TEXT(","), false);
        if (Fields.Num() != 7 || !(Fields[0]==TEXT("Floors") || Fields[0]==TEXT("Landmarks"))) return 2;
        float V[6];
        for (int I=0; I<6; ++I) if (!LexTryParseString(V[I], *Fields[I+1]) || !FMath::IsFinite(V[I])) return 2;
        Plans[Fields[0]==TEXT("Floors") ? 0 : 1].Seats.Add(FSeat{{V[0],V[1],V[2]}, {V[3],V[4],V[5]}});
    }
    if (Plans[0].Seats.Num()!=4 || Plans[1].Seats.Num()!=52) return 2;
    // Preflight both meshes before touching either. The same position may be split at UV seams.
    for (int I=0; I<2; ++I)
    {
        auto& P=Plans[I];
        P.Path = FString(TEXT("/Game/ThreePlayable/Scene/Nanite/SM_AW_Scene_")) + (I ? TEXT("Landmarks") : TEXT("Floors")) + TEXT("_OpaqueNanite");
        P.Mesh = LoadObject<UStaticMesh>(nullptr, *P.Path);
        if (!P.Mesh || !P.Mesh->GetMeshDescription(0)) return 3;
        const FMeshDescription& D = *P.Mesh->GetMeshDescription(0);
        const auto XYZ = D.GetVertexPositions();
        for (FVertexID Id : D.Vertices().GetElementIDs())
        {
            for (auto& S : P.Seats)
            {
                if (XYZ[Id].Equals(S.From, .002f)) { if (P.Moves.Contains(Id)) return 3; ++S.Original; P.Moves.Add(Id, S.To); }
                else if (XYZ[Id].Equals(S.To, .002f)) ++S.Seated;
            }
        }
        for (const auto& S : P.Seats)
        {
            if ((S.Original > 0) == (S.Seated > 0) || (!Apply && S.Original))
            { UE_LOG(LogTemp, Error, TEXT("Chapel contact mismatch %s: %s old=%d seated=%d"), *P.Path,*S.From.ToString(), S.Original, S.Seated); return 4; }
        }
    }
    for (auto& P : Plans)
    {
        if (!P.Moves.IsEmpty())
        {
            auto& D = *P.Mesh->GetMeshDescription(0);
            const int32 NT = D.Triangles().Num(), NV = D.Vertices().Num(), NS = P.Mesh->GetStaticMaterials().Num();
            P.Mesh->Modify(); auto XYZ = D.GetVertexPositions();
            for (const auto& Pair : P.Moves) XYZ[Pair.Key] = Pair.Value;
            P.Mesh->CommitMeshDescription(0); P.Mesh->Build(true); FStaticMeshCompilingManager::Get().FinishAllCompilation();
            const auto* Built = P.Mesh->GetMeshDescription(0);
            if (!Built || Built->Triangles().Num()!=NT || Built->Vertices().Num()!=NV || P.Mesh->GetStaticMaterials().Num()!=NS) return 5;
            FSavePackageArgs Args; Args.TopLevelFlags = RF_Public | RF_Standalone;
            if (!UPackage::SavePackage(P.Mesh->GetOutermost(), P.Mesh, *FPackageName::LongPackageNameToFilename(P.Path,FPackageName::GetAssetPackageExtension()), Args)) return 6;
        }
        UE_LOG(LogTemp, Display, TEXT("ASH_CHAPEL_CONTACT %s seats=%d moved_vertices=%d mode=%s"), *P.Path, P.Seats.Num(), P.Moves.Num(), Apply ? TEXT("apply") : TEXT("verify"));
    }
    return 0;
}
