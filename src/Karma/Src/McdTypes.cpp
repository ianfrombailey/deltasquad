#include <cfloat>
#include <cmath>
#include <cstring>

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

    // 0x00186e90
    FLOAT McdCylinderGetHalfHeight(McdCylinder* Cylinder)
    {
        return Cylinder->HalfHeight;
    }

    // 0x001871b0. the sphere is centred on the cylinder.
    void McdCylinderGetBSphere(void* Geometry, void* Center, void* Radius)
    {
        FLOAT* C = static_cast<FLOAT*>(Center);
        C[2] = 0.f;
        C[1] = 0.f;
        C[0] = 0.f;
        *static_cast<FLOAT*>(Radius) = static_cast<McdCylinder*>(Geometry)->BoundRadius;
    }

    // the mass properties of a primitive: an identity relative transform, the inertia tensor of a unit mass (3x3) and
    // the volume as the mass
    void McdPrimitiveMassSetup(FLOAT* TM, FLOAT* Inertia)
    {
        memset(Inertia, 0, 9 * sizeof(FLOAT));
        for (INT i = 0; i < 16; i++)
            TM[i] = (i % 5) == 0 ? 1.f : 0.f;
    }

    // 0x001871d0
    SWORD McdCylinderGetMassProperties(void* GeometryPtr, void* TMPtr, void* InertiaPtr, void* MassPtr)
    {
        const McdCylinder* Cylinder = static_cast<McdCylinder*>(GeometryPtr);
        FLOAT* Inertia = static_cast<FLOAT*>(InertiaPtr);
        McdPrimitiveMassSetup(static_cast<FLOAT*>(TMPtr), Inertia);
        const double Radius = Cylinder->Radius;
        const double Height = Cylinder->HalfHeight + Cylinder->HalfHeight;
        const double RadiusSq = Radius * Radius;
        Inertia[0] = Inertia[4] = static_cast<FLOAT>(Height * Height * (1.0 / 12.0) + RadiusSq * 0.25);
        Inertia[8] = static_cast<FLOAT>(RadiusSq * 0.5);
        *static_cast<FLOAT*>(MassPtr) = static_cast<FLOAT>(Height * Radius * Radius * 3.1415927f);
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

    // 0x00187840. the sphere is centred on the box.
    void McdBoxGetBSphere(void* Geometry, void* Center, void* Radius)
    {
        FLOAT* C = static_cast<FLOAT*>(Center);
        C[2] = 0.f;
        C[1] = 0.f;
        C[0] = 0.f;
        *static_cast<FLOAT*>(Radius) = static_cast<McdBox*>(Geometry)->BoundRadius;
    }

    // 0x00187860
    void McdBoxMaximumPoint(void*, void*, void*)
    {
        NOT_DECOMPILED(0x00187860);
    }

    // 0x001879d0
    SWORD McdBoxGetMassProperties(void* GeometryPtr, void* TMPtr, void* InertiaPtr, void* MassPtr)
    {
        const McdBox* Box = static_cast<McdBox*>(GeometryPtr);
        FLOAT* Inertia = static_cast<FLOAT*>(InertiaPtr);
        McdPrimitiveMassSetup(static_cast<FLOAT*>(TMPtr), Inertia);
        const FLOAT X = Box->Radii[0], Y = Box->Radii[1], Z = Box->Radii[2];
        Inertia[0] = (Y * Y + Z * Z) * (1.f / 3.f);
        Inertia[4] = (X * X + Z * Z) * (1.f / 3.f);
        Inertia[8] = (X * X + Y * Y) * (1.f / 3.f);
        *static_cast<FLOAT*>(MassPtr) = Z * Y * X * 8.f;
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
    SWORD McdSphereGetMassProperties(void* GeometryPtr, void* TMPtr, void* InertiaPtr, void* MassPtr)
    {
        const McdSphere* Sphere = static_cast<McdSphere*>(GeometryPtr);
        FLOAT* Inertia = static_cast<FLOAT*>(InertiaPtr);
        McdPrimitiveMassSetup(static_cast<FLOAT*>(TMPtr), Inertia);
        const FLOAT Radius = Sphere->Radius;
        Inertia[0] = Inertia[4] = Inertia[8] = Radius * Radius * 0.4f;
        *static_cast<FLOAT*>(MassPtr) = Radius * Radius * Radius * 4.1887903f;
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

    // 0x00189ae0. Out = M * Inertia * M^T.
    void McdRotateInertia(const FLOAT* M, const FLOAT* Inertia, FLOAT* Out)
    {
        FLOAT Transpose[9], Temp[9];
        for (INT i = 0; i < 3; i++)
            for (INT j = 0; j < 3; j++)
                Transpose[i * 3 + j] = M[j * 3 + i];
        MultiplyMatrix3(Inertia, Transpose, Temp);
        MultiplyMatrix3(M, Temp, Out);
    }

    // the square of D's cross product matrix, scaled by Mass
    void McdOffsetInertia(const FLOAT* D, FLOAT Mass, FLOAT* Out)
    {
        const FLOAT Skew[9] = { 0.f, D[2], -D[1], -D[2], 0.f, D[0], D[1], -D[0], 0.f };
        MultiplyMatrix3(Skew, Skew, Out);
        for (INT i = 0; i < 9; i++)
            Out[i] *= Mass;
    }

    // 0x00189b90. two sets of mass properties as one about their common centre of mass, which becomes OutTM's
    // translation. only the offset terms are scaled by the masses, the inertias are added as they are.
    void McdCombineMassProperties(FLOAT* OutMass, const FLOAT* TM1, const FLOAT* Inertia1, FLOAT Mass1, const FLOAT* TM2,
        const FLOAT* Inertia2, FLOAT Mass2, FLOAT* OutTM, FLOAT* OutInertia)
    {
        const FLOAT Mass = Mass1 + Mass2;
        for (INT i = 0; i < 16; i++)
            OutTM[i] = (i % 5) == 0 ? 1.f : 0.f;
        *OutMass = Mass;
        for (INT i = 12; i < 15; i++)
            OutTM[i] = (Mass1 * TM1[i] + Mass2 * TM2[i]) / Mass;

        // each inertia turned by its transform's rotation
        FLOAT Rotation[9], Rotated1[9], Rotated2[9];
        for (INT i = 0; i < 3; i++)
            for (INT j = 0; j < 3; j++)
                Rotation[i * 3 + j] = TM1[j * 4 + i];
        McdRotateInertia(Rotation, Inertia1, Rotated1);
        for (INT i = 0; i < 3; i++)
            for (INT j = 0; j < 3; j++)
                Rotation[i * 3 + j] = TM2[j * 4 + i];
        McdRotateInertia(Rotation, Inertia2, Rotated2);

        FLOAT D[3], Offset1[9], Offset2[9];
        for (INT i = 0; i < 3; i++)
            D[i] = OutTM[12 + i] - TM1[12 + i];
        McdOffsetInertia(D, Mass1, Offset1);
        for (INT i = 0; i < 3; i++)
            D[i] = OutTM[12 + i] - TM2[12 + i];
        McdOffsetInertia(D, Mass2, Offset2);
        for (INT i = 0; i < 9; i++)
            OutInertia[i] = Rotated2[i] + Rotated1[i] - Offset1[i] - Offset2[i];
    }

    // 0x0018a040. each element's mass is its share of the total, so the result is for a unit mass.
    SWORD McdAggregateGetMassProperties(void* GeometryPtr, void* TMPtr, void* InertiaPtr, void* MassPtr)
    {
        const McdAggregate* Aggregate = static_cast<McdAggregate*>(GeometryPtr);
        FLOAT* TM = static_cast<FLOAT*>(TMPtr);
        FLOAT* Inertia = static_cast<FLOAT*>(InertiaPtr);
        FLOAT* Mass = static_cast<FLOAT*>(MassPtr);
        *Mass = 0.f;
        McdPrimitiveMassSetup(TM, Inertia);

        FLOAT ElementTM[16], ElementInertia[9], ElementMass;
        for (INT i = 0; i < Aggregate->UsedCount; i++)
        {
            McdGeometryGetMassProperties(Aggregate->Elements[i].Geometry, ElementTM, ElementInertia, &ElementMass);
            *Mass += ElementMass;
        }

        const FLOAT InvMass = 1.f / *Mass;
        FLOAT Share = 0.f;
        for (INT i = 0; i < Aggregate->UsedCount; i++)
        {
            FLOAT LocalTM[16];
            for (INT j = 0; j < 16; j++)
                LocalTM[j] = (j % 5) == 0 ? 1.f : 0.f;
            McdGeometryGetMassProperties(Aggregate->Elements[i].Geometry, LocalTM, ElementInertia, &ElementMass);
            MeMatrix4MultiplyMatrix(ElementTM, LocalTM, Aggregate->Elements[i].TM);

            FLOAT NewTM[16], NewInertia[9];
            McdCombineMassProperties(&Share, TM, Inertia, Share, ElementTM, ElementInertia, ElementMass * InvMass, NewTM,
                NewInertia);
            memcpy(TM, NewTM, sizeof(NewTM));
            memcpy(Inertia, NewInertia, sizeof(NewInertia));
        }

        // the upper triangle copied from the lower one
        Inertia[2] = Inertia[6];
        Inertia[1] = Inertia[3];
        Inertia[7] = Inertia[5];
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

    // 0x0018b010. taken as a cylinder whose height also covers part of the end caps.
    SWORD McdSphylGetMassProperties(void* GeometryPtr, void* TMPtr, void* InertiaPtr, void* MassPtr)
    {
        const McdSphyl* Sphyl = static_cast<McdSphyl*>(GeometryPtr);
        FLOAT* Inertia = static_cast<FLOAT*>(InertiaPtr);
        McdPrimitiveMassSetup(static_cast<FLOAT*>(TMPtr), Inertia);
        const double Radius = Sphyl->Radius;
        const double Height = (Radius * 0.67082f + Sphyl->HalfHeight) * 2.0;
        const double RadiusSq = Radius * Radius;
        Inertia[0] = Inertia[4] = static_cast<FLOAT>(Height * Height * (1.0 / 12.0) + RadiusSq * 0.25);
        Inertia[8] = static_cast<FLOAT>(RadiusSq * 0.5);
        *static_cast<FLOAT*>(MassPtr) = static_cast<FLOAT>(Height * Radius * Radius * 3.1415927f);
        return 0;
    }

    // 0x0018b530
    void McdConvexMeshDestroy(void* Geometry)
    {
        McdConvexHullFree(&static_cast<McdConvexMesh*>(Geometry)->Hull);
        McdGeometryDestroyDefault(Geometry);
    }

    // 0x0018b550. the box around the mesh under TM, from its furthest vertex along and against each world axis.
    void McdConvexMeshTransformBox(const McdConvexMesh* Mesh, const FLOAT* TM, FLOAT* Min, FLOAT* Max)
    {
        for (INT i = 0; i < 3; i++)
        {
            FLOAT Axis[3] = { TM[i], TM[4 + i], TM[8 + i] };
            INT Vertex;
            Max[i] = McdConvexMeshSupport(Mesh, Axis, 0, FLT_MAX, &Vertex);
            for (INT k = 0; k < 3; k++)
                Axis[k] *= -1.f;
            Min[i] = McdConvexMeshSupport(Mesh, Axis, 0, FLT_MAX, &Vertex);
        }
        for (INT i = 0; i < 3; i++)
        {
            Min[i] = TM[12 + i] - Min[i] - Mesh->Fatness;
            Max[i] = TM[12 + i] + Max[i] + Mesh->Fatness;
        }
    }

    // 0x0018b660
    void McdConvexMeshGetAABB(void* InstancePtr, void* FinalTM, void*)
    {
        McdGeometryInstance* Instance = static_cast<McdGeometryInstance*>(InstancePtr);
        const McdConvexMesh* Mesh = reinterpret_cast<McdConvexMesh*>(Instance->Geometry);
        McdConvexMeshTransformBox(Mesh, Instance->TM, Instance->Min, Instance->Max);
        if (!FinalTM)
            return;
        FLOAT Min[3], Max[3];
        McdConvexMeshTransformBox(Mesh, static_cast<FLOAT*>(FinalTM), Min, Max);
        for (INT i = 0; i < 3; i++)
        {
            Instance->Min[i] = Instance->Min[i] < Min[i] ? Instance->Min[i] : Min[i];
            Instance->Max[i] = Instance->Max[i] > Max[i] ? Instance->Max[i] : Max[i];
        }
    }

    // 0x0018b760
    void McdConvexMeshGetBSphere(void* Geometry, void* Center, void* Radius)
    {
        const McdConvexMesh* Mesh = static_cast<McdConvexMesh*>(Geometry);
        FLOAT* C = static_cast<FLOAT*>(Center);
        C[0] = Mesh->BoundCenter[0];
        C[1] = Mesh->BoundCenter[1];
        C[2] = Mesh->BoundCenter[2];
        *static_cast<FLOAT*>(Radius) = Mesh->BoundRadius;
    }

    // 0x001b2820. the mesh's vertex furthest along a world direction, in world space.
    void McdConvexMeshSupportPoint(McdGeometryInstance* Instance, const FLOAT* Dir, FLOAT* Out)
    {
        const McdConvexMesh* Mesh = reinterpret_cast<McdConvexMesh*>(Instance->Geometry);
        const FLOAT* TM = Instance->TM;
        const FLOAT Local[3] = {
            TM[1] * Dir[1] + Dir[2] * TM[2] + TM[0] * Dir[0],
            TM[6] * Dir[2] + TM[5] * Dir[1] + TM[4] * Dir[0],
            TM[9] * Dir[1] + Dir[0] * TM[8] + TM[10] * Dir[2],
        };
        INT Vertex;
        McdConvexMeshSupport(Mesh, Local, 0, FLT_MAX, &Vertex);
        const FLOAT* P = Mesh->Hull.Vertices[Vertex].Position;
        for (INT i = 0; i < 3; i++)
            Out[i] = P[2] * TM[8 + i] + P[1] * TM[4 + i] + TM[i] * P[0] + TM[12 + i];
    }

    // 0x0018b790
    void McdConvexMeshMaximumPoint(void* Instance, void* Dir, void* Out)
    {
        McdConvexMeshSupportPoint(static_cast<McdGeometryInstance*>(Instance), static_cast<FLOAT*>(Dir), static_cast<FLOAT*>(Out));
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

    // 0x001b3110. the centre of mass from the volume integrals, and the inertia of a unit mass about it.
    SWORD McdConvexMeshGetMassProperties(void* GeometryPtr, void* TMPtr, void* InertiaPtr, void* MassPtr)
    {
        FLOAT* TM = static_cast<FLOAT*>(TMPtr);
        FLOAT* J = static_cast<FLOAT*>(InertiaPtr);
        FLOAT Moments[3], Second[3], Products[3];
        const FLOAT Volume = McdConvexHullVolumeIntegrals(&static_cast<McdConvexMesh*>(GeometryPtr)->Hull, Moments, Second, Products);
        *static_cast<FLOAT*>(MassPtr) = Volume;
        const FLOAT Inv = 1.f / Volume;
        for (INT i = 0; i < 16; i++)
            TM[i] = i % 5 == 0 ? 1.f : 0.f;
        TM[12] = Moments[0] * Inv;
        TM[13] = Moments[1] * Inv;
        TM[14] = Moments[2] * Inv;
        const FLOAT* R = &TM[12];
        J[0] = (Second[2] + Second[1]) * Inv - (R[2] * R[2] + R[1] * R[1]);
        J[4] = (Second[0] + Second[2]) * Inv - (R[2] * R[2] + R[0] * R[0]);
        J[8] = (Second[0] + Second[1]) * Inv - (R[1] * R[1] + R[0] * R[0]);
        J[1] = J[3] = R[0] * R[1] + -(Products[0] * Inv);
        J[5] = J[7] = R[1] * R[2] + -(Products[1] * Inv);
        J[2] = J[6] = R[0] * R[2] + -(Products[2] * Inv);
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

    // 0x001b92e0
    INT McdSphylCylinderIntersect(McdModelPair*, McdIntersectResult*)
    {
        NOT_DECOMPILED(0x001b92e0);
        return 0;
    }

    // 0x001e6a60. name invented. stores Lo or Hi in Out and returns true when Numerator / Denominator falls
    // below or above them.
    UBOOL McdClampParameter(FLOAT* Out, FLOAT Numerator, FLOAT Denominator, FLOAT Lo, FLOAT Hi)
    {
        if (Denominator * Lo > Numerator)
        {
            *Out = Lo;
            return 1;
        }
        if (Denominator * Hi < Numerator)
        {
            *Out = Hi;
            return 1;
        }
        return 0;
    }

    // 0x001e6b00. name invented. the closest points of the segments P1 + s * D1 (D1 a unit vector, s in Lo1..Hi1)
    // and P2 + t * D2 (t in Lo2..Hi2). for parallel segments it returns false, with the length of s the two share
    // in Overlap.
    UBOOL McdSegmentSegmentClosest(const FLOAT* P1, const FLOAT* D1, FLOAT Lo1, FLOAT Hi1, const FLOAT* P2,
        const FLOAT* D2, FLOAT Lo2, FLOAT Hi2, FLOAT* S, FLOAT* T, FLOAT* Overlap)
    {
        const FLOAT Delta[3] = { P2[0] - P1[0], P2[1] - P1[1], P2[2] - P1[2] };
        const FLOAT B = D2[0] * D2[0] + D2[1] * D2[1] + D2[2] * D2[2];
        const FLOAT Dot = D2[2] * D1[2] + D2[1] * D1[1] + D2[0] * D1[0];
        const FLOAT Det = B - Dot * Dot;
        const FLOAT DA = Delta[0] * D1[0] + Delta[2] * D1[2] + Delta[1] * D1[1];
        const FLOAT DB = Delta[0] * D2[0] + Delta[2] * D2[2] + Delta[1] * D2[1];
        const auto Clamp1 = [Lo1, Hi1](FLOAT X) {
            const FLOAT Low = X < Hi1 ? X : Hi1;
            return Low < Lo1 ? Lo1 : Low;
        };
        if (B * 0.00025f < Det)
        {
            const FLOAT Num1 = DA * B - DB * Dot;
            FLOAT Clamped;
            if (Det * Lo1 > Num1)
                Clamped = Lo1;
            else if (Det * Hi1 < Num1)
                Clamped = Hi1;
            else
            {
                const FLOAT Num2 = DA * Dot - DB;
                if (McdClampParameter(T, Num2, Det, Lo2, Hi2))
                    *S = Clamp1(Dot * *T + DA);
                else
                {
                    const FLOAT Inverse = 1.f / Det;
                    *S = Num1 * Inverse;
                    *T = Inverse * Num2;
                }
                *Overlap = 0.f;
                return 1;
            }
            *S = Clamped;
            const FLOAT Num2 = Dot * *S - DB;
            if (McdClampParameter(T, Num2, B, Lo2, Hi2))
                *S = Clamp1(Dot * *T + DA);
            else
                *T = Num2 / B;
            *Overlap = 0.f;
            return 1;
        }
        const FLOAT Near = Dot > 0.f ? Lo2 : Hi2;
        const FLOAT Far = Dot > 0.f ? Hi2 : Lo2;
        const FLOAT NearS = Near * Dot + DA;
        const FLOAT FarS = Dot * Far + DA;
        if (FarS <= Lo1)
        {
            *S = Lo1;
            *Overlap = 0.f;
            *T = Far;
            return 0;
        }
        if (!(NearS < Hi1))
        {
            *S = Hi1;
            *T = Near;
            *Overlap = 0.f;
            return 0;
        }
        *S = Lo1 < NearS ? NearS : Lo1;
        const FLOAT End = Hi1 < FarS ? Hi1 : FarS;
        *Overlap = End - *S;
        *T = (Dot * *S - DB) / B;
        return 0;
    }

    // 0x001b6dc0. name invented. adds a contact to the result, and a second one Length along Direction when both
    // are given. Position and Normal go through TM when it is given; Direction is used as it is.
    void McdResultAddContact(const FLOAT* Position, const FLOAT* Normal, FLOAT Separation, INT Dims1, INT Dims2,
        const FLOAT* Direction, FLOAT Length, const FLOAT* TM, McdIntersectResult* Result)
    {
        Result->Touch = 1;
        const _WORD Dims = static_cast<_WORD>((Dims2 << 8) | Dims1);
        FLOAT N[3];
        if (TM)
        {
            N[0] = TM[8] * Normal[2] + TM[4] * Normal[1] + TM[0] * Normal[0];
            N[1] = TM[9] * Normal[2] + TM[5] * Normal[1] + TM[1] * Normal[0];
            N[2] = TM[10] * Normal[2] + TM[6] * Normal[1] + TM[2] * Normal[0];
        }
        else
        {
            N[0] = Normal[0];
            N[1] = Normal[1];
            N[2] = Normal[2];
        }
        Result->Normal[0] += N[0];
        Result->Normal[1] += N[1];
        Result->Normal[2] += N[2];
        if (Result->ContactCount >= Result->ContactMaxCount)
            return;
        McdContact* Contact = &Result->Contacts[Result->ContactCount];
        if (TM)
            MeMatrix4TMTransform(Contact->Position, TM, Position);
        else
        {
            Contact->Position[0] = Position[0];
            Contact->Position[1] = Position[1];
            Contact->Position[2] = Position[2];
        }
        Contact->Normal[0] = N[0];
        Contact->Normal[1] = N[1];
        Contact->Normal[2] = N[2];
        Contact->Separation = Separation;
        Contact->Dims = Dims;
        Result->ContactCount++;
        if (Length == 0.f || !Direction || Result->ContactCount >= Result->ContactMaxCount)
            return;
        McdContact* Second = Contact + 1;
        Second->Position[0] = Length * Direction[0] + Contact->Position[0];
        Second->Position[1] = Length * Direction[1] + Contact->Position[1];
        Second->Position[2] = Length * Direction[2] + Contact->Position[2];
        Second->Normal[0] = Contact->Normal[0];
        Second->Normal[1] = Contact->Normal[1];
        Second->Normal[2] = Contact->Normal[2];
        Second->Separation = Separation;
        Second->Dims = Dims;
        Result->ContactCount++;
    }

    // 0x001e6ab0. name invented. clamps Value into Lo..Hi through Out; true when it had to.
    UBOOL McdClampValue(FLOAT* Out, FLOAT Value, FLOAT Lo, FLOAT Hi)
    {
        if (Value < Lo)
        {
            *Out = Lo;
            return 1;
        }
        if (Hi < Value)
        {
            *Out = Hi;
            return 1;
        }
        *Out = Value;
        return 0;
    }

    // 0x001e6e50. name invented. McdSegmentSegmentClosest for two unit directions.
    UBOOL McdUnitSegmentSegmentClosest(const FLOAT* P1, const FLOAT* D1, FLOAT Lo1, FLOAT Hi1, const FLOAT* P2,
        const FLOAT* D2, FLOAT Lo2, FLOAT Hi2, FLOAT* S, FLOAT* T, FLOAT* Overlap)
    {
        const FLOAT Delta[3] = { P2[0] - P1[0], P2[1] - P1[1], P2[2] - P1[2] };
        const FLOAT Dot = D1[2] * D2[2] + D2[1] * D1[1] + D2[0] * D1[0];
        const FLOAT Det = 1.f - Dot * Dot;
        const FLOAT DA = Delta[2] * D1[2] + Delta[1] * D1[1] + Delta[0] * D1[0];
        const FLOAT DB = Delta[0] * D2[0] + Delta[1] * D2[1] + Delta[2] * D2[2];
        const auto Clamp1 = [Lo1, Hi1](FLOAT X) {
            const FLOAT Low = X < Hi1 ? X : Hi1;
            return Low < Lo1 ? Lo1 : Low;
        };
        if (Det > 0.00025f)
        {
            const FLOAT Num1 = DA - DB * Dot;
            FLOAT Clamped;
            if (Det * Lo1 > Num1)
                Clamped = Lo1;
            else if (Det * Hi1 < Num1)
                Clamped = Hi1;
            else
            {
                const FLOAT Num2 = DA * Dot - DB;
                if (McdClampParameter(T, Num2, Det, Lo2, Hi2))
                    *S = Clamp1(Dot * *T + DA);
                else
                {
                    const FLOAT Inverse = 1.f / Det;
                    *S = Num1 * Inverse;
                    *T = Inverse * Num2;
                }
                *Overlap = 0.f;
                return 1;
            }
            *S = Clamped;
            if (McdClampValue(T, Dot * *S - DB, Lo2, Hi2))
                *S = Clamp1(Dot * *T + DA);
            *Overlap = 0.f;
            return 1;
        }
        const FLOAT Near = Dot > 0.f ? Lo2 : Hi2;
        const FLOAT Far = Dot > 0.f ? Hi2 : Lo2;
        const FLOAT NearS = Near * Dot + DA;
        const FLOAT FarS = Dot * Far + DA;
        if (FarS <= Lo1)
        {
            *S = Lo1;
            *Overlap = 0.f;
            *T = Far;
            return 0;
        }
        if (!(NearS < Hi1))
        {
            *S = Hi1;
            *Overlap = 0.f;
            *T = Near;
            return 0;
        }
        *S = Lo1 < NearS ? NearS : Lo1;
        const FLOAT End = Hi1 < FarS ? Hi1 : FarS;
        *Overlap = End - *S;
        *T = Dot * *S - DB;
        return 0;
    }

    // 0x001b6cd0. name invented. the index of the smallest of three values.
    INT McdVector3MinIndex(const FLOAT* V)
    {
        if (V[0] <= V[1] && V[0] <= V[2])
            return 0;
        return V[1] <= V[2] ? 1 : 2;
    }

    // 0x001b6d30. name invented. the point of the segment Center + t * Axis (t in -HalfHeight..HalfHeight) nearest
    // to Point.
    void McdSegmentClosestPoint(const FLOAT* Center, const FLOAT* Axis, FLOAT HalfHeight, const FLOAT* Point, FLOAT* Out)
    {
        FLOAT T = (Point[2] - Center[2]) * Axis[2] + (Point[1] - Center[1]) * Axis[1] + (Point[0] - Center[0]) * Axis[0];
        const FLOAT Low = T < HalfHeight ? T : HalfHeight;
        if (Low < -HalfHeight)
            T = -HalfHeight;
        else if (!(T < HalfHeight))
            T = HalfHeight;
        Out[0] = T * Axis[0] + Center[0];
        Out[1] = T * Axis[1] + Center[1];
        Out[2] = T * Axis[2] + Center[2];
    }

    // 0x001b8180. the sphere against the nearest point of the capsule's segment.
    INT McdSphylSphereIntersect(McdModelPair* Pair, McdIntersectResult* Result)
    {
        const FLOAT* TM1 = McdModelGetTransformPtr(Pair->Model1);
        const FLOAT* TM2 = McdModelGetTransformPtr(Pair->Model2);
        const FLOAT Padding1 = McdModelGetPadding(Pair->Model1);
        const FLOAT Padding2 = McdModelGetPadding(Pair->Model2);
        const McdSphyl* Sphyl = reinterpret_cast<McdSphyl*>(McdModelGetGeometry(Pair->Model1));
        const McdSphere* Sphere = reinterpret_cast<McdSphere*>(McdModelGetGeometry(Pair->Model2));
        const FLOAT Scale = Pair->Model1->Framework->Scale;
        Result->ContactCount = 0;
        Result->Touch = 0;
        const FLOAT* Axis = TM1 + 8;
        FLOAT Closest[3];
        McdSegmentClosestPoint(TM1 + 12, Axis, Sphyl->HalfHeight, TM2 + 12, Closest);
        FLOAT Normal[3] = { Closest[0] - TM2[12], Closest[1] - TM2[13], Closest[2] - TM2[14] };
        FLOAT Dist = Normal[0] * Normal[0] + Normal[1] * Normal[1] + Normal[2] * Normal[2];
        if (Dist <= Scale * Scale * 6.25e-8f)
        {
            // the centre is on the segment: any direction across the axis
            const FLOAT Squares[3] = { Axis[0] * Axis[0], Axis[1] * Axis[1], Axis[2] * Axis[2] };
            FLOAT E[3] = { 0.f, 0.f, 0.f };
            E[McdVector3MinIndex(Squares)] = 1.f;
            Normal[0] = E[2] * Axis[1] - E[1] * Axis[2];
            Normal[1] = E[0] * Axis[2] - E[2] * Axis[0];
            Normal[2] = E[1] * Axis[0] - E[0] * Axis[1];
            MeVector3Normalize(Normal);
            Dist = 0.f;
        }
        else
        {
            const FLOAT Inverse = 1.f / sqrtf(Dist);
            Normal[0] *= Inverse;
            Normal[1] *= Inverse;
            Normal[2] *= Inverse;
            Dist = Inverse * Dist;
        }
        const FLOAT Separation = Dist - (Sphere->Radius + Sphyl->Radius);
        if (Separation < Padding2 + Padding1)
        {
            const FLOAT Offset = -Sphyl->Radius - Separation;
            const FLOAT Position[3] = {
                Normal[0] * Offset + Closest[0],
                Normal[1] * Offset + Closest[1],
                Normal[2] * Offset + Closest[2],
            };
            Result->Normal[0] = 0.f;
            Result->Normal[1] = 0.f;
            Result->Normal[2] = 0.f;
            McdResultAddContact(Position, Normal, Separation, 3, 3, Axis, 0.f, nullptr, Result);
        }
        return Result->Touch;
    }

    // 0x001b8420. the closest points of the two segments; parallel capsules that overlap get a second contact along
    // the first one's axis.
    INT McdSphylSphylIntersect(McdModelPair* Pair, McdIntersectResult* Result)
    {
        const FLOAT* TM1 = McdModelGetTransformPtr(Pair->Model1);
        const FLOAT* TM2 = McdModelGetTransformPtr(Pair->Model2);
        const FLOAT Padding = McdModelGetPadding(Pair->Model2) + McdModelGetPadding(Pair->Model1);
        const McdSphyl* Sphyl1 = reinterpret_cast<McdSphyl*>(McdModelGetGeometry(Pair->Model1));
        const McdSphyl* Sphyl2 = reinterpret_cast<McdSphyl*>(McdModelGetGeometry(Pair->Model2));
        Result->ContactCount = 0;
        Result->Touch = 0;
        const FLOAT* Axis1 = TM1 + 8;
        const FLOAT* Axis2 = TM2 + 8;
        FLOAT S, T, Overlap;
        const UBOOL Skew = McdUnitSegmentSegmentClosest(TM1 + 12, Axis1, -Sphyl1->HalfHeight, Sphyl1->HalfHeight, TM2 + 12,
            Axis2, -Sphyl2->HalfHeight, Sphyl2->HalfHeight, &S, &T, &Overlap);
        const FLOAT Point2[3] = { T * Axis2[0] + TM2[12], T * Axis2[1] + TM2[13], T * Axis2[2] + TM2[14] };
        FLOAT Normal[3] = {
            S * Axis1[0] + TM1[12] - Point2[0],
            S * Axis1[1] + TM1[13] - Point2[1],
            S * Axis1[2] + TM1[14] - Point2[2],
        };
        const FLOAT DistSquared = Normal[0] * Normal[0] + Normal[1] * Normal[1] + Normal[2] * Normal[2];
        FLOAT Dist;
        if (DistSquared <= 6.25e-8f)
        {
            // the segments touch: the normal is across both axes, or across the first and its least used world axis
            Dist = 0.f;
            if (Skew)
            {
                Normal[0] = Axis1[1] * Axis2[2] - Axis2[1] * Axis1[2];
                Normal[1] = Axis2[0] * Axis1[2] - Axis1[0] * Axis2[2];
                Normal[2] = Axis2[1] * Axis1[0] - Axis2[0] * Axis1[1];
            }
            else
            {
                const FLOAT Squares[3] = { Axis1[0] * Axis1[0], Axis1[1] * Axis1[1], Axis1[2] * Axis1[2] };
                FLOAT E[3] = { 0.f, 0.f, 0.f };
                E[McdVector3MinIndex(Squares)] = 1.f;
                Normal[0] = E[2] * Axis1[1] - E[1] * Axis1[2];
                Normal[1] = E[0] * Axis1[2] - E[2] * Axis1[0];
                Normal[2] = E[1] * Axis1[0] - E[0] * Axis1[1];
            }
            MeVector3Normalize(Normal);
        }
        else
        {
            const FLOAT Inverse = 1.f / sqrtf(DistSquared);
            Dist = DistSquared * Inverse;
            Normal[0] *= Inverse;
            Normal[1] *= Inverse;
            Normal[2] *= Inverse;
        }
        const FLOAT Separation = Dist - (Sphyl1->Radius + Sphyl2->Radius);
        if (Separation < Padding)
        {
            const FLOAT Position[3] = {
                Normal[0] * Sphyl2->Radius + Point2[0],
                Normal[1] * Sphyl2->Radius + Point2[1],
                Normal[2] * Sphyl2->Radius + Point2[2],
            };
            Result->Normal[0] = 0.f;
            Result->Normal[1] = 0.f;
            Result->Normal[2] = 0.f;
            McdResultAddContact(Position, Normal, Separation, 3, 3, Axis1, Overlap, nullptr, Result);
        }
        return Result->Touch;
    }

    // 0x001b8750. walks the capsule's segment through the box's regions, in the box's frame: the six slab planes
    // sorted along the segment split it into pieces that are each nearest to one box feature (a vertex, an edge, a
    // face or the inside). stops at the first piece with a closest point. a segment inside the box separates along
    // the face or axis cross that needs the least push.
    INT McdSphylBoxIntersect(McdModelPair* Pair, McdIntersectResult* Result)
    {
        const FLOAT* TM1 = McdModelGetTransformPtr(Pair->Model1);
        const FLOAT* TM2 = McdModelGetTransformPtr(Pair->Model2);
        const FLOAT Padding = McdModelGetPadding(Pair->Model1) + McdModelGetPadding(Pair->Model2);
        const McdSphyl* Sphyl = reinterpret_cast<McdSphyl*>(McdModelGetGeometry(Pair->Model1));
        const McdBox* Box = reinterpret_cast<McdBox*>(McdModelGetGeometry(Pair->Model2));
        Result->ContactCount = 0;
        Result->Touch = 0;
        const FLOAT* WorldAxis = TM1 + 8;
        const FLOAT* R = Box->Radii;
        const FLOAT HalfHeight = Sphyl->HalfHeight;

        // the capsule's axis and centre in the box's frame
        FLOAT A[3], C[3];
        const FLOAT Delta[3] = { TM1[12] - TM2[12], TM1[13] - TM2[13], TM1[14] - TM2[14] };
        for (INT i = 0; i < 3; i++)
        {
            const FLOAT* Row = TM2 + i * 4;
            A[i] = WorldAxis[2] * Row[2] + Row[0] * WorldAxis[0] + WorldAxis[1] * Row[1];
            C[i] = Delta[1] * Row[1] + Delta[2] * Row[2] + Delta[0] * Row[0];
        }

        // each axis's slab as a range of t on the segment, and the feature nearest its start: coordinates outside a
        // slab are fixed at that side, the ones inside are free. with one free axis it is the edge's axis, with two
        // the face's.
        FLOAT Slab[7];
        FLOAT Feature[3];
        INT   FreeCount = 0;
        INT   FeatureAxis = 0;
        INT   NegativeAxes = 0;
        for (INT i = 0; i < 3; i++)
        {
            const FLOAT Start = A[i] * -HalfHeight + C[i];
            if (fabsf(A[i]) <= 0.00025f)
            {
                Slab[i * 2] = -FLT_MAX;
                Slab[i * 2 + 1] = FLT_MAX;
            }
            else
            {
                const FLOAT Inverse = 1.f / A[i];
                Slab[i * 2] = (-R[i] - C[i]) * Inverse;
                Slab[i * 2 + 1] = (R[i] - C[i]) * Inverse;
                if (A[i] < 0.f)
                    NegativeAxes |= 1 << i;
            }
            if (-R[i] > Start)
                Feature[i] = -R[i];
            else if (Start > R[i])
                Feature[i] = R[i];
            else
            {
                FreeCount++;
                if (FreeCount == 1)
                    FeatureAxis = i;
                else if (FreeCount == 2)
                    FeatureAxis = 3 - i - FeatureAxis;
                Feature[i] = 0.f;
            }
        }

        // the planes in the order the segment crosses them (each axis's near side first), then an end marker. those
        // at or before the start are already accounted for.
        INT   Events[7];
        INT   Crossed = 0;
        INT   First = 0;
        FLOAT Previous = -FLT_MAX;
        for (INT k = 0; k < 6; k++)
        {
            const INT Sides = Crossed ^ NegativeAxes;
            FLOAT Best = FLT_MAX;
            INT   BestEvent = 0;
            for (INT i = 2; i >= 0; i--)
            {
                const INT Event = ((Sides >> i) & 1) + i * 2;
                if (!(Best < Slab[Event]) && !(Slab[Event] < Previous))
                {
                    Best = Slab[Event];
                    BestEvent = Event;
                }
            }
            Previous = Best;
            Events[k] = BestEvent;
            Crossed ^= 1 << (BestEvent >> 1);
            if (Best <= -HalfHeight)
                First++;
        }
        Events[6] = 6;
        Slab[6] = FLT_MAX;

        FLOAT T = -HalfHeight;
        FLOAT Normal[3] = { 0.f, 0.f, 0.f };
        INT   Dims = 0;
        FLOAT Length = 0.f;
        const auto PointAt = [&](FLOAT At, FLOAT* Out) {
            Out[0] = A[0] * At + C[0];
            Out[1] = A[1] * At + C[1];
            Out[2] = A[2] * At + C[2];
        };
        const auto ClampT = [HalfHeight](FLOAT X) {
            const FLOAT Low = X < HalfHeight ? X : HalfHeight;
            if (Low < -HalfHeight)
                return -HalfHeight;
            return X < HalfHeight ? X : HalfHeight;
        };
        UBOOL bFound = 0;
        for (INT k = First; k < 7; k++)
        {
            const INT Event = Events[k];
            const FLOAT Diff[3] = { C[0] - Feature[0], C[1] - Feature[1], C[2] - Feature[2] };
            if (!(FreeCount & 2))
            {
                const FLOAT Along = Diff[0] * A[0] + Diff[2] * A[2] + Diff[1] * A[1];
                if (FreeCount == 0)
                {
                    // a vertex: the nearest point of the line to it
                    const FLOAT At = ClampT(-Along);
                    if (At < Slab[Event] - 0.00025f)
                    {
                        Dims = 0;
                        PointAt(At, Normal);
                        Normal[0] -= Feature[0];
                        Normal[1] -= Feature[1];
                        Normal[2] -= Feature[2];
                        bFound = 1;
                    }
                }
                else
                {
                    // an edge: the nearest points of the two lines, or the whole piece when they are parallel
                    const FLOAT Det = 1.f - A[FeatureAxis] * A[FeatureAxis];
                    if (Det <= 0.00025f)
                    {
                        PointAt(T, Normal);
                        Feature[FeatureAxis] = Normal[FeatureAxis];
                        Normal[0] -= Feature[0];
                        Normal[1] -= Feature[1];
                        Normal[2] -= Feature[2];
                        Normal[FeatureAxis] = 0.f;
                        Dims = 1;
                        Length = (Slab[Event] < HalfHeight ? Slab[Event] : HalfHeight) - T;
                        bFound = 1;
                    }
                    else
                    {
                        const FLOAT At = ClampT((Diff[FeatureAxis] * A[FeatureAxis] - Along) * (1.f / Det));
                        if (At < Slab[Event] - 0.00025f)
                        {
                            Dims = 1;
                            PointAt(At, Normal);
                            Feature[FeatureAxis] = Normal[FeatureAxis];
                            Normal[0] -= Feature[0];
                            Normal[1] -= Feature[1];
                            Normal[2] -= Feature[2];
                            Normal[FeatureAxis] = 0.f;
                            bFound = 1;
                        }
                    }
                }
            }
            else if (!(FreeCount & 1))
            {
                // a face: parallel, moving away (nearest here), or moving closer (nearest at the end of the segment
                // when it ends before the next plane)
                const FLOAT Toward = Feature[FeatureAxis] * A[FeatureAxis];
                if (fabsf(Toward) < 0.00025f)
                {
                    Normal[0] = Normal[1] = Normal[2] = 0.f;
                    Normal[FeatureAxis] = C[FeatureAxis] - Feature[FeatureAxis];
                    FLOAT P[3];
                    PointAt(T, P);
                    Feature[0] = P[0] - Normal[0];
                    Feature[1] = P[1] - Normal[1];
                    Feature[2] = P[2] - Normal[2];
                    Dims = 2;
                    Length = (Slab[Event] < HalfHeight ? Slab[Event] : HalfHeight) - T;
                    bFound = 1;
                }
                else if (Toward > 0.f || HalfHeight < Slab[Event])
                {
                    FLOAT P[3];
                    PointAt(Toward > 0.f ? T : HalfHeight, P);
                    const FLOAT Fixed = Feature[FeatureAxis];
                    Feature[0] = P[0];
                    Feature[1] = P[1];
                    Feature[2] = P[2];
                    Feature[FeatureAxis] = Fixed;
                    Normal[0] = P[0] - Feature[0];
                    Normal[1] = P[1] - Feature[1];
                    Normal[2] = P[2] - Feature[2];
                    Dims = 2;
                    bFound = 1;
                }
            }
            else
            {
                // inside the box
                PointAt(T, Feature);
                Length = (Slab[Event] < HalfHeight ? Slab[Event] : HalfHeight) - T;
                bFound = 1;
            }
            if (bFound)
                break;

            // cross the plane: entering a slab frees its axis, leaving fixes it at that side
            T = Slab[Event];
            const INT Axis = Event >> 1;
            const INT Side = Event & 1;
            if (Side == ((NegativeAxes >> Axis) & 1))
            {
                FreeCount++;
                Feature[Axis] = 0.f;
                if (FreeCount == 1)
                    FeatureAxis = Axis;
                else if (FreeCount == 2)
                    FeatureAxis = 3 - Axis - FeatureAxis;
            }
            else
            {
                Feature[Axis] = (FLOAT)(Side * 2 - 1) * R[Axis];
                FreeCount--;
                if (FreeCount == 1)
                    FeatureAxis = 3 - Axis - FeatureAxis;
                else if (FreeCount == 2)
                    FeatureAxis = Axis;
            }
        }
        if (!bFound)
            return 0;

        FLOAT Separation;
        const FLOAT DistSquared = Normal[2] * Normal[2] + Normal[1] * Normal[1] + Normal[0] * Normal[0];
        if (DistSquared > 6.25e-8f)
        {
            const FLOAT Inverse = 1.f / sqrtf(DistSquared);
            Normal[0] *= Inverse;
            Normal[1] *= Inverse;
            Normal[2] *= Inverse;
            Separation = Inverse * DistSquared - Sphyl->Radius;
        }
        else
        {
            // the segment touches the box: the box's faces and the crosses of its axes with the capsule's
            FLOAT Best = -FLT_MAX;
            INT   BestAxis = 0;
            FLOAT Sign = 1.f;
            for (INT i = 0; i < 3; i++)
            {
                const FLOAT Gap = fabsf(C[i]) - (fabsf(A[i]) * HalfHeight + R[i]);
                if (Gap > Best)
                {
                    Best = Gap;
                    BestAxis = i;
                    Sign = C[i] > 0.f ? 1.f : -1.f;
                }
            }
            for (INT i = 0; i < 3; i++)
            {
                const INT J = (1 << i) & 3;
                const INT K = (1 << J) & 3;
                FLOAT Cross[3];
                Cross[i] = 0.f;
                Cross[J] = A[K];
                Cross[K] = -A[J];
                const FLOAT CrossSquared = Cross[2] * Cross[2] + Cross[1] * Cross[1] + Cross[0] * Cross[0];
                if (CrossSquared <= 6.25e-8f)
                    continue;
                const FLOAT Inverse = 1.f / sqrtf(CrossSquared);
                Cross[0] *= Inverse;
                Cross[1] *= Inverse;
                Cross[2] *= Inverse;
                const FLOAT Dist = C[1] * Cross[1] + C[0] * Cross[0] + C[2] * Cross[2];
                const FLOAT Gap = fabsf(Dist) - (fabsf(Cross[2]) * R[2] + fabsf(Cross[1]) * R[1] + fabsf(Cross[0]) * R[0]);
                if (Gap > Best)
                {
                    Best = Gap;
                    BestAxis = i + 3;
                    Normal[0] = Cross[0];
                    Normal[1] = Cross[1];
                    Normal[2] = Cross[2];
                    if (Dist < 0.f)
                    {
                        Normal[0] = Cross[0] * -1.f;
                        Normal[1] = Cross[1] * -1.f;
                        Normal[2] = Cross[2] * -1.f;
                    }
                }
            }
            // a face only sets its own component
            if (BestAxis < 3)
                Normal[BestAxis] = Sign;
            Separation = Best - Sphyl->Radius;
        }
        if (Separation < Padding)
        {
            Result->Normal[0] = 0.f;
            Result->Normal[1] = 0.f;
            Result->Normal[2] = 0.f;
            McdResultAddContact(Feature, Normal, Separation, 3, Dims, WorldAxis, Length, TM2, Result);
        }
        return Result->Touch;
    }

    // 0x001b6f90. name invented. a capsule (Center, unit Axis, HalfHeight, Radius) against a triangle, both in the
    // list's frame; the contacts go through TM into Result. finds the nearest points of the capsule's segment and
    // the triangle: an end over the face, or the closest points to an edge.
    void McdSphylTriangleIntersect(const FLOAT* Center, const FLOAT* Axis, const McdUserTriangle* Triangle,
        FLOAT HalfHeight, FLOAT Radius, const FLOAT* TM, FLOAT Padding, McdIntersectResult* Result)
    {
        FLOAT* const* V = Triangle->Vertices;
        FLOAT Edges[3][3];
        for (INT k = 0; k < 3; k++)
        {
            Edges[0][k] = V[1][k] - V[0][k];
            Edges[1][k] = V[2][k] - V[1][k];
            Edges[2][k] = V[0][k] - V[2][k];
        }
        FLOAT N[3];
        N[0] = Edges[1][2] * Edges[0][1] - Edges[1][1] * Edges[0][2];
        N[1] = Edges[1][0] * Edges[0][2] - Edges[1][2] * Edges[0][0];
        N[2] = Edges[1][1] * Edges[0][0] - Edges[1][0] * Edges[0][1];
        const FLOAT NN = N[0] * N[0] + N[2] * N[2] + N[1] * N[1];
        // each edge crossed with the normal, pointing out of the triangle
        FLOAT Out[3][3];
        FLOAT EdgeDistance[3];
        FLOAT EdgeAxis[3];
        for (INT i = 0; i < 3; i++)
        {
            const FLOAT* E = Edges[i];
            Out[i][0] = N[2] * E[1] - N[1] * E[2];
            Out[i][1] = E[2] * N[0] - N[2] * E[0];
            Out[i][2] = N[1] * E[0] - E[1] * N[0];
            EdgeDistance[i] = (Out[i][0] * Center[0] + Out[i][2] * Center[2] + Out[i][1] * Center[1])
                - (Out[i][2] * V[i][2] + Out[i][1] * V[i][1] + Out[i][0] * V[i][0]);
            EdgeAxis[i] = Out[i][2] * Axis[2] + Out[i][1] * Axis[1] + Out[i][0] * Axis[0];
        }
        const FLOAT Distance = (N[0] * Center[0] + N[2] * Center[2] + N[1] * Center[1])
            - (N[2] * V[0][2] + N[1] * V[0][1] + N[0] * V[0][0]);
        const FLOAT NormalAxis = N[2] * Axis[2] + N[1] * Axis[1] + N[0] * Axis[0];
        const UBOOL Behind = !(Triangle->Flags & 2) && Distance < 0.f;

        FLOAT Dir[3] = { 0.f, 0.f, 0.f };
        FLOAT T = 0.f;
        // the length of a second contact along the axis
        FLOAT Extra = 0.f;
        INT BestEdge = -1;
        INT Dims = 2;
        FLOAT TriPoint[3];
        FLOAT Best;
        // whether each end of the segment lies over the face
        UBOOL LowInside = 1;
        UBOOL HighInside = 1;
        for (INT i = 0; i < 3; i++)
        {
            const FLOAT Reach = EdgeAxis[i] * HalfHeight;
            LowInside = LowInside && EdgeDistance[i] <= Reach;
            HighInside = HighInside && -Reach >= EdgeDistance[i];
        }
        const UBOOL BothInside = LowInside && HighInside;
        if (LowInside || HighInside)
        {
            if (BothInside)
            {
                const FLOAT H = NormalAxis * HalfHeight;
                if (!(NN * 6.25e-8f <= NormalAxis * NormalAxis))
                {
                    // the segment lies along the face
                    if (!(H * H > Distance * Distance))
                    {
                        T = -HalfHeight;
                        Extra = HalfHeight + HalfHeight;
                    }
                }
                else
                {
                    const FLOAT Low = Distance - H;
                    const FLOAT High = H + Distance;
                    T = High * High > Low * Low ? -HalfHeight : HalfHeight;
                }
            }
            else
                T = LowInside ? -HalfHeight : HalfHeight;
            // the end projected onto the face
            const FLOAT P[3] = { T * Axis[0] + Center[0], T * Axis[1] + Center[1], T * Axis[2] + Center[2] };
            const FLOAT Dot = N[2] * (P[2] - V[0][2]) + N[1] * (P[1] - V[0][1]) + N[0] * (P[0] - V[0][0]);
            const FLOAT K = 1.f / NN * Dot;
            for (INT k = 0; k < 3; k++)
            {
                Dir[k] = N[k] * K;
                TriPoint[k] = P[k] - Dir[k];
            }
            Best = K * Dot;
        }
        else
            Best = FLT_MAX;
        // the segment does not reach the face's plane
        const FLOAT NormalAxisSquared = NormalAxis * NormalAxis;
        const UBOOL NoCross = NormalAxisSquared < 6.25e-8f || NormalAxisSquared * HalfHeight * HalfHeight < Distance * Distance;

        UBOOL Skew = 0;
        if (!BothInside)
        {
            for (INT i = 0; i < 3; i++)
            {
                FLOAT S, U, Overlap;
                const UBOOL EdgeSkew = McdSegmentSegmentClosest(Center, Axis, -HalfHeight, HalfHeight, V[i], Edges[i], 0.f,
                    1.f, &S, &U, &Overlap);
                FLOAT D[3];
                FLOAT EdgePoint[3];
                for (INT k = 0; k < 3; k++)
                {
                    EdgePoint[k] = U * Edges[i][k] + V[i][k];
                    D[k] = (S * Axis[k] + Center[k]) - EdgePoint[k];
                }
                const FLOAT DistanceSquared = D[0] * D[0] + D[2] * D[2] + D[1] * D[1];
                const FLOAT Diff = DistanceSquared - Best;
                const UBOOL Close = Diff * Diff < DistanceSquared * DistanceSquared * 2.5e-7f;
                if ((Close ? Overlap != 0.f : Diff < 0.f) || Best == FLT_MAX)
                {
                    Dir[0] = D[0];
                    Dir[1] = D[1];
                    Dir[2] = D[2];
                    TriPoint[0] = EdgePoint[0];
                    TriPoint[1] = EdgePoint[1];
                    TriPoint[2] = EdgePoint[2];
                    Best = DistanceSquared;
                    T = S;
                    Extra = Overlap;
                    BestEdge = i;
                    Skew = EdgeSkew;
                    Dims = U * U == U && Overlap == 0.f ? 0 : 1;
                }
                else if (Close && Extra == 0.f && NoCross)
                {
                    // as near as the face point but elsewhere along the segment: the segment lies on the face
                    Extra = S - T;
                    if (Extra * Extra > 6.25e-8f)
                    {
                        BestEdge = -1;
                        Dims = 2;
                    }
                }
            }
            if (BestEdge >= 0 && !((Triangle->Flags >> (BestEdge + 2)) & 1))
                return;
        }

        FLOAT Length;
        const FLOAT LengthSquared = Dir[2] * Dir[2] + Dir[1] * Dir[1] + Dir[0] * Dir[0];
        if (LengthSquared > 6.25e-8f)
        {
            const FLOAT Inverse = 1.f / sqrtf(LengthSquared);
            Length = LengthSquared * Inverse;
            Dir[0] *= Inverse;
            Dir[1] *= Inverse;
            Dir[2] *= Inverse;
            if (!NoCross)
            {
                // where the axis meets the plane lies inside the triangle: the capsule passes through it
                const FLOAT R = Distance / NormalAxis;
                if (EdgeAxis[0] * R >= EdgeDistance[0] && EdgeAxis[1] * R >= EdgeDistance[1] && EdgeDistance[2] <= EdgeAxis[2] * R)
                {
                    Dir[0] = -Dir[0];
                    Dir[1] = -Dir[1];
                    Dir[2] = -Dir[2];
                    Length = -Length;
                }
            }
            if (Behind && BestEdge < 0 && Length - Radius < Padding)
            {
                Dir[0] = -Dir[0];
                Dir[1] = -Dir[1];
                Dir[2] = -Dir[2];
                Length = -Length - (fabsf(NormalAxis) * HalfHeight + fabsf(NormalAxis) * HalfHeight);
            }
        }
        else
        {
            Length = 0.f;
            if (BestEdge < 0)
            {
                const FLOAT Sign = Distance < 0.f ? -1.f : 1.f;
                Dir[0] = Sign * N[0];
                Dir[1] = Sign * N[1];
                Dir[2] = Sign * N[2];
            }
            else if (Skew)
            {
                const FLOAT* E = Edges[BestEdge];
                Dir[0] = E[1] * Axis[2] - E[2] * Axis[1];
                Dir[1] = E[2] * Axis[0] - Axis[2] * E[0];
                Dir[2] = Axis[1] * E[0] - E[1] * Axis[0];
                if (NormalAxis < 0.f)
                {
                    Dir[0] = -Dir[0];
                    Dir[1] = -Dir[1];
                    Dir[2] = -Dir[2];
                }
            }
            else
            {
                Dir[0] = Out[BestEdge][0];
                Dir[1] = Out[BestEdge][1];
                Dir[2] = Out[BestEdge][2];
            }
            MeVector3Normalize(Dir);
        }

        const FLOAT Separation = Length - Radius;
        if (!(Separation < Padding))
            return;
        const INT First = Result->ContactCount;
        FLOAT WorldAxis[3];
        McdTransformVector(TM, Axis, WorldAxis);
        McdResultAddContact(TriPoint, Dir, Separation, 3, Dims, WorldAxis, Extra, TM, Result);
        if (Extra == 0.f && BothInside)
        {
            // a second contact at the other end when it is also within reach of the face
            const FLOAT Room = Radius - ((Dir[2] * Center[2] + Dir[1] * Center[1] + Dir[0] * Center[0])
                - (Dir[2] * V[0][2] + Dir[1] * V[0][1] + Dir[0] * V[0][0]));
            const FLOAT DA = Dir[0] * Axis[0] + Dir[2] * Axis[2] + Dir[1] * Axis[1];
            FLOAT Other;
            if (DA > 0.00025f || DA < 0.00025f)
            {
                const FLOAT Scaled = DA > 0.00025f ? DA * HalfHeight : -(DA * HalfHeight);
                if (!(Scaled > Room))
                    Other = HalfHeight;
                else if (!(DA * DA * HalfHeight > Room - DA * T))
                    Other = Room / DA;
                else
                    Other = T;
            }
            else
            {
                // exactly at the threshold the xbox reads the BothInside flag's bits as the parameter
                const INT Bits = 1;
                memcpy(&Other, &Bits, sizeof(Other));
            }
            if (Other != T)
            {
                // the xbox adds the world axis to a point in the list's frame
                FLOAT Point[3];
                for (INT k = 0; k < 3; k++)
                    Point[k] = WorldAxis[k] * Other + (Dir[k] * -Radius + Center[k]);
                McdResultAddContact(Point, Dir, Separation, 3, 2, nullptr, 0.f, TM, Result);
            }
        }
        for (INT i = First; i < Result->ContactCount; i++)
            Result->Contacts[i].Element2 = Triangle->Data;
    }

    // 0x001ba310. the capsule against each triangle the list hands out near it.
    INT McdSphylTriangleListIntersect(McdModelPair* Pair, McdIntersectResult* Result)
    {
        const FLOAT* SphylTM = McdModelGetTransformPtr(Pair->Model1);
        const FLOAT* ListTM = McdModelGetTransformPtr(Pair->Model2);
        const FLOAT Padding = McdModelGetPadding(Pair->Model2) + McdModelGetPadding(Pair->Model1);
        McdSphyl* Sphyl = reinterpret_cast<McdSphyl*>(McdModelGetGeometry(Pair->Model1));
        McdTriangleList* List = reinterpret_cast<McdTriangleList*>(McdModelGetGeometry(Pair->Model2));
        Result->ContactCount = 0;
        Result->Touch = 0;
        // the capsule's axis and centre in the list's frame
        FLOAT Axis[3];
        Axis[0] = SphylTM[8] * ListTM[0] + SphylTM[10] * ListTM[2] + ListTM[1] * SphylTM[9];
        Axis[1] = SphylTM[10] * ListTM[6] + SphylTM[9] * ListTM[5] + SphylTM[8] * ListTM[4];
        Axis[2] = SphylTM[10] * ListTM[10] + SphylTM[9] * ListTM[9] + SphylTM[8] * ListTM[8];
        const FLOAT D[3] = { SphylTM[12] - ListTM[12], SphylTM[13] - ListTM[13], SphylTM[14] - ListTM[14] };
        FLOAT Center[3];
        Center[0] = D[1] * ListTM[1] + D[0] * ListTM[0] + D[2] * ListTM[2];
        Center[1] = D[0] * ListTM[4] + D[2] * ListTM[6] + D[1] * ListTM[5];
        Center[2] = D[0] * ListTM[8] + D[2] * ListTM[10] + D[1] * ListTM[9];
        // the xbox allocates the triangles on the stack
        TArray<McdUserTriangle> Triangles;
        Triangles.Add(List->MaxTriangles);
        List->Triangles = &Triangles[0];
        const INT Count = List->Generator(Pair, List->Triangles, Center, Sphyl->HalfHeight + Sphyl->Radius + Padding,
            List->MaxTriangles);
        if (!Count)
            return 0;
        Result->Normal[0] = Result->Normal[1] = Result->Normal[2] = 0.f;
        for (INT i = 0; i < Count; i++)
            McdSphylTriangleIntersect(Center, Axis, &List->Triangles[i], Sphyl->HalfHeight, Sphyl->Radius, ListTM,
                Padding, Result);
        FLOAT* RN = Result->Normal;
        const FLOAT LengthSquared = RN[2] * RN[2] + RN[1] * RN[1] + RN[0] * RN[0];
        if (LengthSquared > 1.44e-14f)
        {
            const FLOAT Scale = 1.f / sqrtf(LengthSquared);
            RN[0] *= Scale;
            RN[1] *= Scale;
            RN[2] *= Scale;
        }
        return Result->Touch;
    }

    // 0x001ba6b0
    void McdSphylTypeFunction()
    {
        NOT_DECOMPILED(0x001ba6b0);
    }

    // the next axis after I, wrapping from z to x
    inline INT McdNextAxis(INT I)
    {
        return (1 << I) & 3;
    }

    // 0x001c4770. 1 / X, or 0 for 0.
    FLOAT McdSafeReciprocal(FLOAT X)
    {
        return X != 0.f ? 1.f / X : 0.f;
    }

    // 0x00186e40
    void McdVector3Scale(FLOAT* Out, FLOAT Scale, const FLOAT* V)
    {
        Out[0] = Scale * V[0];
        Out[1] = Scale * V[1];
        Out[2] = Scale * V[2];
    }

    // 0x001bb770. name invented. V crossed with axis K.
    void McdVectorCrossAxis(FLOAT* Out, const FLOAT* V, INT K)
    {
        const INT A = McdNextAxis(K);
        const INT B = McdNextAxis(A);
        Out[K] = 0.f;
        Out[A] = V[B];
        Out[B] = -V[A];
    }

    // 0x001bb7d0. name invented. axis K crossed with V.
    void McdAxisCrossVector(FLOAT* Out, INT K, const FLOAT* V)
    {
        const INT A = McdNextAxis(K);
        const INT B = McdNextAxis(A);
        Out[K] = 0.f;
        Out[A] = -V[B];
        Out[B] = V[A];
    }

    // 0x001bace0. name invented. clips the segment Start + t * Edge to a cylinder along z of this radius and half
    // height, narrowing TMin and TMax. false when the segment misses it. the narrowed range is not checked for being
    // empty.
    UBOOL McdCylinderClipSegment(const FLOAT* Edge, const FLOAT* Start, FLOAT Radius, FLOAT HalfHeight, FLOAT Scale,
        FLOAT* TMin, FLOAT* TMax)
    {
        // the segment within the radius: A t^2 + 2 B t + C <= 0
        const FLOAT C = Start[1] * Start[1] + Start[0] * Start[0] - Radius * Radius;
        const FLOAT B = Start[0] * Edge[0] + Edge[1] * Start[1];
        const FLOAT A = Edge[1] * Edge[1] + Edge[0] * Edge[0];
        const FLOAT Disc = B * B - A * C;
        if (Disc < 0.f)
            return 0;
        const FLOAT Before = -B - A * *TMax;
        if (Before >= 0.f && Before * Before > Disc)
            return 0;
        const FLOAT After = A * *TMin + B;
        if (After >= 0.f && After * After > Disc)
            return 0;
        const FLOAT Root = sqrtf(Disc);
        const FLOAT Near = -B - Root;
        const FLOAT Far = Root - B;

        // the segment within the height, flipped so that it climbs: Low <= Climb * t <= High
        FLOAT Climb, Height;
        if (Edge[2] < 0.f)
        {
            Climb = -Edge[2];
            Height = Start[2];
        }
        else
        {
            Climb = Edge[2];
            Height = -Start[2];
        }
        const FLOAT Low = Height - HalfHeight;
        if (Climb * *TMax < Low)
            return 0;
        const FLOAT High = Height + HalfHeight;
        if (Climb * *TMin > High)
            return 0;
        const FLOAT FarClimb = Climb * Far;
        const FLOAT LowA = Low * A;
        if (FarClimb < LowA)
            return 0;
        const FLOAT HighA = High * A;
        const FLOAT NearClimb = Climb * Near;
        if (HighA < NearClimb)
            return 0;

        FLOAT NewMin, NewMax;
        if (!(Scale * Scale * 1e-16f <= A))
        {
            // along the axis: inside the radius all the way or not at all
            if (C > 0.f)
                return 0;
            const FLOAT Inverse = McdSafeReciprocal(Climb);
            NewMin = Low * Inverse;
            NewMax = Inverse * High;
        }
        else if (!(Scale * 1e-8f <= fabsf(Climb)))
        {
            // level: inside the height all the way or not at all
            if (fabsf(Start[2]) > HalfHeight)
                return 0;
            const FLOAT Inverse = McdSafeReciprocal(A);
            NewMin = Near * Inverse;
            NewMax = Inverse * Far;
        }
        else
        {
            const FLOAT InvClimb = McdSafeReciprocal(Climb);
            const FLOAT InvA = McdSafeReciprocal(A);
            NewMin = NearClimb < LowA ? InvClimb * Low : Near * InvA;
            NewMax = HighA < FarClimb ? InvClimb * High : InvA * Far;
        }
        if (NewMin > *TMin)
            *TMin = NewMin;
        if (NewMax < *TMax)
            *TMax = NewMax;
        return 1;
    }

    // 0x001bafb0. name invented. adds where a triangle edge enters and leaves the cylinder. the xbox passes the
    // range 0 to 1 in.
    void McdCylinderEdgePoints(FLOAT** Cursor, const FLOAT* Start, FLOAT Radius, FLOAT HalfHeight, FLOAT Scale,
        const FLOAT* Edge)
    {
        FLOAT TMin = 0.f;
        FLOAT TMax = 1.f;
        if (!McdCylinderClipSegment(Edge, Start, Radius, HalfHeight, Scale, &TMin, &TMax))
            return;
        FLOAT* P = *Cursor;
        *Cursor += 3;
        P[0] = TMin * Edge[0] + Start[0];
        P[1] = TMin * Edge[1] + Start[1];
        P[2] = TMin * Edge[2] + Start[2];
        if (TMax < 1.f)
        {
            P = *Cursor;
            *Cursor += 3;
            P[0] = TMax * Edge[0] + Start[0];
            P[1] = TMax * Edge[1] + Start[1];
            P[2] = TMax * Edge[2] + Start[2];
        }
    }

    // 0x001bb0a0. name invented. adds where the cylinder's side lines Radius out along +-H and +-U, then its end
    // rims along H, pass through the triangle. Cross holds V0 x V1, V1 x V2 and V2 x V0, PlaneDistance is N . V0.
    void McdCylinderRimPoints(FLOAT** Cursor, const FLOAT (*Cross)[3], const FLOAT (*Edges)[3], const FLOAT* H,
        const FLOAT* U, FLOAT Radius, FLOAT HalfHeight, const McdUserTriangle* Triangle, FLOAT PlaneDistance)
    {
        const FLOAT* N = Triangle->Normal;
        const UBOOL Negative = N[2] < 0.f;
        if (N[2] != 0.f)
        {
            const FLOAT Inverse = 1.f / N[2];
            const FLOAT* Directions[2] = { H, U };
            for (INT d = 0; d < 2; d++)
            {
                const FLOAT* D = Directions[d];
                // each edge's side of the line, scaled by the radius
                FLOAT Side[3];
                for (INT j = 0; j < 3; j++)
                    Side[j] = (D[0] * Edges[j][1] - D[1] * Edges[j][0]) * Radius;
                const FLOAT Along = (N[2] * D[2] + N[1] * D[1] + D[0] * N[0]) * Radius;
                for (INT s = 0; s < 2; s++)
                {
                    const FLOAT Sign = s == 0 ? 1.f : -1.f;
                    UBOOL Inside = 1;
                    for (INT j = 0; j < 3 && Inside; j++)
                        Inside = ((Cross[j][2] - Sign * Side[j]) < 0.f) == Negative;
                    if (!Inside)
                        continue;
                    const FLOAT T = (PlaneDistance - Sign * Along) * Inverse;
                    if (!(T >= -HalfHeight && T <= HalfHeight))
                        continue;
                    FLOAT* P = *Cursor;
                    P[0] = Sign * (Radius * D[0]);
                    P[1] = Sign * (Radius * D[1]);
                    P[2] = T;
                    *Cursor += 3;
                }
            }
        }

        const FLOAT NH = N[2] * H[2] + N[1] * H[1] + H[0] * N[0];
        const UBOOL Below = NH < 0.f;
        if (NH == 0.f)
            return;
        const FLOAT Inverse = 1.f / NH;
        FLOAT Side[3], Offset[3];
        for (INT j = 0; j < 3; j++)
        {
            Side[j] = Cross[j][2] * H[2] + Cross[j][1] * H[1] + H[0] * Cross[j][0];
            Offset[j] = (Edges[j][1] * H[0] - H[1] * Edges[j][0]) * HalfHeight;
        }
        const FLOAT Rise = N[2] * HalfHeight;
        // the top rim, then the bottom one
        for (INT s = 0; s < 2; s++)
        {
            const FLOAT Sign = s == 0 ? 1.f : -1.f;
            UBOOL Inside = 1;
            for (INT j = 0; j < 3 && Inside; j++)
                Inside = ((Side[j] + Sign * Offset[j]) < 0.f) == Below;
            if (!Inside)
                continue;
            const FLOAT S = (PlaneDistance - Sign * Rise) * Inverse;
            if (!(S >= -Radius && S <= Radius))
                continue;
            FLOAT* P = *Cursor;
            McdVector3Scale(P, S, H);
            P[2] += Sign * HalfHeight;
            *Cursor += 3;
        }
    }

    // 0x001bb830. name invented. a cylinder along z of this radius and half height at the origin against a triangle;
    // Edges holds V1 - V0, V2 - V1 and V0 - V2. tests the triangle normal, the cylinder's axis and the axis crossed
    // with each edge, and keeps the one the shapes are furthest apart on. true when contact points were found.
    // triangle flag 1 takes the normal from that axis, otherwise it is always the triangle's.
    UBOOL McdCylinderTriangleIntersect(FLOAT* Separation, FLOAT* Normal, FLOAT* Depth, FLOAT** Cursor, _WORD* Dims,
        FLOAT Padding, FLOAT Radius, FLOAT HalfHeight, const McdUserTriangle* Triangle, FLOAT Scale,
        const FLOAT (*Edges)[3])
    {
        const FLOAT PadSquared = Padding * Padding;
        const FLOAT* N = Triangle->Normal;
        const FLOAT* V0 = Triangle->Vertices[0];
        // H is the normal's level direction, U is H turned a quarter about the axis
        FLOAT U[3] = { -N[1], N[0], 0.f };
        FLOAT H[3];
        const FLOAT LevelSquared = U[1] * U[1] + U[0] * U[0];
        if (static_cast<double>(LevelSquared) < 1e-15)
        {
            U[0] = 0.f;
            U[1] = 1.f;
            U[2] = 0.f;
            H[0] = 1.f;
            H[1] = 0.f;
        }
        else
        {
            const FLOAT Length = sqrtf(LevelSquared);
            if (Length != 0.f)
            {
                const FLOAT Inverse = 1.f / Length;
                U[0] *= Inverse;
                U[1] *= Inverse;
                U[2] = Inverse * 0.f;
            }
            H[0] = U[1];
            H[1] = -U[0];
        }
        H[2] = 0.f;

        const FLOAT Extent = fabsf(H[1] * N[1] + H[0] * N[0] + N[2] * 0.f) * Radius + fabsf(N[2]) * HalfHeight;
        const FLOAT Distance = N[2] * V0[2] + N[1] * V0[1] + N[0] * V0[0];
        FLOAT Best = fabsf(Distance) - Extent;
        FLOAT Sign = Distance > 0.f ? -1.f : 1.f;
        // 0xc is the triangle normal, 0xb the cylinder's axis, 8 | i the axis crossed with edge i
        BYTE Axis = 0xc;
        if (Best > Padding)
            return 0;
        if (!(Triangle->Flags & 2) && Sign < 0.f)
        {
            // behind a one sided triangle: pushed out through its front
            Sign = 1.f;
            Best = -Best - (Extent + Extent);
        }
        Normal[0] = Sign * N[0];
        Normal[1] = Sign * N[1];
        Normal[2] = Sign * N[2];
        *Depth = Normal[2] * V0[2] + Normal[1] * V0[1] + Normal[0] * V0[0] - Best;
        const FLOAT NormalAxis = Normal[2] * Normal[2];
        *Dims = static_cast<_WORD>((NormalAxis > 0.999999f ? 2 : NormalAxis < 1e-6f ? 3 : 1) | 0x200);

        // the cylinder's axis
        FLOAT Min = V0[2];
        FLOAT Max = V0[2];
        for (INT v = 1; v < 3; v++)
        {
            const FLOAT Z = Triangle->Vertices[v][2];
            if (Z < Min)
                Min = Z;
            if (Max < Z)
                Max = Z;
        }
        const FLOAT Mid = (Min + Max) * 0.5f;
        const FLOAT Gap = fabsf(Mid) - ((Max - Min) * 0.5f + HalfHeight);
        if (Gap - Best > Padding)
        {
            Sign = Mid > 0.f ? -1.f : 1.f;
            Axis = 0xb;
            Best = Gap;
            if (Gap > Padding)
                return 0;
        }

        // the axis crossed with the edges
        FLOAT LengthSquared[3];
        FLOAT AbsZ[3];
        for (INT i = 0; i < 3; i++)
        {
            LengthSquared[i] = Edges[i][0] * Edges[i][0] + Edges[i][1] * Edges[i][1] + Edges[i][2] * Edges[i][2];
            AbsZ[i] = fabsf(Edges[i][2]);
        }
        FLOAT BestScale = 1.f;
        FLOAT BestDepth = 0.f;
        for (INT i = 0; i < 3; i++)
        {
            const FLOAT* E = Edges[i];
            const FLOAT* Other = Edges[McdNextAxis(i)];
            const FLOAT* V = Triangle->Vertices[i];
            const FLOAT Half = (Other[0] * E[1] - Other[1] * E[0]) * 0.5f;
            const FLOAT Center = V[0] * E[1] - V[1] * E[0] + Half;
            const FLOAT AxisSquared = LengthSquared[i] - AbsZ[i] * AbsZ[i];
            if (!(AxisSquared > PadSquared))
                continue;
            const FLOAT Inverse = 1.f / sqrtf(AxisSquared);
            const FLOAT Projected = fabsf(Center) * Inverse;
            const FLOAT Reach = fabsf(Half) * Inverse;
            const FLOAT EdgeGap = Projected - (Reach + Radius);
            if (!(EdgeGap - Best > Padding))
                continue;
            Best = EdgeGap;
            Sign = Center > 0.f ? -1.f : 1.f;
            Axis = static_cast<BYTE>(i | 8);
            BestDepth = Reach - Projected;
            BestScale = Inverse;
            if (EdgeGap > Padding)
                return 0;
        }

        *Separation = Best;
        FLOAT* const Start = *Cursor;
        if (Triangle->Flags & 1)
        {
            if ((Axis & 3) == 3)
            {
                Normal[0] = Normal[1] = 0.f;
                Normal[2] = Sign;
                *Depth = -HalfHeight;
                H[0] = 1.f;
                H[1] = H[2] = 0.f;
                U[0] = U[2] = 0.f;
                U[1] = Sign;
                // the triangle vertices touching the end
                const INT Count = (V0[2] - Min <= Padding) + (Triangle->Vertices[1][2] - Min <= Padding)
                    + (Triangle->Vertices[2][2] - Min <= Padding);
                *Dims = static_cast<_WORD>(((Count << 8) - 0x100) | 2);
            }
            else if (Axis != 0xc)
            {
                FLOAT Turned[3];
                McdVectorCrossAxis(Turned, Edges[Axis & 3], 2);
                H[0] = BestScale * Turned[0];
                H[1] = BestScale * Turned[1];
                H[2] = BestScale * Turned[2];
                McdAxisCrossVector(U, 2, H);
                Normal[0] = H[0] * Sign;
                Normal[2] = H[2] * Sign;
                Normal[1] = H[1] * Sign;
                *Depth = BestDepth;
                *Dims = 0x103;
            }
        }

        FLOAT Cross[3][3];
        for (INT i = 0; i < 3; i++)
        {
            const FLOAT* A = Triangle->Vertices[i];
            const FLOAT* B = Triangle->Vertices[McdNextAxis(i)];
            Cross[i][0] = B[2] * A[1] - A[2] * B[1];
            Cross[i][1] = A[2] * B[0] - A[0] * B[2];
            Cross[i][2] = A[0] * B[1] - B[0] * A[1];
        }
        const FLOAT PlaneDistance = N[2] * V0[2] + N[1] * V0[1] + N[0] * V0[0];
        McdCylinderRimPoints(Cursor, Cross, Edges, H, U, Radius, HalfHeight, Triangle, PlaneDistance);
        for (INT i = 0; i < 3; i++)
            if (Triangle->Flags & (4 << i))
                McdCylinderEdgePoints(Cursor, Triangle->Vertices[i], Radius, HalfHeight, Scale, Edges[i]);
        return *Cursor != Start;
    }

    // 0x001bc130. the cylinder against each triangle the list hands out near it, at most 400 contacts.
    INT McdCylinderTriangleListIntersect(McdModelPair* Pair, McdIntersectResult* Result)
    {
        McdCylinder* Cylinder = reinterpret_cast<McdCylinder*>(McdModelGetGeometry(Pair->Model1));
        McdTriangleList* List = reinterpret_cast<McdTriangleList*>(McdModelGetGeometry(Pair->Model2));
        McdFramework* Framework = Pair->Model1->Framework;
        const FLOAT Padding = McdModelGetPadding(Pair->Model2) + McdModelGetPadding(Pair->Model1);
        Result->ContactCount = 0;
        Result->Touch = 0;
        const FLOAT Radius = Cylinder->Radius;
        const FLOAT HalfHeight = McdCylinderGetHalfHeight(Cylinder);
        const FLOAT* CylinderTM = McdModelGetTransformPtr(Pair->Model1);
        const FLOAT* ListTM = McdModelGetTransformPtr(Pair->Model2);
        FLOAT BoundCenter[3];
        FLOAT BoundRadius;
        McdCylinderGetBSphere(Cylinder, BoundCenter, &BoundRadius);
        BoundRadius += Padding;
        const FLOAT D[3] = { CylinderTM[12] - ListTM[12], CylinderTM[13] - ListTM[13], CylinderTM[14] - ListTM[14] };
        FLOAT LocalCenter[3];
        LocalCenter[0] = D[2] * ListTM[2] + D[1] * ListTM[1] + D[0] * ListTM[0];
        LocalCenter[1] = D[2] * ListTM[6] + D[1] * ListTM[5] + D[0] * ListTM[4];
        LocalCenter[2] = D[2] * ListTM[10] + D[1] * ListTM[9] + D[0] * ListTM[8];
        // the xbox allocates the triangles on the stack
        TArray<McdUserTriangle> Triangles;
        Triangles.Add(List->MaxTriangles);
        List->Triangles = &Triangles[0];
        // the padding is added to the bound twice
        const INT Count = List->Generator(Pair, List->Triangles, LocalCenter, BoundRadius + Padding, List->MaxTriangles);
        Result->Normal[0] = Result->Normal[1] = Result->Normal[2] = 0.f;
        if (!Count)
            return 0;
        // the list's transform in the cylinder's frame
        FLOAT TM[16];
        McdMatrix4RelativeTransform(TM, ListTM, CylinderTM);
        for (INT i = 0; i < Count && Result->ContactCount < 400; i++)
        {
            const McdUserTriangle* Source = &List->Triangles[i];
            FLOAT V[3][3];
            for (INT j = 0; j < 3; j++)
                McdTransformPoint(TM, Source->Vertices[j], V[j]);
            FLOAT N[3];
            McdTransformVector(TM, Source->Normal, N);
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
            FLOAT Points[18][3];
            FLOAT* Cursor = Points[0];
            FLOAT Separation;
            FLOAT Normal[3];
            FLOAT Depth;
            _WORD Dims;
            if (!McdCylinderTriangleIntersect(&Separation, Normal, &Depth, &Cursor, &Dims, Padding, Radius, HalfHeight,
                    &Triangle, Framework->Scale, Edges))
                continue;
            FLOAT WorldNormal[3];
            McdTransformVector(CylinderTM, Normal, WorldNormal);
            // a one sided triangle never pushes the cylinder through its back
            if (!(Triangle.Flags & 2) && N[0] * Normal[0] + N[1] * Normal[1] + N[2] * Normal[2] < 0.f)
            {
                WorldNormal[0] = -WorldNormal[0];
                WorldNormal[1] = -WorldNormal[1];
                WorldNormal[2] = -WorldNormal[2];
            }
            for (const FLOAT* P = Points[0]; P != Cursor && Result->ContactCount < 400; P += 3)
            {
                McdContact* Contact = &Result->Contacts[Result->ContactCount++];
                McdTransformPoint(CylinderTM, P, Contact->Position);
                Contact->Dims = Dims;
                Contact->Separation = Separation;
                Contact->Element2 = Source->Data;
                Contact->Normal[0] = WorldNormal[0];
                Contact->Normal[1] = WorldNormal[1];
                Contact->Normal[2] = WorldNormal[2];
            }
            Result->Normal[0] += WorldNormal[0];
            Result->Normal[1] += WorldNormal[1];
            Result->Normal[2] += WorldNormal[2];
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

    // 0x001bc710. name invented. clips the segment Start + t * Edge to the box of these half extents, narrowing
    // TMin and TMax; InvEdge holds 1 / Edge (0 where Edge is 0). false when nothing is left.
    UBOOL McdBoxClipSegment(const FLOAT* Radii, const FLOAT* InvEdge, const FLOAT* Edge, FLOAT* TMin, FLOAT* TMax,
        const FLOAT* Start, FLOAT Epsilon)
    {
        for (INT i = 0; i < 3; i++)
        {
            if (fabsf(Edge[i]) < Epsilon)
            {
                if (fabsf(Start[i]) > Radii[i])
                    return 0;
                continue;
            }
            const FLOAT Center = -(Start[i] * InvEdge[i]);
            const FLOAT Width = fabsf(InvEdge[i]) * Radii[i];
            const FLOAT Low = Center - Width;
            const FLOAT High = Center + Width;
            if (Low > *TMin)
                *TMin = Low;
            if (High < *TMax)
                *TMax = High;
            if (*TMax < *TMin)
                return 0;
        }
        return 1;
    }

    // 0x001bc7c0. name invented. adds where a triangle edge enters and leaves the box.
    void McdBoxEdgePoints(const FLOAT* InvEdge, const FLOAT* Radii, FLOAT Epsilon, const FLOAT* Edge, const FLOAT* Start,
        FLOAT** Cursor)
    {
        FLOAT TMin = 0.f;
        FLOAT TMax = 1.f;
        if (!McdBoxClipSegment(Radii, InvEdge, Edge, &TMin, &TMax, Start, Epsilon))
            return;
        FLOAT* P = *Cursor;
        *Cursor += 3;
        P[0] = TMin * Edge[0] + Start[0];
        P[1] = TMin * Edge[1] + Start[1];
        P[2] = TMin * Edge[2] + Start[2];
        if (TMax < 1.f)
        {
            P = *Cursor;
            *Cursor += 3;
            P[0] = TMax * Edge[0] + Start[0];
            P[1] = TMax * Edge[1] + Start[1];
            P[2] = TMax * Edge[2] + Start[2];
        }
    }

    // 0x001bc8a0. name invented. adds where the four box edges along axis K pass through the triangle. Cross holds
    // V0 x V1, V1 x V2 and V2 x V0, PlaneDistance is N . V0.
    void McdBoxEdgesThroughTriangle(FLOAT** Cursor, INT K, const FLOAT (*Edges)[3], const FLOAT (*Cross)[3],
        FLOAT PlaneDistance, const McdUserTriangle* Triangle, const FLOAT* Radii)
    {
        const INT A = McdNextAxis(K);
        const INT B = McdNextAxis(A);
        const FLOAT* N = Triangle->Normal;
        const FLOAT Limit = Radii[K];
        const FLOAT Inverse = N[K] != 0.f ? 1.f / N[K] : 0.f;
        const UBOOL Negative = N[K] < 0.f;
        // each edge crossed with axis K, scaled by the box
        FLOAT P[3][3];
        for (INT j = 0; j < 3; j++)
        {
            P[j][A] = Edges[j][B] * Radii[A];
            P[j][B] = -Edges[j][A] * Radii[B];
        }
        const FLOAT QA = N[A] * Radii[A];
        const FLOAT QB = N[B] * Radii[B];
        static const FLOAT Corners[4][2] = { { 1.f, 1.f }, { 1.f, -1.f }, { -1.f, -1.f }, { -1.f, 1.f } };
        for (INT c = 0; c < 4; c++)
        {
            const FLOAT SA = Corners[c][0];
            const FLOAT SB = Corners[c][1];
            UBOOL Inside = 1;
            for (INT j = 0; j < 3 && Inside; j++)
                Inside = ((Cross[j][K] - SA * P[j][A] - SB * P[j][B]) < 0.f) == Negative;
            if (!Inside)
                continue;
            const FLOAT T = (PlaneDistance - SA * QA - SB * QB) * Inverse;
            if (!(T >= -Limit && T <= Limit))
                continue;
            FLOAT* Point = *Cursor;
            Point[K] = T;
            Point[A] = SA * Radii[A];
            Point[B] = SB * Radii[B];
            *Cursor += 3;
        }
    }

    // 0x001bcdb0. name invented. the contact points of a box and a triangle: the enabled triangle edges (flags 4, 8
    // and 0x10) clipped to the box, then the box edges through the triangle.
    void McdBoxTrianglePoints(FLOAT** Cursor, const FLOAT* Radii, const McdUserTriangle* Triangle,
        const FLOAT (*Edges)[3], FLOAT Scale)
    {
        for (INT i = 0; i < 3; i++)
        {
            if (!(Triangle->Flags & (4 << i)))
                continue;
            FLOAT Inverse[3];
            for (INT j = 0; j < 3; j++)
                Inverse[j] = Edges[i][j] != 0.f ? 1.f / Edges[i][j] : 0.f;
            McdBoxEdgePoints(Inverse, Radii, Scale * 1e-6f, Edges[i], Triangle->Vertices[i], Cursor);
        }
        FLOAT Cross[3][3];
        for (INT i = 0; i < 3; i++)
        {
            const FLOAT* U = Triangle->Vertices[i];
            const FLOAT* V = Triangle->Vertices[McdNextAxis(i)];
            Cross[i][0] = U[1] * V[2] - U[2] * V[1];
            Cross[i][1] = U[2] * V[0] - U[0] * V[2];
            Cross[i][2] = U[0] * V[1] - V[0] * U[1];
        }
        const FLOAT* N = Triangle->Normal;
        const FLOAT* V0 = Triangle->Vertices[0];
        const FLOAT PlaneDistance = N[2] * V0[2] + N[1] * V0[1] + V0[0] * N[0];
        for (INT k = 0; k < 3; k++)
            if (N[k] != 0.f)
                McdBoxEdgesThroughTriangle(Cursor, k, Edges, Cross, PlaneDistance, Triangle, Radii);
    }

    // 0x001bd130. name invented. a box of these half extents at the origin against a triangle; Edges holds V1 - V0,
    // V2 - V1 and V0 - V2. tests the triangle normal, the box axes and each box axis crossed with each edge, and
    // keeps the one the shapes are furthest apart on. true when contact points were found. triangle flag 1 takes
    // the normal from that axis, otherwise it is always the triangle's.
    UBOOL McdBoxTriangleIntersect(FLOAT* Separation, FLOAT* Normal, FLOAT* Depth, FLOAT** Cursor, _WORD* Dims,
        FLOAT Padding, const FLOAT* Radii, const McdUserTriangle* Triangle, const FLOAT (*Edges)[3], FLOAT Scale)
    {
        const FLOAT Pad = Padding < 0.f ? 0.f : Padding;
        const FLOAT PadSquared = Pad * Pad;
        FLOAT BestScale = 1.f;
        const FLOAT* N = Triangle->Normal;
        const FLOAT* V0 = Triangle->Vertices[0];
        const FLOAT AbsN[3] = { fabsf(N[0]), fabsf(N[1]), fabsf(N[2]) };
        const FLOAT Extent = AbsN[2] * Radii[2] + AbsN[1] * Radii[1] + AbsN[0] * Radii[0];
        const FLOAT Distance = N[2] * V0[2] + N[1] * V0[1] + N[0] * V0[0];
        FLOAT Best = fabsf(Distance) - Extent;
        FLOAT BestDepth = -fabsf(Distance);
        FLOAT Sign = Distance > 0.f ? -1.f : 1.f;
        // 3 is the triangle normal, 0xc | i box axis i, i << 2 | j box axis j crossed with edge i
        BYTE Axis = 3;
        if (Best > Padding)
            return 0;
        if (!(Triangle->Flags & 2) && Sign < 0.f)
        {
            // behind a one sided triangle: pushed out through its front
            Sign = 1.f;
            Best = -Best - (Extent + Extent);
        }
        Normal[0] = Sign * N[0];
        Normal[1] = Sign * N[1];
        Normal[2] = Sign * N[2];
        *Depth = Normal[2] * V0[2] + Normal[1] * V0[1] + Normal[0] * V0[0];
        *Dims = static_cast<_WORD>(((AbsN[2] < 0.0001f) + (AbsN[1] < 0.0001f) + (AbsN[0] < 0.0001f)) | 0x200);

        // box axes not already close to the normal
        const FLOAT Limit = 1.f - Padding;
        FLOAT Min[3];
        for (INT i = 0; i < 3; i++)
        {
            if (fabsf(N[i]) > Limit)
                continue;
            Min[i] = V0[i];
            FLOAT Max = V0[i];
            for (INT v = 1; v < 3; v++)
            {
                const FLOAT X = Triangle->Vertices[v][i];
                if (X < Min[i])
                    Min[i] = X;
                if (Max < X)
                    Max = X;
            }
            const FLOAT Mid = (Max + Min[i]) * 0.5f;
            const FLOAT Gap = fabsf(Mid) - ((Max - Min[i]) * 0.5f + Radii[i]);
            if (Gap > Best)
            {
                Best = Gap;
                BestDepth = -Radii[i] - Gap;
                Sign = Mid > 0.f ? -1.f : 1.f;
                Axis = static_cast<BYTE>(i | 0xc);
                if (Gap > Padding)
                    return 0;
            }
        }

        // box axes crossed with the edges
        FLOAT AbsE[3][3];
        FLOAT LengthSquared[3];
        for (INT i = 0; i < 3; i++)
        {
            for (INT j = 0; j < 3; j++)
                AbsE[i][j] = fabsf(Edges[i][j]);
            LengthSquared[i] = Edges[i][0] * Edges[i][0] + Edges[i][1] * Edges[i][1] + Edges[i][2] * Edges[i][2];
        }
        for (INT i = 0; i < 3; i++)
        {
            const FLOAT* E = Edges[i];
            const FLOAT* Other = Edges[McdNextAxis(i)];
            const FLOAT* V = Triangle->Vertices[i];
            const FLOAT MinSquared = PadSquared * LengthSquared[i];
            for (INT j = 0; j < 3; j++)
            {
                const INT A = McdNextAxis(j);
                const INT B = McdNextAxis(A);
                const FLOAT Half = (Other[A] * E[B] - Other[B] * E[A]) * 0.5f;
                const FLOAT AbsHalf = fabsf(Half);
                const FLOAT Reach = Radii[B] * AbsE[i][A] + Radii[A] * AbsE[i][B] + AbsHalf;
                const FLOAT Center = V[A] * E[B] - V[B] * E[A] + Half;
                const FLOAT AxisSquared = LengthSquared[i] - AbsE[i][j] * AbsE[i][j];
                if (!(AxisSquared > MinSquared))
                    continue;
                const FLOAT Length = sqrtf(AxisSquared);
                const FLOAT Inverse = Length == 0.f ? 0.f : 1.f / Length;
                const FLOAT Projected = fabsf(Center) * Inverse;
                const FLOAT Gap = Projected - Inverse * Reach;
                if (!(Gap - Best > Pad))
                    continue;
                Best = Gap;
                BestDepth = Inverse * AbsHalf - Projected;
                Sign = Center > 0.f ? -1.f : 1.f;
                Axis = static_cast<BYTE>((i << 2) | j);
                BestScale = Inverse;
                if (Gap > Padding)
                    return 0;
            }
        }

        *Separation = Best;
        if (Triangle->Flags & 1)
        {
            if ((Axis & 0xc) == 0xc)
            {
                const INT K = Axis & 3;
                Normal[0] = Normal[1] = Normal[2] = 0.f;
                Normal[K] = Sign;
                *Depth = -Radii[K] - Best;
                // the triangle vertices touching the face
                const INT Count = (V0[K] - Min[K] <= Pad) + (Triangle->Vertices[1][K] - Min[K] <= Pad)
                    + (Triangle->Vertices[2][K] - Min[K] <= Pad);
                *Dims = static_cast<_WORD>(((Count << 8) - 0x100) | 2);
            }
            else if (Axis != 3)
            {
                const FLOAT* E = Edges[(Axis >> 2) & 3];
                const INT J = Axis & 3;
                const INT A = McdNextAxis(J);
                const INT B = McdNextAxis(A);
                FLOAT Direction[3];
                Direction[J] = 0.f;
                if (Sign > 0.f)
                {
                    Direction[A] = E[B];
                    Direction[B] = -E[A];
                }
                else
                {
                    Direction[A] = -E[B];
                    Direction[B] = E[A];
                }
                Normal[0] = Direction[0];
                Normal[1] = Direction[1];
                Normal[2] = Direction[2];
                *Depth = BestDepth;
                *Dims = 0x101;
                Normal[0] = BestScale * Normal[0];
                Normal[1] = BestScale * Normal[1];
                Normal[2] = BestScale * Normal[2];
            }
        }
        if (Axis == 3)
            *Depth -= Best;
        FLOAT* const Start = *Cursor;
        McdBoxTrianglePoints(Cursor, Radii, Triangle, Edges, Scale);
        return *Cursor != Start;
    }

    // 0x001bd930. the box against each triangle the list hands out near it, at most 400 contacts.
    INT McdBoxTriangleListIntersect(McdModelPair* Pair, McdIntersectResult* Result)
    {
        McdBox* Box = reinterpret_cast<McdBox*>(McdModelGetGeometry(Pair->Model1));
        McdTriangleList* List = reinterpret_cast<McdTriangleList*>(McdModelGetGeometry(Pair->Model2));
        const FLOAT Padding = McdModelGetPadding(Pair->Model2) + McdModelGetPadding(Pair->Model1);
        const FLOAT* BoxTM = McdModelGetTransformPtr(Pair->Model1);
        const FLOAT* ListTM = McdModelGetTransformPtr(Pair->Model2);
        McdFramework* Framework = Pair->Model1->Framework;
        Result->ContactCount = 0;
        Result->Touch = 0;
        const FLOAT* Radii = McdBoxGetRadii(Box);
        const FLOAT D[3] = { BoxTM[12] - ListTM[12], BoxTM[13] - ListTM[13], BoxTM[14] - ListTM[14] };
        FLOAT LocalCenter[3];
        LocalCenter[0] = D[2] * ListTM[2] + D[1] * ListTM[1] + D[0] * ListTM[0];
        LocalCenter[1] = D[2] * ListTM[6] + D[1] * ListTM[5] + D[0] * ListTM[4];
        LocalCenter[2] = D[2] * ListTM[10] + D[1] * ListTM[9] + D[0] * ListTM[8];
        FLOAT BoundCenter[3];
        FLOAT BoundRadius;
        McdBoxGetBSphere(Box, BoundCenter, &BoundRadius);
        // the xbox allocates the triangles on the stack
        TArray<McdUserTriangle> Triangles;
        Triangles.Add(List->MaxTriangles);
        List->Triangles = &Triangles[0];
        const INT Count = List->Generator(Pair, List->Triangles, LocalCenter, BoundRadius + Padding, List->MaxTriangles);
        Result->Normal[0] = Result->Normal[1] = Result->Normal[2] = 0.f;
        if (!Count)
            return 0;
        McdContact* Contact = Result->Contacts;
        // the list's transform in the box's frame
        FLOAT TM[16];
        McdMatrix4RelativeTransform(TM, ListTM, BoxTM);
        for (INT i = 0; i < Count; i++)
        {
            const McdUserTriangle* Source = &List->Triangles[i];
            FLOAT V[3][3];
            for (INT j = 0; j < 3; j++)
                McdTransformPoint(TM, Source->Vertices[j], V[j]);
            FLOAT N[3];
            McdTransformVector(TM, Source->Normal, N);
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
            // 6 edge points and 12 box edge points at most
            FLOAT Points[18][3];
            FLOAT* Cursor = Points[0];
            FLOAT Separation;
            FLOAT Normal[3];
            FLOAT Depth;
            _WORD Dims;
            if (!McdBoxTriangleIntersect(&Separation, Normal, &Depth, &Cursor, &Dims, Padding, Radii, &Triangle, Edges,
                    Framework->Scale))
                continue;
            FLOAT WorldNormal[3];
            McdTransformVector(BoxTM, Normal, WorldNormal);
            for (const FLOAT* P = Points[0]; P != Cursor && Result->ContactCount < 400; P += 3)
            {
                McdTransformPoint(BoxTM, P, Contact->Position);
                Contact->Dims = Dims;
                Contact->Separation = Separation;
                Contact->Element2 = Source->Data;
                Contact->Normal[0] = WorldNormal[0];
                Contact->Normal[1] = WorldNormal[1];
                Contact->Normal[2] = WorldNormal[2];
                Contact++;
                Result->ContactCount++;
            }
            Result->Normal[0] += WorldNormal[0];
            Result->Normal[1] += WorldNormal[1];
            Result->Normal[2] += WorldNormal[2];
        }
        if (Result->ContactCount > 0)
        {
            MeVector3Normalize(Result->Normal);
            Result->Touch = 1;
        }
        else
            Result->Touch = 0;
        return Result->Touch;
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

    // 0x001f01a0. empty.
    void McdConvexMeshTriangleListHook()
    {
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
UBOOL McdConvexMeshConvexMeshRegisterInteraction(McdFramework* Framework)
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
