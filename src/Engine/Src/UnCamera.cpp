#include "EngineClasses.h"

FViewportRenderTarget::FViewportRenderTarget(UViewport* InViewport)
{
    Viewport = InViewport;
    CacheId = (InViewport ? static_cast<QWORD>(InViewport->GetIndex()) : 0) * 0x100 + RRT_Texture;
}

// 0x000af22f
INT FViewportRenderTarget::GetWidth()
{
    return Viewport->SizeX;
}

// 0x000af239
INT FViewportRenderTarget::GetHeight()
{
    return Viewport->SizeY;
}

// 0x000af243. 16 bit colour is TEXF_RGB16, anything else TEXF_RGBA8.
BYTE FViewportRenderTarget::GetFormat()
{
    return Viewport->ColorBytes == 2 ? 2 : 5;
}
