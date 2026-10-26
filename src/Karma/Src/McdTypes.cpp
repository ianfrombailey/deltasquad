#include <cfloat>
#include <cmath>

#include "Core.h"
#include "Karma.h"

// 0x00186e70
FLOAT McdSphereGetRadius(McdSphere* Sphere)
{
    return Sphere->Radius;
}

// collision routines not decompiled yet. each is fatal if reached.
namespace
{
    // 0x001bdf40
    void McdMatrix4Copy(FLOAT* Out, const FLOAT* In)
    {
        for (INT i = 0; i < 16; i++)
            Out[i] = In[i];
    }

    // 0x00187590. a point through the transform.
    void McdTransformPoint(const FLOAT* TM, const FLOAT* In, FLOAT* Out)
    {
        Out[0] = TM[4] * In[1] + TM[8] * In[2] + In[0] * TM[0] + TM[12];
        Out[1] = TM[1] * In[0] + TM[5] * In[1] + TM[9] * In[2] + TM[13];
        Out[2] = TM[2] * In[0] + TM[6] * In[1] + TM[10] * In[2] + TM[14];
    }

    // 0x001b57b0. a direction through the transform's rotation.
    void McdTransformVector(const FLOAT* TM, const FLOAT* In, FLOAT* Out)
    {
        Out[0] = TM[4] * In[1] + TM[8] * In[2] + In[0] * TM[0];
        Out[1] = TM[1] * In[0] + TM[5] * In[1] + TM[9] * In[2];
        Out[2] = TM[2] * In[0] + TM[6] * In[1] + TM[10] * In[2];
    }

    // 0x001baba0. name invented. A's transform in B's frame.
    void McdMatrix4RelativeTransform(FLOAT* Out, const FLOAT* A, const FLOAT* B)
    {
        for (INT i = 0; i < 3; i++)
            for (INT j = 0; j < 3; j++)
                Out[i * 4 + j] = A[i * 4] * B[j * 4] + A[i * 4 + 1] * B[j * 4 + 1] + A[i * 4 + 2] * B[j * 4 + 2];
        const FLOAT D[3] = { A[12] - B[12], A[13] - B[13], A[14] - B[14] };
        for (INT j = 0; j < 3; j++)
            Out[12 + j] = D[2] * B[j * 4 + 2] + D[0] * B[j * 4] + D[1] * B[j * 4 + 1];
    }

    // 0x00187620
    const FLOAT* McdBoxGetRadii(McdBox* Box)
    {
        return Box->Radii;
    }

    // the box around a shape with these extents about the transform's origin, grown by the one at FinalTM if given
    // (name invented; inlined in each type's box function)
    template<typename ExtentFn>
    void McdPrimitiveGetAABB(McdGeometryInstance* Instance, const FLOAT* FinalTM, ExtentFn Extent)
    {
        FLOAT E[3];
        Extent(Instance->TM, E);
        for (INT i = 0; i < 3; i++)
        {
            Instance->Min[i] = Instance->TM[12 + i] - E[i];
            Instance->Max[i] = E[i] + Instance->TM[12 + i];
        }
        if (!FinalTM)
            return;
        Extent(FinalTM, E);
        for (INT i = 0; i < 3; i++)
        {
            const FLOAT Min = FinalTM[12 + i] - E[i];
            const FLOAT Max = E[i] + FinalTM[12 + i];
            Instance->Min[i] = Instance->Min[i] < Min ? Instance->Min[i] : Min;
            Instance->Max[i] = Max < Instance->Max[i] ? Instance->Max[i] : Max;
        }
    }

    // 0x00186ea0. the cylinder's axis is the transform's z.
    void McdCylinderGetAABB(void* InstancePtr, void* FinalTM, void*)
    {
        McdGeometryInstance* Instance = static_cast<McdGeometryInstance*>(InstancePtr);
        const McdCylinder* Cylinder = reinterpret_cast<McdCylinder*>(Instance->Geometry);
        McdPrimitiveGetAABB(Instance, static_cast<FLOAT*>(FinalTM), [Cylinder](const FLOAT* TM, FLOAT* E) {
            for (INT i = 0; i < 3; i++)
            {
                const FLOAT Axis = TM[8 + i];
                const FLOAT Across = 1.f - Axis * Axis;
                E[i] = (Across > 0.f ? sqrtf(Across) : 0.f) * Cylinder->Radius + fabsf(Axis) * Cylinder->HalfHeight;
            }
        });
    }

    // 0x001871b0
    void McdCylinderGetBSphere(void*, void*, void*)
    {
        NOT_DECOMPILED(0x001871b0);
    }

    // 0x001871d0
    SWORD McdCylinderGetMassProperties(void*, void*, void*, void*)
    {
        NOT_DECOMPILED(0x001871d0);
        return 0;
    }

    // 0x00187270
    void McdCylinderDebugDraw(void*, void*, void*)
    {
        NOT_DECOMPILED(0x00187270);
    }

    // 0x001873e0
    void McdCylinderMaximumPoint(void*, void*, void*)
    {
        NOT_DECOMPILED(0x001873e0);
    }

    // 0x00187630
    void McdBoxGetAABB(void* InstancePtr, void* FinalTM, void*)
    {
        McdGeometryInstance* Instance = static_cast<McdGeometryInstance*>(InstancePtr);
        const McdBox* Box = reinterpret_cast<McdBox*>(Instance->Geometry);
        McdPrimitiveGetAABB(Instance, static_cast<FLOAT*>(FinalTM), [Box](const FLOAT* TM, FLOAT* E) {
            for (INT i = 0; i < 3; i++)
                E[i] = fabsf(TM[i]) * Box->Radii[0] + fabsf(TM[4 + i]) * Box->Radii[1] + fabsf(TM[8 + i]) * Box->Radii[2];
        });
    }

    // 0x00187840
    void McdBoxGetBSphere(void*, void*, void*)
    {
        NOT_DECOMPILED(0x00187840);
    }

    // 0x00187860
    void McdBoxMaximumPoint(void*, void*, void*)
    {
        NOT_DECOMPILED(0x00187860);
    }

    // 0x001879d0
    SWORD McdBoxGetMassProperties(void*, void*, void*, void*)
    {
        NOT_DECOMPILED(0x001879d0);
        return 0;
    }

    // 0x00187a80
    void McdBoxDebugDraw(void*, void*, void*)
    {
        NOT_DECOMPILED(0x00187a80);
    }

    // 0x00187c90. the centres' box first, then grown by the radius.
    void McdSphereGetAABB(void* InstancePtr, void* FinalTMPtr, void*)
    {
        McdGeometryInstance* Instance = static_cast<McdGeometryInstance*>(InstancePtr);
        const FLOAT Radius = reinterpret_cast<McdSphere*>(Instance->Geometry)->Radius;
        const FLOAT* FinalTM = static_cast<FLOAT*>(FinalTMPtr);
        for (INT i = 0; i < 3; i++)
        {
            Instance->Min[i] = Instance->TM[12 + i];
            Instance->Max[i] = Instance->TM[12 + i];
            if (FinalTM)
            {
                Instance->Min[i] = FinalTM[12 + i] <= Instance->Min[i] ? FinalTM[12 + i] : Instance->Min[i];
                Instance->Max[i] = Instance->Max[i] <= FinalTM[12 + i] ? FinalTM[12 + i] : Instance->Max[i];
            }
            Instance->Min[i] -= Radius;
            Instance->Max[i] += Radius;
        }
    }

