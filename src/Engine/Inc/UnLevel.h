#pragma once

class ULevel;
class UNetConnection;
class UChannel;
class AActor;
class UPrimitive;
class UMaterial;

// how a level answers a client asking to connect
enum EAcceptConnection
{
    ACCEPTC_Reject = 0,
    ACCEPTC_Accept = 1,
    ACCEPTC_Ignore = 2, // no reply, while the server travels
};

// what a level updates in a tick
enum ELevelTick
{
    LEVELTICK_TimeOnly      = 0,
    LEVELTICK_ViewportsOnly = 1,
    LEVELTICK_All           = 2,
};

// the latent actions a state frame can wait in; each is the index of the native that polls it
enum EPollSlotType
{
    EPOLL_FinishInterpolation = 302,
    EPOLL_Sleep               = 384,
    EPOLL_FinishAnim          = 385,
    EPOLL_FinishRotation      = 509,
    EPOLL_MoveToward          = 513,
    EPOLL_WaitForLanding      = 528,
};

// the net code's callbacks into a level or pending level
class FNetworkNotify
{
public:
    virtual EAcceptConnection NotifyAcceptingConnection() = 0;
    virtual void NotifyAcceptedConnection(UNetConnection* Connection) = 0;
    virtual UBOOL NotifyAcceptingChannel(UChannel* Channel) = 0;
    virtual ULevel* NotifyGetLevel() = 0;
    virtual void NotifyReceivedText(UNetConnection* Connection, const TCHAR* Text) = 0;
    virtual UBOOL NotifySendingFile(UNetConnection* Connection, FGuid GUID) = 0;
    virtual void NotifyReceivedFile(UNetConnection* Connection, INT PackageIndex, const TCHAR* Error, UBOOL Skipped) = 0;
    virtual void NotifyProgress(const TCHAR* Str1, const TCHAR* Str2, FLOAT Seconds) = 0;
};

// one hit of a collision check. checks chain their hits through Next.
struct FCheckResult
{
    FCheckResult* Next;
    AActor*       Actor;
    FVector       Location;
    FVector       Normal;
    UPrimitive*   Primitive;
    FLOAT         Time;
    INT           Item;
    UMaterial*    Material;
    // the surface type that was hit: the actor's, its static mesh's, the material's or the zone's
    BYTE          TypeOfMaterial;

    explicit FCheckResult(FLOAT InTime = 1.f)
        : Next(nullptr), Actor(nullptr), Location(0.f, 0.f, 0.f), Normal(0.f, 0.f, 0.f), Primitive(nullptr), Time(InTime),
          Item(INDEX_NONE), Material(nullptr), TypeOfMaterial(0) {}

    FCheckResult* GetNext() const { return Next; }
};

// the actor hash that answers collision queries. the checks' parameters are not known yet.
class FCollisionHashBase
{
public:
    virtual ~FCollisionHashBase() {}
    virtual void Tick() = 0;
    virtual void AddActor(AActor* Actor) = 0;
    virtual void RemoveActor(AActor* Actor) = 0;
    virtual FCheckResult* ActorLineCheck(FMemStack& Mem, const FVector& End, const FVector& Start, const FVector& Extent, DWORD TraceFlags, DWORD ExtraNodeFlags, AActor* SourceActor) = 0;
    virtual FCheckResult* ActorPointCheck(FMemStack& Mem, const FVector& Location, const FVector& Extent, DWORD TraceFlags,
        DWORD ExtraNodeFlags, UBOOL bSingleResult) = 0;
    virtual FCheckResult* ActorRadiusCheck(FMemStack& Mem, const FVector& Location, FLOAT Radius, DWORD ExtraNodeFlags, UClass* Class) = 0;
    virtual FCheckResult* ActorEncroachmentCheck(FMemStack& Mem, AActor* Actor, const FVector& Location, const FRotator& Rotation,
        DWORD TraceFlags, DWORD ExtraNodeFlags) = 0;
    virtual FCheckResult* ActorOverlapCheck(FMemStack& Mem, AActor* Actor, const FBox* Box, UBOOL bBlockKarma) = 0;
    virtual void CheckActorNotReferenced(AActor* Actor) = 0;
    virtual void CheckIsEmpty() = 0;
    virtual void CheckActorLocations(ULevel* Level) = 0;
    virtual void Serialize(FArchive& Ar) = 0;
};

