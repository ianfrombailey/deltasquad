// the windows graphics backend in Vulkan, behind PortGfx.h. it does what D3D11Gfx.cpp does, in the same order: the game draws into
// an image of its own size, the anti-aliasing and upscaling passes run on that, and at the end of a frame the image is scaled into
// the window with black bars. SDL makes the window (with SDL_WINDOW_VULKAN) and the surface; its events are served by WinApp.cpp's
// thread.
//
// the shaders are the same HLSL as the Direct3D backend's (VulkanShaders.h, and D3D11Shaders.h and D3D11PostShaders.h for the blit
// and post passes), compiled to SPIR-V by shaderc's HLSL front end when the game starts. the vertex stage still pulls its vertices
// from buffers by vertex number, as Direct3D's does: there is no vertex input state.
//
// needs Vulkan 1.3 (dynamic rendering, synchronization2, and the dynamic state of the 1.3 core). Direct3D's viewport, winding and
// pixel centres are kept with a viewport of negative height, so the shaders and matrices are the ones Direct3D drew with.
//
// DELTASQUAD_VK_VALIDATION=1 turns on the Khronos validation layer (when installed) and writes its messages to vulkan.log.
// DELTASQUAD_VK_DEVICE=n picks the nth GPU of the list the log prints at start.
//
// this file must not include Core.h: windows.h, which SDL's window header pulls in, clashes with the engine's names.
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <SDL_syswm.h>
#include <SDL_vulkan.h>
#include <vulkan/vulkan.h>
#include <shaderc/shaderc.h>
#ifdef _WIN32
#include <windows.h>
#include <dxgi1_6.h>
#endif
#include <algorithm>
#include <chrono>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <thread>
#include <unordered_map>
#include <tuple>
#include <vector>
#include "D3D11Shaders.h"
#include "D3D11PostShaders.h"
#include "VulkanShaders.h"
#include "HardwareShaderHlsl.h"
// windows.h has a function called DrawState and renames it DrawStateA. the engine's DrawState (PortGfx.h) must keep its own
// name, or Draw is built under a name the rest of the engine does not look for.
#ifdef DrawState
#undef DrawState
#endif
#include "PortGfx.h"
#include "PortUpscaler.h"
#include "PortParallel.h"
#include "PortProfile.h"
#include "ffx/api/include/ffx_api.h"
#include "ffx/api/include/ffx_api_types.h"
#include "ffx/api/include/vk/ffx_api_vk.h"
#include "ffx/upscalers/include/ffx_upscale.h"
#include "WinHost.h"

namespace port::gfx::vulkan {
namespace {

// errors go to the console and to vulkan.log, since a console window may close with the game
void LogError(const char* Format, ...)
{
    char Text[8192];
    va_list Args;
    va_start(Args, Format);
    vsnprintf(Text, sizeof(Text), Format, Args);
    va_end(Args);
    fputs(Text, stderr);
    fflush(stderr);
    if (FILE* File = fopen("vulkan.log", "ab"))
    {
        fputs(Text, File);
        fclose(File);
    }
}

// the first failure of a Vulkan call is logged with where it happened
bool Check(VkResult Result, const char* What)
{
    if (Result == VK_SUCCESS)
        return true;
    LogError("Vulkan: %s failed (VkResult %d)\n", What, static_cast<int>(Result));
    return false;
}

constexpr int NumSlots = 2; // frames the cpu may record while the gpu draws the last

// ---- uniforms, as the shader's cbuffers lay them out (the same as the Direct3D backend's) ----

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
constexpr uint32_t FragmentUniformBytes = (sizeof(FragmentUniforms) + 15) & ~15u;

// the post passes' cbuffer (PostParams in D3D11PostShaders.h)
struct PostConstants { float Size[4]; float P0[4]; float P1[4]; float InvViewProj[16]; float PrevViewProj[16]; };
static_assert(sizeof(PostConstants) % 16 == 0, "constant buffers come in whole registers");

// the hardware shader programs' cbuffers, as HardwareShaderHlsl.h lays them out
struct HwVertexConstants { float C[96 * 4]; int InputCount; int InputBase; float HalfPixel[2]; float Jitter[2]; float JitterPad[2];
    float CP[96 * 4];     // the constants as the frame before had them (the motion vectors' second run of the program)
    int PrevRegister;     // the input register a skinned mesh's last positions replace in that run, or -1
    int PrevBase;         // where those positions start in the input words, four floats a row (three, in a direct draw)
    int PrevPad[2];       // [0]: the draw is blended; [1]: the rows of previous positions a direct draw has
    int DirectInfo[4];    // [0] not 0: the input registers are read from the streams' words (DrawHwStreams), as InDesc says
    int InDesc[16][4];    // per register: first word of vertex 0's value, words a vertex, 0 constant / 1 to 4 floats / 5 four bytes
    float InConst[16][4]; // the value of a constant register
};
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

// the shader wants a coordinate's u and v rows of the three by two matrix
void SplitUV(const float UV[6], float U[4], float V[4])
{
    U[0] = UV[0]; U[1] = UV[2]; U[2] = UV[4]; U[3] = 0.f;
    V[0] = UV[1]; V[1] = UV[3]; V[2] = UV[5]; V[3] = 0.f;
}

// ---- memory ----
// one vkAllocateMemory for every texture would pass the 4096 allocations a driver allows, so memory comes in blocks that are
// shared out first fit, one set of blocks for each memory type and for buffers against images (so the granularity between a
// linear and an optimal resource never matters).

struct FMemBlock
{
    VkDeviceMemory Memory = VK_NULL_HANDLE;
    VkDeviceSize Size = 0;
    void* Mapped = nullptr;
    std::vector<std::pair<VkDeviceSize, VkDeviceSize>> Free; // offset, size, in offset order
};

struct FAlloc
{
    VkDeviceMemory Memory = VK_NULL_HANDLE;
    VkDeviceSize Offset = 0;
    VkDeviceSize Size = 0;
    void* Mapped = nullptr;
    FMemBlock* Block = nullptr;
};

// ---- objects the game holds as handles ----

struct FImage
{
    VkImage Image = VK_NULL_HANDLE;
    VkImageView View = VK_NULL_HANDLE;      // what is sampled (a cube view for a cube texture) and drawn into
    VkImageView DepthView = VK_NULL_HANDLE; // a depth image only: the depth aspect alone, to be sampled
    FAlloc Memory;
    VkFormat Format = VK_FORMAT_UNDEFINED;
    int Width = 0, Height = 0, Mips = 1, Layers = 1;
    VkImageAspectFlags Aspect = VK_IMAGE_ASPECT_COLOR_BIT;
    VkImageLayout Layout = VK_IMAGE_LAYOUT_UNDEFINED; // every mip and layer is always in the same layout
};

struct FTexture
{
    FImage Img;
    int Mips = 1;
    bool Cube = false;
    bool IsTarget = false;
    // how many texels make a pixel of the size the engine knows this texture by (supersampled images are larger)
    float ScaleX = 1.f, ScaleY = 1.f;
};

// the depth and stencil image of the game's size is shared by the targets that size, so it is counted
struct FDepth
{
    FImage Img;
    int Refs = 1;
};

// a kept buffer of vertices or indices; the shader reads it as 32 bit words
struct FBuffer
{
    VkBuffer Buffer = VK_NULL_HANDLE;
    VkBufferView View = VK_NULL_HANDLE;
    FAlloc Memory;
};

struct FTarget
{
    FTexture Color;
    FDepth* Depth = nullptr;
    int Width = 0, Height = 0;
};

// what a draw is recorded into, per frame in flight
struct FSlot
{
    VkCommandPool Pool = VK_NULL_HANDLE;
    VkCommandBuffer Cmd = VK_NULL_HANDLE;
    // the poses the card makes for the frame's meshes are recorded here, and it is sent ahead of Cmd: compute cannot run inside a rendering,
    // and ending the rendering for each pose cost the frame its picture (flicker)
    VkCommandBuffer SkinCmd = VK_NULL_HANDLE;
    bool SkinOpen = false;
    VkFence Fence = VK_NULL_HANDLE;
    VkSemaphore ImageAvailable = VK_NULL_HANDLE;
    bool Submitted = false;
    // vertices, indices, uniforms and the staging of uploads, all in one mapped buffer that is filled from the start each frame
    VkBuffer Ring = VK_NULL_HANDLE;
    VkBufferView RingView = VK_NULL_HANDLE;
    FAlloc RingMemory;
    uint8_t* RingBase = nullptr;
    VkDeviceSize RingPosition = 0;
    std::vector<VkDescriptorPool> DescriptorPools;
    size_t DescriptorPoolIndex = 0;
    // what the game threw away while the gpu may still have been using it: freed once this slot's work is done
    std::vector<std::function<void()>> Garbage;
};

// ---- state ----

SDL_Window* GWindow;
VkInstance GInstance;
VkDebugUtilsMessengerEXT GMessenger;
VkSurfaceKHR GSurface;
VkPhysicalDevice GPhysical;
VkDevice GDevice;
VkQueue GQueue;
uint32_t GQueueFamily;
VkPhysicalDeviceProperties GProperties;
VkPhysicalDeviceMemoryProperties GMemoryProperties;
bool GPreciseOcclusion;
VkFormat GDepthFormat = VK_FORMAT_D32_SFLOAT_S8_UINT;
VkDeviceSize GRingSize = 128ull << 20;
VkDeviceSize GUniformAlignment = 256;

FSlot GSlots[NumSlots];
int GSlot;

VkSwapchainKHR GSwapchain;
VkFormat GSwapFormat = VK_FORMAT_B8G8R8A8_UNORM;
VkExtent2D GSwapExtent;
std::vector<VkImage> GSwapImages;
std::vector<VkImageView> GSwapViews;
std::vector<VkSemaphore> GRenderDone;
bool GSwapDirty = true;       // the swap chain is made again at the next present
bool GVSync = true;
bool GPresentModeImmediate;   // the swap chain was made for vsync off

// the game's image, and the depth buffer that goes with it
FTexture GImage;
FDepth* GDepth;
int GTargetWidth, GTargetHeight;

FTarget* GCurrentTarget;
int GViewportX, GViewportY, GViewportW, GViewportH;
// the brightness option: the client's gamma, applied as the picture is shown (1 changes nothing)
float GGamma = 1.f;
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
uint64_t GDisplayPollTick;
std::atomic<bool> GFullscreen{false};
VkQueryPool GQueryPool;
bool GQueryIssued[MaxQueries];
int GActiveQuery = -1;
bool GQueryOpen;                  // vkCmdBeginQuery was issued for GActiveQuery, inside the open rendering instance
uint64_t GSubmitCount;            // command buffers sent so far
uint64_t GQueryTag[MaxQueries];   // the command buffer a query ended in, as a number after GSubmitCount

// anti-aliasing and upscaling. the passes run on the game's image: before the 2D hud is drawn when SceneDone is called, else when
// the frame is shown. temporal AA also needs the scene camera, a snapshot of the scene's depth, and the last frame's result.
enum PostShaderId { PsCopy, PsFxaa, PsSmaaEdges, PsSmaaWeights, PsSmaaBlend, PsTaa, PsEasu, PsFinal, PsDown, PsVelFix, PsVelView, PsFsrCompose, PsCount };
const char* const PostEntries[PsCount] = { "CopyPS", "FxaaPS", "SmaaEdgesPS", "SmaaWeightsPS", "SmaaBlendPS", "TaaPS", "EasuPS", "FinalPS", "DownPS", "VelFixPS", "VelViewPS", "FsrComposePS" };
VkShaderModule GPostModules[PsCount];
bool GPostShaderFailed[PsCount];
int GAAMode;               // 0 off, 1 FXAA, 2 SMAA, 3 TAA
int GUpscaler;             // 0 bilinear, 1 FSR 1.0, 2 to 6 FSR 3.1 and 7 to 11 FSR 4 (native AA, quality, balanced, performance, ultra performance)
constexpr int FsrPresets = 5;
const float FsrRatios[FsrPresets] = {1.f, 1.5f, 1.7f, 2.f, 3.f}; // the render size's shrink in each direction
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
FImage GFsrOut;            // FSR's picture of the world, at the game's size
FTexture GFsrFinal;        // that with the hud over it
FTexture GHudBase;         // the render sized image as it was before the hud was drawn on it
FImage* GFsrWorld;         // this frame's FSR picture, when the world was upscaled
bool GRichDevice;          // the device was made with the features FidelityFX asks for
FTexture GAAOut;           // the FXAA or SMAA result
FTexture GEdges, GWeights; // SMAA's two working images
FTexture GHistory[2];      // temporal AA's last result and the one being made
int GHistoryCur;           // the one holding the newest result
bool GHistoryValid;
bool GHistoryReset;        // the history was dropped since the last frame was shown (a cut, a new level): an upscaler is told so
FImage GDepthSnap;         // a copy of the scene's depth, the depth aspect only
bool GDepthSnapTaken;      // this frame's depth was copied, before the first depth clear that follows the world
FTexture GVelocity;        // what the world wrote: rg the vector, b the reactive mask, a one where a vector was written (R16G16B16A16 float, the game's size)
FTexture GVelocityFinal;   // the same with the holes filled (VelFixPS), made once a frame when something wants it
bool GVelocityFinished;    // this frame's GVelocityFinal was tried
bool GVelocityFinalOk;     // and it holds the vectors
bool GMotionSetting;       // SetMotionVectors: keep them even without temporal AA
bool GIndependentBlend;    // the device can blend one attachment and not another (the motion vectors need it)
bool GVelocityOn;          // this frame's world draws also write them
bool GVelocityFresh;       // the first rendering instance of the frame that has them clears them
FTexture GUpscaled;        // EASU's result, the size of the picture in the window
int GUpscaledW, GUpscaledH;
float GCamVP[16], GPrevVP[16]; // world to clip, this frame's and last frame's
bool GCamValid, GPrevCamValid;
bool GSceneResolved;       // SceneDone ran the AA this frame, and the game's image holds its result
bool GTaaResolvedFrame;    // temporal AA made this frame's history
int GJitterIndex;
int GHwVelBuilt, GHwVelFailed; // hardware programs with and without a motion vector variant (only for the velocity log)
int GCamCalls;             // SetSceneCamera calls this frame (only for the velocity log)
int GDrawStat[8];          // draws by how they met the motion vectors (only for the velocity log): see LogCameraStep
float GJitterX, GJitterY;  // this frame's sub pixel shift, in pixels

// recording
bool GRendering;           // a dynamic rendering instance is open on the current command buffer
FImage* GRenderColor;
bool GRenderVelocity;      // the open rendering instance has the motion vectors as its second attachment
FImage* GRenderDepth;
bool GBuffersDirty;        // kept buffers were written by the transfer queue's copy, and need a barrier before they are read

constexpr int SceneTextureSlots = 18;
constexpr int SceneSamplerSlots = 15;

// ---- memory ----

struct FMemPool
{
    std::vector<FMemBlock*> Blocks;
};
std::map<std::pair<uint32_t, bool>, FMemPool> GMemPools;
std::vector<FMemBlock*> GDedicated;

int FindMemoryType(uint32_t TypeBits, VkMemoryPropertyFlags Wanted)
{
    for (uint32_t i = 0; i < GMemoryProperties.memoryTypeCount; i++)
    {
        if ((TypeBits & (1u << i)) && (GMemoryProperties.memoryTypes[i].propertyFlags & Wanted) == Wanted)
            return static_cast<int>(i);
    }
    return -1;
}

// room for Req. Mapped asks for memory the cpu writes through a pointer that stays valid; that and anything large gets its own
// allocation.
bool AllocMemory(const VkMemoryRequirements& Req, VkMemoryPropertyFlags Wanted, bool Linear, bool Mapped, FAlloc& Out)
{
    const int Type = FindMemoryType(Req.memoryTypeBits, Wanted);
    if (Type < 0)
        return false;
    constexpr VkDeviceSize BlockSize = 64ull << 20;
    auto NewBlock = [&](VkDeviceSize Size) -> FMemBlock* {
        VkMemoryAllocateInfo Info = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        Info.allocationSize = Size;
        Info.memoryTypeIndex = static_cast<uint32_t>(Type);
        FMemBlock* Block = new FMemBlock;
        if (vkAllocateMemory(GDevice, &Info, nullptr, &Block->Memory) != VK_SUCCESS)
        {
            delete Block;
            return nullptr;
        }
        Block->Size = Size;
        if (Mapped && vkMapMemory(GDevice, Block->Memory, 0, Size, 0, &Block->Mapped) != VK_SUCCESS)
        {
            vkFreeMemory(GDevice, Block->Memory, nullptr);
            delete Block;
            return nullptr;
        }
        return Block;
    };
    if (Mapped || Req.size > BlockSize / 4)
    {
        FMemBlock* Block = NewBlock(Req.size);
        if (!Block)
            return false;
        Block->Free.clear();
        GDedicated.push_back(Block);
        Out.Memory = Block->Memory;
        Out.Offset = 0;
        Out.Size = Req.size;
        Out.Mapped = Block->Mapped;
        Out.Block = Block;
        return true;
    }
    FMemPool& Pool = GMemPools[{static_cast<uint32_t>(Type), Linear}];
    for (int Attempt = 0; Attempt < 2; Attempt++)
    {
        for (FMemBlock* Block : Pool.Blocks)
        {
            for (size_t i = 0; i < Block->Free.size(); i++)
            {
                const VkDeviceSize Start = Block->Free[i].first, Size = Block->Free[i].second;
                const VkDeviceSize Aligned = (Start + Req.alignment - 1) & ~(Req.alignment - 1);
                if (Aligned + Req.size > Start + Size)
                    continue;
                // what is left before and after the allocation stays free
                const VkDeviceSize After = Start + Size - (Aligned + Req.size);
                if (Aligned > Start)
                {
                    Block->Free[i].second = Aligned - Start;
                    if (After > 0)
                        Block->Free.insert(Block->Free.begin() + static_cast<long>(i) + 1, {Aligned + Req.size, After});
                }
                else if (After > 0)
                    Block->Free[i] = {Aligned + Req.size, After};
                else
                    Block->Free.erase(Block->Free.begin() + static_cast<long>(i));
                Out.Memory = Block->Memory;
                Out.Offset = Aligned;
                Out.Size = Req.size;
                Out.Mapped = nullptr;
                Out.Block = Block;
                return true;
            }
        }
        FMemBlock* Block = NewBlock(BlockSize);
        if (!Block)
            return false;
        Block->Free.push_back({0, BlockSize});
        Pool.Blocks.push_back(Block);
    }
    return false;
}

void FreeMemory(FAlloc& Memory)
{
    FMemBlock* Block = Memory.Block;
    if (!Block)
        return;
    if (std::find(GDedicated.begin(), GDedicated.end(), Block) != GDedicated.end())
    {
        vkFreeMemory(GDevice, Block->Memory, nullptr);
        GDedicated.erase(std::remove(GDedicated.begin(), GDedicated.end(), Block), GDedicated.end());
        delete Block;
        Memory = FAlloc();
        return;
    }
    // back into the free list, joined to whatever is next to it
    auto& Free = Block->Free;
    size_t At = 0;
    while (At < Free.size() && Free[At].first < Memory.Offset)
        At++;
    Free.insert(Free.begin() + static_cast<long>(At), {Memory.Offset, Memory.Size});
    if (At + 1 < Free.size() && Free[At].first + Free[At].second == Free[At + 1].first)
    {
        Free[At].second += Free[At + 1].second;
        Free.erase(Free.begin() + static_cast<long>(At) + 1);
    }
    if (At > 0 && Free[At - 1].first + Free[At - 1].second == Free[At].first)
    {
        Free[At - 1].second += Free[At].second;
        Free.erase(Free.begin() + static_cast<long>(At));
    }
    Memory = FAlloc();
}

// ---- frames in flight, command buffers ----

VkCommandBuffer Cmd() { return GSlots[GSlot].Cmd; }

// runs when the gpu is done with the slot's last frame
void Defer(std::function<void()> Function)
{
    GSlots[GSlot].Garbage.push_back(std::move(Function));
}

// counts the times a ring starts again, so what was found at an offset of it is only trusted while the count is the same
uint64_t GRingEpoch = 1;

void ResetSlot(FSlot& Slot)
{
    vkResetCommandPool(GDevice, Slot.Pool, 0);
    Slot.SkinOpen = false;
    Slot.RingPosition = 0;
    GRingEpoch++;
    for (VkDescriptorPool Pool : Slot.DescriptorPools)
        vkResetDescriptorPool(GDevice, Pool, 0);
    Slot.DescriptorPoolIndex = 0;
    std::vector<std::function<void()>> Garbage;
    Garbage.swap(Slot.Garbage);
    for (auto& Function : Garbage)
        Function();
}

// state of the command buffer that has to be set again when a new one starts
struct FDynamicState
{
    bool Valid = false;
    VkPipeline Pipeline = VK_NULL_HANDLE;
    int Cull = -1;
    int DepthTest = -1, DepthWrite = -1;
    int DepthOp = -1;
    int StencilOps[4] = {-1, -1, -1, -1};
    int StencilMask = -1, StencilWrite = -1, StencilRef = -1;
    int Bias = 0x7fffffff;
    float Viewport[4] = {-1.f, -1.f, -1.f, -1.f};
    int ScissorW = -1, ScissorH = -1;
    VkImageView View = VK_NULL_HANDLE;
};
FDynamicState GDyn;

void BeginCommandBuffer()
{
    VkCommandBufferBeginInfo Info = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    Info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    Check(vkBeginCommandBuffer(Cmd(), &Info), "vkBeginCommandBuffer");
    GRendering = false;
    GRenderColor = GRenderDepth = nullptr;
    GDyn = FDynamicState();
}

void EndRenderingNow();

// a query's result is there to read once the commands it ended in were sent
void MarkQueryIssued(int Slot)
{
    GQueryIssued[Slot] = true;
    GQueryTag[Slot] = GSubmitCount + 1;
}

// ends what is open and sends the recorded commands
void SubmitCurrent(VkSemaphore Wait, VkSemaphore Signal)
{
    FSlot& Slot = GSlots[GSlot];
    EndRenderingNow();
    if (GActiveQuery >= 0)
    {
        // begun but never drawn in: an empty query
        vkCmdBeginQuery(Slot.Cmd, GQueryPool, static_cast<uint32_t>(GActiveQuery), 0);
        vkCmdEndQuery(Slot.Cmd, GQueryPool, static_cast<uint32_t>(GActiveQuery));
        MarkQueryIssued(GActiveQuery);
        GActiveQuery = -1;
        GQueryOpen = false;
    }
    Check(vkEndCommandBuffer(Slot.Cmd), "vkEndCommandBuffer");
    VkCommandBuffer Buffers[2] = {Slot.Cmd, Slot.Cmd};
    uint32_t NumBuffers = 1;
    if (Slot.SkinOpen)
    {
        // what the shaders wrote is read by the vertex stage of everything in the commands that follow
        VkMemoryBarrier2 Barrier = {VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        Barrier.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        Barrier.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT;
        Barrier.dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT;
        Barrier.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
        VkDependencyInfo Dependency = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        Dependency.memoryBarrierCount = 1;
        Dependency.pMemoryBarriers = &Barrier;
        vkCmdPipelineBarrier2(Slot.SkinCmd, &Dependency);
        Check(vkEndCommandBuffer(Slot.SkinCmd), "vkEndCommandBuffer (skin)");
        Slot.SkinOpen = false;
        Buffers[0] = Slot.SkinCmd;
        NumBuffers = 2;
    }
    vkResetFences(GDevice, 1, &Slot.Fence);
    const VkPipelineStageFlags WaitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo Submit = {VK_STRUCTURE_TYPE_SUBMIT_INFO};
    Submit.waitSemaphoreCount = Wait ? 1 : 0;
    Submit.pWaitSemaphores = &Wait;
    Submit.pWaitDstStageMask = &WaitStage;
    Submit.commandBufferCount = NumBuffers;
    Submit.pCommandBuffers = NumBuffers == 2 ? Buffers : &Slot.Cmd;
    Submit.signalSemaphoreCount = Signal ? 1 : 0;
    Submit.pSignalSemaphores = &Signal;
    Check(vkQueueSubmit(GQueue, 1, &Submit, Slot.Fence), "vkQueueSubmit");
    Slot.Submitted = true;
    GSubmitCount++;
}

// moves on to the next frame's slot, waiting until the gpu is done with its last use
void AdvanceSlot()
{
    GSlot = (GSlot + 1) % NumSlots;
    FSlot& Slot = GSlots[GSlot];
    if (Slot.Submitted)
    {
        vkWaitForFences(GDevice, 1, &Slot.Fence, VK_TRUE, UINT64_MAX);
        Slot.Submitted = false;
    }
    ResetSlot(Slot);
    BeginCommandBuffer();
}

// sends everything so far and waits for the gpu, so the slot's ring and descriptors can start again. rare: a ring that is full.
void FlushAndWait()
{
    const auto WaitStart = std::chrono::steady_clock::now();
    SubmitCurrent(VK_NULL_HANDLE, VK_NULL_HANDLE);
    vkQueueWaitIdle(GQueue);
    GPortFlushCount.fetch_add(1, std::memory_order_relaxed);
    GPortFlushMicros.fetch_add(static_cast<unsigned>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - WaitStart).count()),
        std::memory_order_relaxed);
    for (FSlot& Slot : GSlots)
        Slot.Submitted = false;
    for (FSlot& Slot : GSlots)
    {
        if (&Slot != &GSlots[GSlot])
        {
            std::vector<std::function<void()>> Garbage;
            Garbage.swap(Slot.Garbage);
            for (auto& Function : Garbage)
                Function();
        }
    }
    ResetSlot(GSlots[GSlot]);
    BeginCommandBuffer();
}

// makes sure Bytes (and the room for aligning each piece, Slack) fit in the ring from here; a draw asks for all of its pieces at
// once, so the ring never restarts in the middle of one
bool RingEnsure(VkDeviceSize Bytes)
{
    if (Bytes + 4096 > GRingSize)
        return false;
    if (GSlots[GSlot].RingPosition + Bytes + 4096 > GRingSize)
    {
        GPortRingFlushCount.fetch_add(1, std::memory_order_relaxed);
        FlushAndWait();
    }
    return true;
}

// room in the ring; RingEnsure has made sure it fits
uint8_t* RingAlloc(VkDeviceSize Bytes, VkDeviceSize Alignment, VkDeviceSize& Offset)
{
    FSlot& Slot = GSlots[GSlot];
    const VkDeviceSize Start = (Slot.RingPosition + Alignment - 1) & ~(Alignment - 1);
    Offset = Start;
    Slot.RingPosition = Start + Bytes;
    return Slot.RingBase + Start;
}

VkDescriptorPool MakeDescriptorPool()
{
    constexpr uint32_t Sets = 1024;
    const VkDescriptorPoolSize Sizes[] = {
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, Sets * 6},
        {VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, Sets * 9},
        {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, Sets * 20},
        {VK_DESCRIPTOR_TYPE_SAMPLER, Sets * 16},
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, Sets * 2},
    };
    VkDescriptorPoolCreateInfo Info = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    Info.maxSets = Sets;
    Info.poolSizeCount = 5;
    Info.pPoolSizes = Sizes;
    VkDescriptorPool Pool = VK_NULL_HANDLE;
    Check(vkCreateDescriptorPool(GDevice, &Info, nullptr, &Pool), "vkCreateDescriptorPool");
    return Pool;
}

