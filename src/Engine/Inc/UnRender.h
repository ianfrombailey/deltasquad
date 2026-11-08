#pragma once

#include "UnRenderResource.h"

class UViewport;
class AActor;
class FRenderInterface;
class ULevel;
class UModel;
class AProjector;
class FLevelSceneNode;
class FCameraSceneNode;
class FActorSceneNode;
class FSkySceneNode;
class FMirrorSceneNode;
class FWarpZoneSceneNode;

// a view to render: where it goes and the camera transforms. xbox vtable 0x003dcb54, members in the pc order.
class FSceneNode
{
public:
    UViewport*     Viewport;      // 0x04
    FRenderTarget* RenderTarget;  // 0x08
    FSceneNode*    Parent;        // 0x0c
    INT            Recursion;     // 0x10
    FMatrix        WorldToCamera;  // 0x14
    FMatrix        CameraToWorld;  // 0x54
    FMatrix        CameraToScreen; // 0x94
    FMatrix        ScreenToCamera; // 0xd4
    FMatrix        WorldToScreen;  // 0x114
    FMatrix        ScreenToWorld;  // 0x154
    FVector        ViewOrigin;     // 0x194
    FVector        CameraX;        // 0x1a0
    FVector        CameraY;        // 0x1ac
    FLOAT          Determinant;    // 0x1b8

    // 0x001371d6
    FSceneNode(UViewport* InViewport, FRenderTarget* InRenderTarget)
        : Viewport(InViewport), RenderTarget(InRenderTarget), Parent(NULL), Recursion(0)
    {
    }

    virtual ~FSceneNode() {}
    virtual FSceneNode* GetLodSceneNode() { return this; }
    virtual void Render(FRenderInterface* RI) = 0;
    virtual FLevelSceneNode* GetLevelSceneNode() { return NULL; }
    virtual FCameraSceneNode* GetCameraSceneNode() { return NULL; }
    virtual FActorSceneNode* GetActorSceneNode() { return NULL; }
    virtual FSkySceneNode* GetSkySceneNode() { return NULL; }
    virtual FMirrorSceneNode* GetMirrorSceneNode() { return NULL; }
    virtual FWarpZoneSceneNode* GetWarpZoneSceneNode() { return NULL; }
    virtual UBOOL CanUseHardwareOcclusion() { return 0; }
};

// a view of the level. xbox vtable 0x003dcbc0; the constructor is not written yet.
class FLevelSceneNode : public FSceneNode
{
public:
    ULevel* Level;          // 0x1bc
    UModel* Model;          // 0x1c0
    AActor* ViewActor;      // 0x1c4
    INT     ViewZone;       // 0x1c8
    INT     InvisibleZone;  // 0x1cc
    DWORD   StencilMask;    // 0x1d0

    // 0x00141186
    void Render(FRenderInterface* RI) override;
    FLevelSceneNode* GetLevelSceneNode() override { return this; }
    // 0x000c8ebb. only for a top level view.
    UBOOL CanUseHardwareOcclusion() override { return Parent == NULL; }
    // 0x0013a460. whether the actor shows in this view.
    virtual UBOOL FilterActor(AActor* Actor);
    // 0x000c8eb5
    virtual UBOOL FilterAttachment(AActor* AttachedActor) { return 1; }
    // 0x00138b02
    virtual UBOOL FilterProjector(AProjector* Projector);
};

// a light the renderer lights with. 0x4c bytes on the xbox; the members after SortKey are not known.
class FDynamicLight
{
public:
    AActor* Actor;       // 0x00
    INT     Revision;    // 0x04
    FPlane  Color;       // 0x08
    FVector Position;    // 0x18
    FVector Direction;   // 0x24
    FLOAT   Radius;      // 0x30
    UBOOL   Dynamic;     // 0x34
    UBOOL   Changed;     // 0x38
    INT     SortKey;     // 0x3c
    INT     Unknown40[3]; // 0x40
};
