// the vita backend on its own core: the game thread records each port::gfx call with copies of the memory it points
// at, and a render thread on core 1 replays the calls through vitaGL (VitaGfx.cpp) while the game builds the next
// frame. handles are made on the game thread at once and get their gl objects when the render thread reaches them.
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <malloc.h>
#include <chrono>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <pthread.h>
#include <vector>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include "PortGfx.h"
#include "VitaGfxImpl.h"
#include "VitaLog.h"
#include "PortProfile.h"

using namespace port::gfx;

namespace {

enum class ECmd : uint8_t
{
    Run, BeginFrame, SetViewport, Clear, InitTexture, Upload, UploadCube, DestroyTexture, InitBuffer, InitNarrow,
    DestroyBuffer, InitTarget, ResizeTarget, DestroyTarget, SetTarget, Draw, DrawHw, DrawHwStreams, EndFrame,
    // what follows the world (first person arms, hud) stays in place in generated frames
    OverlayBegin,
    // the frame's scene is done, the rest is overlay; Data holds the view's world to camera and camera to screen, I[0]
    // and I[1] the time it was recorded
    SceneDone
};

struct FCmd
{
    ECmd Type;
    bool Flag;
    void* Handle;
    const void* Data;
    void* Extra;
    void (*Fn)(void*);
    int I[4];
    float F[5];
};

struct FHwArgs
{
    HwDrawState State;
    Prim Primitive;
    const float* Inputs;
    int VertexCount, InputsPerVertex;
    const uint32_t* Indices;
    int IndexCount;
    void* KeptInputs;
    void* KeptIndices16;
};

struct FHwStreamArgs
{
    HwDrawState State;
    Prim Primitive;
    Stream Streams[MaxStreams];
    int NumStreams;
    const HwInput* Inputs;
    int NumInputs;
    int FirstVertex, VertexCount;
    const uint32_t* Indices;
    int IndexCount;
    void* KeptIndices16;
};

// a batch's copies: chunks kept between frames, large blocks freed each time
constexpr size_t ChunkSize = 1 << 20;
constexpr size_t KeptChunks = 4;
// a batch this large goes to the render thread before its frame ends, as loading uploads whole levels
constexpr size_t FlushBytes = 24 << 20;

struct FArena
{
    std::vector<uint8_t*> Chunks;
    std::vector<void*> Big;
    size_t Index = 0, Used = 0, Total = 0;

    void* Alloc(size_t Bytes)
    {
        Bytes = (Bytes + 15) & ~static_cast<size_t>(15);
        Total += Bytes;
        if (Bytes > ChunkSize / 4)
        {
            void* P = memalign(16, Bytes);
            Big.push_back(P);
            return P;
        }
        if (Index < Chunks.size() && Used + Bytes > ChunkSize)
        {
            Index++;
            Used = 0;
        }
        if (Index == Chunks.size())
            Chunks.push_back(static_cast<uint8_t*>(memalign(16, ChunkSize)));
        void* P = Chunks[Index] + Used;
        Used += Bytes;
        return P;
    }

    void Reset()
    {
        for (void* P : Big)
            free(P);
        Big.clear();
        while (Chunks.size() > KeptChunks)
        {
            free(Chunks.back());
            Chunks.pop_back();
        }
        Index = Used = Total = 0;
    }
};

// Held: the render thread keeps a replayed batch for the overlay of generated frames
enum EState { Free, Queued, Replaying, Held };

struct FBatch
{
    FArena Arena;
    std::vector<FCmd> Cmds;
    EState State = Free;
    // the jobs queued when it was submitted: its draws may read what they write, so the render thread waits for them
    unsigned JobsNeeded = 0;

    FCmd& Add(ECmd Type)
    {
        Cmds.emplace_back();
        FCmd& C = Cmds.back();
        memset(&C, 0, sizeof(C));
        C.Type = Type;
        return C;
    }
    const void* Copy(const void* Data, size_t Bytes)
    {
        if (!Data || !Bytes)
            return nullptr;
        void* P = Arena.Alloc(Bytes);
        memcpy(P, Data, Bytes);
        return P;
    }
    template <class T> T* New() { return static_cast<T*>(Arena.Alloc(sizeof(T))); }
};

// three, so the render thread can hold one for generated frames while the game records one and it replays another
constexpr int BatchCount = 3;
FBatch GBatches[BatchCount];
int GRecording = 0; // the batch the game thread fills
// the batch the render thread replays next. the game queues them in turn, so several can be queued at once and the
// oldest must go first.
int GReplayNext = 0;
std::mutex GLock;
std::condition_variable GToRender, GToGame;
bool GStarted = false;
// without the render thread (ux0:data/deltasquad/norenderthread exists) batches replay on the game thread
bool GThreaded = true;

// FrameAlloc's memory: one arena per frame, the older one reset once its frame is drawn
FArena GFrameArenas[2];
int GFrameArena = 0;

// a worker on core 0 runs jobs in order from a ring; a full ring runs the job at once
struct FJob
{
    void (*Fn)(void*);
    void* Arg;
};
constexpr unsigned MaxJobs = 1024;
FJob GJobs[MaxJobs];
unsigned GJobsQueued = 0, GJobsDone = 0; // under GJobLock
// also under GJobLock: who is asleep, so a wake or finish is only signalled when someone waits for it
bool GWorkerAsleep = false, GGameWaiting = false, GRenderWaiting = false;
std::mutex GJobLock;
std::condition_variable GJobWake, GJobFinished;
bool GWorker = false;

void* WorkerThread(void*)
{
    // core 0 or 1, whichever is free: on core 0 the audio thread took 40 to 50% (test 2) while the render thread on
    // core 1 used under 25%, mostly blocked on the gpu, and the game thread waited on jobs 6% of its time. one step
    // below the render thread's priority, so it never delays the render thread on core 1
    sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), SCE_KERNEL_CPU_MASK_USER_0 | SCE_KERNEL_CPU_MASK_USER_1);
    const int Priority = sceKernelGetThreadCurrentPriority();
    const int Changed = sceKernelChangeThreadPriority(sceKernelGetThreadId(), Priority + 1);
    VitaLog("VitaGfx: gfx worker on cores 0 and 1 at priority %d (was %d, result 0x%08x)", sceKernelGetThreadCurrentPriority(), Priority, Changed);
    PortProfileThread(PT_Worker);
    VitaRegisterThread("gfx worker");
    for (;;)
    {
        FJob Job;
        {
            std::unique_lock<std::mutex> Lock(GJobLock);
            GWorkerAsleep = true;
            GJobWake.wait(Lock, [] { return GJobsDone != GJobsQueued; });
            GWorkerAsleep = false;
            Job = GJobs[GJobsDone % MaxJobs];
        }
        {
            FPortZone Zone(PZ_Job);
            Job.Fn(Job.Arg);
        }
        bool Signal;
        {
            std::lock_guard<std::mutex> Lock(GJobLock);
            GJobsDone++;
            Signal = (GGameWaiting && GJobsDone == GJobsQueued) || GRenderWaiting;
        }
        if (Signal)
            GJobFinished.notify_all();
    }
    return nullptr;
}

