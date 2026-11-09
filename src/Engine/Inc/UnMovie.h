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

// the decoder state behind a .roq movie
struct FRoQData;

// a movie in the RoQ format, decoded in software. the render device creates these.
class FRoQMovie : public FMovie
{
public:
    // 0x000c887e
    FRoQMovie(const FString& Filename, INT InFrameRate);
    // 0x000c7da4
    ~FRoQMovie() override;
    // 0x000c7dc7
    UBOOL Play(UBOOL LoopMovie) override;
    // 0x000c7e2e
    void Pause(UBOOL bPause) override;
    UBOOL IsPaused() override { return bPaused; }
    // 0x000c7e68
    void StopNow() override { bPlaying = 0; }
    // 0x000c7e6d
    void StopAtEnd() override { bStopAtEnd = 1; }
    UBOOL IsPlaying() override { return bPlaying; }
    // 0x000c7e75
    INT GetWidth() override;
    // 0x000c7e86
    INT GetHeight() override;
    // 0x000c7e97
    void PreRender(void* RenderTarget, INT PosX, INT PosY) override;
    // 0x000c7f17
    void RenderToRGBAArray(BYTE* Pixels) override;

private:
    UBOOL     bPlaying = 0;
    FRoQData* RoQ = nullptr;
    INT       FrameRate = 0;
    UBOOL     bStopAtEnd = 0;
    UBOOL     bPaused = 0;
    DOUBLE    StartTime = 0.0;
    DOUBLE    PauseTime = 0.0;
};
