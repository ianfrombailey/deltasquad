#pragma once

#include "UnRender.h"

struct FProjectorRenderInfo;

// a singly linked node allocated on GMem for one render
template <class T>
struct TMemLink
{
    T         Value;
    TMemLink* Next;
};

template <class T>
inline void PushLink(TMemLink<T>*& Head, T Value)
{
    auto* Link = reinterpret_cast<TMemLink<T>*>(GMem.PushBytes(sizeof(TMemLink<T>), 16));
    Link->Value = Value;
    Link->Next = Head;
    Head = Link;
}

// what can be seen in one zone: its view volumes minus its anti portals. 12 bytes on the xbox, vtable 0x003de3d4.
struct FZoneVisibility
{
    TMemLink<FConvexVolume*>* Volumes = nullptr;
    TMemLink<FConvexVolume*>* AntiPortals = nullptr;

    UBOOL SphereVisible(const FPlane& Sphere);
    UBOOL BoxVisible(const FBox& Box);
};

// one hardware occlusion query waiting on the gpu. 0x10 bytes on the xbox.
struct FOcclusionQuery
{
    FActorRenderData*     Actor;
    FProjectorRenderInfo* Projector;
    _WORD                 Index;    // 0x1000 and up means it was never issued
    FOcclusionQuery*      Next;
};

// the queries of up to four viewports. a global at 0x004aac78 on the xbox.
struct FOcclusionTracker
{
    UViewport*       Viewports[4] = {};
    FOcclusionQuery* Pending[4] = {};
    FOcclusionQuery* Issued[4] = {};

    void Flush(FSceneNode* SceneNode);
};

// the bsp nodes of one render section to draw together
struct FBspDrawList
{
    UModel* Model;        // 0x00
    INT     iSection;     // 0x04
    INT     NumNodes;     // 0x08
    INT     NumTriangles; // 0x0c
    INT*    Nodes;        // 0x10

    // 0x0016fa53
    FBspDrawList(UModel* InModel, INT InSection);
    // 0x001a36bd
    void AddNode(INT iNode);
};

// the nodes of a section in a child view's stencil mask. 0x18 bytes on the xbox.
struct FBspStencilDrawList : FBspDrawList
{
    DWORD StencilMask;    // 0x14

    FBspStencilDrawList(UModel* InModel, INT InSection, DWORD InMask) : FBspDrawList(InModel, InSection), StencilMask(InMask) {}
};

struct FBspLightDrawList;

// the nodes of a section and the lights and projectors on them. 0x1c bytes on the xbox.
struct FBspSectionDrawList : FBspDrawList
{
    TMemLink<FBspLightDrawList*>* LightLists = nullptr;  // 0x14
    void*                         Projectors = nullptr;  // 0x18

    FBspSectionDrawList(UModel* InModel, INT InSection) : FBspDrawList(InModel, InSection) {}
    // 0x001a50b3
    void AddLitNode(INT iNode, FDynamicLight** Lights, INT NumLights, FProjectorRenderInfo** InProjectors, INT NumProjectors, FLevelSceneNode* SceneNode);
};

// the static mesh sections to draw this frame, by batch. 0x14 bytes on the xbox.
struct FStaticMeshBatchList
{
    ULevel* Level;          // 0x00
    INT*    Batches;        // 0x04
    INT**   BatchElements;  // 0x08
    INT*    NumElements;    // 0x0c
    INT     NumBatches;     // 0x10
};

// everything one render of a level gathers. 0x370 bytes on the xbox; the name is invented.
struct FLevelRenderState
{
    FLevelSceneNode*             SceneNode;      // 0x00
    FRenderInterface*            RI;             // 0x04
    ULevel*                      Level;          // 0x08
    UModel*                      Model;          // 0x0c
    UClient*                     Client;         // 0x10
    TMemLink<FActorRenderData*>** LeafActors;    // 0x14
    TMemLink<FActorRenderData*>* Actors;         // 0x18
    FZoneVisibility              Zones[64];      // 0x1c
    TMemLink<INT>*               ActiveZones;    // 0x31c
    QWORD                        ZoneMask;       // 0x320
    BYTE*                        SurfVisited;    // 0x328
    TMemLink<FLevelSceneNode*>*  ChildNodes;     // 0x32c
    FDynamicLight***             LeafLights;     // 0x330
    FProjectorRenderInfo***      LeafProjectors; // 0x334
    TMemLink<FActorRenderData*>* VisibleActors;  // 0x338
    TMemLink<FActorRenderData*>* LeafVisibleActors; // 0x33c
    struct FTranslucentDraw*     Translucents;   // 0x340
    TMemLink<FActorRenderData*>* DistortionActors; // 0x344, drawn in the distortion pass, malloc'd
    FStaticMeshBatchList         Batches;        // 0x348
    FBspSectionDrawList**        SectionDrawLists; // 0x35c
    TMemLink<INT>*               DrawSections;   // 0x360
    TMemLink<FBspStencilDrawList*>* StencilDrawLists; // 0x364
    DWORD                        StencilMasks;   // 0x368
    BYTE                         Unknown36C;     // 0x36c
};

// something drawn back to front after the opaque passes. 0x20 bytes on the xbox.
struct FTranslucentDraw
{
    INT                    bBspNode;      // 0x00
    INT                    iNode;         // 0x04
    FDynamicLight**        Lights;        // 0x08
    INT                    NumLights;     // 0x0c
    FProjectorRenderInfo** Projectors;    // 0x10
    INT                    NumProjectors; // 0x14
    FActorRenderData*      Actor;         // 0x18
    FTranslucentDraw*      Next;          // 0x1c
};

// a step of the bsp walk. 0x2c bytes on the xbox plus the lists after it.
struct FBspFrame
{
    FBspFrame*             Parent;       // 0x00
    INT                    iNode;        // 0x04
    UBOOL                  bOutside;     // 0x08
    INT                    iFar;         // 0x0c
    UBOOL                  bFarOutside;  // 0x10
    INT                    iFarLeaf;     // 0x14
    UBOOL                  bVisited;     // 0x18
    FProjectorRenderInfo** Projectors;   // 0x1c
    FDynamicLight**        Lights;       // 0x20
    INT                    NumLights;    // 0x24
    INT                    NumProjectors; // 0x28
};
