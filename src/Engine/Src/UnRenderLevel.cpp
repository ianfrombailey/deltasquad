#include <cmath>

#include "EngineClasses.h"
#include "UnRender.h"
#include "UnEngineGlobals.h"
#include "UnRenderUtil.h"
#include "UnRenderLevel.h"

static inline FLOAT PlaneDot(const FPlane& P, const FVector& V)
{
    return (P | V) - P.W;
}

// 0x00155417. bit 0: not outside any plane, bit 1: crosses or is outside a plane.
BYTE FConvexVolume::SphereCheck(const FPlane& Sphere) const
{
    BYTE Result = 1;
    for (INT i = 0; i < NumPlanes; i++)
    {
        const FLOAT Distance = PlaneDot(BoundingPlanes[i], Sphere);
        if (-Sphere.W < Distance)
        {
            Result |= 2;
            if (Sphere.W < Distance)
                return Result & 0xfe;
        }
    }
    return Result;
}

// 0x00155631. same result bits as SphereCheck.
BYTE FConvexVolume::BoxCheck(const FVector& Origin, const FVector& Extent) const
{
    BYTE Result = 1;
    for (INT i = 0; i < NumPlanes; i++)
    {
        const FPlane& P = BoundingPlanes[i];
        const FLOAT Distance = PlaneDot(P, Origin);
        const FLOAT PushOut = Abs(Extent.X * P.X) + Abs(Extent.Y * P.Y) + Abs(Extent.Z * P.Z);
        if (-PushOut < Distance)
        {
            Result |= 2;
            if (PushOut < Distance)
                return Result & 0xfe;
        }
    }
    return Result;
}

// 0x0016fb0f. inside a view volume and not wholly hidden by an anti portal.
UBOOL FZoneVisibility::SphereVisible(const FPlane& Sphere)
{
    TMemLink<FConvexVolume*>* Link = Volumes;
    for (; Link; Link = Link->Next)
        if (Link->Value->SphereCheck(Sphere) & 1)
            break;
    if (!Link)
        return 0;
    for (Link = AntiPortals; Link; Link = Link->Next)
        if (!(Link->Value->SphereCheck(Sphere) & 2))
            return 0;
    return 1;
}

// 0x0016fb64
UBOOL FZoneVisibility::BoxVisible(const FBox& Box)
{
    const FVector Origin = Box.GetCenter();
    const FVector Extent = Box.Max - Origin;
    TMemLink<FConvexVolume*>* Link = Volumes;
    for (; Link; Link = Link->Next)
        if (Link->Value->BoxCheck(Origin, Extent) & 1)
            break;
    if (!Link)
        return 0;
    for (Link = AntiPortals; Link; Link = Link->Next)
        if (!(Link->Value->BoxCheck(Origin, Extent) & 2))
            return 0;
    return 1;
}

namespace
{
    // 0x004ab42c and 0x004ab428: the free queries and the blocks they came from
    FOcclusionQuery* GFreeQueries = nullptr;
    TMemLink<FOcclusionQuery*>* GQueryBlocks = nullptr;

    // 0x001704ca. a block of 0x100 queries.
    void AllocateQueries()
    {
        FOcclusionQuery* Block = static_cast<FOcclusionQuery*>(appMalloc(sizeof(FOcclusionQuery) * 256));
        memset(Block, 0, sizeof(FOcclusionQuery) * 256);
        for (INT i = 0; i < 255; i++)
            Block[i].Next = &Block[i + 1];
        auto* Link = static_cast<TMemLink<FOcclusionQuery*>*>(appMalloc(sizeof(TMemLink<FOcclusionQuery*>)));
        Link->Value = Block;
        Link->Next = GQueryBlocks;
        GQueryBlocks = Link;
        GFreeQueries = Block;
    }

    // the inlined search: the key's slot, or the first free one, or -1.
    template <class T>
    INT FindSlot(T** Slots, T* Key)
    {
        for (INT i = 0; i < 4; i++)
            if (Slots[i] == Key)
                return i;
        for (INT i = 0; i < 4; i++)
            if (!Slots[i])
            {
                Slots[i] = Key;
                return i;
            }
        return -1;
    }

    inline void SetMaskBit(BYTE& Mask, INT Slot, UBOOL Value)
    {
        if (Slot >= 0 && Slot < 4)
            Mask = (Mask & ~(1 << Slot)) | ((Value ? 1 : 0) << Slot);
    }

    inline UBOOL MaskVisible(BYTE Mask, INT Slot)
    {
        return Slot == -1 || (Mask & (1 << Slot));
    }

    // 0x0016fc54. drops the queries already answered or never issued.
    void DiscardFinishedQueries(FOcclusionTracker& Tracker, UViewport* Viewport, INT Slot)
    {
        FOcclusionQuery* Query = Tracker.Issued[Slot];
        Tracker.Issued[Slot] = nullptr;
        while (Query)
        {
            FOcclusionQuery* Next = Query->Next;
            DWORD Pixels = 0;
            if (Query->Index < 0x1000 && !Viewport->RI->GetOcclusionQueryResults(Query->Index, Pixels))
            {
                Query->Next = Tracker.Issued[Slot];
                Tracker.Issued[Slot] = Query;
            }
            else
            {
                Query->Next = GFreeQueries;
                GFreeQueries = Query;
            }
            Query = Next;
        }
    }

    FOcclusionQuery* AllocateQuery()
    {
        if (!GFreeQueries)
            AllocateQueries();
        FOcclusionQuery* Query = GFreeQueries;
        GFreeQueries = Query->Next;
        return Query;
    }

    // 0x004aac78
    FOcclusionTracker GOcclusion;
    // 0x004aac74: the render state of a top level view, kept between frames
    FLevelRenderState* GTopLevelState = nullptr;
    // 0x004aac68: the render state of the view that gathered this frame's actors
    FLevelRenderState* GGatherState = nullptr;
    // 0x004aac64: counts level renders; 0 restarts it after clearing stale marks
    INT GRenderTag = 0;
    // 0x004aac6c and 0x004aac70, with their counts at 0x004aac5c and 0x004aac58
    FDynamicLight** GGatherLights = nullptr;
    FProjectorRenderInfo** GGatherProjectors = nullptr;
    INT GGatherLightCount = 0;
    INT GGatherProjectorCount = 0;

    // 0x00038273. the render map shows dynamic lights.
    UBOOL ViewportHasDynamicLights(UViewport* Viewport)
    {
        APlayerController* Actor = Viewport->Actor;
        return Actor && (Actor->RendMap == 5 || Actor->RendMap == 7 || Actor->RendMap == 8 || Actor->RendMap == 30
            || (Actor->RendMap == 16 && Actor->Misc1 != 0));
    }

    // the actor's render data, made or refreshed
    FActorRenderData* GetRenderData(AActor* Actor)
    {
        if (!Actor->ActorRenderData)
            Actor->ActorRenderData = new FActorRenderData(Actor);
        if (Actor->ActorRenderData->Revision != Actor->RenderRevision)
            Actor->UpdateRenderData();
        return Actor->ActorRenderData;
    }

    FDynamicLight* GetLightData(AActor* Actor)
    {
        if (!Actor->LightRenderData)
            Actor->LightRenderData = new FDynamicLight(Actor);
        if (Actor->LightRenderData->Revision != Actor->RenderRevision)
            Actor->LightRenderData->Update();
        return Actor->LightRenderData;
    }

    // 0x000617ed
    FPlane PlaneFromPoints(const FVector& A, const FVector& B, const FVector& C)
    {
        const FVector Normal = ((B - A) ^ (C - A)).SafeNormal();
        return FPlane(Normal, A | Normal);
    }

    // inside the actor's cull distance, scaled by how zoomed the view is
    UBOOL WithinCullDistance(FLevelSceneNode* SceneNode, FActorRenderData* Data)
    {
        const FLOAT Cull = Data->Actor->CullDistance;
        UViewport* Viewport = SceneNode->Viewport;
        if (Cull == 0.f || Viewport->Unknown18C == 1)
            return 1;
        FLOAT DistanceSquared = 0.f;
        for (INT i = 0; i < 3; i++)
        {
            const FLOAT V = (&SceneNode->ViewOrigin.X)[i];
            const FLOAT Min = (&Data->BoundingBox.Min.X)[i];
            const FLOAT Max = (&Data->BoundingBox.Max.X)[i];
            if (V < Min)
                DistanceSquared += (V - Min) * (V - Min);
            else if (V > Max)
                DistanceSquared += (V - Max) * (V - Max);
        }
        const FLOAT Tan = tanf(Viewport->Actor->FovAngle * 0.008726646f);
        const FLOAT Scaled = DistanceSquared * Tan * Tan;
        return Cull > 0.f ? Scaled <= Cull * Cull : -(Cull * Cull) <= Scaled;
    }

    // 0x00170ac7. the volume an anti portal hides, seen from Origin.
    FConvexVolume* BuildAntiPortalVolume(const FVector& Origin, FActorRenderData* Data)
    {
        UConvexVolume* Mesh = Data->Actor->AntiPortal;
        FConvexVolume* Volume = new (GMem.PushBytes(sizeof(FConvexVolume), 16)) FConvexVolume;
        FLOAT* FaceDots = reinterpret_cast<FLOAT*>(GMem.PushBytes(Mesh->Faces.Num() * sizeof(FLOAT), 16));
        const FMatrix& M = Data->LocalToWorld;
        const FLOAT Flip = M.Determinant() < 0.f ? -1.f : 1.f;
        for (INT i = 0; i < Mesh->Faces.Num(); i++)
        {
            if (Volume->NumPlanes >= 32)
                break;
            const FPlane& Face = Mesh->Faces[i].Plane;
            const FVector Normal = M.TransposeAdjoint().TransformNormal(Face).SafeNormal() * Flip;
            const FPlane Plane(Normal, M.TransformFVector(Face * Face.W) | Normal);
            const FLOAT Dot = PlaneDot(Plane, Origin);
            if (Dot > 0.f)
                Volume->BoundingPlanes[Volume->NumPlanes++] = Plane;
            FaceDots[i] = Dot;
        }
        // the silhouette edges, where the view passes from one side to the other
        for (INT i = 0; i < Mesh->Edges.Num(); i++)
        {
            if (Volume->NumPlanes >= 32)
                return Volume;
            const UConvexVolume::FEdge& Edge = Mesh->Edges[i];
            if (FaceDots[Edge.Face[0]] * FaceDots[Edge.Face[1]] < 0.f)
            {
                const INT Facing = FaceDots[Edge.Face[1]] > 0.f ? 1 : 0;
                const FVector End = M.TransformFVector(Mesh->Faces[Edge.Face[1 - Facing]].Vertices[Edge.Vertex[1 - Facing]]);
                const FVector Start = M.TransformFVector(Mesh->Faces[Edge.Face[Facing]].Vertices[Edge.Vertex[Facing]]);
                Volume->BoundingPlanes[Volume->NumPlanes++] = PlaneFromPoints(Origin, Start, End);
            }
        }
        return Volume;
    }

    // 0x00171129. a zone just became visible: its anti portals start hiding things.
    void AddZoneAntiPortals(FLevelRenderState* State, INT Zone)
    {
        FLevelSceneNode* SceneNode = State->SceneNode;
        ULevel* Level = State->Level;
        if (SceneNode->Viewport->Unknown18C != 0 || Zone >= Level->Unknown1100.Num())
            return;
        for (INT i = 0; i < Level->Unknown1100[Zone].Num(); i++)
        {
            FActorRenderData* Data = GetRenderData(Level->Unknown1100[Zone][i]);
            if (Data->RenderTag == GRenderTag || !WithinCullDistance(SceneNode, Data))
                continue;
            if (!State->Zones[Zone].BoxVisible(Data->BoundingBox))
                continue;
            PushLink(State->Zones[Zone].AntiPortals, BuildAntiPortalVolume(SceneNode->ViewOrigin, Data));
            if (SceneNode->Viewport->Actor->ShowFlags & 0x800000)
                PushLink(State->VisibleActors, Data);
            Data->RenderTag = GRenderTag;
        }
    }