    // 0x00187db0
    void McdSphereGetBSphere(void*, void*, void*)
    {
        NOT_DECOMPILED(0x00187db0);
    }

    // 0x00187dd0
    void McdSphereMaximumPoint(void*, void*, void*)
    {
        NOT_DECOMPILED(0x00187dd0);
    }

    // 0x00187e30
    SWORD McdSphereGetMassProperties(void*, void*, void*, void*)
    {
        NOT_DECOMPILED(0x00187e30);
        return 0;
    }

    // 0x00187ee0
    void McdSphereDebugDraw(void*, void*, void*)
    {
        NOT_DECOMPILED(0x00187ee0);
    }

    void McdGeometryDestroyDefault(void* Ptr);

    // 0x00189900. stops at the first empty slot.
    void McdAggregateDestroy(void* Ptr)
    {
        McdAggregate* Aggregate = static_cast<McdAggregate*>(Ptr);
        if (!Aggregate)
            return;
        for (INT i = 0; i < Aggregate->ElementCount && Aggregate->Elements[i].Geometry; i++)
            McdGeometryDecrementReferenceCount(Aggregate->Elements[i].Geometry);
        MeMemory.Destroy(Aggregate->Elements);
        McdGeometryDestroyDefault(Aggregate);
    }

    // 0x00189950. the box around the parts' boxes; each part's child instance is placed by the part's transform.
    void McdAggregateGetAABB(void* InstancePtr, void* FinalTM, void* Unknown3)
    {
        McdGeometryInstance* Instance = static_cast<McdGeometryInstance*>(InstancePtr);
        const McdAggregate* Aggregate = reinterpret_cast<McdAggregate*>(Instance->Geometry);
        for (INT i = 0; i < 3; i++)
        {
            Instance->Min[i] = FLT_MAX;
            Instance->Max[i] = -FLT_MAX;
        }
        McdGeometryInstance* Child = Instance->Child;
        FLOAT ChildFinalTM[16];
        FLOAT* ChildFinal = nullptr;
        for (INT i = 0; i < Aggregate->ElementCount; i++, Child = Child->Next)
        {
            const McdAggregateElement& Element = Aggregate->Elements[i];
            if (!Element.Geometry)
                continue;
            // a child without a transform borrows one for the call
            FLOAT TempTM[16];
            if (!Child->TM)
                Child->TM = TempTM;
            MeMatrix4MultiplyMatrix(Child->TM, Element.TM, Instance->TM);
            if (FinalTM)
            {
                ChildFinal = ChildFinalTM;
                MeMatrix4MultiplyMatrix(ChildFinalTM, Element.TM, static_cast<FLOAT*>(FinalTM));
            }
            McdGeometryInstanceUpdateAABB(Child, ChildFinal, Unknown3);
            for (INT j = 0; j < 3; j++)
            {
                Instance->Min[j] = Child->Min[j] <= Instance->Min[j] ? Child->Min[j] : Instance->Min[j];
                Instance->Max[j] = Instance->Max[j] <= Child->Max[j] ? Child->Max[j] : Instance->Max[j];
            }
            if (Child->TM == TempTM)
                Child->TM = nullptr;
        }
    }

    // 0x0018a040
    SWORD McdAggregateGetMassProperties(void*, void*, void*, void*)
    {
        NOT_DECOMPILED(0x0018a040);
        return 0;
    }

    // 0x0018a810
    void McdAggregateDebugDraw(void*, void*, void*)
    {
        NOT_DECOMPILED(0x0018a810);
    }

    // 0x0018adb0. the sphyl's axis is the transform's z.
    void McdSphylGetAABB(void* InstancePtr, void* FinalTM, void*)
    {
        McdGeometryInstance* Instance = static_cast<McdGeometryInstance*>(InstancePtr);
        const McdSphyl* Sphyl = reinterpret_cast<McdSphyl*>(Instance->Geometry);
        McdPrimitiveGetAABB(Instance, static_cast<FLOAT*>(FinalTM), [Sphyl](const FLOAT* TM, FLOAT* E) {
            for (INT i = 0; i < 3; i++)
                E[i] = fabsf(TM[8 + i]) * Sphyl->HalfHeight + Sphyl->Radius;
        });
    }

    // 0x0018af30
    void McdSphylGetBSphere(void*, void*, void*)
    {
        NOT_DECOMPILED(0x0018af30);
    }

    // 0x0018af60
    void McdSphylMaximumPoint(void*, void*, void*)
    {
        NOT_DECOMPILED(0x0018af60);
    }

    // 0x0018b010
    SWORD McdSphylGetMassProperties(void*, void*, void*, void*)
    {
        NOT_DECOMPILED(0x0018b010);
        return 0;
    }

    // 0x0018b530
    void McdConvexMeshDestroy(void*)
    {
        NOT_DECOMPILED(0x0018b530);
    }

    // 0x0018b660
    void McdConvexMeshGetAABB(void*, void*, void*)
    {
        NOT_DECOMPILED(0x0018b660);
    }

    // 0x0018b760
    void McdConvexMeshGetBSphere(void*, void*, void*)
    {
        NOT_DECOMPILED(0x0018b760);
    }

    // 0x0018b790
    void McdConvexMeshMaximumPoint(void*, void*, void*)
    {
        NOT_DECOMPILED(0x0018b790);
    }

    // 0x00196a20
    void McdTriangleListDestroy(void*)
    {
        NOT_DECOMPILED(0x00196a20);
    }

    // the list's box moved by TM, as a box along the axes
    void McdTriangleListTransformBox(const McdTriangleList* List, const FLOAT* TM, FLOAT* Min, FLOAT* Max)
    {
        for (INT i = 0; i < 3; i++)
        {
            const FLOAT Extent = fabsf(TM[i]) * List->Extent[0] + fabsf(TM[4 + i]) * List->Extent[1] + fabsf(TM[8 + i]) * List->Extent[2];
            const FLOAT Center = List->Center[0] * TM[i] + List->Center[1] * TM[4 + i] + List->Center[2] * TM[8 + i] + TM[12 + i];
            Min[i] = Center - Extent;
            Max[i] = Center + Extent;
        }
    }

