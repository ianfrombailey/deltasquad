// the vitaGL backend itself, called by the render thread (VitaGfxThread.cpp). the New and query functions only touch
// memory and run on the game thread; everything else makes gl calls and runs on the render thread.
#pragma once

#include <cstddef>
#include "PortGfx.h"

namespace port::gfx::vgl {

void Open(int width, int height);
// whether the display waits for vblank before showing a frame; only sets a flag the display callback reads
void SetVSync(bool vsync);
// depthMode: -1 leaves the frame's first screen scene to load and store depth and stencil, otherwise bit 0 load, bit 1 store
void BeginFrame(int depthMode = -1);
void SetViewport(int x, int y, int width, int height);
void Clear(bool color, float r, float g, float b, float a, bool depth, float z, bool stencil, unsigned stencilValue);

// game thread: the handle; render thread: its gl object
void* NewTexture(Format format, int mips, bool cube);
void InitTexture(void* texture);
// the bytes an upload of this size reads from its data
size_t UploadBytes(void* texture, int width, int height, int bytesPerRow);
void UploadTexture(void* texture, int mip, int width, int height, const void* data, int bytesPerRow);
void UploadCubeFace(void* texture, int face, int size, const void* data, int bytesPerRow);
void DestroyTexture(void* texture);

void* NewBuffer(int bytes);
void InitBuffer(void* buffer, const void* data);
int BufferBytes(void* buffer);
// true the first time it is asked for a buffer: the game thread then decides on a 16 bit twin
bool TakeNarrowCheck(void* buffer);
void InitNarrow(void* buffer, const uint16_t* indices, int count);
void DestroyBuffer(void* buffer);

// builds the next listed program ahead of its first draw, while the render thread has nothing to replay
bool PrebuildPending();
// game thread: the dynamic render scale from how long a shown frame's end waited (VitaGfx.cpp)
void UpdateDynamicScale(unsigned long long WaitedUs);
// the scale the screen sized targets are stored at now
float CurrentScale();
void PrebuildOne();
void* NewRenderTarget();
void InitRenderTarget(void* target, int width, int height);
void ResizeRenderTarget(void* target, int width, int height);
void DestroyRenderTarget(void* target);
// depthMode as BeginFrame's, for the scene this bind begins
void SetRenderTarget(void* target, int depthMode = -1);
// a target's size as made so far (false when it has none yet); null is the screen
bool TargetSize(void* target, int& width, int& height);
// whether scenes may skip loading and storing depth and stencil (not with frame generation, a timed frame or the
// ux0:data/deltasquad/depthkeep file)
bool DepthModesAllowed();
void* RenderTargetColor(void* target);
// times the frame about to replay when one is due (every 10 s); called before its first command
void StartTimedFrame();

// compiles and links; the render thread must be idle while another thread calls it
void* CreateHwProgram(const char* vertexText, const char* pixelText, const char* macros, unsigned cubeStages, unsigned colorInputs);
int HwProgramInputCount(void* program);
// the vertex constants a hardware program reads (the highest plus one)
int HwConstCount(void* program);
// the row width DrawHw draws a program's inputs at, given rows this wide
int HwRowWidth(void* program, int given);
void DrawHw(const HwDrawState& state, Prim prim, const float* inputs, int vertexCount, int inputsPerVertex, const uint32_t* indices, int indexCount,
    void* keptInputs, void* keptIndices16);
void DrawHwStreams(const HwDrawState& state, Prim prim, const Stream* streams, int numStreams, const HwInput* inputs, int numInputs,
    int firstVertex, int vertexCount, const uint32_t* indices, int indexCount, void* keptIndices16);

void Draw(const DrawState& state, const Geometry& geometry);
void EndFrame(bool show);
// frame generation (VitaGfx.cpp). game thread: a recorded scene's camera (row vector matrices) and when it was
// recorded. render thread: what is drawn from OverlayBegin on is kept in place by generated frames; SceneDone puts the
// captured scene on the screen for the overlay (true when generated frames can warp it and replay that overlay).
// a generated frame is due when the screen has shown one frame long enough: BeginGenFrame draws the warped capture,
// the overlay's draws replay, EndGenFrame shows it and puts back the replay it interrupted.
void PublishCamera(const float* WorldToCamera, const float* CameraToScreen, unsigned long long Time);
void OverlayBegin(bool depthCleared);
bool SceneDone(const float* Matrices, unsigned long long Recorded);
bool GenDue(unsigned long long Now);
// when the next generated frame is due (0: none)
unsigned long long GenDueAt();
bool BeginGenFrame();
void EndGenFrame(unsigned long long StartUs);
void SetFrameInterpolation(bool on);
// frees now what vitaGL holds for later deletion (waits for the gpu)
void ReleaseFreed();

}
