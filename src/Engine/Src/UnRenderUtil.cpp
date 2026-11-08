#include "EngineClasses.h"
#include "UnRenderUtil.h"

#include <cstring>

UBOOL GSwapRedBlue = 0;

FCanvasUtil::FCanvasUtil(FLOAT Width, FLOAT Height, FRenderInterface* InRI)
{
    RI = InRI;
    // canvas pixels to clip space, with pixel centres on texel centres
    CanvasToScreen = FTranslationMatrix(FVector(Width * -0.5f - 0.5f, Height * -0.5f - 0.5f, 0.f))
        * FScaleMatrix(FVector(2.f / Width, -2.f / Height, 1.f));
    ScreenToCanvas = CanvasToScreen.Inverse();
    CacheId = MakeCacheId(RRT_VertexStream);
    UnknownB4 = 1.f / 800.f;
    Material = NULL;
    NumPrimitives = 0;
    UnknownB8 = 1.f / 600.f;
    bCurvedSurface = 0;
    PrimitiveType = PT_LineList;
    bCubemap = 0;
    UnknownBC = 1.f;
    UnknownC0 = -1;
}

FCanvasUtil::FCanvasUtil(FBaseTexture* RenderTarget, FRenderInterface* InRI)
    : FCanvasUtil(static_cast<FLOAT>(RenderTarget->GetWidth()), static_cast<FLOAT>(RenderTarget->GetHeight()), InRI)
{
}

FCanvasUtil::~FCanvasUtil()
{
    Flush();
}

// 0x00158af6. draws the batched primitives.
void FCanvasUtil::Flush()
{
    if (NumPrimitives <= 0 || !RI)
        return;
    RI->PushState(PUSH_Default);
    RI->SetDistanceFog(0, 0.f, 0.f, FColor(0, 0, 0, 255));
    RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
    RI->SetTransform(TT_WorldToCamera, FMatrix::Identity);
    RI->SetTransform(TT_CameraToScreen, CanvasToScreen);
    if (bCurvedSurface)
    {
        // bend the vertices towards the screen centre like a curved tv
        const FLOAT ScaleX = CanvasToScreen.M[0][0];
        const FLOAT ScaleY = -CanvasToScreen.M[1][1];
        const FLOAT InvX = 1.f / ScaleX;
        const FLOAT AngleScale = ScaleX * 16383.75f;
        const FLOAT InvY = 1.f / ScaleY;
        for (INT i = 0; i < Vertices.Num(); i++)
        {
            FVector& P = Vertices[i].Position;
            const FLOAT Bend = GMath.SinTab(static_cast<INT>(P.X * AngleScale)) * 0.1f;
            const FLOAT X = P.X * ScaleX - 1.f;
            const FLOAT Y = P.Y * ScaleY - 1.f;
            P.X = (X - X * Bend + 1.f) * InvX;
            P.Y = (Y - Y * Bend + 1.f) * InvY;
        }
    }
    RI->SetUserStream(VS_FixedFunction, this);
    FSphere LitSphere;
    LitSphere.X = LitSphere.Y = LitSphere.Z = LitSphere.W = 0.f;
    RI->EnableLighting(0, 1, 0, NULL, 0, LitSphere, 0);
    RI->SetMaterial(Material, NULL, NULL, NULL);
    RI->SetIndexBuffer(NULL, 0);
    RI->SetCullMode(CM_None);
    RI->DrawPrimitiveUP(NumPrimitives, GetStride(), Vertices.GetData(), PrimitiveType);
    RI->PopState(0);
    Vertices.Empty();
    NumPrimitives = 0;
}

// 0x00158cf4. flushes when the primitive type or material changes.
void FCanvasUtil::BeginPrimitive(EPrimitiveType InType, UMaterial* InMaterial)
{
    if (PrimitiveType != InType || Material != InMaterial)
    {
        Flush();
        PrimitiveType = InType;
        Material = InMaterial;
        bCubemap = static_cast<BYTE>(CheckIfCubemap(InMaterial));
    }
}

