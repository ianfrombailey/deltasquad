#include "EngineClasses.h"
#include "UnEngineGlobals.h"
#include "UnRenderUtil.h"
#include "UnRender.h"

// 0x00058bdd
FString UChannel::Describe()
{
    return FString(TEXT("State=")) + (Closing ? TEXT("closing") : TEXT("open"));
}

// 0x00058c4b
FString UControlChannel::Describe()
{
    return FString(TEXT("Text ")) + UChannel::Describe();
}

// 0x00058cce
FString UActorChannel::Describe()
{
    if (!Closing && Actor)
        return FString::Printf(TEXT("Actor=%s (Role=%i RemoteRole=%i) "), Actor->GetFullName(), Actor->Role, Actor->RemoteRole) + UChannel::Describe();
    return FString(TEXT("Actor=None ")) + UChannel::Describe();
}

// 0x00058df6
FString UFileChannel::Describe()
{
    const FPackageInfo& Info = Connection->PackageMap->List[PackageIndex];
    const INT Transferred = !OpenedLocally ? SentData : (Download ? Download->Transfered : 0);
    const TCHAR* Filename = !OpenedLocally ? SrcFilename : (Download ? Download->TempFilename : TEXT(""));
    return FString::Printf(TEXT("File='%s', %s=%i/%i "), Filename, OpenedLocally ? TEXT("Received") : TEXT("Sent"), Transferred, Info.FileSize) + UChannel::Describe();
}

// 0x0011b911
static void UpdateShadowProjector(AShadowProjector* Shadow)
{
    AActor* ShadowActor = Shadow->ShadowActor;
    if (!ShadowActor || ShadowActor->bHidden)
        return;
    UShadowBitmapMaterial* Texture = Shadow->ShadowTexture;
    if (!Texture || !Shadow->bShadowActive || !(Shadow->LightDistance > 0.f))
        return;

    APawn* Pawn = Cast<APawn>(ShadowActor);
    if (Texture->Invalid || (Pawn && Pawn->IsDead()))
    {
        // the xbox calls the virtual Destroy on the live projector here, then detaches
        Shadow->Destroy();
        Shadow->Detach(1);
        return;
    }

    const INT ShadowLength = GEngine->Client->ShadowLength;
    if (ShadowLength > 0)
        Shadow->MaxTraceDistance = ShadowLength;

    // the matrix is computed and never read on the xbox
    if (ShadowActor->DrawType == 2 && ShadowActor->MeshInstance)
        ShadowActor->MeshInstance->MeshToWorld();
    else
        ShadowActor->LocalToWorld();

    const FSphere Bounds = ShadowActor->GetPrimitive()->GetRenderBoundingSphere(ShadowActor);
    if (!(Shadow->LightDistance >= 300.f))
        Shadow->LightDistance = 300.f;
    Shadow->FOV = (INT)(atan2(Bounds.W + Bounds.W, Shadow->LightDistance) * 57.29577791868205 + 5.0);

    Shadow->SetLocation(ShadowActor->Location, 0);
    Shadow->SetRotation((-Shadow->LightDirection).Rotation());
    Shadow->SetDrawScale((FLOAT)(tan(Shadow->FOV * 0.008726646192371845f) * Shadow->LightDistance / (Texture->USize * 0.5f)));

    Texture->Dirty = 1;
    Texture->CullDistance = Shadow->CullDistance;
    Texture->ShadowActor = ShadowActor;
    Texture->LightDirection = Shadow->LightDirection.SafeNormal();
    Texture->LightDistance = Shadow->LightDistance;
    Texture->LightFOV = (FLOAT)Shadow->FOV;
    Texture->ShadowDarkness = (BYTE)(INT)(Shadow->ShadowIntensity * 255.f);

    if (!Shadow->RenderInfo)
        Shadow->Attach();
    Shadow->UpdateAttachment();
}

// 0x0002c264
void AShadowProjector::execUpdateShadow(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    UpdateShadowProjector(this);
}

static UBOOL FluidCanSimulate(AFluidSurfaceInfo* Fluid)
{
    if (!Fluid->XLevel)
        return 1;
    ALevelInfo* LevelInfo = static_cast<ALevelInfo*>(Fluid->XLevel->Actors[0]);
    return !LevelInfo || LevelInfo->PhysicsDetailLevel != 0;
}