    // 0x00196a40. with FinalTM the box also covers where the list ends up.
    void McdTriangleListGetAABB(void* InstancePtr, void* FinalTM, void*)
    {
        McdGeometryInstance* Instance = static_cast<McdGeometryInstance*>(InstancePtr);
        const McdTriangleList* List = reinterpret_cast<McdTriangleList*>(Instance->Geometry);
        McdTriangleListTransformBox(List, Instance->TM, Instance->Min, Instance->Max);
        if (!FinalTM)
            return;
        FLOAT Min[3], Max[3];
        McdTriangleListTransformBox(List, static_cast<FLOAT*>(FinalTM), Min, Max);
        for (INT i = 0; i < 3; i++)
        {
            Instance->Min[i] = Instance->Min[i] < Min[i] ? Instance->Min[i] : Min[i];
            Instance->Max[i] = Max[i] < Instance->Max[i] ? Instance->Max[i] : Max[i];
        }
    }

    // 0x00196d00
    void McdTriangleListGetBSphere(void*, void*, void*)
    {
        NOT_DECOMPILED(0x00196d00);
    }

    // 0x00196d50
    void McdTriangleListMaximumPoint(void*, void*, void*)
    {
        NOT_DECOMPILED(0x00196d50);
    }

    // 0x00196d80
    SWORD McdTriangleListGetMassProperties(void*, void*, void*, void*)
    {
        NOT_DECOMPILED(0x00196d80);
        return 0;
    }

    // 0x00196dd0
    void McdTriangleListDebugDraw(void*, void*, void*)
    {
        NOT_DECOMPILED(0x00196dd0);
    }

    // 0x001b3110
    SWORD McdConvexMeshGetMassProperties(void*, void*, void*, void*)
    {
        NOT_DECOMPILED(0x001b3110);
        return 0;
    }

    // 0x001b3840
    void McdPlaneGetAABB(void*, void*, void*)
    {
        NOT_DECOMPILED(0x001b3840);
    }

    // 0x001b3a70
    void McdPlaneGetBSphere(void*, void*, void*)
    {
        NOT_DECOMPILED(0x001b3a70);
    }

    // 0x001b3a90
    void McdPlaneMaximumPoint(void*, void*, void*)
    {
        NOT_DECOMPILED(0x001b3a90);
    }

    // 0x001b3b10
    SWORD McdPlaneGetMassProperties(void*, void*, void*, void*)
    {
        NOT_DECOMPILED(0x001b3b10);
        return 0;
    }

    // 0x001b3c20
    void McdPlaneDebugDraw(void*, void*, void*)
    {
        NOT_DECOMPILED(0x001b3c20);
    }

    // 0x0018a350
    INT McdAggregateIntersect(McdModelPair*, McdIntersectResult*)
    {
        NOT_DECOMPILED(0x0018a350);
        return 0;
    }

    // 0x0018a640
    void McdAggregateTypeFunction()
    {
        NOT_DECOMPILED(0x0018a640);
    }

    // 0x001b3d80
    void McdConvexHello(McdModelPair*)
    {
        NOT_DECOMPILED(0x001b3d80);
    }

    // 0x001b3dd0
    void McdConvexGoodbye(McdModelPair*)
    {
        NOT_DECOMPILED(0x001b3dd0);
    }

    // 0x001b5440
    INT McdConvexIntersect(McdModelPair*, McdIntersectResult*)
    {
        NOT_DECOMPILED(0x001b5440);
        return 0;
    }

    // 0x001b5460
    INT McdSphylConvexMeshIntersect(McdModelPair*, McdIntersectResult*)
    {
        NOT_DECOMPILED(0x001b5460);
        return 0;
    }

    // 0x001b5810
    void McdConvexMeshTypeFunction()
    {
        NOT_DECOMPILED(0x001b5810);
    }

    // 0x001b66e0
    INT McdConvexMeshTriangleListIntersect(McdModelPair*, McdIntersectResult*)
    {
        NOT_DECOMPILED(0x001b66e0);
        return 0;
    }

    // 0x001b7e00
    INT McdSphylPlaneIntersect(McdModelPair*, McdIntersectResult*)
    {
        NOT_DECOMPILED(0x001b7e00);
        return 0;
    }

    // 0x001b8180
    INT McdSphylSphereIntersect(McdModelPair*, McdIntersectResult*)
    {
        NOT_DECOMPILED(0x001b8180);
        return 0;
    }

    // 0x001b8420
    INT McdSphylSphylIntersect(McdModelPair*, McdIntersectResult*)
    {
        NOT_DECOMPILED(0x001b8420);
        return 0;
    }

    // 0x001b8750
    INT McdSphylBoxIntersect(McdModelPair*, McdIntersectResult*)
    {
        NOT_DECOMPILED(0x001b8750);
        return 0;
    }

    // 0x001b92e0
    INT McdSphylCylinderIntersect(McdModelPair*, McdIntersectResult*)
    {
        NOT_DECOMPILED(0x001b92e0);
        return 0;
    }

    // 0x001ba310
    INT McdSphylTriangleListIntersect(McdModelPair*, McdIntersectResult*)
    {
        NOT_DECOMPILED(0x001ba310);
        return 0;
    }

    // 0x001ba6b0
    void McdSphylTypeFunction()
    {
        NOT_DECOMPILED(0x001ba6b0);
    }

    // 0x001bc130
    INT McdCylinderTriangleListIntersect(McdModelPair*, McdIntersectResult*)
    {
        NOT_DECOMPILED(0x001bc130);
        return 0;
    }

    // 0x001bd930
    INT McdBoxTriangleListIntersect(McdModelPair*, McdIntersectResult*)
    {
        NOT_DECOMPILED(0x001bd930);
        return 0;
    }

    // 0x001bde60. the point nearest the origin on the segment from Start along Edge, given ToOrigin = -Start. true
    // when it lies inside the segment.
    UBOOL McdClosestPointOnSegment(const FLOAT* ToOrigin, const FLOAT* Edge, const FLOAT* Start, FLOAT* Out)
    {
        const FLOAT Dot = Edge[1] * ToOrigin[1] + Edge[2] * ToOrigin[2] + ToOrigin[0] * Edge[0];
        if (Dot <= 0.f)
        {
            Out[0] = Start[0];
            Out[1] = Start[1];
            Out[2] = Start[2];
            return 0;
        }
        const FLOAT LengthSquared = Edge[0] * Edge[0] + Edge[1] * Edge[1] + Edge[2] * Edge[2];
        if (!(Dot < LengthSquared))
        {
            Out[0] = Start[0] + Edge[0];
            Out[1] = Start[1] + Edge[1];
            Out[2] = Start[2] + Edge[2];
            return 0;
        }
        const FLOAT T = Dot / LengthSquared;
        Out[0] = T * Edge[0] + Start[0];
        Out[1] = T * Edge[1] + Start[1];
        Out[2] = T * Edge[2] + Start[2];
        return 1;
    }

