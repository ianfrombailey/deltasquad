#include "EngineClasses.h"
#include "UnEngineGlobals.h"
#include "UnRender.h"
#include "UnRenderUtil.h"

// 0x00034a85
void UCameraOverlay::PostRender(UViewport* Viewport, FRenderInterface* RI)
{
    if (!OverlayMaterial)
        return;

    FColor Color = OverlayColor;
    Color.A = static_cast<BYTE>(static_cast<INT>(OverlayColor.A * Alpha));
    const FLOAT V2 = static_cast<FLOAT>(OverlayMaterial->MaterialVSize());
    const FLOAT U2 = static_cast<FLOAT>(OverlayMaterial->MaterialUSize());
    FCanvasUtil Canvas(&Viewport->RenderTarget, RI);
    Canvas.DrawTile(0.f, 0.f, static_cast<FLOAT>(Viewport->SizeX), static_cast<FLOAT>(Viewport->SizeY),
        0.f, 0.f, U2, V2, 0.f, OverlayMaterial, Color);
}

// 0x0003472e
void UMotionBlur::Destroy()
{
    Super::Destroy();
    for (INT i = 0; i < 2; i++)
    {
        delete RenderTargets[i];
        RenderTargets[i] = nullptr;
    }
}

// 0x0003480c
static UBOOL IsRendMap8(UViewport* Viewport)
{
    return Viewport->Actor && Viewport->Actor->RendMap == 8;
}

// 0x00034964. the final PushState has no PopState here; PostRender pops it.
void UMotionBlur::PreRender(UViewport* Viewport, FRenderInterface* RI)
{
    const INT TargetSize = 512;
    for (INT i = 0; i < 2; i++)
    {
        UBOOL bClear = 0;
        if (!RenderTargets[i])
        {
            RenderTargets[i] = new FAuxRenderTarget(TargetSize, TargetSize, 5, 1, 0);
            bClear = 1;
        }
        else if (RenderTargets[i]->Width != TargetSize || RenderTargets[i]->Height != TargetSize)
        {
            RenderTargets[i]->Width = TargetSize;
            RenderTargets[i]->Height = TargetSize;
            RenderTargets[i]->Revision++;
            bClear = 1;
        }
        if (bClear)
        {
            RI->PushState(0x8000000e);
            RI->SetRenderTarget(RenderTargets[i], 1);
            RI->Clear(1, FColor(0, 0, 0, 255), 1, 1.f, 1, 0);
            RI->PopState(0);
        }
    }

    RI->PushState(0x8000000e);
    RI->SetRenderTarget(RenderTargets[0], 1);
    RI->SetViewport(0, 0, TargetSize, TargetSize);
    RI->Clear(1, FColor(0, 0, 0, 255), 1, 1.f, 1, IsRendMap8(Viewport) ? 0xfffffff0 : 0xffffffff);
}

// 0x00034c0e
void UMotionBlur::PostRender(UViewport* Viewport, FRenderInterface* RI)
{
    static UProxyBitmapMaterial* FrontProxy = nullptr;
    static UVertexColor* VertexColor = nullptr;
    static UShader* BlurShader = nullptr;
    static UProxyBitmapMaterial* BackProxy = nullptr;

    if (!FrontProxy)
    {
        FrontProxy = static_cast<UProxyBitmapMaterial*>(UObject::StaticConstructObject(UProxyBitmapMaterial::StaticClass()));
        GGlobalTempObjects->AddGlobalObject(reinterpret_cast<UObject**>(&FrontProxy));
        FrontProxy->SetTextureInterface(RenderTargets[0]);
    }
    if (!VertexColor)
    {
        VertexColor = static_cast<UVertexColor*>(UObject::StaticConstructObject(UVertexColor::StaticClass()));
        GGlobalTempObjects->AddGlobalObject(reinterpret_cast<UObject**>(&VertexColor));
    }
    if (!BlurShader)
    {
        BlurShader = static_cast<UShader*>(UObject::StaticConstructObject(UShader::StaticClass()));
        GGlobalTempObjects->AddGlobalObject(reinterpret_cast<UObject**>(&BlurShader));
        BlurShader->Diffuse = FrontProxy;
        BlurShader->Opacity = VertexColor;
    }

    RI->SetRenderTarget(RenderTargets[1], 1);
    RI->SetViewport(0, 0, 512, 512);

    const FLOAT Time = Viewport->Actor->Level->TimeSeconds;
    FLOAT Blend = (1.f - (Time - LastFrameTime) * 10.f) * Alpha;
    if (0.f > Blend)
        Blend = 0.f;
    else if (!(1.f > Blend))
        Blend = 1.f;

    {
        const BYTE TileAlpha = static_cast<BYTE>(static_cast<INT>(BlurAlpha * Blend + (1.f - Blend) * 255.f));
        FCanvasUtil Canvas(&Viewport->RenderTarget, RI);
        Canvas.DrawTile(0.f, 0.f, static_cast<FLOAT>(Viewport->SizeX), static_cast<FLOAT>(Viewport->SizeY),
            0.f, 0.f, 512.f, 512.f, 0.f, BlurShader, FColor(255, 255, 255, TileAlpha));
    }

    RI->PopState(0);

    if (!BackProxy)
    {
        BackProxy = static_cast<UProxyBitmapMaterial*>(UObject::StaticConstructObject(UProxyBitmapMaterial::StaticClass()));
        GGlobalTempObjects->AddGlobalObject(reinterpret_cast<UObject**>(&BackProxy));
        BackProxy->SetTextureInterface(RenderTargets[1]);
    }

    {
        FCanvasUtil Canvas(&Viewport->RenderTarget, RI);
        Canvas.DrawTile(0.f, 0.f, static_cast<FLOAT>(Viewport->SizeX), static_cast<FLOAT>(Viewport->SizeY),
            0.f, 0.f, 512.f, 512.f, 1.f, BackProxy, FColor(255, 255, 255, 255));
    }

    LastFrameTime = Viewport->Actor->Level->TimeSeconds;
}