// 0x000a0db9. a hex grid offsets odd columns by half a cell and squeezes the rows.
static FVector FluidGetVertexPosLocal(AFluidSurfaceInfo* Fluid, INT X, INT Y)
{
    FVector Result;
    if (Fluid->FluidGridType == 1)
    {
        Result.X = X * Fluid->FluidGridSpacing + Fluid->FluidOrigin.X;
        if (X & 1)
            Result.X += Fluid->FluidGridSpacing * 0.5f;
        Result.Y = Y * Fluid->FluidGridSpacing * 0.8660249710083008f + Fluid->FluidOrigin.Y;
    }
    else
    {
        Result.X = X * Fluid->FluidGridSpacing + Fluid->FluidOrigin.X;
        Result.Y = Y * Fluid->FluidGridSpacing + Fluid->FluidOrigin.Y;
    }
    Result.Z = Fluid->FluidOrigin.Z;
    return Result;
}

// 0x000a0e5e
static void FluidGetNearestIndex(AFluidSurfaceInfo* Fluid, const FVector& Position, INT& X, INT& Y)
{
    const FVector Local = Fluid->WorldToLocal().TransformFVector(Position);
    X = appRound((Local.X - Fluid->FluidOrigin.X) / Fluid->FluidGridSpacing);
    if (X < 0)
        X = 0;
    else if (Fluid->FluidXSize - 1 <= X)
        X = Fluid->FluidXSize - 1;

    const FLOAT RowSpacing = Fluid->FluidGridType == 1 ? Fluid->FluidGridSpacing * 0.8660249710083008f : Fluid->FluidGridSpacing;
    Y = appRound((Local.Y - Fluid->FluidOrigin.Y) / RowSpacing);
    if (Y < 0)
        Y = 0;
    else if (Fluid->FluidYSize - 1 <= Y)
        Y = Fluid->FluidYSize - 1;
}

// 0x000a235b. border vertices and clamped vertices do not move.
static void FluidPlingVertex(AFluidSurfaceInfo* Fluid, INT X, INT Y, FLOAT Strength)
{
    if (!FluidCanSimulate(Fluid))
        return;
    if (X <= 0 || X > Fluid->FluidXSize - 2 || Y <= 0 || Y > Fluid->FluidYSize - 2)
        return;
    const INT Index = X + Fluid->FluidXSize * Y;
    if (Fluid->ClampBitmap[Index >> 5] & (1 << (Index & 31)))
        return;
    TArray<FLOAT>& Verts = Fluid->LatestVerts ? Fluid->Verts0 : Fluid->Verts1;
    Verts[Index] += (1.f / Fluid->UpdateRate) * Strength;
}

// 0x000a251a
static void FluidPling(AFluidSurfaceInfo* Fluid, const FVector& Position, FLOAT Strength, FLOAT Radius)
{
    if (!FluidCanSimulate(Fluid))
        return;

    INT CenterX, CenterY;
    FluidGetNearestIndex(Fluid, Position, CenterX, CenterY);
    const FVector Local = Fluid->WorldToLocal().TransformFVector(Position);
    if (!(Radius > 0.01f))
    {
        FluidPlingVertex(Fluid, CenterX, CenterY, Strength);
        return;
    }

    const INT ReachX = appCeil(Radius / Fluid->FluidGridSpacing);
    const FLOAT RowSpacing = Fluid->FluidGridType == 1 ? Fluid->FluidGridSpacing * 0.8660249710083008f : Fluid->FluidGridSpacing;
    const INT ReachY = appCeil(Radius / RowSpacing);
    const FLOAT RadiusSquared = Radius * Radius;
    for (INT Y = CenterY - ReachY; Y <= CenterY + ReachY; Y++)
    {
        for (INT X = CenterX - ReachX; X <= CenterX + ReachX; X++)
        {
            const FVector Vertex = FluidGetVertexPosLocal(Fluid, X, Y);
            const FLOAT DistSquared = (Vertex.X - Local.X) * (Vertex.X - Local.X) + (Vertex.Y - Local.Y) * (Vertex.Y - Local.Y);
            if (RadiusSquared > DistSquared)
                FluidPlingVertex(Fluid, X, Y, (appSqrt(RadiusSquared - DistSquared) / Radius) * Strength);
        }
    }
}

// 0x000a2839
void AFluidSurfaceInfo::execPling(FFrame& Stack, RESULT_DECL)
{
    P_GET_STRUCT(FVector, Position);
    P_GET_FLOAT(Strength);
    P_GET_FLOAT(Radius);
    P_FINISH;
    FluidPling(this, Position, Strength, Radius);
}

// 0x000af666
static void PlayerCalcView(APlayerController* Player, AActor*& ViewActor, FVector& CameraLocation, FRotator& CameraRotation)
{
    struct { AActor* ViewActor; FVector CameraLocation; FRotator CameraRotation; } Parms;
    static FName NAME_PlayerCalcView(TEXT("PlayerCalcView"), FNAME_Intrinsic);
    Parms.ViewActor = ViewActor;
    Parms.CameraLocation = CameraLocation;
    Parms.CameraRotation = CameraRotation;
    Player->ProcessEvent(Player->FindFunctionChecked(NAME_PlayerCalcView), &Parms);
    ViewActor = Parms.ViewActor;
    CameraLocation = Parms.CameraLocation;
    CameraRotation = Parms.CameraRotation;
}