// the game thread's frame times, for the log
unsigned long long GFrameStart = 0, GFirstDraw = 0;
unsigned GDraws = 0;

// the textures a draw samples
template <class F> void ForDrawTextures(const DrawState& S, F&& Each)
{
    for (void* T : {S.Texture, S.Lightmap, S.Texture2, S.MaskTexture, S.Emissive, S.EmissiveMask, S.Cube, S.CubeMask, S.EnvTexture,
             S.Gradient, S.Detail, S.Opacity, S.DiffuseEnv, S.Bump, S.SpecEnv, S.SpecMask})
        if (T)
            Each(T);
}

template <class F> void ForCmdTextures(const FCmd& C, F&& Each)
{
    if (C.Type == ECmd::Draw)
        ForDrawTextures(*static_cast<const DrawState*>(C.Extra), Each);
    else if (C.Type == ECmd::DrawHw || C.Type == ECmd::DrawHwStreams)
    {
        const HwDrawState& S = C.Type == ECmd::DrawHw ? static_cast<const FHwArgs*>(C.Extra)->State : static_cast<const FHwStreamArgs*>(C.Extra)->State;
        ForDrawTextures(S.Base, Each);
        for (void* T : S.Textures)
            if (T)
                Each(T);
    }
}

bool Has(const std::vector<const void*>& List, const void* P)
{
    for (const void* Q : List)
        if (Q == P)
            return true;
    return false;
}

// the order a batch replays in. a frame splits the screen's and the world target's scenes each time it draws a small
// target (a shadow bitmap) in the middle of them, and the vita's gpu stores and reloads the whole split scene. a target
// scene that reads nothing drawn earlier in the frame, and whose target nothing earlier reads or draws, goes ahead of
// the frame instead. things made this frame (new textures, buffers and targets) can go ahead too, since nothing
// earlier can use them.
std::vector<unsigned> GOrder;

unsigned PlanOrder(const FBatch& B)
{
    const std::vector<FCmd>& Cmds = B.Cmds;
    const unsigned N = static_cast<unsigned>(Cmds.size());
    GOrder.clear();
    unsigned Begin = 0;
    while (Begin < N && Cmds[Begin].Type != ECmd::BeginFrame)
        Begin++;
    if (Begin == N)
    {
        for (unsigned i = 0; i < N; i++)
            GOrder.push_back(i);
        return 0;
    }
    unsigned End = Begin + 1;
    while (End < N && Cmds[End].Type != ECmd::EndFrame)
        End++;
    static std::vector<char> Move;
    static std::vector<const void*> Fresh, Written, Read, Changed, Resized;
    Move.assign(N, 0);
    Fresh.clear();
    Written.clear();
    Read.clear();
    Changed.clear();
    Resized.clear();
    bool Blocked = false;
    // a command that stays where it is
    const auto Stay = [&](unsigned k)
    {
        const FCmd& C = Cmds[k];
        switch (C.Type)
        {
        case ECmd::Run: Blocked = true; break;
        case ECmd::InitTexture:
        case ECmd::InitBuffer:
        case ECmd::InitTarget:
            Fresh.push_back(C.Handle);
            Move[k] = 1;
            break;
        case ECmd::InitNarrow: Move[k] = 1; break;
        case ECmd::Upload:
        case ECmd::UploadCube:
            if (Has(Fresh, C.Handle))
                Move[k] = 1;
            else
                Changed.push_back(C.Handle);
            break;
        case ECmd::ResizeTarget: Resized.push_back(C.Handle); break;
        default: ForCmdTextures(C, [&](void* T) { Read.push_back(T); }); break;
        }
    };
    unsigned Moved = 0;
    for (unsigned i = Begin + 1; i < End;)
    {
        if (Cmds[i].Type != ECmd::SetTarget || !Cmds[i].Handle)
        {
            Stay(i++);
            continue;
        }
        void* Target = Cmds[i].Handle;
        void* Color = vgl::RenderTargetColor(Target);
        unsigned j = i + 1;
        while (j < End && Cmds[j].Type != ECmd::SetTarget)
            j++;
        bool Ok = !Blocked && !Has(Written, Color) && !Has(Read, Color) && !Has(Resized, Target);
        for (unsigned k = i + 1; k < j && Ok; k++)
        {
            const FCmd& C = Cmds[k];
            switch (C.Type)
            {
            case ECmd::SetViewport:
            case ECmd::Clear:
            case ECmd::InitTexture:
            case ECmd::InitBuffer:
            case ECmd::InitTarget:
            case ECmd::InitNarrow:
                break;
            case ECmd::Upload:
            case ECmd::UploadCube:
                Ok = Has(Fresh, C.Handle);
                break;
            case ECmd::Draw:
            case ECmd::DrawHw:
            case ECmd::DrawHwStreams:
                ForCmdTextures(C, [&](void* T) { Ok = Ok && T != Color && !Has(Written, T) && !Has(Changed, T); });
                break;
            default: Ok = false; break;
            }
        }
        for (unsigned k = i; k < j; k++)
        {
            if (Ok)
            {
                Move[k] = 1;
                const ECmd T = Cmds[k].Type;
                if (T == ECmd::InitTexture || T == ECmd::InitBuffer || T == ECmd::InitTarget)
                    Fresh.push_back(Cmds[k].Handle);
            }
            else if (k > i)
                Stay(k);
        }
        if (Ok)
            Moved++;
        else
            Written.push_back(Color);
        i = j;
    }
    for (unsigned i = 0; i < Begin; i++)
        GOrder.push_back(i);
    for (unsigned i = Begin + 1; i < End; i++)
        if (Move[i])
            GOrder.push_back(i);
    GOrder.push_back(Begin);
    for (unsigned i = Begin + 1; i < N; i++)
        if (!Move[i])
            GOrder.push_back(i);
    return Moved;
}

// whether each gpu scene loads and stores depth and stencil. vitaGL is built to load and store both in every scene
// (STORE_DEPTH_STENCIL; without it depth was lost when a target was bound again in a frame), about 2.6 MB each way at
// 960x544 even for a glow pass that never tests depth. walking the batch in replay order, the way vitaGL begins scenes
// (a scene starts at the first draw or clear on another framebuffer than the open one): a scene loads when it uses
// depth or stencil before clearing all of it, and stores when it writes them and a later scene on the same target uses
// them before clearing (for the last one, the frame's first scene on that target stands for the next frame's).
// GDepthMode holds, by command index, the mode for the bind that begins a scene: -1 none, bit 0 load, bit 1 store.
std::vector<int8_t> GDepthMode;