    // 0x0016facc
    FBspFrame* NewBspFrame(INT NumLights, INT NumProjectors)
    {
        FBspFrame* Frame = reinterpret_cast<FBspFrame*>(
            GMem.PushBytes(sizeof(FBspFrame) + (NumLights + NumProjectors) * sizeof(void*), 16));
        Frame->Lights = reinterpret_cast<FDynamicLight**>(Frame + 1);
        Frame->NumProjectors = NumProjectors;
        Frame->NumLights = NumLights;
        Frame->Projectors = reinterpret_cast<FProjectorRenderInfo**>(Frame->Lights + NumLights);
        return Frame;
    }

    // a null terminated copy of a leaf's list
    template <class T>
    T** CopyLeafList(T* const* Source, INT Count)
    {
        T** Copy = reinterpret_cast<T**>(GMem.PushBytes((Count + 1) * sizeof(T*), 16));
        memcpy(Copy, Source, Count * sizeof(T*));
        Copy[Count] = nullptr;
        return Copy;
    }

    // 0x004aacb0: the actors with coronas seen this frame; the renderer at 0x0013d0ec reads them
    struct FCoronaList
    {
        AActor* Actors[68] = {};
        INT     Count = 0;

        // 0x00136c5a
        void Add(AActor* Actor)
        {
            INT i = 0;
            while (i < Count && Actors[i] != Actor)
                i++;
            if (i == Count)
                Actors[Count++] = Actor;
            Count %= 64;
        }
    };
    FCoronaList GCoronas;

    // the back to front walk: an actor goes before the first entry it is closer than
    void InsertTranslucentActor(FLevelRenderState* State, FActorRenderData* Data)
    {
        const FVector& Origin = State->SceneNode->ViewOrigin;
        const FVector Sphere(Data->BoundingSphere.X, Data->BoundingSphere.Y, Data->BoundingSphere.Z);
        const FLOAT DistanceSquared = (Sphere - Origin).SizeSquared();
        FTranslucentDraw** Insert = &State->Translucents;
        while (*Insert)
        {
            FTranslucentDraw* Draw = *Insert;
            if (!Draw->bBspNode)
            {
                const FSphere& Other = Draw->Actor->BoundingSphere;
                const FVector OtherCenter(Other.X, Other.Y, Other.Z);
                if ((OtherCenter - Origin).SizeSquared() <= DistanceSquared)
                    break;
            }
            else
            {
                const FBspNode& Node = State->Model->Nodes[Draw->iNode];
                if (PlaneDot(Node.Plane, Origin) * PlaneDot(Node.Plane, Sphere) <= 0.f)
                    break;
            }
            Insert = &Draw->Next;
        }
        FTranslucentDraw* Draw = reinterpret_cast<FTranslucentDraw*>(GMem.PushBytes(sizeof(FTranslucentDraw), 16));
        memset(Draw, 0, sizeof(FTranslucentDraw));
        Draw->Actor = Data;
        Draw->Next = *Insert;
        *Insert = Draw;
    }

    // a visible corona actor near enough to matter
    void AddActorCorona(FLevelRenderState* State, FActorRenderData* Data, FZoneVisibility& Zone)
    {
        AActor* Actor = Data->Actor;
        FLevelSceneNode* SceneNode = State->SceneNode;
        if (!State->Client->Coronas || !Actor->bCorona)
            return;
        const FLOAT Radius = Actor->LightRadius;
        if ((Actor->Location - SceneNode->ViewOrigin).SizeSquared() >= Radius * Radius && Radius != 0.f)
            return;
        FBox Point;
        Point.Min = Point.Max = Actor->Location;
        Point.IsValid = 1;
        if (Zone.BoxVisible(Point) && WithinCullDistance(SceneNode, Data))
            GCoronas.Add(Actor);
    }

    // the occlusion bookkeeping after a test; marks the actor as handled this render
    void UpdateActorOcclusion(FLevelRenderState* State, FActorRenderData* Data, INT OcclusionMode)
    {
        FLevelSceneNode* SceneNode = State->SceneNode;
        UViewport* Viewport = SceneNode->Viewport;
        if (!OcclusionMode)
            return;
        if (!SceneNode->CanUseHardwareOcclusion())
        {
            if (SceneNode->Parent)
                Data->Flags &= ~1u;
            return;
        }
        const FVector& V = SceneNode->ViewOrigin;
        const FBox& B = Data->BoundingBox;
        const FLOAT Slop = 64.f;
        if (!(Data->Flags & 1)
            || (B.Min.X - Slop <= V.X && V.X <= B.Max.X + Slop && B.Min.Y - Slop <= V.Y && V.Y <= B.Max.Y + Slop
                && B.Min.Z - Slop <= V.Z && V.Z <= B.Max.Z + Slop))
        {
            // never queried, or the camera is inside it
            SetMaskBit(Data->QueryMask, FindSlot(Data->Viewports, Viewport), 0);
            SetMaskBit(Data->VisibleMask, FindSlot(Data->Viewports, Viewport), 1);
            return;
        }
        if (MaskVisible(Data->VisibleMask, FindSlot(Data->Viewports, Viewport)) && (Data->Flags & 2))
        {
            SetMaskBit(Data->QueryMask, FindSlot(Data->Viewports, Viewport), 1);
            return;
        }
        SetMaskBit(Data->QueryMask, FindSlot(Data->Viewports, Viewport), 0);
        // hidden last frame: a query with no draw decides when it comes back
        const INT TrackerSlot = FindSlot(GOcclusion.Viewports, Viewport);
        FOcclusionQuery* Query = AllocateQuery();
        Query->Next = GOcclusion.Pending[TrackerSlot];
        Query->Actor = Data;
        Query->Projector = nullptr;
        Query->Index = 0x1001;
        GOcclusion.Pending[TrackerSlot] = Query;
        Data->Queries[FindSlot(Data->Viewports, Viewport)] = Query;
    }

    // the skin a one section static mesh draws with, for grouping by material
    UMaterial* SingleSkin(AActor* Actor)
    {
        UMaterial* Skin = Actor->GetSkin(0);
        if (!Skin)
            Skin = Actor->StaticMesh->Materials[0].Material;
        if (!Skin)
            Skin = static_cast<UMaterial*>(UMaterial::StaticClass()->GetDefaultObject())->DefaultMaterial;
        return Skin;
    }

    // keeps single material static meshes together: same material neighbours, then same mesh
    void AddGroupedStaticMesh(FLevelRenderState* State, FActorRenderData* Data, UMaterial* Skin)
    {
        TMemLink<FActorRenderData*>* Link = State->LeafVisibleActors;
        while (Link)
        {
            if (SingleSkin(Link->Value->Actor) != Skin)
            {
                Link = Link->Next;
                continue;
            }
            UStaticMesh* Mesh = Data->Actor->StaticMesh;
            while (Link->Next && SingleSkin(Link->Next->Value->Actor) == Skin && Link->Value->Actor->StaticMesh != Mesh)
                Link = Link->Next;
            PushLink(Link->Next, Data);
            return;
        }
        PushLink(State->LeafVisibleActors, Data);
    }

    // 0x0019e9f4
    void AddStaticMeshToBatches(FStaticMeshBatchList* Batches, FActorRenderData* Data, FLevelSceneNode* SceneNode, FRenderInterface* RI)
    {
        NOT_DECOMPILED(0x0019e9f4);
    }

    // files a visible actor by how it draws
    void FileLeafActor(FLevelRenderState* State, FActorRenderData* Data, INT iLeaf, FZoneVisibility& Zone, UBOOL bStaticList)
    {
        UViewport* Viewport = State->SceneNode->Viewport;
        AActor* Actor = Data->Actor;
        UBOOL bSort = 1;
        if (Viewport->Unknown120 && Data->bDistortion)
        {
            auto* Link = static_cast<TMemLink<FActorRenderData*>*>(appMalloc(sizeof(TMemLink<FActorRenderData*>)));
            Link->Value = Data;
            Link->Next = State->DistortionActors;
            State->DistortionActors = Link;
            bSort = !bStaticList && Actor->DrawType == 10;
        }
        if (bSort)
        {
            if (Data->bTranslucent)
                InsertTranslucentActor(State, Data);
            else if (!bStaticList)
                PushLink(State->VisibleActors, Data);
            else if (Actor->DrawType == 8 && Actor->bStatic && !Actor->Projectors.Num()
                && (!State->LeafLights[iLeaf] || !Actor->bUseDynamicLights) && !State->LeafProjectors[iLeaf]
                && State->Level->Engine->UseStaticMeshBatching && !Actor->bDontBatch && Actor->StaticSectionBatches.Num())
                AddStaticMeshToBatches(&State->Batches, Data, State->SceneNode, State->RI);
            else if (Actor->DrawType == 8 && Actor->StaticMesh && Actor->StaticMesh->Sections.Num() == 1)
                AddGroupedStaticMesh(State, Data, SingleSkin(Actor));
            else
                PushLink(State->VisibleActors, Data);
        }
        AddActorCorona(State, Data, Zone);
    }

    UBOOL ActorPassesViewTests(FLevelRenderState* State, FActorRenderData* Data, FZoneVisibility& Zone)
    {
        // a view with Unknown18C set keeps what the tests would drop
        if (Zone.BoxVisible(Data->BoundingBox) && WithinCullDistance(State->SceneNode, Data))
            return 1;
        return State->SceneNode->Viewport->Unknown18C != 0;
    }

    void ProcessLeafActor(FLevelRenderState* State, FActorRenderData* Data, INT iLeaf, FZoneVisibility& Zone, INT OcclusionMode, UBOOL bStaticList)
    {
        if (Data->RenderTag == GRenderTag || !ActorPassesViewTests(State, Data, Zone))
            return;
        UViewport* Viewport = State->SceneNode->Viewport;
        if (!bStaticList && Data->Actor->DrawType == 11 && (Viewport->Actor->ShowFlags & 0x800))
            return;
        const UBOOL bTested = OcclusionMode != 0 && OcclusionMode != 3;
        if (!bTested || MaskVisible(Data->VisibleMask, FindSlot(Data->Viewports, Viewport)))
            FileLeafActor(State, Data, iLeaf, Zone, bStaticList);
        Data->RenderTag = GRenderTag;
        UpdateActorOcclusion(State, Data, OcclusionMode);
    }

    // 0x00172c24. a bsp leaf was reached: its actors can now be filed.
    void AddLeafToRender(FLevelRenderState* State, INT iLeaf)
    {
        FLevelSceneNode* SceneNode = State->SceneNode;
        const INT Zone = SceneNode->ViewZone ? State->Model->UnknownA4[iLeaf].Unknown0 : 0;
        const INT OcclusionMode = SceneNode->CanUseHardwareOcclusion() ? State->Client->HWCull : 0;
        if (Zone == SceneNode->InvisibleZone)
            return;
        // the leaf's static actors, whose filter result is kept on the actor
        TArray<INT>& LeafStatics = State->Level->Unknown10F8[iLeaf];
        for (INT i = 0; i < LeafStatics.Num(); i++)
        {
            AActor* Actor = reinterpret_cast<AActor*>(static_cast<PTRINT>(LeafStatics[i]));
            if (Actor->StaticFilterState == 0)
                Actor->StaticFilterState = SceneNode->FilterActor(Actor) ? 1 : 2;
            if (Actor->StaticFilterState == 1)
                ProcessLeafActor(State, GetRenderData(Actor), iLeaf, State->Zones[Zone], OcclusionMode, 1);
        }
        for (TMemLink<FActorRenderData*>* Link = State->LeafActors[iLeaf]; Link; Link = Link->Next)
            ProcessLeafActor(State, Link->Value, iLeaf, State->Zones[Zone], OcclusionMode, 0);
    }

