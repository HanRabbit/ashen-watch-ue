#include "AshPortalCameraHull.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

FAshPortalCameraHull::FAshPortalCameraHull(const FVector& Pivot, double Reach, double Radius,
    TConstArrayView<TWeakObjectPtr<UStaticMeshComponent>> Leaves)
{
    // The traversal rectangles omit the arch overhead and the carved reveal. Profiles are
    // taken from cross-sections of the visible gatehouse arch and the chapel's landmark jambs.
    // Local X is across the opening; Y runs through it. Keep these volumes local to the portals.
    struct FBand { double Top, HalfGap; };
    auto Reveal = [&](const FTransform& Frame, double Front, double Back, std::initializer_list<FBand> Bands)
    {
        const FVector P=Frame.InverseTransformPosition(Pivot);
        if (FMath::Abs(P.X)>Reach+200 || P.Y<Front-Reach || P.Y>Back+Reach || P.Z< -Reach || P.Z>500+Reach) return;
        double Bottom=-8;
        for (const FBand& B : Bands)
        {
            auto Add=[&](double L,double R){Solids.Add({Frame,FBox(FVector(L,Front,Bottom),FVector(R,Back,B.Top)).ExpandBy(Radius)});};
            if (B.HalfGap<=0) Add(-185,185);
            else { Add(-185,-B.HalfGap); Add(B.HalfGap,185); }
            Bottom=B.Top;
        }
    };
    Reveal(FTransform(FVector(0,-25,0)),-36,36,{{197,75},{215,72},{230,61},{242,48},{251,31},{258,16},{425,0}});
    const FTransform Chapel(FRotator(0,90,0), FVector(1325,-1650,45));
    Reveal(Chapel,-35,43,{{228,89},{249,84},{266,76},{279,68},{292,53},{303,36},{313,17},{420,0}});
    // The projecting outer chapel moulding is wider, not a continuation of the narrow throat.
    Reveal(Chapel,43,69,{{240,104},{265,98},{280,89},{299,76},{314,58},{330,33},{415,0}});
    for (const auto& Weak : Leaves)
    {
        const UStaticMeshComponent* Leaf=Weak.Get();
        if (!Leaf || !Leaf->GetStaticMesh()) continue;
        const FBox Box=Leaf->GetStaticMesh()->GetBoundingBox();
        const FTransform Frame=Leaf->GetComponentTransform();
        if (Box.TransformBy(Frame).ComputeSquaredDistanceToPoint(Pivot)>Reach*Reach) continue;
        // Unlike the open bit, this oriented box follows both the moving oak and its hardware.
        const FVector Scale=Frame.GetScale3D().GetAbs().ComponentMax(FVector(.001));
        Solids.Add({Frame,Box.ExpandBy(FVector(Radius)/Scale)});
    }
}

double FAshPortalCameraHull::ClearFraction(const FVector& From, const FVector& To) const
{
    double Best=1.;
    for (const FSolid& Solid : Solids)
    {
        const FVector A=Solid.LocalToWorld.InverseTransformPosition(From), B=Solid.LocalToWorld.InverseTransformPosition(To), D=B-A;
        double Lo=0., Hi=Best;
        for (int K=0;K<3 && Lo<=Hi;++K)
        {
            if (FMath::Abs(D[K])<1.e-8) { if (A[K]<Solid.Box.Min[K] || A[K]>Solid.Box.Max[K]) Hi=-1.; continue; }
            double T0=(Solid.Box.Min[K]-A[K])/D[K], T1=(Solid.Box.Max[K]-A[K])/D[K];
            if (T0>T1) Swap(T0,T1);
            Lo=FMath::Max(Lo,T0); Hi=FMath::Min(Hi,T1);
        }
        if (Lo<=Hi) Best=Lo;
    }
    return Best;
}

FVector FAshPortalCameraHull::Limit(const FVector& From, const FVector& To) const
{
    const double T=ClearFraction(From,To);
    return T<1. ? FMath::Lerp(From,To,FMath::Max(0.,T-1./FMath::Max(1.,FVector::Distance(From,To)))) : To;
}

FVector FAshPortalCameraHull::ClearStart(FVector P) const
{
    // If the door is swung onto a legal player position, move the camera pivot (not the player)
    // out of the expanded leaf. Try the shortest exit clear of *all* overlapping solids.
    if (ClearFraction(P,P)>0.) return P;
    FVector Best=P; double Cost=DBL_MAX;
    for (const FSolid& S : Solids)
    {
        FVector Local=S.LocalToWorld.InverseTransformPosition(P);
        if (!S.Box.IsInsideOrOn(Local)) continue;
        for (int K=0;K<3;++K) for (const double Side : {S.Box.Min[K]-1.,S.Box.Max[K]+1.})
        {
            FVector Q=Local; Q[K]=Side; Q=S.LocalToWorld.TransformPosition(Q);
            const double Dist=FVector::DistSquared(Q,P);
            if (Dist<Cost && ClearFraction(Q,Q)>0.) { Best=Q; Cost=Dist; }
        }
    }
    return Best;
}