VkDescriptorSet AllocSet(VkDescriptorSetLayout Layout)
{
    FSlot& Slot = GSlots[GSlot];
    for (;;)
    {
        if (Slot.DescriptorPoolIndex >= Slot.DescriptorPools.size())
        {
            const VkDescriptorPool Pool = MakeDescriptorPool();
            if (!Pool)
                return VK_NULL_HANDLE;
            Slot.DescriptorPools.push_back(Pool);
        }
        VkDescriptorSetAllocateInfo Info = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        Info.descriptorPool = Slot.DescriptorPools[Slot.DescriptorPoolIndex];
        Info.descriptorSetCount = 1;
        Info.pSetLayouts = &Layout;
        VkDescriptorSet Set = VK_NULL_HANDLE;
        const VkResult Result = vkAllocateDescriptorSets(GDevice, &Info, &Set);
        if (Result == VK_SUCCESS)
            return Set;
        if (Result != VK_ERROR_OUT_OF_POOL_MEMORY && Result != VK_ERROR_FRAGMENTED_POOL)
        {
            Check(Result, "vkAllocateDescriptorSets");
            return VK_NULL_HANDLE;
        }
        Slot.DescriptorPoolIndex++;
    }
}

// ---- images ----

void EndRenderingNow()
{
    if (!GRendering)
        return;
    if (GActiveQuery >= 0 && GQueryOpen)
    {
        // the samples so far are the query's result: it cannot go on across two rendering instances
        vkCmdEndQuery(Cmd(), GQueryPool, static_cast<uint32_t>(GActiveQuery));
        MarkQueryIssued(GActiveQuery);
        GActiveQuery = -1;
        GQueryOpen = false;
    }
    vkCmdEndRendering(Cmd());
    GRendering = false;
    GRenderColor = GRenderDepth = nullptr;
    GRenderVelocity = false;
}

// a layout change, outside any rendering. the whole image moves together.
void Transition(FImage& Image, VkImageLayout Layout)
{
    if (Image.Layout == Layout || !Image.Image)
        return;
    EndRenderingNow();
    VkImageMemoryBarrier2 Barrier = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    Barrier.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    Barrier.srcAccessMask = Image.Layout == VK_IMAGE_LAYOUT_UNDEFINED ? 0 : VK_ACCESS_2_MEMORY_WRITE_BIT;
    Barrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    Barrier.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
    Barrier.oldLayout = Image.Layout;
    Barrier.newLayout = Layout;
    Barrier.srcQueueFamilyIndex = Barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    Barrier.image = Image.Image;
    Barrier.subresourceRange = {Image.Aspect, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS};
    VkDependencyInfo Info = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    Info.imageMemoryBarrierCount = 1;
    Info.pImageMemoryBarriers = &Barrier;
    vkCmdPipelineBarrier2(Cmd(), &Info);
    Image.Layout = Layout;
}