namespace depthplan {

struct FUse
{
    bool Used = false;     // tested, written or cleared
    bool ClearFirst = false; // first used by a clear of all of it
    bool Written = false;
    void Touch(bool bFullClear, bool bWrite)
    {
        if (!Used)
            ClearFirst = bFullClear;
        Used = true;
        Written = Written || bWrite;
    }
};

struct FScene
{
    void* Target;
    unsigned BindCmd;  // the command that bound it, where the mode goes
    FUse Depth, Stencil;
    int Mode = 3;
};

struct FClearRect
{
    bool Depth, Stencil;
    bool Full;
};

void UseDraw(FScene& S, const DrawState& D)
{
    if (D.DepthTest || D.DepthWrite)
        S.Depth.Touch(false, D.DepthWrite);
    // as ApplyDepthStencil decides
    const bool Stencil = (D.StencilTest != 0 && D.StencilTest != 8) || D.StencilFail > 1 || D.StencilZFail > 1 || D.StencilPass > 1;
    if (Stencil)
        S.Stencil.Touch(false, (D.StencilFail > 1 || D.StencilZFail > 1 || D.StencilPass > 1) && (D.StencilWriteMask & 0xff));
}

void UseClear(FScene& S, const FClearRect& C)
{
    if (C.Depth)
        S.Depth.Touch(C.Full, true);
    if (C.Stencil)
        S.Stencil.Touch(C.Full, true);
}

}

void PlanDepthModes(const FBatch& B)
{
    using namespace depthplan;
    const std::vector<FCmd>& Cmds = B.Cmds;
    GDepthMode.assign(Cmds.size(), -1);
    if (!vgl::DepthModesAllowed())
        return;
    bool bBegin = false, bEnd = false;
    for (const FCmd& C : Cmds)
    {
        if (C.Type == ECmd::Run)
            return;
        bBegin = bBegin || C.Type == ECmd::BeginFrame;
        bEnd = bEnd || C.Type == ECmd::EndFrame;
    }
    const bool bWholeFrame = bBegin && bEnd;

    static std::vector<FScene> Scenes;
    Scenes.clear();
    static std::unordered_map<void*, std::pair<int, int>> Sizes;
    Sizes.clear();
    const auto SizeOf = [&](void* T, int& W, int& H)
    {
        auto It = Sizes.find(T);
        if (It != Sizes.end())
        {
            W = It->second.first;
            H = It->second.second;
            return W > 0 && H > 0;
        }
        return vgl::TargetSize(T, W, H);
    };
    // the bound target, whether a bind happened since its last scene began, and the open gpu scene
    void* Bound = nullptr;
    unsigned BindCmd = 0;
    bool bBoundKnown = false;
    int Open = -1;
    int VX = 0, VY = 0, VW = 0, VH = 0;
    // the screen holds its clears until its first draw (VitaGfx.cpp FlushScreenClears)
    bool bScreenDrawn = false;
    static std::vector<FClearRect> Held;
    Held.clear();
    const auto Activity = [&]() -> FScene&
    {
        if (Open < 0 || Scenes[Open].Target != Bound)
        {
            // a scene whose bind was in an earlier batch gets no mode
            Scenes.push_back(FScene{Bound, bBoundKnown ? BindCmd : ~0u, {}, {}, 3});
            Open = static_cast<int>(Scenes.size()) - 1;
        }
        return Scenes[Open];
    };
    const auto FullRect = [&]()
    {
        int W, H;
        return SizeOf(Bound, W, H) && VX == 0 && VY == 0 && VW == W && VH == H;
    };
    const auto Bind = [&](void* T, unsigned k, bool bImplicitStencil)
    {
        Bound = T;
        BindCmd = k;
        bBoundKnown = true;
        int W = 0, H = 0;
        SizeOf(T, W, H);
        VX = VY = 0;
        VW = W;
        VH = H;
        if (!T)
            bScreenDrawn = false;
        // a screen sized target clears its stencil when bound (SetRenderTarget)
        int SW, SH;
        vgl::TargetSize(nullptr, SW, SH);
        if (bImplicitStencil && T && W == SW && H == SH)
            UseClear(Activity(), FClearRect{false, true, true});
    };
    for (unsigned Index : GOrder)
    {
        const FCmd& C = Cmds[Index];
        switch (C.Type)
        {
        case ECmd::BeginFrame:
            Held.clear();
            Bind(nullptr, Index, false);
            break;
        case ECmd::InitTarget:
        case ECmd::ResizeTarget:
            Sizes[C.Handle] = {C.I[0], C.I[1]};
            break;
        case ECmd::SetTarget:
            if (!bBoundKnown || C.Handle != Bound)
                Bind(C.Handle, Index, true);
            break;
        case ECmd::SetViewport:
            VX = C.I[0];
            VY = C.I[1];
            VW = C.I[2];
            VH = C.I[3];
            break;
        case ECmd::Clear:
        {
            const FClearRect R{C.I[1] != 0, C.I[2] != 0, FullRect()};
            if (!Bound && !bScreenDrawn)
                Held.push_back(R);
            else if (R.Depth || R.Stencil || C.I[0])
                UseClear(Activity(), R);
            break;
        }
        case ECmd::Draw:
        case ECmd::DrawHw:
        case ECmd::DrawHwStreams:
        {
            const DrawState& D = C.Type == ECmd::Draw ? *static_cast<const DrawState*>(C.Extra)
                : C.Type == ECmd::DrawHw ? static_cast<const FHwArgs*>(C.Extra)->State.Base
                                         : static_cast<const FHwStreamArgs*>(C.Extra)->State.Base;
            FScene& S = Activity();
            if (!Bound && !bScreenDrawn)
            {
                for (const FClearRect& R : Held)
                    UseClear(S, R);
                Held.clear();
                bScreenDrawn = true;
            }
            UseDraw(S, D);
            break;
        }
        case ECmd::DestroyTarget:
            // a destroyed bound target sends drawing to the screen without a recorded bind
            if (C.Handle == Bound)
                return;
            break;
        case ECmd::EndFrame:
            // the screen's held clears are made here, in a scene of their own after a bind: vitaGL keeps both there
            Held.clear();
            Open = -1;
            bBoundKnown = false;
            break;
        default: break;
        }
    }

    // stores: a later scene on the target that uses the buffer without clearing all of it first
    const auto NeedsKept = [&](size_t i, bool bDepth)
    {
        const FScene& S = Scenes[i];
        const FUse& U = bDepth ? S.Depth : S.Stencil;
        if (!U.Written)
            return false;
        for (size_t j = i + 1; j < Scenes.size(); j++)
        {
            const FUse& V = bDepth ? Scenes[j].Depth : Scenes[j].Stencil;
            if (Scenes[j].Target == S.Target && V.Used)
                return !V.ClearFirst;
        }
        if (!bWholeFrame)
            return true;
        for (size_t j = 0; j <= i; j++)
        {
            const FUse& V = bDepth ? Scenes[j].Depth : Scenes[j].Stencil;
            if (Scenes[j].Target == S.Target && V.Used)
                return !V.ClearFirst;
        }
        return true;
    };
    for (size_t i = 0; i < Scenes.size(); i++)
    {
        FScene& S = Scenes[i];
        const bool bStore = NeedsKept(i, true) || NeedsKept(i, false);
        const bool bDepthMade = S.Depth.Used && S.Depth.ClearFirst;
        const bool bStencilMade = S.Stencil.Used && S.Stencil.ClearFirst;
        // what is stored is the scene's whole depth and stencil: a part it neither loads nor clears would be stored blank
        const bool bLoad = (S.Depth.Used && !S.Depth.ClearFirst) || (S.Stencil.Used && !S.Stencil.ClearFirst)
            || (bStore && !(bDepthMade && bStencilMade));
        S.Mode = (bLoad ? 1 : 0) | (bStore ? 2 : 0);
        // one bind can begin only one scene; a bind that begins a second (the first ended by a later bind of its own
        // target without a draw) keeps the default
        if (S.BindCmd == ~0u)
            continue;
        if (GDepthMode[S.BindCmd] == -1)
            GDepthMode[S.BindCmd] = static_cast<int8_t>(S.Mode);
        else
            GDepthMode[S.BindCmd] = 3;
    }
}