    // 0x001bdfb0. name invented. a sphere of Radius at the origin against a triangle; Edges holds V1 - V0, V2 - V1
    // and V0 - V2. true on a contact, with the position, the normal towards the sphere, the separation and the
    // dimensions of the touching features (3 for the sphere, then 2 face, 1 edge or 0 vertex).
    UBOOL McdSphereTriangleIntersect(const McdUserTriangle* Triangle, FLOAT* Separation, FLOAT* Normal, FLOAT* Position,
        _WORD* Dims, FLOAT Padding, FLOAT Radius, const FLOAT (*Edges)[3], FLOAT Scale)
    {
        const FLOAT Epsilon = Scale * 1e-6f;
        const FLOAT* N = Triangle->Normal;
        const FLOAT* V0 = Triangle->Vertices[0];
        const FLOAT* V1 = Triangle->Vertices[1];
        const FLOAT* V2 = Triangle->Vertices[2];
        const FLOAT Distance = N[2] * V0[2] + N[1] * V0[1] + N[0] * V0[0];
        const FLOAT Gap = fabsf(Distance) - Radius;
        if (Gap > Padding)
            return 0;
        // which side of each edge the origin's projection is on
        const FLOAT Side0 = (V1[0] * V0[2] - V1[2] * V0[0]) * N[1] + (V1[1] * V0[0] - V1[0] * V0[1]) * N[2]
            + (V1[2] * V0[1] - V1[1] * V0[2]) * N[0];
        const FLOAT Side1 = (V1[2] * V2[0] - V1[0] * V2[2]) * N[1] + (V1[0] * V2[1] - V1[1] * V2[0]) * N[2]
            + (V1[1] * V2[2] - V1[2] * V2[1]) * N[0];
        const FLOAT Side2 = (V0[0] * V2[2] - V2[0] * V0[2]) * N[1] + (V2[0] * V0[1] - V0[0] * V2[1]) * N[2]
            + (V0[2] * V2[1] - V2[2] * V0[1]) * N[0];
        if ((Side0 > -Epsilon && Side1 > -Epsilon && Side2 > -Epsilon) || (Side0 < Epsilon && Side1 < Epsilon && Side2 < Epsilon))
        {
            Position[0] = Distance * N[0];
            Position[1] = Distance * N[1];
            Position[2] = Distance * N[2];
            *Dims = 0x203;
            if (!(Triangle->Flags & 2))
            {
                Normal[0] = N[0];
                Normal[1] = N[1];
                Normal[2] = N[2];
                *Separation = -Distance - Radius;
                return 1;
            }
            // a two sided triangle pushes the sphere out the side it is on
            const FLOAT Sign = Distance > 0.f ? -1.f : 1.f;
            Normal[0] = Sign * N[0];
            Normal[1] = Sign * N[1];
            Normal[2] = Sign * N[2];
            *Separation = Gap;
            return 1;
        }
        FLOAT Best = FLT_MAX;
        for (INT i = 0; i < 3; i++)
        {
            const FLOAT* V = Triangle->Vertices[i];
            const FLOAT Start[3] = { V[0], V[1], V[2] };
            const FLOAT ToOrigin[3] = { -Start[0], -Start[1], -Start[2] };
            FLOAT Point[3];
            const UBOOL OnEdge = McdClosestPointOnSegment(ToOrigin, Edges[i], Start, Point);
            const FLOAT DistanceSquared = Point[2] * Point[2] + Point[1] * Point[1] + Point[0] * Point[0];
            if (DistanceSquared < Best)
            {
                Best = DistanceSquared;
                Position[0] = Point[0];
                Position[1] = Point[1];
                Position[2] = Point[2];
                *Dims = static_cast<_WORD>((OnEdge << 8) | 3);
            }
        }
        if (!(Radius * Radius >= Best))
            return 0;
        const FLOAT Length = sqrtf(Best);
        const FLOAT Inverse = 1.f / Length;
        Normal[0] = -Position[0] * Inverse;
        Normal[1] = -Position[1] * Inverse;
        Normal[2] = -Position[2] * Inverse;
        *Separation = Length - Radius;
        return 1;
    }

    // 0x001be320. the sphere against each triangle the list hands out near it, at most 200 contacts.
    INT McdSphereTriangleListIntersect(McdModelPair* Pair, McdIntersectResult* Result)
    {
        McdSphere* Sphere = reinterpret_cast<McdSphere*>(McdModelGetGeometry(Pair->Model1));
        McdTriangleList* List = reinterpret_cast<McdTriangleList*>(McdModelGetGeometry(Pair->Model2));
        McdFramework* Framework = Pair->Model1->Framework;
        const FLOAT Radius = McdSphereGetRadius(Sphere);
        const FLOAT* Center = McdModelGetTransformPtr(Pair->Model1) + 12;
        const FLOAT* ListTM = McdModelGetTransformPtr(Pair->Model2);
        // the list's transform moved so the sphere is at the origin
        FLOAT TM[16];
        McdMatrix4Copy(TM, ListTM);
        TM[12] -= Center[0];
        TM[13] -= Center[1];
        TM[14] -= Center[2];
        const FLOAT Padding = McdModelGetPadding(Pair->Model2) + McdModelGetPadding(Pair->Model1);
        // the xbox allocates the triangles on the stack
        TArray<McdUserTriangle> Triangles;
        Triangles.Add(List->MaxTriangles);
        List->Triangles = &Triangles[0];
        const FLOAT D[3] = { Center[0] - ListTM[12], Center[1] - ListTM[13], Center[2] - ListTM[14] };
        FLOAT LocalCenter[3];
        LocalCenter[0] = D[2] * ListTM[2] + D[1] * ListTM[1] + D[0] * ListTM[0];
        LocalCenter[1] = D[2] * ListTM[6] + D[1] * ListTM[5] + D[0] * ListTM[4];
        LocalCenter[2] = D[2] * ListTM[10] + D[1] * ListTM[9] + D[0] * ListTM[8];
        const INT Count = List->Generator(Pair, List->Triangles, LocalCenter, Padding + Radius, List->MaxTriangles);
        Result->ContactCount = 0;
        Result->Touch = 0;
        Result->Normal[0] = Result->Normal[1] = Result->Normal[2] = 0.f;
        if (!Count)
            return 0;
        McdContact* Contact = Result->Contacts;
        for (INT i = 0; i < Count && Result->ContactCount < 200; i++)
        {
            const McdUserTriangle* Source = &List->Triangles[i];
            FLOAT V[3][3];
            for (INT j = 0; j < 3; j++)
            {
                const FLOAT* P = Source->Vertices[j];
                for (INT k = 0; k < 3; k++)
                    V[j][k] = TM[k] * P[0] + TM[4 + k] * P[1] + TM[8 + k] * P[2] + TM[12 + k];
            }
            FLOAT N[3];
            for (INT k = 0; k < 3; k++)
                N[k] = TM[k] * Source->Normal[0] + TM[4 + k] * Source->Normal[1] + TM[8 + k] * Source->Normal[2];
            McdUserTriangle Triangle;
            Triangle.Vertices[0] = V[0];
            Triangle.Vertices[1] = V[1];
            Triangle.Vertices[2] = V[2];
            Triangle.Normal = N;
            Triangle.Data = Source->Data;
            Triangle.Flags = Source->Flags;
            FLOAT Edges[3][3];
            for (INT k = 0; k < 3; k++)
            {
                Edges[0][k] = V[1][k] - V[0][k];
                Edges[1][k] = V[2][k] - V[1][k];
                Edges[2][k] = V[0][k] - V[2][k];
            }
            FLOAT Separation;
            FLOAT Normal[3];
            FLOAT Position[3];
            _WORD Dims;
            if (!McdSphereTriangleIntersect(&Triangle, &Separation, Normal, Position, &Dims, Padding, Radius, Edges, Framework->Scale))
                continue;
            Contact->Position[0] = Position[0] + Center[0];
            Contact->Position[1] = Position[1] + Center[1];
            Contact->Position[2] = Position[2] + Center[2];
            Contact->Dims = Dims;
            Contact->Normal[0] = Normal[0];
            Contact->Normal[1] = Normal[1];
            Contact->Normal[2] = Normal[2];
            Contact->Separation = Separation;
            Result->Normal[0] += Normal[0];
            Result->Normal[1] += Normal[1];
            Result->Normal[2] += Normal[2];
            Contact->Element2 = Source->Data;
            Contact++;
            Result->ContactCount++;
        }
        FLOAT* RN = Result->Normal;
        const FLOAT LengthSquared = RN[0] * RN[0] + RN[1] * RN[1] + RN[2] * RN[2];
        if (LengthSquared > 0.f)
        {
            const FLOAT Scale = 1.f / sqrtf(LengthSquared);
            RN[0] *= Scale;
            RN[1] *= Scale;
            RN[2] *= Scale;
        }
        else
        {
            RN[0] = 1.f;
            RN[1] = 0.f;
            RN[2] = 0.f;
        }
        Result->Touch = Result->ContactCount > 0;
        return Result->Touch;
    }

