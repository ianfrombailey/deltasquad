#include <cmath>

#include "EngineClasses.h"
#include "UnRender.h"
#include "UnEngineGlobals.h"
#include "UnRenderUtil.h"

FSceneNode::FSceneNode(FSceneNode* InParent)
    : Viewport(InParent->Viewport)
    , RenderTarget(InParent->RenderTarget)
    , Parent(InParent)
    , Recursion(InParent->Recursion + 1)
    , WorldToCamera(InParent->WorldToCamera)
    , CameraToWorld(InParent->CameraToWorld)
    , CameraToScreen(InParent->CameraToScreen)
    , ScreenToCamera(InParent->ScreenToCamera)
    , WorldToScreen(InParent->WorldToScreen)
    , ScreenToWorld(InParent->ScreenToWorld)
    , ViewOrigin(InParent->ViewOrigin)
    , CameraX(InParent->CameraX)
    , CameraY(InParent->CameraY)
    , Determinant(WorldToScreen.Determinant())
{
}

FLevelSceneNode::FLevelSceneNode(UViewport* InViewport, FRenderTarget* InRenderTarget)
    : FSceneNode(InViewport, InRenderTarget)
    , Level(InViewport->Actor->XLevel)
    , Model(Level->Model)
    , ViewActor(nullptr)
    , ViewZone(-1)
    , InvisibleZone(-1)
    , StencilMask(0)
{
    if (!Model->Sections.Num())
        Model->BuildRenderData();
    if (!Level->Unknown1118)
        Level->BuildRenderData();
}

FLevelSceneNode::FLevelSceneNode(FLevelSceneNode* InParent, INT InViewZone, const FMatrix& LocalToParent)
    : FSceneNode(InParent)
    , Level(InParent->Level)
    , Model(InParent->Model)
    , ViewActor(nullptr)
    , ViewZone(InViewZone)
    , InvisibleZone(-1)
    , StencilMask(Viewport->Unknown188)
{
    Viewport->Unknown188 <<= 1;
    const FMatrix ParentToLocal = LocalToParent.Inverse();
    WorldToCamera = LocalToParent * Parent->WorldToCamera;
    CameraToWorld = Parent->CameraToWorld * ParentToLocal;
    WorldToScreen = WorldToCamera * CameraToScreen;
    ScreenToWorld = ScreenToCamera * CameraToWorld;
    Determinant = WorldToScreen.Determinant();
    ViewOrigin = ParentToLocal.TransformFVector(Parent->ViewOrigin);
    const FLOAT ScaleX = 2.f / Viewport->SizeX;
    const FLOAT ScaleY = 2.f / Viewport->SizeY;
    CameraX = ScreenToWorld.TransformNormal(FVector(ScaleX, 0.f, 0.f));
    CameraY = ScreenToWorld.TransformNormal(FVector(0.f, ScaleY, 0.f));
}

// 0x00136cb1
static FMatrix PerspectiveMatrix(FLOAT FovX, FLOAT FovY, FLOAT MultFovX, FLOAT MultFovY, FLOAT MinZ, FLOAT MaxZ)
{
    const FLOAT Q = MaxZ / (MaxZ - MinZ);
    return FMatrix(
        FPlane(MultFovX / tanf(FovX), 0.f, 0.f, 0.f),
        FPlane(0.f, MultFovY / tanf(FovY), 0.f, 0.f),
        FPlane(0.f, 0.f, Q, 1.f),
        FPlane(0.f, 0.f, -Q * MinZ, 0.f));
}

// 0x00136d77
static FMatrix OrthoMatrix(FLOAT Width, FLOAT Height, FLOAT ZScale, FLOAT ZOffset)
{
    return FMatrix(
        FPlane(1.f / Width, 0.f, 0.f, 0.f),
        FPlane(0.f, 1.f / Height, 0.f, 0.f),
        FPlane(0.f, 0.f, ZScale, 0.f),
        FPlane(0.f, 0.f, ZScale * ZOffset, 1.f));
}

// 0x00136e23. reflects through the plane.
static FMatrix MirrorMatrix(const FPlane& Plane)
{
    FMatrix Result(
        FPlane(1.f - 2.f * Plane.X * Plane.X, -2.f * Plane.X * Plane.Y, -2.f * Plane.X * Plane.Z, 0.f),
        FPlane(-2.f * Plane.Y * Plane.X, 1.f - 2.f * Plane.Y * Plane.Y, -2.f * Plane.Y * Plane.Z, 0.f),
        FPlane(-2.f * Plane.Z * Plane.X, -2.f * Plane.Z * Plane.Y, 1.f - 2.f * Plane.Z * Plane.Z, 0.f),
        FPlane(0.f, 0.f, 0.f, 1.f));
    const FVector Offset = Result.TransformNormal(FVector(-2.f * Plane.W * Plane.X, -2.f * Plane.W * Plane.Y, -2.f * Plane.W * Plane.Z));
    Result.M[3][0] = Offset.X;
    Result.M[3][1] = Offset.Y;
    Result.M[3][2] = Offset.Z;
    return Result;
}

// REN_OrthXY, REN_OrthXZ, REN_OrthYZ and the 3d ortho view
static UBOOL IsOrtho(UViewport* Viewport)
{
    return Viewport->Actor && (Viewport->Actor->RendMap == 13 || Viewport->Actor->RendMap == 14 || Viewport->Actor->RendMap == 15
        || Viewport->Actor->RendMap == 34);
}

FCameraSceneNode::FCameraSceneNode(UViewport* InViewport, FRenderTarget* InRenderTarget, AActor* CameraActor, const FVector& CameraLocation,
    const FRotator& CameraRotation, FLOAT CameraFOV, INT InUnknown1E4)
    : FLevelSceneNode(InViewport, InRenderTarget)
    , ViewRotation(CameraRotation)
    , ViewFOV(CameraFOV)
    , Unknown1E4(InUnknown1E4)
{
    ViewOrigin = CameraLocation;
    ViewActor = CameraActor;
    ViewZone = Viewport->Unknown18C ? 0 : Model->PointRegion(CameraActor->Level, ViewOrigin).ZoneNumber;
    UpdateMatrices();
}

