#pragma once

#include "UnRenDev.h"

class UMaterial;
class UFont;

// at 0x0045a778 on the xbox. set when the renderer wants colours with red and blue swapped.
extern UBOOL GSwapRedBlue;

// 0x000a0cf6. a colour in the order the renderer reads it.
inline FColor RenderColor(FColor C)
{
    if (GSwapRedBlue)
        return FColor(C.R, C.G, C.B, C.A);
    return C;
}

// a vertex in canvas space
struct FCanvasVertex
{
    FVector Position;
    DWORD   Diffuse;
    FLOAT   U, V;
};

// a canvas vertex whose texture coordinates are a cubemap direction
struct FCanvasCubeVertex
{
    FVector Position;
    FVector Direction;
    DWORD   Diffuse;
};

// batches primitives in canvas space, pixel coordinates from 0 to the viewport size, and draws them through a
// render interface. 200 bytes on the xbox.
class FCanvasUtil : public FVertexStream
{
public:
    EPrimitiveType    PrimitiveType;
    UMaterial*        Material;
    INT               NumPrimitives;
    FRenderInterface* RI;
    FMatrix           ScreenToCanvas;
    FMatrix           CanvasToScreen;
    TArray<FCanvasVertex>     Vertices;
    TArray<FCanvasCubeVertex> CubeVertices;
    BYTE              bCubemap;
    FLOAT             UnknownB4;
    FLOAT             UnknownB8;
    FLOAT             UnknownBC;
    INT               UnknownC0;
    UBOOL             bCurvedSurface;

    // 0x00155ee1
    FCanvasUtil(FLOAT Width, FLOAT Height, FRenderInterface* InRI);
    // 0x0015cd83
    FCanvasUtil(FBaseTexture* RenderTarget, FRenderInterface* InRI);
    // 0x0015b559
    ~FCanvasUtil() override;

    void Flush();
    void BeginPrimitive(EPrimitiveType InType, UMaterial* InMaterial);
    void DrawTile(FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FLOAT U1, FLOAT V1, FLOAT U2, FLOAT V2, FLOAT Z, UMaterial* InMaterial,
        FColor Color);

    static UBOOL CheckIfCubemap(UMaterial* InMaterial);

    // FVertexStream interface
    INT GetStride() override;
    INT GetSize() override;
    INT GetComponents(FVertexComponent* Components) override;
    void GetStreamData(void* Dest) override;
    void GetRawStreamData(void** Dest, INT FirstVertex) override;
};