    // 0x001be800
    void McdCylinderTypeFunction()
    {
        NOT_DECOMPILED(0x001be800);
    }

    // 0x001bf2f0
    void McdCylinderCylinderUnknownC()
    {
        NOT_DECOMPILED(0x001bf2f0);
    }

    // 0x001c1960
    INT McdCylinderCylinderIntersect(McdModelPair*, McdIntersectResult*)
    {
        NOT_DECOMPILED(0x001c1960);
        return 0;
    }

    // 0x001c1e80
    void McdCylinderSphereUnknownC()
    {
        NOT_DECOMPILED(0x001c1e80);
    }

    // 0x001c1fa0
    INT McdCylinderSphereIntersect(McdModelPair*, McdIntersectResult*)
    {
        NOT_DECOMPILED(0x001c1fa0);
        return 0;
    }

    // 0x001c2810
    INT McdCylinderPlaneIntersect(McdModelPair*, McdIntersectResult*)
    {
        NOT_DECOMPILED(0x001c2810);
        return 0;
    }

    // 0x001c3090
    void McdBoxCylinderUnknownC()
    {
        NOT_DECOMPILED(0x001c3090);
    }

    // 0x001c4410
    INT McdBoxCylinderIntersect(McdModelPair*, McdIntersectResult*)
    {
        NOT_DECOMPILED(0x001c4410);
        return 0;
    }

    // 0x001c4990
    void McdSphereTypeFunction()
    {
        NOT_DECOMPILED(0x001c4990);
    }

    // 0x001c4bd0
    void McdPlaneTypeFunction()
    {
        NOT_DECOMPILED(0x001c4bd0);
    }

    // 0x001c4e30
    void McdBoxTypeFunction()
    {
        NOT_DECOMPILED(0x001c4e30);
    }

    // 0x001e91b0
    void McdSpherePlaneUnknownC()
    {
        NOT_DECOMPILED(0x001e91b0);
    }

    // 0x001e9330
    INT McdSpherePlaneIntersect(McdModelPair*, McdIntersectResult*)
    {
        NOT_DECOMPILED(0x001e9330);
        return 0;
    }

    // 0x001e97a0
    void McdBoxSphereUnknownC()
    {
        NOT_DECOMPILED(0x001e97a0);
    }

    // 0x001e9500. name invented. a sphere at Center in the box's frame against a box of these half extents. Normal
    // points from the sphere to the box; a centre inside the box, or within Padding of it, is pushed out through the
    // nearest face.
    UBOOL McdBoxSphereContact(FLOAT* Normal, const FLOAT* Center, const FLOAT* Radii, FLOAT* Separation, FLOAT* Position,
        _WORD* Dims, FLOAT Padding, FLOAT Radius)
    {
        Normal[0] = Normal[1] = Normal[2] = 0.f;
        FLOAT DistanceSquared = 0.f;
        INT Outside = 0;
        for (INT i = 0; i < 3; i++)
        {
            if (Center[i] > Radii[i])
                Normal[i] = Radii[i] - Center[i];
            else if (-Radii[i] > Center[i])
                Normal[i] = -Radii[i] - Center[i];
            else
                continue;
            Outside++;
            DistanceSquared += Normal[i] * Normal[i];
        }
        const FLOAT Reach = Padding + Radius;
        if (DistanceSquared > Reach * Reach)
            return 0;
        if (DistanceSquared > Padding * Padding)
        {
            *Dims = static_cast<_WORD>((3 - Outside) | 0x300);
            const FLOAT Distance = sqrtf(Normal[0] * Normal[0] + Normal[1] * Normal[1] + Normal[2] * Normal[2]);
            const FLOAT Inverse = 1.f / Distance;
            Normal[0] *= Inverse;
            Normal[1] *= Inverse;
            Normal[2] *= Inverse;
            Position[0] = Normal[0] * Radius + Center[0];
            Position[1] = Normal[1] * Radius + Center[1];
            Position[2] = Normal[2] * Radius + Center[2];
            *Separation = Distance - Radius;
            return 1;
        }
        FLOAT Nearest = FLT_MAX;
        INT Axis = 0;
        FLOAT Sign = 0.f;
        for (INT i = 0; i < 3; i++)
        {
            const FLOAT ToPositive = fabsf(Radii[i] - Center[i]);
            if (ToPositive < Nearest)
            {
                Axis = i;
                Nearest = ToPositive;
                Sign = -1.f;
            }
            const FLOAT ToNegative = fabsf(Radii[i] + Center[i]);
            if (ToNegative < Nearest)
            {
                Axis = i;
                Nearest = ToNegative;
                Sign = 1.f;
            }
        }
        Normal[Axis] = Sign;
        *Separation = fabsf(Center[Axis]) - Radii[Axis] - Radius;
        Position[0] = Radius * Normal[0] + Center[0];
        Position[1] = Radius * Normal[1] + Center[1];
        Position[2] = Radius * Normal[2] + Center[2];
        *Dims = 0x302;
        return 1;
    }