void FCameraSceneNode::UpdateMatrices()
{
    WorldToCamera = FTranslationMatrix(-ViewOrigin);
    const INT RendMap = Viewport->Actor->RendMap;
    if (!IsOrtho(Viewport) || RendMap == 34)
        WorldToCamera = WorldToCamera * FInverseRotationMatrix(ViewRotation);

    const FLOAT ScaleX = Viewport->ScaleX;
    const FLOAT ScaleY = Viewport->ScaleY;
    if (RendMap == 13)
    {
        WorldToCamera = WorldToCamera * FMatrix(FPlane(ScaleX, 0.f, 0.f, 0.f), FPlane(0.f, -ScaleY, 0.f, 0.f), FPlane(0.f, 0.f, -1.f, 0.f),
            FPlane(0.f, 0.f, -ViewOrigin.Z, 1.f));
    }
    else if (RendMap == 14)
    {
        WorldToCamera = WorldToCamera * FMatrix(FPlane(ScaleX, 0.f, 0.f, 0.f), FPlane(0.f, 0.f, -1.f, 0.f), FPlane(0.f, ScaleY, 0.f, 0.f),
            FPlane(0.f, 0.f, -ViewOrigin.Y, 1.f));
    }
    else if (RendMap == 15)
    {
        WorldToCamera = WorldToCamera * FMatrix(FPlane(0.f, 0.f, 1.f, 0.f), FPlane(ScaleX, 0.f, 0.f, 0.f), FPlane(0.f, ScaleY, 0.f, 0.f),
            FPlane(0.f, 0.f, ViewOrigin.X, 1.f));
    }
    else
    {
        WorldToCamera = WorldToCamera * FMatrix(FPlane(0.f, 0.f, 1.f, 0.f), FPlane(ScaleX, 0.f, 0.f, 0.f), FPlane(0.f, ScaleY, 0.f, 0.f),
            FPlane(0.f, 0.f, 0.f, 1.f));
    }
    CameraToWorld = WorldToCamera.Inverse();

    if (!IsOrtho(Viewport))
    {
        FLOAT FovY = ViewFOV * 0.0087266462f;
        FLOAT FovX = FovY;
        const FLOAT Width = static_cast<FLOAT>(RenderTarget->GetWidth());
        const FLOAT Height = static_cast<FLOAT>(RenderTarget->GetHeight());
        UClient* Client = Cast<UClient>(Viewport->GetOuter());
        if (Client && Client->UnknownB0 && !Unknown1E4)
        {
            FovX = (Width / ((Width / Client->FullscreenViewportX) * 640.f)) * FovY;
            FovY = (Height / ((Height / Client->FullscreenViewportY) * 480.f)) * FovY;
        }
        CameraToScreen = PerspectiveMatrix(FovX, FovY, 1.f, Width / Height, 10.f, 65536.f);
    }
    else
    {
        const FLOAT Zoom = Viewport->Actor->OrthoZoom / (Viewport->SizeX * 15.f);
        const FLOAT HalfHeight = RenderTarget->GetHeight() * Zoom * 0.5f;
        const FLOAT HalfWidth = RenderTarget->GetWidth() * Zoom * 0.5f;
        CameraToScreen = OrthoMatrix(HalfWidth, HalfHeight, 1.9073486328125e-06f, 262144.f);
    }
    ScreenToCamera = CameraToScreen.Inverse();
    WorldToScreen = WorldToCamera * CameraToScreen;
    ScreenToWorld = ScreenToCamera * CameraToWorld;
    Determinant = WorldToScreen.Determinant();

    const FLOAT PixelX = 2.f / Viewport->SizeX;
    const FLOAT PixelY = 2.f / Viewport->SizeY;
    CameraX = ScreenToWorld.TransformNormal(FVector(PixelX, 0.f, 0.f));
    CameraY = ScreenToWorld.TransformNormal(FVector(0.f, PixelY, 0.f));
}

FMirrorSceneNode::FMirrorSceneNode(FLevelSceneNode* InParent, const FPlane& MirrorPlane, INT InViewZone, INT InMirrorSurface)
    : FLevelSceneNode(InParent, InViewZone, MirrorMatrix(MirrorPlane))
    , MirrorSurface(InMirrorSurface)
{
}

FWarpZoneSceneNode::FWarpZoneSceneNode(FLevelSceneNode* InParent, AWarpZoneInfo* WarpZone)
    : FLevelSceneNode(InParent, WarpZone->OtherSideActor->Region.ZoneNumber,
          WarpZone->OtherSideActor->WarpCoords.Matrix() * WarpZone->WarpCoords.Transpose().Matrix())
{
    InvisibleZone = ViewZone;
}

FSkySceneNode::FSkySceneNode(FLevelSceneNode* InParent, INT InViewZone)
    : FLevelSceneNode(InParent, InViewZone,
          FTranslationMatrix(-InParent->Level->GetZoneActor(InViewZone)->Location)
              * FInverseRotationMatrix(InParent->Level->GetZoneActor(InViewZone)->Rotation)
              * FTranslationMatrix(InParent->ViewOrigin))
{
}

FPlane FSceneNode::Project(const FVector& World) const
{
    const FLOAT W = WorldToScreen.M[0][3] * World.X + WorldToScreen.M[1][3] * World.Y + WorldToScreen.M[2][3] * World.Z + WorldToScreen.M[3][3];
    const FLOAT Inv = 1.f / W;
    return FPlane((WorldToScreen.M[0][0] * World.X + WorldToScreen.M[1][0] * World.Y + WorldToScreen.M[2][0] * World.Z + WorldToScreen.M[3][0]) * Inv,
        (WorldToScreen.M[0][1] * World.X + WorldToScreen.M[1][1] * World.Y + WorldToScreen.M[2][1] * World.Z + WorldToScreen.M[3][1]) * Inv,
        (WorldToScreen.M[0][2] * World.X + WorldToScreen.M[1][2] * World.Y + WorldToScreen.M[2][2] * World.Z + WorldToScreen.M[3][2]) * Inv, W);
}

FVector FSceneNode::Deproject(const FPlane& P) const
{
    const FLOAT X = P.X * P.W;
    const FLOAT Y = P.Y * P.W;
    const FLOAT Z = P.Z * P.W;
    const FMatrix& M = ScreenToWorld;
    return FVector(M.M[0][0] * X + M.M[1][0] * Y + M.M[2][0] * Z + M.M[3][0] * P.W,
        M.M[0][1] * X + M.M[1][1] * Y + M.M[2][1] * Z + M.M[3][1] * P.W,
        M.M[0][2] * X + M.M[1][2] * Y + M.M[2][2] * Z + M.M[3][2] * P.W);
}

// 0x000617ed. the plane through three points.
static FPlane PlaneThrough(const FVector& A, const FVector& B, const FVector& C)
{
    FVector Normal = (B - A) ^ (C - A);
    const FLOAT SizeSquared = Normal | Normal;
    if (SizeSquared != 0.f)
        Normal = Normal * (1.f / sqrtf(SizeSquared));
    return FPlane(Normal, A | Normal);
}

