// the windows graphics backend: Direct3D 11 behind PortGfx.h. it mirrors Mac/MetalGfx.mm, and the HLSL is in
// D3D11Shaders.h. the game draws into an image of its own size; at the end of a frame the image is scaled into the window
// with black bars, as the mac's layer does. SDL makes the window; its events are served by WinApp.cpp's thread.
// this file must not include Core.h: windows.h, which d3d11.h pulls in, clashes with the engine's names.
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <SDL_syswm.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi1_2.h>
#include <dxgi1_6.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include "D3D11Shaders.h"
#include "D3D11PostShaders.h"
#include "HardwareShaderHlsl.h"
// windows.h has a function called DrawState and renames it DrawStateA. the engine's DrawState (PortGfx.h) must keep its own
// name, or Draw is built under a name the rest of the engine does not look for.
#ifdef DrawState
#undef DrawState
#endif
#include "PortGfx.h"
#include "PortUpscaler.h"
#include "WinHost.h"

namespace port::gfx::d3d11 {
namespace {

template <class T>
void SafeRelease(T*& Object)
{
    if (Object)
    {
        Object->Release();
        Object = nullptr;
    }
}

// errors go to the console and to d3d11.log, since a console window may close with the game
void LogError(const char* Format, ...)
{
    char Text[4096];
    va_list Args;
    va_start(Args, Format);
    vsnprintf(Text, sizeof(Text), Format, Args);
    va_end(Args);
    fputs(Text, stderr);
    fflush(stderr);
    if (FILE* File = fopen("d3d11.log", "ab"))
    {
        fputs(Text, File);
        fclose(File);
    }
}

// ---- uniforms, as the shader's cbuffers lay them out ----

struct WorkUniforms { float L2W[16]; float L2C[16]; float C2W[16]; float Eye[4]; float GlobalColor[4]; float Ambient[4]; int Flags0[4]; int Flags1[4]; int Flags2[4]; int Flags3[4];
    float Terrain[8]; float Proj[24]; float Gen[64]; float EnvUV[8]; float Lights[80 * 4]; };
struct AttribDesc { int Type; int Stream; int Offset; int Stride; };
struct VertexUniforms { float Matrix[16]; float Tint[4]; float UVU[4]; float UVV[4]; float BU[4]; float BV[4]; float MU[4]; float MV[4]; float EU[4]; float EV[4]; float EMU[4]; float EMV[4]; float CMU[4]; float CMV[4]; float DU[4]; float DV[4]; float OU[4]; float OV[4]; float BMU[4]; float BMV[4]; float SMU[4]; float SMV[4];
    float VelCur[16]; float VelPrev[16]; // the motion vectors' matrices: local to clip now and in the frame before, without the jitter
    float VelParam[4]; }; // x: the draw is blended, so it writes the reactive mask
struct FragmentUniforms { float AlphaRef; int HasTexture; int HasLightmap; int Modulate2X; int CombineOp; int AlphaOp; int InvertMask; int HasMask; float CombineScale;
    float FogStart; float FogEnd; int UseFog; float FogColor[4]; int HasEmissive; int HasEmissiveMask; int HasCube; int HasCubeMask; int ProjFB; int ProjBase; int HasGradient; int HasBase; int HasEnv; int TerrainWeight; int HasDetail; int HasOpacity; int IgnoreTexAlpha; int MaskSource; float MaskConstant; int ParticleMode;
    int HasDEnv; int DEnvCube; int DEnvOp; int HasBump; float BumpScale; int BumpLuma; float LumaScale; float LumaOffset;
    int HasSEnv; int SEnvCube; int SOp; float SBumpScale; float SLumaScale; float SLumaOffset; int HasSMask; int SMaskFromBase; int HasEmissiveColor; float EmissiveR; float EmissiveG; float EmissiveB; int MaskEmission; };
constexpr UINT FragmentUniformBytes = (sizeof(FragmentUniforms) + 15) & ~15u;

// the post passes' cbuffer (PostParams in D3D11PostShaders.h)
struct PostConstants { float Size[4]; float P0[4]; float P1[4]; float InvViewProj[16]; float PrevViewProj[16]; };
static_assert(sizeof(PostConstants) % 16 == 0, "constant buffers come in whole registers");

// the shader wants a coordinate's u and v rows of the three by two matrix
void SplitUV(const float UV[6], float U[4], float V[4])
{
    U[0] = UV[0]; U[1] = UV[2]; U[2] = UV[4]; U[3] = 0.f;
    V[0] = UV[1]; V[1] = UV[3]; V[2] = UV[5]; V[3] = 0.f;
}

// ---- objects the game holds as handles ----

struct FTexture
{
    ID3D11Texture2D* Texture = nullptr;
    ID3D11ShaderResourceView* View = nullptr;
    int Mips = 1;
    // how many texels make a pixel of the size the engine knows this texture by (supersampled images are larger)
    float ScaleX = 1.f, ScaleY = 1.f;
};

// a kept buffer of vertices or indices; the shader reads it as 32 bit words
struct FBuffer
{
    ID3D11Buffer* Buffer = nullptr;
    ID3D11ShaderResourceView* View = nullptr;
};

struct FTarget
{
    FTexture Color;
    ID3D11RenderTargetView* ColorView = nullptr;
    ID3D11DepthStencilView* DepthView = nullptr;
    int Width = 0, Height = 0;
};

// memory the draws of a frame append to, so a draw's own vertices need no buffer of their own
struct FRing
{
    ID3D11Buffer* Buffer = nullptr;
    ID3D11ShaderResourceView* View = nullptr;
    UINT Size = 0;
    UINT Position = 0;
};

// ---- state ----

ID3D11Device* GDevice;
ID3D11DeviceContext* GContext;
IDXGISwapChain1* GSwapChain;
IDXGISwapChain3* GSwapChain3; // for the colour space; null where the system lacks it
ID3D11RenderTargetView* GBackBufferView;
HWND GWindowHandle;
UINT GSwapWidth, GSwapHeight;

ID3D11VertexShader* GSceneVS;
// the scene shader again with the motion vectors' second output, made when they are first wanted
ID3D11VertexShader* GSceneVSVel;
ID3D11PixelShader* GScenePSVel;
bool GSceneVelFailed;
ID3D11PixelShader* GScenePS;
ID3D11VertexShader* GBlitVS;
ID3D11PixelShader* GBlitPS;
ID3D11BlendState* GBlendStates[static_cast<int>(Blend::Count)];
// the same with a second render target (the motion vectors): [0] writes none of it, [1] writes all of it, [2] only raises its blue (the reactive mask)
ID3D11BlendState* GBlendStatesVel[3][static_cast<int>(Blend::Count)];
ID3D11SamplerState* GSamplers[4];
ID3D11SamplerState* GBlitSampler;
ID3D11RasterizerState* GBlitRaster;
ID3D11DepthStencilState* GBlitDepth;
ID3D11BlendState* GBlitBlend;
std::map<uint32_t, ID3D11RasterizerState*> GRasterStates;
std::map<uint64_t, ID3D11DepthStencilState*> GDepthStates;
ID3D11Buffer* GVertexUniforms;
ID3D11Buffer* GWorkUniforms;
ID3D11Buffer* GAttribBuffer;
ID3D11Buffer* GFragmentUniforms;
FRing GVertexRing, GIndexRing;

// the game's image, and the depth buffer that goes with it
FTexture GImage;
ID3D11RenderTargetView* GImageView;
ID3D11Buffer* GBlitConstants;
ID3D11Texture2D* GDepthTexture;
ID3D11DepthStencilView* GDepthView;
int GTargetWidth, GTargetHeight;
bool GKeepWindowSize;      // the window keeps its size when the game's resolution changes (FSR quality modes)

FTarget* GCurrentTarget;
bool GTargetDirty = true;
int GViewportX, GViewportY, GViewportW, GViewportH;
bool GVSync = true;
// with vsync off a flip model swap chain only runs past the refresh rate when it may tear
bool GAllowTearing;
// the brightness option: the client's gamma, applied as the picture is shown (1 changes nothing)
float GGamma = 1.f;
UINT SwapFlags() { return GAllowTearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0; }
// hdr output: the setting, whether the swap chain is in hdr now, whether the display it is on has windows hdr on, and
// the numbers the image is brightened with
bool GHDRSetting;
bool GHDRActive;
bool GHDRFailed;
bool GFloatTargets;    // the game's images are 16 bit float, for hdr output
std::vector<FTarget*> GTargets;
bool GDisplayHDR;
float GPaperWhite = 203.f; // nits that diffuse white is shown at
float GPeakSetting;        // nits the brightest highlights reach; 0 for what the display reports
float GDisplayPeak = 1000.f;
ULONGLONG GDisplayPollTick;
std::atomic<bool> GFullscreen{false};
ID3D11Query* GQueries[MaxQueries];
bool GQueryIssued[MaxQueries];
int GActiveQuery = -1;

// anti-aliasing and upscaling. the passes run on the game's image: before the 2D hud is drawn when SceneDone is called, else when
// the frame is shown. temporal AA also needs the scene camera, a snapshot of the scene's depth, and the last frame's result.
enum PostShaderId { PsCopy, PsFxaa, PsSmaaEdges, PsSmaaWeights, PsSmaaBlend, PsTaa, PsEasu, PsFinal, PsDown, PsVelFix, PsVelView, PsCount };
const char* const PostEntries[PsCount] = { "CopyPS", "FxaaPS", "SmaaEdgesPS", "SmaaWeightsPS", "SmaaBlendPS", "TaaPS", "EasuPS", "FinalPS", "DownPS", "VelFixPS", "VelViewPS" };
ID3D11PixelShader* GPostShaders[PsCount];
bool GPostShaderFailed[PsCount];
ID3D11Buffer* GPostConstants;
int GAAMode;               // 0 off, 1 FXAA, 2 SMAA, 3 TAA
int GUpscaler;             // 0 bilinear, 1 FSR 1.0
float GFsrSharpness = 0.2f;
bool GSplitScreen;
bool GPostDirty = true;
// supersampling: the game's image (and the targets of its size) are made GSsaaApplied times larger in each direction, and DownPS
// brings the picture back to the game's size when it is shown. GSsaaScale is what was asked for, GSsaaApplied what the images
// were made with (they follow a frame later, as the float images do). GPhysW and GPhysH are the image's size in texels.
float GSsaaScale = 1.f;
float GSsaaApplied = 1.f;
int GPhysW, GPhysH;
FTexture GDown;            // the supersampled picture at the game's size
ID3D11RenderTargetView* GDownView;
FTexture GAAOut;           // the FXAA or SMAA result
ID3D11RenderTargetView* GAAOutView;
FTexture GEdges, GWeights; // SMAA's two working images
ID3D11RenderTargetView* GEdgesView;
ID3D11RenderTargetView* GWeightsView;
FTexture GHistory[2];      // temporal AA's last result and the one being made
ID3D11RenderTargetView* GHistoryView[2];
int GHistoryCur;           // the one holding the newest result
bool GHistoryValid;
bool GHistoryReset;        // the history was dropped since the last frame was shown (a cut, a new level): an upscaler is told so
ID3D11Texture2D* GDepthSnap;
ID3D11ShaderResourceView* GDepthSnapView;
bool GDepthSnapTaken;      // this frame's depth was copied, before the first depth clear that follows the world
FTexture GVelocity;        // what the world wrote: rg the vector, b the reactive mask, a one where a vector was written (R16G16B16A16 float, the game's size)
ID3D11RenderTargetView* GVelocityView;
FTexture GVelocityFinal;   // the same with the holes filled (VelFixPS), made once a frame when something wants it
ID3D11RenderTargetView* GVelocityFinalView;
bool GVelocityFinished;    // this frame's GVelocityFinal was tried
bool GVelocityFinalOk;     // and it holds the vectors
bool GMotionSetting;       // SetMotionVectors: keep them even without temporal AA
bool GVelocityOn;          // this frame's world draws also write them
bool GVelocityBound;       // the render targets bound now include them
FTexture GUpscaled;        // EASU's result, the size of the picture in the window
ID3D11RenderTargetView* GUpscaledView;
int GUpscaledW, GUpscaledH;
float GCamVP[16], GPrevVP[16]; // world to clip, this frame's and last frame's
bool GCamValid, GPrevCamValid;
bool GSceneResolved;       // SceneDone ran the AA this frame, and the game's image holds its result
bool GTaaResolvedFrame;    // temporal AA made this frame's history
int GJitterIndex;
float GJitterX, GJitterY;  // this frame's sub pixel shift, in pixels

constexpr int FragmentTextureSlots = 18;
constexpr int FragmentSamplerSlots = 15;

// ---- setup ----

ID3DBlob* CompileShader(const char* Source, const char* Entry, const char* Target, bool Velocity = false)
{
    ID3DBlob* Code = nullptr;
    ID3DBlob* Errors = nullptr;
    const D3D_SHADER_MACRO Macros[] = {{"VELOCITY", "1"}, {nullptr, nullptr}};
    const HRESULT Result = D3DCompile(Source, strlen(Source), Entry, Velocity ? Macros : nullptr, nullptr, Entry, Target, 0, 0, &Code, &Errors);
    if (FAILED(Result))
    {
        LogError("shader %s did not compile (0x%08x):\n%s\n", Entry, static_cast<unsigned>(Result),
            Errors ? static_cast<const char*>(Errors->GetBufferPointer()) : "no message");
        SafeRelease(Errors);
        return nullptr;
    }
    SafeRelease(Errors);
    return Code;
}

bool MakeShaders()
{
    ID3DBlob* SceneVS = CompileShader(d3d11::SceneShaderSource, "VSMain", "vs_5_0");
    ID3DBlob* ScenePS = CompileShader(d3d11::SceneShaderSource, "PSMain", "ps_5_0");
    ID3DBlob* BlitVS = CompileShader(d3d11::BlitShaderSource, "BlitVS", "vs_5_0");
    ID3DBlob* BlitPS = CompileShader(d3d11::BlitShaderSource, "BlitPS", "ps_5_0");
    bool bOk = SceneVS && ScenePS && BlitVS && BlitPS;
    if (bOk)
    {
        bOk = SUCCEEDED(GDevice->CreateVertexShader(SceneVS->GetBufferPointer(), SceneVS->GetBufferSize(), nullptr, &GSceneVS))
            && SUCCEEDED(GDevice->CreatePixelShader(ScenePS->GetBufferPointer(), ScenePS->GetBufferSize(), nullptr, &GScenePS))
            && SUCCEEDED(GDevice->CreateVertexShader(BlitVS->GetBufferPointer(), BlitVS->GetBufferSize(), nullptr, &GBlitVS))
            && SUCCEEDED(GDevice->CreatePixelShader(BlitPS->GetBufferPointer(), BlitPS->GetBufferSize(), nullptr, &GBlitPS));
    }
    SafeRelease(SceneVS);
    SafeRelease(ScenePS);
    SafeRelease(BlitVS);
    SafeRelease(BlitPS);
    return bOk;
}

// the scene shader with the motion vectors' output, made the first time they are wanted. If it does not compile the game goes on without them
bool EnsureSceneVelocityShaders()
{
    if (GSceneVSVel && GScenePSVel)
        return true;
    if (GSceneVelFailed)
        return false;
    ID3DBlob* VS = CompileShader(d3d11::SceneShaderSource, "VSMain", "vs_5_0", true);
    ID3DBlob* PS = CompileShader(d3d11::SceneShaderSource, "PSMainVel", "ps_5_0", true);
    const bool Ok = VS && PS && SUCCEEDED(GDevice->CreateVertexShader(VS->GetBufferPointer(), VS->GetBufferSize(), nullptr, &GSceneVSVel))
        && SUCCEEDED(GDevice->CreatePixelShader(PS->GetBufferPointer(), PS->GetBufferSize(), nullptr, &GScenePSVel));
    SafeRelease(VS);
    SafeRelease(PS);
    if (!Ok)
    {
        SafeRelease(GSceneVSVel);
        SafeRelease(GScenePSVel);
        GSceneVelFailed = true;
        LogError("the motion vector shaders did not compile, so there are none\n");
    }
    return Ok;
}

D3D11_BLEND AlphaFactor(D3D11_BLEND Factor)
{
    // the alpha channel's factors may not name colours
    switch (Factor)
    {
    case D3D11_BLEND_SRC_COLOR: return D3D11_BLEND_SRC_ALPHA;
    case D3D11_BLEND_INV_SRC_COLOR: return D3D11_BLEND_INV_SRC_ALPHA;
    case D3D11_BLEND_DEST_COLOR: return D3D11_BLEND_DEST_ALPHA;
    case D3D11_BLEND_INV_DEST_COLOR: return D3D11_BLEND_INV_DEST_ALPHA;
    default: return Factor;
    }
}

// Velocity: 0 for one render target; 1, 2 or 3 for two, the second (the motion vectors) with its writes off (1), all on (2), or
// only the blue channel by a max blend (3)
ID3D11BlendState* MakeBlendState(bool Enable, D3D11_BLEND Source, D3D11_BLEND Destination, int Velocity = 0)
{
    D3D11_BLEND_DESC Desc = {};
    if (Velocity)
    {
        Desc.IndependentBlendEnable = TRUE;
        D3D11_RENDER_TARGET_BLEND_DESC& Second = Desc.RenderTarget[1];
        Second.BlendEnable = FALSE;
        Second.SrcBlend = D3D11_BLEND_ONE;
        Second.DestBlend = D3D11_BLEND_ZERO;
        Second.BlendOp = D3D11_BLEND_OP_ADD;
        Second.SrcBlendAlpha = D3D11_BLEND_ONE;
        Second.DestBlendAlpha = D3D11_BLEND_ZERO;
        Second.BlendOpAlpha = D3D11_BLEND_OP_ADD;
        Second.RenderTargetWriteMask = Velocity == 2 ? D3D11_COLOR_WRITE_ENABLE_ALL : 0;
        if (Velocity == 3)
        {
            Second.BlendEnable = TRUE;
            Second.SrcBlend = Second.DestBlend = Second.SrcBlendAlpha = Second.DestBlendAlpha = D3D11_BLEND_ONE;
            Second.BlendOp = Second.BlendOpAlpha = D3D11_BLEND_OP_MAX;
            Second.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_BLUE;
        }
    }
    D3D11_RENDER_TARGET_BLEND_DESC& Target = Desc.RenderTarget[0];
    Target.BlendEnable = Enable;
    Target.SrcBlend = Source;
    Target.DestBlend = Destination;
    Target.BlendOp = D3D11_BLEND_OP_ADD;
    Target.SrcBlendAlpha = AlphaFactor(Source);
    Target.DestBlendAlpha = AlphaFactor(Destination);
    // alpha blending keeps the alpha channel as coverage (over: src + dst * (1 - src)), not squared; see VulkanGfx.cpp
    if (Source == D3D11_BLEND_SRC_ALPHA && Destination == D3D11_BLEND_INV_SRC_ALPHA)
        Target.SrcBlendAlpha = D3D11_BLEND_ONE;
    Target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    Target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    ID3D11BlendState* State = nullptr;
    if (FAILED(GDevice->CreateBlendState(&Desc, &State)))
        LogError("blend state failed\n");
    return State;
}

void MakeBlendStates()
{
    struct { bool Enable; D3D11_BLEND Source, Destination; } const Table[] = {
        { false, D3D11_BLEND_ONE, D3D11_BLEND_ZERO },                   // Opaque
        { true, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA },     // Alpha
        { true, D3D11_BLEND_ONE, D3D11_BLEND_ONE },                     // Add
        { true, D3D11_BLEND_DEST_COLOR, D3D11_BLEND_ZERO },             // Modulate
        { true, D3D11_BLEND_DEST_COLOR, D3D11_BLEND_SRC_COLOR },        // Modulate2X
        { true, D3D11_BLEND_ZERO, D3D11_BLEND_ONE },                    // Invisible
        { true, D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA },           // Premultiplied
        { true, D3D11_BLEND_ZERO, D3D11_BLEND_INV_SRC_COLOR },          // Darken
        { true, D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_COLOR },           // Screen
        { true, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_ONE },               // AlphaAdd
    };
    static_assert(sizeof(Table) / sizeof(Table[0]) == static_cast<size_t>(Blend::Count), "a blend mode lacks its factors");
    for (int i = 0; i < static_cast<int>(Blend::Count); i++)
    {
        GBlendStates[i] = MakeBlendState(Table[i].Enable, Table[i].Source, Table[i].Destination);
        GBlendStatesVel[0][i] = MakeBlendState(Table[i].Enable, Table[i].Source, Table[i].Destination, 1);
        GBlendStatesVel[1][i] = MakeBlendState(Table[i].Enable, Table[i].Source, Table[i].Destination, 2);
        GBlendStatesVel[2][i] = MakeBlendState(Table[i].Enable, Table[i].Source, Table[i].Destination, 3);
    }
    GBlitBlend = MakeBlendState(false, D3D11_BLEND_ONE, D3D11_BLEND_ZERO);
}

// anisotropic filtering of the scene's samplers (SetAnisotropy): 1 is off
int GAnisotropy = 1;

void MakeSamplers()
{
    for (int i = 0; i < 4; i++)
    {
        D3D11_SAMPLER_DESC Desc = {};
        Desc.Filter = GAnisotropy > 1 ? D3D11_FILTER_ANISOTROPIC : D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        Desc.MaxAnisotropy = static_cast<UINT>(GAnisotropy > 1 ? GAnisotropy : 1);
        Desc.AddressU = (i & 1) ? D3D11_TEXTURE_ADDRESS_CLAMP : D3D11_TEXTURE_ADDRESS_WRAP;
        Desc.AddressV = (i & 2) ? D3D11_TEXTURE_ADDRESS_CLAMP : D3D11_TEXTURE_ADDRESS_WRAP;
        Desc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        Desc.ComparisonFunc = D3D11_COMPARISON_NEVER;
        Desc.MaxLOD = D3D11_FLOAT32_MAX;
        ID3D11SamplerState* Old = GSamplers[i];
        GDevice->CreateSamplerState(&Desc, &GSamplers[i]);
        if (Old)
            Old->Release();
    }
    D3D11_SAMPLER_DESC Blit = {};
    Blit.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    Blit.AddressU = Blit.AddressV = Blit.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    Blit.ComparisonFunc = D3D11_COMPARISON_NEVER;
    Blit.MaxLOD = D3D11_FLOAT32_MAX;
    ID3D11SamplerState* OldBlit = GBlitSampler;
    GDevice->CreateSamplerState(&Blit, &GBlitSampler);
    if (OldBlit)
        OldBlit->Release();
}

ID3D11Buffer* MakeConstantBuffer(UINT Bytes)
{
    D3D11_BUFFER_DESC Desc = {};
    Desc.ByteWidth = Bytes;
    Desc.Usage = D3D11_USAGE_DYNAMIC;
    Desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    Desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    ID3D11Buffer* Buffer = nullptr;
    if (FAILED(GDevice->CreateBuffer(&Desc, nullptr, &Buffer)))
        LogError("constant buffer failed\n");
    return Buffer;
}

void MakeRing(FRing& Ring, UINT Size, UINT BindFlags)
{
    Ring.Size = Size;
    Ring.Position = 0;
    D3D11_BUFFER_DESC Desc = {};
    Desc.ByteWidth = Size;
    Desc.Usage = D3D11_USAGE_DYNAMIC;
    Desc.BindFlags = BindFlags;
    Desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(GDevice->CreateBuffer(&Desc, nullptr, &Ring.Buffer)))
    {
        LogError("ring buffer failed\n");
        return;
    }
    if (BindFlags & D3D11_BIND_SHADER_RESOURCE)
    {
        D3D11_SHADER_RESOURCE_VIEW_DESC View = {};
        View.Format = DXGI_FORMAT_R32_UINT;
        View.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
        View.Buffer.FirstElement = 0;
        View.Buffer.NumElements = Size / 4;
        GDevice->CreateShaderResourceView(Ring.Buffer, &View, &Ring.View);
    }
}

// room for Bytes in the ring, mapped. returns the offset of the room, and sets Out to its memory; the caller unmaps.
bool RingMap(FRing& Ring, UINT Bytes, UINT& Offset, uint8_t*& Out)
{
    if (!Ring.Buffer || Bytes > Ring.Size)
        return false;
    UINT Start = (Ring.Position + 15) & ~15u;
    D3D11_MAP Mode = D3D11_MAP_WRITE_NO_OVERWRITE;
    if (Start + Bytes > Ring.Size)
    {
        // the draws already recorded keep the old contents
        Start = 0;
        Mode = D3D11_MAP_WRITE_DISCARD;
    }
    D3D11_MAPPED_SUBRESOURCE Mapped;
    if (FAILED(GContext->Map(Ring.Buffer, 0, Mode, 0, &Mapped)))
        return false;
    Offset = Start;
    Out = static_cast<uint8_t*>(Mapped.pData) + Start;
    Ring.Position = Start + Bytes;
    return true;
}

void UpdateConstants(ID3D11Buffer* Buffer, const void* Data, UINT Bytes)
{
    D3D11_MAPPED_SUBRESOURCE Mapped;
    if (SUCCEEDED(GContext->Map(Buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &Mapped)))
    {
        memcpy(Mapped.pData, Data, Bytes);
        GContext->Unmap(Buffer, 0);
    }
}

// ---- the game's image ----

// what asks for an image of the game's size gets the supersampled one
void PhysicalSize(int& Width, int& Height)
{
    if (GSsaaApplied > 1.f && Width == GTargetWidth && Height == GTargetHeight)
    {
        Width = static_cast<int>(std::floor(Width * GSsaaApplied + 0.5f));
        Height = static_cast<int>(std::floor(Height * GSsaaApplied + 0.5f));
    }
}

// the largest factor the device's texture size allows
float EffectiveSsaa()
{
    const int Longest = std::max(GTargetWidth, GTargetHeight);
    return Longest > 0 ? std::max(1.f, std::min(GSsaaScale, 16384.f / static_cast<float>(Longest))) : 1.f;
}

void MakeDepth(int Width, int Height, ID3D11Texture2D*& Texture, ID3D11DepthStencilView*& View)
{
    PhysicalSize(Width, Height);
    D3D11_TEXTURE2D_DESC Desc = {};
    Desc.Width = Width;
    Desc.Height = Height;
    Desc.MipLevels = 1;
    Desc.ArraySize = 1;
    Desc.Format = DXGI_FORMAT_D32_FLOAT_S8X24_UINT;
    Desc.SampleDesc.Count = 1;
    Desc.Usage = D3D11_USAGE_DEFAULT;
    Desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    if (FAILED(GDevice->CreateTexture2D(&Desc, nullptr, &Texture)) || FAILED(GDevice->CreateDepthStencilView(Texture, nullptr, &View)))
        LogError("depth buffer %dx%d failed\n", Width, Height);
}

// a colour texture that is drawn into and read from
void MakeColorTarget(int Width, int Height, FTexture& Color, ID3D11RenderTargetView*& View)
{
    const int LogicalW = Width, LogicalH = Height;
    PhysicalSize(Width, Height);
    Color.ScaleX = LogicalW > 0 ? static_cast<float>(Width) / LogicalW : 1.f;
    Color.ScaleY = LogicalH > 0 ? static_cast<float>(Height) / LogicalH : 1.f;
    D3D11_TEXTURE2D_DESC Desc = {};
    Desc.Width = Width;
    Desc.Height = Height;
    Desc.MipLevels = 1;
    Desc.ArraySize = 1;
    Desc.Format = GFloatTargets ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_B8G8R8A8_UNORM;
    Desc.SampleDesc.Count = 1;
    Desc.Usage = D3D11_USAGE_DEFAULT;
    Desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    Color.Mips = 1;
    if (FAILED(GDevice->CreateTexture2D(&Desc, nullptr, &Color.Texture)) || FAILED(GDevice->CreateRenderTargetView(Color.Texture, nullptr, &View))
        || FAILED(GDevice->CreateShaderResourceView(Color.Texture, nullptr, &Color.View)))
        LogError("render target %dx%d failed\n", Width, Height);
}

void ReleaseTexture(FTexture& Texture)
{
    SafeRelease(Texture.View);
    SafeRelease(Texture.Texture);
}

void ReleasePostTargets();

void MakeImage(int Width, int Height)
{
    GTargetWidth = Width;
    GTargetHeight = Height;
    GSsaaApplied = EffectiveSsaa();
    GPhysW = Width;
    GPhysH = Height;
    PhysicalSize(GPhysW, GPhysH);
    // the post passes' images follow the size, and a new size has no history
    ReleasePostTargets();
    SafeRelease(GImageView);
    ReleaseTexture(GImage);
    SafeRelease(GDepthView);
    SafeRelease(GDepthTexture);
    MakeColorTarget(Width, Height, GImage, GImageView);
    MakeDepth(Width, Height, GDepthTexture, GDepthView);
    GTargetDirty = true;
}

// ---- the window ----

struct FWindowJob
{
    int Width, Height;
    bool Create;
    bool Fullscreen;
    bool SetFullscreen;
};

// the window's content becomes the largest whole multiple of the image that fits most of the screen, or smaller than
// one when even that does not fit. main thread only.
void FitWindow(SDL_Window* Window, int Width, int Height)
{
    if (SDL_GetWindowFlags(Window) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_FULLSCREEN_DESKTOP))
        return;
    SDL_Rect Usable = {0, 0, 1280, 720};
    SDL_GetDisplayUsableBounds(std::max(SDL_GetWindowDisplayIndex(Window), 0), &Usable);
    const float Room = std::min(Usable.w * 0.8f / Width, Usable.h * 0.8f / Height);
    const float Scale = Room >= 1.f ? std::floor(Room) : Room;
    SDL_SetWindowSize(Window, std::max(1, static_cast<int>(Width * Scale)), std::max(1, static_cast<int>(Height * Scale)));
    SDL_SetWindowPosition(Window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
}

void WindowJob(void* Argument)
{
    FWindowJob& Job = *static_cast<FWindowJob*>(Argument);
    if (Job.Create)
    {
        SDL_Window* Window = SDL_CreateWindow("Delta Squad", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, Job.Width, Job.Height, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN);
        if (!Window)
        {
            LogError("could not make the window: %s\n", SDL_GetError());
            return;
        }
        SDL_SetWindowMinimumSize(Window, 320, 240);
        FitWindow(Window, Job.Width, Job.Height);
        SDL_ShowWindow(Window);
        SDL_RaiseWindow(Window);
        port::win::SetWindow(Window);
        return;
    }
    SDL_Window* Window = port::win::GetWindow();
    if (!Window)
        return;
    if (Job.SetFullscreen)
    {
        SDL_SetWindowFullscreen(Window, Job.Fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
        GFullscreen = Job.Fullscreen;
    }
    else
        FitWindow(Window, Job.Width, Job.Height);
}

void MakeBackBufferView()
{
    ID3D11Texture2D* Buffer = nullptr;
    if (SUCCEEDED(GSwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&Buffer))))
    {
        GDevice->CreateRenderTargetView(Buffer, nullptr, &GBackBufferView);
        Buffer->Release();
    }
}