// 0x0019a7be
FCollisionHashBase* GNewCollisionHash();

class FCollisionOctree;

// a cube of the octree. actors are stored in the smallest node that holds them, or in every leaf they touch.
class FOctreeNode
{
public:
    TArray<AActor*> Actors;
    // eight children, or null for a leaf
    FOctreeNode*    Children;

    // 0x002865ed
    FOctreeNode() : Children(nullptr) {}
    // 0x001d193a
    ~FOctreeNode();

    // 0x001d2774. stores the actor in the smallest node that contains its whole box.
    void SingleNodeFilter(AActor* Actor, FCollisionOctree* Octree, const FPlane* Bounds);
    // 0x001cfd6f. stores the actor in every node its box overlaps, unless it fills most of this one.
    void MultiNodeFilter(AActor* Actor, FCollisionOctree* Octree, const FPlane* Bounds);
    // 0x001d1f55
    void RemoveAllActors(FCollisionOctree* Octree);
    // 0x001d215d
    void FindNodes(const FBox& Box, UBOOL bMultiNode, TArray<FOctreeNode*>& Nodes, const FPlane* Bounds);
    // 0x001d1ee6
    void CheckIsEmpty();
    // 0x001d1fdc
    void Serialize(FArchive& Ar);
    // 0x001d0e6b
    void ActorPointCheck(FCollisionOctree* Octree, const FPlane* Bounds);
    // 0x001d1137
    void ActorRadiusCheck(FCollisionOctree* Octree, const FPlane* Bounds, UClass* Class);
    // 0x001d0b64
    void ActorEncroachmentCheck(FCollisionOctree* Octree, const FPlane* Bounds);
    // 0x001d13e6
    void ActorOverlapCheck(FCollisionOctree* Octree, const FPlane* Bounds);
    // 0x001d005b. walks the ray through the children in hit order, using each node's entry and exit times per axis.
    void ActorZeroExtentLineCheck(FCollisionOctree* Octree, FLOAT tx0, FLOAT ty0, FLOAT tz0, FLOAT tx1, FLOAT ty1, FLOAT tz1,
        const FPlane* Bounds);
    // 0x001d07a4. walks every child the swept box touches.
    void ActorNonZeroExtentLineCheck(FCollisionOctree* Octree, const FPlane* Bounds);

private:
    // 0x001d2618. a full node splits into children and filters its actors again.
    void StoreActor(AActor* Actor, FCollisionOctree* Octree, const FPlane* Bounds);
};

// the collision hash levels use: an octree over the whole world
class FCollisionOctree : public FCollisionHashBase
{
public:
    FOctreeNode* RootNode;
    // bumped by each check so an actor in several nodes is tested once
    DWORD        CollisionTag;
    // the current check's state; parts only other checks use are not known yet
    FCheckResult* ChkResult;
    FMemStack*    ChkMem;
    FVector       ChkEnd;
    // the line check's start, or the point check's location
    FVector       ChkStart;
    INT           Unknown2C[3];
    FVector       ChkDir;
    FVector       ChkOneOverDir;
    FVector       ChkExtent;
    DWORD         ChkTraceFlags;
    DWORD         ChkExtraNodeFlags;
    AActor*       ChkActor;
    // the radius check's radius squared
    FLOAT         ChkRadiusSquared;
    FBox          ChkBox;
    // an overlap check only finds actors that block karma
    UBOOL         ChkBlockKarma;
    // the zero extent line check's nearest hit so far
    FCheckResult* ChkFirstResult;
    // the ray start mirrored so every direction component is positive, the axes the ray is parallel to
    // and the mirrored axes (4 X, 2 Y, 1 Z)
    FVector       RayOrigin;
    INT           ParallelAxes;
    INT           NodeTransform;
    INT           UnknownA4[27];

    // 0x001d1957
    FCollisionOctree();
    // 0x001d201a
    ~FCollisionOctree() override;