FConvexVolume FLevelSceneNode::GetViewFrustum()
{
    FConvexVolume Frustum;
    const UBOOL bFlipped = WorldToScreen.Determinant() < 0.f;
    static const FLOAT Signs[2] = { -1.f, 1.f };
    if (!IsOrtho(Viewport))
    {
        // the near plane's corners, seen from the view origin
        FVector C[4];
        for (INT X = 0; X < 2; X++)
            for (INT Y = 0; Y < 2; Y++)
                C[X * 2 + Y] = Deproject(FPlane(Signs[X], Signs[Y], 0.f, 10.f));
        if (!bFlipped)
        {
            Frustum.BoundingPlanes[0] = PlaneThrough(ViewOrigin, C[0], C[1]);
            Frustum.BoundingPlanes[1] = PlaneThrough(ViewOrigin, C[2], C[0]);
            Frustum.BoundingPlanes[2] = PlaneThrough(ViewOrigin, C[3], C[2]);
            Frustum.BoundingPlanes[3] = PlaneThrough(ViewOrigin, C[1], C[3]);
        }
        else
        {
            Frustum.BoundingPlanes[0] = PlaneThrough(ViewOrigin, C[1], C[0]);
            Frustum.BoundingPlanes[1] = PlaneThrough(ViewOrigin, C[0], C[2]);
            Frustum.BoundingPlanes[2] = PlaneThrough(ViewOrigin, C[2], C[3]);
            Frustum.BoundingPlanes[3] = PlaneThrough(ViewOrigin, C[3], C[1]);
        }

        // nothing past the fog is visible
        AZoneInfo* Zone = reinterpret_cast<AZoneInfo*>(Level->GetZoneActor(ViewZone));
        FLOAT FarDistance = 65536.f;
        if (Zone->bDistanceFog && (Viewport->Actor->ShowFlags & 0x80000))
            FarDistance = Max(Viewport->Actor->CurrentDistanceFogEnd, Zone->DistanceFogEnd);
        FVector Dir = Deproject(FPlane(0.f, 0.f, 0.f, 10.f)) - ViewOrigin;
        const FLOAT SizeSquared = Dir | Dir;
        if (SizeSquared != 0.f)
            Dir = Dir * (1.f / sqrtf(SizeSquared));
        Frustum.BoundingPlanes[4] = FPlane(Dir, (Dir * FarDistance + ViewOrigin) | Dir);
        Frustum.NumPlanes = 5;
        return Frustum;
    }

    FVector C[8];
    for (INT X = 0; X < 2; X++)
        for (INT Y = 0; Y < 2; Y++)
            for (INT Z = 0; Z < 2; Z++)
                C[X * 4 + Y * 2 + Z] = Deproject(FPlane(Signs[X], Signs[Y], Signs[Z], 1.f));
    if (!bFlipped)
    {
        Frustum.BoundingPlanes[0] = PlaneThrough(C[0], C[5], C[1]);
        Frustum.BoundingPlanes[1] = PlaneThrough(C[4], C[7], C[5]);
        Frustum.BoundingPlanes[2] = PlaneThrough(C[6], C[3], C[7]);
        Frustum.BoundingPlanes[3] = PlaneThrough(C[2], C[1], C[3]);
    }
    else
    {
        Frustum.BoundingPlanes[0] = PlaneThrough(C[0], C[1], C[5]);
        Frustum.BoundingPlanes[1] = PlaneThrough(C[4], C[5], C[7]);
        Frustum.BoundingPlanes[2] = PlaneThrough(C[6], C[7], C[3]);
        Frustum.BoundingPlanes[3] = PlaneThrough(C[2], C[3], C[1]);
    }
    Frustum.NumPlanes = 4;
    return Frustum;
}

// 0x00038176
static FBox ZeroBox()
{
    FBox Box;
    Box.Min = FVector(0.f, 0.f, 0.f);
    Box.Max = FVector(0.f, 0.f, 0.f);
    Box.IsValid = 0;
    return Box;
}

FActorRenderData::FActorRenderData(AActor* InActor)
    : Actor(InActor)
    , Revision(-1)
    , LightingBox(ZeroBox())
    , Unknown0EC{ 1.f, 0.f, 0.f, 1.f, 0.f, 0.f, 1.f }
    , Location(InActor->Location)
    , Unknown114(-1)
    , Unknown118(-1.f)
    , Flags((InActor->bUseHWOcclusionTests ? 1 : 0) | 2)
    , VisibleMask(0xff)
    , QueryMask(0)
{
    for (INT i = 0; i < 4; i++)
    {
        Viewports[i] = 0;
        Queries[i] = 0;
    }

    UMaterial* Material = nullptr;
    if (InActor->DrawType == 8)
    {
        if (InActor->StaticMesh)
        {
            Material = InActor->GetSkin(0);
            if (!Material)
                Material = InActor->StaticMesh->Materials[0].Material;
            if (!Material)
                Material = static_cast<UMaterial*>(UMaterial::StaticClass()->GetDefaultObject())->DefaultMaterial;
        }
    }
    else if (InActor->DrawType == 10)
    {
        if (AEmitter* Emitter = Cast<AEmitter>(InActor))
        {
            for (INT i = 0; i < Emitter->Emitters.Num(); i++)
            {
                if (Emitter->Emitters[i] && Emitter->Emitters[i]->WorldDistortion)
                {
                    bDistortion = 1;
                    return;
                }
            }
        }
    }
    else if (InActor->DrawType == 12)
    {
        if (AFluidSurfaceInfo* Fluid = Cast<AFluidSurfaceInfo>(InActor))
            Material = Fluid->Skins[0];
    }
    else if (InActor->DrawType == 2)
    {
        // a skeletal mesh instance answers for its first material; that virtual is not written yet (slot 0xd8)
        Material = InActor->GetSkin(0);
        if (!Material)
            if (USkeletalMesh* Mesh = Cast<USkeletalMesh>(InActor->Mesh))
                Material = Mesh->Materials[0];
    }

    bDistortion = 0;
    if (UHsWorldDistortion* Distortion = Cast<UHsWorldDistortion>(Material))
        bDistortion = !Distortion->VortexEffect;
}

// 0x00139320
static UBOOL ActorIsTranslucent(AActor* Actor)
{
    if (Actor->bDisableSorting || Actor->bHidden)
        return 0;
    if (Actor->DrawType == 8 && Actor->StaticMesh)
    {
        for (INT i = 0; i < Actor->StaticMesh->Materials.Num(); i++)
        {
            UMaterial* Material = Actor->GetSkin(i);
            if (!Material)
                Material = Actor->StaticMesh->Materials[i].Material;
            if (!Material)
                Material = static_cast<UMaterial*>(UMaterial::StaticClass()->GetDefaultObject())->DefaultMaterial;
            if (Material && Material->RequiresSorting())
                return 1;
        }
    }
    else if (Actor->DrawType == 2 && Cast<ULodMesh>(Actor->Mesh))
    {
        ULodMesh* Mesh = static_cast<ULodMesh*>(Actor->Mesh);
        for (INT i = 0; i < Mesh->Materials.Num(); i++)
            if (Mesh->Materials[i] && Mesh->Materials[i]->RequiresSorting())
                return 1;
    }
    else if (Actor->DrawType == 3 || Actor->DrawType == 11 || Actor->DrawType == 10 || Actor->DrawType == 1)
    {
        return 1;
    }

    if (Actor->DrawType == 2 || Actor->DrawType == 12)
        for (INT i = 0; i < Actor->Skins.Num(); i++)
            if (Actor->Skins[i] && Actor->Skins[i]->RequiresSorting())
                return 1;
    for (INT i = 0; i < Actor->Attached.Num(); i++)
        if (Actor->Attached[i] && !Actor->Attached[i]->bUseLightingFromBase && ActorIsTranslucent(Actor->Attached[i]))
            return 1;
    return 0;
}