bool MakeSwapChain()
{
    SDL_Window* Window = port::win::GetWindow();
    SDL_SysWMinfo Info;
    SDL_VERSION(&Info.version);
    if (!Window || !SDL_GetWindowWMInfo(Window, &Info))
    {
        LogError("no window handle: %s\n", SDL_GetError());
        return false;
    }
    GWindowHandle = Info.info.win.window;

    IDXGIDevice* Dxgi = nullptr;
    IDXGIAdapter* Adapter = nullptr;
    IDXGIFactory2* Factory = nullptr;
    bool bOk = SUCCEEDED(GDevice->QueryInterface(__uuidof(IDXGIDevice), reinterpret_cast<void**>(&Dxgi)))
        && SUCCEEDED(Dxgi->GetAdapter(&Adapter))
        && SUCCEEDED(Adapter->GetParent(__uuidof(IDXGIFactory2), reinterpret_cast<void**>(&Factory)));
    if (bOk)
    {
        IDXGIFactory5* Factory5 = nullptr;
        BOOL Tearing = FALSE;
        if (SUCCEEDED(Factory->QueryInterface(__uuidof(IDXGIFactory5), reinterpret_cast<void**>(&Factory5))))
        {
            if (FAILED(Factory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &Tearing, sizeof(Tearing))))
                Tearing = FALSE;
            Factory5->Release();
        }
        GAllowTearing = Tearing != FALSE;
        RECT Client;
        GetClientRect(GWindowHandle, &Client);
        GSwapWidth = std::max<LONG>(Client.right, 1);
        GSwapHeight = std::max<LONG>(Client.bottom, 1);
        DXGI_SWAP_CHAIN_DESC1 Desc = {};
        Desc.Width = GSwapWidth;
        Desc.Height = GSwapHeight;
        Desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        Desc.SampleDesc.Count = 1;
        Desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        Desc.BufferCount = 2;
        Desc.Scaling = DXGI_SCALING_STRETCH;
        Desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        Desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
        Desc.Flags = GAllowTearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;
        bOk = SUCCEEDED(Factory->CreateSwapChainForHwnd(GDevice, GWindowHandle, &Desc, nullptr, nullptr, &GSwapChain));
        if (bOk)
        {
            Factory->MakeWindowAssociation(GWindowHandle, DXGI_MWA_NO_ALT_ENTER);
            GSwapChain->QueryInterface(__uuidof(IDXGISwapChain3), reinterpret_cast<void**>(&GSwapChain3));
        }
        else
            LogError("could not make the swap chain\n");
    }
    SafeRelease(Factory);
    SafeRelease(Adapter);
    SafeRelease(Dxgi);
    if (bOk)
        MakeBackBufferView();
    return bOk && GBackBufferView;
}