    // 0x001727e4. the view volume through a portal polygon, seen from the camera.
    FConvexVolume* BuildPortalVolume(FLevelRenderState* State, FPoly& Poly, UBOOL bClipFog)
    {
        FLevelSceneNode* SceneNode = State->SceneNode;
        FConvexVolume* Volume = new (GMem.PushBytes(sizeof(FConvexVolume), 16)) FConvexVolume;
        Volume->BoundingPlanes[Volume->NumPlanes++] = FPlane(Poly.Normal, Poly.Normal | Poly.Vertices[0]);
        for (INT i = 0; i < Poly.Vertices.Num() && Volume->NumPlanes <= 30; i++)
            Volume->BoundingPlanes[Volume->NumPlanes++] = PlaneFromPoints(SceneNode->ViewOrigin, Poly.Vertices[i],
                Poly.Vertices[(i + 1) % Poly.Vertices.Num()]);
        if (bClipFog)
        {
            AZoneInfo* Zone = static_cast<AZoneInfo*>(State->Level->GetZoneActor(SceneNode->ViewZone));
            if (Zone->bDistanceFog && (SceneNode->Viewport->Actor->ShowFlags & 0x80000))
            {
                const FLOAT FogEnd = Zone->DistanceFogEnd;
                const FVector Forward = (SceneNode->Deproject(FPlane(0.f, 0.f, 0.f, 10.f)) - SceneNode->ViewOrigin).SafeNormal();
                Volume->BoundingPlanes[Volume->NumPlanes++] = FPlane(Forward, (SceneNode->ViewOrigin + Forward * FogEnd) | Forward);
            }
        }
        return Volume;
    }

    // 0x0015d50a. the part of the polygon inside the volume; empty when none is.
    FPoly ClipPolygon(const FConvexVolume& Volume, const FPoly& Source)
    {
        FPoly Result = Source;
        for (INT i = 0; i < Volume.NumPlanes; i++)
        {
            const FPlane& P = Volume.BoundingPlanes[i];
            if (!Result.Split(-P, P * P.W, 1))
            {
                Result.Vertices.Empty();
                break;
            }
        }
        return Result;
    }

    // a copy of the surface's brush polygon in world space, or none
    UBOOL GetWorldBrushPoly(const FBspSurf& Surf, FPoly& Poly)
    {
        AActor* Actor = Surf.Actor;
        Poly = Actor->Brush->Polys->Polys[Surf.Unknown18];
        const FActorRenderData* Data = GetRenderData(Actor);
        Poly.Normal = Data->LocalToWorld.TransformNormal(Poly.Normal);
        for (INT i = 0; i < Poly.Vertices.Num(); i++)
            Poly.Vertices[i] = Data->LocalToWorld.TransformFVector(Poly.Vertices[i]);
        return 1;
    }

    inline UBOOL SurfHasBrushPoly(const FBspSurf& Surf)
    {
        return Surf.Actor && Surf.Actor->Brush && Surf.Actor->Brush->Polys;
    }

    inline UBOOL SurfVisited(FLevelRenderState* State, INT iSurf)
    {
        return State->SurfVisited[iSurf >> 3] & (1 << (iSurf & 7));
    }

    inline void MarkSurfVisited(FLevelRenderState* State, INT iSurf)
    {
        State->SurfVisited[iSurf >> 3] |= 1 << (iSurf & 7);
    }

    template <class T>
    void AddChildNode(FLevelRenderState* State, T* Node)
    {
        PushLink(State->ChildNodes, static_cast<FLevelSceneNode*>(Node));
    }

    // a portal into another zone: the far zone's view is this one clipped by the portal
    void AddZonePortal(FLevelRenderState* State, const FBspNode& Node, FPoly& Poly, INT OtherZone, INT IsFront, FLOAT Distance)
    {
        FLevelSceneNode* SceneNode = State->SceneNode;
        ULevel* Level = State->Level;
        AZoneInfo* Other = static_cast<AZoneInfo*>(Level->GetZoneActor(OtherZone));
        AZoneInfo* ViewZone = static_cast<AZoneInfo*>(Level->GetZoneActor(SceneNode->ViewZone));
        if (Other->bLonelyZone || ViewZone->bLonelyZone)
            return;
        for (INT i = 0; i < ViewZone->ManualExcludes.Num(); i++)
            if (ViewZone->ManualExcludes[i] == Other)
                return;

        const FLOAT PortalArea = Poly.Area();
        const INT NearZone = Node.iZone[IsFront];
        for (TMemLink<FConvexVolume*>* Link = State->Zones[NearZone].AntiPortals; Link; Link = Link->Next)
        {
            const FLOAT Area = ClipPolygon(*Link->Value, Poly).Area();
            if (PortalArea <= Area)
                return;
            if (Area > 0.f)
                PushLink(State->Zones[OtherZone].AntiPortals, Link->Value);
        }
        for (TMemLink<FConvexVolume*>* Link = State->Zones[NearZone].Volumes; Link; Link = Link->Next)
        {
            if (Distance > 1.f || Distance < -1.f)
            {
                FPoly Clipped = ClipPolygon(*Link->Value, Poly);
                if (Clipped.Vertices.Num())
                    PushLink(State->Zones[OtherZone].Volumes, BuildPortalVolume(State, Clipped, 1));
            }
            else
                PushLink(State->Zones[OtherZone].Volumes, Link->Value);
        }
        const QWORD Bit = QWORD(1) << OtherZone;
        if (!(State->ZoneMask & Bit))
        {
            PushLink(State->ActiveZones, OtherZone);
            State->ZoneMask |= Bit;
            AddZoneAntiPortals(State, OtherZone);
        }
    }

    // files the dynamic lights touching a node's lightmap for this frame's update
    void AddLightMapLights(FLevelRenderState* State, INT iLightMap, FDynamicLight** Lights, INT NumLights)
    {
        UModel* Model = State->Model;
        FLightMap& LightMap = Model->LightMaps[iLightMap];
        for (INT i = 0; i < NumLights; i++)
        {
            FDynamicLight* Light = Lights[i];
            if (!Light->Dynamic)
                continue;
            UBOOL bFound = 0;
            for (INT j = 0; j < LightMap.DynamicLights.Num() && !bFound; j++)
                bFound = LightMap.DynamicLights[j] == Light->Actor;
            if (bFound)
                continue;
            if (!LightMap.DynamicLights.Num())
                Model->UnknownCC.AddItem(iLightMap);
            LightMap.DynamicLights.AddItem(Light->Actor);
            LightMap.Revision++;
            Model->LightMapTextures[LightMap.iTexture].Revision++;
        }
    }

    // 0x0017482d. the coplanar polygons of a node: portals, mirrors and draw lists.
    void RenderBspNode(FLevelRenderState* State, INT iNode, FDynamicLight** Lights, INT NumLights,
        FProjectorRenderInfo** Projectors, INT NumProjectors)
    {
        FLevelSceneNode* SceneNode = State->SceneNode;
        UModel* Model = State->Model;
        ULevel* Level = State->Level;
        UViewport* Viewport = SceneNode->Viewport;
        const DWORD ShowFlags = Viewport->Actor->ShowFlags;
        const UBOOL bCanRecurse = SceneNode->Recursion < 3 && Viewport->Unknown188;

        for (; iNode != INDEX_NONE; iNode = Model->Nodes[iNode].iPlane)
        {
            const FBspNode& Node = Model->Nodes[iNode];
            const FBspSurf& Surf = Model->Surfs[Node.iSurf];
            const FLOAT Distance = PlaneDot(Node.Plane, SceneNode->ViewOrigin);
            const INT IsFront = Distance > 0.f ? 1 : 0;
            if (!IsFront && !(Surf.PolyFlags & 0x4000100) && SceneNode->ViewZone)
                continue;
            if (!State->Zones[SceneNode->ViewZone ? Node.iZone[IsFront] : 0].SphereVisible(Node.Unknown2C))
                continue;

            DWORD StencilMask = 0;
            UBOOL bDraw = 0;
            if (Surf.PolyFlags & 0x80)
            {
                // a sky surface: it only opens a view of the sky zone
                if ((ShowFlags & 4) && bCanRecurse)
                {
                    ASkyZoneInfo* Sky = static_cast<AZoneInfo*>(Level->GetZoneActor(Node.iZone[IsFront]))->SkyZone;
                    if (Sky && !static_cast<AZoneInfo*>(Level->GetZoneActor(SceneNode->ViewZone))->bLonelyZone)
                    {
                        Sky->LastRenderTime = Sky->Level->TimeSeconds;
                        FLevelSceneNode* Child = nullptr;
                        for (TMemLink<FLevelSceneNode*>* Link = State->ChildNodes; Link; Link = Link->Next)
                            if (Link->Value->ViewZone == Sky->Region.ZoneNumber)
                                Child = Link->Value;
                        if (!Child)
                        {
                            Child = new FSkySceneNode(SceneNode, Sky->Region.ZoneNumber);
                            AddChildNode(State, Child);
                        }
                        State->StencilMasks = Child->StencilMask;
                    }
                }
                continue;
            }
            else if (Surf.PolyFlags & 0x20000000)
            {
                // a mirror
                if (bCanRecurse)
                {
                    FMirrorSceneNode* Mirror = nullptr;
                    for (TMemLink<FLevelSceneNode*>* Link = State->ChildNodes; Link; Link = Link->Next)
                    {
                        FMirrorSceneNode* Found = Link->Value->GetMirrorSceneNode();
                        if (Found && Found->MirrorSurface == Node.iSurf && Found->ViewZone == Node.iZone[IsFront])
                            Mirror = Found;
                    }
                    if (!Mirror)
                    {
                        Mirror = new FMirrorSceneNode(SceneNode, Node.Plane, Node.iZone[IsFront], Node.iSurf);
                        AddChildNode(State, Mirror);
                    }
                    StencilMask = Mirror->StencilMask;
                }
                bDraw = 1;
            }
            else if (SceneNode->ViewZone && (Surf.PolyFlags & 0x4000000))
            {
                // a portal
                const INT OtherZone = Node.iZone[1 - IsFront];
                AWarpZoneInfo* Warp = Cast<AWarpZoneInfo>(Level->GetZoneActor(OtherZone));
                bDraw = 1;
                if (SurfHasBrushPoly(Surf))
                {
                    if (SurfVisited(State, Node.iSurf) || Node.iZone[0] == Node.iZone[1])
                        bDraw = 0;
                    else
                    {
                        FPoly Poly;
                        GetWorldBrushPoly(Surf, Poly);
                        if (!IsFront)
                            Poly.Reverse();
                        if (!Warp)
                        {
                            AddZonePortal(State, Node, Poly, OtherZone, IsFront, Distance);
                            bDraw = 0;
                        }
                        else
                        {
                            if (!Warp->OtherSideLevel || !Warp->OtherSideActor)
                            {
                                Warp->OtherSideLevel = nullptr;
                                Warp->ProcessEvent(Warp->FindFunctionChecked(FName(TEXT("Generate"))), nullptr);
                            }
                            if (Warp->OtherSideLevel && Warp->OtherSideActor && bCanRecurse)
                            {
                                FLevelSceneNode* Child = nullptr;
                                for (TMemLink<FLevelSceneNode*>* Link = State->ChildNodes; Link; Link = Link->Next)
                                    if (Link->Value->ViewZone == Warp->iWarpZone)
                                        Child = Link->Value;
                                if (!Child)
                                {
                                    Child = new FWarpZoneSceneNode(SceneNode, Warp);
                                    AddChildNode(State, Child);
                                }
                                StencilMask = Child->StencilMask;
                            }
                        }
                        MarkSurfVisited(State, Node.iSurf);
                    }
                }
                if (!(Surf.PolyFlags & 1))
                    bDraw = 1;
            }
            else if (Surf.PolyFlags & 0x8000000)
            {
                // an anti portal polygon hides what is behind it in its zone
                if (SurfHasBrushPoly(Surf) && !SurfVisited(State, Node.iSurf))
                {
                    FPoly Poly;
                    GetWorldBrushPoly(Surf, Poly);
                    if (((SceneNode->ViewOrigin - Poly.Vertices[0]) | Poly.Normal) < 0.f)
                        Poly.Reverse();
                    PushLink(State->Zones[Node.iZone[IsFront]].AntiPortals, BuildPortalVolume(State, Poly, 0));
                    MarkSurfVisited(State, Node.iSurf);
                }
                bDraw = !(Surf.PolyFlags & 1);
            }
            else
                bDraw = !(Surf.PolyFlags & 1) || !(ShowFlags & 0x800);

            if (!bDraw || Node.iZone[IsFront] == SceneNode->InvisibleZone || Node.iSection == INDEX_NONE || !(ShowFlags & 0x2000000))
                continue;

            if (StencilMask)
            {
                FBspStencilDrawList* List = nullptr;
                for (TMemLink<FBspStencilDrawList*>* Link = State->StencilDrawLists; Link && !List; Link = Link->Next)
                    if (Link->Value->StencilMask == StencilMask && Link->Value->iSection == Node.iSection)
                        List = Link->Value;
                if (!List)
                {
                    List = new (GMem.PushBytes(sizeof(FBspStencilDrawList), 16)) FBspStencilDrawList(Model, Node.iSection, StencilMask);
                    PushLink(State->StencilDrawLists, List);
                }
                List->AddNode(iNode);
            }

            if ((Surf.PolyFlags & 0x20000000) && (Surf.PolyFlags & 1))
                continue;

            if (Surf.Material && Surf.Material->RequiresSorting())
            {
                FTranslucentDraw* Draw = reinterpret_cast<FTranslucentDraw*>(GMem.PushBytes(sizeof(FTranslucentDraw), 16));
                Draw->bBspNode = 1;
                Draw->iNode = iNode;
                Draw->NumLights = NumLights;
                Draw->Lights = nullptr;
                if (NumLights)
                {
                    Draw->Lights = reinterpret_cast<FDynamicLight**>(GMem.PushBytes(NumLights * sizeof(void*), 16));
                    memcpy(Draw->Lights, Lights, NumLights * sizeof(void*));
                }
                Draw->NumProjectors = NumProjectors;
                Draw->Projectors = nullptr;
                if (NumProjectors)
                {
                    Draw->Projectors = reinterpret_cast<FProjectorRenderInfo**>(GMem.PushBytes(NumProjectors * sizeof(void*), 16));
                    memcpy(Draw->Projectors, Projectors, NumProjectors * sizeof(void*));
                }
                Draw->Actor = nullptr;
                Draw->Next = State->Translucents;
                State->Translucents = Draw;
                continue;
            }

            FBspSectionDrawList*& List = State->SectionDrawLists[Node.iSection];
            if (!List)
            {
                List = new (GMem.PushBytes(sizeof(FBspSectionDrawList), 16)) FBspSectionDrawList(Model, Node.iSection);
                PushLink(State->DrawSections, Node.iSection);
            }
            List->AddLitNode(iNode, Lights, NumLights, Projectors, NumProjectors, SceneNode);
            if (Node.iLightMap != INDEX_NONE && GEngine && GEngine->UpdateDynamicLightmaps)
                AddLightMapLights(State, Node.iLightMap, Lights, NumLights);
        }
    }