void FActorRenderData::Update()
{
    if (Actor->DrawType == 2 && Actor->Mesh)
        LocalToWorld = Actor->Mesh->MeshGetInstance(Actor)->MeshToWorld();
    else
        LocalToWorld = Actor->LocalToWorld();
    WorldToLocal = LocalToWorld.Inverse();
    Determinant = LocalToWorld.Determinant();

    if (Actor->DrawType == 10)
    {
        BoundingBox = Cast<AEmitter>(Actor)->BoundingBox;
        BoundingSphere = FSphere(&BoundingBox.Min, 2);
    }
    else if (UPrimitive* Primitive = Actor->GetPrimitive())
    {
        const FBox LocalBox = Primitive->GetRenderBoundingBox(Actor);
        BoundingBox = ZeroBox();
        for (INT X = 0; X < 2; X++)
            for (INT Y = 0; Y < 2; Y++)
                for (INT Z = 0; Z < 2; Z++)
                    BoundingBox += LocalToWorld.TransformFVector(FVector(X ? LocalBox.Max.X : LocalBox.Min.X,
                        Y ? LocalBox.Max.Y : LocalBox.Min.Y, Z ? LocalBox.Max.Z : LocalBox.Min.Z));
        const FSphere LocalSphere = Primitive->GetRenderBoundingSphere(Actor);
        const FVector Center = LocalToWorld.TransformFVector(LocalSphere);
        const FLOAT Scale = appSqrt(Max(Max(FVector(LocalToWorld.M[0][0], LocalToWorld.M[0][1], LocalToWorld.M[0][2]).SizeSquared(),
            FVector(LocalToWorld.M[1][0], LocalToWorld.M[1][1], LocalToWorld.M[1][2]).SizeSquared()),
            FVector(LocalToWorld.M[2][0], LocalToWorld.M[2][1], LocalToWorld.M[2][2]).SizeSquared()));
        BoundingSphere = FSphere(Center, LocalSphere.W * Scale);
    }
    else
    {
        BoundingBox = ZeroBox();
        BoundingBox += Actor->Location;
    }

    AmbientColor = FColor(0, 0, 0, 255);
    bTranslucent = ActorIsTranslucent(Actor);
    Revision = Actor->RenderRevision;
    if (Flags & 1)
    {
        const FVector Extent = BoundingBox.Max - BoundingBox.Min;
        if (Extent.SizeSquared() < 9000000.f)
            Flags = (Flags & ~1u) | (Actor->bUseHWOcclusionTests ? 1 : 0);
        else
            Flags &= ~1u;
    }
}

// 0x0010c3d5 helper: the glow added to the zones' ambient light
static FLOAT ActorAmbientGlow(AActor* Actor)
{
    AActor* LightActor = Actor;
    if (Actor->bUseLightingFromBase && Actor->Base)
        while (LightActor->bUseLightingFromBase && LightActor->Base)
            LightActor = LightActor->Base;
    if (LightActor->AmbientGlow == 255)
        return sinf(Actor->Level->TimeSeconds * 8.f) * 0.2f + 0.25f;
    return LightActor->AmbientGlow * (1.f / 255.f);
}

void AActor::UpdateRenderData()
{
    if (bDeleteMe)
        return;
    ActorRenderData->Update();

    const FBox& Box = ActorRenderData->BoundingBox;
    FBox& Light = ActorRenderData->LightingBox;
    if (Light.IsValid && Light.Min.X <= Box.Min.X && Box.Min.X <= Light.Max.X && Light.Min.Y <= Box.Min.Y && Box.Min.Y <= Light.Max.Y
        && Light.Min.Z <= Box.Min.Z && Box.Min.Z <= Light.Max.Z && Light.Min.X <= Box.Max.X && Box.Max.X <= Light.Max.X
        && Light.Min.Y <= Box.Max.Y && Box.Max.Y <= Light.Max.Y && Light.Min.Z <= Box.Max.Z && Box.Max.Z <= Light.Max.Z)
    {
        // still inside the box its leaves were found for
    }
    else
    {
        if (Physics == 5)
        {
            FVector Center, Extent;
            Box.GetCenterAndExtents(Center, Extent);
            Light.IsValid = 1;
            Light.Max = Center;
            Light.Min = Center;
            Light = Light.ExpandBy(Extent.Size() * 1.2f);
        }
        else
        {
            Light = Box;
            if (Physics != 0)
                Light = Light.ExpandBy(128.f);
        }

        Leaves.Empty();
        UModel* Model = XLevel->Model;
        Model->BoxLeaves(Light, Leaves);
        if (ForcedVisibilityZoneTag != NAME_None)
        {
            for (INT i = 0; i < Leaves.Num(); i++)
            {
                if (XLevel->GetZoneActor(Model->UnknownA4[Leaves[i]].Unknown0)->Tag != ForcedVisibilityZoneTag)
                {
                    Leaves.Remove(i);
                    i--;
                }
            }
        }
        FVector Ambient(0.f, 0.f, 0.f);
        for (INT i = 0; i < Leaves.Num(); i++)
        {
            AZoneInfo* Zone = static_cast<AZoneInfo*>(XLevel->GetZoneActor(Model->UnknownA4[Leaves[i]].Unknown0));
            Ambient.X = Max(Ambient.X, Zone->AmbientVector.X);
            Ambient.Y = Max(Ambient.Y, Zone->AmbientVector.Y);
            Ambient.Z = Max(Ambient.Z, Zone->AmbientVector.Z);
        }
        ActorRenderData->AmbientVector = Ambient;
    }

    const FLOAT Glow = ActorAmbientGlow(this);
    const FVector& Ambient = ActorRenderData->AmbientVector;
    ActorRenderData->AmbientColor = FColor(FPlane(Ambient.X + Glow, Ambient.Y + Glow, Ambient.Z + Glow, 0.f));
    if (DrawType == 11 && AntiPortal)
    {
        UModel* Model = XLevel->Model;
        for (INT i = 0; i < Leaves.Num(); i++)
            XLevel->Unknown1100[Model->UnknownA4[Leaves[i]].Unknown0].AddUniqueItem(this);
    }
}

// 0x000ac216. walks the bsp without recursing, the stack shared between calls.
void UModel::BoxLeaves(const FBox& Box, TArray<INT>& OutLeaves)
{
    if (!Nodes.Num())
        return;
    FVector Center, Extent;
    Box.GetCenterAndExtents(Center, Extent);
    static TArray<INT> Stack; // 0x004780d4
    if (Stack.Num() < Nodes.Num())
        Stack.AddZeroed(Nodes.Num() - Stack.Num());
    Stack[0] = 0;

    const FLOAT MinExtent = Min(Min(Extent.X, Extent.Y), Extent.Z);
    const FLOAT MaxExtent = Max(Max(Extent.X, Extent.Y), Extent.Z);
    const UBOOL bUseBox = MinExtent * 2.f <= MaxExtent;
    const FLOAT Radius = bUseBox ? 0.f : Extent.Size();
    INT Top = 0;
    do
    {
        const FBspNode& Node = Nodes[Stack[Top]];
        Top--;
        const FLOAT Reach = bUseBox ? Abs(Extent.Z * Node.Plane.Z) + Abs(Node.Plane.X * Extent.X) + Abs(Extent.Y * Node.Plane.Y) : Radius;
        const FLOAT Dist = (Node.Plane | Center) - Node.Plane.W;
        if (Dist < Reach)
        {
            if (Node.iChild[0] == INDEX_NONE)
            {
                if (Node.iLeaf[0] != INDEX_NONE)
                    OutLeaves.AddItem(Node.iLeaf[0]);
            }
            else
            {
                Stack[++Top] = Node.iChild[0];
            }
        }
        if (-Dist < Reach)
        {
            if (Node.iChild[1] == INDEX_NONE)
            {
                if (Node.iLeaf[1] != INDEX_NONE)
                    OutLeaves.AddItem(Node.iLeaf[1]);
            }
            else
            {
                Stack[++Top] = Node.iChild[1];
            }
        }
    } while (Top >= 0);
}