// whether windows has hdr on for the display the window is on, and how bright that display gets. the outputs come from
// a new factory each time, since an old one keeps the state it saw when it was made.
void PollDisplay()
{
    const bool WasHDR = GDisplayHDR;
    const float WasPeak = GDisplayPeak;
    struct FLogChange
    {
        bool WasHDR;
        float WasPeak;
        ~FLogChange()
        {
            if (WasHDR != GDisplayHDR || WasPeak != GDisplayPeak)
                LogError("PortHDR: display hdr %s, peak %.0f nits\n", GDisplayHDR ? "on" : "off or not found", GDisplayPeak);
        }
    } LogChange = {WasHDR, WasPeak};
    GDisplayHDR = false;
    HMONITOR Monitor = MonitorFromWindow(GWindowHandle, MONITOR_DEFAULTTONEAREST);
    IDXGIFactory1* Factory = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&Factory))))
        return;
    IDXGIAdapter* Adapter = nullptr;
    for (UINT a = 0; !GDisplayHDR && Factory->EnumAdapters(a, &Adapter) == S_OK; a++)
    {
        IDXGIOutput* Output = nullptr;
        for (UINT o = 0; Adapter->EnumOutputs(o, &Output) == S_OK; o++)
        {
            IDXGIOutput6* Output6 = nullptr;
            if (SUCCEEDED(Output->QueryInterface(__uuidof(IDXGIOutput6), reinterpret_cast<void**>(&Output6))))
            {
                DXGI_OUTPUT_DESC1 Desc = {};
                if (SUCCEEDED(Output6->GetDesc1(&Desc)) && Desc.Monitor == Monitor)
                {
                    GDisplayHDR = Desc.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;
                    if (Desc.MaxLuminance >= 200.f)
                        GDisplayPeak = Desc.MaxLuminance;
                }
                Output6->Release();
            }
            Output->Release();
            if (GDisplayHDR)
                break;
        }
        Adapter->Release();
    }
    Factory->Release();
}

// the swap chain in hdr (16 bit float, scRGB: linear, 1.0 being 80 nits) or back in the ordinary 8 bit one
void ConfigureSwapChain(bool Hdr, UINT Width, UINT Height)
{
    GContext->OMSetRenderTargets(0, nullptr, nullptr);
    SafeRelease(GBackBufferView);
    GContext->Flush(); // the old view must be gone for the buffers to change
    const DXGI_FORMAT Format = Hdr ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_B8G8R8A8_UNORM;
    if (SUCCEEDED(GSwapChain->ResizeBuffers(0, Width, Height, Format, SwapFlags()))
        && (!GSwapChain3 || SUCCEEDED(GSwapChain3->SetColorSpace1(Hdr ? DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709 : DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709))))
        GHDRActive = Hdr;
    else
    {
        LogError("hdr output could not be %s\n", Hdr ? "switched on" : "switched off");
        if (Hdr)
        {
            GHDRFailed = true;
            GSwapChain->ResizeBuffers(0, Width, Height, DXGI_FORMAT_B8G8R8A8_UNORM, SwapFlags());
        }
        else
            GHDRActive = false;
    }
    LogError("PortHDR: swap chain is %s (asked for %s)\n", GHDRActive ? "hdr" : "sdr", Hdr ? "hdr" : "sdr");
    GSwapWidth = Width;
    GSwapHeight = Height;
    MakeBackBufferView();
}

// ---- anti-aliasing and upscaling ----

bool PostShaderReady(int Id)
{
    if (GPostShaders[Id])
        return true;
    if (GPostShaderFailed[Id] || !GDevice)
        return false;
    ID3DBlob* Code = CompileShader(d3d11::PostShaderSource, PostEntries[Id], "ps_5_0");
    if (Code && SUCCEEDED(GDevice->CreatePixelShader(Code->GetBufferPointer(), Code->GetBufferSize(), nullptr, &GPostShaders[Id])))
    {
        SafeRelease(Code);
        return true;
    }
    SafeRelease(Code);
    GPostShaderFailed[Id] = true;
    LogError("PortAA: the %s pass could not be made, so that mode is off\n", PostEntries[Id]);
    return false;
}

bool MakePostTarget(int Width, int Height, DXGI_FORMAT Format, FTexture& Color, ID3D11RenderTargetView*& View)
{
    D3D11_TEXTURE2D_DESC Desc = {};
    Desc.Width = Width;
    Desc.Height = Height;
    Desc.MipLevels = 1;
    Desc.ArraySize = 1;
    Desc.Format = Format;
    Desc.SampleDesc.Count = 1;
    Desc.Usage = D3D11_USAGE_DEFAULT;
    Desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    Color.Mips = 1;
    if (FAILED(GDevice->CreateTexture2D(&Desc, nullptr, &Color.Texture)) || FAILED(GDevice->CreateRenderTargetView(Color.Texture, nullptr, &View))
        || FAILED(GDevice->CreateShaderResourceView(Color.Texture, nullptr, &Color.View)))
    {
        LogError("PortAA: a %dx%d image could not be made\n", Width, Height);
        SafeRelease(View);
        ReleaseTexture(Color);
        return false;
    }
    return true;
}

void ReleasePostTarget(FTexture& Color, ID3D11RenderTargetView*& View)
{
    SafeRelease(View);
    ReleaseTexture(Color);
}

void ReleasePostTargets()
{
    ReleasePostTarget(GAAOut, GAAOutView);
    ReleasePostTarget(GEdges, GEdgesView);
    ReleasePostTarget(GWeights, GWeightsView);
    for (int i = 0; i < 2; i++)
        ReleasePostTarget(GHistory[i], GHistoryView[i]);
    ReleasePostTarget(GUpscaled, GUpscaledView);
    ReleasePostTarget(GDown, GDownView);
    ReleasePostTarget(GVelocity, GVelocityView);
    ReleasePostTarget(GVelocityFinal, GVelocityFinalView);
    GVelocityFinished = GVelocityFinalOk = false;
    SafeRelease(GDepthSnapView);
    SafeRelease(GDepthSnap);
    GUpscaledW = GUpscaledH = 0;
    GHistoryValid = false;
    GPrevCamValid = false;
    GDepthSnapTaken = false;
}

bool EnsureSpatialTargets(bool NeedSmaa)
{
    if (!GAAOut.Texture && !MakePostTarget(GPhysW, GPhysH, DXGI_FORMAT_R16G16B16A16_FLOAT, GAAOut, GAAOutView))
        return false;
    if (NeedSmaa)
    {
        if (!GEdges.Texture && !MakePostTarget(GPhysW, GPhysH, DXGI_FORMAT_R8G8_UNORM, GEdges, GEdgesView))
            return false;
        if (!GWeights.Texture && !MakePostTarget(GPhysW, GPhysH, DXGI_FORMAT_R8G8B8A8_UNORM, GWeights, GWeightsView))
            return false;
    }
    return true;
}

bool EnsureDepthSnapTarget();

bool EnsureTemporalTargets()
{
    for (int i = 0; i < 2; i++)
    {
        if (!GHistory[i].Texture && !MakePostTarget(GPhysW, GPhysH, DXGI_FORMAT_R16G16B16A16_FLOAT, GHistory[i], GHistoryView[i]))
            return false;
    }
    return EnsureDepthSnapTarget();
}

bool EnsureDepthSnapTarget()
{
    if (!GDepthSnap)
    {
        // a typeless copy of the scene's depth, which the resolve reads
        D3D11_TEXTURE2D_DESC Desc = {};
        Desc.Width = GPhysW;
        Desc.Height = GPhysH;
        Desc.MipLevels = 1;
        Desc.ArraySize = 1;
        Desc.Format = DXGI_FORMAT_R32G8X24_TYPELESS;
        Desc.SampleDesc.Count = 1;
        Desc.Usage = D3D11_USAGE_DEFAULT;
        Desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SHADER_RESOURCE_VIEW_DESC View = {};
        View.Format = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;
        View.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        View.Texture2D.MipLevels = 1;
        if (FAILED(GDevice->CreateTexture2D(&Desc, nullptr, &GDepthSnap)) || FAILED(GDevice->CreateShaderResourceView(GDepthSnap, &View, &GDepthSnapView)))
        {
            LogError("PortAA: the depth copy could not be made\n");
            SafeRelease(GDepthSnapView);
            SafeRelease(GDepthSnap);
            return false;
        }
    }
    return true;
}

// the temporal mode needs its shader and a single view
bool TemporalActive()
{
    return GAAMode == 3 && !GSplitScreen && !GPostShaderFailed[PsTaa] && !GPostShaderFailed[PsCopy];
}

// whether a draw goes to an image of the game's size, the only ones that are jittered and give the camera
bool FrameSizedTarget()
{
    return !GCurrentTarget || (GCurrentTarget->Width == GTargetWidth && GCurrentTarget->Height == GTargetHeight);
}

// how many texels a pixel of the engine's viewport is in the current target (the supersampled targets are larger)
float TexelsPerPixelX() { return FrameSizedTarget() && GTargetWidth > 0 ? static_cast<float>(GPhysW) / GTargetWidth : 1.f; }
float TexelsPerPixelY() { return FrameSizedTarget() && GTargetHeight > 0 ? static_cast<float>(GPhysH) / GTargetHeight : 1.f; }

// DELTASQUAD_GFX_LOG=1: writes the size of the image, the target drawn to and the viewport whenever they change, for hunting size mismatches
void LogDrawSize(const char* Where, float ScaleX, float ScaleY, float ViewW, float ViewH)
{
    static int Enabled = -1;
    if (Enabled < 0)
        Enabled = getenv("DELTASQUAD_GFX_LOG") ? 1 : 0;
    if (!Enabled)
        return;
    static long long LastSig = 0;
    const long long Sig = (static_cast<long long>(GCurrentTarget ? GCurrentTarget->Width : -1) * 73856093LL) ^ (static_cast<long long>(GCurrentTarget ? GCurrentTarget->Height : -1) * 19349663LL)
        ^ (static_cast<long long>(GViewportW) * 83492791LL) ^ (static_cast<long long>(GViewportH) * 2654435761LL) ^ (static_cast<long long>(GViewportX + 7 * GViewportY) * 40503LL)
        ^ (static_cast<long long>(ScaleX * 1000.f) * 97LL) ^ (static_cast<long long>(GPhysW) * 31LL) ^ (Where[0] * 131071LL);
    if (Sig == LastSig)
        return;
    LastSig = Sig;
    LogError("GfxLog %s: image %dx%d phys %dx%d ssaa %.2f | target %s %dx%d framesized %d | viewport %d,%d %dx%d | scale %.3f,%.3f -> %.0fx%.0f\n", Where, GTargetWidth, GTargetHeight, GPhysW, GPhysH,
        GSsaaApplied, GCurrentTarget ? "custom" : "image", GCurrentTarget ? GCurrentTarget->Width : GTargetWidth, GCurrentTarget ? GCurrentTarget->Height : GTargetHeight,
        FrameSizedTarget() ? 1 : 0, GViewportX, GViewportY, GViewportW, GViewportH, ScaleX, ScaleY, ViewW, ViewH);
}

// compiles what the chosen modes use, at the start of a frame so the first frame in a mode does not stall mid way
void PreparePost()
{
    GPostDirty = false;
    if (GSsaaScale > 1.f)
        PostShaderReady(PsDown);
    if (GAAMode == 0 && GUpscaler == 0)
        return;
    PostShaderReady(PsCopy);
    switch (GAAMode)
    {
    case 1: PostShaderReady(PsFxaa); break;
    case 2: PostShaderReady(PsSmaaEdges); PostShaderReady(PsSmaaWeights); PostShaderReady(PsSmaaBlend); break;
    case 3: PostShaderReady(PsTaa); break;
    default: break;
    }
    if (GUpscaler == 1)
    {
        PostShaderReady(PsEasu);
        PostShaderReady(PsFinal);
    }
}

// a 4x4 inverse, by Gauss Jordan. false for a matrix with none.
bool InvertMatrix(const float In[16], float Out[16])
{
    double A[4][8];
    for (int r = 0; r < 4; r++)
    {
        for (int c = 0; c < 4; c++)
        {
            A[r][c] = In[r * 4 + c];
            A[r][4 + c] = r == c ? 1.0 : 0.0;
        }
    }
    for (int c = 0; c < 4; c++)
    {
        int Pivot = c;
        for (int r = c + 1; r < 4; r++)
        {
            if (std::fabs(A[r][c]) > std::fabs(A[Pivot][c]))
                Pivot = r;
        }
        if (std::fabs(A[Pivot][c]) < 1e-20)
            return false;
        if (Pivot != c)
        {
            for (int k = 0; k < 8; k++)
                std::swap(A[c][k], A[Pivot][k]);
        }
        const double Scale = 1.0 / A[c][c];
        for (int k = 0; k < 8; k++)
            A[c][k] *= Scale;
        for (int r = 0; r < 4; r++)
        {
            if (r == c)
                continue;
            const double Factor = A[r][c];
            if (Factor == 0.0)
                continue;
            for (int k = 0; k < 8; k++)
                A[r][k] -= Factor * A[c][k];
        }
    }
    for (int r = 0; r < 4; r++)
    {
        for (int c = 0; c < 4; c++)
            Out[r * 4 + c] = static_cast<float>(A[r][4 + c]);
    }
    return true;
}