    // gathers the actors, lights and projectors a top level view can see
    void GatherFrameObjects(FLevelRenderState* State, UViewport* Viewport, INT OcclusionMode,
        FDynamicLight** Lights, INT& NumLights, FProjectorRenderInfo** Projectors, INT& NumProjectors)
    {
        FLevelSceneNode* SceneNode = State->SceneNode;
        ULevel* Level = State->Level;
        UModel* Model = State->Model;
        State->Actors = nullptr;
        State->LeafActors = reinterpret_cast<TMemLink<FActorRenderData*>**>(GMem.PushBytes(Model->UnknownA4.Num() * sizeof(void*), 16));
        memset(State->LeafActors, 0, Model->UnknownA4.Num() * sizeof(void*));

        const UBOOL bDynamicLights = ViewportHasDynamicLights(Viewport);
        UClient* ViewClient = State->Client;
        const UBOOL bTrackLights = !ViewClient->NoDynamicLights;

        auto AddActor = [&](AActor* Actor)
        {
            FActorRenderData* Data = GetRenderData(Actor);
            if (SceneNode->ViewZone && Actor->Leaves.Num())
            {
                for (INT i = 0; i < Actor->Leaves.Num(); i++)
                    PushLink(State->LeafActors[Actor->Leaves[i]], Data);
            }
            else if (!SceneNode->ViewZone)
                PushLink(State->Actors, Data);
        };

        for (INT i = Level->iFirstDynamicActor; i < Level->Actors.Num(); i++)
        {
            AActor* Actor = Level->Actors[i];
            if (!Actor || Actor->bStatic)
                continue;
            if (SceneNode->FilterActor(Actor))
                AddActor(Actor);
            if (bDynamicLights && Actor->LightType != 0)
            {
                FDynamicLight* Light = GetLightData(Actor);
                if (!SceneNode->Parent && (Actor->bDynamicLight || Light->Dynamic || Actor->bDeleteMe || Actor->bLightChanged || Light->Changed))
                    Light->Update();
                if ((Light->Dynamic || Light->Changed) && NumLights < 256 && bTrackLights)
                    Lights[NumLights++] = Light;
            }
        }

        if (Viewport->bShowBlockingVolumes || Viewport->bShowPhysicsVolumes)
        {
            for (INT i = 2; i < Level->iFirstDynamicActor; i++)
            {
                AActor* Actor = Level->Actors[i];
                if (Actor && Actor->Brush && Actor->IsVolumeBrush() && SceneNode->FilterActor(Actor))
                    AddActor(Actor);
            }
        }

        if (OcclusionMode)
            GOcclusion.Flush(SceneNode);

        UClient* Client = UTexture::__Client;
        for (INT i = 0; i < Level->Unknown1108.Num(); i++)
        {
            FProjectorRenderInfo* Info = static_cast<FProjectorRenderInfo*>(Level->Unknown1108[i]);
            const UBOOL bClientRefuses = !Client->Decals || !Client->Projectors || !Client->Engine->GRenDev->Unknown4C;
            const DOUBLE LevelTime = GUnknown462110;
            if ((Info->Expires != 0.0 && bClientRefuses)
                || (Info->Expires != 0.0 && (Info->Expires <= LevelTime || (Info->Unknown8 != 0.0 && LevelTime - Info->Unknown8 > 1.0))))
            {
                if (--Info->ReferenceCount == 0)
                    delete Info;
                Level->Unknown1108[i] = Level->Unknown1108.Last();
                Level->Unknown1108.Remove(Level->Unknown1108.Num() - 1);
                i--;
                continue;
            }
            Info->Unknown8 = LevelTime;

            UBOOL bTest = 1;
            if (OcclusionMode)
            {
                const INT Slot = FindSlot(Info->Viewports, Viewport);
                bTest = MaskVisible(Info->VisibleMask, Slot);
            }
            if (bTest)
            {
                AProjector* Projector = Info->Projector;
                if (Projector && Projector->LightType > 1 && (Projector->LightType < 6 || Projector->LightType == 11))
                {
                    FDynamicLight* Light = GetLightData(Projector);
                    if (Light->Color.X == 0.f && Light->Color.Y == 0.f && Light->Color.Z == 0.f)
                        continue;
                }
                if (Projector && SceneNode->FilterProjector(Projector))
                {
                    Projectors[NumProjectors++] = Info;
                    if (NumProjectors == 256)
                        break;
                }
            }
            if (OcclusionMode)
            {
                if (SceneNode->CanUseHardwareOcclusion())
                {
                    // the xbox reads through the projector unchecked; a detached one has none
                    if (Info->Projector && Info->Projector->bUseHWOcclusionTests)
                    {
                        const INT Slot = FindSlot(GOcclusion.Viewports, Viewport);
                        FOcclusionQuery* Query = AllocateQuery();
                        Query->Next = GOcclusion.Pending[Slot];
                        Query->Actor = nullptr;
                        Query->Projector = Info;
                        Query->Index = 0x1001;
                        GOcclusion.Pending[Slot] = Query;
                        Info->Queries[FindSlot(Info->Viewports, Viewport)] = Query;
                    }
                }
                // the xbox also clears a flag through a null actor here (0x176049), which the port leaves out
            }
        }

        if (!SceneNode->Parent && bDynamicLights)
        {
            for (INT i = 0; i < Model->UnknownCC.Num(); i++)
            {
                FLightMap& LightMap = Model->LightMaps[Model->UnknownCC[i]];
                LightMap.DynamicLights.Empty();
                LightMap.Revision++;
                Model->LightMapTextures[LightMap.iTexture].Revision++;
            }
            Model->UnknownCC.Empty();
        }
        GGatherLights = Lights;
        GGatherProjectors = Projectors;
        GGatherLightCount = NumLights;
        GGatherState = State;
        GGatherProjectorCount = NumProjectors;
    }