// 0x0005c6db
FPlane FGetHSV(BYTE Hue, BYTE Saturation, BYTE Brightness)
{
    const FLOAT Scaled = Brightness * 0.0054901959f;
    FLOAT Bright = (Scaled / (appSqrt(Scaled) + 0.01f)) * 0.7f;
    Bright = Clamp(Bright, 0.f, 1.f);
    FLOAT R, G, B;
    if (Hue < 0x56)
    {
        R = (0x55 - Hue) * 0.011764706f;
        G = Hue * 0.011764706f;
        B = 0.f;
    }
    else if (Hue < 0xab)
    {
        G = (0xaa - Hue) * 0.011764706f;
        B = (Hue - 0x55) * 0.011764706f;
        R = 0.f;
    }
    else
    {
        R = (Hue - 0xaa) * 0.011764706f;
        B = (0xff - Hue) * 0.011904762f;
        G = 0.f;
    }
    const FLOAT Sat = Saturation * (1.f / 255.f);
    return FPlane(((1.f - R) * Sat + R) * Bright, ((1.f - G) * Sat + G) * Bright, ((1.f - B) * Sat + B) * Bright, 1.f);
}

// 0x001606b3
FLOAT PaletteBrightness(FColor C)
{
    return (C.G * 1.5f + C.R + C.R + C.B) * 0.00065104169f;
}

static FPlane NormalizedRGB(FColor C)
{
    FVector V(C.R, C.G, C.B);
    const FLOAT SizeSquared = V.SizeSquared();
    if (SizeSquared != 0.f)
        V = V * (1.f / appSqrt(SizeSquared));
    return FPlane(V, 0.f);
}

void FDynamicLight::Update()
{
    if (!Actor)
        return;
    if (Actor->LightEffect == 0x13)
    {
        Direction = Actor->Rotation.Vector();
    }
    else
    {
        Position = Actor->Location;
        if (Actor->LightCone)
            Direction = Actor->Rotation.Vector();
    }
    Radius = Max(Actor->LightRadius, 1.f);
    InnerRadius = Actor->LightRadiusInner * 0.00390625f * Radius;
    FPlane Base = FGetHSV(Actor->LightHue, Actor->LightSaturation, 255);

    const FLOAT TimeSeconds = Actor->Level->TimeSeconds;
    const INT Phase = static_cast<INT>(Actor->LightPhase) << 8;
    FLOAT Scale = 1.f;
    UTexture* Texture = Actor->Skins.Num() ? Cast<UTexture>(Actor->Skins[0]) : nullptr;
    switch (Actor->LightType)
    {
    case 1:
        break;
    case 2:
        Scale = GMath.SinTab(static_cast<INT>(TimeSeconds * 2293760.f / Max<BYTE>(Actor->LightPeriod, 1) + Phase)) * 0.39f + 0.6f;
        break;
    case 11:
    {
        const INT Period = Max<INT>(Actor->LightPeriod, 1);
        const INT PhaseOffset = Phase;
        const FLOAT Time = Period * (GUnknown462110 - static_cast<INT>(GUnknown462110 * 0.1f) * 10.f);
        FLOAT Amount = (GMath.SinTab(static_cast<INT>(Time * 151.f) % 0xffff + PhaseOffset) * 2.f
            + GMath.SinTab(static_cast<INT>(Time * 357.f) % 0xffff + PhaseOffset)) * 0.33333334f;
        if (Amount < 0.f)
            Amount *= -0.3f;
        const FLOAT Mix = Actor->LightPeriod * (1.f / 255.f);
        Scale = (appRand() * 3.0518509e-05f * Amount + (1.f - Amount)) * Mix + (1.f - Mix);
        const FLOAT Jitter = (1.f - Scale) * 20.f;
        Position.X += appRand() * Jitter * 3.0518509e-05f - 20.f;
        Position.Y += appRand() * Jitter * 3.0518509e-05f - 20.f;
        Position.Z += appRand() * Jitter * 3.0518509e-05f - 20.f;
        break;
    }
    case 3:
        Scale = (static_cast<INT>(TimeSeconds * 2293760.f / (Actor->LightPeriod + 1) + Phase) & 1) ? 0.f : 1.f;
        break;
    case 4:
    {
        const FLOAT Random = appRand() * 3.0518509e-05f;
        Scale = Random < 0.5f ? 0.f : Random;
        break;
    }
    case 5:
    {
        // one blink state shared by every such light, flipped once a frame
        static INT Blink = 0;          // 0x004a9140
        static FLOAT LastTime = 0.f;   // 0x004a9144
        if (LastTime != TimeSeconds)
        {
            LastTime = TimeSeconds;
            Blink ^= 1;
        }
        Scale = Blink ? 0.f : 1.f;
        break;
    }
    case 7:
        Scale = GMath.SinTab(static_cast<INT>(TimeSeconds * 2293760.f / Max<BYTE>(Actor->LightPeriod, 1) + Phase)) * 0.09f + 0.9f;
        break;
    case 8:
        Scale = 0.f;
        if (Texture && Texture->Palette)
        {
            const FLOAT DefaultSize = static_cast<AActor*>(Actor->GetClass()->GetDefaultObject())->LifeSpan;
            const FLOAT Ratio = DefaultSize > 0.f ? Actor->LifeSpan / DefaultSize : 1.f;
            const FColor C = Texture->Palette->Colors[appRound(Ratio * 255.f)];
            Base = NormalizedRGB(C);
            Scale = PaletteBrightness(C) * 2.8f;
        }
        break;
    case 9:
        Scale = 0.f;
        if (Texture && Texture->Palette)
        {
            const INT Index = (static_cast<INT>((TimeSeconds * 35.f / Max<BYTE>(Actor->LightPeriod, 1) + Actor->LightPhase) * 256.f) & 0xff) % 0xff;
            const FColor C = Texture->Palette->Colors[Index];
            Base = NormalizedRGB(C);
            Scale = PaletteBrightness(C) * 2.8f;
        }
        break;
    case 10:
    {
        const FLOAT DefaultPeriod = static_cast<AActor*>(Actor->GetClass()->GetDefaultObject())->LightPeriod;
        if (DefaultPeriod > 0.f)
        {
            const FLOAT Ratio = Actor->LightPeriod / DefaultPeriod;
            Scale = Ratio * Ratio;
        }
        break;
    }
    default:
        Scale = 0.f;
        break;
    }

    const FLOAT Brightness = Actor->LightBrightness * (1.f / 255.f);
    const FLOAT LevelBrightness = Actor->Level->Brightness;
    Color = FPlane(Base.X * Brightness * Scale * LevelBrightness, Base.Y * Brightness * Scale * LevelBrightness,
        Base.Z * Brightness * Scale * LevelBrightness, Base.W * Brightness * Scale * LevelBrightness);
    Alpha = 1.f;
    Dynamic = Actor->bDynamicLight;
    Changed = !Actor->bDynamicLight && (Actor->bLightChanged || Actor->bDeleteMe);
    Revision = Actor->RenderRevision;
}

UBOOL UHardwareShaderWrapper::RequiresSorting()
{
    return ShaderImplementation ? ShaderImplementation->RequiresSorting() : 0;
}