// one fullscreen pass of the post shaders into Target, which is Width by Height
void PostPass(int Shader, ID3D11RenderTargetView* Target, int Width, int Height, ID3D11ShaderResourceView* S0, ID3D11ShaderResourceView* S1,
    ID3D11ShaderResourceView* S2, ID3D11ShaderResourceView* S3, const PostConstants& Constants)
{
    GContext->OMSetRenderTargets(1, &Target, nullptr);
    const D3D11_VIEWPORT Viewport = {0.f, 0.f, static_cast<float>(Width), static_cast<float>(Height), 0.f, 1.f};
    GContext->RSSetViewports(1, &Viewport);
    GContext->RSSetState(GBlitRaster);
    GContext->OMSetDepthStencilState(GBlitDepth, 0);
    GContext->OMSetBlendState(GBlitBlend, nullptr, 0xffffffff);
    GContext->IASetInputLayout(nullptr);
    GContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    GContext->VSSetShader(GBlitVS, nullptr, 0);
    GContext->PSSetShader(GPostShaders[Shader], nullptr, 0);
    UpdateConstants(GPostConstants, &Constants, sizeof(Constants));
    GContext->PSSetConstantBuffers(0, 1, &GPostConstants);
    ID3D11ShaderResourceView* Views[4] = {S0, S1, S2, S3};
    GContext->PSSetShaderResources(0, 4, Views);
    GContext->PSSetSamplers(0, 1, &GBlitSampler);
    GContext->Draw(3, 0);
    ID3D11ShaderResourceView* None[4] = {};
    GContext->PSSetShaderResources(0, 4, None);
    GTargetDirty = true;
}

PostConstants SizeConstants(int Width, int Height)
{
    PostConstants C = {};
    C.Size[0] = static_cast<float>(Width);
    C.Size[1] = static_cast<float>(Height);
    C.Size[2] = 1.f / static_cast<float>(Width);
    C.Size[3] = 1.f / static_cast<float>(Height);
    return C;
}

// copies the scene's depth, which the hud's clear is about to wipe. the first depth clear after the world is drawn is the time.
void SnapshotDepth()
{
    if (GDepthSnapTaken || !GCamValid || !GDepthTexture || !EnsureDepthSnapTarget())
        return;
    GContext->CopyResource(GDepthSnap, GDepthTexture);
    GDepthSnapTaken = true;
}

// the camera of this frame becomes the one the next frame's vectors are measured against
void AdvanceCamera()
{
    memcpy(GPrevVP, GCamVP, sizeof(GPrevVP));
    GPrevCamValid = true;
}

bool DebugVelocityView()
{
    static int Wanted = -1;
    if (Wanted < 0)
    {
        const char* Text = getenv("DELTASQUAD_VELOCITY_VIEW");
        Wanted = Text && Text[0] == '1' ? 1 : 0;
    }
    return Wanted == 1;
}

// the vectors with their holes filled (the sky, blended effects: the camera's own motion, from the depth). once a frame, after the
// world is drawn and its depth copied; null when there are none this frame
ID3D11ShaderResourceView* FinishVelocity()
{
    if (GVelocityFinished)
        return GVelocityFinalOk ? GVelocityFinal.View : nullptr;
    GVelocityFinished = true;
    GVelocityFinalOk = false;
    if (!GVelocityOn || !GVelocity.View || !GCamValid || !PostShaderReady(PsVelFix))
        return nullptr;
    SnapshotDepth();
    if (!GDepthSnapTaken)
        return nullptr;
    if (!GVelocityFinal.Texture && !MakePostTarget(GPhysW, GPhysH, DXGI_FORMAT_R16G16B16A16_FLOAT, GVelocityFinal, GVelocityFinalView))
        return nullptr;
    PostConstants C = SizeConstants(GPhysW, GPhysH);
    const bool CameraOk = InvertMatrix(GCamVP, C.InvViewProj);
    memcpy(C.PrevViewProj, GPrevVP, sizeof(C.PrevViewProj));
    C.P0[1] = CameraOk && GPrevCamValid ? 1.f : 0.f;
    PostPass(PsVelFix, GVelocityFinalView, GPhysW, GPhysH, nullptr, nullptr, GVelocity.View, GDepthSnapView, C);
    GVelocityFinalOk = true;
    return GVelocityFinal.View;
}

// temporal AA: this frame (jittered) and the reprojected history make the new history. true with the result in
// GHistory[GHistoryCur].
bool TaaResolve(ID3D11ShaderResourceView* Source)
{
    if (!GCamValid || !PostShaderReady(PsTaa) || !EnsureTemporalTargets())
        return false;
    SnapshotDepth();
    if (!GDepthSnapTaken)
        return false;
    const int Prev = GHistoryCur, Next = 1 - GHistoryCur;
    PostConstants C = SizeConstants(GPhysW, GPhysH);
    const bool HaveHistory = GHistoryValid && GPrevCamValid;
    bool CameraOk = InvertMatrix(GCamVP, C.InvViewProj);
    memcpy(C.PrevViewProj, GPrevVP, sizeof(C.PrevViewProj));
    C.P0[0] = HaveHistory ? 1.f : 0.f;
    C.P0[1] = CameraOk && GPrevCamValid ? 1.f : 0.f;
    C.P0[2] = 0.93f; // how much of the history stays when nothing moves
    C.P0[3] = 0.6f;  // and at speed
    // the motion vectors, when this frame's world wrote them (what they leave at zero the shader reprojects by the depth)
    ID3D11ShaderResourceView* Velocity = FinishVelocity();
    C.P1[0] = Velocity ? 1.f : 0.f;
    PostPass(PsTaa, GHistoryView[Next], GPhysW, GPhysH, Source, GHistory[Prev].View, Velocity, GDepthSnapView, C);
    GHistoryCur = Next;
    GHistoryValid = true;
    AdvanceCamera();
    GTaaResolvedFrame = true;
    return true;
}

// the built in temporal AA, as the upscaler the frame loop talks to
class FTaaUpscaler : public IUpscaler
{
public:
    const char* Name() const override { return "temporal AA"; }
    bool Usable() override { return TemporalActive(); }
    bool UsesReactiveMask() const override { return false; }
    void* Dispatch(const UpscalerFrame& Frame) override
    {
        if (!Frame.Color)
            return nullptr;
        return TaaResolve(static_cast<ID3D11ShaderResourceView*>(Frame.Color)) ? static_cast<void*>(GHistory[GHistoryCur].View) : nullptr;
    }
};

FTaaUpscaler GTaaUpscaler;

// the upscaler the chosen mode runs, or null when none (the frame is then drawn without a jitter)
IUpscaler* ActiveUpscaler()
{
    return GAAMode == 3 && GTaaUpscaler.Usable() ? &GTaaUpscaler : nullptr;
}

// what this frame gives an upscaler: Source is the world's colour
UpscalerFrame BuildUpscalerFrame(ID3D11ShaderResourceView* Source)
{
    UpscalerFrame F;
    F.Color = Source;
    F.RenderW = F.OutputW = GPhysW;
    F.RenderH = F.OutputH = GPhysH;
    F.JitterX = GJitterX;
    F.JitterY = GJitterY;
    F.Hdr = GFloatTargets;
    F.Reset = GHistoryReset || !GHistoryValid || !GPrevCamValid;
    static std::chrono::steady_clock::time_point Last;
    const std::chrono::steady_clock::time_point Now = std::chrono::steady_clock::now();
    if (Last.time_since_epoch().count() != 0)
        F.FrameSeconds = std::min(std::max(std::chrono::duration<float>(Now - Last).count(), 1.f / 1000.f), 0.25f);
    Last = Now;
    if (GCamValid)
        SnapshotDepth();
    F.Depth = GDepthSnapTaken ? static_cast<void*>(GDepthSnapView) : nullptr;
    F.Velocity = GVelocityOn ? static_cast<void*>(FinishVelocity()) : nullptr;
    return F;
}

// runs the chosen anti-aliasing over Source. the result's view, or null when the mode is off or could not run.
ID3D11ShaderResourceView* RunAntiAliasing(ID3D11ShaderResourceView* Source)
{
    const PostConstants C = SizeConstants(GPhysW, GPhysH);
    switch (GAAMode)
    {
    case 1:
        if (!PostShaderReady(PsFxaa) || !EnsureSpatialTargets(false))
            return nullptr;
        PostPass(PsFxaa, GAAOutView, GPhysW, GPhysH, Source, nullptr, nullptr, nullptr, C);
        return GAAOut.View;
    case 2:
        if (!PostShaderReady(PsSmaaEdges) || !PostShaderReady(PsSmaaWeights) || !PostShaderReady(PsSmaaBlend) || !EnsureSpatialTargets(true))
            return nullptr;
        PostPass(PsSmaaEdges, GEdgesView, GPhysW, GPhysH, Source, nullptr, nullptr, nullptr, C);
        PostPass(PsSmaaWeights, GWeightsView, GPhysW, GPhysH, GEdges.View, nullptr, nullptr, nullptr, C);
        PostPass(PsSmaaBlend, GAAOutView, GPhysW, GPhysH, Source, GWeights.View, nullptr, nullptr, C);
        return GAAOut.View;
    case 3:
        if (IUpscaler* Upscaler = ActiveUpscaler())
        {
            const UpscalerFrame Frame = BuildUpscalerFrame(Source);
            return static_cast<ID3D11ShaderResourceView*>(Upscaler->Dispatch(Frame));
        }
        return nullptr;
    default:
        return nullptr;
    }
}

void SetFloatTargets(bool Float);
void ApplySupersampling();

// scales the game's image into the window and shows it
void PresentImage()
{
    RECT Client;
    GetClientRect(GWindowHandle, &Client);
    const UINT Width = Client.right, Height = Client.bottom;
    if (Width == 0 || Height == 0)
        return; // minimised
    if (GHDRSetting || GHDRActive)
    {
        const ULONGLONG Now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        if (Now - GDisplayPollTick > 2000 || !GDisplayPollTick)
        {
            GDisplayPollTick = Now;
            PollDisplay();
        }
    }
    const bool WantHdr = GHDRSetting && GDisplayHDR && !GHDRFailed;
    if (WantHdr != GHDRActive)
        ConfigureSwapChain(WantHdr, Width, Height);
    else if (Width != GSwapWidth || Height != GSwapHeight)
    {
        GContext->OMSetRenderTargets(0, nullptr, nullptr);
        SafeRelease(GBackBufferView);
        GSwapChain->ResizeBuffers(0, Width, Height, DXGI_FORMAT_UNKNOWN, SwapFlags());
        GSwapWidth = Width;
        GSwapHeight = Height;
        MakeBackBufferView();
    }
    if (!GBackBufferView)
        return;

    // the largest image of the game's shape that fits, centred
    const float Scale = std::min(static_cast<float>(Width) / GTargetWidth, static_cast<float>(Height) / GTargetHeight);
    const float W = std::floor(GTargetWidth * Scale + 0.5f), H = std::floor(GTargetHeight * Scale + 0.5f);
    const float X = std::floor((Width - W) * 0.5f), Y = std::floor((Height - H) * 0.5f);
    port::win::SetImageRect(X / Width, Y / Height, W / Width, H / Height);

    // anti-aliasing, unless SceneDone did it before the hud was drawn, then the upscale into the picture's size
    ID3D11ShaderResourceView* Source = GImage.View;
    if (!GSceneResolved)
    {
        if (ID3D11ShaderResourceView* Result = RunAntiAliasing(Source))
            Source = Result;
    }
    if (GAAMode == 3 && !GTaaResolvedFrame)
    {
        // a frame without the world (a menu) leaves no history to follow
        GHistoryValid = false;
        GPrevCamValid = false;
    }
    if (GSsaaApplied > 1.f && PostShaderReady(PsDown))
    {
        // the supersampled picture comes down to the game's size, with a filter as wide as the factor
        if (!GDown.Texture)
            MakePostTarget(GTargetWidth, GTargetHeight, DXGI_FORMAT_R16G16B16A16_FLOAT, GDown, GDownView);
        if (GDown.Texture)
        {
            PostConstants C = SizeConstants(GPhysW, GPhysH);
            C.P0[0] = static_cast<float>(GTargetWidth);
            C.P0[1] = static_cast<float>(GTargetHeight);
            PostPass(PsDown, GDownView, GTargetWidth, GTargetHeight, Source, nullptr, nullptr, nullptr, C);
            Source = GDown.View;
        }
    }
    const int PictureW = static_cast<int>(W), PictureH = static_cast<int>(H);
    bool Fsr = false;
    if (GUpscaler == 1 && PictureW > 0 && PictureH > 0 && PostShaderReady(PsEasu) && PostShaderReady(PsFinal))
    {
        if (GUpscaled.Texture && (GUpscaledW != PictureW || GUpscaledH != PictureH))
            ReleasePostTarget(GUpscaled, GUpscaledView);
        if (!GUpscaled.Texture && MakePostTarget(PictureW, PictureH, DXGI_FORMAT_R16G16B16A16_FLOAT, GUpscaled, GUpscaledView))
        {
            GUpscaledW = PictureW;
            GUpscaledH = PictureH;
        }
        if (GUpscaled.Texture)
        {
            PostConstants C = SizeConstants(GTargetWidth, GTargetHeight);
            C.P0[0] = static_cast<float>(PictureW);
            C.P0[1] = static_cast<float>(PictureH);
            PostPass(PsEasu, GUpscaledView, PictureW, PictureH, Source, nullptr, nullptr, nullptr, C);
            Source = GUpscaled.View;
            Fsr = true;
        }
    }

    const float Black[4] = {0.f, 0.f, 0.f, 1.f};
    GContext->OMSetRenderTargets(1, &GBackBufferView, nullptr);
    GContext->ClearRenderTargetView(GBackBufferView, Black);
    const D3D11_VIEWPORT Viewport = {X, Y, W, H, 0.f, 1.f};
    GContext->RSSetViewports(1, &Viewport);
    GContext->RSSetState(GBlitRaster);
    GContext->OMSetDepthStencilState(GBlitDepth, 0);
    GContext->OMSetBlendState(GBlitBlend, nullptr, 0xffffffff);
    GContext->IASetInputLayout(nullptr);
    GContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    GContext->VSSetShader(GBlitVS, nullptr, 0);
    const float Peak = std::max(GPeakSetting > 0.f ? GPeakSetting : GDisplayPeak, GPaperWhite);
    if (Fsr)
    {
        // RCAS sharpens the upscaled picture as it is written out, with the same output conversion as the plain blit
        PostConstants C = SizeConstants(PictureW, PictureH);
        C.P0[2] = GFsrSharpness >= 3.f ? 0.f : std::exp2(-GFsrSharpness);
        C.P1[0] = GHDRActive ? 1.f : 0.f;
        C.P1[1] = GPaperWhite / 80.f;
        C.P1[2] = Peak / GPaperWhite;
        C.P1[3] = 1.f / GGamma;
        UpdateConstants(GPostConstants, &C, sizeof(C));
        GContext->PSSetShader(GPostShaders[PsFinal], nullptr, 0);
        GContext->PSSetConstantBuffers(0, 1, &GPostConstants);
    }
    else
    {
        D3D11_MAPPED_SUBRESOURCE Mapped;
        if (SUCCEEDED(GContext->Map(GBlitConstants, 0, D3D11_MAP_WRITE_DISCARD, 0, &Mapped)))
        {
            float* Params = static_cast<float*>(Mapped.pData);
            Params[0] = GHDRActive ? 1.f : 0.f;
            Params[1] = GPaperWhite / 80.f;
            Params[2] = Peak / GPaperWhite;
            Params[3] = 1.f / GGamma;
            GContext->Unmap(GBlitConstants, 0);
        }
        GContext->PSSetShader(GBlitPS, nullptr, 0);
        GContext->PSSetConstantBuffers(0, 1, &GBlitConstants);
    }
    GContext->PSSetShaderResources(0, 1, &Source);
    GContext->PSSetSamplers(0, 1, &GBlitSampler);
    GContext->Draw(3, 0);
    ID3D11ShaderResourceView* None = nullptr;
    GContext->PSSetShaderResources(0, 1, &None);
    GSwapChain->Present(GVSync ? 1 : 0, !GVSync && GAllowTearing ? DXGI_PRESENT_ALLOW_TEARING : 0);
    GTargetDirty = true;
    // the images follow the output a frame later, so this frame's picture is not lost
    if (GHDRActive != GFloatTargets)
        SetFloatTargets(GHDRActive);
    if (EffectiveSsaa() != GSsaaApplied)
        ApplySupersampling();
}