// the handles whose gl objects exist (render thread). a destroy of one not in it (never made, or destroyed already)
// is logged and skipped: a second glDelete of a reused name frees another object's memory twice inside vitaGL
std::unordered_set<void*> GLive;
unsigned GBadDestroys = 0;

bool TakeLive(void* Handle, const char* What)
{
    if (GLive.erase(Handle))
        return true;
    if (GBadDestroys++ < 20)
        VitaLog("ERROR: VitaGfx: destroy of a %s %p that does not exist (never made or destroyed before), skipped", What, Handle);
    return false;
}

// the overlay generated frames replay (render thread): the commands after the shown frame's SceneDone, in the batch the
// render thread holds for them, and the textures, buffers and targets they use. destroying any of those ends it.
int GHeld = -1;
std::vector<unsigned> GHeldCmds;
std::unordered_set<const void*> GHeldRefs;
bool GHeldOk = false;
// set by the game thread when it needs the held batch to record into
bool GReleaseHeld = false; // under GLock
unsigned GHeldDropped = 0;

void DropHeldUse(const void* Handle)
{
    if (GHeldOk && GHeldRefs.count(Handle))
    {
        GHeldOk = false;
        GHeldDropped++;
    }
}

// the depth mode of the command RunCmd runs (Replay sets it from GDepthMode; -1 elsewhere)
int GCmdDepthMode = -1;

void RunCmd(const FCmd& C)
{
    switch (C.Type)
    {
    case ECmd::Run: C.Fn(C.Extra); break;
    case ECmd::BeginFrame: vgl::BeginFrame(GCmdDepthMode); break;
    case ECmd::SetViewport: vgl::SetViewport(C.I[0], C.I[1], C.I[2], C.I[3]); break;
    case ECmd::Clear: vgl::Clear(C.I[0], C.F[0], C.F[1], C.F[2], C.F[3], C.I[1], C.F[4], C.I[2], static_cast<unsigned>(C.I[3])); break;
    case ECmd::InitTexture: GLive.insert(C.Handle); vgl::InitTexture(C.Handle); break;
    case ECmd::Upload: vgl::UploadTexture(C.Handle, C.I[0], C.I[1], C.I[2], C.Data, C.I[3]); break;
    case ECmd::UploadCube: vgl::UploadCubeFace(C.Handle, C.I[0], C.I[1], C.Data, C.I[3]); break;
    case ECmd::DestroyTexture:
        DropHeldUse(C.Handle);
        if (TakeLive(C.Handle, "texture"))
            vgl::DestroyTexture(C.Handle);
        break;
    case ECmd::InitBuffer: GLive.insert(C.Handle); vgl::InitBuffer(C.Handle, C.Data); break;
    case ECmd::InitNarrow: vgl::InitNarrow(C.Handle, static_cast<const uint16_t*>(C.Data), C.I[0]); break;
    case ECmd::DestroyBuffer:
        DropHeldUse(C.Handle);
        if (TakeLive(C.Handle, "buffer"))
            vgl::DestroyBuffer(C.Handle);
        break;
    case ECmd::InitTarget: GLive.insert(C.Handle); vgl::InitRenderTarget(C.Handle, C.I[0], C.I[1]); break;
    case ECmd::ResizeTarget: DropHeldUse(C.Handle); vgl::ResizeRenderTarget(C.Handle, C.I[0], C.I[1]); break;
    case ECmd::DestroyTarget:
        DropHeldUse(C.Handle);
        DropHeldUse(vgl::RenderTargetColor(C.Handle));
        if (TakeLive(C.Handle, "render target"))
            vgl::DestroyRenderTarget(C.Handle);
        break;
    case ECmd::SetTarget: vgl::SetRenderTarget(C.Handle, GCmdDepthMode); break;
    case ECmd::Draw: vgl::Draw(*static_cast<const DrawState*>(C.Extra), *static_cast<const Geometry*>(C.Data)); break;
    case ECmd::DrawHw:
    {
        const FHwArgs& A = *static_cast<const FHwArgs*>(C.Extra);
        vgl::DrawHw(A.State, A.Primitive, A.Inputs, A.VertexCount, A.InputsPerVertex, A.Indices, A.IndexCount, A.KeptInputs, A.KeptIndices16);
        break;
    }
    case ECmd::DrawHwStreams:
    {
        const FHwStreamArgs& A = *static_cast<const FHwStreamArgs*>(C.Extra);
        vgl::DrawHwStreams(A.State, A.Primitive, A.Streams, A.NumStreams, A.Inputs, A.NumInputs, A.FirstVertex, A.VertexCount, A.Indices,
            A.IndexCount, A.KeptIndices16);
        break;
    }
    case ECmd::EndFrame: vgl::EndFrame(C.Flag); break;
    case ECmd::OverlayBegin: vgl::OverlayBegin(C.Flag); break;
    case ECmd::SceneDone: break;
    }
}

// the overlay from GOrder[Pos + 1] to the frame's end, when every command in it can run again in a generated frame:
// no function calls or new frames, no per frame memory (it is reused before the next frame ends). the objects its draws
// use are collected, so their destruction can end the replays.
bool CollectOverlay(const FBatch& B, size_t Pos, std::vector<unsigned>& Cmds, std::unordered_set<const void*>& Refs)
{
    Cmds.clear();
    Refs.clear();
    for (size_t q = Pos + 1; q < GOrder.size(); q++)
    {
        const unsigned Index = GOrder[q];
        const FCmd& C = B.Cmds[Index];
        switch (C.Type)
        {
        case ECmd::EndFrame: return true;
        case ECmd::Run:
        case ECmd::BeginFrame:
        case ECmd::SceneDone:
        case ECmd::OverlayBegin:
            return false;
        case ECmd::SetTarget:
            if (C.Handle)
            {
                Refs.insert(C.Handle);
                Refs.insert(vgl::RenderTargetColor(C.Handle));
            }
            break;
        case ECmd::Draw:
        {
            const Geometry& G = *static_cast<const Geometry*>(C.Data);
            for (int i = 0; i < G.NumStreams; i++)
            {
                if (G.Streams[i].FrameData)
                    return false;
                if (G.Streams[i].Buffer)
                    Refs.insert(G.Streams[i].Buffer);
            }
            if (G.IndexBuffer)
                Refs.insert(G.IndexBuffer);
            break;
        }
        case ECmd::DrawHw:
        {
            const FHwArgs& A = *static_cast<const FHwArgs*>(C.Extra);
            if (A.KeptInputs)
                Refs.insert(A.KeptInputs);
            if (A.KeptIndices16)
                Refs.insert(A.KeptIndices16);
            break;
        }
        case ECmd::DrawHwStreams:
        {
            const FHwStreamArgs& A = *static_cast<const FHwStreamArgs*>(C.Extra);
            for (int i = 0; i < A.NumStreams; i++)
            {
                if (A.Streams[i].FrameData)
                    return false;
                if (A.Streams[i].Buffer)
                    Refs.insert(A.Streams[i].Buffer);
            }
            if (A.KeptIndices16)
                Refs.insert(A.KeptIndices16);
            break;
        }
        default: break;
        }
        ForCmdTextures(C, [&](void* T) { Refs.insert(T); });
        Cmds.push_back(Index);
    }
    // the frame's end is in a later batch
    return false;
}