    // walks the bsp front to back, filing the lights and projectors at each leaf
    void TraverseBsp(FLevelRenderState* State, FBspFrame* Frame)
    {
        FLevelSceneNode* SceneNode = State->SceneNode;
        UModel* Model = State->Model;
        FDynamicLight* FrontLights[256];
        FDynamicLight* BackLights[256];
        FProjectorRenderInfo* FrontProjectors[256];
        FProjectorRenderInfo* BackProjectors[256];

        while (Frame)
        {
            const FBspNode& Node = Model->Nodes[Frame->iNode];
            if (!Frame->bVisited)
            {
                if (SceneNode->ViewZone && !(Node.ZoneMask & State->ZoneMask))
                {
                    Frame = Frame->Parent;
                    continue;
                }
                if (Node.iRenderBound != INDEX_NONE)
                {
                    const FBox& Bound = Model->Unknown94[Node.iRenderBound];
                    UBOOL bVisible = 0;
                    if (SceneNode->ViewZone)
                    {
                        for (TMemLink<INT>* Zone = State->ActiveZones; Zone && !bVisible; Zone = Zone->Next)
                            if ((Node.ZoneMask & (QWORD(1) << Zone->Value)) && State->Zones[Zone->Value].BoxVisible(Bound))
                                bVisible = 1;
                    }
                    else
                        bVisible = State->Zones[0].BoxVisible(Bound);
                    if (!bVisible)
                    {
                        Frame = Frame->Parent;
                        continue;
                    }
                }

                INT NumFrontLights = 0, NumBackLights = 0;
                for (INT i = 0; i < Frame->NumLights; i++)
                {
                    FDynamicLight* Light = Frame->Lights[i];
                    if (Light->Actor->LightEffect == 19)
                    {
                        FrontLights[NumFrontLights++] = Light;
                        BackLights[NumBackLights++] = Light;
                        continue;
                    }
                    const FLOAT Distance = PlaneDot(Node.Plane, Light->Position);
                    if (Distance > -Light->Radius)
                        FrontLights[NumFrontLights++] = Light;
                    if (Distance < Light->Radius)
                        BackLights[NumBackLights++] = Light;
                }

                INT NumFrontProjectors = 0, NumBackProjectors = 0;
                for (INT i = 0; i < Frame->NumProjectors; i++)
                {
                    FProjectorRenderInfo* Info = Frame->Projectors[i];
                    const FLOAT PushOut = Abs(Info->BoxExtent.X * Node.Plane.X) + Abs(Info->BoxExtent.Y * Node.Plane.Y) + Abs(Info->BoxExtent.Z * Node.Plane.Z);
                    const FLOAT Distance = PlaneDot(Node.Plane, Info->BoxCenter);
                    if (Distance > -PushOut)
                        FrontProjectors[NumFrontProjectors++] = Info;
                    if (Distance < PushOut)
                        BackProjectors[NumBackProjectors++] = Info;
                }

                const INT IsFront = PlaneDot(Node.Plane, SceneNode->ViewOrigin) > 0.f ? 1 : 0;
                FDynamicLight* const* NearLights = IsFront ? FrontLights : BackLights;
                FProjectorRenderInfo* const* NearProjectors = IsFront ? FrontProjectors : BackProjectors;
                const INT NumNearLights = IsFront ? NumFrontLights : NumBackLights;
                const INT NumNearProjectors = IsFront ? NumFrontProjectors : NumBackProjectors;

                Frame->bVisited = 1;
                Frame->iFar = Node.iChild[1 - IsFront];
                Frame->bFarOutside = Node.ChildOutside(1 - IsFront, Frame->bOutside);
                Frame->iFarLeaf = Node.iLeaf[1 - IsFront];

                // the frame keeps the far side's lists for when it comes back to this node
                Frame->NumLights = IsFront ? NumBackLights : NumFrontLights;
                memcpy(Frame->Lights, IsFront ? BackLights : FrontLights, Frame->NumLights * sizeof(void*));
                Frame->NumProjectors = IsFront ? NumBackProjectors : NumFrontProjectors;
                memcpy(Frame->Projectors, IsFront ? BackProjectors : FrontProjectors, Frame->NumProjectors * sizeof(void*));

                if (Node.iChild[IsFront] != INDEX_NONE)
                {
                    FBspFrame* Child = NewBspFrame(NumNearLights, NumNearProjectors);
                    memcpy(Child->Lights, NearLights, NumNearLights * sizeof(void*));
                    memcpy(Child->Projectors, NearProjectors, NumNearProjectors * sizeof(void*));
                    Child->iNode = Node.iChild[IsFront];
                    Child->bOutside = Node.ChildOutside(IsFront, Frame->bOutside);
                    Child->bVisited = 0;
                    Child->Parent = Frame;
                    Frame = Child;
                }
                else if (Node.iLeaf[IsFront] != INDEX_NONE)
                {
                    const INT iLeaf = Node.iLeaf[IsFront];
                    if (NumNearLights)
                        State->LeafLights[iLeaf] = CopyLeafList(NearLights, NumNearLights);
                    if (NumNearProjectors)
                        State->LeafProjectors[iLeaf] = CopyLeafList(NearProjectors, NumNearProjectors);
                    AddLeafToRender(State, iLeaf);
                }
            }
            else
            {
                RenderBspNode(State, Frame->iNode, Frame->Lights, Frame->NumLights, Frame->Projectors, Frame->NumProjectors);
                if (Frame->iFar != INDEX_NONE)
                {
                    Frame->bVisited = 0;
                    Frame->iNode = Frame->iFar;
                    Frame->bOutside = Frame->bFarOutside;
                    continue;
                }
                if (Frame->iFarLeaf != INDEX_NONE)
                {
                    if (Frame->NumLights)
                        State->LeafLights[Frame->iFarLeaf] = CopyLeafList(Frame->Lights, Frame->NumLights);
                    if (Frame->NumProjectors)
                        State->LeafProjectors[Frame->iFarLeaf] = CopyLeafList(Frame->Projectors, Frame->NumProjectors);
                    AddLeafToRender(State, Frame->iFarLeaf);
                }
                Frame = Frame->Parent;
            }
        }
    }
}

void UViewport::PushHit(const void* Data, INT Count)
{
    HitSizes.AddItem(Count);
    RI->PushHit(static_cast<const BYTE*>(Data), Count);
}

void UViewport::PopHit(UBOOL bForce)
{
    const INT Count = HitSizes.Last();
    HitSizes.Remove(HitSizes.Num() - 1);
    RI->PopHit(Count, bForce);
}

FBspDrawList::FBspDrawList(UModel* InModel, INT InSection)
    : Model(InModel), iSection(InSection), NumNodes(0), NumTriangles(0)
{
    Nodes = reinterpret_cast<INT*>(GMem.PushBytes(InModel->Sections[InSection].NumNodes * sizeof(INT), 16));
}

void FBspDrawList::AddNode(INT iNode)
{
    const FBspNode& Node = Model->Nodes[iNode];
    if (Node.iFirstVertex != INDEX_NONE)
    {
        Nodes[NumNodes++] = iNode;
        NumTriangles += Node.NumVertices - 2;
    }
}

void FBspSectionDrawList::AddLitNode(INT iNode, FDynamicLight** Lights, INT NumLights, FProjectorRenderInfo** InProjectors, INT NumProjectors, FLevelSceneNode* SceneNode)
{
    NOT_DECOMPILED(0x001a50b3);
}

// 0x0016fcbd. reads back the viewport's queries from the last frame.
void FOcclusionTracker::Flush(FSceneNode* SceneNode)
{
    UViewport* Viewport = SceneNode->Viewport;
    const INT Slot = FindSlot(Viewports, Viewport);
    DiscardFinishedQueries(*this, Viewport, Slot);
    FOcclusionQuery* Query = Pending[Slot];
    Pending[Slot] = nullptr;
    while (Query)
    {
        FOcclusionQuery* Next = Query->Next;
        DWORD Pixels = 1;
        const UBOOL bFinished = Viewport->RI->GetOcclusionQueryResults(Query->Index, Pixels);
        if (Query->Actor)
        {
            FActorRenderData* Data = Query->Actor;
            SetMaskBit(Data->VisibleMask, FindSlot(Data->Viewports, Viewport), Pixels != 0);
            Data->Queries[FindSlot(Data->Viewports, Viewport)] = nullptr;
            Query->Actor = nullptr;
        }
        else if (Query->Projector)
        {
            FProjectorRenderInfo* Info = Query->Projector;
            SetMaskBit(Info->VisibleMask, FindSlot(Info->Viewports, Viewport), Pixels != 0);
            Info->Queries[FindSlot(Info->Viewports, Viewport)] = nullptr;
            Query->Projector = nullptr;
        }
        if (bFinished)
        {
            Query->Next = GFreeQueries;
            GFreeQueries = Query;
        }
        else
        {
            Query->Next = Issued[Slot];
            Issued[Slot] = Query;
        }
        Query = Next;
    }
}

namespace
{
    // 0x004ab3fc: stamps the lights already considered for the current actor
    INT GLightTag = 0;

    // 0x00171385. the light set for a sphere; null when it has no lights.
    void* BuildActorLighting(const FSphere& Sphere, FDynamicLight** Lights, INT NumLights)
    {
        NOT_DECOMPILED(0x00171385);
    }

    // 0x001409a7
    void RenderActorToScene(AActor* Actor, FLevelSceneNode* SceneNode, void* Lighting, TMemLink<FProjectorRenderInfo*>* Projectors, FRenderInterface* RI)
    {
        NOT_DECOMPILED(0x001409a7);
    }

    // 0x0003825e. the actor whose lighting this one borrows.
    AActor* FindLightingActor(AActor* Actor)
    {
        AActor* Result = Actor;
        while (Result->bUseLightingFromBase)
        {
            Result = Result->Base;
            if (!Result)
                break;
        }
        return Result;
    }

    // 0x001721df. picks the actor's lights and projectors and draws it.
    void RenderActorData(FLevelRenderState* State, FActorRenderData* Data)
    {
        FLevelSceneNode* SceneNode = State->SceneNode;
        FRenderInterface* RI = State->RI;
        UModel* Model = State->Model;
        AActor* Actor = Data->Actor;
        UBOOL bLitAny = Data->bTranslucent;
        void* Lighting = nullptr;
        TMemLink<FProjectorRenderInfo*>* ActorProjectors = nullptr;
        const FSphere Sphere = Data->BoundingSphere;

        do
        {
            if (Actor->DrawType == 0 || Actor->DrawType == 3 || Actor->DrawType == 1)
                break;
            AActor* LightActor = Actor;
            if (Actor->bUseLightingFromBase && Actor->Base)
                LightActor = FindLightingActor(Actor);
            if (LightActor->bUnlit)
                break;

            // static meshes that keep their lightmap skip the static lights
            UBOOL bSkipStaticLights = 0;
            if (Actor->DrawType == 8)
            {
                AMover* Mover = Cast<AMover>(Actor);
                if ((!Mover || Mover->bDynamicLightMover) && Actor->bStatic && !Actor->bLightChanged && !Actor->bDontBatch)
                    bSkipStaticLights = 1;
                else if (Mover && !Mover->bDynamicLightMover)
                    bSkipStaticLights = 1;
            }

            GLightTag++;
            FDynamicLight* Picked[32];
            INT NumPicked = 0;
            FLOAT Nearest = 4096000000.f;
            FVector NearestDir(1.f, 0.f, 0.f);

            for (INT LeafIndex = 0; LeafIndex < Actor->Leaves.Num(); LeafIndex++)
            {
                const INT iLeaf = Actor->Leaves[LeafIndex];
                const FModelUnknownA4& Leaf = Model->UnknownA4[iLeaf];
                UObject** StaticLights = Leaf.Unknown4 == INDEX_NONE ? nullptr : &Model->UnknownAC[Leaf.Unknown4];
                FDynamicLight** DynamicLights = State->LeafLights[iLeaf];

                for (INT Pass = 0; Pass < 2; Pass++)
                {
                    if (Pass == 0 && Leaf.Unknown4 == INDEX_NONE)
                        continue;
                    if (Pass == 1 && (!DynamicLights || !Actor->bUseDynamicLights))
                        continue;
                    while (NumPicked < 32)
                    {
                        AActor* LightOwner;
                        FDynamicLight* Light;
                        if (Pass == 0)
                        {
                            LightOwner = static_cast<AActor*>(*StaticLights++);
                            if (!LightOwner)
                                break;
                            Light = GetLightData(LightOwner);
                            if (!Data->Unknown114)
                                break;
                        }
                        else
                        {
                            Light = *DynamicLights++;
                            if (!Light)
                                break;
                            LightOwner = Light->Actor;
                        }
                        if (State->Client->LightEnvFlag)
                        {
                            const UBOOL bAllowed = Actor->Mesh ? LightOwner->bLightDynamicEnv : LightOwner->bLightStaticEnv;
                            if (!bAllowed)
                                continue;
                        }
                        if (Light->SortKey == GLightTag || (bSkipStaticLights && Pass != 1))
                            continue;
                        Light->SortKey = GLightTag;
                        bLitAny = 1;
                        if (LightOwner->bSpecialLit != Actor->bSpecialLit)
                            continue;
                        const FVector Delta = Light->Position - FVector(Sphere.X, Sphere.Y, Sphere.Z);
                        const FLOAT DistanceSquared = Delta | Delta;
                        const FLOAT Reach = Light->Radius + Sphere.W;
                        if (LightOwner->LightEffect == 19 || DistanceSquared <= Reach * Reach)
                            Picked[NumPicked++] = Light;
                        else if (NumPicked == 0 && DistanceSquared < Nearest)
                        {
                            Nearest = DistanceSquared;
                            NearestDir = Delta;
                        }
                    }
                }

                if (Actor->bAcceptsProjectors)
                {
                    for (FProjectorRenderInfo** Link = State->LeafProjectors[iLeaf]; Link && *Link; Link++)
                    {
                        FProjectorRenderInfo* Info = *Link;
                        bLitAny = 1;
                        AProjector* Projector = Info->Projector;
                        if ((!Projector->bProjectActor && Actor->Mesh) || (!Projector->bProjectStaticMesh && Actor->StaticMesh)
                            || Projector->IsActorExcluded(Actor))
                            continue;
                        UBOOL bListed = 0;
                        for (TMemLink<FProjectorRenderInfo*>* L = ActorProjectors; L && !bListed; L = L->Next)
                            bListed = L->Value == Info;
                        if (bListed)
                            continue;
                        const FVector Center = Data->BoundingBox.GetCenter();
                        const FVector Half = (Data->BoundingBox.Max - Data->BoundingBox.Min) * 0.5f;
                        UBOOL bInside = 1;
                        for (INT i = 0; i < 6 && bInside; i++)
                        {
                            const FPlane& P = Info->FrustumPlanes[i];
                            const FLOAT PushOut = Abs(Half.X * P.X) + Abs(Half.Y * P.Y) + Abs(Half.Z * P.Z);
                            bInside = PlaneDot(P, Center) >= -PushOut;
                        }
                        if (bInside)
                            PushLink(ActorProjectors, Info);
                    }
                }
            }

            Lighting = BuildActorLighting(Sphere, Picked, NumPicked);
            if (!Lighting)
            {
                Data->Unknown0EC[0] = NearestDir.X;
                Data->Unknown0EC[1] = NearestDir.Y;
                Data->Unknown0EC[2] = NearestDir.Z;
            }
        } while (0);

        const UBOOL bBatch = bLitAny && Actor->DrawType == 8 && Actor->bStatic && !Actor->Projectors.Num()
            && !ActorProjectors && !Lighting && State->Level->Engine->UseStaticMeshBatching && Actor->StaticSectionBatches.Num();
        if (bBatch)
            AddStaticMeshToBatches(&State->Batches, Data, SceneNode, RI);
        else
        {
            RI->PushState(0x8000000e);
            RI->SetCullMode(static_cast<ECullMode>(SceneNode->Determinant * Data->Determinant < 0.f ? 1 : 0));
            RenderActorToScene(Actor, SceneNode, Lighting, ActorProjectors, RI);
            RI->PopState(0);
        }
    }