// ---- per draw state ----

ID3D11RasterizerState* RasterState(int Cull, int ZBias)
{
    const uint32_t Key = static_cast<uint32_t>(Cull & 3) | (static_cast<uint32_t>(ZBias) << 2);
    auto Found = GRasterStates.find(Key);
    if (Found != GRasterStates.end())
        return Found->second;
    D3D11_RASTERIZER_DESC Desc = {};
    Desc.FillMode = D3D11_FILL_SOLID;
    Desc.CullMode = Cull == 0 ? D3D11_CULL_NONE : D3D11_CULL_BACK;
    // cull 2 culls counter clockwise triangles, so clockwise ones are the front
    Desc.FrontCounterClockwise = Cull != 2;
    // pulls decals and projectors toward the camera, as the xbox z bias does
    Desc.DepthBias = ZBias ? -2 * ZBias : 0;
    Desc.SlopeScaledDepthBias = ZBias ? -1.f : 0.f;
    Desc.DepthClipEnable = TRUE;
    ID3D11RasterizerState* State = nullptr;
    GDevice->CreateRasterizerState(&Desc, &State);
    GRasterStates[Key] = State;
    return State;
}

// the engine's compare and stencil operation numbers are d3d's, and so are d3d11's
D3D11_COMPARISON_FUNC StencilCompare(int Value)
{
    return Value >= 1 && Value <= 8 ? static_cast<D3D11_COMPARISON_FUNC>(Value) : D3D11_COMPARISON_ALWAYS;
}

D3D11_STENCIL_OP StencilOperation(int Value)
{
    return Value >= 1 && Value <= 8 ? static_cast<D3D11_STENCIL_OP>(Value) : D3D11_STENCIL_OP_KEEP;
}

ID3D11DepthStencilState* DepthState(const DrawState& S)
{
    const uint64_t Key = (S.DepthTest ? 1ull : 0ull) | (S.DepthWrite ? 2ull : 0ull)
        | (static_cast<uint64_t>(S.StencilTest & 15) << 2) | (static_cast<uint64_t>(S.StencilFail & 15) << 6)
        | (static_cast<uint64_t>(S.StencilZFail & 15) << 10) | (static_cast<uint64_t>(S.StencilPass & 15) << 14)
        | (static_cast<uint64_t>(S.StencilMask & 0xff) << 18) | (static_cast<uint64_t>(S.StencilWriteMask & 0xff) << 26);
    auto Found = GDepthStates.find(Key);
    if (Found != GDepthStates.end())
        return Found->second;
    D3D11_DEPTH_STENCIL_DESC Desc = {};
    Desc.DepthEnable = TRUE;
    Desc.DepthFunc = S.DepthTest ? D3D11_COMPARISON_LESS_EQUAL : D3D11_COMPARISON_ALWAYS;
    Desc.DepthWriteMask = S.DepthWrite ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
    Desc.StencilEnable = TRUE;
    Desc.StencilReadMask = S.StencilMask & 0xff;
    Desc.StencilWriteMask = S.StencilWriteMask & 0xff;
    Desc.FrontFace.StencilFunc = Desc.BackFace.StencilFunc = StencilCompare(S.StencilTest);
    Desc.FrontFace.StencilFailOp = Desc.BackFace.StencilFailOp = StencilOperation(S.StencilFail);
    Desc.FrontFace.StencilDepthFailOp = Desc.BackFace.StencilDepthFailOp = StencilOperation(S.StencilZFail);
    Desc.FrontFace.StencilPassOp = Desc.BackFace.StencilPassOp = StencilOperation(S.StencilPass);
    ID3D11DepthStencilState* State = nullptr;
    GDevice->CreateDepthStencilState(&Desc, &State);
    GDepthStates[Key] = State;
    return State;
}

void MakeFixedStates()
{
    D3D11_RASTERIZER_DESC Raster = {};
    Raster.FillMode = D3D11_FILL_SOLID;
    Raster.CullMode = D3D11_CULL_NONE;
    Raster.DepthClipEnable = TRUE;
    GDevice->CreateRasterizerState(&Raster, &GBlitRaster);
    D3D11_DEPTH_STENCIL_DESC Depth = {};
    GDevice->CreateDepthStencilState(&Depth, &GBlitDepth);
}

// the motion vectors' image: the game's physical size, two half floats a pixel
bool EnsureVelocityTarget()
{
    if (GVelocity.Texture && GVelocityView)
    {
        D3D11_TEXTURE2D_DESC Desc;
        GVelocity.Texture->GetDesc(&Desc);
        if (static_cast<int>(Desc.Width) == GPhysW && static_cast<int>(Desc.Height) == GPhysH)
            return true;
    }
    ReleasePostTarget(GVelocity, GVelocityView);
    return GPhysW > 0 && GPhysH > 0 && MakePostTarget(GPhysW, GPhysH, DXGI_FORMAT_R16G16B16A16_FLOAT, GVelocity, GVelocityView);
}

// binds the colour and depth the next draw or clear goes to. into the world's image the motion vectors are bound with them
void ApplyTarget()
{
    if (!GTargetDirty)
        return;
    GTargetDirty = false;
    ID3D11RenderTargetView* Color = GCurrentTarget ? GCurrentTarget->ColorView : GImageView;
    ID3D11DepthStencilView* Depth = GCurrentTarget ? GCurrentTarget->DepthView : GDepthView;
    // the main image, or a scene target of the same size that shares its depth (the game draws the world into one with its post effects on)
    GVelocityBound = GVelocityOn && GVelocityView && Depth && Depth == GDepthView;
    if (GVelocityBound)
    {
        ID3D11RenderTargetView* Views[2] = {Color, GVelocityView};
        GContext->OMSetRenderTargets(2, Views, Depth);
    }
    else
        GContext->OMSetRenderTargets(1, &Color, Depth);
}

FTexture* AsTexture(void* Handle)
{
    return static_cast<FTexture*>(Handle);
}

DXGI_FORMAT PixelFormat(Format Kind)
{
    switch (Kind)
    {
    case Format::DXT1: return DXGI_FORMAT_BC1_UNORM;
    case Format::DXT3: return DXGI_FORMAT_BC2_UNORM;
    case Format::DXT5: return DXGI_FORMAT_BC3_UNORM;
    case Format::BC6H: return DXGI_FORMAT_BC6H_UF16;
    case Format::BC7: return DXGI_FORMAT_BC7_UNORM;
    case Format::V8U8: return DXGI_FORMAT_R8G8_SNORM;
    case Format::RGBA8Snorm: return DXGI_FORMAT_R8G8B8A8_SNORM;
    default: return DXGI_FORMAT_B8G8R8A8_UNORM;
    }
}

}

// ---- PortGfx.h ----

void Open(int width, int height)
{
    GTargetWidth = width;
    GTargetHeight = height;
    FWindowJob Job = {width, height, true, false, false};
    port::win::RunOnMainThread(WindowJob, &Job);

    const D3D_FEATURE_LEVEL Levels[] = {D3D_FEATURE_LEVEL_11_0};
    D3D_FEATURE_LEVEL Got;
    UINT Flags = 0;
    if (getenv("DELTASQUAD_D3D_DEBUG"))
        Flags |= D3D11_CREATE_DEVICE_DEBUG;
    HRESULT Result = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, Flags, Levels, 1, D3D11_SDK_VERSION, &GDevice, &Got, &GContext);
    if (FAILED(Result) && (Flags & D3D11_CREATE_DEVICE_DEBUG))
        Result = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, Levels, 1, D3D11_SDK_VERSION, &GDevice, &Got, &GContext);
    if (FAILED(Result))
    {
        LogError("no Direct3D 11 device (0x%08x)\n", static_cast<unsigned>(Result));
        exit(1);
    }
    if (!MakeSwapChain() || !MakeShaders())
    {
        LogError("the graphics could not start; see d3d11.log\n");
        exit(1);
    }
    MakeBlendStates();
    MakeSamplers();
    MakeFixedStates();
    GVertexUniforms = MakeConstantBuffer(sizeof(VertexUniforms));
    GWorkUniforms = MakeConstantBuffer(sizeof(WorkUniforms));
    GAttribBuffer = MakeConstantBuffer(sizeof(AttribDesc) * AttribCount);
    GFragmentUniforms = MakeConstantBuffer(FragmentUniformBytes);
    GBlitConstants = MakeConstantBuffer(16);
    GPostConstants = MakeConstantBuffer(sizeof(PostConstants));
    MakeRing(GVertexRing, 64u << 20, D3D11_BIND_SHADER_RESOURCE);
    MakeRing(GIndexRing, 16u << 20, D3D11_BIND_INDEX_BUFFER);
    MakeImage(width, height);
    SetViewport(0, 0, width, height);
}

void GetOutputSize(int* width, int* height)
{
    RECT Client = {};
    if (GWindowHandle)
        GetClientRect(GWindowHandle, &Client);
    *width = static_cast<int>(Client.right);
    *height = static_cast<int>(Client.bottom);
}

void SetKeepWindowSize(bool keep)
{
    GKeepWindowSize = keep;
}

void Resize(int width, int height)
{
    if (width == GTargetWidth && height == GTargetHeight)
        return;
    MakeImage(width, height);
    if (GKeepWindowSize)
        return;
    FWindowJob Job = {width, height, false, false, false};
    port::win::RunOnMainThread(WindowJob, &Job);
}

void SetFullscreen(bool fullscreen)
{
    FWindowJob Job = {0, 0, false, fullscreen, true};
    port::win::RunOnMainThread(WindowJob, &Job);
}

bool IsFullscreen()
{
    return GFullscreen;
}

bool FramesAheadAvailable() { return false; }
void SetFramesAhead(int frames) {}
void ReleaseFreed() {}

void SetVSync(bool vsync)
{
    GVSync = vsync;
}

void SetGamma(float gamma)
{
    // a gamma that was never set reads as zero
    // the menu's brightness 3 is a gamma of 1.1; it is taken as the one that changes nothing
    GGamma = gamma < 0.1f ? 1.f : std::max(std::min(gamma - 0.1f, 4.f), 0.1f);
}

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

// a sleep that is good to about half a millisecond (the plain sleep of the C++ library can be a millisecond or more long, and the
// frame rate limit cannot reach its target with that); windows older than 10 1803 have no such timer and sleep as usual
void SleepPrecise(float seconds)
{
    // looked up by name, since the mingw headers do not always declare it
    using CreateTimerEx = HANDLE(WINAPI*)(LPSECURITY_ATTRIBUTES, LPCWSTR, DWORD, DWORD);
    static HANDLE Timer = []() -> HANDLE {
        const HMODULE Kernel = GetModuleHandleW(L"kernel32.dll");
        const CreateTimerEx Create = Kernel ? reinterpret_cast<CreateTimerEx>(reinterpret_cast<void*>(GetProcAddress(Kernel, "CreateWaitableTimerExW"))) : nullptr;
        // 0x1f0003 is TIMER_ALL_ACCESS
        return Create ? Create(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, 0x1F0003) : nullptr;
    }();
    if (Timer)
    {
        LARGE_INTEGER Due;
        Due.QuadPart = -static_cast<LONGLONG>(seconds * 10000000.f);
        if (SetWaitableTimer(Timer, &Due, 0, nullptr, nullptr, FALSE))
        {
            WaitForSingleObject(Timer, INFINITE);
            return;
        }
    }
    Sleep(static_cast<DWORD>(seconds * 1000.f));
}

void SetHDR(bool enable, float paperWhiteNits, float peakNits)
{
    GHDRSetting = enable;
    LogError("PortHDR: setting is %s\n", enable ? "on" : "off");
    GPaperWhite = std::min(std::max(paperWhiteNits, 80.f), 500.f);
    GPeakSetting = peakNits;
    GHDRFailed = false;
    GDisplayPollTick = 0; // looks at the display at the next frame
}

bool IsHDRActive()
{
    return GHDRActive;
}

// anisotropic filtering of the scene's textures: 1 (off), 2, 4, 8 or 16. the samplers are made again when it changes
void SetAnisotropy(int level)
{
    level = std::min(std::max(level, 1), 16);
    if (level == GAnisotropy)
        return;
    GAnisotropy = level;
    if (GDevice && GSamplers[0])
        MakeSamplers();
}

// the factor the game's image is drawn larger by in each direction (1 is off); it takes effect at the end of the next frame
void SetSupersampling(float scale)
{
    GSsaaScale = std::min(std::max(scale, 1.f), 4.f);
}

bool UpscalerAvailable(int upscaler)
{
    return upscaler >= 0 && upscaler <= 1;
}

void SetPostAntiAliasing(int mode, int upscaler, float fsrSharpness)
{
    mode = std::min(std::max(mode, 0), 3);
    // FSR 3.1 and FSR 4 are the Vulkan backend's: a setting for one of them is the plain scale here
    upscaler = upscaler > 1 ? 0 : std::max(upscaler, 0);
    if (mode != GAAMode && GDevice)
    {
        // another mode starts clean, and the images the old one held are freed
        ReleasePostTargets();
    }
    GAAMode = mode;
    GUpscaler = upscaler;
    GFsrSharpness = fsrSharpness;
    GHistoryValid = false;
    GPrevCamValid = false;
    GPostDirty = true;
    LogError("PortAA: mode %d, upscaler %d, sharpness %.2f\n", mode, upscaler, fsrSharpness);
}

void SetSplitScreen(bool split)
{
    if (split == GSplitScreen)
        return;
    GSplitScreen = split;
    GHistoryValid = false;
    GPrevCamValid = false;
}

void SetSceneCamera(const float* worldToClip)
{
    if (GCamValid || (!TemporalActive() && !GVelocityOn))
        return;
    memcpy(GCamVP, worldToClip, sizeof(GCamVP));
    GCamValid = true;
}

// the world is in the image: anti-alias it now, before the hud goes over it
void SceneDone()
{
    if (!GContext || GSplitScreen || GSceneResolved)
        return;
    if (GVelocityOn)
    {
        // the vectors are finished here whether or not anything anti-aliases, for whatever reads them (and the debug view)
        ID3D11ShaderResourceView* Velocity = FinishVelocity();
        if (Velocity && DebugVelocityView() && PostShaderReady(PsVelView))
        {
            PostPass(PsVelView, GImageView, GPhysW, GPhysH, nullptr, nullptr, Velocity, nullptr, SizeConstants(GPhysW, GPhysH));
            GSceneResolved = true;
        }
        if (!TemporalActive() && GCamValid)
            AdvanceCamera();
    }
    if (GAAMode == 0 || GSceneResolved)
        return;
    ID3D11ShaderResourceView* Result = RunAntiAliasing(GImage.View);
    if (!Result)
        return;
    // the result goes back into the game's image, so the hud is drawn on top of it
    PostPass(PsCopy, GImageView, GPhysW, GPhysH, Result, nullptr, nullptr, nullptr, SizeConstants(GPhysW, GPhysH));
    GSceneResolved = true;
}