// a generated frame: the shown capture warped to the camera of now, with the held overlay replayed over it. objects
// were made and filled when the overlay first ran, so only its drawing runs again.
void GenerateFrame()
{
    if (GHeld < 0 || !GHeldOk)
        return;
    {
        std::lock_guard<std::mutex> Lock(GLock);
        if (GReleaseHeld)
            return;
    }
    const unsigned long long Start = sceKernelGetProcessTimeWide();
    if (!vgl::BeginGenFrame())
        return;
    const FBatch& B = GBatches[GHeld];
    for (unsigned Index : GHeldCmds)
    {
        const FCmd& C = B.Cmds[Index];
        switch (C.Type)
        {
        case ECmd::InitTexture:
        case ECmd::Upload:
        case ECmd::UploadCube:
        case ECmd::DestroyTexture:
        case ECmd::InitBuffer:
        case ECmd::InitNarrow:
        case ECmd::DestroyBuffer:
        case ECmd::InitTarget:
        case ECmd::ResizeTarget:
        case ECmd::DestroyTarget:
            break;
        default: RunCmd(C); break;
        }
    }
    vgl::EndGenFrame(Start);
}

// the held batch goes back to the game thread
void ReleaseHeld()
{
    if (GHeld < 0)
        return;
    FBatch& B = GBatches[GHeld];
    B.Cmds.clear();
    B.Arena.Reset();
    GHeld = -1;
    GHeldOk = false;
    {
        std::lock_guard<std::mutex> Lock(GLock);
        B.State = Free;
        GReleaseHeld = false;
    }
    GToGame.notify_all();
}

// the batch being replayed holds a shown frame's overlay
bool GNewOverlay = false;
std::vector<unsigned> GNewCmds;
std::unordered_set<const void*> GNewRefs;

void Replay(FBatch& B)
{
    VitaLogMovedScenes(PlanOrder(B));
    // a frame's batch starts with its moved scenes or its BeginFrame
    for (const FCmd& C : B.Cmds)
        if (C.Type == ECmd::BeginFrame)
        {
            vgl::StartTimedFrame();
            break;
        }
    PlanDepthModes(B);
    GNewOverlay = false;
    // between a SceneDone and its frame's end the real frame's overlay is on the screen: nothing is generated there
    bool InOverlay = false;
    for (size_t Pos = 0; Pos < GOrder.size(); Pos++)
    {
        const FCmd& C = B.Cmds[GOrder[Pos]];
        if (!InOverlay && (Pos & 15) == 0 && vgl::GenDue(sceKernelGetProcessTimeWide()))
            GenerateFrame();
        if (C.Type == ECmd::SceneDone)
        {
            const float* Matrices = static_cast<const float*>(C.Data);
            const unsigned long long Recorded = static_cast<unsigned>(C.I[0]) | static_cast<unsigned long long>(static_cast<unsigned>(C.I[1])) << 32;
            if (vgl::SceneDone(Matrices, Recorded))
                GNewOverlay = CollectOverlay(B, Pos, GNewCmds, GNewRefs);
            InOverlay = true;
            continue;
        }
        if (C.Type == ECmd::EndFrame)
            InOverlay = false;
        GCmdDepthMode = GDepthMode[GOrder[Pos]];
        RunCmd(C);
        GCmdDepthMode = -1;
    }
}

// held while the render thread builds a program ahead, and by the game thread when it uses vitaGL itself
std::mutex GPrebuildLock;
// the last batch replayed ended a frame, so no gpu scene is open
bool GAtFrameEnd = false;
// for the 10 s line
unsigned long long GNextGenLine = 0;

void* RenderThread(void*)
{
    sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), SCE_KERNEL_CPU_MASK_USER_1);
    PortProfileThread(PT_Render);
    VitaRegisterThread("render");
    for (;;)
    {
        int Index = -1;
        bool Release = false, Generate = false;
        {
            std::unique_lock<std::mutex> Lock(GLock);
            const auto Ready = [] { return GBatches[GReplayNext].State == Queued; };
            const auto Wake = [&] { return Ready() || GReleaseHeld; };
            if (!Wake() && GAtFrameEnd && vgl::PrebuildPending())
            {
                Index = -1;
                Generate = GHeld >= 0 && GHeldOk && vgl::GenDue(sceKernelGetProcessTimeWide());
            }
            else
            {
                // with nothing to replay a generated frame is drawn when one is due
                const unsigned long long DueAt = GHeld >= 0 && GHeldOk ? vgl::GenDueAt() : 0;
                if (DueAt && !Wake())
                {
                    const unsigned long long Now = sceKernelGetProcessTimeWide();
                    if (DueAt > Now)
                        GToRender.wait_for(Lock, std::chrono::microseconds(DueAt - Now), Wake);
                    Generate = !Wake();
                }
                else
                    GToRender.wait(Lock, Wake);
                if (GReleaseHeld)
                    Release = true;
                else if (Ready())
                {
                    Index = GReplayNext;
                    GReplayNext = (GReplayNext + 1) % BatchCount;
                    GBatches[Index].State = Replaying;
                }
            }
        }
        if (Release)
        {
            ReleaseHeld();
            continue;
        }
        if (Generate)
        {
            if (vgl::GenDue(sceKernelGetProcessTimeWide()))
                GenerateFrame();
            continue;
        }
        if (Index < 0)
        {
            std::lock_guard<std::mutex> Guard(GPrebuildLock);
            vgl::PrebuildOne();
            continue;
        }
        FBatch& B = GBatches[Index];
        // the jobs this batch's draws read, which the game thread no longer waits for
        if (GWorker)
        {
            std::unique_lock<std::mutex> Lock(GJobLock);
            if (static_cast<int>(B.JobsNeeded - GJobsDone) > 0)
            {
                FPortZone Zone(PZ_JobWait);
                GRenderWaiting = true;
                GJobFinished.wait(Lock, [&] { return static_cast<int>(B.JobsNeeded - GJobsDone) <= 0; });
                GRenderWaiting = false;
            }
        }
        const unsigned long long Start = sceKernelGetProcessTimeWide();
        {
            FPortZone Zone(PZ_Replay);
            Replay(B);
        }
        GAtFrameEnd = !B.Cmds.empty() && B.Cmds.back().Type == ECmd::EndFrame;
        VitaLogRender(sceKernelGetProcessTimeWide() - Start);
        // a batch with a shown frame's whole overlay is held for generated frames in place of the last
        if (GNewOverlay)
        {
            ReleaseHeld();
            GHeld = Index;
            GHeldCmds.swap(GNewCmds);
            GHeldRefs.swap(GNewRefs);
            GHeldOk = true;
            GNewOverlay = false;
            std::lock_guard<std::mutex> Lock(GLock);
            B.State = Held;
        }
        else
        {
            // a shown frame without an overlay to replay ends the generated frames of the last
            if (GAtFrameEnd)
                ReleaseHeld();
            B.Cmds.clear();
            B.Arena.Reset();
            std::lock_guard<std::mutex> Lock(GLock);
            B.State = Free;
        }
        GToGame.notify_all();
        const unsigned long long Now = sceKernelGetProcessTimeWide();
        if (Now > GNextGenLine)
        {
            if (GNextGenLine && (GHeldDropped || GBadDestroys))
                VitaLog("VitaGfx: in the last 10 s, %u held overlays ended by a destroyed object; %u bad destroys since boot", GHeldDropped, GBadDestroys);
            GHeldDropped = 0;
            GNextGenLine = Now + 10000000ull;
        }
    }
    return nullptr;
}

