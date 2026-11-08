#pragma once

#include "Core.h"

// a movie the platform plays. the first virtuals in the xbox order, which is the pc's; the rest are not used yet.
class FMovie
{
public:
    virtual ~FMovie() {}
    virtual UBOOL Play(UBOOL LoopMovie) = 0;
    virtual void Pause(UBOOL bPause) = 0;
    virtual UBOOL IsPaused() = 0;
    virtual void StopNow() = 0;
    virtual void StopAtEnd() = 0;
    virtual UBOOL IsPlaying() = 0;
    virtual INT GetWidth() = 0;
    virtual INT GetHeight() = 0;
    // slot 0x24. decodes the current frame.
    virtual void PreRender(void* RenderTarget, INT PosX, INT PosY) = 0;
    // slot 0x28. writes the current frame as 32 bit pixels.
    virtual void RenderToRGBAArray(BYTE* Pixels) = 0;
    // 0x000c81b9, slot 0x30. fills the texture's first mip.
    virtual void RenderToTexture(class UTexture* Texture);
    // slot 0x34
    virtual void Serialize(FArchive& Ar) {}
};