void FTempLineBatcher::Render(FRenderInterface* RI, UBOOL bZTest)
{
    FLineBatcher Batcher(RI, bZTest);
    for (INT i = 0; i < LineStart.Num(); i++)
        Batcher.DrawLine(LineStart[i], LineEnd[i], LineColor[i]);
    for (INT i = 0; i < Unknown28.Num(); i++)
        Batcher.DrawLine(Unknown28[i], Unknown30[i], Unknown38[i]);
    for (INT i = 0; i < BoxArray.Num(); i++)
        Batcher.DrawBox(BoxArray[i], BoxColor[i]);
    Batcher.Flush(0);
    LineStart.Empty();
    LineEnd.Empty();
    LineColor.Empty();
    BoxArray.Empty();
    BoxColor.Empty();
}

void RenderLevel(FLevelSceneNode* SceneNode, FRenderInterface* RI);

// the invisible full screen tile that writes a child view's stencil mask and depth
static UFinalBlend* GetStencilBlend()
{
    static FSolidColorTexture Texture(FColor(0, 0, 0, 255)); // 0x0049f114
    static UProxyBitmapMaterial* Proxy = nullptr;            // 0x0049f12c
    static UFinalBlend* Blend = nullptr;                     // 0x0049f110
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
        Blend->FrameBufferBlending = 7;
        Blend->ZWrite = 1;
        Blend->ZTest = 0;
    }
    return Blend;
}

void FLevelSceneNode::Render(FRenderInterface* RI)
{
    UFinalBlend* StencilBlend = GetStencilBlend();
    RI->PushState(0x8000000e);
    const UBOOL bStencilChild = StencilMask && Viewport->RenDev->Unknown54;
    if (bStencilChild)
    {
        RI->SetStencilOp(6, StencilMask, StencilMask, 1, 1, 7, (Viewport->Actor && Viewport->Actor->RendMap == 8) ? 15 : 0);
        FCanvasUtil Canvas(&Viewport->RenderTarget, RI);
        Canvas.DrawTile(0.f, 0.f, Viewport->SizeX, Viewport->SizeY, 0.f, 0.f, 0.f, 0.f, 1.f, StencilBlend, FColor(0, 0, 0, 255));
    }

    APlayerController* Actor = Viewport->Actor;
    AZoneInfo* Zone = reinterpret_cast<AZoneInfo*>(Level->GetZoneActor(ViewZone));
    UBOOL bFog = 0;
    INT FogZone = 0;
    FColor FogColor(0, 0, 0, 0);
    FLOAT FogStart = 65536.f;
    FLOAT FogEnd = 65536.f;

    UVisionMode* Vision = (Viewport->Unknown120 && Actor->FrameFX) ? Actor->FrameFX->VisionMode : nullptr;
    if (Vision && Vision->OverideFog)
    {
        FogStart = Vision->DistanceFogStart;
        FogColor = Vision->DistanceFogColor;
        FogEnd = Vision->DistanceFogEnd;
        FogZone = 1000;
        bFog = 1;
    }
    else if (!Parent)
    {
        APhysicsVolume* Volume = nullptr;
        if (Actor)
        {
            Volume = Actor->GetViewTarget()->CurrentPhysicsVolume;
            if (APawn* Pawn = Cast<APawn>(Actor->ViewTarget))
                Volume = Pawn->HeadVolume;
        }
        if (Volume && Volume->bDistanceFog)
        {
            FogStart = Volume->DistanceFogStart;
            FogColor = Volume->DistanceFogColor;
            FogEnd = Volume->DistanceFogEnd;
            FogZone = 1000;
            bFog = 1;
        }
        else if (Zone)
        {
            FogZone = ViewZone;
            bFog = Zone->bDistanceFog != 0;
            if (bFog)
            {
                FogStart = Zone->DistanceFogStart;
                FogColor = Zone->DistanceFogColor;
                FogEnd = Zone->DistanceFogEnd;
            }
            if (!FogZone)
            {
                Actor->LastDistanceFogStart = FogStart;
                Actor->LastDistanceFogEnd = FogEnd;
                Actor->LastDistanceFogColor = FogColor;
                Actor->TimeSinceLastFogChange = 1000000.f;
            }
        }
    }

    if (!Parent && Actor && Viewport->IsRealtime())
    {
        // fades to the new zone's fog over the zone's blend time
        if (Actor->LastZone != FogZone)
        {
            Actor->TimeSinceLastFogChange = Actor->LastZone ? 0.f : 1000000.f;
            Actor->LastZone = FogZone;
        }
        FLOAT Alpha = 1.f;
        if (Zone->DistanceFogBlendTime != 0.f)
            Alpha = Actor->TimeSinceLastFogChange / Zone->DistanceFogBlendTime;
        Alpha = Min(Alpha, 1.f);
        const FColor Last = Actor->LastDistanceFogColor;
        const FColor Target = FogColor;
        FLOAT Start = (FogStart - Actor->LastDistanceFogStart) * Alpha + Actor->LastDistanceFogStart;
        FLOAT End = (FogEnd - Actor->LastDistanceFogEnd) * Alpha + Actor->LastDistanceFogEnd;
        FColor Color(static_cast<BYTE>((static_cast<INT>(Target.B) - Last.B) * Alpha + Last.B),
            static_cast<BYTE>((static_cast<INT>(Target.G) - Last.G) * Alpha + Last.G),
            static_cast<BYTE>((static_cast<INT>(Target.R) - Last.R) * Alpha + Last.R), 0);
        if (Alpha == 1.f)
        {
            Start = FogStart;
            Actor->LastDistanceFogStart = FogStart;
            End = FogEnd;
            Actor->LastDistanceFogEnd = FogEnd;
            Actor->LastDistanceFogColor = Target;
            Actor->TimeSinceLastFogChange = 1000000.f;
            Color = Target;
        }
        Actor->CurrentDistanceFogEnd = End;
        const UBOOL bEnable = (bFog || Alpha < 1.f) && (Actor->ShowFlags & 0x80000);
        Actor->CurrentDistanceFogColor = Color;
        RI->SetDistanceFog(bEnable, Start, End, Color);
    }
    else
    {
        RI->SetDistanceFog(Actor->ShowFlags & 0x80000, FogStart, FogEnd, FogColor);
    }

    RenderLevel(this, RI);
    // the xbox draws the karma debug lines here when the level has a karma world (0x0008af8a)

    if (bStencilChild)
    {
        FCanvasUtil Canvas(&Viewport->RenderTarget, RI);
        Canvas.DrawTile(0.f, 0.f, Viewport->SizeX, Viewport->SizeY, 0.f, 0.f, 0.f, 0.f, 1.f, StencilBlend, FColor(0, 0, 0, 255));
    }

    if (GTempLineBatcher && GTempLineBatcher->HasLines())
    {
        RI->PushState(0x8000000e);
        RI->SetTransform(TT_WorldToCamera, WorldToCamera);
        RI->SetTransform(TT_CameraToScreen, CameraToScreen);
        GTempLineBatcher->Render(RI, 1);
        RI->PopState(0);
    }
    if (Viewport->Actor->myHUD)
        Viewport->Actor->myHUD->eventWorldSpaceOverlays();
    RI->PopState(0);
}