FBatch& Rec()
{
    return GBatches[GRecording];
}

void WaitAllJobs()
{
    if (!GWorker)
        return;
    std::unique_lock<std::mutex> Lock(GJobLock);
    if (GJobsDone == GJobsQueued)
        return;
    FPortZone Zone(PZ_JobWait);
    GGameWaiting = true;
    GJobFinished.wait(Lock, [] { return GJobsDone == GJobsQueued; });
    GGameWaiting = false;
}

// hands the recorded batch to the render thread, then waits for the other batch to be free to record into
void Submit()
{
    FBatch& B = Rec();
    if (B.Cmds.empty())
        return;
    // the batch's draws may read what the jobs write: the render thread waits for them, so the game thread goes on
    if (!GThreaded)
    {
        WaitAllJobs();
        FPortZone Zone(PZ_Replay);
        Replay(B);
        B.Cmds.clear();
        B.Arena.Reset();
        return;
    }
    if (GWorker)
    {
        std::lock_guard<std::mutex> Lock(GJobLock);
        B.JobsNeeded = GJobsQueued;
    }
    {
        std::lock_guard<std::mutex> Lock(GLock);
        B.State = Queued;
    }
    GToRender.notify_one();
    FPortZone Zone(PZ_RenderWait);
    const int NextIndex = (GRecording + 1) % BatchCount;
    FBatch& Next = GBatches[NextIndex];
    // as with two batches, the game records ahead only while the batch before this one is drawn, not queued behind it
    FBatch& Before = GBatches[(GRecording + BatchCount - 1) % BatchCount];
    {
        std::unique_lock<std::mutex> Lock(GLock);
        // the batch held for generated frames is asked back
        while (Next.State != Free || Before.State == Queued || Before.State == Replaying)
        {
            if (Next.State == Held && !GReleaseHeld)
            {
                GReleaseHeld = true;
                GToRender.notify_one();
            }
            GToGame.wait(Lock);
        }
    }
    GRecording = NextIndex;
}

// everything recorded so far is drawn and the render thread is idle
void Drain()
{
    Submit();
    FPortZone Zone(PZ_RenderWait);
    std::unique_lock<std::mutex> Lock(GLock);
    for (;;)
    {
        bool AllFree = true;
        for (const FBatch& B : GBatches)
        {
            if (B.State == Held && !GReleaseHeld)
            {
                GReleaseHeld = true;
                GToRender.notify_one();
            }
            AllFree = AllFree && B.State == Free;
        }
        if (AllFree)
            break;
        GToGame.wait(Lock);
    }
}

// held from a frame's SceneDone to its EndFrame, so generated frames find the whole overlay in one batch
bool GHoldFlush = false;

void FlushIfLarge()
{
    if (!GHoldFlush && Rec().Arena.Total > FlushBytes)
        Submit();
}

// a hardware draw's state without the vertex constants its program never reads: most read a handful of the 96
void CopyHwState(HwDrawState& Out, const HwDrawState& In)
{
    const int Count = vgl::HwConstCount(In.Program);
    const size_t Head = offsetof(HwDrawState, VertexConstants) + static_cast<size_t>(Count) * 4 * sizeof(float);
    const size_t Tail = offsetof(HwDrawState, PixelConstants);
    memcpy(&Out, &In, Head);
    memcpy(reinterpret_cast<char*>(&Out) + Tail, reinterpret_cast<const char*>(&In) + Tail, sizeof(HwDrawState) - Tail);
}

void CountDraw()
{
    GDraws++;
    if (!GFirstDraw)
        GFirstDraw = sceKernelGetProcessTimeWide();
}

struct FOpenArgs
{
    int Width, Height;
};

}

void port::gfx::Open(int width, int height)
{
    if (GStarted)
        return;
    GStarted = true;
    for (FBatch& B : GBatches)
        B.Cmds.reserve(4096);
    if (FILE* Off = fopen("ux0:data/deltasquad/norenderthread", "rb"))
    {
        fclose(Off);
        GThreaded = false;
        VitaLog("VitaGfx: no render thread, calls replay on the game thread");
    }
    pthread_attr_t Attr;
    pthread_attr_init(&Attr);
    // the shader compiler runs on this thread for the fixed function programs
    pthread_attr_setstacksize(&Attr, 8 * 1024 * 1024);
    pthread_t Thread;
    if (GThreaded && pthread_create(&Thread, &Attr, RenderThread, nullptr) != 0)
    {
        VitaLog("ERROR: VitaGfx: could not start the render thread");
        GThreaded = false;
    }
    pthread_attr_t WorkerAttr;
    pthread_attr_init(&WorkerAttr);
    pthread_attr_setstacksize(&WorkerAttr, 256 * 1024);
    pthread_t Worker;
    GWorker = GThreaded && pthread_create(&Worker, &WorkerAttr, WorkerThread, nullptr) == 0;
    FOpenArgs Args{width, height};
    FCmd& C = Rec().Add(ECmd::Run);
    C.Fn = [](void* P) { vgl::Open(static_cast<FOpenArgs*>(P)->Width, static_cast<FOpenArgs*>(P)->Height); };
    C.Extra = &Args;
    Drain();
}

void port::gfx::Resize(int width, int height) {}
void port::gfx::SetFullscreen(bool fullscreen) {}
bool port::gfx::IsFullscreen() { return true; }
void port::gfx::SetVSync(bool vsync) { vgl::SetVSync(vsync); }
bool port::gfx::FrameInterpolationAvailable() { return true; }
void port::gfx::SetFrameInterpolation(bool on) { vgl::SetFrameInterpolation(on); }

void port::gfx::MarkSceneDone(const float worldToCamera[16], const float cameraToScreen[16])
{
    FBatch& B = Rec();
    float* Matrices = static_cast<float*>(B.Arena.Alloc(32 * sizeof(float)));
    memcpy(Matrices, worldToCamera, 16 * sizeof(float));
    memcpy(Matrices + 16, cameraToScreen, 16 * sizeof(float));
    const unsigned long long Now = sceKernelGetProcessTimeWide();
    FCmd& C = B.Add(ECmd::SceneDone);
    C.Data = Matrices;
    C.I[0] = static_cast<int>(static_cast<unsigned>(Now));
    C.I[1] = static_cast<int>(static_cast<unsigned>(Now >> 32));
    vgl::PublishCamera(worldToCamera, cameraToScreen, Now);
    GHoldFlush = true;
}