    // 0x001740ab
    void RenderTranslucentBsp(FLevelRenderState* State)
    {
        NOT_DECOMPILED(0x001740ab);
    }

    // 0x0019abd5
    void RenderStaticMeshBatches(FLevelRenderState* State, FLevelSceneNode* SceneNode, FRenderInterface* RI)
    {
        NOT_DECOMPILED(0x0019abd5);
    }

    // what a hit test reports for a bsp surface. 0x10 bytes on the xbox, with a vtable where the first field is.
    struct FBspSurfHit
    {
        INT Unknown0;
        INT Unknown4;
        INT Unknown8;
        INT iSurf;
    };

    // the triangle fans of a draw list's nodes. xbox vtable 0x003dfb38.
    class FBspIndexBuffer : public FIndexBuffer
    {
    public:
        FBspDrawList* List;
        _WORD MinIndex;
        _WORD MaxIndex;

        // 0x001a479f
        explicit FBspIndexBuffer(FBspDrawList* InList) : List(InList), MinIndex(0x7fff), MaxIndex(0)
        {
            CacheId = MakeCacheId(RRT_IndexBuffer);
        }
        // 0x001a4801
        INT GetSize() override { return List->NumTriangles * 3 * sizeof(_WORD); }
        // 0x001a4811
        void GetContents(void* Data) override
        {
            _WORD* Out = static_cast<_WORD*>(Data);
            for (INT i = 0; i < List->NumNodes; i++)
            {
                const FBspNode& Node = List->Model->Nodes[List->Nodes[i]];
                if (!Node.NumVertices)
                    continue;
                for (INT v = 2; v < Node.NumVertices; v++)
                {
                    *Out++ = static_cast<_WORD>(Node.iFirstVertex);
                    *Out++ = static_cast<_WORD>(Node.iFirstVertex + v);
                    *Out++ = static_cast<_WORD>(Node.iFirstVertex + v - 1);
                }
                MinIndex = Min<_WORD>(MinIndex, static_cast<_WORD>(Node.iFirstVertex));
                MaxIndex = Max<_WORD>(MaxIndex, static_cast<_WORD>(Node.iFirstVertex + Node.NumVertices - 1));
            }
        }
        // 0x001a480d
        INT GetIndexSize() override { return sizeof(_WORD); }
    };

    // the solid colour material the lighting view modes draw with
    UShader* GLightingModeShader = nullptr;

    // 0x001a5817
    void RenderBspLightPass(FBspLightDrawList* List, FLevelSceneNode* SceneNode, FRenderInterface* RI)
    {
        NOT_DECOMPILED(0x001a5817);
    }

    // a hue for the debug colour views: the 8 bit id, three ways
    FPlane DebugHue(INT Id)
    {
        const FLOAT Scale = 1.f / 256.f;
        return FPlane((Id * 0x43 & 0xff) * Scale, (Id * 0x5b & 0xff) * Scale, (Id * -0x39 & 0xff) * Scale, 0.f);
    }

    // the debug colour of one node in rendmap 2, 3 and 4
    FPlane NodeDebugColor(FBspDrawList* List, FLevelSceneNode* SceneNode, const FBspSection& Section, INT iNode, const FBspNode& Node, INT RendMap)
    {
        if (RendMap == 3)
            return DebugHue(Section.Material ? Section.Material->GetIndex() : 0);
        if (RendMap != 2 || !SceneNode->Model->NumZones)
            return FPlane(1.f, 1.f, 1.f, 0.f);
        const BYTE Zone = Node.iZone[PlaneDot(List->Model->Surfs[Node.iSurf].Plane, SceneNode->ViewOrigin) >= 0.f ? 1 : 0];
        const FPlane Hue = Zone ? DebugHue(Zone) : FPlane(1.f, 1.f, 1.f, 0.f);
        const FLOAT Brightness = (iNode & 7) * 0.0625f + 0.5f;
        return FPlane(Hue.X * Brightness, Hue.Y * Brightness, Hue.Z * Brightness, 0.f);
    }

    // 0x001a5ec9. draws a section's nodes, then its light passes and selection.
    void RenderBspDrawList(FBspSectionDrawList* List, FLevelSceneNode* SceneNode, FRenderInterface* RI)
    {
        if (List->NumTriangles <= 0)
            return;
        UModel* Model = List->Model;
        UViewport* Viewport = SceneNode->Viewport;
        FBspSection& Section = Model->Sections[List->iSection];
        RI->PushState(0x8000000e);
        UBOOL bBatched = !Viewport->bHitTesting;
        const INT RendMap = Viewport->Actor->RendMap;

        FBaseTexture* LightMap = nullptr;
        if (ViewportHasDynamicLights(Viewport) && !(Section.PolyFlags & 0x400000)
            && Section.iLightMapTexture != INDEX_NONE && Section.iLightMapTexture < Model->LightMapTextures.Num())
        {
            // FLightMapTexture and FStaticLightMapTexture have no texture interface yet, so bsp draws without
            // light maps. the xbox passes the texture, or its static copy when the device (+0x50) has one current.
        }

        FVertexStream* Stream = &Section.VertexStream;
        RI->SetVertexStreams(VS_FixedFunction, &Stream, 1);

        if (RendMap == 2 || RendMap == 3 || RendMap == 4)
        {
            if (!GLightingModeShader)
            {
                GLightingModeShader = static_cast<UShader*>(UObject::StaticConstructObject(UShader::StaticClass()));
                GGlobalTempObjects->AddGlobalObject(reinterpret_cast<UObject**>(&GLightingModeShader));
            }
            RI->EnableLighting(1, 0, 0, nullptr, 0, FSphere(FVector(0.f, 0.f, 0.f), 0.f), 0);
            RI->SetMaterial(GLightingModeShader);
            bBatched = 0;
        }
        else
        {
            RI->EnableLighting(0, 0, 1, LightMap, RendMap == 7, FSphere(FVector(0.f, 0.f, 0.f), 0.f), 0);
            Section.Material->CachedType = 0x80000000;
            RI->SetMaterial(Section.Material);
        }

        FBspIndexBuffer Indices(List);
        const INT BaseIndex = RI->SetDynamicIndexBuffer(&Indices, 0);
        if (Section.PolyFlags & 0x4000100)
            RI->SetCullMode(CM_None);

        if (bBatched)
            RI->DrawPrimitive(PT_TriangleList, BaseIndex, List->NumTriangles, Indices.MinIndex, Indices.MaxIndex);
        else
        {
            INT Offset = 0;
            for (INT i = 0; i < List->NumNodes; i++)
            {
                const INT iNode = List->Nodes[i];
                const FBspNode& Node = Model->Nodes[iNode];
                if (RendMap == 2 || RendMap == 3 || RendMap == 4)
                    RI->SetAmbientLight(FColor(NodeDebugColor(List, SceneNode, Section, iNode, Node, RendMap)));
                if (Viewport->bHitTesting)
                {
                    const FBspSurfHit Hit{ 0, 0, 0, Node.iSurf };
                    Viewport->PushHit(&Hit, sizeof(Hit));
                }
                RI->DrawPrimitive(PT_TriangleList, BaseIndex + Offset, Node.NumVertices - 2, Indices.MinIndex, Indices.MaxIndex);
                if (Viewport->bHitTesting)
                    Viewport->PopHit(0);
                Offset += (Node.NumVertices - 2) * 3;
            }
        }

        if (!Viewport->bHitTesting)
        {
            if (ViewportHasDynamicLights(Viewport) && !(Section.PolyFlags & 0x400000))
                for (TMemLink<FBspLightDrawList*>* Link = List->LightLists; Link; Link = Link->Next)
                    RenderBspLightPass(Link->Value, SceneNode, RI);

            if ((Section.PolyFlags & 0x2000000) && (Viewport->Actor->ShowFlags & 0x20000))
            {
                static FSolidColorTexture Texture(FColor(0x0a, 0x05, 0x3c, 0xff));
                static UProxyBitmapMaterial* Proxy = nullptr;
                static UFinalBlend* Blend = nullptr;
                if (!Proxy)
                {
                    Proxy = static_cast<UProxyBitmapMaterial*>(UObject::StaticConstructObject(UProxyBitmapMaterial::StaticClass()));
                    GGlobalTempObjects->AddGlobalObject(reinterpret_cast<UObject**>(&Proxy));
                    Proxy->SetTextureInterface(&Texture);
                }
                if (!Blend)
                {
                    Blend = static_cast<UFinalBlend*>(UObject::StaticConstructObject(UFinalBlend::StaticClass()));
                    GGlobalTempObjects->AddGlobalObject(reinterpret_cast<UObject**>(&Blend));
                    Blend->Material = Proxy;
                    Blend->FrameBufferBlending = 6;
                    Blend->ZWrite = 0;
                }
                RI->EnableLighting(0, 0, 0, nullptr, 0, FSphere(FVector(0.f, 0.f, 0.f), 0.f), 0);
                RI->SetMaterial(Blend);
                RI->DrawPrimitive(PT_TriangleList, BaseIndex, List->NumTriangles, Indices.MinIndex, Indices.MaxIndex);
            }
        }
        RI->PopState(0);
    }