// the view actor owns the actor, or it is seen only by its owner, or it needs more detail than the level draws
static UBOOL HiddenFromView(FLevelSceneNode* SceneNode, AActor* Actor, UBOOL& bOwnerChecked)
{
    bOwnerChecked = 0;
    for (AActor* A = Actor; A; A = A->Owner)
    {
        if (A == SceneNode->ViewActor)
        {
            if (Actor->bOwnerNoSee && !SceneNode->Viewport->Actor->bBehindView)
                return 1;
            bOwnerChecked = 1;
            break;
        }
    }
    if (!bOwnerChecked && Actor->bOnlyOwnerSee)
        return 1;
    if ((Actor->bHighDetail && Actor->Level->DetailMode == 0) || (Actor->bSuperHighDetail && Actor->Level->DetailMode != 2))
        return 1;
    return 0;
}

UBOOL FLevelSceneNode::FilterActor(AActor* Actor)
{
    const DWORD ShowFlags = Viewport->Actor->ShowFlags;
    // SHOW_Actors leaves only brushes when clear
    if (!(ShowFlags & 0x8) && !Actor->IsA(ABrush::StaticClass()))
        return 0;
    if (!(ShowFlags & 0x8000) && Actor->StaticMesh)
        return 0;
    if (!(ShowFlags & 0x10000000) && Actor->IsA(AFluidSurfaceInfo::StaticClass()))
        return 0;
    if ((ShowFlags & 0x80000000) && Actor->IsA(ABlockingVolume::StaticClass()))
        return 1;
    // DT_StaticMesh and DT_Mesh with nothing to draw
    if (Actor->DrawType == 8 && !Actor->StaticMesh)
        return 0;
    if (Actor->DrawType == 2 && !Actor->Mesh)
        return 0;
    if (Actor->bCorona)
    {
        Actor->DrawType = 0;
        return 1;
    }
    UBOOL bCheckVolume = 1;
    if (ShowFlags & 0x800000)
    {
        if (!Actor->Brush)
            bCheckVolume = 0;
        else if (Actor->IsVolumeBrush())
            return 1;
    }
    if (bCheckVolume && Actor->Brush && Actor->IsVolumeBrush())
    {
        if (Viewport->bShowBlockingVolumes && Actor->IsA(ABlockingVolume::StaticClass()))
            return 1;
        if (!Viewport->bShowPhysicsVolumes)
            return 0;
        return Actor->IsA(APhysicsVolume::StaticClass());
    }
    if (Actor->bHidden || (Actor->bOnlyDrawIfAttached && !Actor->Base))
        return 0;
    UBOOL bOwnerChecked;
    if (HiddenFromView(this, Actor, bOwnerChecked))
        return 0;
    // an attachment to a skeletal mesh bone is drawn with the mesh
    if (!Actor->bCriticalAttachment && Actor->Base && Actor->AttachmentBone != NAME_None && Cast<USkeletalMesh>(Actor->Base->Mesh))
        return 0;
    return 1;
}

UBOOL FLevelSceneNode::FilterProjector(AProjector* Projector)
{
    if (!Projector)
        return 1;
    if (Projector->IsPendingKill())
        return 0;
    UBOOL bOwnerChecked;
    return !HiddenFromView(this, Projector, bOwnerChecked);
}

void UCubemapManager::Destroy()
{
    Super::Destroy();
    GCubemapManager = NULL;
}

void UCubemapManager::Reset()
{
    SetFlags(RF_Native);
    Unknown28 |= 1;
    CurrentActor = NULL;
    Unknown30 = 1.f;
    StaticEnvmaps[0] = StaticLoadObject(UTexture::StaticClass(), NULL, TEXT("BumpTex.StaticEnvmaps.StaticDiffuse"), NULL, 0x2002, NULL);
    StaticEnvmaps[1] = StaticLoadObject(UTexture::StaticClass(), NULL, TEXT("BumpTex.StaticEnvmaps.StaticSpecularMatte"), NULL, 0x2002, NULL);
    StaticEnvmaps[2] = StaticLoadObject(UTexture::StaticClass(), NULL, TEXT("BumpTex.StaticEnvmaps.StaticSpecularDull"), NULL, 0x2002, NULL);
    StaticEnvmaps[3] = StaticLoadObject(UTexture::StaticClass(), NULL, TEXT("BumpTex.StaticEnvmaps.StaticSpecularPolished"), NULL, 0x2002, NULL);
    StaticEnvmaps[4] = StaticLoadObject(UTexture::StaticClass(), NULL, TEXT("BumpTex.StaticEnvmaps.StaticSpecularShiny"), NULL, 0x2002, NULL);
}

void UCubemapManager::Release()
{
    GCubemapManager = NULL;
}

void UCubemapManager::SetActor(AActor* Actor, INT Unused)
{
    for (AActor* Top = Actor; Top; Top = Top->Owner)
    {
    }
    CurrentActor = Actor;
}

void UCubemapManager::SetView(const FVector& Location, const FRotator& Rotation)
{
    ViewLocation = Location;
    ViewRotation = Rotation;
}

// the overdraw view's bars: one material for all of them
static UFinalBlend* GetOverdrawBlend()
{
    static FSolidColorTexture Texture(FColor(255, 255, 255, 255)); // 0x0049f134
    static UProxyBitmapMaterial* Proxy = nullptr;                  // 0x0049f14c
    static UFinalBlend* Blend = nullptr;                           // 0x0049f130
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
        Blend->ZTest = 0;
        Blend->Material = Proxy;
    }
    return Blend;
}

void FCameraSceneNode::Render(FRenderInterface* RI)
{
    RI->PushState(0x8000000e);
    const UBOOL bOverdraw = Viewport->Actor->RendMap == 8;
    const DWORD Mask = bOverdraw ? 15 : 0;
    if (bOverdraw)
        RI->SetStencilOp(8, 0, 0, 1, 1, 7, Mask);
    FLevelSceneNode::Render(RI);
    if (bOverdraw)
    {
        UFinalBlend* Blend = GetOverdrawBlend();
        const FLOAT Step = Viewport->SizeY * 0.0625f;
        const auto DrawBar = [&](INT Index, FColor Fill, FColor Bar) {
            const INT Level = Index + 1;
            RI->SetStencilOp(3, ~Mask | Level, Mask, 1, 1, 1, 0);
            const FLOAT W = Viewport->SizeX;
            {
                FCanvasUtil Canvas(&Viewport->RenderTarget, RI);
                Canvas.DrawTile(0.f, 0.f, W - 32.f, Viewport->SizeY, 0.f, 0.f, 0.f, 0.f, 0.f, Blend, Fill);
            }
            RI->SetStencilOp(8, 0, 0, 1, 1, 1, 0);
            FCanvasUtil Canvas(&Viewport->RenderTarget, RI);
            Canvas.DrawTile(W - 32.f, Index * Step, W, Level * Step, 0.f, 0.f, 0.f, 0.f, 0.f, Blend, Bar);
        };
        for (INT i = 0; i < 4; i++)
        {
            const FColor C(0, 255, static_cast<BYTE>(i << 6), 255);
            DrawBar(i, C, C);
        }
        for (INT i = 4; i < 16; i++)
        {
            const FColor C(0, static_cast<BYTE>((11 - (i - 4)) * 0x15), 255, 255);
            DrawBar(i, C, C);
        }
    }
    // the xbox frees aged out auxiliary render targets here (0x001605f9); nothing adds to that list yet
    Viewport->Canvas->Flush();
    RI->PopState(0);
}