// 0x000dc9c0
static void CanvasDrawActor(UCanvas* Canvas, AActor* Actor, UBOOL Wireframe, UBOOL ClearZ, FLOAT DisplayFOV)
{
    if (Canvas->pCanvasUtil)
        Canvas->pCanvasUtil->Flush();
    if (!Actor)
        return;

    UViewport* Viewport = Canvas->Viewport;
    AActor* ViewActor = Viewport->Actor;
    FVector CameraLocation = Viewport->Actor->Location;
    FRotator CameraRotation = Viewport->Actor->Rotation;
    PlayerCalcView(Viewport->Actor, ViewActor, CameraLocation, CameraRotation);

    const INT OldRendMap = Viewport->Actor->RendMap;
    if (Wireframe)
        Viewport->Actor->RendMap = 1;
    if (ClearZ)
        Viewport->RI->Clear(0, FColor(0, 0, 0, 255), 1, 1.f, 0, 0);

    FActorSceneNode Node(Viewport, &Viewport->RenderTarget, Actor, ViewActor, CameraLocation, CameraRotation, DisplayFOV, 0);
    Node.Render(Viewport->RI);
    Viewport->Actor->RendMap = OldRendMap;
}

// 0x000dcada
void UCanvas::execDrawActor(FFrame& Stack, RESULT_DECL)
{
    P_GET_OBJECT(AActor, Actor);
    P_GET_UBOOL(Wireframe);
    P_GET_UBOOL_OPTX(ClearZ, 0);
    P_GET_FLOAT_OPTX(DisplayFOV, Viewport->Actor->FovAngle);
    P_FINISH;
    CanvasDrawActor(this, Actor, Wireframe, ClearZ, DisplayFOV);
}

// 0x000db457. the last parameter is read and not used.
void UCanvas::execDrawPortal(FFrame& Stack, RESULT_DECL)
{
    P_GET_INT(X);
    P_GET_INT(Y);
    P_GET_INT(Width);
    P_GET_INT(Height);
    P_GET_OBJECT(AActor, CamActor);
    P_GET_STRUCT(FVector, CamLocation);
    P_GET_STRUCT(FRotator, CamRotation);
    P_GET_INT_OPTX(FOV, 90);
    P_GET_UBOOL_OPTX(Unused, 1);
    P_FINISH;

    FRenderInterface* RI = Viewport->RI;
    RI->PushState(0x8000000e);
    const FLOAT OldFovAngle = Viewport->Actor->FovAngle;
    {
        FCanvasUtil CanvasUtil(&Viewport->RenderTarget, RI);
        CanvasUtil.DrawTile((FLOAT)X, (FLOAT)Y, (FLOAT)(X + Width), (FLOAT)(Y + Height), 0.f, 0.f, 0.f, 0.f, 1.f, nullptr, FColor(0, 0, 0, 255));
    }
    RI->SetViewport(X, Y, Width, Height);
    FCameraSceneNode Node(Viewport, &Viewport->RenderTarget, CamActor, CamLocation, CamRotation, (FLOAT)FOV, 0);
    Viewport->Actor->FovAngle = (FLOAT)FOV;
    Node.Render(RI);
    Viewport->Actor->FovAngle = OldFovAngle;
    RI->PopState(0);
}

// a camera view for a scripted texture. xbox vtable 0x003d8c3c.
class FScriptedTextureSceneNode : public FCameraSceneNode
{
public:
    // 0x000c8e2f
    FScriptedTextureSceneNode(UViewport* InViewport, FRenderTarget* InRenderTarget, AActor* CameraActor, const FVector& CameraLocation,
        const FRotator& CameraRotation, FLOAT CameraFOV)
        : FCameraSceneNode(InViewport, InRenderTarget, CameraActor, CameraLocation, CameraRotation, CameraFOV, 0)
    {
    }
    // 0x000c8e5f
    FSceneNode* GetLodSceneNode() override
    {
        return Viewport->Unknown184 ? reinterpret_cast<FSceneNode*>(static_cast<PTRINT>(Viewport->Unknown184)) : this;
    }
};