    // 0x001a5cb1. marks where a child view shows through this section.
    void RenderBspStencilList(FBspStencilDrawList* List, FLevelSceneNode* SceneNode, FRenderInterface* RI)
    {
        if (List->NumTriangles <= 0)
            return;
        RI->PushState(0x8000000e);
        static FSolidColorTexture Texture(FColor(0x80, 0x80, 0x80, 0xff));
        static UProxyBitmapMaterial* Proxy = nullptr;
        static UFinalBlend* Blend = nullptr;
        if (!Proxy)
        {
            Proxy = static_cast<UProxyBitmapMaterial*>(UObject::StaticConstructObject(UProxyBitmapMaterial::StaticClass()));
            GGlobalTempObjects->AddGlobalObject(reinterpret_cast<UObject**>(&Proxy));
            Proxy->SetTextureInterface(&Texture);
        }
        if (!Blend)
        {
            Blend = static_cast<UFinalBlend*>(UObject::StaticConstructObject(UFinalBlend::StaticClass()));
            GGlobalTempObjects->AddGlobalObject(reinterpret_cast<UObject**>(&Blend));
            Blend->Material = Proxy;
            Blend->FrameBufferBlending = 0;
            Blend->ZWrite = 1;
            Blend->TwoSided = 1;
        }
        RI->EnableLighting(0, 0, 0, nullptr, 0, FSphere(FVector(0.f, 0.f, 0.f), 0.f), 0);
        RI->SetMaterial(Blend);
        if (SceneNode->StencilMask)
            RI->SetStencilOp(6, SceneNode->StencilMask, SceneNode->StencilMask, 1, 1, 3, List->StencilMask);
        else
        {
            const DWORD WriteMask = List->StencilMask;
            const DWORD Depth = SceneNode->Viewport->Actor && SceneNode->Viewport->Actor->RendMap == 8 ? 0xf : 0;
            RI->SetStencilOp(3, ~Depth & ~WriteMask, ~Depth & ~WriteMask, 1, 1, 3, WriteMask);
        }
        FVertexStream* Stream = &List->Model->Sections[List->iSection].VertexStream;
        RI->SetVertexStreams(VS_FixedFunction, &Stream, 1);
        FBspIndexBuffer Indices(List);
        const INT BaseIndex = RI->SetDynamicIndexBuffer(&Indices, 0);
        RI->DrawPrimitive(PT_TriangleList, BaseIndex, List->NumTriangles, Indices.MinIndex, Indices.MaxIndex);
        RI->PopState(0);
    }

    // 0x0019ba28
    void RenderProjectedShadow(void* Shadow, FLevelSceneNode* SceneNode, FRenderInterface* RI)
    {
        NOT_DECOMPILED(0x0019ba28);
    }

    // starts or ends the actor's occlusion query around its draw
    void BeginActorQuery(FLevelSceneNode* SceneNode, FActorRenderData* Data)
    {
        if (!SceneNode->CanUseHardwareOcclusion())
            return;
        UViewport* Viewport = SceneNode->Viewport;
        if (MaskVisible(Data->QueryMask, FindSlot(Data->Viewports, Viewport)))
            Viewport->RI->BeginOcclusionQuery();
    }

    // 0x004aacac: wraps at 0x1000, which marks a query that was never issued
    DWORD GNextQueryIndex = 0;

    void EndActorQuery(FLevelSceneNode* SceneNode, FActorRenderData* Data)
    {
        UViewport* Viewport = SceneNode->Viewport;
        if (!SceneNode->CanUseHardwareOcclusion() || !MaskVisible(Data->QueryMask, FindSlot(Data->Viewports, Viewport)))
        {
            SetMaskBit(Data->VisibleMask, FindSlot(Data->Viewports, Viewport), 1);
            return;
        }
        const INT TrackerSlot = FindSlot(GOcclusion.Viewports, Viewport);
        const _WORD Index = static_cast<_WORD>(GNextQueryIndex);
        GNextQueryIndex = (GNextQueryIndex + 1) % 0x1000;
        FOcclusionQuery* Query = AllocateQuery();
        Query->Next = GOcclusion.Pending[TrackerSlot];
        Query->Actor = Data;
        Query->Projector = nullptr;
        Query->Index = Index;
        GOcclusion.Pending[TrackerSlot] = Query;
        Data->Queries[FindSlot(Data->Viewports, Viewport)] = Query;
        Viewport->RI->EndOcclusionQuery(Index);
    }

    // 0x001a50b3 and 0x001a5ec9 with a one node list
    void RenderTranslucentNode(FLevelRenderState* State, FTranslucentDraw* Draw, FLevelSceneNode* SceneNode, FRenderInterface* RI)
    {
        NOT_DECOMPILED(0x001a50b3);
    }

    void RenderActorWithQuery(FLevelRenderState* State, FActorRenderData* Data)
    {
        BeginActorQuery(State->SceneNode, Data);
        RenderActorData(State, Data);
        EndActorQuery(State->SceneNode, Data);
    }

    // decides whether a visible actor is drawn, and whether it is queried this frame
    void FileVisibleActor(FLevelRenderState* State, FActorRenderData* Data, INT OcclusionMode)
    {
        UViewport* Viewport = State->SceneNode->Viewport;
        if (OcclusionMode == 0 || OcclusionMode == 3 || MaskVisible(Data->VisibleMask, FindSlot(Data->Viewports, Viewport)))
            PushLink(State->VisibleActors, Data);
        UpdateActorOcclusion(State, Data, OcclusionMode);
    }

    // renders the child views (mirrors, warp zones) and frees them
    void RenderChildNodes(FLevelRenderState* State, FRenderInterface* RI)
    {
        for (TMemLink<FLevelSceneNode*>* Link = State->ChildNodes; Link; Link = Link->Next)
        {
            Link->Value->Render(RI);
            delete Link->Value;
        }
    }

    UFrameFX* FindFrameFX(APlayerController* Actor)
    {
        // the xbox walks the whole array, so the first entry decides
        UFrameFX* Result = nullptr;
        for (INT i = Actor->CameraEffects.Num() - 1; i >= 0; i--)
            Result = Cast<UFrameFX>(Actor->CameraEffects[i]);
        return Result;
    }
}

namespace
{
    // 0x0049f180: the target frame effects draw into
    FAuxRenderTarget* GFrameFXTarget = nullptr;
    // 0x004aac60: the shadows to draw at the end of the current pass
    TMemLink<void*>* GProjectedShadows = nullptr;
    // 0x004ab2b4 and 0x004ab3c4, cleared by each top level view
    INT GUnknown4AB2B4[64];
    INT GUnknown4AB3C4 = 0;

    void ResetFrameLeafList()
    {
        GUnknown4AB3C4 = 0;
        memset(GUnknown4AB2B4, 0, sizeof(GUnknown4AB2B4));
    }

    template <class T>
    T* PushZeroed(INT Count)
    {
        T* Data = reinterpret_cast<T*>(GMem.PushBytes(Count * sizeof(T), 16));
        memset(Data, 0, Count * sizeof(T));
        return Data;
    }

    // 0x176190 to 0x176375: the per-render lists
    void InitRenderLists(FLevelRenderState* State)
    {
        UModel* Model = State->Model;
        ULevel* Level = State->Level;
        State->LeafLights = PushZeroed<FDynamicLight**>(Model->UnknownA4.Num());
        State->LeafProjectors = PushZeroed<FProjectorRenderInfo**>(Model->UnknownA4.Num());
        State->SurfVisited = PushZeroed<BYTE>((Model->Surfs.Num() + 7) / 8);
        State->VisibleActors = nullptr;
        State->LeafVisibleActors = nullptr;
        State->Translucents = nullptr;
        State->DistortionActors = nullptr;
        State->Unknown36C = 0;
        State->Batches.Level = Level;
        State->Batches.Batches = reinterpret_cast<INT*>(GMem.PushBytes(Level->Unknown10F0.Num() * sizeof(INT), 16));
        State->Batches.BatchElements = PushZeroed<INT*>(Level->Unknown10F0.Num());
        State->Batches.NumElements = reinterpret_cast<INT*>(GMem.PushBytes(Level->Unknown10F0.Num() * sizeof(INT), 16));
        State->Batches.NumBatches = 0;
        State->SectionDrawLists = PushZeroed<FBspSectionDrawList*>(Model->Sections.Num());
        State->DrawSections = nullptr;
        State->StencilDrawLists = nullptr;
        State->StencilMasks = 0;
        State->ChildNodes = nullptr;
    }

    // 0x0006ce7d
    void RenderTerrain(ATerrainInfo* Terrain, FLevelSceneNode* SceneNode, FRenderInterface* RI, FZoneVisibility* Visibility,
        FDynamicLight** Lights, INT NumLights, FProjectorRenderInfo** Projectors, INT NumProjectors)
    {
        NOT_DECOMPILED(0x0006ce7d);
    }

    // 0x0006dfc3
    void RenderTerrainDecoLayers(ATerrainInfo* Terrain, FLevelSceneNode* SceneNode, FRenderInterface* RI, FZoneVisibility* Visibility)
    {
        NOT_DECOMPILED(0x0006dfc3);
    }

    // 0x0013d0ec
    void RenderCoronas(FLevelSceneNode* SceneNode, FRenderInterface* RI)
    {
        NOT_DECOMPILED(0x0013d0ec);
    }

    // whether the zone can show terrain to this view
    UBOOL ZoneDrawsTerrain(FLevelRenderState* State, INT Zone, AZoneInfo* ZoneActor)
    {
        FLevelSceneNode* SceneNode = State->SceneNode;
        return ZoneActor->bTerrainZone
            && (!SceneNode->ViewZone || (State->ZoneMask & (QWORD(1) << Zone)))
            && Zone != SceneNode->InvisibleZone;
    }

    void RenderLevelTerrain(FLevelRenderState* State, FLevelSceneNode* SceneNode, FRenderInterface* RI,
        FDynamicLight** Lights, INT NumLights, FProjectorRenderInfo** Projectors, INT NumProjectors)
    {
        UViewport* Viewport = SceneNode->Viewport;
        if (!(Viewport->Actor->ShowFlags & 0x40000))
            return;
        for (INT Zone = 0; Zone < State->Model->NumZones; Zone++)
        {
            AZoneInfo* ZoneActor = static_cast<AZoneInfo*>(State->Level->GetZoneActor(Zone));
            if (!ZoneDrawsTerrain(State, Zone, ZoneActor))
                continue;
            for (INT i = 0; i < ZoneActor->Terrains.Num(); i++)
            {
                ATerrainInfo* Terrain = ZoneActor->Terrains[i];
                // 0x1773fc to 0x177ab7 bakes the terrain's layers for a flag at 0x0045a77c that nothing ever sets; left out
                RI->PushState(0x8000000e);
                if (Terrain->Inverted)
                    RI->SetCullMode(static_cast<ECullMode>(SceneNode->Determinant < 0.f ? 0 : 1));
                RenderTerrain(Terrain, SceneNode, RI, &State->Zones[SceneNode->ViewZone ? Zone : 0], Lights, NumLights, Projectors, NumProjectors);
                RI->PopState(0);
            }
        }
    }

    void RenderDecoLayers(FLevelRenderState* State, FLevelSceneNode* SceneNode, FRenderInterface* RI)
    {
        UViewport* Viewport = SceneNode->Viewport;
        if (!State->Client->DecoLayers || !(Viewport->Actor->ShowFlags & 0x40000))
            return;
        RI->PushState(0x8000000e);
        for (INT Zone = 0; Zone < State->Model->NumZones; Zone++)
        {
            AZoneInfo* ZoneActor = static_cast<AZoneInfo*>(State->Level->GetZoneActor(Zone));
            if (!ZoneDrawsTerrain(State, Zone, ZoneActor))
                continue;
            for (INT i = 0; i < ZoneActor->Terrains.Num(); i++)
            {
                ATerrainInfo* Terrain = ZoneActor->Terrains[i];
                if (Terrain->Inverted)
                    RI->SetCullMode(static_cast<ECullMode>(SceneNode->Determinant < 0.f ? 0 : 1));
                RenderTerrainDecoLayers(Terrain, SceneNode, RI, &State->Zones[SceneNode->ViewZone ? Zone : 0]);
                if (Terrain->Inverted)
                    RI->SetCullMode(static_cast<ECullMode>(SceneNode->Determinant < 0.f ? 1 : 0));
            }
        }
        RI->PopState(0);
    }