    // 0x001e9890. one contact at most.
    INT McdBoxSphereIntersect(McdModelPair* Pair, McdIntersectResult* Result)
    {
        const FLOAT* BoxTM = McdModelGetTransformPtr(Pair->Model1);
        const FLOAT* SphereTM = McdModelGetTransformPtr(Pair->Model2);
        const FLOAT Padding = McdModelGetPadding(Pair->Model1) + McdModelGetPadding(Pair->Model2);
        McdBox* Box = reinterpret_cast<McdBox*>(McdModelGetGeometry(Pair->Model1));
        McdSphere* Sphere = reinterpret_cast<McdSphere*>(McdModelGetGeometry(Pair->Model2));
        const FLOAT* Radii = McdBoxGetRadii(Box);
        const FLOAT Radius = McdSphereGetRadius(Sphere);
        Result->ContactCount = 0;
        Result->Touch = 0;
        FLOAT Relative[16];
        McdMatrix4RelativeTransform(Relative, SphereTM, BoxTM);
        FLOAT Normal[3];
        FLOAT Position[3];
        FLOAT Separation;
        _WORD Dims;
        if (!McdBoxSphereContact(Normal, Relative + 12, Radii, &Separation, Position, &Dims, Padding, Radius))
            return 0;
        if (Result->ContactMaxCount > 0)
        {
            McdTransformVector(BoxTM, Normal, Result->Normal);
            McdContact* Contact = Result->Contacts;
            Contact->Dims = Dims;
            Contact->Separation = Separation;
            McdTransformPoint(BoxTM, Position, Contact->Position);
            Contact->Normal[0] = Result->Normal[0];
            Contact->Normal[1] = Result->Normal[1];
            Contact->Normal[2] = Result->Normal[2];
            Result->ContactCount = 1;
        }
        Result->Touch = 1;
        return 1;
    }

    // 0x001ea0c0
    void McdBoxPlaneUnknownC()
    {
        NOT_DECOMPILED(0x001ea0c0);
    }

    // 0x001ea200
    INT McdBoxPlaneIntersect(McdModelPair*, McdIntersectResult*)
    {
        NOT_DECOMPILED(0x001ea200);
        return 0;
    }

    // 0x001eada0
    void McdBoxBoxUnknownC()
    {
        NOT_DECOMPILED(0x001eada0);
    }

    // 0x001eb990
    INT McdBoxBoxIntersect(McdModelPair*, McdIntersectResult*)
    {
        NOT_DECOMPILED(0x001eb990);
        return 0;
    }

    // 0x001ebca0
    INT McdSphereSphereIntersect(McdModelPair*, McdIntersectResult*)
    {
        NOT_DECOMPILED(0x001ebca0);
        return 0;
    }

    // 0x001ebee0
    void McdSphereSphereUnknownC()
    {
        NOT_DECOMPILED(0x001ebee0);
    }

    // 0x001f01a0
    void McdConvexMeshTriangleListHook()
    {
        NOT_DECOMPILED(0x001f01a0);
    }

    // 0x001890e0. unlinks a geometry from its owner and frees it.
    void McdGeometryDestroyDefault(void* Ptr)
    {
        McdGeometry* Geometry = static_cast<McdGeometry*>(Ptr);
        McdFramework* Framework = Geometry->Framework;
        if (Framework->Geometries == Geometry)
            Framework->Geometries = Geometry->Next == Geometry ? nullptr : Geometry->Prev;
        Geometry->Prev->Next = Geometry->Next;
        Geometry->Next->Prev = Geometry->Prev;
        MeMemory.DestroyAligned(Geometry);
        Framework->GeometryCount--;
    }

    // 0x00189ad0
    void McdNoOp(void*, void*, void*)
    {
    }

    // 0x0018de30
    void McdNullGetAABB(void*, void*, void*)
    {
        MeFatalError(0, "Attempt to calculate the bounding box of a null geometry (perhaps you inserted it into an McdSpace?)");
    }

    // 0x0018de50
    void McdNullGetBSphere(void*, void*, void*)
    {
        MeFatalError(0, "Attempt to calculate the bounding sphere of a null geometry");
    }

    // 0x0018de70
    void McdNullMaximumPoint(void*, void*, void*)
    {
        MeFatalError(0, "Attempt to calculate a maximum point on a null geometry");
    }

    // 0x0018de90
    SWORD McdNullGetMassProperties(void*, void*, void*, void*)
    {
        MeFatalError(0, "Attempt to calculate mass properties of a null geometry");
        return 0;
    }

    // 0x004322bc. warns about drawing a null geometry only once.
    UBOOL GWarnNullDebugDraw = 1;

    // 0x0018deb0
    void McdNullDebugDraw(void*, void*, void*)
    {
        if (GWarnNullDebugDraw)
            MeWarning(0, "McdNullDebugDraw: Don't know how to draw a Null!");
        GWarnNullDebugDraw = 0;
    }
}

// 0x00188010
static void McdSphereRegisterType(McdFramework* Framework)
{
    McdGeometryRegisterType(Framework, 1, "McdSphere", McdGeometryDestroyDefault, McdSphereGetAABB, McdSphereGetBSphere, McdSphereMaximumPoint, McdSphereGetMassProperties, McdSphereDebugDraw);
}

// 0x00187be0
static void McdBoxRegisterType(McdFramework* Framework)
{
    McdGeometryRegisterType(Framework, 2, "McdBox", McdGeometryDestroyDefault, McdBoxGetAABB, McdBoxGetBSphere, McdBoxMaximumPoint, McdBoxGetMassProperties, McdBoxDebugDraw);
}

// 0x001b3c50
static void McdPlaneRegisterType(McdFramework* Framework)
{
    McdGeometryRegisterType(Framework, 3, "McdPlane", McdGeometryDestroyDefault, McdPlaneGetAABB, McdPlaneGetBSphere, McdPlaneMaximumPoint, McdPlaneGetMassProperties, McdPlaneDebugDraw);
}

// 0x00187550
static void McdCylinderRegisterType(McdFramework* Framework)
{
    McdGeometryRegisterType(Framework, 4, "McdCylinder", McdGeometryDestroyDefault, McdCylinderGetAABB, McdCylinderGetBSphere, McdCylinderMaximumPoint, McdCylinderGetMassProperties, McdCylinderDebugDraw);
}

// 0x0018b0c0
static void McdSphylRegisterType(McdFramework* Framework)
{
    McdGeometryRegisterType(Framework, 5, "McdSphyl", McdGeometryDestroyDefault, McdSphylGetAABB, McdSphylGetBSphere, McdSphylMaximumPoint, McdSphylGetMassProperties, McdNoOp);
}

// 0x00196e00
static void McdTriangleListRegisterType(McdFramework* Framework)
{
    McdGeometryRegisterType(Framework, 6, "McdTriangleList", McdTriangleListDestroy, McdTriangleListGetAABB, McdTriangleListGetBSphere, McdTriangleListMaximumPoint, McdTriangleListGetMassProperties, McdTriangleListDebugDraw);
}

// 0x0018b7f0
void McdConvexMeshRegisterType(McdFramework* Framework)
{
    McdGeometryRegisterType(Framework, 7, "McdConvexMesh", McdConvexMeshDestroy, McdConvexMeshGetAABB, McdConvexMeshGetBSphere, McdConvexMeshMaximumPoint, McdConvexMeshGetMassProperties, McdNoOp);
}

