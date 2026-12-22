// the seam between the renderer and whatever turns a jittered frame into a finished picture: the built in temporal AA now, FSR 4 and
// DLSS / DLAA later. a backend (Vulkan, D3D11) implements IUpscaler once for each of them and the frame loop only talks to this.
//
// what the frame loop does with it, in order:
//   BeginFrame   Jitter(): where to shift this frame's world draws, in pixels of the render size (jitter free vectors are kept apart)
//   SceneDone    Dispatch(): the world is in the image, before the hud goes over it. the result replaces the game's image.
//
// the images are the backend's own (a VkImage wrapper, a D3D11 view), passed as opaque pointers a backend casts back.
#pragma once

#include <cmath>

namespace port::gfx
{

struct UpscalerFrame
{
    void* Color = nullptr;       // the world's colour, jittered, at the render size
    void* Depth = nullptr;       // a copy of the world's depth (device depth, 0..1) at the render size
    void* Velocity = nullptr;    // rg: previous minus current in uv (y down), jitter free; b: reactive mask; a: 1 where a draw wrote a vector. null: none this frame
    int RenderW = 0, RenderH = 0;   // the size the world was drawn at
    int OutputW = 0, OutputH = 0;   // the size of the picture the upscaler makes (the same as the render size until the world is drawn smaller)
    float JitterX = 0.f, JitterY = 0.f; // this frame's shift in pixels of the render size, as given out by Jitter()
    float Exposure = 1.f;        // what multiplies the image to get its display brightness; 1 for a fixed exposure
    float FrameSeconds = 1.f / 60.f;
    float NearPlane = 1.f, FarPlane = 65536.f;
    float VerticalFov = 1.2217305f;  // radians
    bool Reset = false;          // the history is not to be used: a cut, a new level, a mode change
    bool Hdr = false;            // the image holds values above one
};

// what Jitter() and JitterPhases() give for the common case: a Halton (2, 3) sequence centred on the pixel
inline float HaltonValue(int Index, int Base)
{
    float F = 1.f, R = 0.f;
    while (Index > 0)
    {
        F /= static_cast<float>(Base);
        R += F * static_cast<float>(Index % Base);
        Index /= Base;
    }
    return R;
}

// the number of jitter positions FSR asks for: eight at the render size, more the further it is stretched
inline int FsrJitterPhases(int RenderW, int OutputW)
{
    if (RenderW <= 0 || OutputW <= 0)
        return 8;
    const float Ratio = static_cast<float>(OutputW) / static_cast<float>(RenderW);
    return static_cast<int>(std::ceil(8.f * Ratio * Ratio));
}

class IUpscaler
{
public:
    virtual ~IUpscaler() {}

    virtual const char* Name() const = 0;

    // whether it can run now: its shaders or its library are there. a frame loop falls back to no upscaling when not
    virtual bool Usable() = 0;

    // whether the world should be drawn with a different jitter each frame, and the vectors and depth made for it
    virtual bool WantsJitter() const { return true; }

    // the length of the jitter sequence for this size ratio, and position Index (1 based, wraps) of it
    virtual int JitterPhases(int RenderW, int OutputW) const
    {
        (void)RenderW;
        (void)OutputW;
        return 8;
    }
    virtual void Jitter(int Index, int RenderW, int OutputW, float& X, float& Y) const
    {
        (void)RenderW;
        (void)OutputW;
        X = HaltonValue(Index, 2) - 0.5f;
        Y = HaltonValue(Index, 3) - 0.5f;
    }

    // whether Dispatch reads the vectors' blue channel as a reactive mask, so a backend knows blended draws matter
    virtual bool UsesReactiveMask() const { return false; }

    // makes the picture. the backend's image holding it (to be copied back over the game's image), or null when it did not run
    virtual void* Dispatch(const UpscalerFrame& Frame) = 0;

    // the size of the images it keeps changed, or the device is going away
    virtual void Release() {}
};

}
