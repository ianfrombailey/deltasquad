// the render device that draws nothing
#include "EngineClasses.h"
#include "UnRender.h"
#include "UnRenDev.h"
#include "UnEngineGlobals.h"

// the interface half of the device, vtable 0x3cc1d8
class FNullRenderInterface : public FRenderInterface
{
public:
    explicit FNullRenderInterface(UNullRenderDevice* InDevice) : Device(InDevice) {}

    void PushState(DWORD Flags) override {}
    void PopState(DWORD Flags) override {}
    UBOOL SetRenderTarget(FRenderTarget* RenderTarget, UBOOL bOwnDepthBuffer) override { return 1; }
    void SetViewport(INT X, INT Y, INT Width, INT Height) override {}
    void Clear(UBOOL UseColor, FColor Color, UBOOL UseDepth, FLOAT Depth, UBOOL UseStencil, DWORD Stencil) override {}
    void SetCullMode(ECullMode CullMode) override {}
    void SetAmbientLight(FColor Color) override {}
    void EnableLighting(UBOOL UseDynamic, UBOOL UseStatic, UBOOL Modulate2X, FBaseTexture* Lightmap, UBOOL LightingOnly,
        const FSphere& LitSphere, INT Unknown) override {}
    void SetLight(INT LightIndex, FDynamicLight* Light, FLOAT Scale) override {}
    void SetDistanceFog(UBOOL Enable, FLOAT FogStart, FLOAT FogEnd, FColor Color) override {}
    void SetGlobalColor(FColor Color) override {}
    void SetTransform(ETransformType Type, const FMatrix& Matrix) override {}
    // 0x000418bf
    FMatrix GetTransform(ETransformType Type) const override { return FMatrix::Identity; }
    void SetMaterial(UMaterial* Material, FString* ErrorString, UMaterial** ErrorMaterial, INT* NumPasses) override {}
    void SetStencilOp(INT Test, DWORD Ref, DWORD Mask, INT FailOp, INT ZFailOp, INT PassOp, DWORD WriteMask) override {}
    void EnableStencil(UBOOL Enable) override {}
    void EnableDepth(UBOOL Enable) override {}
    void SetPrecacheMode(INT PrecacheMode) override {}
    void SetZBias(INT ZBias) override {}
    INT SetVertexStreams(EVertexShader Shader, FVertexStream** Streams, INT NumStreams) override { return 0; }
    // 0x00041b41
    INT SetDynamicStream(EVertexShader Shader, FVertexStream* Stream) override;
    INT SetIndexBuffer(FIndexBuffer* IndexBuffer, INT BaseIndex) override { return 0; }
    INT SetDynamicIndexBuffer(FIndexBuffer* IndexBuffer, INT BaseIndex) override { return 0; }
    void DrawPrimitive(EPrimitiveType PrimitiveType, INT FirstIndex, INT NumPrimitives, INT MinIndex, INT MaxIndex) override {}
    UBOOL DrawPrimitiveUP(INT NumPrimitives, INT Stride, void* Data, EPrimitiveType PrimitiveType) override { return 0; }

private:
    UNullRenderDevice* Device;
};

INT FNullRenderInterface::SetDynamicStream(EVertexShader Shader, FVertexStream* Stream)
{
    TArray<BYTE>& Data = Device->DynamicData;
    if (Data.Num() < Stream->GetSize())
    {
        Data.AddZeroed(Stream->GetSize() - Data.Num());
        GLog->Logf(TEXT("NullDrv: dynamic data size = %i"), Data.Num());
    }
    Stream->GetStreamData(Data.GetData());
    return 0;
}

// 0x00041a3a
UNullRenderDevice::UNullRenderDevice()
{
    RenderInterface = new FNullRenderInterface(this);
    RenderCaps = new FRenderCaps;
    RenderCaps->MaxSimultaneousTerrainLayers = 1;
    RenderCaps->PixelShaderVersion = 0;
    RenderCaps->HardwareTL = 0;
}

void UNullRenderDevice::Destroy()
{
    delete RenderInterface;
    RenderInterface = nullptr;
    delete RenderCaps;
    RenderCaps = nullptr;
    Super::Destroy();
}

UBOOL UNullRenderDevice::Init()
{
    DynamicData.Empty();
    DynamicData.AddZeroed(0x10000);
    return 1;
}

UBOOL UNullRenderDevice::SetRes(UViewport* Viewport, INT NewX, INT NewY, UBOOL Fullscreen, INT ColorBytes, UBOOL bSaveSize)
{
    Viewport->ResizeViewport(0x10, NewX, NewY, 1);
    return 1;
}

FRenderInterface* UNullRenderDevice::Lock(UViewport* Viewport, BYTE* HitData, INT* HitSize)
{
    return RenderInterface;
}

FRenderCaps* UNullRenderDevice::GetRenderCaps()
{
    return RenderCaps;
}

void UNullRenderDevice::TakeScreenshot(const TCHAR* Name, UViewport* Viewport, INT Width, INT Height)
{
    FMemMark Mark(GMem);
    FColor* Pixels = reinterpret_cast<FColor*>(GMem.PushBytes(Width * Height * sizeof(FColor), 16));
    ReadPixels(Viewport, Pixels);
    appCreateBitmap(Name, Width, Height, reinterpret_cast<DWORD*>(Pixels), GFileManager);
    Mark.Pop();
}