void BeginFrame()
{
    GCurrentTarget = nullptr;
    GTargetDirty = true;
    GCamValid = false;
    GDepthSnapTaken = false;
    GSceneResolved = false;
    GTaaResolvedFrame = false;
    GVelocityFinished = GVelocityFinalOk = false;
    if (GPostDirty)
        PreparePost();
    if (IUpscaler* Upscaler = ActiveUpscaler())
    {
        // the position in the sequence this upscaler asks for, centred on the pixel
        GJitterIndex = GJitterIndex % std::max(Upscaler->JitterPhases(GPhysW, GPhysW), 1) + 1;
        Upscaler->Jitter(GJitterIndex, GPhysW, GPhysW, GJitterX, GJitterY);
    }
    else
        GJitterX = GJitterY = 0.f;
    // the motion vectors: wanted by temporal AA, or kept for whatever else reads them (SetMotionVectors)
    GVelocityOn = (GMotionSetting || TemporalActive() || DebugVelocityView()) && !GSplitScreen && EnsureSceneVelocityShaders() && EnsureVelocityTarget();
    if (GVelocityOn)
    {
        // zero is no motion, which is what the sky and the blended things that write none are left as
        const float Zero[4] = {0.f, 0.f, 0.f, 0.f};
        GContext->ClearRenderTargetView(GVelocityView, Zero);
    }
    GTargetDirty = true;
}

void SetMotionVectors(bool enable)
{
    GMotionSetting = enable;
}

void ResetTemporalHistory()
{
    GHistoryValid = false;
    GPrevCamValid = false;
    GHistoryReset = true;
}

void SetViewport(int x, int y, int width, int height)
{
    GViewportX = x;
    GViewportY = y;
    GViewportW = width;
    GViewportH = height;
}

namespace {

void MakeTargetTextures(FTarget* Target, int Width, int Height)
{
    Target->Width = Width;
    Target->Height = Height;
    MakeColorTarget(Width, Height, Target->Color, Target->ColorView);
    // d3d keeps one depth stencil surface for every target its size, so the frame start stencil clear covers the FrameFX scene
    if (Width == GTargetWidth && Height == GTargetHeight && GDepthView)
    {
        Target->DepthView = GDepthView;
        Target->DepthView->AddRef();
    }
    else
    {
        ID3D11Texture2D* Texture = nullptr;
        MakeDepth(Width, Height, Texture, Target->DepthView);
        // the view keeps the texture alive
        SafeRelease(Texture);
    }
}

void ReleaseTargetTextures(FTarget* Target)
{
    SafeRelease(Target->ColorView);
    ReleaseTexture(Target->Color);
    SafeRelease(Target->DepthView);
}

}

namespace {

// the game's images and the targets it made change between 8 bit and 16 bit float. their contents are lost, which
// shows as at most one frame of the effects that carry the last frame over.
void SetFloatTargets(bool Float)
{
    if (Float == GFloatTargets || !GDevice)
        return;
    GFloatTargets = Float;
    GCurrentTarget = nullptr;
    MakeImage(GTargetWidth, GTargetHeight);
    for (FTarget* Target : GTargets)
    {
        ReleaseTargetTextures(Target);
        MakeTargetTextures(Target, Target->Width, Target->Height);
    }
    GTargetDirty = true;
}

// the game's image and the targets of its size are made again at the new supersampling factor; their contents are lost
void ApplySupersampling()
{
    if (!GDevice)
        return;
    GCurrentTarget = nullptr;
    MakeImage(GTargetWidth, GTargetHeight);
    for (FTarget* Target : GTargets)
    {
        ReleaseTargetTextures(Target);
        MakeTargetTextures(Target, Target->Width, Target->Height);
    }
    GTargetDirty = true;
}

}

void* CreateRenderTarget(int width, int height)
{
    FTarget* Target = new FTarget;
    MakeTargetTextures(Target, width, height);
    GTargets.push_back(Target);
    return Target;
}

void ResizeRenderTarget(void* target, int width, int height)
{
    FTarget* Target = static_cast<FTarget*>(target);
    if (Target == GCurrentTarget)
        GTargetDirty = true;
    ReleaseTargetTextures(Target);
    MakeTargetTextures(Target, width, height);
}

void DestroyRenderTarget(void* target)
{
    FTarget* Target = static_cast<FTarget*>(target);
    if (Target == GCurrentTarget)
    {
        GCurrentTarget = nullptr;
        GTargetDirty = true;
    }
    ReleaseTargetTextures(Target);
    GTargets.erase(std::remove(GTargets.begin(), GTargets.end(), Target), GTargets.end());
    delete Target;
}

void SetRenderTarget(void* target)
{
    FTarget* Target = static_cast<FTarget*>(target);
    if (Target == GCurrentTarget)
        return;
    GCurrentTarget = Target;
    GTargetDirty = true;
    SetViewport(0, 0, Target ? Target->Width : GTargetWidth, Target ? Target->Height : GTargetHeight);
}

void* RenderTargetColor(void* target)
{
    return &static_cast<FTarget*>(target)->Color;
}

void Clear(bool color, float r, float g, float b, float a, bool depth, float z, bool stencil, unsigned stencilValue)
{
    // the first depth clear after the world is drawn is the last time its depth is there to copy (temporal AA)
    if (depth && (GAAMode == 3 || GVelocityOn) && GCamValid && !GDepthSnapTaken && (GCurrentTarget ? GCurrentTarget->DepthView : GDepthView) == GDepthView)
        SnapshotDepth();
    // clearing the colour and the depth together of the world's image starts a new picture, which has no motion yet
    if (color && depth && GVelocityOn && !GCurrentTarget && GVelocityView)
    {
        const float Zero[4] = {0.f, 0.f, 0.f, 0.f};
        GContext->ClearRenderTargetView(GVelocityView, Zero);
    }
    // a d3d clear stays inside the viewport. a split screen view covers part of the target, so it clears with a quad.
    const int TargetW = GCurrentTarget ? GCurrentTarget->Width : GTargetWidth;
    const int TargetH = GCurrentTarget ? GCurrentTarget->Height : GTargetHeight;
    if (GViewportX != 0 || GViewportY != 0 || GViewportW != TargetW || GViewportH != TargetH)
    {
        if (!color && !depth && !stencil)
            return;
        DrawState State = {};
        // an oversized quad in clip space, so the half pixel shift still leaves the whole viewport covered
        State.Matrix[0] = State.Matrix[5] = State.Matrix[10] = State.Matrix[15] = 1.f;
        State.Tint[0] = r;
        State.Tint[1] = g;
        State.Tint[2] = b;
        State.Tint[3] = a;
        const float Identity[6] = { 1.f, 0.f, 0.f, 1.f, 0.f, 0.f };
        memcpy(State.UV, Identity, sizeof(Identity));
        memcpy(State.UV2, Identity, sizeof(Identity));
        memcpy(State.MaskUV, Identity, sizeof(Identity));
        State.CombineOp = -1;
        State.CombineScale = 1.f;
        State.BlendMode = color ? Blend::Opaque : Blend::Invisible;
        State.DepthTest = false;
        State.DepthWrite = depth;
        State.AlphaRef = -1.f;
        State.ProjectorFB = -1;
        State.StencilTest = 8;
        State.StencilFail = State.StencilZFail = 1;
        State.StencilPass = stencil ? 3 : 1;
        State.StencilRef = stencilValue & 0xff;
        State.StencilMask = 0xff;
        State.StencilWriteMask = stencil ? 0xff : 0;
        const float Z = depth ? z : 0.f;
        const float Quad[4][3] = { { -2.f, 2.f, Z }, { 2.f, 2.f, Z }, { -2.f, -2.f, Z }, { 2.f, -2.f, Z } };
        Geometry G;
        G.Primitive = Prim::TriangleStrip;
        G.NumStreams = 1;
        G.Streams[0].Data = Quad;
        G.Streams[0].Bytes = sizeof(Quad);
        G.Streams[0].Stride = sizeof(Quad[0]);
        G.Attribs[AttribPosition] = { AttribType::Float3, 0, 0 };
        G.VertexCount = 4;
        Draw(State, G);
        return;
    }
    ApplyTarget();
    ID3D11RenderTargetView* ColorView = GCurrentTarget ? GCurrentTarget->ColorView : GImageView;
    ID3D11DepthStencilView* DepthView = GCurrentTarget ? GCurrentTarget->DepthView : GDepthView;
    if (color)
    {
        const float Value[4] = {r, g, b, a};
        GContext->ClearRenderTargetView(ColorView, Value);
    }
    const UINT Flags = (depth ? D3D11_CLEAR_DEPTH : 0) | (stencil ? D3D11_CLEAR_STENCIL : 0);
    if (Flags)
        GContext->ClearDepthStencilView(DepthView, Flags, z, static_cast<UINT8>(stencilValue & 0xff));
}

void* CreateTexture(Format format, int width, int height, int mips)
{
    FTexture* Result = new FTexture;
    Result->Mips = mips < 1 ? 1 : mips;
    D3D11_TEXTURE2D_DESC Desc = {};
    Desc.Width = width;
    Desc.Height = height;
    Desc.MipLevels = Result->Mips;
    Desc.ArraySize = 1;
    Desc.Format = PixelFormat(format);
    Desc.SampleDesc.Count = 1;
    Desc.Usage = D3D11_USAGE_DEFAULT;
    Desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(GDevice->CreateTexture2D(&Desc, nullptr, &Result->Texture)) || FAILED(GDevice->CreateShaderResourceView(Result->Texture, nullptr, &Result->View)))
        LogError("texture %dx%d (%d mips, format %d) failed\n", width, height, mips, static_cast<int>(format));
    return Result;
}

void UploadTexture(void* texture, int mip, int width, int height, const void* data, int bytesPerRow)
{
    FTexture* Texture = AsTexture(texture);
    if (Texture->Texture)
        GContext->UpdateSubresource(Texture->Texture, D3D11CalcSubresource(mip, 0, Texture->Mips), nullptr, data, bytesPerRow, 0);
}

void* CreateCubeTexture(Format format, int size)
{
    FTexture* Result = new FTexture;
    D3D11_TEXTURE2D_DESC Desc = {};
    Desc.Width = size;
    Desc.Height = size;
    Desc.MipLevels = 1;
    Desc.ArraySize = 6;
    Desc.Format = PixelFormat(format);
    Desc.SampleDesc.Count = 1;
    Desc.Usage = D3D11_USAGE_DEFAULT;
    Desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    Desc.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE;
    if (FAILED(GDevice->CreateTexture2D(&Desc, nullptr, &Result->Texture)) || FAILED(GDevice->CreateShaderResourceView(Result->Texture, nullptr, &Result->View)))
        LogError("cube texture %d (format %d) failed\n", size, static_cast<int>(format));
    return Result;
}

void UploadCubeFace(void* texture, int face, int size, const void* data, int bytesPerRow)
{
    FTexture* Texture = AsTexture(texture);
    if (Texture->Texture)
        GContext->UpdateSubresource(Texture->Texture, D3D11CalcSubresource(0, face, 1), nullptr, data, bytesPerRow, 0);
}

void DestroyTexture(void* texture)
{
    FTexture* Texture = AsTexture(texture);
    ReleaseTexture(*Texture);
    delete Texture;
}

void* CreateBuffer(const void* data, int bytes)
{
    FBuffer* Result = new FBuffer;
    // the shader reads whole 32 bit words
    const UINT Padded = (static_cast<UINT>(bytes) + 3) & ~3u;
    std::vector<uint8_t> Copy(Padded, 0);
    memcpy(Copy.data(), data, bytes);
    D3D11_BUFFER_DESC Desc = {};
    Desc.ByteWidth = Padded;
    Desc.Usage = D3D11_USAGE_IMMUTABLE;
    Desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA Init = {Copy.data(), 0, 0};
    if (FAILED(GDevice->CreateBuffer(&Desc, &Init, &Result->Buffer)))
    {
        LogError("buffer of %d bytes failed\n", bytes);
        return Result;
    }
    D3D11_SHADER_RESOURCE_VIEW_DESC View = {};
    View.Format = DXGI_FORMAT_R32_UINT;
    View.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
    View.Buffer.FirstElement = 0;
    View.Buffer.NumElements = Padded / 4;
    GDevice->CreateShaderResourceView(Result->Buffer, &View, &Result->View);
    return Result;
}

void DestroyBuffer(void* buffer)
{
    FBuffer* Buffer = static_cast<FBuffer*>(buffer);
    SafeRelease(Buffer->View);
    SafeRelease(Buffer->Buffer);
    delete Buffer;
}