// kept buffers were just written by copies; reads that follow (vertex fetches, indices) wait for them
// what one rendering instance drew is there for the next one's loads and tests
void FillAttachmentBarrier(VkMemoryBarrier2& Barrier)
{
    Barrier = {VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    Barrier.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
    Barrier.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    Barrier.dstStageMask = Barrier.srcStageMask;
    Barrier.dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT
        | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
}

void BufferBarrier()
{
    EndRenderingNow();
    VkMemoryBarrier2 Barriers[2] = {{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2}, {VK_STRUCTURE_TYPE_MEMORY_BARRIER_2}};
    Barriers[0].srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
    Barriers[0].srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    Barriers[0].dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_INDEX_INPUT_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    Barriers[0].dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_INDEX_READ_BIT;
    // the rendering that was open ended here; the next one loads what it drew
    FillAttachmentBarrier(Barriers[1]);
    VkDependencyInfo Info = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    Info.memoryBarrierCount = 2;
    Info.pMemoryBarriers = Barriers;
    vkCmdPipelineBarrier2(Cmd(), &Info);
    GBuffersDirty = false;
}

bool CreateImage(FImage& Image, VkFormat Format, int Width, int Height, int Mips, int Layers, VkImageUsageFlags Usage, bool Cube, VkImageAspectFlags Aspect)
{
    Image = FImage();
    Image.Format = Format;
    Image.Width = Width;
    Image.Height = Height;
    Image.Mips = Mips;
    Image.Layers = Layers;
    Image.Aspect = Aspect;
    VkImageCreateInfo Info = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    Info.flags = Cube ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0;
    Info.imageType = VK_IMAGE_TYPE_2D;
    Info.format = Format;
    Info.extent = {static_cast<uint32_t>(Width), static_cast<uint32_t>(Height), 1};
    Info.mipLevels = static_cast<uint32_t>(Mips);
    Info.arrayLayers = static_cast<uint32_t>(Layers);
    Info.samples = VK_SAMPLE_COUNT_1_BIT;
    Info.tiling = VK_IMAGE_TILING_OPTIMAL;
    Info.usage = Usage;
    Info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    Info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (!Check(vkCreateImage(GDevice, &Info, nullptr, &Image.Image), "vkCreateImage"))
        return false;
    VkMemoryRequirements Requirements;
    vkGetImageMemoryRequirements(GDevice, Image.Image, &Requirements);
    if (!AllocMemory(Requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false, false, Image.Memory)
        || vkBindImageMemory(GDevice, Image.Image, Image.Memory.Memory, Image.Memory.Offset) != VK_SUCCESS)
    {
        LogError("Vulkan: no memory for an image of %dx%d (format %d)\n", Width, Height, static_cast<int>(Format));
        vkDestroyImage(GDevice, Image.Image, nullptr);
        Image = FImage();
        return false;
    }
    VkImageViewCreateInfo View = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    View.image = Image.Image;
    View.viewType = Cube ? VK_IMAGE_VIEW_TYPE_CUBE : VK_IMAGE_VIEW_TYPE_2D;
    View.format = Format;
    View.subresourceRange = {Aspect, 0, static_cast<uint32_t>(Mips), 0, static_cast<uint32_t>(Layers)};
    if (!Check(vkCreateImageView(GDevice, &View, nullptr, &Image.View), "vkCreateImageView"))
        return false;
    if (Aspect & VK_IMAGE_ASPECT_DEPTH_BIT)
    {
        View.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        Check(vkCreateImageView(GDevice, &View, nullptr, &Image.DepthView), "vkCreateImageView (depth)");
    }
    return true;
}

// the gpu may still be drawing with it: it goes when the slot's work is done
void DestroyImage(FImage& Image)
{
    if (!Image.Image)
        return;
    FImage Copy = Image;
    Defer([Copy]() mutable {
        if (Copy.DepthView)
            vkDestroyImageView(GDevice, Copy.DepthView, nullptr);
        if (Copy.View)
            vkDestroyImageView(GDevice, Copy.View, nullptr);
        vkDestroyImage(GDevice, Copy.Image, nullptr);
        FreeMemory(Copy.Memory);
    });
    Image = FImage();
}

void ReleaseTexture(FTexture& Texture)
{
    DestroyImage(Texture.Img);
}

FTexture* AsTexture(void* Handle)
{
    return static_cast<FTexture*>(Handle);
}

// a sampled image that is not in the layout a shader reads it in (a render target the game just drew into, or a texture nothing
// was uploaded to yet) moves there first, which cannot happen inside a rendering instance
FImage* CurrentColor();

void PrepareSampled(FTexture* Texture)
{
    // the image the draw is going to draw into cannot also be read. that is the current target, not whatever rendering instance is
    // still open from the draws before: a target that was just drawn into and is now being read must move to the reading layout
    // (which closes that instance).
    if (Texture && Texture->Img.Image && Texture->Img.Layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL && Texture->Img.Image != CurrentColor()->Image)
        Transition(Texture->Img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

VkFormat TextureFormat(Format Kind)
{
    switch (Kind)
    {
    case Format::DXT1: return VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
    case Format::DXT3: return VK_FORMAT_BC2_UNORM_BLOCK;
    case Format::DXT5: return VK_FORMAT_BC3_UNORM_BLOCK;
    case Format::BC6H: return VK_FORMAT_BC6H_UFLOAT_BLOCK;
    case Format::BC7: return VK_FORMAT_BC7_UNORM_BLOCK;
    case Format::V8U8: return VK_FORMAT_R8G8_SNORM;
    case Format::RGBA8Snorm: return VK_FORMAT_R8G8B8A8_SNORM;
    default: return VK_FORMAT_B8G8R8A8_UNORM;
    }
}

// the bytes of one mip as the copy wants them: rows of blocks or texels, with no padding between rows
void MipLayout(VkFormat Format, int Width, int Height, uint32_t& RowBytes, uint32_t& Rows)
{
    switch (Format)
    {
    case VK_FORMAT_BC1_RGBA_UNORM_BLOCK: RowBytes = ((Width + 3) / 4) * 8u; Rows = (Height + 3) / 4; break;
    case VK_FORMAT_BC2_UNORM_BLOCK:
    case VK_FORMAT_BC6H_UFLOAT_BLOCK:
    case VK_FORMAT_BC7_UNORM_BLOCK:
    case VK_FORMAT_BC3_UNORM_BLOCK: RowBytes = ((Width + 3) / 4) * 16u; Rows = (Height + 3) / 4; break;
    case VK_FORMAT_R8G8_SNORM: RowBytes = Width * 2u; Rows = Height; break;
    default: RowBytes = Width * 4u; Rows = Height; break;
    }
}

// copies one mip of one layer in from the ring. bytesPerRow is the source's row pitch.
void CopyToImage(FImage& Image, int Mip, int Layer, const void* Data, int BytesPerRow)
{
    const int Width = std::max(1, Image.Width >> Mip), Height = std::max(1, Image.Height >> Mip);
    uint32_t RowBytes, Rows;
    MipLayout(Image.Format, Width, Height, RowBytes, Rows);
    const VkDeviceSize Bytes = static_cast<VkDeviceSize>(RowBytes) * Rows;
    if (!RingEnsure(Bytes + 64))
    {
        LogError("Vulkan: a texture mip of %llu bytes does not fit the upload ring\n", static_cast<unsigned long long>(Bytes));
        return;
    }
    VkDeviceSize Offset;
    uint8_t* Memory = RingAlloc(Bytes, 16, Offset);
    const uint8_t* From = static_cast<const uint8_t*>(Data);
    for (uint32_t Row = 0; Row < Rows; Row++)
        memcpy(Memory + static_cast<size_t>(Row) * RowBytes, From + static_cast<size_t>(Row) * static_cast<size_t>(BytesPerRow), RowBytes);
    Transition(Image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy Region = {};
    Region.bufferOffset = Offset;
    Region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, static_cast<uint32_t>(Mip), static_cast<uint32_t>(Layer), 1};
    Region.imageExtent = {static_cast<uint32_t>(Width), static_cast<uint32_t>(Height), 1};
    vkCmdCopyBufferToImage(Cmd(), GSlots[GSlot].Ring, Image.Image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &Region);
    Transition(Image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

// ---- shaders ----

shaderc_compiler_t GCompiler;

bool ReplaceAll(std::string& Text, const std::string& From, const std::string& To)
{
    size_t At = 0;
    bool Found = false;
    while ((At = Text.find(From, At)) != std::string::npos)
    {
        Text.replace(At, From.size(), To);
        At += To.size();
        Found = true;
    }
    if (!Found)
        LogError("Vulkan: the shader text no longer holds \"%s\", so the D3D11 shader changed under the Vulkan one\n", From.c_str());
    return Found;
}

// shaderc names the SPIR-V entry point after the HLSL function (VSMain, PSMain, vsmain...), not "main", so a module's pipeline stage
// has to be given that name
std::map<VkShaderModule, std::string> GEntryNames;

const char* EntryName(VkShaderModule Module)
{
    auto Found = GEntryNames.find(Module);
    return Found != GEntryNames.end() ? Found->second.c_str() : "main";
}

// compiled shaders are kept on disk (shadercache\<hash>.spv, the hash of the source, the entry point and the options), so a shader that was compiled in
// an earlier run, a hardware program the first time an effect is drawn above all, is read back instead of compiled again in the middle of a frame
// (8 ms a shader in the hitch reports). DELTASQUAD_NOSHADERCACHE=1 compiles them all again
std::string ShaderCachePath(const std::string& Source, const char* Entry, int Flags)
{
    static const bool Off = getenv("DELTASQUAD_NOSHADERCACHE") != nullptr;
    if (Off)
        return std::string();
    uint64_t Hash = 1469598103934665603ull;
    auto Mix = [&Hash](const void* Data, size_t Bytes) {
        const uint8_t* P = static_cast<const uint8_t*>(Data);
        for (size_t i = 0; i < Bytes; i++)
        {
            Hash ^= P[i];
            Hash *= 1099511628211ull;
        }
    };
    // the cache's own version: a change to the options below starts it over
    const int Version = 1;
    Mix(&Version, sizeof(Version));
    Mix(&Flags, sizeof(Flags));
    Mix(Entry, strlen(Entry) + 1);
    Mix(Source.data(), Source.size());
    char Name[64];
    snprintf(Name, sizeof(Name), "shadercache\\%016llx.spv", static_cast<unsigned long long>(Hash));
    return Name;
}

VkShaderModule ModuleFromWords(const uint32_t* Words, size_t Bytes, const char* Entry)
{
    VkShaderModuleCreateInfo Info = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    Info.codeSize = Bytes;
    Info.pCode = Words;
    VkShaderModule Module = VK_NULL_HANDLE;
    if (vkCreateShaderModule(GDevice, &Info, nullptr, &Module) != VK_SUCCESS)
        return VK_NULL_HANDLE;
    GEntryNames[Module] = Entry;
    return Module;
}

VkShaderModule CompileHlsl(const std::string& Source, const char* Entry, bool Vertex, const char* Name, bool Velocity = false, bool Compute = false)
{
    const int CacheFlags = (Vertex ? 1 : 0) | (Velocity ? 2 : 0) | (Compute ? 4 : 0);
    const std::string CachePath = ShaderCachePath(Source, Entry, CacheFlags);
    if (!CachePath.empty())
    {
        if (FILE* File = fopen(CachePath.c_str(), "rb"))
        {
            std::vector<uint32_t> Words;
            fseek(File, 0, SEEK_END);
            const long Bytes = ftell(File);
            fseek(File, 0, SEEK_SET);
            // SPIR-V starts with its magic number; anything else (a write cut short) is compiled again
            if (Bytes >= 20 && Bytes % 4 == 0)
            {
                Words.resize(static_cast<size_t>(Bytes) / 4);
                if (fread(Words.data(), 1, static_cast<size_t>(Bytes), File) != static_cast<size_t>(Bytes) || Words[0] != 0x07230203u)
                    Words.clear();
            }
            fclose(File);
            if (!Words.empty())
                if (VkShaderModule Module = ModuleFromWords(Words.data(), Words.size() * 4, Entry))
                    return Module;
        }
    }
    shaderc_compile_options_t Options = shaderc_compile_options_initialize();
    if (Velocity)
        shaderc_compile_options_add_macro_definition(Options, "VELOCITY", 8, "1", 1);
    shaderc_compile_options_set_source_language(Options, shaderc_source_language_hlsl);
    shaderc_compile_options_set_target_env(Options, shaderc_target_env_vulkan, shaderc_env_version_vulkan_1_3);
    // cbuffer members pack as Direct3D's do, which the structs above were written for
    shaderc_compile_options_set_hlsl_offsets(Options, true);
    shaderc_compile_options_set_optimization_level(Options, shaderc_optimization_level_performance);
    shaderc_compilation_result_t Result = shaderc_compile_into_spv(GCompiler, Source.data(), Source.size(),
        Compute ? shaderc_compute_shader : Vertex ? shaderc_vertex_shader : shaderc_fragment_shader, Name, Entry, Options);
    shaderc_compile_options_release(Options);
    VkShaderModule Module = VK_NULL_HANDLE;
    if (shaderc_result_get_compilation_status(Result) != shaderc_compilation_status_success)
        LogError("shader %s (%s) did not compile:\n%s\n", Name, Entry, shaderc_result_get_error_message(Result));
    else
    {
        if (!CachePath.empty())
        {
            static bool Made = false;
            if (!Made)
            {
                CreateDirectoryA("shadercache", nullptr);
                Made = true;
            }
            const std::string Temp = CachePath + ".tmp";
            if (FILE* File = fopen(Temp.c_str(), "wb"))
            {
                const size_t Bytes = shaderc_result_get_length(Result);
                const bool Written = fwrite(shaderc_result_get_bytes(Result), 1, Bytes, File) == Bytes;
                if (fclose(File) == 0 && Written)
                    MoveFileExA(Temp.c_str(), CachePath.c_str(), MOVEFILE_REPLACE_EXISTING);
                else
                    remove(Temp.c_str());
            }
        }
        VkShaderModuleCreateInfo Info = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        Info.codeSize = shaderc_result_get_length(Result);
        Info.pCode = reinterpret_cast<const uint32_t*>(shaderc_result_get_bytes(Result));
        if (vkCreateShaderModule(GDevice, &Info, nullptr, &Module) != VK_SUCCESS)
            Module = VK_NULL_HANDLE;
        else
            GEntryNames[Module] = Entry;
    }
    shaderc_result_release(Result);
    return Module;
}

// the blit and post sources are Direct3D's, with their resources given bindings (one descriptor set: the parameters 0, textures
// 1 to 4, the sampler 5) and the two things the SPIR-V compiler is not asked to do: matrices as rows, and a texture as a function
// argument
std::string BlitSource()
{
    std::string Text = d3d11::BlitShaderSource;
    ReplaceAll(Text, "Texture2D src : register(t0);", "[[vk::binding(1, 0)]] Texture2D src;");
    ReplaceAll(Text, "SamplerState smp : register(s0);", "[[vk::binding(5, 0)]] SamplerState smp;");
    ReplaceAll(Text, "cbuffer BlitParams : register(b0)", "[[vk::binding(0, 0)]] cbuffer BlitParams");
    return Text;
}

std::string PostSource()
{
    std::string Text = d3d11::PostShaderSource;
    ReplaceAll(Text, "Texture2D t0 : register(t0);", "[[vk::binding(1, 0)]] Texture2D t0;");
    ReplaceAll(Text, "Texture2D t1 : register(t1);", "[[vk::binding(2, 0)]] Texture2D t1;");
    ReplaceAll(Text, "Texture2D t2 : register(t2);", "[[vk::binding(3, 0)]] Texture2D t2;");
    ReplaceAll(Text, "Texture2D<float> depthTex : register(t3);", "[[vk::binding(4, 0)]] Texture2D<float> depthTex;");
    ReplaceAll(Text, "SamplerState smp : register(s0);", "[[vk::binding(5, 0)]] SamplerState smp;");
    ReplaceAll(Text, "cbuffer PostParams : register(b0)", "[[vk::binding(0, 0)]] cbuffer PostParams");
    ReplaceAll(Text, "row_major float4x4 invViewProj;", "float4 invViewProj[4];");
    ReplaceAll(Text, "row_major float4x4 prevViewProj;", "float4 prevViewProj[4];");
    ReplaceAll(Text, "mul(float4(ndc, depth, 1.0), invViewProj)", "vmul(float4(ndc, depth, 1.0), invViewProj[0], invViewProj[1], invViewProj[2], invViewProj[3])");
    ReplaceAll(Text, "mul(world, prevViewProj)", "vmul(world, prevViewProj[0], prevViewProj[1], prevViewProj[2], prevViewProj[3])");
    ReplaceAll(Text, "float3 SampleCatmullRom(Texture2D tex, float2 uv, float2 texSize)", "float3 SampleCatmullRom(float2 uv, float2 texSize)");
    ReplaceAll(Text, "tex.SampleLevel(smp,", "t1.SampleLevel(smp,");
    ReplaceAll(Text, "SampleCatmullRom(t1, prevUV, size.xy)", "SampleCatmullRom(prevUV, size.xy)");
    return "float4 vmul(float4 v, float4 r0, float4 r1, float4 r2, float4 r3) { return v.x * r0 + v.y * r1 + v.z * r2 + v.w * r3; }\n" + Text;
}

VkShaderModule GSceneVS, GScenePS, GBlitVS, GBlitPS;
// the scene shader again with the motion vectors' second output (VELOCITY defined), made when they are first wanted
VkShaderModule GSceneVSVel, GScenePSVel;
bool GSceneVelFailed;

bool MakeShaders()
{
    GCompiler = shaderc_compiler_initialize();
    if (!GCompiler)
    {
        LogError("Vulkan: shaderc could not start\n");
        return false;
    }
    const std::string Scene = vulkan::SceneShaderSource;
    GSceneVS = CompileHlsl(Scene, "VSMain", true, "scene");
    GScenePS = CompileHlsl(Scene, "PSMain", false, "scene");
    const std::string Blit = BlitSource();
    GBlitVS = CompileHlsl(Blit, "BlitVS", true, "blit");
    GBlitPS = CompileHlsl(Blit, "BlitPS", false, "blit");
    return GSceneVS && GScenePS && GBlitVS && GBlitPS;
}

// the scene shader with the motion vectors' output, made the first time they are wanted. If it does not compile the game goes on without them
bool EnsureSceneVelocityShaders()
{
    if (GSceneVSVel && GScenePSVel)
        return true;
    if (GSceneVelFailed)
        return false;
    const std::string Scene = vulkan::SceneShaderSource;
    GSceneVSVel = CompileHlsl(Scene, "VSMain", true, "scene velocity", true);
    GScenePSVel = CompileHlsl(Scene, "PSMainVel", false, "scene velocity", true);
    if (!GSceneVSVel || !GScenePSVel)
    {
        GSceneVelFailed = true;
        GSceneVSVel = GScenePSVel = VK_NULL_HANDLE;
        LogError("Vulkan: the motion vector shaders did not compile, so there are none\n");
        return false;
    }
    return true;
}

// ---- descriptor layouts and pipelines ----

VkSampler GSamplers[4];
VkSampler GBlitSampler;
// anisotropic filtering of the scene's samplers (SetAnisotropy): 1 is off. GAnisoSupported: the device was made with samplerAnisotropy
int GAnisotropy = 1;
bool GAnisoSupported = false;
VkDescriptorSetLayout GSceneSetLayout, GHwSetLayout, GPostSetLayout;
VkPipelineLayout GSceneLayout, GHwLayout, GPostLayout;
VkPipelineCache GPipelineCache;
bool GPipelineCacheDirty;
uint64_t GPipelineCacheSaveTick;

void MakeSamplers()
{
    for (int i = 0; i < 5; i++)
    {
        VkSamplerCreateInfo Info = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        Info.magFilter = Info.minFilter = VK_FILTER_LINEAR;
        Info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        const bool Blit = i == 4;
        Info.addressModeU = (Blit || (i & 1)) ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
        Info.addressModeV = (Blit || (i & 2)) ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
        Info.addressModeW = Blit ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
        Info.maxLod = VK_LOD_CLAMP_NONE;
        if (!Blit && GAnisoSupported && GAnisotropy > 1)
        {
            Info.anisotropyEnable = VK_TRUE;
            Info.maxAnisotropy = std::min(static_cast<float>(GAnisotropy), GProperties.limits.maxSamplerAnisotropy);
        }
        Check(vkCreateSampler(GDevice, &Info, nullptr, Blit ? &GBlitSampler : &GSamplers[i]), "vkCreateSampler");
    }
}

VkDescriptorSetLayout MakeSetLayout(const std::vector<std::pair<VkDescriptorType, std::pair<uint32_t, uint32_t>>>& Groups)
{
    // each group is a type with its first binding and how many bindings run on from it
    std::vector<VkDescriptorSetLayoutBinding> Bindings;
    for (const auto& Group : Groups)
    {
        for (uint32_t i = 0; i < Group.second.second; i++)
        {
            VkDescriptorSetLayoutBinding Binding = {};
            Binding.binding = Group.second.first + i;
            Binding.descriptorType = Group.first;
            Binding.descriptorCount = 1;
            Binding.stageFlags = VK_SHADER_STAGE_ALL_GRAPHICS;
            Bindings.push_back(Binding);
        }
    }
    VkDescriptorSetLayoutCreateInfo Info = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    Info.bindingCount = static_cast<uint32_t>(Bindings.size());
    Info.pBindings = Bindings.data();
    VkDescriptorSetLayout Layout = VK_NULL_HANDLE;
    Check(vkCreateDescriptorSetLayout(GDevice, &Info, nullptr, &Layout), "vkCreateDescriptorSetLayout");
    return Layout;
}

VkPipelineLayout MakePipelineLayout(VkDescriptorSetLayout Set)
{
    VkPipelineLayoutCreateInfo Info = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    Info.setLayoutCount = 1;
    Info.pSetLayouts = &Set;
    VkPipelineLayout Layout = VK_NULL_HANDLE;
    Check(vkCreatePipelineLayout(GDevice, &Info, nullptr, &Layout), "vkCreatePipelineLayout");
    return Layout;
}

// scene: uniforms 0 to 3, stream buffers 4 to 11, textures 12 to 29, samplers 30 to 44. hardware programs: uniforms 0 and 1,
// the input words 2, textures 3 to 6, samplers 7 to 10, a kept stream's words 11. post and blit: the parameters 0, textures 1 to 4, a sampler 5.
void MakeLayouts()
{
    GSceneSetLayout = MakeSetLayout({{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, {0, 4}}, {VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, {4, 8}},
        {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, {12, 18}}, {VK_DESCRIPTOR_TYPE_SAMPLER, {30, 15}}});
    GHwSetLayout = MakeSetLayout({{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, {0, 2}}, {VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, {2, 1}},
        {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, {3, 4}}, {VK_DESCRIPTOR_TYPE_SAMPLER, {7, 4}}, {VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, {11, 1}}});
    GPostSetLayout = MakeSetLayout({{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, {0, 1}}, {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, {1, 4}},
        {VK_DESCRIPTOR_TYPE_SAMPLER, {5, 1}}});
    GSceneLayout = MakePipelineLayout(GSceneSetLayout);
    GHwLayout = MakePipelineLayout(GHwSetLayout);
    GPostLayout = MakePipelineLayout(GPostSetLayout);
}

// the engine's blend numbering is D3D's: 1 zero, 2 one, 3 source colour, 4 its inverse, 5 source alpha, 6 its inverse, 7 destination
// alpha, 8 its inverse, 9 destination colour, 10 its inverse, 11 source alpha saturated
VkBlendFactor BlendFactor(int Value)
{
    static const VkBlendFactor Table[12] = {VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_SRC_COLOR,
        VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR, VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_FACTOR_DST_ALPHA,
        VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA, VK_BLEND_FACTOR_DST_COLOR, VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR, VK_BLEND_FACTOR_SRC_ALPHA_SATURATE};
    return Value >= 1 && Value <= 11 ? Table[Value] : VK_BLEND_FACTOR_ONE;
}

// the alpha channel's factors may not name colours
VkBlendFactor AlphaFactor(VkBlendFactor Factor)
{
    switch (Factor)
    {
    case VK_BLEND_FACTOR_SRC_COLOR: return VK_BLEND_FACTOR_SRC_ALPHA;
    case VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR: return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    case VK_BLEND_FACTOR_DST_COLOR: return VK_BLEND_FACTOR_DST_ALPHA;
    case VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR: return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
    default: return Factor;
    }
}

// a blend state as a number: enabled, source and destination factors (Direct3D's numbers)
uint32_t BlendKey(bool Enable, int Source, int Destination)
{
    return (Enable ? 1u : 0u) | (static_cast<uint32_t>(Source & 255) << 1) | (static_cast<uint32_t>(Destination & 255) << 9);
}

uint32_t SceneBlendKey(Blend Mode)
{
    struct { bool Enable; int Source, Destination; } const Table[] = {
        { false, 2, 1 },   // Opaque
        { true, 5, 6 },    // Alpha
        { true, 2, 2 },    // Add
        { true, 9, 1 },    // Modulate
        { true, 9, 3 },    // Modulate2X
        { true, 1, 2 },    // Invisible
        { true, 2, 6 },    // Premultiplied
        { true, 1, 4 },    // Darken
        { true, 2, 4 },    // Screen
        { true, 5, 2 },    // AlphaAdd
    };
    static_assert(sizeof(Table) / sizeof(Table[0]) == static_cast<size_t>(Blend::Count), "a blend mode lacks its factors");
    const int Index = static_cast<int>(Mode);
    return BlendKey(Table[Index].Enable, Table[Index].Source, Table[Index].Destination);
}

VkPrimitiveTopology Topology(Prim Primitive)
{
    switch (Primitive)
    {
    case Prim::Points: return VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
    case Prim::Lines: return VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
    case Prim::LineStrip: return VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;
    case Prim::TriangleStrip: return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
    default: return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    }
}

// VelMode: 0 draws into one attachment; 1 into two, the second (the motion vectors) with its writes off; 2 into two and writes
// all of the second; 3 into two and only raises the second's blue (the reactive mask, by a max blend). The two blend apart, which
// the device's independentBlend makes possible
VkPipeline MakePipeline(VkPipelineLayout Layout, VkShaderModule VS, VkShaderModule PS, uint32_t Blend, VkPrimitiveTopology Primitive, VkFormat ColorFormat, VkFormat DepthFormat, int VelMode)
{
    VkPipelineShaderStageCreateInfo Stages[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
    Stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    Stages[0].module = VS;
    Stages[0].pName = EntryName(VS);
    Stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    Stages[1].module = PS;
    Stages[1].pName = EntryName(PS);
    // the vertex stage reads its vertices from buffers by number
    VkPipelineVertexInputStateCreateInfo VertexInput = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo Assembly = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    Assembly.topology = Primitive;
    Assembly.primitiveRestartEnable = (Primitive == VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP || Primitive == VK_PRIMITIVE_TOPOLOGY_LINE_STRIP) ? VK_TRUE : VK_FALSE;
    VkPipelineViewportStateCreateInfo ViewportState = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    ViewportState.viewportCount = 1;
    ViewportState.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo Raster = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    Raster.polygonMode = VK_POLYGON_MODE_FILL;
    Raster.cullMode = VK_CULL_MODE_NONE; // set per draw
    Raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    Raster.depthBiasEnable = VK_TRUE;
    Raster.lineWidth = 1.f;
    VkPipelineMultisampleStateCreateInfo Multisample = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    Multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo Depth = {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    Depth.depthTestEnable = VK_TRUE;
    Depth.depthWriteEnable = VK_TRUE;
    Depth.depthCompareOp = VK_COMPARE_OP_ALWAYS;
    Depth.stencilTestEnable = VK_TRUE;
    Depth.maxDepthBounds = 1.f;
    VkPipelineColorBlendAttachmentState Attachment = {};
    const bool Enable = (Blend & 1) != 0;
    const VkBlendFactor Source = BlendFactor(static_cast<int>((Blend >> 1) & 255)), Destination = BlendFactor(static_cast<int>((Blend >> 9) & 255));
    Attachment.blendEnable = Enable ? VK_TRUE : VK_FALSE;
    Attachment.srcColorBlendFactor = Source;
    Attachment.dstColorBlendFactor = Destination;
    Attachment.colorBlendOp = VK_BLEND_OP_ADD;
    Attachment.srcAlphaBlendFactor = AlphaFactor(Source);
    Attachment.dstAlphaBlendFactor = AlphaFactor(Destination);
    // alpha blending keeps the alpha channel as coverage (over: src + dst * (1 - src)), not squared (src * src + dst * (1 - src)).
    // The helmet's frame target is drawn with alpha blending and then laid over the world by its alpha as premultiplied colour,
    // so a squared alpha left the faint parts of the hud too weak and their edges coarse
    if (Source == VK_BLEND_FACTOR_SRC_ALPHA && Destination == VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA)
        Attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    Attachment.alphaBlendOp = VK_BLEND_OP_ADD;
    Attachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendAttachmentState Attachments[2] = {Attachment, {}};
    Attachments[1].blendEnable = VK_FALSE;
    Attachments[1].colorWriteMask = VelMode == 2 ? (VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT) : 0;
    if (VelMode == 3)
    {
        // a blended draw only raises the reactive mask: the largest cover on a pixel stays
        Attachments[1].blendEnable = VK_TRUE;
        Attachments[1].srcColorBlendFactor = Attachments[1].dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
        Attachments[1].srcAlphaBlendFactor = Attachments[1].dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        Attachments[1].colorBlendOp = Attachments[1].alphaBlendOp = VK_BLEND_OP_MAX;
        Attachments[1].colorWriteMask = VK_COLOR_COMPONENT_B_BIT;
    }
    VkFormat Formats[2] = {ColorFormat, VK_FORMAT_R16G16B16A16_SFLOAT};
    VkPipelineColorBlendStateCreateInfo ColorBlend = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    ColorBlend.attachmentCount = VelMode ? 2 : 1;
    ColorBlend.pAttachments = Attachments;
    // pipelines that draw without a depth image have no depth or stencil state to set
    std::vector<VkDynamicState> Dynamic = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_CULL_MODE, VK_DYNAMIC_STATE_FRONT_FACE,
        VK_DYNAMIC_STATE_DEPTH_BIAS};
    if (DepthFormat != VK_FORMAT_UNDEFINED)
    {
        const VkDynamicState DepthStates[] = {VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE, VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE, VK_DYNAMIC_STATE_DEPTH_COMPARE_OP,
            VK_DYNAMIC_STATE_STENCIL_TEST_ENABLE, VK_DYNAMIC_STATE_STENCIL_OP, VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK, VK_DYNAMIC_STATE_STENCIL_WRITE_MASK,
            VK_DYNAMIC_STATE_STENCIL_REFERENCE};
        Dynamic.insert(Dynamic.end(), std::begin(DepthStates), std::end(DepthStates));
    }
    VkPipelineDynamicStateCreateInfo DynamicState = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    DynamicState.dynamicStateCount = static_cast<uint32_t>(Dynamic.size());
    DynamicState.pDynamicStates = Dynamic.data();
    VkPipelineRenderingCreateInfo Rendering = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    Rendering.colorAttachmentCount = VelMode ? 2 : 1;
    Rendering.pColorAttachmentFormats = Formats;
    Rendering.depthAttachmentFormat = DepthFormat;
    Rendering.stencilAttachmentFormat = DepthFormat;
    VkGraphicsPipelineCreateInfo Info = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    Info.pNext = &Rendering;
    Info.stageCount = 2;
    Info.pStages = Stages;
    Info.pVertexInputState = &VertexInput;
    Info.pInputAssemblyState = &Assembly;
    Info.pViewportState = &ViewportState;
    Info.pRasterizationState = &Raster;
    Info.pMultisampleState = &Multisample;
    Info.pDepthStencilState = DepthFormat != VK_FORMAT_UNDEFINED ? &Depth : nullptr;
    Info.pColorBlendState = &ColorBlend;
    Info.pDynamicState = &DynamicState;
    Info.layout = Layout;
    VkPipeline Pipeline = VK_NULL_HANDLE;
    if (!Check(vkCreateGraphicsPipelines(GDevice, GPipelineCache, 1, &Info, nullptr, &Pipeline), "vkCreateGraphicsPipelines"))
        return VK_NULL_HANDLE;
    GPipelineCacheDirty = true;
    return Pipeline;
}

// pipelines are made when a draw first needs them: by what it draws with (the scene shader, a hardware program, a post pass), how it
// blends, its primitive, and the formats of what it draws into
typedef std::tuple<int, const void*, uint32_t, int, int, int> FPipelineKey;
std::map<FPipelineKey, VkPipeline> GPipelines;

VkPipeline GetPipeline(int Kind, const void* Program, VkPipelineLayout Layout, VkShaderModule VS, VkShaderModule PS, uint32_t Blend, VkPrimitiveTopology Primitive, VkFormat ColorFormat, VkFormat DepthFormat, int VelMode = 0)
{
    const FPipelineKey Key(Kind | (VelMode << 4), Program, Blend, static_cast<int>(Primitive), static_cast<int>(ColorFormat), static_cast<int>(DepthFormat));
    auto Found = GPipelines.find(Key);
    if (Found != GPipelines.end())
        return Found->second;
    const VkPipeline Pipeline = MakePipeline(Layout, VS, PS, Blend, Primitive, ColorFormat, DepthFormat, VelMode);
    if (!Pipeline)
        LogError("Vulkan: pipeline kind %d (VS %s, PS %s, blend 0x%x, topology %d, colour format %d, depth format %d) could not be made\n", Kind, EntryName(VS), EntryName(PS),
            Blend, static_cast<int>(Primitive), static_cast<int>(ColorFormat), static_cast<int>(DepthFormat));
    GPipelines[Key] = Pipeline;
    return Pipeline;
}

// the pipeline cache lives in a file, so the next start does not compile every pipeline again
const char* const PipelineCacheFile = "vulkan_pipelines.cache";

void LoadPipelineCache()
{
    std::vector<uint8_t> Data;
    if (FILE* File = fopen(PipelineCacheFile, "rb"))
    {
        fseek(File, 0, SEEK_END);
        const long Size = ftell(File);
        fseek(File, 0, SEEK_SET);
        if (Size > 0 && Size < (256l << 20))
        {
            Data.resize(static_cast<size_t>(Size));
            if (fread(Data.data(), 1, Data.size(), File) != Data.size())
                Data.clear();
        }
        fclose(File);
    }
    VkPipelineCacheCreateInfo Info = {VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
    Info.initialDataSize = Data.size();
    Info.pInitialData = Data.empty() ? nullptr : Data.data();
    if (vkCreatePipelineCache(GDevice, &Info, nullptr, &GPipelineCache) != VK_SUCCESS)
    {
        Info.initialDataSize = 0;
        Info.pInitialData = nullptr;
        Check(vkCreatePipelineCache(GDevice, &Info, nullptr, &GPipelineCache), "vkCreatePipelineCache");
    }
}

// the cache is saved on a thread of its own: the driver's copy of it took 26 to 37 ms in the hitch reports, then the file. the cache needs no outside
// locking (it was not made externally synchronized), so pipelines can be made meanwhile. it goes into a temporary file that then takes the cache's
// name, so a save cut off at exit (the device is never destroyed, the process ends) leaves the old cache whole
std::atomic<bool> GPipelineCacheWriting{false};
void SavePipelineCache()
{
    if (!GPipelineCache || !GPipelineCacheDirty || GPipelineCacheWriting.load())
        return;
    GPipelineCacheDirty = false;
    GPipelineCacheWriting = true;
    const VkDevice Device = GDevice;
    const VkPipelineCache Cache = GPipelineCache;
    std::thread([Device, Cache]() {
        size_t Size = 0;
        std::vector<uint8_t> Data;
        bool Got = vkGetPipelineCacheData(Device, Cache, &Size, nullptr) == VK_SUCCESS && Size > 0;
        if (Got)
        {
            Data.resize(Size);
            Got = vkGetPipelineCacheData(Device, Cache, &Size, Data.data()) == VK_SUCCESS;
            Data.resize(Size);
        }
        if (Got)
        {
            const std::string Temp = std::string(PipelineCacheFile) + ".tmp";
            bool Written = false;
            if (FILE* File = fopen(Temp.c_str(), "wb"))
            {
                Written = fwrite(Data.data(), 1, Data.size(), File) == Data.size();
                Written = fclose(File) == 0 && Written;
            }
            if (Written)
                MoveFileExA(Temp.c_str(), PipelineCacheFile, MOVEFILE_REPLACE_EXISTING);
            else
                remove(Temp.c_str());
        }
        GPipelineCacheWriting = false;
    }).detach();
}

uint64_t NowMilliseconds()
{
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

// ---- kept buffers ----

// something the draws read as 32 bit words (and an index buffer, when it holds indices), copied into device memory through the ring
void* MakeKeptBuffer(const void* Data, int Bytes)
{
    FBuffer* Result = new FBuffer;
    const VkDeviceSize Padded = (static_cast<VkDeviceSize>(Bytes) + 3) & ~3ull;
    VkBufferCreateInfo Info = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    Info.size = Padded;
    Info.usage = VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    Info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (!Check(vkCreateBuffer(GDevice, &Info, nullptr, &Result->Buffer), "vkCreateBuffer"))
        return Result;
    VkMemoryRequirements Requirements;
    vkGetBufferMemoryRequirements(GDevice, Result->Buffer, &Requirements);
    if (!AllocMemory(Requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, true, false, Result->Memory)
        || vkBindBufferMemory(GDevice, Result->Buffer, Result->Memory.Memory, Result->Memory.Offset) != VK_SUCCESS)
    {
        LogError("Vulkan: no memory for a buffer of %d bytes\n", Bytes);
        vkDestroyBuffer(GDevice, Result->Buffer, nullptr);
        Result->Buffer = VK_NULL_HANDLE;
        return Result;
    }
    VkBufferViewCreateInfo View = {VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO};
    View.buffer = Result->Buffer;
    View.format = VK_FORMAT_R32_UINT;
    View.range = Padded;
    Check(vkCreateBufferView(GDevice, &View, nullptr, &Result->View), "vkCreateBufferView");
    if (!RingEnsure(Padded + 64))
    {
        LogError("Vulkan: a buffer of %d bytes does not fit the upload ring\n", Bytes);
        return Result;
    }
    VkDeviceSize Offset;
    uint8_t* Memory = RingAlloc(Padded, 16, Offset);
    memset(Memory, 0, static_cast<size_t>(Padded));
    memcpy(Memory, Data, static_cast<size_t>(Bytes));
    EndRenderingNow();
    const VkBufferCopy Region = {Offset, 0, Padded};
    vkCmdCopyBuffer(Cmd(), GSlots[GSlot].Ring, Result->Buffer, 1, &Region);
    GBuffersDirty = true;
    return Result;
}

// ---- the game's image ----

// what asks for an image of the game's size gets the supersampled one
void PhysicalSize(int& Width, int& Height)
{
    if (GSsaaApplied != 1.f && Width == GTargetWidth && Height == GTargetHeight)
    {
        Width = static_cast<int>(std::floor(Width * GSsaaApplied + 0.5f));
        Height = static_cast<int>(std::floor(Height * GSsaaApplied + 0.5f));
    }
}

// the largest factor the device's texture size allows
// the shrink FSR 3.1 or 4 draws the world at (a factor below one), or zero when neither is chosen. the size is the one FidelityFX gives for the preset.
float FsrRenderScale();

float EffectiveSsaa()
{
    if (const float Render = FsrRenderScale())
        return Render;
    const int Longest = std::max(GTargetWidth, GTargetHeight);
    const float Limit = static_cast<float>(std::min<uint32_t>(GProperties.limits.maxImageDimension2D, 16384u));
    return Longest > 0 ? std::max(1.f, std::min(GSsaaScale, Limit / static_cast<float>(Longest))) : 1.f;
}

FDepth* MakeDepth(int Width, int Height)
{
    PhysicalSize(Width, Height);
    FDepth* Depth = new FDepth;
    if (!CreateImage(Depth->Img, GDepthFormat, Width, Height, 1, 1, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, false,
        VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT))
        LogError("depth buffer %dx%d failed\n", Width, Height);
    return Depth;
}

void ReleaseDepth(FDepth*& Depth)
{
    if (!Depth)
        return;
    if (--Depth->Refs == 0)
    {
        DestroyImage(Depth->Img);
        delete Depth;
    }
    Depth = nullptr;
}

VkFormat ColorTargetFormat()
{
    return GFloatTargets ? VK_FORMAT_R16G16B16A16_SFLOAT : VK_FORMAT_B8G8R8A8_UNORM;
}

// a colour image that is drawn into and read from
bool MakeRenderImage(FTexture& Color, int Width, int Height, VkFormat Format)
{
    Color = FTexture();
    Color.IsTarget = true;
    if (!CreateImage(Color.Img, Format, Width, Height, 1, 1, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, false, VK_IMAGE_ASPECT_COLOR_BIT))
    {
        LogError("render target %dx%d failed\n", Width, Height);
        return false;
    }
    return true;
}

// a colour texture that is drawn into and read from, at the game's size or the supersampled one
void MakeColorTarget(int Width, int Height, FTexture& Color)
{
    const int LogicalW = Width, LogicalH = Height;
    PhysicalSize(Width, Height);
    MakeRenderImage(Color, Width, Height, ColorTargetFormat());
    Color.ScaleX = LogicalW > 0 ? static_cast<float>(Width) / LogicalW : 1.f;
    Color.ScaleY = LogicalH > 0 ? static_cast<float>(Height) / LogicalH : 1.f;
}

void ReleasePostTargets();
void FsrReleaseContexts();

void MakeImage(int Width, int Height)
{
    // what is being drawn into now is about to go
    EndRenderingNow();
    GTargetWidth = Width;
    GTargetHeight = Height;
    GSsaaApplied = EffectiveSsaa();
    GPhysW = Width;
    GPhysH = Height;
    PhysicalSize(GPhysW, GPhysH);
    // the post passes' images follow the size, and a new size has no history
    ReleasePostTargets();
    ReleaseTexture(GImage);
    ReleaseDepth(GDepth);
    MakeColorTarget(Width, Height, GImage);
    GDepth = MakeDepth(Width, Height);
}

// ---- the window and the device ----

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
        // SDL_WINDOW_VULKAN has SDL load the Vulkan library and pick the window's surface extensions
        SDL_Window* Window = SDL_CreateWindow("Delta Squad", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, Job.Width, Job.Height,
            SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN | SDL_WINDOW_VULKAN);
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

VKAPI_ATTR VkBool32 VKAPI_CALL DebugMessage(VkDebugUtilsMessageSeverityFlagBitsEXT Severity, VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT* Data, void*)
{
    LogError("Vulkan %s: %s\n", (Severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) ? "error" : "warning", Data->pMessage);
    return VK_FALSE;
}

bool CreateInstance()
{
    unsigned Count = 0;
    if (!SDL_Vulkan_GetInstanceExtensions(GWindow, &Count, nullptr))
    {
        LogError("Vulkan: SDL has no surface extensions for this window: %s\n", SDL_GetError());
        return false;
    }
    std::vector<const char*> Extensions(Count);
    SDL_Vulkan_GetInstanceExtensions(GWindow, &Count, Extensions.data());

    uint32_t AvailableCount = 0;
    vkEnumerateInstanceExtensionProperties(nullptr, &AvailableCount, nullptr);
    std::vector<VkExtensionProperties> Available(AvailableCount);
    vkEnumerateInstanceExtensionProperties(nullptr, &AvailableCount, Available.data());
    auto HasExtension = [&](const char* Name) {
        for (const VkExtensionProperties& Property : Available)
        {
            if (strcmp(Property.extensionName, Name) == 0)
                return true;
        }
        return false;
    };
    // the colour spaces of hdr output (scRGB, HDR10) are named by this extension
    if (HasExtension(VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME))
        Extensions.push_back(VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME);

    std::vector<const char*> Layers;
    const bool Validation = getenv("DELTASQUAD_VK_VALIDATION") != nullptr;
    bool Messenger = false;
    if (Validation)
    {
        uint32_t LayerCount = 0;
        vkEnumerateInstanceLayerProperties(&LayerCount, nullptr);
        std::vector<VkLayerProperties> Found(LayerCount);
        vkEnumerateInstanceLayerProperties(&LayerCount, Found.data());
        for (const VkLayerProperties& Layer : Found)
        {
            if (strcmp(Layer.layerName, "VK_LAYER_KHRONOS_validation") == 0)
                Layers.push_back("VK_LAYER_KHRONOS_validation");
        }
        if (Layers.empty())
            LogError("Vulkan: DELTASQUAD_VK_VALIDATION is set but the Khronos validation layer is not installed\n");
        if (HasExtension(VK_EXT_DEBUG_UTILS_EXTENSION_NAME))
        {
            Extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
            Messenger = true;
        }
    }

    VkApplicationInfo Application = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
    Application.pApplicationName = "Delta Squad";
    Application.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo Info = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    Info.pApplicationInfo = &Application;
    Info.enabledExtensionCount = static_cast<uint32_t>(Extensions.size());
    Info.ppEnabledExtensionNames = Extensions.data();
    Info.enabledLayerCount = static_cast<uint32_t>(Layers.size());
    Info.ppEnabledLayerNames = Layers.data();
    const VkResult Result = vkCreateInstance(&Info, nullptr, &GInstance);
    if (Result != VK_SUCCESS)
    {
        LogError("Vulkan: no instance (VkResult %d). The graphics driver needs to support Vulkan 1.3.\n", static_cast<int>(Result));
        return false;
    }
    if (Messenger)
    {
        auto Create = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(vkGetInstanceProcAddr(GInstance, "vkCreateDebugUtilsMessengerEXT"));
        VkDebugUtilsMessengerCreateInfoEXT MessengerInfo = {VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
        MessengerInfo.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        MessengerInfo.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        MessengerInfo.pfnUserCallback = DebugMessage;
        if (Create)
            Create(GInstance, &MessengerInfo, nullptr, &GMessenger);
    }
    return true;
}

// the first GPU that can draw to the window with what this backend needs, a discrete one first
// ---- AMD FidelityFX (FSR 3.1 and FSR 4): the loader DLL sits next to the game's and is loaded at run time ----

struct FfxApi
{
    HMODULE Module = nullptr;
    PfnFfxCreateContext Create = nullptr;
    PfnFfxDestroyContext Destroy = nullptr;
    PfnFfxQuery Query = nullptr;
    PfnFfxDispatch Dispatch = nullptr;
    bool Tried = false;
};
FfxApi GFfx;

bool FfxLoad()
{
    if (GFfx.Tried)
        return GFfx.Create && GFfx.Destroy && GFfx.Query && GFfx.Dispatch;
    GFfx.Tried = true;
    GFfx.Module = LoadLibraryA("amd_fidelityfx_loader_vk.dll");
    if (!GFfx.Module)
    {
        LogError("FSR: amd_fidelityfx_loader_vk.dll was not found next to the game, so FSR 3.1 and FSR 4 are not offered\n");
        return false;
    }
    GFfx.Create = reinterpret_cast<PfnFfxCreateContext>(reinterpret_cast<void*>(GetProcAddress(GFfx.Module, "ffxCreateContext")));
    GFfx.Destroy = reinterpret_cast<PfnFfxDestroyContext>(reinterpret_cast<void*>(GetProcAddress(GFfx.Module, "ffxDestroyContext")));
    GFfx.Query = reinterpret_cast<PfnFfxQuery>(reinterpret_cast<void*>(GetProcAddress(GFfx.Module, "ffxQuery")));
    GFfx.Dispatch = reinterpret_cast<PfnFfxDispatch>(reinterpret_cast<void*>(GetProcAddress(GFfx.Module, "ffxDispatch")));
    if (!GFfx.Create || !GFfx.Destroy || !GFfx.Query || !GFfx.Dispatch)
    {
        LogError("FSR: the FidelityFX loader is missing functions\n");
        return false;
    }
    return true;
}

bool FsrDebug()
{
    static int Wanted = -1;
    if (Wanted < 0)
    {
        const char* Text = getenv("DELTASQUAD_FSR_DEBUG");
        Wanted = Text && Text[0] == '1' ? 1 : 0;
    }
    return Wanted == 1;
}

VkDeviceContext FsrDeviceContext()
{
    VkDeviceContext Context = {};
    Context.vkDevice = GDevice;
    Context.vkPhysicalDevice = GPhysical;
    Context.vkDeviceProcAddr = vkGetDeviceProcAddr;
    return Context;
}

// what the version query found for each of FSR 3.1 (0) and FSR 4 (1)
struct FsrVersion
{
    bool Present = false;
    uint64_t Id = 0;
    std::string Name;
};
FsrVersion GFsrVersion[2];
bool GFsrProbed;
bool GFsrBroken[2]; // a context could not be made, so it is not offered again

// the versions the card can run, asked once. FSR 4 is simply not in the list on a card that cannot run it.
void FsrProbe()
{
    if (GFsrProbed)
        return;
    if (!GDevice)
        return;
    GFsrProbed = true;
    if (!GRichDevice || !FfxLoad())
        return;
    VkDeviceContext Device = FsrDeviceContext();
    ffxQueryDescGetVersions Query = {};
    Query.header.type = FFX_API_QUERY_DESC_TYPE_GET_VERSIONS;
    Query.createDescType = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE;
    Query.device = &Device;
    uint64_t Count = 0;
    Query.outputCount = &Count;
    if (GFfx.Query(nullptr, &Query.header) != FFX_API_RETURN_OK || Count == 0)
    {
        LogError("FSR: the version query found nothing for this card\n");
        return;
    }
    std::vector<uint64_t> Ids(static_cast<size_t>(Count));
    std::vector<const char*> Names(static_cast<size_t>(Count), nullptr);
    Query.versionIds = Ids.data();
    Query.versionNames = Names.data();
    if (GFfx.Query(nullptr, &Query.header) != FFX_API_RETURN_OK)
    {
        LogError("FSR: the version query failed\n");
        return;
    }
    for (uint64_t i = 0; i < Count && i < Ids.size(); i++)
    {
        const std::string Name = Names[i] ? Names[i] : "";
        LogError("FSR: version %llx is %s\n", static_cast<unsigned long long>(Ids[i]), Name.c_str());
        // the first number in the name is the generation: 3 for FSR 3.1, 4 for FSR 4
        int Kind = -1;
        for (char Ch : Name)
        {
            if (Ch >= '0' && Ch <= '9')
            {
                Kind = Ch == '3' ? 0 : Ch == '4' ? 1 : -1;
                break;
            }
        }
        if (Kind < 0)
            continue;
        // the newest of each, a version a driver brings (bit 31) counts by the rest of its id
        if (!GFsrVersion[Kind].Present || (Ids[i] & 0x7fffffffull) > (GFsrVersion[Kind].Id & 0x7fffffffull))
        {
            GFsrVersion[Kind].Present = true;
            GFsrVersion[Kind].Id = Ids[i];
            GFsrVersion[Kind].Name = Name;
        }
    }
    LogError("FSR: 3.1 %s, 4 %s\n", GFsrVersion[0].Present ? "available" : "not available", GFsrVersion[1].Present ? "available" : "not available");
}

// whether an upscaler setting (see GUpscaler) can run here
bool FsrAvailable(int Upscaler)
{
    if (Upscaler <= 1)
        return true;
    if (Upscaler >= 2 + 2 * FsrPresets)
        return false;
    const int Kind = (Upscaler - 2) / FsrPresets;
    FsrProbe();
    // the depth copy is read as a 32 bit float, and the vectors need a blend state per attachment
    return GFsrVersion[Kind].Present && !GFsrBroken[Kind] && GDepthFormat == VK_FORMAT_D32_SFLOAT_S8_UINT && GIndependentBlend && GRichDevice;
}

float FsrRenderScale()
{
    if (GUpscaler < 2 || !FsrAvailable(GUpscaler))
        return 0.f;
    return 1.f / FsrRatios[(GUpscaler - 2) % FsrPresets];
}

bool PickDevice()
{
    uint32_t Count = 0;
    vkEnumeratePhysicalDevices(GInstance, &Count, nullptr);
    std::vector<VkPhysicalDevice> Devices(Count);
    vkEnumeratePhysicalDevices(GInstance, &Count, Devices.data());
    const char* Wanted = getenv("DELTASQUAD_VK_DEVICE");
    const int WantedIndex = Wanted ? atoi(Wanted) : -1;
    int BestScore = -1;
    for (uint32_t d = 0; d < Count; d++)
    {
        VkPhysicalDeviceProperties Properties;
        vkGetPhysicalDeviceProperties(Devices[d], &Properties);
        LogError("Vulkan: GPU %u: %s (api %u.%u.%u, driver 0x%x)\n", d, Properties.deviceName, VK_API_VERSION_MAJOR(Properties.apiVersion),
            VK_API_VERSION_MINOR(Properties.apiVersion), VK_API_VERSION_PATCH(Properties.apiVersion), Properties.driverVersion);
        if (Properties.apiVersion < VK_API_VERSION_1_3)
            continue;
        VkPhysicalDeviceVulkan13Features F13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        VkPhysicalDeviceVulkan12Features F12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
        F12.pNext = &F13;
        VkPhysicalDeviceFeatures2 Features = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        Features.pNext = &F12;
        vkGetPhysicalDeviceFeatures2(Devices[d], &Features);
        if (!F13.dynamicRendering || !F13.synchronization2 || !F12.hostQueryReset || !Features.features.textureCompressionBC)
            continue;
        uint32_t ExtensionCount = 0;
        vkEnumerateDeviceExtensionProperties(Devices[d], nullptr, &ExtensionCount, nullptr);
        std::vector<VkExtensionProperties> Extensions(ExtensionCount);
        vkEnumerateDeviceExtensionProperties(Devices[d], nullptr, &ExtensionCount, Extensions.data());
        bool Swapchain = false;
        for (const VkExtensionProperties& Property : Extensions)
            Swapchain |= strcmp(Property.extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0;
        if (!Swapchain)
            continue;
        uint32_t FamilyCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(Devices[d], &FamilyCount, nullptr);
        std::vector<VkQueueFamilyProperties> Families(FamilyCount);
        vkGetPhysicalDeviceQueueFamilyProperties(Devices[d], &FamilyCount, Families.data());
        int Family = -1;
        for (uint32_t f = 0; f < FamilyCount && Family < 0; f++)
        {
            VkBool32 Present = VK_FALSE;
            vkGetPhysicalDeviceSurfaceSupportKHR(Devices[d], f, GSurface, &Present);
            if ((Families[f].queueFlags & VK_QUEUE_GRAPHICS_BIT) && Present)
                Family = static_cast<int>(f);
        }
        if (Family < 0)
            continue;
        int Score = Properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 100 : Properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 50 : 10;
        if (WantedIndex == static_cast<int>(d))
            Score = 1000;
        if (Score > BestScore)
        {
            BestScore = Score;
            GPhysical = Devices[d];
            GQueueFamily = static_cast<uint32_t>(Family);
            GPreciseOcclusion = Features.features.occlusionQueryPrecise != VK_FALSE;
            GIndependentBlend = Features.features.independentBlend != VK_FALSE;
        }
    }
    if (!GPhysical)
    {
        LogError("Vulkan: no GPU supports what this backend needs (Vulkan 1.3 with dynamic rendering, synchronization2, texture compression and a swap chain)\n");
        return false;
    }
    vkGetPhysicalDeviceProperties(GPhysical, &GProperties);
    vkGetPhysicalDeviceMemoryProperties(GPhysical, &GMemoryProperties);
    GUniformAlignment = std::max<VkDeviceSize>(256, GProperties.limits.minUniformBufferOffsetAlignment);
    LogError("Vulkan: using %s\n", GProperties.deviceName);
    return true;
}

bool CreateDevice()
{
    const float Priority = 1.f;
    VkDeviceQueueCreateInfo Queue = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    Queue.queueFamilyIndex = GQueueFamily;
    Queue.queueCount = 1;
    Queue.pQueuePriorities = &Priority;

    // the FidelityFX upscalers ask a lot of the device (16 bit and integer shader types, subgroup operations, cooperative matrices,
    // dot products and more, differing by version and card). with their DLLs next to the game every feature the card has of Vulkan 1.1 to
    // 1.3 is turned on, and the few extensions that matter. without them the device is the small one it always was.
    const char* Minimal = getenv("DELTASQUAD_VK_MINIMAL");
    GRichDevice = !(Minimal && Minimal[0] == '1') && FfxLoad();
    std::vector<const char*> Extensions = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    uint32_t ExtensionCount = 0;
    vkEnumerateDeviceExtensionProperties(GPhysical, nullptr, &ExtensionCount, nullptr);
    std::vector<VkExtensionProperties> Available(ExtensionCount);
    vkEnumerateDeviceExtensionProperties(GPhysical, nullptr, &ExtensionCount, Available.data());
    auto HasExtension = [&](const char* Name) {
        for (const VkExtensionProperties& Property : Available)
        {
            if (strcmp(Property.extensionName, Name) == 0)
                return true;
        }
        return false;
    };

    VkPhysicalDeviceVulkan13Features F13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    VkPhysicalDeviceVulkan12Features F12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    VkPhysicalDeviceVulkan11Features F11 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES};
    VkPhysicalDeviceCooperativeMatrixFeaturesKHR Cooperative = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COOPERATIVE_MATRIX_FEATURES_KHR};
    VkPhysicalDeviceShaderImageAtomicInt64FeaturesEXT ImageAtomics = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_IMAGE_ATOMIC_INT64_FEATURES_EXT};
    VkPhysicalDeviceComputeShaderDerivativesFeaturesKHR Derivatives = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COMPUTE_SHADER_DERIVATIVES_FEATURES_KHR};
#ifdef VK_EXT_shader_float8
    VkPhysicalDeviceShaderFloat8FeaturesEXT Float8 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT8_FEATURES_EXT};
#endif
    VkPhysicalDeviceFeatures2 Features = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    // the chain: Vulkan 1.2 and 1.3 always, the rest only for FidelityFX
    VkBaseOutStructure Root = {};
    VkBaseOutStructure** Tail = &Root.pNext;
    auto Link = [&](void* Structure) {
        VkBaseOutStructure* Base = static_cast<VkBaseOutStructure*>(Structure);
        *Tail = Base;
        Tail = &Base->pNext;
    };
    Link(&F12);
    Link(&F13);
    if (GRichDevice)
    {
        Link(&F11);
        if (HasExtension(VK_KHR_COOPERATIVE_MATRIX_EXTENSION_NAME))
        {
            Extensions.push_back(VK_KHR_COOPERATIVE_MATRIX_EXTENSION_NAME);
            Link(&Cooperative);
        }
        if (HasExtension(VK_EXT_SHADER_IMAGE_ATOMIC_INT64_EXTENSION_NAME))
        {
            Extensions.push_back(VK_EXT_SHADER_IMAGE_ATOMIC_INT64_EXTENSION_NAME);
            Link(&ImageAtomics);
        }
        if (HasExtension(VK_KHR_COMPUTE_SHADER_DERIVATIVES_EXTENSION_NAME))
        {
            Extensions.push_back(VK_KHR_COMPUTE_SHADER_DERIVATIVES_EXTENSION_NAME);
            Link(&Derivatives);
        }
#ifdef VK_EXT_shader_float8
        if (HasExtension(VK_EXT_SHADER_FLOAT8_EXTENSION_NAME))
        {
            Extensions.push_back(VK_EXT_SHADER_FLOAT8_EXTENSION_NAME);
            Link(&Float8);
        }
#endif
    }
    Features.pNext = Root.pNext;
    if (GRichDevice)
    {
        // what the card has: asked for, and then turned on as it is (less a few that cost speed or need more set up)
        VkPhysicalDeviceFeatures2 Supported = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        Supported.pNext = Root.pNext;
        vkGetPhysicalDeviceFeatures2(GPhysical, &Supported);
        // the ones that need something else turned on that is not, and the ones that cost speed
        F13.robustImageAccess = VK_FALSE;
        F11.protectedMemory = VK_FALSE;
        F11.multiviewGeometryShader = VK_FALSE;
        F11.multiviewTessellationShader = VK_FALSE;
        ImageAtomics.sparseImageInt64Atomics = VK_FALSE;
        Cooperative.cooperativeMatrixRobustBufferAccess = VK_FALSE;
        const VkPhysicalDeviceFeatures& Has = Supported.features;
        Features.features.shaderInt16 = Has.shaderInt16;
        Features.features.shaderInt64 = Has.shaderInt64;
        Features.features.shaderStorageImageExtendedFormats = Has.shaderStorageImageExtendedFormats;
        Features.features.shaderStorageImageReadWithoutFormat = Has.shaderStorageImageReadWithoutFormat;
        Features.features.shaderStorageImageWriteWithoutFormat = Has.shaderStorageImageWriteWithoutFormat;
        Features.features.fragmentStoresAndAtomics = Has.fragmentStoresAndAtomics;
        Features.features.vertexPipelineStoresAndAtomics = Has.vertexPipelineStoresAndAtomics;
        Features.features.shaderImageGatherExtended = Has.shaderImageGatherExtended;
    }
    else
    {
        F13.dynamicRendering = VK_TRUE;
        F13.synchronization2 = VK_TRUE;
        F12.hostQueryReset = VK_TRUE;
    }
    // anisotropic filtering: on wherever the card has it (every desktop one does)
    VkPhysicalDeviceFeatures CardFeatures = {};
    vkGetPhysicalDeviceFeatures(GPhysical, &CardFeatures);
    GAnisoSupported = CardFeatures.samplerAnisotropy == VK_TRUE;
    Features.features.samplerAnisotropy = GAnisoSupported ? VK_TRUE : VK_FALSE;
    Features.features.textureCompressionBC = VK_TRUE;
    Features.features.occlusionQueryPrecise = GPreciseOcclusion ? VK_TRUE : VK_FALSE;
    Features.features.independentBlend = GIndependentBlend ? VK_TRUE : VK_FALSE;
    VkDeviceCreateInfo Info = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    Info.pNext = &Features;
    Info.queueCreateInfoCount = 1;
    Info.pQueueCreateInfos = &Queue;
    Info.enabledExtensionCount = static_cast<uint32_t>(Extensions.size());
    Info.ppEnabledExtensionNames = Extensions.data();
    if (!Check(vkCreateDevice(GPhysical, &Info, nullptr, &GDevice), "vkCreateDevice"))
    {
        if (!GRichDevice)
            return false;
        // the big device was refused: the small one, and no FSR 3.1 or 4
        LogError("Vulkan: the device with FidelityFX's features was refused, trying the plain one\n");
        GRichDevice = false;
        VkPhysicalDeviceVulkan13Features P13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        P13.dynamicRendering = VK_TRUE;
        P13.synchronization2 = VK_TRUE;
        VkPhysicalDeviceVulkan12Features P12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
        P12.hostQueryReset = VK_TRUE;
        P12.pNext = &P13;
        VkPhysicalDeviceFeatures2 Plain = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        Plain.features.samplerAnisotropy = GAnisoSupported ? VK_TRUE : VK_FALSE;
        Plain.features.textureCompressionBC = VK_TRUE;
        Plain.features.occlusionQueryPrecise = GPreciseOcclusion ? VK_TRUE : VK_FALSE;
        Plain.features.independentBlend = GIndependentBlend ? VK_TRUE : VK_FALSE;
        Plain.pNext = &P12;
        const char* PlainExtensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
        Info.pNext = &Plain;
        Info.enabledExtensionCount = 1;
        Info.ppEnabledExtensionNames = PlainExtensions;
        if (!Check(vkCreateDevice(GPhysical, &Info, nullptr, &GDevice), "vkCreateDevice"))
            return false;
    }
    vkGetDeviceQueue(GDevice, GQueueFamily, 0, &GQueue);
    // the game's depth image: 32 bit float with stencil where there is one, the 24 bit one otherwise
    VkFormatProperties Properties;
    vkGetPhysicalDeviceFormatProperties(GPhysical, VK_FORMAT_D32_SFLOAT_S8_UINT, &Properties);
    const VkFormatFeatureFlags Needed = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_TRANSFER_SRC_BIT | VK_FORMAT_FEATURE_TRANSFER_DST_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
    if ((Properties.optimalTilingFeatures & Needed) != Needed)
        GDepthFormat = VK_FORMAT_D24_UNORM_S8_UINT;
    return true;
}

// the memory the ring lives in, mapped. memory the cpu writes and the gpu reads is in the card itself when the PCI window is open
// to all of it (resizable BAR), otherwise in system memory.
bool MakeRing(FSlot& Slot)
{
    VkBufferCreateInfo Info = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    Info.size = GRingSize + 8192;
    Info.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT
        | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    Info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (!Check(vkCreateBuffer(GDevice, &Info, nullptr, &Slot.Ring), "vkCreateBuffer (ring)"))
        return false;
    VkMemoryRequirements Requirements;
    vkGetBufferMemoryRequirements(GDevice, Slot.Ring, &Requirements);
    const VkMemoryPropertyFlags Host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    bool BigWindow = false;
    for (uint32_t t = 0; t < GMemoryProperties.memoryTypeCount; t++)
    {
        const VkMemoryType& Type = GMemoryProperties.memoryTypes[t];
        if ((Type.propertyFlags & (Host | VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) == (Host | VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) && (Requirements.memoryTypeBits & (1u << t))
            && GMemoryProperties.memoryHeaps[Type.heapIndex].size > (3ull << 29))
            BigWindow = true;
    }
    bool Got = BigWindow && AllocMemory(Requirements, Host | VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, true, true, Slot.RingMemory);
    if (!Got)
        Got = AllocMemory(Requirements, Host, true, true, Slot.RingMemory);
    if (!Got || vkBindBufferMemory(GDevice, Slot.Ring, Slot.RingMemory.Memory, Slot.RingMemory.Offset) != VK_SUCCESS)
    {
        LogError("Vulkan: no memory for the frame ring\n");
        return false;
    }
    Slot.RingBase = static_cast<uint8_t*>(Slot.RingMemory.Mapped);
    VkBufferViewCreateInfo View = {VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO};
    View.buffer = Slot.Ring;
    View.format = VK_FORMAT_R32_UINT;
    View.range = GRingSize + 8192;
    return Check(vkCreateBufferView(GDevice, &View, nullptr, &Slot.RingView), "vkCreateBufferView (ring)");
}

bool MakeSlots()
{
    for (FSlot& Slot : GSlots)
    {
        VkCommandPoolCreateInfo Pool = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        Pool.queueFamilyIndex = GQueueFamily;
        VkCommandBufferAllocateInfo Allocate = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        Allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        Allocate.commandBufferCount = 1;
        VkFenceCreateInfo Fence = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        VkSemaphoreCreateInfo Semaphore = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        if (!Check(vkCreateCommandPool(GDevice, &Pool, nullptr, &Slot.Pool), "vkCreateCommandPool"))
            return false;
        Allocate.commandPool = Slot.Pool;
        if (!Check(vkAllocateCommandBuffers(GDevice, &Allocate, &Slot.Cmd), "vkAllocateCommandBuffers")
            || !Check(vkAllocateCommandBuffers(GDevice, &Allocate, &Slot.SkinCmd), "vkAllocateCommandBuffers (skin)")
            || !Check(vkCreateFence(GDevice, &Fence, nullptr, &Slot.Fence), "vkCreateFence")
            || !Check(vkCreateSemaphore(GDevice, &Semaphore, nullptr, &Slot.ImageAvailable), "vkCreateSemaphore")
            || !MakeRing(Slot))
            return false;
    }
    return true;
}

// ---- hdr display state (windows) ----

#ifdef _WIN32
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
    SDL_SysWMinfo Info;
    SDL_VERSION(&Info.version);
    if (!GWindow || !SDL_GetWindowWMInfo(GWindow, &Info))
        return;
    HMONITOR Monitor = MonitorFromWindow(Info.info.win.window, MONITOR_DEFAULTTONEAREST);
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
#else
void PollDisplay() {}
#endif

// ---- the swap chain ----

void DestroySwapchain()
{
    for (VkSemaphore Semaphore : GRenderDone)
        vkDestroySemaphore(GDevice, Semaphore, nullptr);
    GRenderDone.clear();
    for (VkImageView View : GSwapViews)
        vkDestroyImageView(GDevice, View, nullptr);
    GSwapViews.clear();
    GSwapImages.clear();
    if (GSwapchain)
        vkDestroySwapchainKHR(GDevice, GSwapchain, nullptr);
    GSwapchain = VK_NULL_HANDLE;
}

// the swap chain in hdr (16 bit float, scRGB: linear, 1.0 being 80 nits) or in the ordinary 8 bit one, for the window's present
// size. false when the window has no size (minimised) or the chain could not be made.
bool CreateSwapchain(bool Hdr)
{
    VkSurfaceCapabilitiesKHR Capabilities;
    if (!Check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(GPhysical, GSurface, &Capabilities), "vkGetPhysicalDeviceSurfaceCapabilitiesKHR"))
        return false;
    int DrawableW = 0, DrawableH = 0;
    SDL_Vulkan_GetDrawableSize(GWindow, &DrawableW, &DrawableH);
    VkExtent2D Extent = Capabilities.currentExtent;
    if (Extent.width == 0xffffffffu)
    {
        Extent.width = std::min(std::max(static_cast<uint32_t>(std::max(DrawableW, 0)), Capabilities.minImageExtent.width), Capabilities.maxImageExtent.width);
        Extent.height = std::min(std::max(static_cast<uint32_t>(std::max(DrawableH, 0)), Capabilities.minImageExtent.height), Capabilities.maxImageExtent.height);
    }
    if (Extent.width == 0 || Extent.height == 0)
        return false;

    uint32_t FormatCount = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(GPhysical, GSurface, &FormatCount, nullptr);
    std::vector<VkSurfaceFormatKHR> Formats(FormatCount);
    vkGetPhysicalDeviceSurfaceFormatsKHR(GPhysical, GSurface, &FormatCount, Formats.data());
    VkSurfaceFormatKHR Chosen = {VK_FORMAT_UNDEFINED, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR};
    for (const VkSurfaceFormatKHR& Format : Formats)
    {
        if (Hdr && Format.format == VK_FORMAT_R16G16B16A16_SFLOAT && Format.colorSpace == VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT)
            Chosen = Format;
        // the game's image holds display (gamma) values and the blit writes them as they are, so a format that converts is not wanted
        else if (!Hdr && Chosen.format == VK_FORMAT_UNDEFINED && Format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR
            && (Format.format == VK_FORMAT_B8G8R8A8_UNORM || Format.format == VK_FORMAT_R8G8B8A8_UNORM))
            Chosen = Format;
    }
    if (Chosen.format == VK_FORMAT_UNDEFINED)
    {
        if (Hdr)
        {
            LogError("PortHDR: the surface has no scRGB format\n");
            GHDRFailed = true;
            return CreateSwapchain(false);
        }
        LogError("Vulkan: the surface has no 8 bit format the blit can write\n");
        return false;
    }

    uint32_t ModeCount = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(GPhysical, GSurface, &ModeCount, nullptr);
    std::vector<VkPresentModeKHR> Modes(ModeCount);
    vkGetPhysicalDeviceSurfacePresentModesKHR(GPhysical, GSurface, &ModeCount, Modes.data());
    VkPresentModeKHR Mode = VK_PRESENT_MODE_FIFO_KHR;
    if (!GVSync)
    {
        // as fast as the game goes: immediate (it may tear), else the newest frame wins (mailbox)
        for (VkPresentModeKHR Candidate : Modes)
        {
            if (Candidate == VK_PRESENT_MODE_IMMEDIATE_KHR)
                Mode = Candidate;
        }
        if (Mode == VK_PRESENT_MODE_FIFO_KHR)
        {
            for (VkPresentModeKHR Candidate : Modes)
            {
                if (Candidate == VK_PRESENT_MODE_MAILBOX_KHR)
                    Mode = Candidate;
            }
        }
    }

    vkDeviceWaitIdle(GDevice);
    DestroySwapchain();
    uint32_t ImageCount = std::max(Capabilities.minImageCount, 3u);
    if (Capabilities.maxImageCount > 0)
        ImageCount = std::min(ImageCount, Capabilities.maxImageCount);
    VkSwapchainCreateInfoKHR Info = {VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    Info.surface = GSurface;
    Info.minImageCount = ImageCount;
    Info.imageFormat = Chosen.format;
    Info.imageColorSpace = Chosen.colorSpace;
    Info.imageExtent = Extent;
    Info.imageArrayLayers = 1;
    Info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    Info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    Info.preTransform = Capabilities.currentTransform;
    Info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    Info.presentMode = Mode;
    Info.clipped = VK_TRUE;
    if (!Check(vkCreateSwapchainKHR(GDevice, &Info, nullptr, &GSwapchain), "vkCreateSwapchainKHR"))
    {
        GSwapchain = VK_NULL_HANDLE;
        if (Hdr)
        {
            GHDRFailed = true;
            return CreateSwapchain(false);
        }
        return false;
    }
    uint32_t Count = 0;
    vkGetSwapchainImagesKHR(GDevice, GSwapchain, &Count, nullptr);
    GSwapImages.resize(Count);
    vkGetSwapchainImagesKHR(GDevice, GSwapchain, &Count, GSwapImages.data());
    for (VkImage Image : GSwapImages)
    {
        VkImageViewCreateInfo View = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        View.image = Image;
        View.viewType = VK_IMAGE_VIEW_TYPE_2D;
        View.format = Chosen.format;
        View.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VkImageView Created = VK_NULL_HANDLE;
        Check(vkCreateImageView(GDevice, &View, nullptr, &Created), "vkCreateImageView (swap)");
        GSwapViews.push_back(Created);
        VkSemaphoreCreateInfo Semaphore = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VkSemaphore Done = VK_NULL_HANDLE;
        Check(vkCreateSemaphore(GDevice, &Semaphore, nullptr, &Done), "vkCreateSemaphore (swap)");
        GRenderDone.push_back(Done);
    }
    GSwapFormat = Chosen.format;
    GSwapExtent = Extent;
    GHDRActive = Hdr;
    GPresentModeImmediate = !GVSync; // what the chain was made for, whether or not the surface had a mode for it
    GSwapDirty = false;
    LogError("PortHDR: swap chain is %s, %ux%u, %u images, present mode %d\n", Hdr ? "hdr" : "sdr", Extent.width, Extent.height, Count, static_cast<int>(Mode));
    return true;
}

// ---- recording: rendering instances, dynamic state ----

// a stage with no texture reads (0, 0, 0, 0) from the scene shader, as an empty slot does on d3d11, and (0, 0, 0, 1) from a
// hardware program, as on d3d9
FTexture GDummyClear, GDummyClearCube, GDummyBlack, GDummyBlackCube;

void MakeDummies()
{
    auto Make = [](FTexture& Texture, bool Cube, uint32_t Color) {
        Texture = FTexture();
        Texture.Cube = Cube;
        if (!CreateImage(Texture.Img, VK_FORMAT_B8G8R8A8_UNORM, 1, 1, 1, Cube ? 6 : 1, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, Cube, VK_IMAGE_ASPECT_COLOR_BIT))
            return;
        for (int Layer = 0; Layer < (Cube ? 6 : 1); Layer++)
            CopyToImage(Texture.Img, 0, Layer, &Color, 4);
    };
    Make(GDummyClear, false, 0x00000000u);
    Make(GDummyClearCube, true, 0x00000000u);
    Make(GDummyBlack, false, 0xff000000u);
    Make(GDummyBlackCube, true, 0xff000000u);
}

// the motion vectors' image: the game's physical size, two half floats a pixel
bool EnsureVelocityTarget()
{
    if (GVelocity.Img.Image && GVelocity.Img.Width == GPhysW && GVelocity.Img.Height == GPhysH)
        return true;
    ReleaseTexture(GVelocity);
    if (GPhysW <= 0 || GPhysH <= 0 || !MakeRenderImage(GVelocity, GPhysW, GPhysH, VK_FORMAT_R16G16B16A16_SFLOAT))
    {
        GVelocity = FTexture();
        return false;
    }
    GVelocityFresh = true;
    return true;
}

// whether drawing into Color and Depth also writes the motion vectors: the world's image, which has the game's size and its depth. the game
// draws the world into the main image or, with its post effects on, into a scene target of the same size that shares that depth image
bool VelocityAttached(const FImage* Color, const FImage* Depth)
{
    return GVelocityOn && Depth && GDepth && Depth == &GDepth->Img && GVelocity.Img.Image && Color->Width == GVelocity.Img.Width &&
        Color->Height == GVelocity.Img.Height;
}

// begins drawing into Color (and Depth, which may be null) unless that is already going on
void BeginRenderingOn(FImage* Color, FImage* Depth)
{
    if (GRendering && GRenderColor == Color && GRenderDepth == Depth)
        return;
    EndRenderingNow();
    Transition(*Color, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    if (Depth)
        Transition(*Depth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
    const bool Velocity = VelocityAttached(Color, Depth);
    VkRenderingAttachmentInfo ColorInfos[2] = {{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO}, {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO}};
    if (Velocity)
    {
        Transition(GVelocity.Img, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        ColorInfos[1].imageView = GVelocity.Img.View;
        ColorInfos[1].imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        // zero is no motion, which is what the sky and the blended things that write none are left as
        ColorInfos[1].loadOp = GVelocityFresh ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
        ColorInfos[1].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        ColorInfos[1].clearValue.color = {{0.f, 0.f, 0.f, 0.f}};
        GVelocityFresh = false;
    }
    VkRenderingAttachmentInfo ColorInfo = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    ColorInfo.imageView = Color->View;
    ColorInfo.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    ColorInfo.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    ColorInfo.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingAttachmentInfo DepthInfo = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    if (Depth)
    {
        DepthInfo.imageView = Depth->View;
        DepthInfo.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        DepthInfo.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        DepthInfo.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    }
    VkRenderingInfo Info = {VK_STRUCTURE_TYPE_RENDERING_INFO};
    Info.renderArea = {{0, 0}, {static_cast<uint32_t>(Color->Width), static_cast<uint32_t>(Color->Height)}};
    Info.layerCount = 1;
    ColorInfos[0] = ColorInfo;
    Info.colorAttachmentCount = Velocity ? 2 : 1;
    Info.pColorAttachments = ColorInfos;
    Info.pDepthAttachment = Depth ? &DepthInfo : nullptr;
    Info.pStencilAttachment = Depth ? &DepthInfo : nullptr;
    vkCmdBeginRendering(Cmd(), &Info);
    GRendering = true;
    GRenderColor = Color;
    GRenderDepth = Depth;
    GRenderVelocity = Velocity;
    if (GActiveQuery >= 0 && !GQueryOpen)
    {
        vkCmdBeginQuery(Cmd(), GQueryPool, static_cast<uint32_t>(GActiveQuery), GPreciseOcclusion ? VK_QUERY_CONTROL_PRECISE_BIT : 0);
        GQueryOpen = true;
    }
}

FImage* CurrentColor() { return GCurrentTarget ? &GCurrentTarget->Color.Img : &GImage.Img; }
FImage* CurrentDepth()
{
    FDepth* Depth = GCurrentTarget ? GCurrentTarget->Depth : GDepth;
    return Depth && Depth->Img.Image ? &Depth->Img : nullptr;
}

// the colour and depth the next draw or clear goes to
void ApplyTarget()
{
    if (GBuffersDirty)
        BufferBarrier();
    BeginRenderingOn(CurrentColor(), CurrentDepth());
}

// whether a draw goes to an image of the game's size, the only ones that are jittered and give the camera
bool FrameSizedTarget()
{
    return !GCurrentTarget || (GCurrentTarget->Width == GTargetWidth && GCurrentTarget->Height == GTargetHeight);
}

// how many texels a pixel of the engine's viewport is in the current target (the supersampled targets are larger)
float TexelsPerPixelX() { return FrameSizedTarget() && GTargetWidth > 0 ? static_cast<float>(GPhysW) / GTargetWidth : 1.f; }
float TexelsPerPixelY() { return FrameSizedTarget() && GTargetHeight > 0 ? static_cast<float>(GPhysH) / GTargetHeight : 1.f; }

// the viewport has Direct3D's orientation (clip y up, window y down) through a negative height
void SetViewportAndScissor(float X, float Y, float W, float H, int TargetW, int TargetH)
{
    FDynamicState& D = GDyn;
    if (D.Viewport[0] != X || D.Viewport[1] != Y || D.Viewport[2] != W || D.Viewport[3] != H)
    {
        const VkViewport Viewport = {X, Y + H, W, -H, 0.f, 1.f};
        vkCmdSetViewport(Cmd(), 0, 1, &Viewport);
        D.Viewport[0] = X; D.Viewport[1] = Y; D.Viewport[2] = W; D.Viewport[3] = H;
    }
    if (D.ScissorW != TargetW || D.ScissorH != TargetH)
    {
        const VkRect2D Scissor = {{0, 0}, {static_cast<uint32_t>(TargetW), static_cast<uint32_t>(TargetH)}};
        vkCmdSetScissor(Cmd(), 0, 1, &Scissor);
        D.ScissorW = TargetW;
        D.ScissorH = TargetH;
    }
}

// the engine's compare and stencil operation numbers are d3d's (1 to 8); Vulkan's start at 0
VkCompareOp StencilCompare(int Value)
{
    return Value >= 1 && Value <= 8 ? static_cast<VkCompareOp>(Value - 1) : VK_COMPARE_OP_ALWAYS;
}

VkStencilOp StencilOperation(int Value)
{
    return Value >= 1 && Value <= 8 ? static_cast<VkStencilOp>(Value - 1) : VK_STENCIL_OP_KEEP;
}

// the culling, depth and stencil state of a draw, all set on the command buffer
void SetRasterState(const DrawState& S)
{
    FDynamicState& D = GDyn;
    const int Cull = S.Cull & 3;
    if (D.Cull != Cull)
    {
        vkCmdSetCullMode(Cmd(), Cull == 0 ? VK_CULL_MODE_NONE : VK_CULL_MODE_BACK_BIT);
        // cull 2 culls counter clockwise triangles, so clockwise ones are the front
        vkCmdSetFrontFace(Cmd(), Cull != 2 ? VK_FRONT_FACE_COUNTER_CLOCKWISE : VK_FRONT_FACE_CLOCKWISE);
        D.Cull = Cull;
    }
    if (D.Bias != S.ZBias)
    {
        // pulls decals and projectors toward the camera, as the xbox z bias does
        vkCmdSetDepthBias(Cmd(), S.ZBias ? static_cast<float>(-2 * S.ZBias) : 0.f, 0.f, S.ZBias ? -1.f : 0.f);
        D.Bias = S.ZBias;
    }
    if (!D.Valid)
    {
        vkCmdSetDepthTestEnable(Cmd(), VK_TRUE);
        vkCmdSetStencilTestEnable(Cmd(), VK_TRUE);
        D.Valid = true;
    }
    const int Test = S.DepthTest ? 1 : 0, Write = S.DepthWrite ? 1 : 0;
    if (D.DepthTest != Test)
    {
        vkCmdSetDepthCompareOp(Cmd(), Test ? VK_COMPARE_OP_LESS_OR_EQUAL : VK_COMPARE_OP_ALWAYS);
        D.DepthTest = Test;
    }
    if (D.DepthWrite != Write)
    {
        vkCmdSetDepthWriteEnable(Cmd(), Write ? VK_TRUE : VK_FALSE);
        D.DepthWrite = Write;
    }
    if (D.StencilOps[0] != S.StencilTest || D.StencilOps[1] != S.StencilFail || D.StencilOps[2] != S.StencilZFail || D.StencilOps[3] != S.StencilPass)
    {
        vkCmdSetStencilOp(Cmd(), VK_STENCIL_FACE_FRONT_AND_BACK, StencilOperation(S.StencilFail), StencilOperation(S.StencilPass), StencilOperation(S.StencilZFail),
            StencilCompare(S.StencilTest));
        D.StencilOps[0] = S.StencilTest; D.StencilOps[1] = S.StencilFail; D.StencilOps[2] = S.StencilZFail; D.StencilOps[3] = S.StencilPass;
    }
    const int ReadMask = static_cast<int>(S.StencilMask & 0xff), WriteMask = static_cast<int>(S.StencilWriteMask & 0xff), Ref = static_cast<int>(S.StencilRef & 0xff);
    if (D.StencilMask != ReadMask)
    {
        vkCmdSetStencilCompareMask(Cmd(), VK_STENCIL_FACE_FRONT_AND_BACK, static_cast<uint32_t>(ReadMask));
        D.StencilMask = ReadMask;
    }
    if (D.StencilWrite != WriteMask)
    {
        vkCmdSetStencilWriteMask(Cmd(), VK_STENCIL_FACE_FRONT_AND_BACK, static_cast<uint32_t>(WriteMask));
        D.StencilWrite = WriteMask;
    }
    if (D.StencilRef != Ref)
    {
        vkCmdSetStencilReference(Cmd(), VK_STENCIL_FACE_FRONT_AND_BACK, static_cast<uint32_t>(Ref));
        D.StencilRef = Ref;
    }
}

void BindPipeline(VkPipeline Pipeline)
{
    if (GDyn.Pipeline != Pipeline)
    {
        vkCmdBindPipeline(Cmd(), VK_PIPELINE_BIND_POINT_GRAPHICS, Pipeline);
        GDyn.Pipeline = Pipeline;
    }
}

// ---- anti-aliasing and upscaling ----

bool PostShaderReady(int Id)
{
    if (GPostModules[Id])
        return true;
    if (GPostShaderFailed[Id] || !GDevice)
        return false;
    static std::string Source;
    if (Source.empty())
        Source = PostSource();
    GPostModules[Id] = CompileHlsl(Source, PostEntries[Id], false, "post");
    if (GPostModules[Id])
        return true;
    GPostShaderFailed[Id] = true;
    LogError("PortAA: the %s pass could not be made, so that mode is off\n", PostEntries[Id]);
    return false;
}

bool MakePostTarget(int Width, int Height, VkFormat Format, FTexture& Color)
{
    if (!MakeRenderImage(Color, Width, Height, Format))
    {
        LogError("PortAA: a %dx%d image could not be made\n", Width, Height);
        return false;
    }
    return true;
}

void ReleasePostTargets()
{
    ReleaseTexture(GAAOut);
    ReleaseTexture(GEdges);
    ReleaseTexture(GWeights);
    for (int i = 0; i < 2; i++)
        ReleaseTexture(GHistory[i]);
    ReleaseTexture(GUpscaled);
    ReleaseTexture(GDown);
    ReleaseTexture(GFsrFinal);
    ReleaseTexture(GHudBase);
    DestroyImage(GFsrOut);
    GFsrWorld = nullptr;
    FsrReleaseContexts();
    ReleaseTexture(GVelocity);
    ReleaseTexture(GVelocityFinal);
    GVelocityFinished = GVelocityFinalOk = false;
    DestroyImage(GDepthSnap);
    GUpscaledW = GUpscaledH = 0;
    GHistoryValid = false;
    GPrevCamValid = false;
    GDepthSnapTaken = false;
}

bool EnsureSpatialTargets(bool NeedSmaa)
{
    if (!GAAOut.Img.Image && !MakePostTarget(GPhysW, GPhysH, VK_FORMAT_R16G16B16A16_SFLOAT, GAAOut))
        return false;
    if (NeedSmaa)
    {
        if (!GEdges.Img.Image && !MakePostTarget(GPhysW, GPhysH, VK_FORMAT_R8G8_UNORM, GEdges))
            return false;
        if (!GWeights.Img.Image && !MakePostTarget(GPhysW, GPhysH, VK_FORMAT_R8G8B8A8_UNORM, GWeights))
            return false;
    }
    return true;
}

bool EnsureDepthSnapTarget();

bool EnsureTemporalTargets()
{
    for (int i = 0; i < 2; i++)
    {
        if (!GHistory[i].Img.Image && !MakePostTarget(GPhysW, GPhysH, VK_FORMAT_R16G16B16A16_SFLOAT, GHistory[i]))
            return false;
    }
    return EnsureDepthSnapTarget();
}

bool EnsureDepthSnapTarget()
{
    if (!GDepthSnap.Image)
    {
        // a copy of the scene's depth, which the resolve reads
        // the depth aspect alone when the game's depth is 32 bit float (a copy between the two is allowed), which is what FSR reads
        const bool DepthOnly = GDepthFormat == VK_FORMAT_D32_SFLOAT_S8_UINT;
        if (!CreateImage(GDepthSnap, DepthOnly ? VK_FORMAT_D32_SFLOAT : GDepthFormat, GPhysW, GPhysH, 1, 1, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, false,
            DepthOnly ? VK_IMAGE_ASPECT_DEPTH_BIT : (VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT)))
        {
            LogError("PortAA: the depth copy could not be made\n");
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

// compiles what the chosen modes use, at the start of a frame so the first frame in a mode does not stall mid way
void PreparePost()
{
    GPostDirty = false;
    if (GSsaaScale > 1.f)
        PostShaderReady(PsDown);
    if (GAAMode == 0 && GUpscaler == 0)
        return;
    PostShaderReady(PsCopy);
    if (GUpscaler >= 2)
    {
        PostShaderReady(PsVelFix);
        PostShaderReady(PsFsrCompose);
    }
    switch (GAAMode)
    {
    case 1: PostShaderReady(PsFxaa); break;
    case 2: PostShaderReady(PsSmaaEdges); PostShaderReady(PsSmaaWeights); PostShaderReady(PsSmaaBlend); break;
    case 3: PostShaderReady(PsTaa); break;
    default: break;
    }
    if (GUpscaler >= 1)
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

PostConstants SizeConstants(int Width, int Height)
{
    PostConstants C = {};
    C.Size[0] = static_cast<float>(Width);
    C.Size[1] = static_cast<float>(Height);
    C.Size[2] = 1.f / static_cast<float>(Width);
    C.Size[3] = 1.f / static_cast<float>(Height);
    return C;
}

// a fullscreen triangle into whatever is being rendered to now: Kind 2 is a post pass (Id is its shader), 3 the plain blit. the
// textures are the pass's t0, t1, t2 and its depth input.
void DrawFullscreen(int Kind, int Id, VkShaderModule PS, VkFormat TargetFormat, int TargetWidth, int TargetHeight, float X, float Y, float W, float H,
    FImage* S0, FImage* S1, FImage* S2, FImage* S3, const void* Constants, size_t ConstantBytes)
{
    VkPipeline Pipeline = GetPipeline(Kind, reinterpret_cast<const void*>(static_cast<intptr_t>(Id + 1)), GPostLayout, GBlitVS, PS, BlendKey(false, 2, 1),
        VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, TargetFormat, VK_FORMAT_UNDEFINED);
    if (!Pipeline)
        return;
    VkDeviceSize UniformOffset;
    uint8_t* Memory = RingAlloc((sizeof(PostConstants) + 15) & ~15u, GUniformAlignment, UniformOffset);
    memset(Memory, 0, sizeof(PostConstants));
    memcpy(Memory, Constants, ConstantBytes);
    VkDescriptorSet Set = AllocSet(GPostSetLayout);
    if (!Set)
        return;
    const VkDescriptorBufferInfo Uniform = {GSlots[GSlot].Ring, UniformOffset, sizeof(PostConstants)};
    FImage* Sources[4] = {S0, S1, S2, S3};
    VkDescriptorImageInfo Images[4];
    for (int i = 0; i < 4; i++)
    {
        const FImage* Source = Sources[i];
        if (Source && Source->Image)
        {
            Images[i].sampler = VK_NULL_HANDLE;
            // the depth copy is read through its depth aspect
            Images[i].imageView = i == 3 ? Source->DepthView : Source->View;
            Images[i].imageLayout = i == 3 ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        }
        else
        {
            Images[i].sampler = VK_NULL_HANDLE;
            Images[i].imageView = GDummyClear.Img.View;
            Images[i].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        }
    }
    VkDescriptorImageInfo Sampler = {GBlitSampler, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
    VkWriteDescriptorSet Writes[3] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}};
    Writes[0].dstSet = Set;
    Writes[0].dstBinding = 0;
    Writes[0].descriptorCount = 1;
    Writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    Writes[0].pBufferInfo = &Uniform;
    Writes[1].dstSet = Set;
    Writes[1].dstBinding = 1;
    Writes[1].descriptorCount = 4;
    Writes[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    Writes[1].pImageInfo = Images;
    Writes[2].dstSet = Set;
    Writes[2].dstBinding = 5;
    Writes[2].descriptorCount = 1;
    Writes[2].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
    Writes[2].pImageInfo = &Sampler;
    vkUpdateDescriptorSets(GDevice, 3, Writes, 0, nullptr);
    // no depth attachment: this pipeline has no depth or stencil state, so a scene pipeline bound after it finds them undefined
    GDyn.Valid = false;
    GDyn.DepthTest = GDyn.DepthWrite = -1;
    GDyn.StencilOps[0] = -1;
    GDyn.StencilMask = GDyn.StencilWrite = GDyn.StencilRef = -1;
    BindPipeline(Pipeline);
    vkCmdSetCullMode(Cmd(), VK_CULL_MODE_NONE);
    vkCmdSetFrontFace(Cmd(), VK_FRONT_FACE_COUNTER_CLOCKWISE);
    vkCmdSetDepthBias(Cmd(), 0.f, 0.f, 0.f);
    GDyn.Cull = -1;
    GDyn.Bias = 0x7fffffff;
    SetViewportAndScissor(X, Y, W, H, TargetWidth, TargetHeight);
    vkCmdBindDescriptorSets(Cmd(), VK_PIPELINE_BIND_POINT_GRAPHICS, GPostLayout, 0, 1, &Set, 0, nullptr);
    vkCmdDraw(Cmd(), 3, 1, 0, 0);
}

// one fullscreen pass of the post shaders into Target, which is Width by Height
void PostPass(int Shader, FImage& Target, int Width, int Height, FImage* S0, FImage* S1, FImage* S2, FImage* S3, const PostConstants& Constants)
{
    if (!RingEnsure(sizeof(PostConstants) + 2 * GUniformAlignment))
        return;
    for (FImage* Source : {S0, S1, S2})
    {
        if (Source && Source->Image && Source->Layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
            Transition(*Source, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    BeginRenderingOn(&Target, nullptr);
    DrawFullscreen(2, Shader, GPostModules[Shader], Target.Format, Target.Width, Target.Height, 0.f, 0.f, static_cast<float>(Width), static_cast<float>(Height),
        S0, S1, S2, S3, &Constants, sizeof(Constants));
    // the next draw to the game's image starts a new instance, which also resets what the passes changed
    EndRenderingNow();
    GDyn.Pipeline = VK_NULL_HANDLE;
}

// copies the scene's depth, which the hud's clear is about to wipe. the first depth clear after the world is drawn is the time.
void SnapshotDepth()
{
    if (GDepthSnapTaken || !GCamValid || !GDepth || !GDepth->Img.Image || !EnsureDepthSnapTarget())
        return;
    Transition(GDepth->Img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    Transition(GDepthSnap, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageCopy Region = {};
    Region.srcSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1};
    Region.dstSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1};
    Region.extent = {static_cast<uint32_t>(GPhysW), static_cast<uint32_t>(GPhysH), 1};
    vkCmdCopyImage(Cmd(), GDepth->Img.Image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, GDepthSnap.Image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &Region);
    Transition(GDepthSnap, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
    GDepthSnapTaken = true;
}

// the camera of this frame becomes the one the next frame's vectors are measured against
void AdvanceCamera()
{
    memcpy(GPrevVP, GCamVP, sizeof(GPrevVP));
    GPrevCamValid = true;
}

// DELTASQUAD_VELOCITY_LOG=1: once a second, how the camera moved between frames, to tell a real camera change from a wrong one
void LogCameraStep()
{
    static int Wanted = -1;
    if (Wanted < 0)
    {
        const char* Text = getenv("DELTASQUAD_VELOCITY_LOG");
        Wanted = Text && Text[0] == '1' ? 1 : 0;
    }
    if (Wanted != 1)
        return;
    static int Frames, Same, Calls, Cuts;
    static float MaxStep, SumStep;
    static uint64_t Start;
    float Step = 0.f;
    if (GCamValid && GPrevCamValid)
        for (int i = 0; i < 16; i++)
            Step = std::max(Step, std::fabs(GCamVP[i] - GPrevVP[i]));
    Frames++;
    Same += Step == 0.f;
    Calls += GCamCalls;
    Cuts += GHistoryReset;
    MaxStep = std::max(MaxStep, Step);
    SumStep += Step;
    const uint64_t Now = (uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (!Start)
        Start = Now;
    if (Now - Start >= 1000)
    {
        LogError("velocity log: %d frames, %d with the camera unchanged, %.2f scene cameras a frame, %d resets, camera step avg %.6f max %.6f, jitter %.2f %.2f, hardware programs with vectors %d without %d\n",
            Frames, Same, Calls / (float)std::max(Frames, 1), Cuts, SumStep / (float)std::max(Frames, 1), MaxStep, GJitterX, GJitterY, GHwVelBuilt, GHwVelFailed);
        LogError("velocity draws a frame: scene opaque with vectors %.1f, scene blended %.1f, scene opaque without (no depth write) %.1f, scene 2d %.1f, into other images %.1f; hardware with vectors %.1f, blended %.1f, without %.1f\n",
            GDrawStat[0] / (float)std::max(Frames, 1), GDrawStat[1] / (float)std::max(Frames, 1), GDrawStat[2] / (float)std::max(Frames, 1), GDrawStat[3] / (float)std::max(Frames, 1),
            GDrawStat[4] / (float)std::max(Frames, 1), GDrawStat[5] / (float)std::max(Frames, 1), GDrawStat[6] / (float)std::max(Frames, 1), GDrawStat[7] / (float)std::max(Frames, 1));
        memset(GDrawStat, 0, sizeof(GDrawStat));
        Frames = Same = Calls = Cuts = 0;
        MaxStep = SumStep = 0.f;
        Start = Now;
    }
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
FImage* FinishVelocity()
{
    if (GVelocityFinished)
        return GVelocityFinalOk ? &GVelocityFinal.Img : nullptr;
    GVelocityFinished = true;
    GVelocityFinalOk = false;
    if (!GVelocityOn || GVelocityFresh || !GVelocity.Img.Image || !GCamValid || !PostShaderReady(PsVelFix))
        return nullptr;
    SnapshotDepth();
    if (!GDepthSnapTaken)
        return nullptr;
    if (!GVelocityFinal.Img.Image && !MakePostTarget(GPhysW, GPhysH, VK_FORMAT_R16G16B16A16_SFLOAT, GVelocityFinal))
        return nullptr;
    PostConstants C = SizeConstants(GPhysW, GPhysH);
    const bool CameraOk = InvertMatrix(GCamVP, C.InvViewProj);
    memcpy(C.PrevViewProj, GPrevVP, sizeof(C.PrevViewProj));
    C.P0[1] = CameraOk && GPrevCamValid ? 1.f : 0.f;
    PostPass(PsVelFix, GVelocityFinal.Img, GPhysW, GPhysH, nullptr, nullptr, &GVelocity.Img, &GDepthSnap, C);
    GVelocityFinalOk = true;
    return &GVelocityFinal.Img;
}

// temporal AA: this frame (jittered) and the reprojected history make the new history. true with the result in
// GHistory[GHistoryCur].
bool TaaResolve(FImage* Source)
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
    FImage* Velocity = FinishVelocity();
    C.P1[0] = Velocity ? 1.f : 0.f;
    PostPass(PsTaa, GHistory[Next].Img, GPhysW, GPhysH, Source, &GHistory[Prev].Img, Velocity, &GDepthSnap, C);
    GHistoryCur = Next;
    GHistoryValid = true;
    AdvanceCamera();
    GTaaResolvedFrame = true;
    return true;
}

#include "VulkanFsr.inc"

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
        return TaaResolve(static_cast<FImage*>(Frame.Color)) ? static_cast<void*>(&GHistory[GHistoryCur].Img) : nullptr;
    }
};

FTaaUpscaler GTaaUpscaler;

// the upscaler the chosen mode runs, or null when none (the frame is then drawn without a jitter)
IUpscaler* ActiveUpscaler()
{
    // FSR 3.1 or 4 when chosen and able, else the temporal AA when that is the mode
    if (GFsr3Upscaler.Usable())
        return &GFsr3Upscaler;
    if (GFsr4Upscaler.Usable())
        return &GFsr4Upscaler;
    return GAAMode == 3 && GTaaUpscaler.Usable() ? &GTaaUpscaler : nullptr;
}

// the camera's vertical field of view (radians), from the rays through the middle of the top and bottom edges of the picture
float FieldOfViewOf(const float WorldToClip[16])
{
    float Inverse[16];
    if (!InvertMatrix(WorldToClip, Inverse))
        return 1.2217305f;
    auto Unproject = [&](float X, float Y, float Z, float Out[3]) {
        float V[4];
        for (int c = 0; c < 4; c++)
            V[c] = X * Inverse[c] + Y * Inverse[4 + c] + Z * Inverse[8 + c] + Inverse[12 + c];
        const float W = std::fabs(V[3]) > 1e-20f ? V[3] : 1e-20f;
        for (int c = 0; c < 3; c++)
            Out[c] = V[c] / W;
    };
    float Ray[2][3];
    for (int Edge = 0; Edge < 2; Edge++)
    {
        const float Y = Edge ? -1.f : 1.f;
        float Near[3], Far[3];
        Unproject(0.f, Y, 0.f, Near);
        Unproject(0.f, Y, 1.f, Far);
        float Length = 0.f;
        for (int c = 0; c < 3; c++)
        {
            Ray[Edge][c] = Far[c] - Near[c];
            Length += Ray[Edge][c] * Ray[Edge][c];
        }
        Length = std::sqrt(std::max(Length, 1e-30f));
        for (int c = 0; c < 3; c++)
            Ray[Edge][c] /= Length;
    }
    const float Dot = std::min(std::max(Ray[0][0] * Ray[1][0] + Ray[0][1] * Ray[1][1] + Ray[0][2] * Ray[1][2], -1.f), 1.f);
    const float Angle = std::acos(Dot);
    return Angle > 0.05f && Angle < 3.0f ? Angle : 1.2217305f;
}

// what this frame gives an upscaler: Source is the world's colour
UpscalerFrame BuildUpscalerFrame(FImage* Source)
{
    UpscalerFrame F;
    F.Color = Source;
    F.RenderW = GPhysW;
    F.RenderH = GPhysH;
    // an upscaler that works from a smaller image makes the game's size
    F.OutputW = GSsaaApplied < 1.f ? GTargetWidth : GPhysW;
    F.OutputH = GSsaaApplied < 1.f ? GTargetHeight : GPhysH;
    F.NearPlane = 10.f;
    F.FarPlane = 65536.f;
    if (GCamValid)
        F.VerticalFov = FieldOfViewOf(GCamVP);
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
    F.Depth = GDepthSnapTaken ? static_cast<void*>(&GDepthSnap) : nullptr;
    F.Velocity = GVelocityOn ? static_cast<void*>(FinishVelocity()) : nullptr;
    return F;
}

// runs the chosen anti-aliasing over Source. the result, or null when the mode is off or could not run.
FImage* RunAntiAliasing(FImage* Source)
{
    // an upscaler (FSR 3.1 or 4 when chosen, temporal AA in that mode) takes the place of the other modes
    if (IUpscaler* Upscaler = ActiveUpscaler())
    {
        const UpscalerFrame Frame = BuildUpscalerFrame(Source);
        FImage* Result = static_cast<FImage*>(Upscaler->Dispatch(Frame));
        if (Result == &GFsrOut)
        {
            GHistoryValid = true;
            AdvanceCamera();
            GTaaResolvedFrame = true;
        }
        return Result;
    }
    const PostConstants C = SizeConstants(GPhysW, GPhysH);
    switch (GAAMode)
    {
    case 1:
        if (!PostShaderReady(PsFxaa) || !EnsureSpatialTargets(false))
            return nullptr;
        PostPass(PsFxaa, GAAOut.Img, GPhysW, GPhysH, Source, nullptr, nullptr, nullptr, C);
        return &GAAOut.Img;
    case 2:
        if (!PostShaderReady(PsSmaaEdges) || !PostShaderReady(PsSmaaWeights) || !PostShaderReady(PsSmaaBlend) || !EnsureSpatialTargets(true))
            return nullptr;
        PostPass(PsSmaaEdges, GEdges.Img, GPhysW, GPhysH, Source, nullptr, nullptr, nullptr, C);
        PostPass(PsSmaaWeights, GWeights.Img, GPhysW, GPhysH, &GEdges.Img, nullptr, nullptr, nullptr, C);
        PostPass(PsSmaaBlend, GAAOut.Img, GPhysW, GPhysH, Source, &GWeights.Img, nullptr, nullptr, C);
        return &GAAOut.Img;
    default:
        return nullptr;
    }
}

void SetFloatTargets(bool Float);
void ApplySupersampling();

// a barrier for a swap chain image, which is not one of the images tracked above
void SwapBarrier(VkImage Image, VkImageLayout Old, VkImageLayout New, VkPipelineStageFlags2 SrcStage, VkAccessFlags2 SrcAccess, VkPipelineStageFlags2 DstStage, VkAccessFlags2 DstAccess)
{
    VkImageMemoryBarrier2 Barrier = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    Barrier.srcStageMask = SrcStage;
    Barrier.srcAccessMask = SrcAccess;
    Barrier.dstStageMask = DstStage;
    Barrier.dstAccessMask = DstAccess;
    Barrier.oldLayout = Old;
    Barrier.newLayout = New;
    Barrier.srcQueueFamilyIndex = Barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    Barrier.image = Image;
    Barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkDependencyInfo Info = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    Info.imageMemoryBarrierCount = 1;
    Info.pImageMemoryBarriers = &Barrier;
    vkCmdPipelineBarrier2(Cmd(), &Info);
}

// makes the frame's work the gpu's and moves on, without showing anything
void SubmitWithoutPresent()
{
    SubmitCurrent(VK_NULL_HANDLE, VK_NULL_HANDLE);
    AdvanceSlot();
}

// scales the game's image into the window and shows it
void PresentImage()
{
    int DrawableW = 0, DrawableH = 0;
    SDL_Vulkan_GetDrawableSize(GWindow, &DrawableW, &DrawableH);
    if (DrawableW <= 0 || DrawableH <= 0)
    {
        // minimised: nothing is shown, but the frame's work is still sent
        SubmitWithoutPresent();
        return;
    }
    if (GHDRSetting || GHDRActive)
    {
        const uint64_t Now = NowMilliseconds();
        if (Now - GDisplayPollTick > 2000 || !GDisplayPollTick)
        {
            GDisplayPollTick = Now;
            PollDisplay();
        }
    }
    const bool WantHdr = GHDRSetting && GDisplayHDR && !GHDRFailed;
    const bool WantImmediate = !GVSync;
    if (!GSwapchain || GSwapDirty || WantHdr != GHDRActive || WantImmediate != GPresentModeImmediate
        || static_cast<uint32_t>(DrawableW) != GSwapExtent.width || static_cast<uint32_t>(DrawableH) != GSwapExtent.height)
    {
        if (!CreateSwapchain(WantHdr))
        {
            SubmitWithoutPresent();
            return;
        }
    }
    // the passes of this frame's end ask for their room before an image is taken
    if (!RingEnsure(4 * GUniformAlignment + 4 * sizeof(PostConstants)))
    {
        SubmitWithoutPresent();
        return;
    }
    FSlot& Slot = GSlots[GSlot];
    uint32_t ImageIndex = 0;
    VkResult Acquired = vkAcquireNextImageKHR(GDevice, GSwapchain, UINT64_MAX, Slot.ImageAvailable, VK_NULL_HANDLE, &ImageIndex);
    if (Acquired == VK_ERROR_OUT_OF_DATE_KHR)
    {
        if (!CreateSwapchain(WantHdr))
        {
            SubmitWithoutPresent();
            return;
        }
        Acquired = vkAcquireNextImageKHR(GDevice, GSwapchain, UINT64_MAX, Slot.ImageAvailable, VK_NULL_HANDLE, &ImageIndex);
    }
    if (Acquired != VK_SUCCESS && Acquired != VK_SUBOPTIMAL_KHR)
    {
        Check(Acquired, "vkAcquireNextImageKHR");
        SubmitWithoutPresent();
        return;
    }

    const float Width = static_cast<float>(GSwapExtent.width), Height = static_cast<float>(GSwapExtent.height);
    // the largest image of the game's shape that fits, centred
    const float Scale = std::min(Width / GTargetWidth, Height / GTargetHeight);
    const float W = std::floor(GTargetWidth * Scale + 0.5f), H = std::floor(GTargetHeight * Scale + 0.5f);
    const float X = std::floor((Width - W) * 0.5f), Y = std::floor((Height - H) * 0.5f);
    port::win::SetImageRect(X / Width, Y / Height, W / Width, H / Height);

    // anti-aliasing, unless SceneDone did it before the hud was drawn, then the upscale into the picture's size
    FImage* Source = &GImage.Img;
    if (!GSceneResolved)
    {
        if (FImage* Result = RunAntiAliasing(Source))
            Source = Result;
    }
    if (ActiveUpscaler() && !GTaaResolvedFrame)
    {
        // a frame without the world (a menu) leaves no history to follow
        GHistoryValid = false;
        GPrevCamValid = false;
    }
    if (GFsrWorld && GFsrWorld->Image && GHudBase.Img.Image && PostShaderReady(PsFsrCompose))
    {
        // FSR's world, with the render sized image wherever the hud was drawn over it
        if (GFsrFinal.Img.Image && (GFsrFinal.Img.Width != GFsrWorld->Width || GFsrFinal.Img.Height != GFsrWorld->Height))
            ReleaseTexture(GFsrFinal);
        if (!GFsrFinal.Img.Image)
            MakePostTarget(GFsrWorld->Width, GFsrWorld->Height, VK_FORMAT_R16G16B16A16_SFLOAT, GFsrFinal);
        if (GFsrFinal.Img.Image)
        {
            PostConstants C = SizeConstants(GFsrWorld->Width, GFsrWorld->Height);
            C.P0[0] = static_cast<float>(GPhysW);
            C.P0[1] = static_cast<float>(GPhysH);
            PostPass(PsFsrCompose, GFsrFinal.Img, GFsrWorld->Width, GFsrWorld->Height, GFsrWorld, &GImage.Img, &GHudBase.Img, nullptr, C);
            Source = &GFsrFinal.Img;
        }
    }
    if (GSsaaApplied > 1.f && PostShaderReady(PsDown))
    {
        // the supersampled picture comes down to the game's size, with a filter as wide as the factor
        if (!GDown.Img.Image)
            MakePostTarget(GTargetWidth, GTargetHeight, VK_FORMAT_R16G16B16A16_SFLOAT, GDown);
        if (GDown.Img.Image)
        {
            PostConstants C = SizeConstants(GPhysW, GPhysH);
            C.P0[0] = static_cast<float>(GTargetWidth);
            C.P0[1] = static_cast<float>(GTargetHeight);
            PostPass(PsDown, GDown.Img, GTargetWidth, GTargetHeight, Source, nullptr, nullptr, nullptr, C);
            Source = &GDown.Img;
        }
    }
    const int PictureW = static_cast<int>(W), PictureH = static_cast<int>(H);
    bool Fsr = false;
    // FSR 1.0 when chosen; with FSR 3.1 or 4 chosen it takes the frames that have no world (menus), which are at the render size too
    if ((GUpscaler == 1 || (GUpscaler >= 2 && GSsaaApplied < 1.f && Source == &GImage.Img)) && PictureW > 0 && PictureH > 0 && PostShaderReady(PsEasu) && PostShaderReady(PsFinal))
    {
        if (GUpscaled.Img.Image && (GUpscaledW != PictureW || GUpscaledH != PictureH))
            ReleaseTexture(GUpscaled);
        if (!GUpscaled.Img.Image && MakePostTarget(PictureW, PictureH, VK_FORMAT_R16G16B16A16_SFLOAT, GUpscaled))
        {
            GUpscaledW = PictureW;
            GUpscaledH = PictureH;
        }
        if (GUpscaled.Img.Image)
        {
            PostConstants C = SizeConstants(Source->Width, Source->Height);
            C.P0[0] = static_cast<float>(PictureW);
            C.P0[1] = static_cast<float>(PictureH);
            PostPass(PsEasu, GUpscaled.Img, PictureW, PictureH, Source, nullptr, nullptr, nullptr, C);
            Source = &GUpscaled.Img;
            Fsr = true;
        }
    }

    // the last pass writes into the swap chain image: cleared to black, the picture in the middle
    if (Source->Layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
        Transition(*Source, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    EndRenderingNow();
    SwapBarrier(GSwapImages[ImageIndex], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, 0,
        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    VkRenderingAttachmentInfo ColorInfo = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    ColorInfo.imageView = GSwapViews[ImageIndex];
    ColorInfo.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    ColorInfo.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    ColorInfo.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    ColorInfo.clearValue.color = {{0.f, 0.f, 0.f, 1.f}};
    VkRenderingInfo Rendering = {VK_STRUCTURE_TYPE_RENDERING_INFO};
    Rendering.renderArea = {{0, 0}, GSwapExtent};
    Rendering.layerCount = 1;
    Rendering.colorAttachmentCount = 1;
    Rendering.pColorAttachments = &ColorInfo;
    vkCmdBeginRendering(Cmd(), &Rendering);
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
        DrawFullscreen(2, PsFinal, GPostModules[PsFinal], GSwapFormat, static_cast<int>(GSwapExtent.width), static_cast<int>(GSwapExtent.height), X, Y, W, H,
            Source, nullptr, nullptr, nullptr, &C, sizeof(C));
    }
    else
    {
        float Params[4];
        Params[0] = GHDRActive ? 1.f : 0.f;
        Params[1] = GPaperWhite / 80.f;
        Params[2] = Peak / GPaperWhite;
        Params[3] = 1.f / GGamma;
        DrawFullscreen(3, 0, GBlitPS, GSwapFormat, static_cast<int>(GSwapExtent.width), static_cast<int>(GSwapExtent.height), X, Y, W, H,
            Source, nullptr, nullptr, nullptr, Params, sizeof(Params));
    }
    vkCmdEndRendering(Cmd());
    SwapBarrier(GSwapImages[ImageIndex], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
        VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_NONE, 0);
    GDyn.Pipeline = VK_NULL_HANDLE;

    SubmitCurrent(Slot.ImageAvailable, GRenderDone[ImageIndex]);
    VkPresentInfoKHR Present = {VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    Present.waitSemaphoreCount = 1;
    Present.pWaitSemaphores = &GRenderDone[ImageIndex];
    Present.swapchainCount = 1;
    Present.pSwapchains = &GSwapchain;
    Present.pImageIndices = &ImageIndex;
    const VkResult Shown = vkQueuePresentKHR(GQueue, &Present);
    if (Shown == VK_ERROR_OUT_OF_DATE_KHR || Shown == VK_SUBOPTIMAL_KHR)
        GSwapDirty = true;
    else if (Shown != VK_SUCCESS)
        Check(Shown, "vkQueuePresentKHR");
    AdvanceSlot();

    // the images follow the output a frame later, so this frame's picture is not lost
    if (GHDRActive != GFloatTargets)
        SetFloatTargets(GHDRActive);
    if (EffectiveSsaa() != GSsaaApplied)
        ApplySupersampling();
    // the pipeline cache is written now and then, so the next start has what this one made
    const uint64_t Now = NowMilliseconds();
    if (GPipelineCacheDirty && Now - GPipelineCacheSaveTick > 30000)
    {
        GPipelineCacheSaveTick = Now;
        SavePipelineCache();
    }
}

// ---- render targets ----

void MakeTargetTextures(FTarget* Target, int Width, int Height)
{
    Target->Width = Width;
    Target->Height = Height;
    MakeColorTarget(Width, Height, Target->Color);
    // one depth and stencil image serves every target of the game's size, so the stencil clear at the start of a frame covers the FrameFX scene
    if (Width == GTargetWidth && Height == GTargetHeight && GDepth && GDepth->Img.Image)
    {
        Target->Depth = GDepth;
        GDepth->Refs++;
    }
    else
        Target->Depth = MakeDepth(Width, Height);
}

void ReleaseTargetTextures(FTarget* Target)
{
    // what the gpu is drawing into now is about to go
    EndRenderingNow();
    ReleaseTexture(Target->Color);
    ReleaseDepth(Target->Depth);
}

// the game's images and the targets it made change between 8 bit and 16 bit float. their contents are lost, which
// shows as at most one frame of the effects that carry the last frame over.
void RemakeImages()
{
    EndRenderingNow();
    GCurrentTarget = nullptr;
    MakeImage(GTargetWidth, GTargetHeight);
    for (FTarget* Target : GTargets)
    {
        ReleaseTargetTextures(Target);
        MakeTargetTextures(Target, Target->Width, Target->Height);
    }
}

void SetFloatTargets(bool Float)
{
    if (Float == GFloatTargets || !GDevice)
        return;
    GFloatTargets = Float;
    RemakeImages();
}

// the game's image and the targets of its size are made again at the new supersampling factor; their contents are lost
void ApplySupersampling()
{
    if (!GDevice)
        return;
    RemakeImages();
}

// ---- what draws bind ----

// the view a draw reads a texture through. a texture that is not ready to be read (nothing uploaded, being drawn into, or of the wrong
// kind for the slot) reads as the empty one.
VkImageView SampledView(void* Handle, bool Cube, bool Black)
{
    const FTexture* Texture = AsTexture(Handle);
    if (Texture && Texture->Img.Image && Texture->Cube == Cube && Texture->Img.Layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
        return Texture->Img.View;
    const FTexture& Empty = Black ? (Cube ? GDummyBlackCube : GDummyBlack) : (Cube ? GDummyClearCube : GDummyClear);
    return Empty.Img.View;
}

// the layout changes of the textures a draw reads come before the rendering instance it is recorded in begins
void PrepareTextures(void* const* Handles, int Count)
{
    for (int i = 0; i < Count; i++)
    {
        if (Handles[i])
            PrepareSampled(AsTexture(Handles[i]));
    }
}

VkSampler SamplerFor(int Index)
{
    return GSamplers[Index & 3];
}

// ---- PortGfx.h's hardware shader programs ----

struct FHwProgram
{
    VkShaderModule VS = VK_NULL_HANDLE;
    VkShaderModule PS = VK_NULL_HANDLE;
    // the program again with the motion vectors' output, translated and compiled when a draw first writes them
    VkShaderModule VelVS = VK_NULL_HANDLE;
    VkShaderModule VelPS = VK_NULL_HANDLE;
    bool VelFailed = false;
    std::string VertexText, PixelText, Macros;
    unsigned CubeStages = 0;
};

// the start of a text on one line, for the log
std::string Flattened(const char* Text)
{
    std::string Out;
    for (int i = 0; Text && Text[i] && Out.size() < 160; i++)
        Out += (Text[i] == '\n' || Text[i] == '\r') ? ' ' : Text[i];
    return Out;
}

}

// ---- PortGfx.h ----

void Open(int width, int height)
{
    GTargetWidth = width;
    GTargetHeight = height;
    FWindowJob Job = {width, height, true, false, false};
    port::win::RunOnMainThread(WindowJob, &Job);
    GWindow = port::win::GetWindow();
    if (!GWindow)
    {
        LogError("the window could not be made\n");
        exit(1);
    }
    // a window that was not made for Vulkan, or a loader that is missing, shows up here
    if (!CreateInstance())
    {
        LogError("the graphics could not start; see vulkan.log\n");
        exit(1);
    }
    if (!SDL_Vulkan_CreateSurface(GWindow, GInstance, &GSurface))
    {
        LogError("Vulkan: no surface for the window: %s\n", SDL_GetError());
        exit(1);
    }
    if (!PickDevice() || !CreateDevice() || !MakeSlots() || !MakeShaders())
    {
        LogError("the graphics could not start; see vulkan.log\n");
        exit(1);
    }
    MakeLayouts();
    LoadPipelineCache();
    MakeSamplers();
    VkQueryPoolCreateInfo QueryInfo = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
    QueryInfo.queryType = VK_QUERY_TYPE_OCCLUSION;
    QueryInfo.queryCount = MaxQueries;
    if (Check(vkCreateQueryPool(GDevice, &QueryInfo, nullptr, &GQueryPool), "vkCreateQueryPool"))
        vkResetQueryPool(GDevice, GQueryPool, 0, MaxQueries);
    // the first frame's commands start here: the dummy textures and the images are made through them
    BeginCommandBuffer();
    MakeDummies();
    MakeImage(width, height);
    SetViewport(0, 0, width, height);
}

// when set, a change of the game's resolution leaves the window's size alone
static bool GKeepWindowSize = false;

void Resize(int width, int height)
{
    if (width == GTargetWidth && height == GTargetHeight)
        return;
    MakeImage(width, height);
    // the targets of the old size go with it; the game makes its own again
    if (!GKeepWindowSize)
    {
        FWindowJob Job = {width, height, false, false, false};
        port::win::RunOnMainThread(WindowJob, &Job);
    }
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
void SetFramesAhead(int) {}

// at a level change: what the game threw away is freed now rather than when its frame comes round again
void ReleaseFreed()
{
    if (GDevice)
        FlushAndWait();
}

void SetKeepWindowSize(bool keep)
{
    GKeepWindowSize = keep;
}

// the size the picture is shown at: the swap chain once it exists, otherwise the window's drawable
void GetOutputSize(int* width, int* height)
{
    int W = static_cast<int>(GSwapExtent.width), H = static_cast<int>(GSwapExtent.height);
    if ((W <= 0 || H <= 0) && GWindow)
        SDL_Vulkan_GetDrawableSize(GWindow, &W, &H);
    if (width)
        *width = W;
    if (height)
        *height = H;
}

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

#ifdef _WIN32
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
#else
void SleepPrecise(float seconds)
{
    std::this_thread::sleep_for(std::chrono::duration<float>(seconds));
}
#endif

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

// the factor the game's image is drawn larger by in each direction (1 is off); it takes effect at the end of the next frame
void SetSupersampling(float scale)
{
    GSsaaScale = std::min(std::max(scale, 1.f), 4.f);
}

// anisotropic filtering of the scene's textures: 1 (off), 2, 4, 8 or 16. before the samplers exist it is only kept (MakeSamplers reads it); after, new
// samplers are made and used from the next draw on. the old ones stay, as the draws already recorded name them (samplers are never destroyed)
void SetAnisotropy(int level)
{
    level = std::min(std::max(level, 1), 16);
    if (level == GAnisotropy)
        return;
    GAnisotropy = level;
    if (GDevice && GSamplers[0])
        MakeSamplers();
}

// whether an upscaler setting runs on this card (FSR 3.1 and FSR 4 need AMD's DLLs and a card they support)
bool UpscalerAvailable(int upscaler)
{
    return FsrAvailable(upscaler);
}

void SetPostAntiAliasing(int mode, int upscaler, float fsrSharpness)
{
    mode = std::min(std::max(mode, 0), 3);
    upscaler = std::min(std::max(upscaler, 0), 1 + 2 * FsrPresets);
    if ((mode != GAAMode || upscaler != GUpscaler) && GDevice)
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
    GCamCalls++;
    if (GCamValid || (!ActiveUpscaler() && !GVelocityOn))
        return;
    memcpy(GCamVP, worldToClip, sizeof(GCamVP));
    GCamValid = true;
}

// the world is in the image: anti-alias it now, before the hud goes over it
void SceneDone()
{
    if (!GDevice || GSplitScreen || GSceneResolved)
        return;
    if (GVelocityOn)
    {
        // the vectors are finished here whether or not anything anti-aliases, for whatever reads them (and the debug view)
        FImage* Velocity = FinishVelocity();
        LogCameraStep();
        if (Velocity && DebugVelocityView() && PostShaderReady(PsVelView))
        {
            PostPass(PsVelView, GImage.Img, GPhysW, GPhysH, nullptr, nullptr, Velocity, nullptr, SizeConstants(GPhysW, GPhysH));
            GSceneResolved = true;
        }
        if (!ActiveUpscaler() && GCamValid)
            AdvanceCamera();
    }
    if ((GAAMode == 0 && !ActiveUpscaler()) || GSceneResolved)
        return;
    FImage* Result = RunAntiAliasing(&GImage.Img);
    if (!Result || !PostShaderReady(PsCopy))
        return;
    if (Result == &GFsrOut)
    {
        // the world was upscaled to the game's size, and the hud is drawn over the render sized image as usual. what the hud changes is
        // found by comparing the image with this copy of it, when the frame is shown
        if (!GHudBase.Img.Image || GHudBase.Img.Width != GPhysW || GHudBase.Img.Height != GPhysH || GHudBase.Img.Format != GImage.Img.Format)
        {
            ReleaseTexture(GHudBase);
            if (!MakePostTarget(GPhysW, GPhysH, GImage.Img.Format, GHudBase))
                return;
        }
        PostPass(PsCopy, GHudBase.Img, GPhysW, GPhysH, &GImage.Img, nullptr, nullptr, nullptr, SizeConstants(GPhysW, GPhysH));
        GFsrWorld = &GFsrOut;
        GSceneResolved = true;
        return;
    }
    // the result goes back into the game's image, so the hud is drawn on top of it
    PostPass(PsCopy, GImage.Img, GPhysW, GPhysH, Result, nullptr, nullptr, nullptr, SizeConstants(GPhysW, GPhysH));
    GSceneResolved = true;
}

void BeginFrame()
{
    GCurrentTarget = nullptr;
    GCamCalls = 0;
    GCamValid = false;
    GDepthSnapTaken = false;
    GSceneResolved = false;
    GFsrWorld = nullptr;
    GTaaResolvedFrame = false;
    GVelocityFinished = GVelocityFinalOk = false;
    if (GPostDirty)
        PreparePost();
    if (IUpscaler* Upscaler = ActiveUpscaler())
    {
        // the position in the sequence this upscaler asks for, centred on the pixel
        GJitterIndex = GJitterIndex % std::max(Upscaler->JitterPhases(GPhysW, GTargetWidth), 1) + 1;
        Upscaler->Jitter(GJitterIndex, GPhysW, GTargetWidth, GJitterX, GJitterY);
    }
    else
        GJitterX = GJitterY = 0.f;
    // the motion vectors: wanted by temporal AA, or kept for whatever else reads them (SetMotionVectors)
    GVelocityOn = (GMotionSetting || ActiveUpscaler() || DebugVelocityView()) && GIndependentBlend && !GSplitScreen && EnsureSceneVelocityShaders() && EnsureVelocityTarget();
    GVelocityFresh = true;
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
    ReleaseTargetTextures(Target);
    MakeTargetTextures(Target, width, height);
}

void DestroyRenderTarget(void* target)
{
    FTarget* Target = static_cast<FTarget*>(target);
    if (Target == GCurrentTarget)
        GCurrentTarget = nullptr;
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
    SetViewport(0, 0, Target ? Target->Width : GTargetWidth, Target ? Target->Height : GTargetHeight);
}

void* RenderTargetColor(void* target)
{
    return &static_cast<FTarget*>(target)->Color;
}

void Clear(bool color, float r, float g, float b, float a, bool depth, float z, bool stencil, unsigned stencilValue)
{
    if (!GDevice)
        return;
    // the first depth clear after the world is drawn is the last time its depth is there to copy (temporal AA)
    if (depth && (ActiveUpscaler() || GVelocityOn) && GCamValid && !GDepthSnapTaken && GDepth && CurrentDepth() == &GDepth->Img)
        SnapshotDepth();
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
    FImage* Depth = CurrentDepth();
    VkClearAttachment Attachments[3] = {};
    uint32_t Count = 0;
    if (color)
    {
        Attachments[Count].aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        Attachments[Count].colorAttachment = 0;
        Attachments[Count].clearValue.color = {{r, g, b, a}};
        Count++;
        // clearing the colour and the depth together starts a new picture, which has no motion yet
        if (depth && GRenderVelocity)
        {
            Attachments[Count].aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            Attachments[Count].colorAttachment = 1;
            Attachments[Count].clearValue.color = {{0.f, 0.f, 0.f, 0.f}};
            Count++;
        }
    }
    const VkImageAspectFlags DepthAspects = Depth ? ((depth ? VK_IMAGE_ASPECT_DEPTH_BIT : 0) | (stencil ? VK_IMAGE_ASPECT_STENCIL_BIT : 0)) : 0;
    if (DepthAspects)
    {
        Attachments[Count].aspectMask = DepthAspects;
        Attachments[Count].clearValue.depthStencil = {z, stencilValue & 0xff};
        Count++;
    }
    if (!Count)
        return;
    const VkClearRect Rect = {{{0, 0}, {static_cast<uint32_t>(CurrentColor()->Width), static_cast<uint32_t>(CurrentColor()->Height)}}, 0, 1};
    vkCmdClearAttachments(Cmd(), Count, Attachments, 1, &Rect);
}

void* CreateTexture(Format format, int width, int height, int mips)
{
    FTexture* Result = new FTexture;
    Result->Mips = mips < 1 ? 1 : mips;
    if (!GDevice || !CreateImage(Result->Img, TextureFormat(format), width, height, Result->Mips, 1, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, false,
        VK_IMAGE_ASPECT_COLOR_BIT))
        LogError("texture %dx%d (%d mips, format %d) failed\n", width, height, mips, static_cast<int>(format));
    return Result;
}

void UploadTexture(void* texture, int mip, int, int, const void* data, int bytesPerRow)
{
    FTexture* Texture = AsTexture(texture);
    if (Texture->Img.Image && mip >= 0 && mip < Texture->Mips)
        CopyToImage(Texture->Img, mip, 0, data, bytesPerRow);
}

void* CreateCubeTexture(Format format, int size)
{
    FTexture* Result = new FTexture;
    Result->Cube = true;
    if (!GDevice || !CreateImage(Result->Img, TextureFormat(format), size, size, 1, 6, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, true, VK_IMAGE_ASPECT_COLOR_BIT))
        LogError("cube texture %d (format %d) failed\n", size, static_cast<int>(format));
    return Result;
}

void UploadCubeFace(void* texture, int face, int, const void* data, int bytesPerRow)
{
    FTexture* Texture = AsTexture(texture);
    if (Texture->Img.Image && face >= 0 && face < 6)
        CopyToImage(Texture->Img, 0, face, data, bytesPerRow);
}

void DestroyTexture(void* texture)
{
    FTexture* Texture = AsTexture(texture);
    ReleaseTexture(*Texture);
    delete Texture;
}

void* CreateBuffer(const void* data, int bytes)
{
    return GDevice ? MakeKeptBuffer(data, bytes) : new FBuffer;
}

void DestroyBuffer(void* buffer)
{
    FBuffer* Buffer = static_cast<FBuffer*>(buffer);
    FBuffer Copy = *Buffer;
    Defer([Copy]() mutable {
        if (Copy.View)
            vkDestroyBufferView(GDevice, Copy.View, nullptr);
        if (Copy.Buffer)
            vkDestroyBuffer(GDevice, Copy.Buffer, nullptr);
        FreeMemory(Copy.Memory);
    });
    delete Buffer;
}

namespace {

// ---- drawing ----

// the vertex stage's buffers: those the draw made in the ring, then the kept ones; the shader indexes them by stream
void FillStreamViews(VkBufferView Views[MaxStreams], const Geometry& Geometry, const VkBufferView RingViewHandle, const uint32_t RingBases[MaxStreams])
{
    (void)RingBases;
    for (int i = 0; i < MaxStreams; i++)
    {
        Views[i] = RingViewHandle;
        if (i < Geometry.NumStreams && Geometry.Streams[i].Buffer)
        {
            const FBuffer* Kept = static_cast<const FBuffer*>(Geometry.Streams[i].Buffer);
            if (Kept->View)
                Views[i] = Kept->View;
        }
    }
}

}

// the stages of Draw, for the profiler: To() leaves the stage it is in and enters the next
struct FVkStages
{
    bool On = false;
    void To(EPortZone Zone)
    {
        if (On)
            PortZoneLeave();
        PortZoneEnter(Zone);
        On = true;
    }
    ~FVkStages()
    {
        if (On)
            PortZoneLeave();
    }
};

// diagnostic: what the ring copies are, by kind and size, with how many were reused; written to profile.log now and then
static void NoteCopy(int Kind, long long Bytes, int Outcome)
{
    if (Bytes < (256 << 10))
        return;
    struct FNote { int Kind; long long Bytes; int Outcome; unsigned long long Count; };
    static FNote Notes[48];
    static int Used = 0;
    static unsigned long long Total = 0;
    int At = -1;
    for (int i = 0; i < Used; i++)
        if (Notes[i].Kind == Kind && Notes[i].Bytes == Bytes && Notes[i].Outcome == Outcome)
            At = i;
    if (At < 0 && Used < 48)
    {
        At = Used++;
        Notes[At] = {Kind, Bytes, Outcome, 0};
    }
    if (At >= 0)
        Notes[At].Count++;
    if (++Total % 20000 == 0)
    {
        if (FILE* Log = PortProfileOpen("a"))
        {
            static const char* const Kinds[] = {"fixed stream", "hw inputs", "hw previous positions", "hw indices"};
            static const char* const Outcomes[] = {"copied, no number", "copied, numbered", "reused"};
            fprintf(Log, "note: build upload-v9. ring copies of 256 KB or more so far (%llu):\n", Total);
            for (int i = 0; i < Used; i++)
                fprintf(Log, "note:   %llu x %s, %lld bytes, %s\n", Notes[i].Count, Kinds[Notes[i].Kind], Notes[i].Bytes, Outcomes[Notes[i].Outcome]);
            fclose(Log);
        }
    }
}


// ---- skinning on the graphics card ----
// a skinned mesh the common side sends as a SkinJob (its points, which never change, and this frame's bones) is posed by a compute shader that
// writes the vertices (and last frame's positions, for the motion vectors) straight into this frame's ring, where every draw of it then reads
// them like any other stream. nothing of the mesh is copied by the cpu but its bones.

namespace {

const char* GpuSkinSource()
{
    return R"HLSL(
[[vk::binding(0, 0)]] ByteAddressBuffer StaticData;
[[vk::binding(1, 0)]] RWByteAddressBuffer Ring;
[[vk::binding(2, 0)]] cbuffer SkinParams
{
    uint numVerts;
    uint vertBase;
    uint bonesAt;
    uint prevBonesAt;
    uint outAt;
    uint prevOutAt;
    uint flags;
    uint pad;
};

void Pose(uint boneBase, uint bones, uint weights, float3 P, float3 N, out float3 po, out float3 no)
{
    po = float3(0.0, 0.0, 0.0);
    no = float3(0.0, 0.0, 0.0);
    uint count = bones >> 24;
    for (uint k = 0; k < count; k++)
    {
        uint b = (bones >> (8 * k)) & 255;
        float w = (float)((weights >> (8 * k)) & 255) / 255.0;
        uint at = boneBase + b * 64;
        float3 r0 = asfloat(Ring.Load3(at));
        float3 r1 = asfloat(Ring.Load3(at + 16));
        float3 r2 = asfloat(Ring.Load3(at + 32));
        float3 r3 = asfloat(Ring.Load3(at + 48));
        po += w * (P.x * r0 + P.y * r1 + P.z * r2 + r3);
        no += w * (N.x * r0 + N.y * r1 + N.z * r2);
    }
}

[numthreads(64, 1, 1)]
void SkinCS(uint3 id : SV_DispatchThreadID)
{
    uint vi = id.x;
    if (vi >= numVerts)
        return;
    uint3 v = StaticData.Load3(vertBase + vi * 12);
    float3 po = float3(0.0, 0.0, 0.0);
    float3 no = float3(0.0, 0.0, 0.0);
    float3 pp = float3(0.0, 0.0, 0.0);
    float3 np = float3(0.0, 0.0, 0.0);
    if (v.x != 0xffffffff)
    {
        uint pb = v.x * 24;
        uint4 a = StaticData.Load4(pb);
        uint2 b = StaticData.Load2(pb + 16);
        float3 P = asfloat(a.xyz);
        float3 N = float3((float)((int)(a.w & 0x3ff) - 0x1ff), (float)((int)((a.w >> 10) & 0x3ff) - 0x1ff), (float)((int)((a.w >> 20) & 0x3ff) - 0x1ff));
        Pose(bonesAt, b.x, b.y, P, N, po, no);
        if ((flags & 1) != 0)
            Pose(prevBonesAt, b.x, b.y, P, N, pp, np);
    }
    uint at = outAt + vi * 32;
    Ring.Store4(at, uint4(asuint(po.x), asuint(po.y), asuint(po.z), asuint(no.x)));
    Ring.Store4(at + 16, uint4(asuint(no.y), asuint(no.z), v.y, v.z));
    if ((flags & 1) != 0)
        Ring.Store3(prevOutAt + vi * 12, asuint(pp));
}
)HLSL";
}

struct FSkinParams
{
    uint32_t NumVerts, VertBase, BonesAt, PrevBonesAt, OutAt, PrevOutAt, Flags, Pad;
};

VkDescriptorSetLayout GSkinSetLayout = VK_NULL_HANDLE;
VkPipelineLayout GSkinLayout = VK_NULL_HANDLE;
VkPipeline GSkinPipeline = VK_NULL_HANDLE;
int GSkinState = 0; // 0 not tried, 1 ready, -1 not available

bool InitGpuSkin()
{
    if (GSkinState)
        return GSkinState > 0;
    if (!GDevice)
        return false;
    GSkinState = -1;
    const char* Off = getenv("DELTASQUAD_GPU_SKIN");
    if (Off && Off[0] == '0')
        return false;
    if (GProperties.limits.maxStorageBufferRange < GRingSize + 8192)
    {
        LogError("Vulkan: gpu skinning is off: storage buffers reach %u bytes, the ring is %llu\n", GProperties.limits.maxStorageBufferRange,
            static_cast<unsigned long long>(GRingSize + 8192));
        return false;
    }
    VkDescriptorSetLayoutBinding Bindings[3] = {};
    for (uint32_t i = 0; i < 3; i++)
    {
        Bindings[i].binding = i;
        Bindings[i].descriptorType = i < 2 ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER : VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        Bindings[i].descriptorCount = 1;
        Bindings[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    }
    VkDescriptorSetLayoutCreateInfo SetInfo = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    SetInfo.bindingCount = 3;
    SetInfo.pBindings = Bindings;
    if (!Check(vkCreateDescriptorSetLayout(GDevice, &SetInfo, nullptr, &GSkinSetLayout), "vkCreateDescriptorSetLayout (skin)"))
        return false;
    GSkinLayout = MakePipelineLayout(GSkinSetLayout);
    if (!GSkinLayout)
        return false;
    const VkShaderModule Module = CompileHlsl(GpuSkinSource(), "SkinCS", false, "gpu skin", false, true);
    if (!Module)
        return false;
    VkComputePipelineCreateInfo Info = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    Info.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    Info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    Info.stage.module = Module;
    Info.stage.pName = EntryName(Module);
    Info.layout = GSkinLayout;
    if (!Check(vkCreateComputePipelines(GDevice, GPipelineCache, 1, &Info, nullptr, &GSkinPipeline), "vkCreateComputePipelines (skin)"))
        return false;
    GPipelineCacheDirty = true;
    GSkinState = 1;
    if (FILE* Log = PortProfileOpen("a"))
    {
        fprintf(Log, "note: gpu skinning is ready (compute)\n");
        fclose(Log);
    }
    return true;
}

// the points of a model, kept in the card (made again when the common side made the words again)
struct FSkinStatic
{
    unsigned Generation = 0;
    FBuffer* Buffer = nullptr;
};
std::unordered_map<const void*, FSkinStatic> GSkinStatics;

// where a posed mesh is in this frame's ring: found by its serial, so each pose is made once however many draws use it
struct FSkinDone
{
    unsigned Serial;
    int NumVerts;
    uint64_t Epoch;
    VkDeviceSize Pos, Prev;
    bool HasPrev;
};
FSkinDone GSkinDone[8] = {};
int GSkinDoneNext = 0;

struct FSkinOutput
{
    VkDeviceSize Pos = 0, Prev = 0;
    bool HasPrev = false;
};

// what a pose takes of the ring (a little over, for the alignment of each piece)
VkDeviceSize SkinNeed(const SkinJob& Job)
{
    return static_cast<VkDeviceSize>(Job.NumVerts) * 44u + static_cast<VkDeviceSize>(Job.NumBones) * 128u + 3 * GUniformAlignment + 512;
}

// the points of a job are in the card; before the draw asks the ring for its room, since making them uses the ring
bool PrepareSkinStatic(const SkinJob& Job)
{
    if (!InitGpuSkin() || !Job.Words || Job.NumVerts <= 0 || Job.NumBones <= 0 || !Job.Bones)
        return false;
    FSkinStatic& Static = GSkinStatics[Job.Key];
    if (Static.Buffer && Static.Generation == Job.Generation)
        return Static.Buffer->Buffer != VK_NULL_HANDLE;
    if (Static.Buffer)
        DestroyBuffer(Static.Buffer);
    Static.Buffer = nullptr;
    Static.Buffer = static_cast<FBuffer*>(MakeKeptBuffer(Job.Words, (Job.PointWords + Job.VertWords) * 4));
    Static.Generation = Job.Generation;
    // the poses run in a command buffer that is sent before the draws', so the copy that fills the points is sent and waited for now (once a mesh)
    if (Static.Buffer && Static.Buffer->Buffer)
        FlushAndWait();
    if (!Static.Buffer || !Static.Buffer->Buffer)
    {
        LogError("Vulkan: the points of a skinned mesh (%d words) could not be kept in the card\n", Job.PointWords + Job.VertWords);
        return false;
    }
    return true;
}

// the pose is in the ring (made now when no draw of the frame has made it), outside of any rendering. the room was asked for with SkinNeed and
// the points with PrepareSkinStatic.
bool EnsureGpuSkin(const SkinJob& Job, FSkinOutput& Out)
{
    const bool WantPrev = GVelocityOn && Job.PrevBones;
    for (const FSkinDone& Done : GSkinDone)
    {
        if (Done.Serial == Job.Serial && Done.NumVerts == Job.NumVerts && Done.Epoch == GRingEpoch && (Done.HasPrev || !WantPrev))
        {
            Out.Pos = Done.Pos;
            Out.Prev = Done.Prev;
            Out.HasPrev = Done.HasPrev;
            return true;
        }
    }
    const auto Found = GSkinStatics.find(Job.Key);
    if (Found == GSkinStatics.end() || !Found->second.Buffer || !Found->second.Buffer->Buffer || GSkinState <= 0)
        return false;
    FPortZone Zone(PZ_Skinning);
    const VkDeviceSize N = static_cast<VkDeviceSize>(Job.NumVerts);
    const VkDeviceSize BoneBytes = static_cast<VkDeviceSize>(Job.NumBones) * 64u;
    VkDeviceSize PosAt = 0, PrevAt = 0, BonesAt = 0, PrevBonesAt = 0, ParamsAt = 0;
    RingAlloc(N * 32u + 16, 16, PosAt);
    if (WantPrev)
        RingAlloc(N * 12u + 16, 16, PrevAt);
    memcpy(RingAlloc(BoneBytes, 16, BonesAt), Job.Bones, static_cast<size_t>(BoneBytes));
    if (WantPrev)
        memcpy(RingAlloc(BoneBytes, 16, PrevBonesAt), Job.PrevBones, static_cast<size_t>(BoneBytes));
    FSkinParams Params = {};
    Params.NumVerts = static_cast<uint32_t>(Job.NumVerts);
    Params.VertBase = static_cast<uint32_t>(Job.PointWords) * 4u;
    Params.BonesAt = static_cast<uint32_t>(BonesAt);
    Params.PrevBonesAt = static_cast<uint32_t>(PrevBonesAt);
    Params.OutAt = static_cast<uint32_t>(PosAt);
    Params.PrevOutAt = static_cast<uint32_t>(PrevAt);
    Params.Flags = WantPrev ? 1u : 0u;
    memcpy(RingAlloc(sizeof(Params), GUniformAlignment, ParamsAt), &Params, sizeof(Params));

    // the poses go into their own command buffer, which runs before the draws' (the points were copied and waited for when they were made)
    const VkDescriptorSet Set = AllocSet(GSkinSetLayout);
    if (!Set)
        return false;
    FSlot& Slot = GSlots[GSlot];
    if (!Slot.SkinOpen)
    {
        VkCommandBufferBeginInfo Begin = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        Begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        Check(vkBeginCommandBuffer(Slot.SkinCmd, &Begin), "vkBeginCommandBuffer (skin)");
        Slot.SkinOpen = true;
    }
    const VkDescriptorBufferInfo Infos[3] = {{Found->second.Buffer->Buffer, 0, VK_WHOLE_SIZE}, {Slot.Ring, 0, GRingSize + 8192}, {Slot.Ring, ParamsAt, sizeof(Params)}};
    VkWriteDescriptorSet Writes[3] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}};
    for (uint32_t i = 0; i < 3; i++)
    {
        Writes[i].dstSet = Set;
        Writes[i].dstBinding = i;
        Writes[i].descriptorCount = 1;
        Writes[i].descriptorType = i < 2 ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER : VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        Writes[i].pBufferInfo = &Infos[i];
    }
    vkUpdateDescriptorSets(GDevice, 3, Writes, 0, nullptr);
    vkCmdBindPipeline(Slot.SkinCmd, VK_PIPELINE_BIND_POINT_COMPUTE, GSkinPipeline);
    vkCmdBindDescriptorSets(Slot.SkinCmd, VK_PIPELINE_BIND_POINT_COMPUTE, GSkinLayout, 0, 1, &Set, 0, nullptr);
    vkCmdDispatch(Slot.SkinCmd, static_cast<uint32_t>((N + 63) / 64), 1, 1);
    GSkinDone[GSkinDoneNext] = {Job.Serial, Job.NumVerts, GRingEpoch, PosAt, PrevAt, WantPrev};
    GSkinDoneNext = (GSkinDoneNext + 1) % 8;
    Out.Pos = PosAt;
    Out.Prev = PrevAt;
    Out.HasPrev = WantPrev;
    return true;
}

}

// vertex streams (a skinned mesh's pose) that are in this ring already, by the number the common side gave them; a draw later in the frame
// that has the same number uses them where they are
struct FUploaded
{
    unsigned Version;
    int Bytes;
    uint64_t Epoch;
    VkDeviceSize Offset;
};
FUploaded Uploaded[8] = {};
int UploadedNext = 0;

void Draw(const DrawState& state, const Geometry& geometry)
{
    const int Count = geometry.IndexData ? geometry.IndexCount : geometry.VertexCount;
    if (!GDevice || Count <= 0)
        return;
    FVkStages Stages;
    Stages.To(PZ_VkRing);
    const int NumStreams = std::min(geometry.NumStreams, MaxStreams);

    // what this draw owns in the ring is asked for all at once, so a flush cannot fall between its pieces
    VkDeviceSize Need = 16 * (MaxStreams + 2) + 4 * GUniformAlignment + sizeof(VertexUniforms) + sizeof(WorkUniforms) + sizeof(AttribDesc) * AttribCount + FragmentUniformBytes;
    // meshes the card poses: their points are kept first (that uses the ring on its own), then the room for their poses is asked for
    bool bSkinned = false;
    for (int i = 0; i < NumStreams; i++)
    {
        const Stream& From = geometry.Streams[i];
        if (From.Skin && !From.SkinPrev)
        {
            if (!PrepareSkinStatic(*From.Skin))
                return;
            bSkinned = true;
        }
    }
    for (int i = 0; i < NumStreams; i++)
    {
        const Stream& From = geometry.Streams[i];
        if (From.Skin && !From.SkinPrev)
            Need += SkinNeed(*From.Skin);
        else if (!From.Buffer && From.Data && From.Bytes > 0)
            Need += static_cast<VkDeviceSize>(From.Bytes) + 16;
    }
    if (geometry.IndexData && !geometry.IndexBuffer)
        Need += static_cast<VkDeviceSize>(Count) * static_cast<VkDeviceSize>(geometry.IndexSize) + 16;
    if (!RingEnsure(Need))
        return;
    Stages.To(PZ_VkSetup);
    const FBuffer* KeptIndices = static_cast<const FBuffer*>(geometry.IndexBuffer);
    if (geometry.IndexData && geometry.IndexBuffer && !KeptIndices->Buffer)
        return;
    // the poses of the meshes the card poses, before the rendering of this draw begins (ApplyTarget)
    FSkinOutput Poses[MaxStreams];
    if (bSkinned)
    {
        for (int i = 0; i < NumStreams; i++)
        {
            if (geometry.Streams[i].Skin && !EnsureGpuSkin(*geometry.Streams[i].Skin, Poses[i]))
                return;
        }
    }

    void* const Textures[] = {state.Texture, state.Detail, state.Opacity, state.DiffuseEnv, state.Bump, state.SpecEnv, state.SpecMask, state.Lightmap, state.Texture2,
        state.MaskTexture, state.Emissive, state.EmissiveMask, state.Cube, state.CubeMask, state.Gradient, state.EnvTexture};
    PrepareTextures(Textures, static_cast<int>(sizeof(Textures) / sizeof(Textures[0])));
    ApplyTarget();
    FImage* ColorImage = CurrentColor();
    FImage* DepthImage = CurrentDepth();
    // into the world's image the pipeline has the motion vectors as a second attachment, and the draws that write them (opaque, written
    // to the depth, and with a perspective: the world, not the hud) use the shader variant that does
    const bool Perspective = state.Matrix[3] != 0.f || state.Matrix[7] != 0.f || state.Matrix[11] != 0.f;
    // a blended one (not Invisible, which draws nothing) writes how much it covers the pixel to the reactive mask instead
    const bool WriteVelocity = GRenderVelocity && Perspective && state.BlendMode == Blend::Opaque && state.DepthWrite;
    // only what is really see-through counts: the lightmap and shadow passes of the world's surfaces (modulate, darken) blend too, and would
    // mark the whole level
    const bool Reactive = GRenderVelocity && Perspective && (state.BlendMode == Blend::Alpha || state.BlendMode == Blend::Add || state.BlendMode == Blend::Premultiplied
        || state.BlendMode == Blend::Screen || state.BlendMode == Blend::AlphaAdd);
    const bool VelocityShader = WriteVelocity || Reactive;
    GDrawStat[GRenderVelocity ? (WriteVelocity ? 0 : Reactive ? 1 : (Perspective ? 2 : 3)) : 4]++;
    const VkPipeline Pipeline = GetPipeline(0, nullptr, GSceneLayout, VelocityShader ? GSceneVSVel : GSceneVS, VelocityShader ? GScenePSVel : GScenePS,
        SceneBlendKey(state.BlendMode), Topology(geometry.Primitive), ColorImage->Format, DepthImage ? DepthImage->Format : VK_FORMAT_UNDEFINED,
        GRenderVelocity ? (WriteVelocity ? 2 : Reactive ? 3 : 1) : 0);
    if (!Pipeline)
        return;

    FSlot& Slot = GSlots[GSlot];
    Stages.To(PZ_VkCopy);
    // the vertices this draw owns go into the ring
    uint32_t RingBase[MaxStreams] = {};
    // a stream with a Version that is already in this ring from an earlier draw of the frame is used where it is
    // (the table is shared with the hardware shader draws that read streams)
    for (int i = 0; i < NumStreams; i++)
    {
        const Stream& From = geometry.Streams[i];
        if (From.Skin)
        {
            RingBase[i] = static_cast<uint32_t>(From.SkinPrev && Poses[i].HasPrev ? Poses[i].Prev : Poses[i].Pos);
            continue;
        }
        if (!From.Buffer && From.Data && From.Bytes > 0)
        {
            if (From.Version)
            {
                bool Found = false;
                for (const FUploaded& Entry : Uploaded)
                {
                    if (Entry.Version == From.Version && Entry.Bytes == From.Bytes && Entry.Epoch == GRingEpoch)
                    {
                        RingBase[i] = static_cast<uint32_t>(Entry.Offset);
                        Found = true;
                        break;
                    }
                }
                static unsigned long long Asked = 0, Reused = 0, SkippedBytes = 0;
                Asked++;
                if (Found)
                {
                    Reused++;
                    SkippedBytes += static_cast<unsigned long long>(From.Bytes);
                }
                if (Asked % 5000 == 0)
                {
                    if (FILE* Log = PortProfileOpen("a"))
                    {
                        fprintf(Log, "note: upload reuse: %llu versioned streams, %llu reused, %.1f MB not copied\n", Asked, Reused, SkippedBytes / 1048576.0);
                        fclose(Log);
                    }
                }
                if (Found)
                {
                    NoteCopy(0, From.Bytes, 2);
                    continue;
                }
                NoteCopy(0, From.Bytes, 1);
            }
            else
            {
                NoteCopy(0, From.Bytes, 0);
                static unsigned long long Plain = 0;
                if (From.Bytes >= (1 << 20) && ++Plain % 5000 == 0)
                {
                    if (FILE* Log = PortProfileOpen("a"))
                    {
                        fprintf(Log, "note: unversioned big stream copies: %llu (last %d bytes)\n", Plain, From.Bytes);
                        fclose(Log);
                    }
                }
            }
            VkDeviceSize Offset;
            const VkDeviceSize Padded = (static_cast<VkDeviceSize>(From.Bytes) + 3) & ~3ull;
            uint8_t* Memory = RingAlloc(Padded, 16, Offset);
            PortParallelCopy(Memory, From.Data, static_cast<size_t>(From.Bytes));
            RingBase[i] = static_cast<uint32_t>(Offset);
            if (From.Version)
            {
                Uploaded[UploadedNext] = {From.Version, From.Bytes, GRingEpoch, Offset};
                UploadedNext = (UploadedNext + 1) % 8;
            }
        }
    }
    VkBuffer IndexBuffer = VK_NULL_HANDLE;
    VkDeviceSize IndexOffset = 0;
    if (geometry.IndexData)
    {
        if (geometry.IndexBuffer)
        {
            IndexBuffer = KeptIndices->Buffer;
            IndexOffset = static_cast<VkDeviceSize>(geometry.FirstIndex) * static_cast<VkDeviceSize>(geometry.IndexSize);
        }
        else
        {
            const VkDeviceSize Bytes = static_cast<VkDeviceSize>(Count) * static_cast<VkDeviceSize>(geometry.IndexSize);
            uint8_t* Memory = RingAlloc((Bytes + 3) & ~3ull, 16, IndexOffset);
            memcpy(Memory, geometry.IndexData, static_cast<size_t>(Bytes));
            IndexBuffer = Slot.Ring;
        }
    }

    Stages.To(PZ_VkBuild);
    const float ScaleX = TexelsPerPixelX(), ScaleY = TexelsPerPixelY();
    const float ViewW = GViewportW * ScaleX, ViewH = GViewportH * ScaleY;
    if (ViewW <= 0.f || ViewH <= 0.f)
        return;

    VertexUniforms VU;
    memcpy(VU.Matrix, state.Matrix, sizeof(VU.Matrix));
    // xbox pixel centres sit on whole coordinates and the viewport's on halves: move everything half a pixel right and down
    for (int Col = 0; Col < 4; Col++)
    {
        VU.Matrix[Col * 4 + 0] += VU.Matrix[Col * 4 + 3] / ViewW;
        VU.Matrix[Col * 4 + 1] -= VU.Matrix[Col * 4 + 3] / ViewH;
    }
    // temporal AA shifts the world's draws by a different fraction of a pixel each frame; 2D draws (no perspective) stay put
    if ((state.Matrix[3] != 0.f || state.Matrix[7] != 0.f || state.Matrix[11] != 0.f) && ActiveUpscaler() && FrameSizedTarget())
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

    // the shader fetches each input from its stream by the vertex number
    AttribDesc Attribs[AttribCount] = {};
    for (int a = 0; a < AttribCount; a++)
    {
        const AttribSource& From = geometry.Attribs[a];
        if (From.Type == AttribType::None || From.Stream >= geometry.NumStreams || From.Stream >= MaxStreams)
            continue;
        Attribs[a].Type = From.Type == AttribType::Float2 ? 1 : From.Type == AttribType::Float3 ? 2 : 3;
        Attribs[a].Stream = From.Stream;
        Attribs[a].Offset = From.Offset + static_cast<int>(RingBase[From.Stream]);
        Attribs[a].Stride = geometry.Streams[From.Stream].Stride;
    }

    // the four uniform blocks, in the ring
    VkDescriptorBufferInfo Uniforms[4];
    auto PutUniform = [&](int Index, const void* Data, size_t Bytes) {
        VkDeviceSize Offset;
        const size_t Range = (Bytes + 15) & ~static_cast<size_t>(15);
        uint8_t* Memory = RingAlloc(Range, GUniformAlignment, Offset);
        memcpy(Memory, Data, Bytes);
        Uniforms[Index] = {Slot.Ring, Offset, Range};
    };
    PutUniform(0, &VU, sizeof(VU));
    PutUniform(1, &WU, sizeof(WU));
    PutUniform(2, Attribs, sizeof(Attribs));
    PutUniform(3, FUBytes, FragmentUniformBytes);

    // the textures by the slots the shader reads them from, and the sampler each is read with. slots 6, 13 and 16 are cubes.
    void* Bound[SceneTextureSlots] = {};
    int SamplerOf[SceneSamplerSlots];
    for (int i = 0; i < SceneSamplerSlots; i++)
        SamplerOf[i] = 0;
    auto Bind = [&](void* Handle, int SlotIndex, int Sampler) {
        if (!Handle)
            return;
        Bound[SlotIndex] = Handle;
        if (SlotIndex < SceneSamplerSlots)
            SamplerOf[SlotIndex] = Sampler;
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
        Bound[state.SpecEnvCube ? 16 : 15] = state.SpecEnv;
        SamplerOf[12] = 3;
        SamplerOf[13] = 3;
        SamplerOf[14] = 0;
    }
    if (state.SpecMask)
        Bound[17] = state.SpecMask;
    Bind(state.Lightmap, 1, 3);
    Bind(state.Texture2, 2, 0);
    Bind(state.MaskTexture, 3, state.TerrainWeight ? 3 : 0);
    Bind(state.Emissive, 4, 0);
    Bind(state.EmissiveMask, 5, 0);
    Bind(state.Cube, 6, 3);
    Bind(state.CubeMask, 7, 0);
    Bind(state.Gradient, 8, 3);
    Bind(state.EnvTexture, 9, 0);

    VkDescriptorImageInfo Images[SceneTextureSlots];
    for (int i = 0; i < SceneTextureSlots; i++)
    {
        const bool Cube = i == 6 || i == 13 || i == 16;
        Images[i] = {VK_NULL_HANDLE, SampledView(Bound[i], Cube, false), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    }
    VkDescriptorImageInfo SamplerInfos[SceneSamplerSlots];
    for (int i = 0; i < SceneSamplerSlots; i++)
        SamplerInfos[i] = {SamplerFor(SamplerOf[i]), VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
    VkBufferView Views[MaxStreams];
    FillStreamViews(Views, geometry, Slot.RingView, RingBase);

    Stages.To(PZ_VkRecord);
    const VkDescriptorSet Set = AllocSet(GSceneSetLayout);
    if (!Set)
        return;
    VkWriteDescriptorSet Writes[4] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}};
    Writes[0].dstSet = Set;
    Writes[0].dstBinding = 0;
    Writes[0].descriptorCount = 4;
    Writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    Writes[0].pBufferInfo = Uniforms;
    Writes[1].dstSet = Set;
    Writes[1].dstBinding = 4;
    Writes[1].descriptorCount = MaxStreams;
    Writes[1].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    Writes[1].pTexelBufferView = Views;
    Writes[2].dstSet = Set;
    Writes[2].dstBinding = 12;
    Writes[2].descriptorCount = SceneTextureSlots;
    Writes[2].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    Writes[2].pImageInfo = Images;
    Writes[3].dstSet = Set;
    Writes[3].dstBinding = 30;
    Writes[3].descriptorCount = SceneSamplerSlots;
    Writes[3].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
    Writes[3].pImageInfo = SamplerInfos;
    vkUpdateDescriptorSets(GDevice, 4, Writes, 0, nullptr);

    BindPipeline(Pipeline);
    SetRasterState(state);
    SetViewportAndScissor(GViewportX * ScaleX, GViewportY * ScaleY, ViewW, ViewH, ColorImage->Width, ColorImage->Height);
    vkCmdBindDescriptorSets(Cmd(), VK_PIPELINE_BIND_POINT_GRAPHICS, GSceneLayout, 0, 1, &Set, 0, nullptr);
    if (!geometry.IndexData)
    {
        vkCmdDraw(Cmd(), static_cast<uint32_t>(Count), 1, static_cast<uint32_t>(geometry.FirstVertex), 0);
        return;
    }
    vkCmdBindIndexBuffer(Cmd(), IndexBuffer, IndexOffset, geometry.IndexSize == 4 ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_UINT16);
    vkCmdDrawIndexed(Cmd(), static_cast<uint32_t>(Count), 1, 0, geometry.BaseVertex, 0);
}

// ---- hardware shader programs ----
// a material's own vs.1.x and ps.1.x text, translated to HLSL (HardwareShaderHlsl.cpp) and from there to SPIR-V. the vertex stage
// reads rows of input registers the engine built, as 32 bit words from the ring; there is no vertex input state.

void* CreateHwProgram(const char* vertexText, const char* pixelText, const char* macros, unsigned cubeStages, unsigned)
{
    if (!GDevice)
        return nullptr;
    std::string Source;
    if (!TranslateHardwareShaderHlsl(vertexText ? vertexText : "", pixelText ? pixelText : "", macros ? macros : "", cubeStages, Source, true))
    {
        // the engine draws the material with its stand-in
        LogError("hardware shader not translated. vertex: %s | pixel: %s\n", Flattened(vertexText).c_str(), Flattened(pixelText).c_str());
        return nullptr;
    }
    FHwProgram* Program = new FHwProgram;
    Program->VertexText = vertexText ? vertexText : "";
    Program->PixelText = pixelText ? pixelText : "";
    Program->Macros = macros ? macros : "";
    Program->CubeStages = cubeStages;
    Program->VS = CompileHlsl(Source, "vsmain", true, "hardware");
    Program->PS = CompileHlsl(Source, "fsmain", false, "hardware");
    if (!Program->VS || !Program->PS)
    {
        LogError("the hardware shader that failed to build was translated to:\n%s\n", Source.c_str());
        if (Program->VS)
            vkDestroyShaderModule(GDevice, Program->VS, nullptr);
        if (Program->PS)
            vkDestroyShaderModule(GDevice, Program->PS, nullptr);
        delete Program;
        return nullptr;
    }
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
    const bool bTranslated = TranslateHardwareShaderHlsl(Program->VertexText, Program->PixelText, Program->Macros, Program->CubeStages, Source, true, true);
    if (!bTranslated)
        LogError("Vulkan: a hardware program has no motion vector variant: it could not be translated\n");
    if (bTranslated)
    {
        Program->VelVS = CompileHlsl(Source, "vsmain", true, "hardware velocity");
        Program->VelPS = CompileHlsl(Source, "fsmain", false, "hardware velocity");
    }
    if (!Program->VelVS || !Program->VelPS)
    {
        if (Program->VelVS)
            vkDestroyShaderModule(GDevice, Program->VelVS, nullptr);
        if (Program->VelPS)
            vkDestroyShaderModule(GDevice, Program->VelPS, nullptr);
        Program->VelVS = Program->VelPS = VK_NULL_HANDLE;
        Program->VelFailed = true;
        GHwVelFailed++;
        LogError("Vulkan: a hardware program has no motion vector variant (%d so far), so what it draws has no vectors of its own\n", GHwVelFailed);
        return false;
    }
    GHwVelBuilt++;
    return true;
}

int HwProgramInputCount(void*)
{
    return 0;
}

// on for the draws the common side sends (a numbered skinned stream); the rest keep the built rows
bool SupportsHwStreams()
{
    return true;
}

// meshes the common side sends as a SkinJob are posed by a compute shader (see EnsureGpuSkin)
bool SupportsGpuSkin()
{
    return GDevice && InitGpuSkin();
}

// a hardware shader draw whose input registers the vertex program reads from the streams' own words (no rows built by the cpu): the
// streams go in the ring as they are (a numbered one once a frame) and the program is told where each register's value starts and how far
// apart the vertices are. the common side only sends streams of whole words that the cpu holds.
void DrawHwStreams(const HwDrawState& state, Prim prim, const Stream* streams, int numStreams, const HwInput* inputs, int numInputs,
    int firstVertex, int vertexCount, const uint32_t* indices, int indexCount, void*)
{
    FHwProgram* Program = static_cast<FHwProgram*>(state.Program);
    if (!GDevice || !Program || !Program->VS || !Program->PS || vertexCount <= 0 || numStreams <= 0 || numStreams > MaxStreams || numInputs <= 0 || numInputs > 16
        || (indices && indexCount <= 0))
        return;
    bool Used[MaxStreams] = {};
    for (int r = 0; r < numInputs; r++)
    {
        const HwInput& In = inputs[r];
        if (In.Components <= 0)
            continue;
        if (In.Stream < 0 || In.Stream >= numStreams || (In.Offset & 3) || In.Components > 4)
            return;
        Used[In.Stream] = true;
    }
    const FBuffer* KeptIdx = indices && state.KeptIndices32 && static_cast<const FBuffer*>(state.KeptIndices32)->Buffer ? static_cast<const FBuffer*>(state.KeptIndices32) : nullptr;
    VkDeviceSize Need = 4 * GUniformAlignment + sizeof(HwVertexConstants) + sizeof(HwPixelConstants) + 64;
    bool bSkinned = false;
    // a stream the card keeps is read from its own buffer, one such buffer a draw (the program has one binding for it)
    VkBufferView KeptView = GSlots[GSlot].RingView;
    for (int i = 0; i < numStreams; i++)
    {
        if (!Used[i] || !streams[i].Buffer)
            continue;
        const FBuffer* Kept = static_cast<const FBuffer*>(streams[i].Buffer);
        if (!Kept->Buffer || !Kept->View || (KeptView != GSlots[GSlot].RingView && KeptView != Kept->View) || streams[i].Skin || streams[i].Stride <= 0 || (streams[i].Stride & 3))
            return;
        KeptView = Kept->View;
    }
    for (int i = 0; i < numStreams; i++)
    {
        if (!Used[i] || !streams[i].Skin)
            continue;
        if (streams[i].SkinPrev || streams[i].Buffer || streams[i].Stride != 32 || !PrepareSkinStatic(*streams[i].Skin))
            return;
        bSkinned = true;
    }
    for (int i = 0; i < numStreams; i++)
    {
        if (!Used[i])
            continue;
        if (streams[i].Buffer)
            continue;
        if (streams[i].Skin)
        {
            Need += SkinNeed(*streams[i].Skin);
            continue;
        }
        if (!streams[i].Data || streams[i].Bytes <= 0 || streams[i].Stride <= 0 || (streams[i].Stride & 3))
            return;
        Need += static_cast<VkDeviceSize>(streams[i].Bytes) + 16;
    }
    // the last positions of a skinned mesh, three floats a vertex
    // (whether the rendering has the motion vectors is known after ApplyTarget; the room and the poses are made for the draws that may have them)
    const bool PrevRowsMay = GVelocityOn && state.HasPrev && state.PrevPositions3 && state.PrevCount3 > 0 && state.PrevPositionRegister >= 0;
    // or the same from a mesh the card poses (its points are kept already, the stream that carries them is one of the draw's)
    const bool PrevSkinMay = GVelocityOn && state.HasPrev && state.PrevSkin && state.PrevSkin->NumVerts > 0 && state.PrevPositionRegister >= 0 && bSkinned
        && state.PrevSkin->PrevBones;
    if (PrevRowsMay)
        Need += static_cast<VkDeviceSize>(state.PrevCount3) * 12u + 16;
    if (indices)
        if (!KeptIdx)
            Need += static_cast<VkDeviceSize>(indexCount) * 4u + 16;
    if (!RingEnsure(Need))
        return;
    // the poses of the meshes the card poses, before the rendering of this draw begins (ApplyTarget)
    FSkinOutput Poses[MaxStreams];
    FSkinOutput PrevPose;
    if (bSkinned)
    {
        for (int i = 0; i < numStreams; i++)
        {
            if (Used[i] && streams[i].Skin && !EnsureGpuSkin(*streams[i].Skin, Poses[i]))
                return;
        }
        if (PrevSkinMay && !EnsureGpuSkin(*state.PrevSkin, PrevPose))
            return;
    }
    PrepareTextures(state.Textures, 4);
    ApplyTarget();
    FImage* ColorImage = CurrentColor();
    FImage* DepthImage = CurrentDepth();
    const bool PrevRows = PrevRowsMay && GRenderVelocity;
    const bool PrevSkin = PrevSkinMay && GRenderVelocity;
    // the same choice as DrawHw's
    const bool WantsVelocity = GRenderVelocity && (state.BlendEnable || state.Base.DepthWrite) && EnsureHwVelocity(Program);
    const bool WriteVelocity = WantsVelocity && !state.BlendEnable;
    const bool Reactive = WantsVelocity && state.BlendEnable;
    const bool VelocityShader = WriteVelocity || Reactive;
    GDrawStat[GRenderVelocity ? (WriteVelocity ? 5 : Reactive ? 6 : 7) : 4]++;
    const VkPipeline Pipeline = GetPipeline(VelocityShader ? 4 : 1, Program, GHwLayout, VelocityShader ? Program->VelVS : Program->VS, VelocityShader ? Program->VelPS : Program->PS,
        BlendKey(state.BlendEnable, state.SrcBlend, state.DestBlend), Topology(prim), ColorImage->Format, DepthImage ? DepthImage->Format : VK_FORMAT_UNDEFINED,
        GRenderVelocity ? (WriteVelocity ? 2 : Reactive ? 3 : 1) : 0);
    if (!Pipeline)
        return;
    const float ScaleX = TexelsPerPixelX(), ScaleY = TexelsPerPixelY();
    const float ViewW = GViewportW * ScaleX, ViewH = GViewportH * ScaleY;
    if (ViewW <= 0.f || ViewH <= 0.f)
        return;
    FSlot& Slot = GSlots[GSlot];

    // a stream with a number that is in this ring from an earlier draw of the frame is used where it is
    const auto Upload = [&](const void* Data, int Bytes, unsigned Version, VkDeviceSize& Offset)
    {
        if (Version)
        {
            for (const FUploaded& Entry : Uploaded)
            {
                if (Entry.Version == Version && Entry.Bytes == Bytes && Entry.Epoch == GRingEpoch)
                {
                    Offset = Entry.Offset;
                    NoteCopy(0, Bytes, 2);
                    return;
                }
            }
        }
        NoteCopy(0, Bytes, Version ? 1 : 0);
        const VkDeviceSize Padded = (static_cast<VkDeviceSize>(Bytes) + 3) & ~3ull;
        uint8_t* Target = RingAlloc(Padded, 16, Offset);
        PortParallelCopy(Target, Data, static_cast<size_t>(Bytes));
        if (Version)
        {
            Uploaded[UploadedNext] = {Version, Bytes, GRingEpoch, Offset};
            UploadedNext = (UploadedNext + 1) % 8;
        }
    };
    VkDeviceSize StreamOffset[MaxStreams] = {};
    for (int i = 0; i < numStreams; i++)
    {
        if (!Used[i])
            continue;
        if (streams[i].Buffer)
            StreamOffset[i] = 0;
        else if (streams[i].Skin)
            StreamOffset[i] = Poses[i].Pos;
        else
            Upload(streams[i].Data, streams[i].Bytes, streams[i].Version, StreamOffset[i]);
    }
    VkDeviceSize PrevOffset = 0;
    const bool PrevFromSkin = PrevSkin && PrevPose.HasPrev;
    if (PrevRows && WriteVelocity)
        Upload(state.PrevPositions3, state.PrevCount3 * 12, state.PrevSerial3, PrevOffset);
    else if (PrevFromSkin && WriteVelocity)
        PrevOffset = PrevPose.Prev;
    VkDeviceSize IndexOffset = 0;
    if (KeptIdx)
        IndexOffset = static_cast<VkDeviceSize>(state.KeptIndexFirst) * 4u;
    else if (indices)
    {
        NoteCopy(3, static_cast<long long>(indexCount) * 4, 0);
        uint8_t* Memory = RingAlloc(static_cast<VkDeviceSize>(indexCount) * 4u, 16, IndexOffset);
        PortParallelCopy(Memory, indices, static_cast<size_t>(indexCount) * 4u);
    }

    HwVertexConstants VC = {};
    memcpy(VC.C, state.VertexConstants, sizeof(VC.C));
    VC.InputCount = numInputs;
    VC.InputBase = 0;
    VC.HalfPixel[0] = 1.f / ViewW;
    VC.HalfPixel[1] = 1.f / ViewH;
    memcpy(VC.CP, state.HasPrev ? state.PrevVertexConstants : state.VertexConstants, sizeof(VC.CP));
    VC.PrevRegister = (PrevRows || PrevFromSkin) && WriteVelocity ? state.PrevPositionRegister : -1;
    VC.PrevBase = static_cast<int>(PrevOffset / 4u);
    VC.PrevPad[0] = Reactive ? 1 : 0;
    VC.PrevPad[1] = PrevRows ? state.PrevCount3 : PrevFromSkin ? state.PrevSkin->NumVerts : 0;
    VC.DirectInfo[0] = 1;
    for (int r = 0; r < 16; r++)
    {
        if (r >= numInputs)
            continue; // kind 0 and a constant of zeros, as the rows' unread registers are
        const HwInput& In = inputs[r];
        if (In.Components > 0)
        {
            VC.InDesc[r][0] = static_cast<int>((StreamOffset[In.Stream] + static_cast<VkDeviceSize>(In.Offset)) / 4u);
            VC.InDesc[r][1] = streams[In.Stream].Stride / 4;
            VC.InDesc[r][2] = In.Bytes ? 5 : In.Components;
            VC.InDesc[r][3] = streams[In.Stream].Buffer ? 1 : 0;
        }
        else
        {
            for (int k = 0; k < 4; k++)
                VC.InConst[r][k] = In.Constant[k];
        }
    }
    if (ActiveUpscaler() && FrameSizedTarget())
    {
        // the shader adds this to draws that have a perspective projection (clip w other than one)
        VC.Jitter[0] = 2.f * GJitterX / ViewW;
        VC.Jitter[1] = 2.f * GJitterY / ViewH;
    }
    HwPixelConstants PC = {};
    memcpy(PC.C, state.PixelConstants, sizeof(PC.C));
    HwFogConstants(state, PC.Fog, PC.FogColor);
    PC.AlphaRef[0] = state.Base.AlphaRef;
    memcpy(PC.Linear, state.Linear, sizeof(PC.Linear));
    memcpy(PC.Bump, state.BumpScale, sizeof(PC.Bump));
    for (int i = 0; i < 4; i++)
    {
        PC.TexScaleX[i] = state.Textures[i] ? AsTexture(state.Textures[i])->ScaleX : 1.f;
        PC.TexScaleY[i] = state.Textures[i] ? AsTexture(state.Textures[i])->ScaleY : 1.f;
    }
    VkDescriptorBufferInfo Uniforms[2];
    VkDeviceSize Offset;
    uint8_t* Memory = RingAlloc(sizeof(VC), GUniformAlignment, Offset);
    memcpy(Memory, &VC, sizeof(VC));
    Uniforms[0] = {Slot.Ring, Offset, sizeof(VC)};
    Memory = RingAlloc(sizeof(PC), GUniformAlignment, Offset);
    memcpy(Memory, &PC, sizeof(PC));
    Uniforms[1] = {Slot.Ring, Offset, sizeof(PC)};

    VkDescriptorImageInfo Images[4], Samplers[4];
    for (int i = 0; i < 4; i++)
    {
        const bool Cube = (state.CubeStages & (1u << i)) != 0;
        Images[i] = {VK_NULL_HANDLE, SampledView(state.Textures[i], Cube, true), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        Samplers[i] = {SamplerFor((state.ClampU[i] ? 1 : 0) | (state.ClampV[i] ? 2 : 0)), VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
    }
    const VkDescriptorSet Set = AllocSet(GHwSetLayout);
    if (!Set)
        return;
    VkWriteDescriptorSet Writes[5] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}};
    const VkBufferView RingView = Slot.RingView;
    Writes[0].dstSet = Set;
    Writes[0].dstBinding = 0;
    Writes[0].descriptorCount = 2;
    Writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    Writes[0].pBufferInfo = Uniforms;
    Writes[1].dstSet = Set;
    Writes[1].dstBinding = 2;
    Writes[1].descriptorCount = 1;
    Writes[1].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    Writes[1].pTexelBufferView = &RingView;
    Writes[2].dstSet = Set;
    Writes[2].dstBinding = 3;
    Writes[2].descriptorCount = 4;
    Writes[2].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    Writes[2].pImageInfo = Images;
    Writes[3].dstSet = Set;
    Writes[3].dstBinding = 7;
    Writes[3].descriptorCount = 4;
    Writes[3].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
    Writes[3].pImageInfo = Samplers;
    Writes[4].dstSet = Set;
    Writes[4].dstBinding = 11;
    Writes[4].descriptorCount = 1;
    Writes[4].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    Writes[4].pTexelBufferView = &KeptView;
    vkUpdateDescriptorSets(GDevice, 5, Writes, 0, nullptr);

    BindPipeline(Pipeline);
    SetRasterState(state.Base);
    SetViewportAndScissor(GViewportX * ScaleX, GViewportY * ScaleY, ViewW, ViewH, ColorImage->Width, ColorImage->Height);
    vkCmdBindDescriptorSets(Cmd(), VK_PIPELINE_BIND_POINT_GRAPHICS, GHwLayout, 0, 1, &Set, 0, nullptr);
    if (indices)
    {
        vkCmdBindIndexBuffer(Cmd(), KeptIdx ? KeptIdx->Buffer : Slot.Ring, IndexOffset, VK_INDEX_TYPE_UINT32);
        // the indices count from firstVertex, which the vertex index then starts at
        vkCmdDrawIndexed(Cmd(), static_cast<uint32_t>(indexCount), 1, 0, firstVertex, 0);
    }
    else
        vkCmdDraw(Cmd(), static_cast<uint32_t>(vertexCount), 1, static_cast<uint32_t>(firstVertex), 0);
}

void DrawHw(const HwDrawState& state, Prim prim, const float* inputs, int vertexCount, int inputsPerVertex, const uint32_t* indices, int indexCount, void*, void*)
{
    FHwProgram* Program = static_cast<FHwProgram*>(state.Program);
    if (!GDevice || !Program || !Program->VS || !Program->PS || vertexCount <= 0 || inputsPerVertex <= 0 || (indices && indexCount <= 0))
        return;
    const VkDeviceSize InputBytes = static_cast<VkDeviceSize>(vertexCount) * static_cast<VkDeviceSize>(inputsPerVertex) * 16u;
    VkDeviceSize Need = InputBytes + 16 + 4 * GUniformAlignment + sizeof(HwVertexConstants) + sizeof(HwPixelConstants);
    // the last positions of a skinned mesh, a row a vertex, go in the ring beside the inputs
    const bool PrevRows = GRenderVelocity && state.HasPrev && state.PrevPositions && state.PrevPositionRegister >= 0;
    if (PrevRows)
        Need += static_cast<VkDeviceSize>(vertexCount) * 16u + 16;
    if (indices)
        Need += static_cast<VkDeviceSize>(indexCount) * 4u + 16;
    if (!RingEnsure(Need))
        return;
    PrepareTextures(state.Textures, 4);
    ApplyTarget();
    FImage* ColorImage = CurrentColor();
    FImage* DepthImage = CurrentDepth();
    // the same choice as the scene shader's: two attachments in the world's image, written by opaque draws that write depth
    const bool WantsVelocity = GRenderVelocity && (state.BlendEnable || state.Base.DepthWrite) && EnsureHwVelocity(Program);
    const bool WriteVelocity = WantsVelocity && !state.BlendEnable;
    const bool Reactive = WantsVelocity && state.BlendEnable;
    const bool VelocityShader = WriteVelocity || Reactive;
    GDrawStat[GRenderVelocity ? (WriteVelocity ? 5 : Reactive ? 6 : 7) : 4]++;
    const VkPipeline Pipeline = GetPipeline(VelocityShader ? 4 : 1, Program, GHwLayout, VelocityShader ? Program->VelVS : Program->VS, VelocityShader ? Program->VelPS : Program->PS,
        BlendKey(state.BlendEnable, state.SrcBlend, state.DestBlend), Topology(prim), ColorImage->Format, DepthImage ? DepthImage->Format : VK_FORMAT_UNDEFINED,
        GRenderVelocity ? (WriteVelocity ? 2 : Reactive ? 3 : 1) : 0);
    if (!Pipeline)
        return;
    const float ScaleX = TexelsPerPixelX(), ScaleY = TexelsPerPixelY();
    const float ViewW = GViewportW * ScaleX, ViewH = GViewportH * ScaleY;
    if (ViewW <= 0.f || ViewH <= 0.f)
        return;
    FSlot& Slot = GSlots[GSlot];

    // the input rows go into the ring, and the indices (as 32 bit) after them
    // rows with a stamp are the same bytes as the last draw that had it: uploaded once a frame
    struct FHwUp
    {
        unsigned Stamp;
        int Kind;
        VkDeviceSize Bytes;
        uint64_t Epoch;
        VkDeviceSize Offset;
    };
    static FHwUp HwUp[6] = {};
    static int HwUpNext = 0;
    const auto UploadRows = [&](int Kind, const void* Source, VkDeviceSize Bytes, VkDeviceSize& Offset)
    {
        if (state.InputsStamp)
        {
            for (const FHwUp& Entry : HwUp)
            {
                if (Entry.Stamp == state.InputsStamp && Entry.Kind == Kind && Entry.Bytes == Bytes && Entry.Epoch == GRingEpoch)
                {
                    Offset = Entry.Offset;
                    NoteCopy(Kind, static_cast<long long>(Bytes), 2);
                    return;
                }
            }
        }
        NoteCopy(Kind, static_cast<long long>(Bytes), state.InputsStamp ? 1 : 0);
        uint8_t* Target = RingAlloc(Bytes, 16, Offset);
        PortParallelCopy(Target, Source, static_cast<size_t>(Bytes));
        if (state.InputsStamp)
        {
            HwUp[HwUpNext] = {state.InputsStamp, Kind, Bytes, GRingEpoch, Offset};
            HwUpNext = (HwUpNext + 1) % 6;
        }
    };
    uint8_t* Memory = nullptr;
    VkDeviceSize InputOffset;
    UploadRows(1, inputs, InputBytes, InputOffset);
    VkDeviceSize PrevOffset = 0;
    if (PrevRows && WriteVelocity)
        UploadRows(2, state.PrevPositions, static_cast<VkDeviceSize>(vertexCount) * 16u, PrevOffset);
    VkDeviceSize IndexOffset = 0;
    if (indices)
    {
        NoteCopy(3, static_cast<long long>(indexCount) * 4, 0);
        Memory = RingAlloc(static_cast<VkDeviceSize>(indexCount) * 4u, 16, IndexOffset);
        PortParallelCopy(Memory, indices, static_cast<size_t>(indexCount) * 4u);
    }

    HwVertexConstants VC = {};
    memcpy(VC.C, state.VertexConstants, sizeof(VC.C));
    VC.InputCount = inputsPerVertex;
    VC.InputBase = static_cast<int>(InputOffset / 4u);
    VC.HalfPixel[0] = 1.f / ViewW;
    VC.HalfPixel[1] = 1.f / ViewH;
    // the program's second run, on last frame's constants (without any, on this frame's: no motion of its own)
    memcpy(VC.CP, state.HasPrev ? state.PrevVertexConstants : state.VertexConstants, sizeof(VC.CP));
    VC.PrevRegister = PrevRows && WriteVelocity ? state.PrevPositionRegister : -1;
    VC.PrevBase = static_cast<int>(PrevOffset / 4u);
    VC.PrevPad[0] = Reactive ? 1 : 0;
    if (ActiveUpscaler() && FrameSizedTarget())
    {
        // the shader adds this to draws that have a perspective projection (clip w other than one)
        VC.Jitter[0] = 2.f * GJitterX / ViewW;
        VC.Jitter[1] = 2.f * GJitterY / ViewH;
    }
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
    VkDescriptorBufferInfo Uniforms[2];
    VkDeviceSize Offset;
    Memory = RingAlloc(sizeof(VC), GUniformAlignment, Offset);
    memcpy(Memory, &VC, sizeof(VC));
    Uniforms[0] = {Slot.Ring, Offset, sizeof(VC)};
    Memory = RingAlloc(sizeof(PC), GUniformAlignment, Offset);
    memcpy(Memory, &PC, sizeof(PC));
    Uniforms[1] = {Slot.Ring, Offset, sizeof(PC)};

    // a stage with no texture reads (0, 0, 0, 1) as on d3d9
    VkDescriptorImageInfo Images[4], Samplers[4];
    for (int i = 0; i < 4; i++)
    {
        const bool Cube = (state.CubeStages & (1u << i)) != 0;
        Images[i] = {VK_NULL_HANDLE, SampledView(state.Textures[i], Cube, true), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        Samplers[i] = {SamplerFor((state.ClampU[i] ? 1 : 0) | (state.ClampV[i] ? 2 : 0)), VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
    }
    const VkDescriptorSet Set = AllocSet(GHwSetLayout);
    if (!Set)
        return;
    VkWriteDescriptorSet Writes[5] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}};
    const VkBufferView RingView = Slot.RingView;
    Writes[0].dstSet = Set;
    Writes[0].dstBinding = 0;
    Writes[0].descriptorCount = 2;
    Writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    Writes[0].pBufferInfo = Uniforms;
    Writes[1].dstSet = Set;
    Writes[1].dstBinding = 2;
    Writes[1].descriptorCount = 1;
    Writes[1].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    Writes[1].pTexelBufferView = &RingView;
    Writes[2].dstSet = Set;
    Writes[2].dstBinding = 3;
    Writes[2].descriptorCount = 4;
    Writes[2].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    Writes[2].pImageInfo = Images;
    Writes[3].dstSet = Set;
    Writes[3].dstBinding = 7;
    Writes[3].descriptorCount = 4;
    Writes[3].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
    Writes[3].pImageInfo = Samplers;
    Writes[4].dstSet = Set;
    Writes[4].dstBinding = 11;
    Writes[4].descriptorCount = 1;
    Writes[4].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    Writes[4].pTexelBufferView = &RingView;
    vkUpdateDescriptorSets(GDevice, 5, Writes, 0, nullptr);

    BindPipeline(Pipeline);
    SetRasterState(state.Base);
    SetViewportAndScissor(GViewportX * ScaleX, GViewportY * ScaleY, ViewW, ViewH, ColorImage->Width, ColorImage->Height);
    vkCmdBindDescriptorSets(Cmd(), VK_PIPELINE_BIND_POINT_GRAPHICS, GHwLayout, 0, 1, &Set, 0, nullptr);
    if (indices)
    {
        vkCmdBindIndexBuffer(Cmd(), Slot.Ring, IndexOffset, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(Cmd(), static_cast<uint32_t>(indexCount), 1, 0, 0, 0);
    }
    else
        vkCmdDraw(Cmd(), static_cast<uint32_t>(vertexCount), 1, 0, 0);
}

// ---- occlusion queries ----

void BeginQuery(int slot)
{
    if (!GDevice || !GQueryPool || slot < 0 || slot >= MaxQueries)
        return;
    if (GActiveQuery >= 0)
        EndQuery();
    // reset by the cpu, right now: the slot then reads as "not finished" until the gpu has really run this query. a reset recorded
    // in the commands would leave the slot's old answer standing until the gpu reached it, and the game would act on a stale count.
    // (a slot comes round again after MaxQueries queries, long after the gpu is done with it.)
    vkResetQueryPool(GDevice, GQueryPool, static_cast<uint32_t>(slot), 1);
    GQueryIssued[slot] = false;
    GActiveQuery = slot;
    GQueryOpen = false;
    if (GRendering)
    {
        vkCmdBeginQuery(Cmd(), GQueryPool, static_cast<uint32_t>(slot), GPreciseOcclusion ? VK_QUERY_CONTROL_PRECISE_BIT : 0);
        GQueryOpen = true;
    }
}

void EndQuery()
{
    if (GActiveQuery < 0)
        return;
    if (GQueryOpen)
    {
        vkCmdEndQuery(Cmd(), GQueryPool, static_cast<uint32_t>(GActiveQuery));
        GQueryOpen = false;
    }
    else
    {
        // nothing was drawn in between: an empty query, so the result is zero rather than missing
        EndRenderingNow();
        vkCmdBeginQuery(Cmd(), GQueryPool, static_cast<uint32_t>(GActiveQuery), 0);
        vkCmdEndQuery(Cmd(), GQueryPool, static_cast<uint32_t>(GActiveQuery));
    }
    MarkQueryIssued(GActiveQuery);
    GActiveQuery = -1;
}

bool QueryResult(int slot, unsigned& samples)
{
    // a query is readable once the commands that hold it were sent and the gpu got to the end of them
    if (!GDevice || !GQueryPool || slot < 0 || slot >= MaxQueries || !GQueryIssued[slot] || GQueryTag[slot] > GSubmitCount)
        return false;
    uint64_t Count = 0;
    if (vkGetQueryPoolResults(GDevice, GQueryPool, static_cast<uint32_t>(slot), 1, sizeof(Count), &Count, sizeof(Count), VK_QUERY_RESULT_64_BIT) != VK_SUCCESS)
        return false;
    samples = static_cast<unsigned>(Count);
    return true;
}

void EndFrame(bool show)
{
    if (!GDevice)
        return;
    GHistoryReset = false;
    if (show)
        PresentImage();
    else
        SubmitWithoutPresent();
}

// the game draws on its own thread: no frame memory, and jobs run at once
void* FrameAlloc(int)
{
    return nullptr;
}

void RunJob(void (*fn)(void*), void* arg)
{
    fn(arg);
}

void WaitJobs() {}

}
