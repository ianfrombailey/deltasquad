#pragma once

#include "UnRenderResource.h"

class UViewport;

// a render target that stands for a viewport's back buffer and reports its size. xbox vtable 0x003d64d0.
class FViewportRenderTarget : public FRenderTarget
{
public:
    UViewport* Viewport;

    // 0x000af6df
    explicit FViewportRenderTarget(UViewport* InViewport);

    // FBaseTexture interface
    INT GetWidth() override;
    INT GetHeight() override;
    INT GetFirstMip() override { return 0; }
    INT GetNumMips() override { return 1; }
    BYTE GetFormat() override;
    BYTE GetUClamp() override { return 0; }
    BYTE GetVClamp() override { return 0; }
};