// 0x00158d2b. texture coordinates are in texels.
void FCanvasUtil::DrawTile(FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FLOAT U1, FLOAT V1, FLOAT U2, FLOAT V2, FLOAT Z, UMaterial* InMaterial,
    FColor Color)
{
    const FColor C = RenderColor(Color);
    DWORD Diffuse;
    memcpy(&Diffuse, &C, sizeof(Diffuse));
    BeginPrimitive(PT_QuadList, InMaterial);
    const INT First = Vertices.Num();
    Vertices.AddZeroed(4);
    INT USize = 1, VSize = 1;
    if (InMaterial)
    {
        USize = InMaterial->MaterialUSize();
        VSize = InMaterial->MaterialVSize();
    }
    const FLOAT InvU = 1.f / static_cast<FLOAT>(USize);
    const FLOAT InvV = 1.f / static_cast<FLOAT>(VSize);
    FCanvasVertex* V = &Vertices[First];
    V[0].Position = FVector(X1, Y1, Z);
    V[0].Diffuse = Diffuse;
    V[0].U = InvU * U1;
    V[0].V = InvV * V1;
    V[1].Position = FVector(X2, Y1, Z);
    V[1].Diffuse = Diffuse;
    V[1].U = InvU * U2;
    V[1].V = InvV * V1;
    V[2].Position = FVector(X2, Y2, Z);
    V[2].Diffuse = Diffuse;
    V[2].U = InvU * U2;
    V[2].V = InvV * V2;
    V[3].Position = FVector(X1, Y2, Z);
    V[3].Diffuse = Diffuse;
    V[3].U = InvU * U1;
    V[3].V = InvV * V2;
    NumPrimitives++;
}

// whether the material is of the class, or is a modifier chain whose last material is
static UBOOL IsOrModifies(UMaterial* M, UClass* Class)
{
    if (!M)
        return 0;
    if (M->IsA(Class))
        return 1;
    if (!M->IsA(UModifier::StaticClass()))
        return 0;
    UBOOL Found = 0;
    do
    {
        M = static_cast<UModifier*>(M)->Material;
        Found = M && M->IsA(Class);
    } while (M && M->IsA(UModifier::StaticClass()));
    return Found;
}

// 0x0015669c
UBOOL FCanvasUtil::CheckIfCubemap(UMaterial* InMaterial)
{
    return IsOrModifies(InMaterial, UDynamicCubemap::StaticClass()) || IsOrModifies(InMaterial, UCubemap::StaticClass());
}

// 0x00155e44
INT FCanvasUtil::GetStride()
{
    return bCubemap ? sizeof(FCanvasCubeVertex) : sizeof(FCanvasVertex);
}

// 0x001563c6
INT FCanvasUtil::GetSize()
{
    if (bCubemap)
        return CubeVertices.Num() * sizeof(FCanvasCubeVertex);
    return Vertices.Num() * sizeof(FCanvasVertex);
}

// 0x00155e57
INT FCanvasUtil::GetComponents(FVertexComponent* Components)
{
    Components[0].Type = CT_Float3;
    Components[0].Function = FVF_Position;
    if (!bCubemap)
    {
        Components[1].Type = CT_Color;
        Components[1].Function = FVF_Diffuse;
        Components[2].Type = CT_Float2;
        Components[2].Function = FVF_TexCoord0;
    }
    else
    {
        Components[1].Type = CT_Float3;
        Components[1].Function = FVF_Normal;
        Components[2].Type = CT_Color;
        Components[2].Function = FVF_Diffuse;
    }
    return 3;
}

// 0x001563f2
void FCanvasUtil::GetStreamData(void* Dest)
{
    if (!bCubemap)
        memcpy(Dest, Vertices.GetData(), Vertices.Num() * sizeof(FCanvasVertex));
    else
        memcpy(Dest, CubeVertices.GetData(), CubeVertices.Num() * sizeof(FCanvasCubeVertex));
}

// 0x00156445
void FCanvasUtil::GetRawStreamData(void** Dest, INT FirstVertex)
{
    *Dest = reinterpret_cast<BYTE*>(Vertices.GetData()) + FirstVertex * sizeof(FCanvasVertex);
}