void APlayerController::DrawPlayerNames(FPlayerSceneNode* SceneNode)
{
    UCanvas* Canvas = SceneNode->Viewport->Canvas;
    for (INT i = 0; i < PlayerNameArray.Num(); i++)
    {
        const auto& Entry = PlayerNameArray[i];
        Canvas->DrawColor = Entry.mColor;
        Canvas->CurX = Entry.mXPos;
        Canvas->CurY = Entry.mYPos;
        Canvas->ClippedPrint(Canvas->Font, 1.f, 1.f, 0, *Entry.mInfo);
    }
    PlayerNameArray.Empty();
}

void FPlayerSceneNode::Render(FRenderInterface* RI)
{
    Viewport->BeginRenderEvent(TEXT("===PlayerSceneNode::Render==="), 0x7f, 0, 0xff, 0xff);
    if (GIsLoadingLevel)
        return;
    UClient* Client = GEngine->Client;
    const INT FSAA = Client->FSAA;
    ALevelInfo* Info = Level->GetLevelInfo();
    AGameReplicationInfo* GRI = Info ? Info->GRI : nullptr;
    if (GRI && GRI->bDedicatedServer)
    {
        // a dedicated server's own view is only its menus
        RI->PushState(0x8000000e);
        RI->Clear(1, FColor(0, 0, 0, 255), 1, 1.f, 1, 0);
        Viewport->Canvas->Update();
        Viewport->Canvas->Flush();
        if (Viewport->InteractionMaster)
            Viewport->InteractionMaster->MasterProcessPreRender(Viewport->Canvas);
        Viewport->Canvas->Flush();
        GUglyHackFlags |= 1;
        if (Viewport->Actor->myHUD)
        {
            Viewport->Actor->myHUD->eventPostRender(Viewport->Canvas);
            Viewport->Actor->myHUD->eventPostRenderMenus(Viewport->Canvas);
        }
        Viewport->Canvas->Flush();
        GUglyHackFlags &= ~1;
        if (Viewport->InteractionMaster)
            Viewport->InteractionMaster->MasterProcessPostRender(Viewport->Canvas);
        Viewport->Canvas->Flush();
        RI->PopState(0);
        Viewport->EndRenderEvent();
        return;
    }

    APlayerController* Actor = Viewport->Actor;
    RI->PushState(0x8000000e);
    const UBOOL bSplitScreen = Client->Viewports.Num() > 1;
    const UBOOL bNoHUD = Client->NoHUD != 0;
    const INT NoHUDArms = Viewport->NoHUDArms;
    const UBOOL bHelmetHUD = !bNoHUD && !bSplitScreen && Actor->bVisor && Actor->Level->NetMode == 0;
    UFrameFX* FrameFX = nullptr;
    UHelmet* Helmet = nullptr;
    UBOOL bUseFrameFX = 0;
    if (Viewport->Unknown120 && Actor->RendMap == 5)
    {
        Helmet = Actor->Helmet;
        if (!bSplitScreen)
        {
            bUseFrameFX = !Client->FrameFXDisabled;
            FrameFX = Actor->FrameFX;
            if (!FrameFX)
                bUseFrameFX = 0;
            else
                NOT_DECOMPILED(0x001442ef);
        }
    }
    RI->SetAntiAliasing(FSAA != 0);
    Viewport->BeginRenderEvent(TEXT("Draw World"), 0xff, 0xff, 0, 0xff);
    if (bUseFrameFX && !FSAA)
        NOT_DECOMPILED(0x001436a2);
    RI->Clear(1, Actor->CurrentDistanceFogColor, 1, 1.f, 0, 0);
    if (Actor->RendMap == 8)
        RI->SetStencilOp(8, 0, 0, 1, 1, 7, 15);
    FLevelSceneNode::Render(RI);
    if (Actor->myHUD && !bNoHUD && !NoHUDArms)
    {
        if (Helmet)
            NOT_DECOMPILED(0x000cd620);
        RI->Clear(0, FColor(0, 0, 0, 255), 1, 1.f, 0, ~static_cast<DWORD>(Actor->RendMap == 8 ? 15 : 0));
        Actor->myHUD->eventPostRender(Viewport->Canvas);
    }
    if (Actor->myHUD)
        Actor->myHUD->eventPostRenderMenus(Viewport->Canvas);
    if (Actor->RendMap == 8)
        NOT_DECOMPILED(0x00141d7f);
    if (bUseFrameFX)
        NOT_DECOMPILED(0x0014526c);
    Viewport->EndRenderEvent();

    Viewport->BeginRenderEvent(TEXT("Draw To Front Buffer"), 0xff, 0xff, 0, 0xff);
    if (bUseFrameFX)
        NOT_DECOMPILED(0x001459f5);
    Viewport->EndRenderEvent();
    if (Viewport->InteractionMaster)
        Viewport->InteractionMaster->MasterProcessPreRender(Viewport->Canvas);
    if (Helmet)
        NOT_DECOMPILED(0x000cc02c);
    if (bHelmetHUD && FrameFX)
    {
        Viewport->BeginRenderEvent(TEXT("Draw HUD To WorkingTarget"), 0xff, 0xff, 0, 0xff);
        NOT_DECOMPILED(0x001436a2);
    }
    Viewport->BeginRenderEvent(TEXT("Draw Helmet To Back Buffer"), 0xff, 0xff, 0, 0xff);
    if (!bNoHUD && Helmet)
        NOT_DECOMPILED(0x000d660e);
    Viewport->EndRenderEvent();

    Viewport->BeginRenderEvent(TEXT("Draw Additional UI"), 0xff, 0xff, 0, 0xff);
    if (Viewport->InteractionMaster)
        Viewport->InteractionMaster->MasterProcessPostRender(Viewport->Canvas);
    Viewport->Canvas->Update();
    Viewport->Canvas->Flush();
    if (Actor)
    {
        Actor->DrawPlayerNames(this);
        Viewport->Canvas->Flush();
    }
    if (GAudioSubsystem)
        GAudioSubsystem->Render(0);
    Viewport->EndRenderEvent();

    Viewport->BeginRenderEvent(TEXT("Render Shadows"), 0xff, 0xff, 0, 0xff);
    // the shadow list stays empty until the shadow projectors are written (0x0011c89f)
    Viewport->EndRenderEvent();
    if (FSAA)
        RI->SetAntiAliasing(0);

    Viewport->BeginRenderEvent(TEXT("Update EnvMaps"), 0xff, 0xff, 0, 0xff);
    if (Client->BumpmappingQuality)
    {
        if (!GCubemapManager)
            GCubemapManager = static_cast<UCubemapManager*>(UObject::StaticConstructObject(UCubemapManager::StaticClass(), UObject::GetTransientPackage(),
                FName(TEXT("CubemapManager"), FNAME_Add), 0x4000004, nullptr, GError));
        GCubemapManager->Unknown28 |= 1;
    }
    else if (GCubemapManager)
    {
        GCubemapManager->Unknown28 &= ~1u;
    }
    Viewport->EndRenderEvent();
    RI->PopState(0);
    Viewport->EndRenderEvent();
}

void FActorSceneNode::Render(FRenderInterface* RI)
{
    NOT_DECOMPILED(0x001421bf);
}
