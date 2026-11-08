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
};