// 0x000c974b. the last parameter is read and not used.
void UScriptedTexture::execDrawPortal(FFrame& Stack, RESULT_DECL)
{
    P_GET_INT(X);
    P_GET_INT(Y);
    P_GET_INT(Width);
    P_GET_INT(Height);
    P_GET_OBJECT(AActor, CamActor);
    P_GET_STRUCT(FVector, CamLocation);
    P_GET_STRUCT(FRotator, CamRotation);
    P_GET_INT_OPTX(FOV, 90);
    P_GET_UBOOL_OPTX(Unused, 1);
    P_FINISH;

    static UProxyBitmapMaterial* BlackProxy = nullptr;
    static UFinalBlend* BlackBlend = nullptr;

    FRenderInterface* RI = RenderViewport->RI;
    RI->PushState(0x8000000e);
    FLOAT& FovAngle = RenderViewport->Actor->FovAngle;
    const FLOAT OldFovAngle = FovAngle;
    FovAngle = (FLOAT)FOV;

    if (!BlackProxy)
    {
        BlackProxy = static_cast<UProxyBitmapMaterial*>(UObject::StaticConstructObject(UProxyBitmapMaterial::StaticClass()));
        GGlobalTempObjects->AddGlobalObject(reinterpret_cast<UObject**>(&BlackProxy));
        static FSolidColorTexture BlackTexture(FColor(0, 0, 0, 255));
        BlackProxy->SetTextureInterface(&BlackTexture);
    }
    if (!BlackBlend)
    {
        BlackBlend = static_cast<UFinalBlend*>(UObject::StaticConstructObject(UFinalBlend::StaticClass()));
        GGlobalTempObjects->AddGlobalObject(reinterpret_cast<UObject**>(&BlackBlend));
        BlackBlend->Material = BlackProxy;
        BlackBlend->FrameBufferBlending = 7;
        BlackBlend->ZWrite = 1;
        BlackBlend->ZTest = 0;
    }

    {
        FCanvasUtil CanvasUtil(RenderTarget, RI);
        CanvasUtil.DrawTile((FLOAT)X, (FLOAT)Y, (FLOAT)(X + Width), (FLOAT)(Y + Height), 0.f, 0.f, 0.f, 0.f, 1.f, BlackBlend, FColor(0, 0, 0, 255));
    }
    RI->SetViewport(X, Y, Width, Height);
    FScriptedTextureSceneNode Node(RenderViewport, RenderTarget, CamActor, CamLocation, CamRotation, (FLOAT)FOV);
    Node.Render(RI);
    FovAngle = OldFovAngle;
    RI->PopState(0);
}

static UViewport* InteractionViewport(UInteraction* Interaction)
{
    if (Interaction->ViewportOwner)
        return static_cast<UViewport*>(Interaction->ViewportOwner);
    return Interaction->Master->Client->Viewports[0];
}

// 0x000ca76c
void UInteraction::execWorldToScreen(FFrame& Stack, RESULT_DECL)
{
    P_GET_STRUCT(FVector, WorldLoc);
    UViewport* Viewport = InteractionViewport(this);
    APlayerController* Player = Viewport->Actor;
    P_GET_STRUCT_OPTX(FVector, CamLoc, Player->Location);
    P_GET_STRUCT_OPTX(FRotator, CamRot, Player->Rotation);
    P_FINISH;

    AActor* ViewActor = nullptr;
    PlayerCalcView(Player, ViewActor, CamLoc, CamRot);
    FCameraSceneNode Node(Viewport, &Viewport->RenderTarget, ViewActor, CamLoc, CamRot, Player->FovAngle, 0);
    FCanvasUtil CanvasUtil(&Viewport->RenderTarget, Viewport->RI);
    const FPlane Projected = Node.Project(WorldLoc);
    *(FVector*)Result = CanvasUtil.ScreenToCanvas.TransformFVector(FVector(Projected.X, Projected.Y, Projected.Z));
}

// 0x000ca943. returns a world direction from the camera through the canvas point.
void UInteraction::execScreenToWorld(FFrame& Stack, RESULT_DECL)
{
    P_GET_STRUCT(FVector, ScreenLoc);
    UViewport* Viewport = InteractionViewport(this);
    APlayerController* Player = Viewport->Actor;
    P_GET_STRUCT_OPTX(FVector, CamLoc, Player->Location);
    P_GET_STRUCT_OPTX(FRotator, CamRot, Player->Rotation);
    P_FINISH;

    AActor* ViewActor = nullptr;
    PlayerCalcView(Player, ViewActor, CamLoc, CamRot);
    FCameraSceneNode Node(Viewport, &Viewport->RenderTarget, ViewActor, CamLoc, CamRot, Player->FovAngle, 0);
    FCanvasUtil CanvasUtil(&Viewport->RenderTarget, Viewport->RI);
    const FVector Screen = CanvasUtil.CanvasToScreen.TransformFVector(ScreenLoc);
    const FVector World = Node.Deproject(FPlane(Screen.X, Screen.Y, Screen.Z, 10.f));
    *(FVector*)Result = (World - CamLoc).SafeNormal();
}