void Draw(const DrawState& state, const Geometry& geometry)
{
    const int Count = geometry.IndexData ? geometry.IndexCount : geometry.VertexCount;
    if (!GContext || Count <= 0)
        return;
    ApplyTarget();

    D3D11_PRIMITIVE_TOPOLOGY Topology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
    switch (geometry.Primitive)
    {
    case Prim::Points: Topology = D3D11_PRIMITIVE_TOPOLOGY_POINTLIST; break;
    case Prim::Lines: Topology = D3D11_PRIMITIVE_TOPOLOGY_LINELIST; break;
    case Prim::LineStrip: Topology = D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP; break;
    case Prim::Triangles: Topology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST; break;
    case Prim::TriangleStrip: Topology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP; break;
    }

    // the vertices this draw owns go into the ring together, so a wrap cannot lose part of them
    UINT RingBase[MaxStreams] = {};
    ID3D11ShaderResourceView* StreamViews[MaxStreams] = {};
    UINT RingBytes = 0;
    UINT Starts[MaxStreams] = {};
    for (int i = 0; i < geometry.NumStreams && i < MaxStreams; i++)
    {
        const Stream& From = geometry.Streams[i];
        if (From.Buffer)
            StreamViews[i] = static_cast<FBuffer*>(From.Buffer)->View;
        else if (From.Data && From.Bytes > 0)
        {
            RingBytes = (RingBytes + 15) & ~15u;
            Starts[i] = RingBytes;
            RingBytes += (static_cast<UINT>(From.Bytes) + 3) & ~3u;
            StreamViews[i] = GVertexRing.View;
        }
    }
    if (RingBytes)
    {
        UINT Offset;
        uint8_t* Memory;
        if (!RingMap(GVertexRing, RingBytes, Offset, Memory))
            return;
        for (int i = 0; i < geometry.NumStreams && i < MaxStreams; i++)
        {
            const Stream& From = geometry.Streams[i];
            if (!From.Buffer && From.Data && From.Bytes > 0)
            {
                memcpy(Memory + Starts[i], From.Data, From.Bytes);
                RingBase[i] = Offset + Starts[i];
            }
        }
        GContext->Unmap(GVertexRing.Buffer, 0);
    }

    // an index buffer: a kept one in place, or the indices copied into the ring
    ID3D11Buffer* IndexBuffer = nullptr;
    UINT IndexStart = 0, IndexOffset = 0;
    if (geometry.IndexData)
    {
        if (geometry.IndexBuffer)
        {
            IndexBuffer = static_cast<FBuffer*>(geometry.IndexBuffer)->Buffer;
            IndexOffset = geometry.FirstIndex * geometry.IndexSize;
        }
        else
        {
            const UINT Bytes = Count * geometry.IndexSize;
            UINT Offset;
            uint8_t* Memory;
            if (!RingMap(GIndexRing, (Bytes + 3) & ~3u, Offset, Memory))
                return;
            memcpy(Memory, geometry.IndexData, Bytes);
            GContext->Unmap(GIndexRing.Buffer, 0);
            IndexBuffer = GIndexRing.Buffer;
            IndexStart = Offset / geometry.IndexSize;
        }
    }

    GContext->IASetInputLayout(nullptr);
    GContext->IASetPrimitiveTopology(Topology);
    const float ScaleX = TexelsPerPixelX(), ScaleY = TexelsPerPixelY();
    const float ViewW = GViewportW * ScaleX, ViewH = GViewportH * ScaleY;
    LogDrawSize("draw", ScaleX, ScaleY, ViewW, ViewH);
    const D3D11_VIEWPORT Viewport = {GViewportX * ScaleX, GViewportY * ScaleY, ViewW, ViewH, 0.f, 1.f};
    GContext->RSSetViewports(1, &Viewport);
    GContext->RSSetState(RasterState(state.Cull, state.ZBias));
    GContext->OMSetDepthStencilState(DepthState(state), state.StencilRef & 0xff);
    // draws that write the motion vectors (opaque, written to the depth, with a perspective: the world, not the hud) use the shader
    // variant that does; any other draw into the world's image leaves them as they are
    const bool Perspective = state.Matrix[3] != 0.f || state.Matrix[7] != 0.f || state.Matrix[11] != 0.f;
    // a blended one (not Invisible, which draws nothing) writes how much it covers the pixel to the reactive mask instead
    const bool WriteVelocity = GVelocityBound && Perspective && state.BlendMode == Blend::Opaque && state.DepthWrite;
    // only what is really see-through counts: the lightmap and shadow passes (modulate, darken) would mark the whole level
    const bool Reactive = GVelocityBound && Perspective && (state.BlendMode == Blend::Alpha || state.BlendMode == Blend::Add || state.BlendMode == Blend::Premultiplied
        || state.BlendMode == Blend::Screen || state.BlendMode == Blend::AlphaAdd);
    const bool VelocityShader = WriteVelocity || Reactive;
    GContext->OMSetBlendState(GVelocityBound ? GBlendStatesVel[WriteVelocity ? 1 : Reactive ? 2 : 0][static_cast<int>(state.BlendMode)] : GBlendStates[static_cast<int>(state.BlendMode)], nullptr, 0xffffffff);
    GContext->VSSetShader(VelocityShader ? GSceneVSVel : GSceneVS, nullptr, 0);
    GContext->PSSetShader(VelocityShader ? GScenePSVel : GScenePS, nullptr, 0);

    VertexUniforms VU;
    memcpy(VU.Matrix, state.Matrix, sizeof(VU.Matrix));
    // xbox pixel centres sit on whole coordinates and d3d11's on halves: move everything half a pixel right and down
    for (int Col = 0; Col < 4; Col++)
    {
        VU.Matrix[Col * 4 + 0] += VU.Matrix[Col * 4 + 3] / ViewW;
        VU.Matrix[Col * 4 + 1] -= VU.Matrix[Col * 4 + 3] / ViewH;
    }
    // temporal AA shifts the world's draws by a different fraction of a pixel each frame; 2D draws (no perspective) stay put
    if ((state.Matrix[3] != 0.f || state.Matrix[7] != 0.f || state.Matrix[11] != 0.f) && TemporalActive() && FrameSizedTarget())
    {
        const float JitterX = 2.f * GJitterX / ViewW, JitterY = 2.f * GJitterY / ViewH;
        for (int Col = 0; Col < 4; Col++)
        {
            VU.Matrix[Col * 4 + 0] += VU.Matrix[Col * 4 + 3] * JitterX;
            VU.Matrix[Col * 4 + 1] -= VU.Matrix[Col * 4 + 3] * JitterY;
        }
    }
    // the motion vectors' matrices: without the half pixel shift and the jitter, which would be seen as motion
    memcpy(VU.VelCur, state.Matrix, sizeof(VU.VelCur));
    memcpy(VU.VelPrev, state.PrevMatrix, sizeof(VU.VelPrev));
    memset(VU.VelParam, 0, sizeof(VU.VelParam));
    VU.VelParam[0] = Reactive ? 1.f : 0.f;
    memcpy(VU.Tint, state.Tint, sizeof(VU.Tint));
    SplitUV(state.UV, VU.UVU, VU.UVV);
    SplitUV(state.UV2, VU.BU, VU.BV);
    SplitUV(state.MaskUV, VU.MU, VU.MV);
    SplitUV(state.EmissiveUV, VU.EU, VU.EV);
    SplitUV(state.EmissiveMaskUV, VU.EMU, VU.EMV);
    SplitUV(state.CubeMaskUV, VU.CMU, VU.CMV);
    SplitUV(state.DetailUV, VU.DU, VU.DV);
    SplitUV(state.OpacityUV, VU.OU, VU.OV);
    SplitUV(state.BumpUV, VU.BMU, VU.BMV);
    SplitUV(state.SpecMaskUV, VU.SMU, VU.SMV);
    UpdateConstants(GVertexUniforms, &VU, sizeof(VU));

    // a combiner whose second input did not resolve falls back to its first
    const int CombineOp = state.Texture2 ? state.CombineOp : -1;
    FragmentUniforms FU = {state.AlphaRef, state.Texture != nullptr, state.Lightmap != nullptr, state.Modulate2X,
        CombineOp, state.AlphaOp, state.InvertMask, state.MaskTexture != nullptr, state.CombineScale,
        state.FogStart, state.FogEnd, state.Fog, {state.FogColor[0], state.FogColor[1], state.FogColor[2], 1.f},
        state.Emissive != nullptr, state.EmissiveMask != nullptr, state.Cube != nullptr, state.CubeMask != nullptr,
        state.ProjectorFB, state.ProjectorBase, state.Gradient != nullptr, state.Texture2 != nullptr, state.EnvTexture != nullptr, state.TerrainWeight, state.Detail != nullptr, state.Opacity != nullptr, state.IgnoreTextureAlpha, state.MaskSource, state.MaskConstant, state.ParticleMode,
        state.DiffuseEnv != nullptr, state.DiffuseEnvCube, state.DiffuseEnvOp, state.Bump != nullptr, state.BumpScale, state.BumpLuma, state.LumaScale, state.LumaOffset,
        state.SpecEnv != nullptr, state.SpecEnvCube, state.SpecOp, state.SpecBumpScale, state.SpecLumaScale, state.SpecLumaOffset, state.SpecMask != nullptr, state.SpecMaskFromBase,
        state.EmissiveColorEnable, state.EmissiveColor[0], state.EmissiveColor[1], state.EmissiveColor[2], state.MaskEmission};
    uint8_t FUBytes[FragmentUniformBytes] = {};
    memcpy(FUBytes, &FU, sizeof(FU));
    UpdateConstants(GFragmentUniforms, FUBytes, FragmentUniformBytes);

    // the textures by the slots the shader reads them from, and the sampler each is read with
    ID3D11ShaderResourceView* Views[FragmentTextureSlots] = {};
    ID3D11SamplerState* Samplers[FragmentSamplerSlots];
    for (int i = 0; i < FragmentSamplerSlots; i++)
        Samplers[i] = GSamplers[0];
    auto Bind = [&](void* Handle, int Slot, int Sampler) {
        if (!Handle)
            return;
        Views[Slot] = AsTexture(Handle)->View;
        if (Slot < FragmentSamplerSlots)
            Samplers[Slot] = GSamplers[Sampler];
    };
    Bind(state.Texture, 0, (state.ClampU ? 1 : 0) | (state.ClampV ? 2 : 0));
    Bind(state.Detail, 10, 0);
    Bind(state.Opacity, 11, 0);
    if (state.DiffuseEnv)
        Bind(state.DiffuseEnv, state.DiffuseEnvCube ? 13 : 12, 3);
    Bind(state.Bump, 14, 0);
    if (state.SpecEnv)
    {
        // the specular stage shares the env samplers (clamped) and the bump one (wrapped) for its mask
        Views[state.SpecEnvCube ? 16 : 15] = AsTexture(state.SpecEnv)->View;
        Samplers[12] = GSamplers[3];
        Samplers[13] = GSamplers[3];
        Samplers[14] = GSamplers[0];
    }
    if (state.SpecMask)
        Views[17] = AsTexture(state.SpecMask)->View;
    Bind(state.Lightmap, 1, 3);
    Bind(state.Texture2, 2, 0);
    Bind(state.MaskTexture, 3, state.TerrainWeight ? 3 : 0);
    Bind(state.Emissive, 4, 0);
    Bind(state.EmissiveMask, 5, 0);
    Bind(state.Cube, 6, 3);
    Bind(state.CubeMask, 7, 0);
    Bind(state.Gradient, 8, 3);
    Bind(state.EnvTexture, 9, 0);
    GContext->PSSetShaderResources(0, FragmentTextureSlots, Views);
    GContext->PSSetSamplers(0, FragmentSamplerSlots, Samplers);

    // the fixed function vertex work
    const VertexWork& W = state.Work;
    static WorkUniforms WU;
    WU = WorkUniforms();
    memcpy(WU.L2W, W.LocalToWorld, sizeof(WU.L2W));
    memcpy(WU.L2C, W.LocalToCamera, sizeof(WU.L2C));
    memcpy(WU.C2W, W.CameraToWorld, sizeof(WU.C2W));
    memcpy(WU.Eye, W.Eye, 12);
    memcpy(WU.GlobalColor, W.GlobalColor, 16);
    memcpy(WU.Ambient, W.Ambient, 12);
    WU.Flags0[0] = W.ColorSource;
    WU.Flags0[1] = W.Lit;
    WU.Flags0[2] = W.Lit && W.StaticAdd;
    WU.Flags0[3] = W.Lit ? W.NumLights : 0;
    WU.Flags1[0] = W.Terrain;
    WU.Flags1[1] = state.ProjectorFB >= 0 ? W.Projector : 0;
    WU.Flags1[2] = W.Projector == 2 && W.ProjectorAtten;
    WU.Flags1[3] = W.CubeReflect;
    WU.Flags2[0] = W.CubeReflect && W.CubeGen.On;
    WU.Flags2[1] = W.DiffuseGen.On;
    WU.Flags2[2] = W.SpecGen.On;
    WU.Flags2[3] = W.CoordsGen.On;
    WU.Flags3[0] = W.CoordsGen.On && W.CoordsToRefl;
    WU.Flags3[1] = W.UVSplit;
    memcpy(WU.Terrain, W.TerrainU, 16);
    memcpy(WU.Terrain + 4, W.TerrainV, 16);
    memcpy(WU.Proj + 0, W.ProjS, 16);
    memcpy(WU.Proj + 4, W.ProjT, 16);
    memcpy(WU.Proj + 8, W.ProjQ, 16);
    memcpy(WU.Proj + 12, W.GradS, 16);
    memcpy(WU.Proj + 16, W.GradT, 16);
    memcpy(WU.Proj + 20, W.ProjectorAxis, 12);
    // per generator: its flags, then its matrix's columns (identity without one)
    const EnvGen* Gens[4] = {&W.CubeGen, &W.DiffuseGen, &W.SpecGen, &W.CoordsGen};
    for (int g = 0; g < 4; g++)
    {
        float* Out = WU.Gen + g * 16;
        Out[0] = Gens[g]->Normal ? 1.f : 0.f;
        Out[1] = Gens[g]->World ? 1.f : 0.f;
        Out[2] = Gens[g]->Sphere ? 1.f : 0.f;
        for (int Col = 0; Col < 3; Col++)
            for (int Row = 0; Row < 3; Row++)
                Out[4 + Col * 4 + Row] = Gens[g]->HasMatrix ? Gens[g]->Matrix[Row * 3 + Col] : (Row == Col ? 1.f : 0.f);
    }
    const float EnvUV[8] = {W.EnvUV[0], W.EnvUV[1], W.EnvUV[2], W.EnvUV[3], W.EnvUV[4], W.EnvUV[5], 0.f, 0.f};
    memcpy(WU.EnvUV, EnvUV, sizeof(EnvUV));
    // per light: position and type, direction and range, spot direction and cos theta, colour and cos phi, falloff
    for (int i = 0; i < WU.Flags0[3]; i++)
    {
        const Light& L = W.Lights[i];
        const float Rows[20] = {L.Position[0], L.Position[1], L.Position[2], static_cast<float>(L.Type),
            L.Direction[0], L.Direction[1], L.Direction[2], L.Range,
            L.SpotDirection[0], L.SpotDirection[1], L.SpotDirection[2], L.CosTheta,
            L.Color[0], L.Color[1], L.Color[2], L.CosPhi,
            L.A0, L.A1, L.A2, 0.f};
        memcpy(WU.Lights + i * 20, Rows, sizeof(Rows));
    }
    UpdateConstants(GWorkUniforms, &WU, sizeof(WU));

    // the shader fetches each input from its stream by the vertex number
    AttribDesc Attribs[AttribCount] = {};
    for (int a = 0; a < AttribCount; a++)
    {
        const AttribSource& From = geometry.Attribs[a];
        if (From.Type == AttribType::None || From.Stream >= geometry.NumStreams)
            continue;
        Attribs[a].Type = From.Type == AttribType::Float2 ? 1 : From.Type == AttribType::Float3 ? 2 : 3;
        Attribs[a].Stream = From.Stream;
        Attribs[a].Offset = From.Offset + static_cast<int>(RingBase[From.Stream]);
        Attribs[a].Stride = geometry.Streams[From.Stream].Stride;
    }
    UpdateConstants(GAttribBuffer, Attribs, sizeof(Attribs));

    ID3D11Buffer* VertexConstants[3] = {GVertexUniforms, GWorkUniforms, GAttribBuffer};
    GContext->VSSetConstantBuffers(0, 3, VertexConstants);
    GContext->PSSetConstantBuffers(0, 1, &GFragmentUniforms);
    GContext->VSSetShaderResources(0, MaxStreams, StreamViews);

    if (!geometry.IndexData)
    {
        GContext->Draw(Count, geometry.FirstVertex);
        return;
    }
    GContext->IASetIndexBuffer(IndexBuffer, geometry.IndexSize == 4 ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT, IndexOffset);
    GContext->DrawIndexed(Count, IndexStart, geometry.BaseVertex);
}

// ---- hardware shader programs ----
// a material's own vs.1.x and ps.1.x text, translated to HLSL (HardwareShaderHlsl.cpp). the vertex stage reads rows of
// input registers the engine built, as 32 bit words from the vertex ring; there is no input layout.