void port::gfx::MarkOverlayBegin(bool depthCleared)
{
    Rec().Add(ECmd::OverlayBegin).Flag = depthCleared;
}

void port::gfx::ReleaseFreed()
{
    FCmd& C = Rec().Add(ECmd::Run);
    C.Fn = [](void*) { vgl::ReleaseFreed(); };
}

void port::gfx::BeginFrame()
{
    GFrameStart = sceKernelGetProcessTimeWide();
    GFirstDraw = 0;
    GDraws = 0;
    Rec().Add(ECmd::BeginFrame);
}

void port::gfx::SetViewport(int x, int y, int width, int height)
{
    FCmd& C = Rec().Add(ECmd::SetViewport);
    C.I[0] = x;
    C.I[1] = y;
    C.I[2] = width;
    C.I[3] = height;
}

void port::gfx::Clear(bool color, float r, float g, float b, float a, bool depth, float z, bool stencil, unsigned stencilValue)
{
    FCmd& C = Rec().Add(ECmd::Clear);
    C.I[0] = color;
    C.I[1] = depth;
    C.I[2] = stencil;
    C.I[3] = static_cast<int>(stencilValue);
    C.F[0] = r;
    C.F[1] = g;
    C.F[2] = b;
    C.F[3] = a;
    C.F[4] = z;
}

void* port::gfx::CreateTexture(Format format, int width, int height, int mips)
{
    void* T = vgl::NewTexture(format, mips, false);
    Rec().Add(ECmd::InitTexture).Handle = T;
    return T;
}

void port::gfx::UploadTexture(void* texture, int mip, int width, int height, const void* data, int bytesPerRow)
{
    FBatch& B = Rec();
    FCmd& C = B.Add(ECmd::Upload);
    C.Handle = texture;
    C.I[0] = mip;
    C.I[1] = width;
    C.I[2] = height;
    C.I[3] = bytesPerRow;
    C.Data = B.Copy(data, vgl::UploadBytes(texture, width, height, bytesPerRow));
    FlushIfLarge();
}

void port::gfx::DestroyTexture(void* texture)
{
    if (texture)
        Rec().Add(ECmd::DestroyTexture).Handle = texture;
}

void* port::gfx::CreateBuffer(const void* data, int bytes)
{
    void* Buffer = vgl::NewBuffer(bytes);
    FBatch& B = Rec();
    FCmd& C = B.Add(ECmd::InitBuffer);
    C.Handle = Buffer;
    C.Data = B.Copy(data, bytes);
    FlushIfLarge();
    return Buffer;
}

void port::gfx::DestroyBuffer(void* buffer)
{
    if (buffer)
        Rec().Add(ECmd::DestroyBuffer).Handle = buffer;
}

void* port::gfx::CreateHwProgram(const char* vertexText, const char* pixelText, const char* macros, unsigned cubeStages, unsigned colorInputs)
{
    // rare, and its answer is needed now: built here while the render thread waits, and not building ahead
    Drain();
    std::lock_guard<std::mutex> Guard(GPrebuildLock);
    return vgl::CreateHwProgram(vertexText, pixelText, macros, cubeStages, colorInputs);
}

int port::gfx::HwProgramInputCount(void* program)
{
    return vgl::HwProgramInputCount(program);
}

void port::gfx::DrawHw(const HwDrawState& state, Prim prim, const float* inputs, int vertexCount, int inputsPerVertex, const uint32_t* indices, int indexCount,
    void* keptInputs, void* keptIndices16)
{
    if (vertexCount <= 0 || !state.Program)
        return;
    FPortZone Zone(PZ_Record);
    CountDraw();
    FBatch& B = Rec();
    FHwArgs* A = B.New<FHwArgs>();
    CopyHwState(A->State, state);
    A->Primitive = prim;
    A->VertexCount = vertexCount;
    A->InputsPerVertex = inputsPerVertex;
    A->IndexCount = indexCount;
    A->KeptInputs = keptInputs;
    A->KeptIndices16 = keptIndices16;
    // the backend reads the rows unless it draws the kept copy, and the indices unless it has the kept 16 bit ones
    const bool UsesKept = keptInputs && vgl::HwRowWidth(state.Program, inputsPerVertex) == inputsPerVertex;
    A->Inputs = UsesKept ? nullptr : static_cast<const float*>(B.Copy(inputs, static_cast<size_t>(vertexCount) * inputsPerVertex * 16));
    A->Indices = keptIndices16 ? nullptr : static_cast<const uint32_t*>(B.Copy(indices, static_cast<size_t>(indexCount) * 4));
    B.Add(ECmd::DrawHw).Extra = A;
    FlushIfLarge();
}

bool port::gfx::SupportsHwStreams()
{
    return true;
}

void port::gfx::DrawHwStreams(const HwDrawState& state, Prim prim, const Stream* streams, int numStreams, const HwInput* inputs, int numInputs,
    int firstVertex, int vertexCount, const uint32_t* indices, int indexCount, void* keptIndices16)
{
    if (vertexCount <= 0 || !state.Program)
        return;
    FPortZone Zone(PZ_Record);
    CountDraw();
    FBatch& B = Rec();
    FHwStreamArgs* A = B.New<FHwStreamArgs>();
    CopyHwState(A->State, state);
    A->Primitive = prim;
    A->NumStreams = numStreams < MaxStreams ? numStreams : MaxStreams;
    for (int i = 0; i < A->NumStreams; i++)
    {
        A->Streams[i] = streams[i];
        Stream& S = A->Streams[i];
        if (!S.Buffer && S.Data && S.Stride > 0 && !S.FrameData)
        {
            // only this draw's vertices are copied; the pointer is moved back so firstVertex still finds them
            const size_t Skip = static_cast<size_t>(firstVertex) * S.Stride;
            const uint8_t* Copied = static_cast<const uint8_t*>(B.Copy(static_cast<const uint8_t*>(S.Data) + Skip, static_cast<size_t>(vertexCount) * S.Stride));
            S.Data = reinterpret_cast<const void*>(reinterpret_cast<uintptr_t>(Copied) - Skip);
        }
    }
    A->Inputs = static_cast<const HwInput*>(B.Copy(inputs, sizeof(HwInput) * numInputs));
    A->NumInputs = numInputs;
    A->FirstVertex = firstVertex;
    A->VertexCount = vertexCount;
    A->Indices = keptIndices16 ? nullptr : static_cast<const uint32_t*>(B.Copy(indices, static_cast<size_t>(indexCount) * 4));
    A->IndexCount = indexCount;
    A->KeptIndices16 = keptIndices16;
    B.Add(ECmd::DrawHwStreams).Extra = A;
    FlushIfLarge();
}

void* port::gfx::CreateCubeTexture(Format format, int size)
{
    void* T = vgl::NewTexture(format, 1, true);
    Rec().Add(ECmd::InitTexture).Handle = T;
    return T;
}

void port::gfx::UploadCubeFace(void* texture, int face, int size, const void* data, int bytesPerRow)
{
    FBatch& B = Rec();
    FCmd& C = B.Add(ECmd::UploadCube);
    C.Handle = texture;
    C.I[0] = face;
    C.I[1] = size;
    C.I[3] = bytesPerRow;
    C.Data = B.Copy(data, vgl::UploadBytes(texture, size, size, bytesPerRow));
    FlushIfLarge();
}