    // 0x00052bf0
    void Tick() override {}
    // 0x001d2877
    void AddActor(AActor* Actor) override;
    // 0x001d2042
    void RemoveActor(AActor* Actor) override;
    // 0x001d1a75
    FCheckResult* ActorLineCheck(FMemStack& Mem, const FVector& End, const FVector& Start, const FVector& Extent, DWORD TraceFlags, DWORD ExtraNodeFlags, AActor* SourceActor) override;
    // 0x001d161c
    FCheckResult* ActorPointCheck(FMemStack& Mem, const FVector& Location, const FVector& Extent, DWORD TraceFlags,
        DWORD ExtraNodeFlags, UBOOL bSingleResult) override;
    // 0x001d16f4. the actors of Class whose box centre is within Radius of Location.
    FCheckResult* ActorRadiusCheck(FMemStack& Mem, const FVector& Location, FLOAT Radius, DWORD ExtraNodeFlags, UClass* Class) override;
    // 0x001d17ba. the actors that Actor would overlap at Location and Rotation.
    FCheckResult* ActorEncroachmentCheck(FMemStack& Mem, AActor* Actor, const FVector& Location, const FRotator& Rotation,
        DWORD TraceFlags, DWORD ExtraNodeFlags) override;
    // 0x001d186c. the actors whose boxes overlap Box, other than Actor.
    FCheckResult* ActorOverlapCheck(FMemStack& Mem, AActor* Actor, const FBox* Box, UBOOL bBlockKarma) override;
    // 0x0005ec28
    void CheckActorNotReferenced(AActor* Actor) override {}
    // 0x001d1f4d
    void CheckIsEmpty() override { RootNode->CheckIsEmpty(); }
    void CheckActorLocations(ULevel* Level) override;
    // 0x001d25b8. counts memory only.
    void Serialize(FArchive& Ar) override;
};

// a node in the level's list of newly spawned actors
struct FActorLink
{
    AActor*     Actor;
    FActorLink* Next;
};

struct FStaticMeshBatch;

// a static mesh section in a batch. 0x14 bytes on the xbox.
struct FStaticMeshBatchElement
{
    AActor* Actor;
    INT     iSection;
    INT     FirstIndex;
    INT     NumTriangles;
    _WORD   MinIndex;
    _WORD   MaxIndex;
};

// the vertices of a batch, vtable 0x003df8a8
class FStaticMeshBatchVertexStream : public FVertexStream
{
public:
    // 0x0019a902
    explicit FStaticMeshBatchVertexStream(UMaterial* Material);

    INT GetStride() override { return Stride; }
    INT GetSize() override { return Size; }
    INT GetComponents(FVertexComponent* Components) override;
    void GetStreamData(void* Dest) override;

    FStaticMeshBatch* Batch = nullptr;  // 0x10
    INT Size = 0;     // 0x14
    INT NumUVs = 0;   // 0x18
    INT Stride;       // 0x1c
    UBOOL HasNormal = 1;  // 0x20
};

// the indices of a batch, vtable 0x003df8d4
class FStaticMeshBatchIndexBuffer : public FIndexBuffer
{
public:
    // 0x0019a986
    FStaticMeshBatchIndexBuffer();

    INT GetSize() override { return Size; }
    void GetContents(void* Data) override;
    INT GetIndexSize() override { return sizeof(_WORD); }

    FStaticMeshBatch* Batch = nullptr;  // 0x10
    INT Size = 0;                       // 0x14
};

// static meshes that share a material, drawn from one vertex stream. 0x4c bytes on the xbox; ULevel keeps them at 0x10f0.
struct FStaticMeshBatch
{
    UMaterial* Material;                         // 0x00
    UBOOL      bSorted;                          // 0x04
    TArray<FStaticMeshBatchElement> Elements;    // 0x08
    FStaticMeshBatchVertexStream    Vertices;    // 0x10
    FStaticMeshBatchIndexBuffer     Indices;     // 0x34

    // 0x0019b4e8
    FStaticMeshBatch(UMaterial* InMaterial, UBOOL bNoSort);
};