namespace {

struct FHwProgram
{
    ID3D11VertexShader* VS = nullptr;
    ID3D11PixelShader* PS = nullptr;
    // the program again with the motion vectors' output, translated and compiled when a draw first writes them
    ID3D11VertexShader* VelVS = nullptr;
    ID3D11PixelShader* VelPS = nullptr;
    bool VelFailed = false;
    std::string VertexText, PixelText, Macros;
    unsigned CubeStages = 0;
};

// the cbuffers, as HardwareShaderHlsl.h lays them out
struct HwVertexConstants { float C[96 * 4]; int InputCount; int InputBase; float HalfPixel[2]; float Jitter[2]; float JitterPad[2];
    float CP[96 * 4];     // the constants as the frame before had them (the motion vectors' second run of the program)
    int PrevRegister;     // the input register a skinned mesh's last positions replace in that run, or -1
    int PrevBase;         // where those positions start in the input words, four floats a row
    int PrevPad[2]; };
struct HwPixelConstants { float C[8 * 4]; float AlphaRef[4]; int Linear[4]; float Bump[4]; float TexScaleX[4]; float TexScaleY[4]; float Fog[4]; float FogColor[4]; };

// the distance fog of a hardware program's draw: its start, end and on, and the colour by how the program blends (an added draw fogs to black, a
// multiplied one to white, or grey for the 2x), as the fixed function fog that Direct3D 8 put on after the program did
inline void HwFogConstants(const port::gfx::HwDrawState& State, float Fog[4], float FogColor[4])
{
    Fog[0] = State.Base.FogStart;
    Fog[1] = State.Base.FogEnd;
    Fog[2] = State.Base.Fog ? 1.f : 0.f;
    Fog[3] = 0.f;
    float R = State.Base.FogColor[0], G = State.Base.FogColor[1], B = State.Base.FogColor[2];
    if (State.BlendEnable)
    {
        // the engine's (Direct3D's) numbering: 1 zero, 2 one, 3 source colour, 9 destination colour
        if (State.DestBlend == 2)
            R = G = B = 0.f;
        else if (State.SrcBlend == 9 && State.DestBlend == 3)
            R = G = B = 0.5f;
        else if ((State.SrcBlend == 9 && State.DestBlend == 1) || (State.SrcBlend == 1 && State.DestBlend == 3))
            R = G = B = 1.f;
    }
    FogColor[0] = R;
    FogColor[1] = G;
    FogColor[2] = B;
    FogColor[3] = 1.f;
}
static_assert(sizeof(HwVertexConstants) % 16 == 0 && sizeof(HwPixelConstants) % 16 == 0, "constant buffers come in whole registers");

ID3D11Buffer* GHwVertexConstants;
ID3D11Buffer* GHwPixelConstants;
std::map<uint32_t, ID3D11BlendState*> GHwBlendStates;
ID3D11ShaderResourceView* GEmptyView;
ID3D11ShaderResourceView* GEmptyCubeView;

// the engine's blend numbering is D3D's, which is D3D11's for the factors a material uses
D3D11_BLEND HwBlendFactor(int Value)
{
    return Value >= 1 && Value <= 11 ? static_cast<D3D11_BLEND>(Value) : D3D11_BLEND_ONE;
}

// Velocity as for MakeBlendState
ID3D11BlendState* HwBlendState(const HwDrawState& S, int Velocity)
{
    const uint32_t Key = (S.BlendEnable ? 1u : 0u) | (static_cast<uint32_t>(S.SrcBlend & 255) << 1) | (static_cast<uint32_t>(S.DestBlend & 255) << 9) |
        (static_cast<uint32_t>(Velocity) << 17);
    auto Found = GHwBlendStates.find(Key);
    if (Found != GHwBlendStates.end())
        return Found->second;
    ID3D11BlendState* State = MakeBlendState(S.BlendEnable, HwBlendFactor(S.SrcBlend), HwBlendFactor(S.DestBlend), Velocity);
    GHwBlendStates[Key] = State;
    return State;
}

// a stage with no texture reads (0, 0, 0, 1) as on d3d9, not the texture the last draw left bound
void MakeEmptyTextures()
{
    static const uint32_t Black = 0xff000000;
    D3D11_TEXTURE2D_DESC Desc = {};
    Desc.Width = Desc.Height = 1;
    Desc.MipLevels = 1;
    Desc.ArraySize = 1;
    Desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    Desc.SampleDesc.Count = 1;
    Desc.Usage = D3D11_USAGE_IMMUTABLE;
    Desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA Data[6];
    for (D3D11_SUBRESOURCE_DATA& Face : Data)
    {
        Face.pSysMem = &Black;
        Face.SysMemPitch = 4;
        Face.SysMemSlicePitch = 0;
    }
    ID3D11Texture2D* Texture = nullptr;
    if (SUCCEEDED(GDevice->CreateTexture2D(&Desc, Data, &Texture)))
    {
        GDevice->CreateShaderResourceView(Texture, nullptr, &GEmptyView);
        Texture->Release();
    }
    Desc.ArraySize = 6;
    Desc.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE;
    Texture = nullptr;
    if (SUCCEEDED(GDevice->CreateTexture2D(&Desc, Data, &Texture)))
    {
        GDevice->CreateShaderResourceView(Texture, nullptr, &GEmptyCubeView);
        Texture->Release();
    }
}

// the start of a text on one line, for the log
std::string Flattened(const char* Text)
{
    std::string Out;
    for (int i = 0; Text && Text[i] && Out.size() < 160; i++)
        Out += (Text[i] == '\n' || Text[i] == '\r') ? ' ' : Text[i];
    return Out;
}

}

void* CreateHwProgram(const char* vertexText, const char* pixelText, const char* macros, unsigned cubeStages, unsigned colorInputs)
{
    if (!GDevice)
        return nullptr;
    std::string Source;
    if (!TranslateHardwareShaderHlsl(vertexText ? vertexText : "", pixelText ? pixelText : "", macros ? macros : "", cubeStages, Source))
    {
        // the engine draws the material with its stand-in
        LogError("hardware shader not translated. vertex: %s | pixel: %s\n", Flattened(vertexText).c_str(), Flattened(pixelText).c_str());
        return nullptr;
    }
    ID3DBlob* VertexCode = CompileShader(Source.c_str(), "vsmain", "vs_5_0");
    ID3DBlob* PixelCode = CompileShader(Source.c_str(), "fsmain", "ps_5_0");
    FHwProgram* Program = nullptr;
    if (VertexCode && PixelCode)
    {
        Program = new FHwProgram;
        Program->VertexText = vertexText ? vertexText : "";
        Program->PixelText = pixelText ? pixelText : "";
        Program->Macros = macros ? macros : "";
        Program->CubeStages = cubeStages;
        if (FAILED(GDevice->CreateVertexShader(VertexCode->GetBufferPointer(), VertexCode->GetBufferSize(), nullptr, &Program->VS))
            || FAILED(GDevice->CreatePixelShader(PixelCode->GetBufferPointer(), PixelCode->GetBufferSize(), nullptr, &Program->PS)))
        {
            SafeRelease(Program->VS);
            SafeRelease(Program->PS);
            delete Program;
            Program = nullptr;
        }
    }
    if (!Program)
        LogError("the hardware shader that failed to build was translated to:\n%s\n", Source.c_str());
    SafeRelease(VertexCode);
    SafeRelease(PixelCode);
    return Program;
}

// the motion vector variant of a program, made the first time a draw wants it; false when it cannot be (that draw then writes none)
bool EnsureHwVelocity(FHwProgram* Program)
{
    if (Program->VelVS && Program->VelPS)
        return true;
    if (Program->VelFailed)
        return false;
    std::string Source;
    bool Ok = false;
    if (TranslateHardwareShaderHlsl(Program->VertexText, Program->PixelText, Program->Macros, Program->CubeStages, Source, false, true))
    {
        ID3DBlob* VertexCode = CompileShader(Source.c_str(), "vsmain", "vs_5_0");
        ID3DBlob* PixelCode = CompileShader(Source.c_str(), "fsmain", "ps_5_0");
        Ok = VertexCode && PixelCode
            && SUCCEEDED(GDevice->CreateVertexShader(VertexCode->GetBufferPointer(), VertexCode->GetBufferSize(), nullptr, &Program->VelVS))
            && SUCCEEDED(GDevice->CreatePixelShader(PixelCode->GetBufferPointer(), PixelCode->GetBufferSize(), nullptr, &Program->VelPS));
        SafeRelease(VertexCode);
        SafeRelease(PixelCode);
    }
    if (!Ok)
    {
        SafeRelease(Program->VelVS);
        SafeRelease(Program->VelPS);
        Program->VelFailed = true;
    }
    return Ok;
}

int HwProgramInputCount(void* program)
{
    return 0;
}

bool SupportsHwStreams()
{
    return false;
}

bool SupportsGpuSkin()
{
    return false;
}

void DrawHwStreams(const HwDrawState& state, Prim prim, const Stream* streams, int numStreams, const HwInput* inputs, int numInputs,
    int firstVertex, int vertexCount, const uint32_t* indices, int indexCount, void* keptIndices16)
{
}

void DrawHw(const HwDrawState& state, Prim prim, const float* inputs, int vertexCount, int inputsPerVertex, const uint32_t* indices, int indexCount,
    void* keptInputs, void* keptIndices16)
{
    FHwProgram* Program = static_cast<FHwProgram*>(state.Program);
    if (!GContext || !Program || !Program->VS || !Program->PS || vertexCount <= 0 || inputsPerVertex <= 0 || (indices && indexCount <= 0))
        return;
    if (!GHwVertexConstants)
    {
        GHwVertexConstants = MakeConstantBuffer(sizeof(HwVertexConstants));
        GHwPixelConstants = MakeConstantBuffer(sizeof(HwPixelConstants));
        MakeEmptyTextures();
    }
    ApplyTarget();

    D3D11_PRIMITIVE_TOPOLOGY Topology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
    switch (prim)
    {
    case Prim::Points: Topology = D3D11_PRIMITIVE_TOPOLOGY_POINTLIST; break;
    case Prim::Lines: Topology = D3D11_PRIMITIVE_TOPOLOGY_LINELIST; break;
    case Prim::LineStrip: Topology = D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP; break;
    case Prim::Triangles: Topology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST; break;
    case Prim::TriangleStrip: Topology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP; break;
    }

    // the input rows go into the vertex ring, and the indices (as 32 bit) into the index ring
    const UINT InputBytes = static_cast<UINT>(vertexCount) * static_cast<UINT>(inputsPerVertex) * 16u;
    UINT InputOffset;
    uint8_t* Memory;
    // the same choice as the scene shader's: opaque draws that write depth into the world's image write the motion vectors
    const bool WantsVelocity = GVelocityBound && (state.BlendEnable || state.Base.DepthWrite) && EnsureHwVelocity(Program);
    const bool WriteVelocity = WantsVelocity && !state.BlendEnable;
    const bool Reactive = WantsVelocity && state.BlendEnable;
    const bool VelocityShader = WriteVelocity || Reactive;
    // the last positions of a skinned mesh, a row a vertex, go in the ring right after the inputs, in the same piece so a wrap cannot split them
    const bool PrevRows = WriteVelocity && state.HasPrev && state.PrevPositions && state.PrevPositionRegister >= 0;
    const UINT PrevBytes = PrevRows ? static_cast<UINT>(vertexCount) * 16u : 0u;
    if (!RingMap(GVertexRing, InputBytes + PrevBytes, InputOffset, Memory))
        return;
    memcpy(Memory, inputs, InputBytes);
    if (PrevRows)
        memcpy(Memory + InputBytes, state.PrevPositions, PrevBytes);
    GContext->Unmap(GVertexRing.Buffer, 0);
    const UINT PrevOffset = InputOffset + InputBytes;
    UINT IndexStart = 0;
    if (indices)
    {
        UINT IndexOffset;
        if (!RingMap(GIndexRing, static_cast<UINT>(indexCount) * 4u, IndexOffset, Memory))
            return;
        memcpy(Memory, indices, static_cast<size_t>(indexCount) * 4u);
        GContext->Unmap(GIndexRing.Buffer, 0);
        IndexStart = IndexOffset / 4u;
    }

    GContext->IASetInputLayout(nullptr);
    GContext->IASetPrimitiveTopology(Topology);
    const float ScaleX = TexelsPerPixelX(), ScaleY = TexelsPerPixelY();
    const float ViewW = GViewportW * ScaleX, ViewH = GViewportH * ScaleY;
    LogDrawSize("hw", ScaleX, ScaleY, ViewW, ViewH);
    const D3D11_VIEWPORT Viewport = {GViewportX * ScaleX, GViewportY * ScaleY, ViewW, ViewH, 0.f, 1.f};
    GContext->RSSetViewports(1, &Viewport);
    GContext->RSSetState(RasterState(state.Base.Cull, state.Base.ZBias));
    GContext->OMSetDepthStencilState(DepthState(state.Base), state.Base.StencilRef & 0xff);
    GContext->OMSetBlendState(HwBlendState(state, GVelocityBound ? (WriteVelocity ? 2 : Reactive ? 3 : 1) : 0), nullptr, 0xffffffff);
    GContext->VSSetShader(VelocityShader ? Program->VelVS : Program->VS, nullptr, 0);
    GContext->PSSetShader(VelocityShader ? Program->VelPS : Program->PS, nullptr, 0);

    HwVertexConstants VC = {};
    memcpy(VC.C, state.VertexConstants, sizeof(VC.C));
    VC.InputCount = inputsPerVertex;
    VC.InputBase = static_cast<int>(InputOffset / 4u);
    VC.HalfPixel[0] = 1.f / ViewW;
    VC.HalfPixel[1] = 1.f / ViewH;
    // the program's second run, on last frame's constants (without any, on this frame's: no motion of its own)
    memcpy(VC.CP, state.HasPrev ? state.PrevVertexConstants : state.VertexConstants, sizeof(VC.CP));
    VC.PrevRegister = PrevRows ? state.PrevPositionRegister : -1;
    VC.PrevBase = static_cast<int>(PrevOffset / 4u);
    VC.PrevPad[0] = Reactive ? 1 : 0;
    if (TemporalActive() && FrameSizedTarget())
    {
        // the shader adds this to draws that have a perspective projection (clip w other than one)
        VC.Jitter[0] = 2.f * GJitterX / ViewW;
        VC.Jitter[1] = 2.f * GJitterY / ViewH;
    }
    UpdateConstants(GHwVertexConstants, &VC, sizeof(VC));
    HwPixelConstants PC = {};
    memcpy(PC.C, state.PixelConstants, sizeof(PC.C));
    HwFogConstants(state, PC.Fog, PC.FogColor);
    PC.AlphaRef[0] = state.Base.AlphaRef;
    memcpy(PC.Linear, state.Linear, sizeof(PC.Linear));
    memcpy(PC.Bump, state.BumpScale, sizeof(PC.Bump));
    // texel addressed coordinates are in the engine's pixels, and a supersampled target has more texels than that
    for (int i = 0; i < 4; i++)
    {
        PC.TexScaleX[i] = state.Textures[i] ? AsTexture(state.Textures[i])->ScaleX : 1.f;
        PC.TexScaleY[i] = state.Textures[i] ? AsTexture(state.Textures[i])->ScaleY : 1.f;
    }
    UpdateConstants(GHwPixelConstants, &PC, sizeof(PC));
    GContext->VSSetConstantBuffers(0, 1, &GHwVertexConstants);
    GContext->PSSetConstantBuffers(1, 1, &GHwPixelConstants);
    GContext->VSSetShaderResources(8, 1, &GVertexRing.View);

    ID3D11ShaderResourceView* Views[4];
    ID3D11SamplerState* Samplers[4];
    for (int i = 0; i < 4; i++)
    {
        Views[i] = state.Textures[i] ? AsTexture(state.Textures[i])->View : (state.CubeStages & (1u << i)) ? GEmptyCubeView : GEmptyView;
        Samplers[i] = GSamplers[(state.ClampU[i] ? 1 : 0) | (state.ClampV[i] ? 2 : 0)];
    }
    GContext->PSSetShaderResources(0, 4, Views);
    GContext->PSSetSamplers(0, 4, Samplers);

    if (indices)
    {
        GContext->IASetIndexBuffer(GIndexRing.Buffer, DXGI_FORMAT_R32_UINT, 0);
        GContext->DrawIndexed(static_cast<UINT>(indexCount), IndexStart, 0);
    }
    else
        GContext->Draw(static_cast<UINT>(vertexCount), 0);
}

void BeginQuery(int slot)
{
    if (slot < 0 || slot >= MaxQueries)
        return;
    if (!GQueries[slot])
    {
        D3D11_QUERY_DESC Desc = {D3D11_QUERY_OCCLUSION, 0};
        GDevice->CreateQuery(&Desc, &GQueries[slot]);
    }
    if (!GQueries[slot])
        return;
    GContext->Begin(GQueries[slot]);
    GQueryIssued[slot] = false;
    GActiveQuery = slot;
}

void EndQuery()
{
    if (GActiveQuery < 0)
        return;
    GContext->End(GQueries[GActiveQuery]);
    GQueryIssued[GActiveQuery] = true;
    GActiveQuery = -1;
}

bool QueryResult(int slot, unsigned& samples)
{
    if (slot < 0 || slot >= MaxQueries || !GQueries[slot] || !GQueryIssued[slot])
        return false;
    UINT64 Count = 0;
    if (GContext->GetData(GQueries[slot], &Count, sizeof(Count), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK)
        return false;
    samples = static_cast<unsigned>(Count);
    return true;
}

void EndFrame(bool show)
{
    if (!GContext)
        return;
    GHistoryReset = false;
    if (show)
        PresentImage();
}

// the game draws on its own thread: no frame memory, and jobs run at once
void* FrameAlloc(int bytes)
{
    return nullptr;
}

void RunJob(void (*fn)(void*), void* arg)
{
    fn(arg);
}

void WaitJobs() {}

}