void* port::gfx::CreateRenderTarget(int width, int height)
{
    void* T = vgl::NewRenderTarget();
    FCmd& C = Rec().Add(ECmd::InitTarget);
    C.Handle = T;
    C.I[0] = width;
    C.I[1] = height;
    return T;
}

void port::gfx::ResizeRenderTarget(void* target, int width, int height)
{
    FCmd& C = Rec().Add(ECmd::ResizeTarget);
    C.Handle = target;
    C.I[0] = width;
    C.I[1] = height;
}

void port::gfx::DestroyRenderTarget(void* target)
{
    if (target)
        Rec().Add(ECmd::DestroyTarget).Handle = target;
}

void port::gfx::SetRenderTarget(void* target)
{
    Rec().Add(ECmd::SetTarget).Handle = target;
}

void* port::gfx::RenderTargetColor(void* target)
{
    return vgl::RenderTargetColor(target);
}

void port::gfx::Draw(const DrawState& state, const Geometry& geometry)
{
    const int Count = geometry.IndexData ? geometry.IndexCount : geometry.VertexCount;
    if (Count <= 0)
        return;
    FPortZone Zone(PZ_Record);
    CountDraw();
    FBatch& B = Rec();
    // a kept 32 bit index buffer gets its 16 bit twin from its first draw when every index fits, read here while the
    // engine's copy is surely alive
    if (geometry.IndexData && geometry.IndexBuffer && !geometry.BaseVertex && geometry.IndexSize == 4 && vgl::TakeNarrowCheck(geometry.IndexBuffer))
    {
        const uint32_t* Base = static_cast<const uint32_t*>(geometry.IndexData) - geometry.FirstIndex;
        const int Total = vgl::BufferBytes(geometry.IndexBuffer) / 4;
        uint16_t* Narrow = static_cast<uint16_t*>(B.Arena.Alloc(static_cast<size_t>(Total) * 2));
        uint32_t Highest = 0;
        for (int i = 0; i < Total; i++)
        {
            uint32_t Value;
            memcpy(&Value, Base + i, 4);
            Highest = Value > Highest ? Value : Highest;
            Narrow[i] = static_cast<uint16_t>(Value);
        }
        if (Highest < 0xffff && Total > 0)
        {
            FCmd& C = B.Add(ECmd::InitNarrow);
            C.Handle = geometry.IndexBuffer;
            C.Data = Narrow;
            C.I[0] = Total;
        }
    }
    // the unused lights at the end are left out
    const size_t StateBytes = DrawStateBytes(state);
    DrawState* S = static_cast<DrawState*>(B.Arena.Alloc(StateBytes));
    memcpy(S, &state, StateBytes);
    Geometry* G = B.New<Geometry>();
    memcpy(G, &geometry, sizeof(geometry));
    for (int i = 0; i < G->NumStreams && i < MaxStreams; i++)
    {
        Stream& From = G->Streams[i];
        if (!From.Buffer && From.Data && From.Bytes > 0 && !From.FrameData)
            From.Data = B.Copy(From.Data, From.Bytes);
    }
    // the backend reads the list itself unless it draws a kept buffer
    if (G->IndexData && (!G->IndexBuffer || G->BaseVertex))
        G->IndexData = B.Copy(G->IndexData, static_cast<size_t>(Count) * G->IndexSize);
    FCmd& C = B.Add(ECmd::Draw);
    C.Extra = S;
    C.Data = G;
    FlushIfLarge();
}

// occlusion queries make the cpu wait on the gpu and are not emulated by vita3k, so nothing is counted and everything
// is seen; the engine draws what its own visibility leaves
void port::gfx::BeginQuery(int slot) {}
void port::gfx::EndQuery() {}

bool port::gfx::QueryResult(int slot, unsigned& samples)
{
    samples = 0xffffffu;
    return true;
}

void port::gfx::EndFrame(bool show)
{
    Rec().Add(ECmd::EndFrame).Flag = show;
    GHoldFlush = false;
    // port: every 300 frames, what a frame records for the render thread
    {
        static unsigned long long Bytes = 0, Cmds = 0;
        static unsigned Frames = 0;
        Bytes += Rec().Arena.Total;
        Cmds += Rec().Cmds.size();
        if (++Frames == 300)
        {
            VitaLog("recorded per frame: %.0f KB, %.0f commands", Bytes / 1024.0 / Frames, Cmds / static_cast<double>(Frames));
            Bytes = Cmds = 0;
            Frames = 0;
        }
    }
    const unsigned long long End = sceKernelGetProcessTimeWide();
    Submit();
    const unsigned long long Submitted = sceKernelGetProcessTimeWide();
    if (show)
    {
        // input lag: the next frame starts only once every shown frame but this one is on screen, so one frame is in
        // flight behind the game instead of the render thread's and vitaGL's queues. the timeout covers a missed flip.
        FPortZone Zone(PZ_RenderWait);
        unsigned Presented, Displayed;
        VitaLogFrameCounts(Presented, Displayed);
        const unsigned Target = Presented; // this frame is counted by VitaLogFrame below
        for (int i = 0; i < 400 && Displayed < Target; i++)
        {
            sceKernelDelayThread(250);
            VitaLogFrameCounts(Presented, Displayed);
        }
    }
    const unsigned long long Waited = sceKernelGetProcessTimeWide() - End;
    if (show)
    {
        // only the wait for the display says the gpu is behind; a wait for the render thread is cpu time
        vgl::UpdateDynamicScale(Waited - (Submitted - End));
        // the part spent waiting for the render thread to free a batch, and the part waiting for the display
        VitaLogWaitSplit(Submitted - End, Waited - (Submitted - End));
    }
    // the frame before this one is drawn now (Submit waited for its batch), so its frame memory is free
    GFrameArena = 1 - GFrameArena;
    GFrameArenas[GFrameArena].Reset();
    if (show)
    {
        const unsigned long long First = GFirstDraw ? GFirstDraw : End;
        VitaLogFrame(GFrameStart && First > GFrameStart ? First - GFrameStart : 0, End - First, Waited, GDraws);
    }
}

void* port::gfx::FrameAlloc(int bytes)
{
    // without the render thread the batch replays at its end, before the next frame resets this
    return GFrameArenas[GFrameArena].Alloc(static_cast<size_t>(bytes));
}

void port::gfx::RunJob(void (*fn)(void*), void* arg)
{
    if (!GWorker)
    {
        fn(arg);
        return;
    }
    bool Wake = false;
    {
        std::lock_guard<std::mutex> Lock(GJobLock);
        if (GJobsQueued - GJobsDone < MaxJobs)
        {
            GJobs[GJobsQueued % MaxJobs] = FJob{fn, arg};
            GJobsQueued++;
            fn = nullptr;
            Wake = GWorkerAsleep;
        }
    }
    if (fn)
        fn(arg);
    else if (Wake)
        GJobWake.notify_one();
}

void port::gfx::WaitJobs()
{
    WaitAllJobs();
}
