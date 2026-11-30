#include "AshDoorframePatch.h"
#include "Engine/StaticMesh.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshCompiler.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "UObject/SavePackage.h"

namespace AshSurfaceRepair
{
TArray<uint8> FaceBytes(const FMeshDescription &Desc)
{
    const auto Positions = Desc.GetVertexPositions();
    TArray<uint8> Buf;
    Buf.Reserve(44 * Desc.Triangles().Num());
    for (const FTriangleID Id : Desc.Triangles().GetElementIDs())
    {
        int32 Header[] = {Id.GetValue(), Desc.GetTrianglePolygonGroup(Id).GetValue()};
        Buf.Append(reinterpret_cast<uint8 *>(Header), 8);
        for (FVertexID V : Desc.GetTriangleVertices(Id))
        {
            const FVector3f P = Positions[V];
            Buf.Append(reinterpret_cast<const uint8 *>(&P), 12);
        }
    }
    return Buf;
}
namespace
{
struct FCut
{
    FTriangleID Source;
    TArray<FVector3d> Bary;
};
struct FPlan
{
    FString Path;
    UStaticMesh *Mesh = nullptr;
    TArray<FCut> Cuts;
};
// Compact() remaps per-channel attribute storage. On meshes with zero indexed UV
// channels, UE 5.8 can leave the triangle UVIndex count at its *pre*-compact
// size. Resize to the actual element ID span, preserving every live attribute.
void NormalizeTriangleAttributes(FMeshDescription &D)
{
    const int32 Span = D.Triangles().GetArraySize();
    auto &Attrs = D.TriangleAttributes();
    if (Attrs.GetAttributesRef<TArrayView<FUVID>>(MeshAttribute::Triangle::UVIndex).GetNumElements() != Span)
    {
        Attrs.SetNumElements(Span);
    }
}
// Barycentric coordinates refer to the *original* triangle's corners, not to
// a neighbouring face. Preserve UV seams, tangent handedness and vertex tint.
void Split(FMeshDescription &D, const FCut &Cut)
{
    FStaticMeshAttributes A(D);
    auto Pos = D.GetVertexPositions();
    auto UV = A.GetVertexInstanceUVs();
    auto Normal = A.GetVertexInstanceNormals();
    auto Tangent = A.GetVertexInstanceTangents();
    auto Sign = A.GetVertexInstanceBinormalSigns();
    auto Color = A.GetVertexInstanceColors();
    const auto View = D.GetTriangleVertexInstances(Cut.Source);
    const FVertexInstanceID C[] = {View[0], View[1], View[2]};
    const FPolygonGroupID Group = D.GetTrianglePolygonGroup(Cut.Source);
    const FVector3d P[] = {FVector3d(Pos[D.GetVertexInstanceVertex(C[0])]),
                           FVector3d(Pos[D.GetVertexInstanceVertex(C[1])]),
                           FVector3d(Pos[D.GetVertexInstanceVertex(C[2])])};
    TMap<FVector3d, FVertexInstanceID> Cache;
    for (int32 I = 0; I < Cut.Bary.Num(); I += 3)
    {
        FVertexInstanceID Corners[3];
        for (int32 K = 0; K < 3; ++K)
        {
            const FVector3d W = Cut.Bary[I + K];
            int32 At = INDEX_NONE;
            for (int J = 0; J < 3; ++J)
                if (W[J] > 1. - 1.e-10)
                    At = J;
            if (At != INDEX_NONE)
            {
                Corners[K] = C[At];
                continue;
            }
            if (const auto *Existing = Cache.Find(W))
            {
                Corners[K] = *Existing;
                continue;
            }
            const FVertexID V = D.CreateVertex();
            Pos[V] = FVector3f(W.X * P[0] + W.Y * P[1] + W.Z * P[2]);
            const FVertexInstanceID VI = D.CreateVertexInstance(V);
            Cache.Add(W, VI);
            Corners[K] = VI;
            const FVector3f F(W);
            Normal[VI] = (F.X * Normal[C[0]] + F.Y * Normal[C[1]] + F.Z * Normal[C[2]]).GetSafeNormal();
            Tangent[VI] = (F.X * Tangent[C[0]] + F.Y * Tangent[C[1]] + F.Z * Tangent[C[2]]).GetSafeNormal();
            Sign[VI] = (F.X * Sign[C[0]] + F.Y * Sign[C[1]] + F.Z * Sign[C[2]] < 0.f) ? -1.f : 1.f;
            Color[VI] = Color[C[0]] * F.X + Color[C[1]] * F.Y + Color[C[2]] * F.Z;
            for (int32 Ch = 0; Ch < UV.GetNumChannels(); ++Ch)
                UV.Set(VI, Ch, UV.Get(C[0], Ch) * F.X + UV.Get(C[1], Ch) * F.Y + UV.Get(C[2], Ch) * F.Z);
        }
        const auto New = D.CreateTriangle(Group, MakeArrayView(Corners));
        // Some imported meshes have a default empty UV element container but no triangle UVIndex channels.
        const int32 IndexedChannels = D.TriangleAttributes()
                                          .GetAttributesRef<TArrayView<FUVID>>(MeshAttribute::Triangle::UVIndex)
                                          .GetNumChannels();
        for (int32 Ch = 0; Ch < IndexedChannels; ++Ch)
        {
            const auto Old = D.GetTriangleUVIndices(Cut.Source, Ch);
            if (Old.Num() != 3 || Old[0].GetValue() == INDEX_NONE || Old[1].GetValue() == INDEX_NONE ||
                Old[2].GetValue() == INDEX_NONE)
                continue;
            const FUVID Src[] = {Old[0], Old[1], Old[2]};
            auto Coords = A.GetUVCoordinates(Ch);
            FUVID Indices[3];
            for (int K = 0; K < 3; ++K)
            {
                const FVector3f F(Cut.Bary[I + K]);
                const auto Value = F.X * Coords[Src[0]] + F.Y * Coords[Src[1]] + F.Z * Coords[Src[2]];
                Indices[K] = D.CreateUV(Ch);
                Coords[Indices[K]] = Value;
            }
            D.SetTriangleUVIndices(New, MakeArrayView(Indices), Ch);
        }
    }
}
} // namespace
int32 ApplyPortalPlans(const FString &Directory)
{
    TArray<FPlan> Plans;
    for (const TCHAR *Name :
         {TEXT("Floors_OpaqueNanite"), TEXT("Landmarks_OpaqueNanite"), TEXT("Architecture_OpaqueNanite")})
    {
        auto &Plan = Plans.AddDefaulted_GetRef();
        Plan.Path = FString(TEXT("/Game/ThreePlayable/Scene/Nanite/SM_AW_Scene_")) + Name;
        Plan.Mesh = LoadObject<UStaticMesh>(nullptr, *Plan.Path);
        if (!Plan.Mesh || !Plan.Mesh->GetMeshDescription(0))
            return 1;
        const auto &D = *Plan.Mesh->GetMeshDescription(0);
        const auto Buf = FaceBytes(D);
        TArray<FString> Lines;
        if (!FFileHelper::LoadFileToStringArray(Lines, *(Directory / (FString(Name) + TEXT(".patch")))) ||
            Lines.IsEmpty() || !FMD5::HashBytes(Buf.GetData(), Buf.Num()).Equals(Lines[0], ESearchCase::IgnoreCase) ||
            Lines.Num() > 501)
        {
            UE_LOG(LogTemp, Error, TEXT("Stale or missing portal patches: %s"), Name);
            return 2;
        }
        TSet<int32> IDs;
        for (int32 I = 1; I < Lines.Num(); ++I)
        {
            TArray<FString> V;
            Lines[I].ParseIntoArrayWS(V);
            int32 ID = INDEX_NONE;
            if (V.Num() < 1 || (V.Num() - 1) % 6 || !LexTryParseString(ID, *V[0]) ||
                !D.IsTriangleValid(FTriangleID(ID)) || IDs.Contains(ID))
                return 2;
            IDs.Add(ID);
            auto &Cut = Plan.Cuts.AddDefaulted_GetRef();
            Cut.Source = FTriangleID(ID);
            for (int J = 1; J < V.Num(); J += 2)
            {
                double B, C;
                if (!LexTryParseString(B, *V[J]) || !LexTryParseString(C, *V[J + 1]) || !FMath::IsFinite(B + C) ||
                    B < -.000001 || C < -.000001 || B + C > 1.000001)
                    return 2;
                Cut.Bary.Emplace(1. - B - C, B, C);
            }
            for (int J = 0; J < Cut.Bary.Num(); J += 3)
            {
                const auto U = Cut.Bary[J + 1] - Cut.Bary[J], W = Cut.Bary[J + 2] - Cut.Bary[J];
                if (U.Y * W.Z - U.Z * W.Y <= 0.)
                    return 2;
            }
        }
    }
    // Check every dependency (including read-only threshold geometry) before writing.
    for (auto &Plan : Plans)
    {
        if (Plan.Cuts.IsEmpty())
            continue;
        auto *M = Plan.Mesh;
        auto &D = *M->GetMeshDescription(0);
        const FBoxSphereBounds OriginalEnvelope = M->GetExtendedBounds();
        const FBox Bounds = OriginalEnvelope.GetBox();
        const FBox SourceBounds = D.GetBounds().GetBox();
        const int32 Slots = M->GetStaticMaterials().Num();
        const int32 Count = D.Triangles().Num();
        TArray<FTriangleID> Remove;
        int NewCount = 0;
        M->Modify();
        NormalizeTriangleAttributes(D);
        for (const auto &Cut : Plan.Cuts)
        {
            Split(D, Cut);
            Remove.Add(Cut.Source);
            NewCount += Cut.Bary.Num() / 3;
        }
        D.DeleteTriangles(Remove);
        FElementIDRemappings R;
        D.Compact(R);
        NormalizeTriangleAttributes(D);
        M->CommitMeshDescription(0);
        M->Build(true);
        FStaticMeshCompilingManager::Get().FinishAllCompilation();
        const auto *Fresh = M->GetMeshDescription(0);
        UE_LOG(LogTemp, Display,
               TEXT("Portal validation %s: faces %d -> %d (expected %d); slots %d -> %d; render bounds (%s, %s) -> "
                    "(%s, %s)"),
               *Plan.Path, Count, Fresh ? Fresh->Triangles().Num() : -1, Count + NewCount - Remove.Num(), Slots,
               M->GetStaticMaterials().Num(), *Bounds.Min.ToString(), *Bounds.Max.ToString(),
               *M->GetBoundingBox().Min.ToString(), *M->GetBoundingBox().Max.ToString());
        if (!Fresh || Fresh->Triangles().Num() != Count + NewCount - Remove.Num() ||
            Slots != M->GetStaticMaterials().Num() ||
            !Fresh->GetBounds().GetBox().Min.Equals(SourceBounds.Min, .001) ||
            !Fresh->GetBounds().GetBox().Max.Equals(SourceBounds.Max, .001))
            return 3;
        // Building a source LOD can replace the serialized (more conservative) culling bounds
        // with the MeshDescription bounds. Keep the original envelope, but never shrink
        // around geometry that genuinely grew or moved.
        if (!Bounds.ExpandBy(.01).IsInside(SourceBounds.Min) || !Bounds.ExpandBy(.01).IsInside(SourceBounds.Max))
            return 3;
        M->SetExtendedBounds(OriginalEnvelope);
        UE_LOG(LogTemp, Display, TEXT("ASH_PORTAL_OWNERSHIP mesh=%s cut=%d replacements=%d"), *Plan.Path,
               Remove.Num(), NewCount);
    }
    for (const auto &Plan : Plans)
        if (!Plan.Cuts.IsEmpty())
        {
            FSavePackageArgs Save;
            Save.TopLevelFlags = RF_Public | RF_Standalone;
            if (!UPackage::SavePackage(
                    Plan.Mesh->GetOutermost(), Plan.Mesh,
                    *FPackageName::LongPackageNameToFilename(Plan.Path, FPackageName::GetAssetPackageExtension()),
                    Save))
                return 4;
        }
    return 0;
}
} // namespace AshSurfaceRepair