// 0x0018a8b0
void McdAggregateRegisterType(McdFramework* Framework)
{
    McdGeometryRegisterType(Framework, 8, "McdAggregate", McdAggregateDestroy, McdAggregateGetAABB, McdNoOp, McdNoOp, McdAggregateGetMassProperties, McdAggregateDebugDraw);
}

// 0x001ec080
static UBOOL McdSphereSphereRegisterInteraction(McdFramework* Framework)
{
    const McdInteraction Interaction = { nullptr, nullptr, McdSphereSphereIntersect, McdSphereSphereUnknownC, 0, 0, 0 };
    McdFrameworkSetInteraction(Framework, 1, 1, &Interaction);
    return 1;
}

// 0x001ebc50
static UBOOL McdBoxBoxRegisterInteraction(McdFramework* Framework)
{
    const McdInteraction Interaction = { nullptr, nullptr, McdBoxBoxIntersect, McdBoxBoxUnknownC, 0, 1, 0 };
    McdFrameworkSetInteraction(Framework, 2, 2, &Interaction);
    return 1;
}

// 0x001ea370
static UBOOL McdBoxPlaneRegisterInteraction(McdFramework* Framework)
{
    const McdInteraction Interaction = { nullptr, nullptr, McdBoxPlaneIntersect, McdBoxPlaneUnknownC, 0, 1, 0 };
    McdFrameworkSetInteraction(Framework, 2, 3, &Interaction);
    return 1;
}

// 0x001e99c0
static UBOOL McdBoxSphereRegisterInteraction(McdFramework* Framework)
{
    const McdInteraction Interaction = { nullptr, nullptr, McdBoxSphereIntersect, McdBoxSphereUnknownC, 0, 0, 0 };
    McdFrameworkSetInteraction(Framework, 2, 1, &Interaction);
    return 1;
}

// 0x001e94b0
static UBOOL McdSpherePlaneRegisterInteraction(McdFramework* Framework)
{
    const McdInteraction Interaction = { nullptr, nullptr, McdSpherePlaneIntersect, McdSpherePlaneUnknownC, 0, 0, 0 };
    McdFrameworkSetInteraction(Framework, 1, 3, &Interaction);
    return 1;
}

// 0x001c4720
static UBOOL McdBoxCylinderRegisterInteraction(McdFramework* Framework)
{
    const McdInteraction Interaction = { nullptr, nullptr, McdBoxCylinderIntersect, McdBoxCylinderUnknownC, 0, 1, 0 };
    McdFrameworkSetInteraction(Framework, 2, 4, &Interaction);
    return 1;
}

// 0x001c2a10
static UBOOL McdCylinderPlaneRegisterInteraction(McdFramework* Framework)
{
    const McdInteraction Interaction = { nullptr, nullptr, McdCylinderPlaneIntersect, nullptr, 0, 1, 0 };
    McdFrameworkSetInteraction(Framework, 4, 3, &Interaction);
    return 1;
}

// 0x001c20f0
static UBOOL McdCylinderSphereRegisterInteraction(McdFramework* Framework)
{
    const McdInteraction Interaction = { nullptr, nullptr, McdCylinderSphereIntersect, McdCylinderSphereUnknownC, 0, 0, 0 };
    McdFrameworkSetInteraction(Framework, 4, 1, &Interaction);
    return 1;
}

// 0x001c1bd0
static UBOOL McdCylinderCylinderRegisterInteraction(McdFramework* Framework)
{
    const McdInteraction Interaction = { nullptr, nullptr, McdCylinderCylinderIntersect, McdCylinderCylinderUnknownC, 0, 1, 0 };
    McdFrameworkSetInteraction(Framework, 4, 4, &Interaction);
    return 1;
}

// 0x001be7b0
static UBOOL McdSphereTriangleListRegisterInteraction(McdFramework* Framework)
{
    const McdInteraction Interaction = { nullptr, nullptr, McdSphereTriangleListIntersect, nullptr, 0, 1, 0 };
    McdFrameworkSetInteraction(Framework, 1, 6, &Interaction);
    return 1;
}

// 0x001bde10
static UBOOL McdBoxTriangleListRegisterInteraction(McdFramework* Framework)
{
    const McdInteraction Interaction = { nullptr, nullptr, McdBoxTriangleListIntersect, nullptr, 0, 1, 0 };
    McdFrameworkSetInteraction(Framework, 2, 6, &Interaction);
    return 1;
}

// 0x001bc6c0
static UBOOL McdCylinderTriangleListRegisterInteraction(McdFramework* Framework)
{
    const McdInteraction Interaction = { nullptr, nullptr, McdCylinderTriangleListIntersect, nullptr, 0, 1, 0 };
    McdFrameworkSetInteraction(Framework, 4, 6, &Interaction);
    return 1;
}

// 0x001b8130
static UBOOL McdSphylPlaneRegisterInteraction(McdFramework* Framework)
{
    const McdInteraction Interaction = { nullptr, nullptr, McdSphylPlaneIntersect, nullptr, 0, 1, 0 };
    McdFrameworkSetInteraction(Framework, 5, 3, &Interaction);
    return 1;
}

// 0x001b83d0
static UBOOL McdSphylSphereRegisterInteraction(McdFramework* Framework)
{
    const McdInteraction Interaction = { nullptr, nullptr, McdSphylSphereIntersect, nullptr, 0, 1, 0 };
    McdFrameworkSetInteraction(Framework, 5, 1, &Interaction);
    return 1;
}

// 0x001b8700
static UBOOL McdSphylSphylRegisterInteraction(McdFramework* Framework)
{
    const McdInteraction Interaction = { nullptr, nullptr, McdSphylSphylIntersect, nullptr, 0, 1, 0 };
    McdFrameworkSetInteraction(Framework, 5, 5, &Interaction);
    return 1;
}

// 0x001b9290
static UBOOL McdSphylBoxRegisterInteraction(McdFramework* Framework)
{
    const McdInteraction Interaction = { nullptr, nullptr, McdSphylBoxIntersect, nullptr, 0, 1, 0 };
    McdFrameworkSetInteraction(Framework, 5, 2, &Interaction);
    return 1;
}

// 0x001ba2c0
static UBOOL McdSphylCylinderRegisterInteraction(McdFramework* Framework)
{
    const McdInteraction Interaction = { nullptr, nullptr, McdSphylCylinderIntersect, nullptr, 0, 1, 0 };
    McdFrameworkSetInteraction(Framework, 5, 4, &Interaction);
    return 1;
}

// 0x001ba500
static UBOOL McdSphylTriangleListRegisterInteraction(McdFramework* Framework)
{
    const McdInteraction Interaction = { nullptr, nullptr, McdSphylTriangleListIntersect, nullptr, 0, 1, 0 };
    McdFrameworkSetInteraction(Framework, 5, 6, &Interaction);
    return 1;
}