    // 0x004ab424, 0x004ab408, 0x004ab40c: the tile that darkens outside the child views' stencil
    UProxyBitmapMaterial* GStencilProxy = nullptr;
    UFinalBlend* GStencilBlend = nullptr;

    void DrawStencilComposite(FLevelRenderState* State, UViewport* Viewport, FRenderInterface* RI)
    {
        RI->PushState(0x8000000e);
        if (!GStencilProxy)
        {
            static FSolidColorTexture Texture(FColor(0, 0, 0, 255));
            GStencilProxy = static_cast<UProxyBitmapMaterial*>(UObject::StaticConstructObject(UProxyBitmapMaterial::StaticClass()));
            GGlobalTempObjects->AddGlobalObject(reinterpret_cast<UObject**>(&GStencilProxy));
            GStencilProxy->SetTextureInterface(&Texture);
        }
        if (!GStencilBlend)
        {
            GStencilBlend = static_cast<UFinalBlend*>(UObject::StaticConstructObject(UFinalBlend::StaticClass()));
            GGlobalTempObjects->AddGlobalObject(reinterpret_cast<UObject**>(&GStencilBlend));
            GStencilBlend->Material = GStencilProxy;
            GStencilBlend->FrameBufferBlending = 7;
            GStencilBlend->ZWrite = 0;
            GStencilBlend->TwoSided = 1;
        }
        RI->SetStencilOp(8, ~State->StencilMasks, 0xffffffff, 1, 1, 3, State->StencilMasks);
        const FLOAT SizeX = static_cast<FLOAT>(Viewport->SizeX);
        const FLOAT SizeY = static_cast<FLOAT>(Viewport->SizeY);
        FCanvasUtil Canvas(&Viewport->RenderTarget, RI);
        Canvas.DrawTile(0.f, 0.f, SizeX, SizeY, 0.f, 0.f, 0.f, 0.f, 1.f, GStencilBlend, FColor(0, 0, 0, 255));
        RI->PopState(0);
    }

    void FlushProjectedShadows(FLevelSceneNode* SceneNode, FRenderInterface* RI)
    {
        if (!SceneNode->Viewport->bHitTesting)
            for (TMemLink<void*>* Link = GProjectedShadows; Link; Link = Link->Next)
                RenderProjectedShadow(Link->Value, SceneNode, RI);
        GProjectedShadows = nullptr;
    }

    void RenderTranslucents(FLevelRenderState* State, FLevelSceneNode* SceneNode, FRenderInterface* RI, TMemLink<void*>* SavedShadows)
    {
        TArray<FActorRenderData*> Particles;
        for (FTranslucentDraw* Draw = State->Translucents; Draw; Draw = Draw->Next)
        {
            if (Draw->bBspNode)
            {
                RI->PushState(0x8000000e);
                RenderTranslucentNode(State, Draw, SceneNode, RI);
                RI->PopState(0);
            }
            else if (Draw->Actor->Actor->DrawType == 10)
                Particles.AddItem(Draw->Actor);
            else
            {
                RenderActorData(State, Draw->Actor);
                if (State->Batches.NumBatches)
                    RenderStaticMeshBatches(State, SceneNode, RI);
            }
            FlushProjectedShadows(SceneNode, RI);
        }
        GProjectedShadows = SavedShadows;
        for (INT i = 0; i < Particles.Num(); i++)
            RenderActorWithQuery(State, Particles[i]);
    }
}

// 0x0017578d. gathers what the view can see and draws it.
void RenderLevel(FLevelSceneNode* SceneNode, FRenderInterface* RI)
{
    ULevel* Level = SceneNode->Level;
    UModel* Model = SceneNode->Model;
    UViewport* Viewport = SceneNode->Viewport;
    FMemMark Mark(GMem);

    if (GTopLevelState && !GGatherState)
    {
        delete GTopLevelState;
        GTopLevelState = nullptr;
    }
    if (!GTopLevelState)
        GTopLevelState = new FLevelRenderState;

    // a child view rendered during the top level one gathers nothing of its own
    FLevelRenderState LocalState;
    FLevelRenderState* State = GGatherState ? &LocalState : GTopLevelState;

    if (++GRenderTag == 0)
    {
        GRenderTag = 1;
        for (INT i = 0; i < Level->Actors.Num(); i++)
            if (Level->Actors[i] && Level->Actors[i]->ActorRenderData)
                Level->Actors[i]->ActorRenderData->RenderTag = 0;
    }
    State->SceneNode = SceneNode;
    State->RI = RI;
    State->Level = Level;
    State->Model = Model;
    State->Client = Cast<UClient>(Viewport->GetOuter());

    if (!SceneNode->Parent)
        ResetFrameLeafList();

    if (Viewport->Actor->UseFixedVisibility)
        RI->SetTransform(TT_WorldToCamera, Viewport->Actor->RenderWorldToCamera);
    else
        RI->SetTransform(TT_WorldToCamera, SceneNode->WorldToCamera);
    RI->SetTransform(TT_CameraToScreen, SceneNode->CameraToScreen);
    RI->SetCullMode(static_cast<ECullMode>(SceneNode->Determinant < 0.f ? 1 : 0));

    FDynamicLight* Lights[256];
    FProjectorRenderInfo* Projectors[256];
    INT NumLights = 0;
    INT NumProjectors = 0;
    const INT OcclusionMode = SceneNode->CanUseHardwareOcclusion() ? State->Client->HWCull : 0;

    if (!GGatherState)
    {
        GatherFrameObjects(State, Viewport, OcclusionMode, Lights, NumLights, Projectors, NumProjectors);
    }
    else
    {
        State->LeafActors = GGatherState->LeafActors;
        State->Actors = GGatherState->Actors;
        NumLights = GGatherLightCount;
        NumProjectors = GGatherProjectorCount;
        memcpy(Lights, GGatherLights, NumLights * sizeof(FDynamicLight*));
        memcpy(Projectors, GGatherProjectors, NumProjectors * sizeof(FProjectorRenderInfo*));
    }
    GGatherProjectorCount = NumProjectors;
    GGatherLightCount = NumLights;

    InitRenderLists(State);
    TMemLink<void*>* SavedShadows = GProjectedShadows;
    GProjectedShadows = nullptr;

    // the zones this view can look into
    if (Viewport->Unknown18C == 0)
    {
        auto* Volume = new (GMem.PushBytes(sizeof(FConvexVolume), 16)) FConvexVolume(SceneNode->GetViewFrustum());
        auto* Link = reinterpret_cast<TMemLink<FConvexVolume*>*>(GMem.PushBytes(sizeof(TMemLink<FConvexVolume*>), 16));
        Link->Value = Volume;
        Link->Next = nullptr;
        State->Zones[SceneNode->ViewZone].Volumes = Link;
        State->ActiveZones = nullptr;
        PushLink(State->ActiveZones, SceneNode->ViewZone);
        State->ZoneMask = QWORD(1) << SceneNode->ViewZone;
    }
    else
    {
        State->ActiveZones = nullptr;
        for (INT i = 1; i < Model->NumZones; i++)
            PushLink(State->ActiveZones, i);
        State->ZoneMask = (QWORD(1) << Model->NumZones) - 1;
        for (INT i = 0; i < Model->NumZones; i++)
        {
            auto* Link = reinterpret_cast<TMemLink<FConvexVolume*>*>(GMem.PushBytes(sizeof(TMemLink<FConvexVolume*>), 16));
            Link->Value = new (GMem.PushBytes(sizeof(FConvexVolume), 16)) FConvexVolume;
            Link->Next = nullptr;
            State->Zones[i].Volumes = Link;
        }
    }
    AddZoneAntiPortals(State, SceneNode->ViewZone);

    FBspFrame* Root = nullptr;
    if (Model->Nodes.Num())
    {
        Root = NewBspFrame(NumLights, NumProjectors);
        memcpy(Root->Lights, Lights, NumLights * sizeof(void*));
        memcpy(Root->Projectors, Projectors, NumProjectors * sizeof(void*));
        Root->bVisited = 0;
        Root->iNode = 0;
        Root->bOutside = Model->RootOutside;
        Root->Parent = nullptr;
    }

    // anti portals in the root zone hide the bsp as it is walked
    for (TMemLink<FActorRenderData*>* Link = State->Actors; Link; Link = Link->Next)
    {
        FActorRenderData* Data = Link->Value;
        if (Data->Actor->DrawType == 11 && Data->Actor->AntiPortal && (Viewport->Actor->ShowFlags & 0x800)
            && State->Zones[0].BoxVisible(Data->BoundingBox) && WithinCullDistance(SceneNode, Data))
            PushLink(State->Zones[0].AntiPortals, BuildAntiPortalVolume(SceneNode->ViewOrigin, Data));
    }

    TraverseBsp(State, Root);

    // the actors that are not anti portals
    for (TMemLink<FActorRenderData*>* Link = State->Actors; Link; Link = Link->Next)
    {
        FActorRenderData* Data = Link->Value;
        if (Data->Actor->DrawType == 11 && Data->Actor->AntiPortal && (Viewport->Actor->ShowFlags & 0x800))
            continue;
        if (State->Zones[0].BoxVisible(Data->BoundingBox) && WithinCullDistance(SceneNode, Data))
            FileVisibleActor(State, Data, OcclusionMode);
    }

    URenderDevice* RenDev = Viewport->RenDev;
    // the first clause tests the never set 0x0045a77c, so it always passes
    if (!RenDev->Unknown54 && State->ChildNodes)
    {
        RenderChildNodes(State, RI);
        UFrameFX* FrameFX = FindFrameFX(Viewport->Actor);
        if (FrameFX && GFrameFXTarget)
            RI->SetViewport(0, 0, GFrameFXTarget->GetWidth(), GFrameFXTarget->GetHeight());
        RI->Clear(0, FColor(0, 0, 0, 255), 1, 1.f, 0, 0);
        if (FrameFX && GFrameFXTarget)
            RI->SetViewport(Viewport->Unknown88, Viewport->Unknown8C, Viewport->SizeX, Viewport->SizeY);
    }

    RenderLevelTerrain(State, SceneNode, RI, Lights, NumLights, Projectors, NumProjectors);

    RI->PushState(0x8000000e);
    RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
    for (TMemLink<INT>* Link = State->DrawSections; Link; Link = Link->Next)
        RenderBspDrawList(State->SectionDrawLists[Link->Value], SceneNode, RI);
    for (TMemLink<FActorRenderData*>* Link = State->VisibleActors; Link; Link = Link->Next)
        RenderActorWithQuery(State, Link->Value);
    for (TMemLink<FActorRenderData*>* Link = State->LeafVisibleActors; Link; Link = Link->Next)
        RenderActorWithQuery(State, Link->Value);

    RenderStaticMeshBatches(State, SceneNode, RI);
    FlushProjectedShadows(SceneNode, RI);
    RI->PopState(0);

    if (RenDev->Unknown54)
    {
        for (TMemLink<FBspStencilDrawList*>* Link = State->StencilDrawLists; Link; Link = Link->Next)
            RenderBspStencilList(Link->Value, SceneNode, RI);
        if (State->StencilMasks)
            DrawStencilComposite(State, Viewport, RI);
        RenderChildNodes(State, RI);
    }

    RenderTranslucentBsp(State);
    RenderDecoLayers(State, SceneNode, RI);
    RenderTranslucents(State, SceneNode, RI, SavedShadows);

    if (!SceneNode->Parent && (Viewport->Actor->ShowFlags & 0x400000))
    {
        RI->PushState(0x8000000e);
        RenderCoronas(SceneNode, RI);
        RI->PopState(0);
    }

    if (GGatherState == State)
        GGatherState = nullptr;
    Mark.Pop();
}