// 0x0018df20
static UBOOL McdConvexMeshConvexMeshRegisterInteraction(McdFramework* Framework)
{
    const McdInteraction Interaction = { McdConvexHello, McdConvexGoodbye, McdConvexIntersect, nullptr, 0, 1, 0 };
    McdFrameworkSetInteraction(Framework, 7, 7, &Interaction);
    return 1;
}

// 0x0018e0b0
static UBOOL McdBoxConvexMeshRegisterInteraction(McdFramework* Framework)
{
    const McdInteraction Interaction = { McdConvexHello, McdConvexGoodbye, McdConvexIntersect, nullptr, 0, 1, 0 };
    McdFrameworkSetInteraction(Framework, 2, 7, &Interaction);
    return 1;
}

// 0x0018e010
static UBOOL McdSphereConvexMeshRegisterInteraction(McdFramework* Framework)
{
    const McdInteraction Interaction = { McdConvexHello, McdConvexGoodbye, McdConvexIntersect, nullptr, 0, 1, 0 };
    McdFrameworkSetInteraction(Framework, 1, 7, &Interaction);
    return 1;
}

// 0x0018e060
static UBOOL McdCylinderConvexMeshRegisterInteraction(McdFramework* Framework)
{
    const McdInteraction Interaction = { McdConvexHello, McdConvexGoodbye, McdConvexIntersect, nullptr, 0, 1, 0 };
    McdFrameworkSetInteraction(Framework, 4, 7, &Interaction);
    return 1;
}

// 0x001b6c70
static UBOOL McdConvexMeshTriangleListRegisterInteraction(McdFramework* Framework)
{
    const McdInteraction Interaction = { nullptr, nullptr, McdConvexMeshTriangleListIntersect, nullptr, 0, 1, 0 };
    McdFrameworkSetInteraction(Framework, 7, 6, &Interaction);
    McdFrameworkAddHook(Framework, McdConvexMeshTriangleListHook);
    return 1;
}

// 0x0018df70
static UBOOL McdConvexMeshPlaneRegisterInteraction(McdFramework* Framework)
{
    const McdInteraction Interaction = { McdConvexHello, McdConvexGoodbye, McdConvexIntersect, nullptr, 0, 1, 0 };
    McdFrameworkSetInteraction(Framework, 7, 3, &Interaction);
    return 1;
}

// 0x0018dfc0
static UBOOL McdSphylConvexMeshRegisterInteraction(McdFramework* Framework)
{
    const McdInteraction Interaction = { nullptr, nullptr, McdSphylConvexMeshIntersect, nullptr, 0, 1, 0 };
    McdFrameworkSetInteraction(Framework, 5, 7, &Interaction);
    return 1;
}

// 0x0018dee0
void McdNullRegisterType(McdFramework* Framework)
{
    McdGeometryRegisterType(Framework, 0, "Null", McdGeometryDestroyDefault, McdNullGetAABB, McdNullGetBSphere, McdNullMaximumPoint,
        McdNullGetMassProperties, McdNullDebugDraw);
}

// 0x001c50e0
static void McdSphereBoxPlaneRegisterTypes(McdFramework* Framework)
{
    McdSphereRegisterType(Framework);
    McdBoxRegisterType(Framework);
    McdPlaneRegisterType(Framework);
}

// 0x0018e1c0
void McdPrimitivesRegisterTypes(McdFramework* Framework)
{
    McdSphereBoxPlaneRegisterTypes(Framework);
    McdCylinderRegisterType(Framework);
    McdTriangleListRegisterType(Framework);
    McdSphylRegisterType(Framework);
}

// 0x001c50b0
static void McdSphereBoxPlaneRegisterInteractions(McdFramework* Framework)
{
    McdSphereSphereRegisterInteraction(Framework);
    McdBoxBoxRegisterInteraction(Framework);
    McdBoxPlaneRegisterInteraction(Framework);
    McdBoxSphereRegisterInteraction(Framework);
    McdSpherePlaneRegisterInteraction(Framework);
}

// 0x0018e140
UBOOL McdPrimitivesRegisterInteractions(McdFramework* Framework)
{
    McdSphereBoxPlaneRegisterInteractions(Framework);
    // 0x001c4df0, 0x001c5090 and 0x001c4e10
    McdFrameworkSetTypeFunction(Framework, 1, McdSphereTypeFunction);
    McdFrameworkSetTypeFunction(Framework, 2, McdBoxTypeFunction);
    McdFrameworkSetTypeFunction(Framework, 3, McdPlaneTypeFunction);
    McdBoxCylinderRegisterInteraction(Framework);
    McdCylinderPlaneRegisterInteraction(Framework);
    McdCylinderSphereRegisterInteraction(Framework);
    McdCylinderCylinderRegisterInteraction(Framework);
    // 0x001bec30
    McdFrameworkSetTypeFunction(Framework, 4, McdCylinderTypeFunction);
    McdSphereTriangleListRegisterInteraction(Framework);
    McdBoxTriangleListRegisterInteraction(Framework);
    McdCylinderTriangleListRegisterInteraction(Framework);
    McdSphylPlaneRegisterInteraction(Framework);
    McdSphylSphereRegisterInteraction(Framework);
    McdSphylSphylRegisterInteraction(Framework);
    McdSphylBoxRegisterInteraction(Framework);
    McdSphylCylinderRegisterInteraction(Framework);
    McdSphylTriangleListRegisterInteraction(Framework);
    // 0x001bab80
    McdFrameworkSetTypeFunction(Framework, 5, McdSphylTypeFunction);
    return 1;
}

// 0x0018e100
UBOOL McdConvexMeshRegisterInteractions(McdFramework* Framework)
{
    McdConvexMeshConvexMeshRegisterInteraction(Framework);
    McdBoxConvexMeshRegisterInteraction(Framework);
    McdSphereConvexMeshRegisterInteraction(Framework);
    McdCylinderConvexMeshRegisterInteraction(Framework);
    McdConvexMeshTriangleListRegisterInteraction(Framework);
    McdConvexMeshPlaneRegisterInteraction(Framework);
    // 0x001b5ba0
    McdFrameworkSetTypeFunction(Framework, 7, McdConvexMeshTypeFunction);
    McdSphylConvexMeshRegisterInteraction(Framework);
    return 1;
}

// 0x0018a7b0. an aggregate meets every type the same way.
static UBOOL McdAggregateRegisterAllInteractions(McdFramework* Framework)
{
    const McdInteraction Interaction = { nullptr, nullptr, McdAggregateIntersect, nullptr, 0, 1, 0 };
    for (INT i = 0; i < Framework->GeometryTypeCount; i++)
        McdFrameworkSetInteraction(Framework, 8, i, &Interaction);
    return 1;
}

// 0x0018a890
void McdAggregateRegisterInteractions(McdFramework* Framework)
{
    McdAggregateRegisterAllInteractions(Framework);
    McdFrameworkSetTypeFunction(Framework, 8, McdAggregateTypeFunction);
}
