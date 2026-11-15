// the vita's log file. every line goes straight to the card, so a crash or hang loses nothing written before it.
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <atomic>
#include <malloc.h>
#include <mutex>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>
#include "VitaLog.h"

namespace {

const char* const LogPath = "ux0:data/deltasquad/log.txt";
const char* const PreviousPath = "ux0:data/deltasquad/log_prev.txt";

std::mutex GLock;
SceUID GFile = -1;
bool GOpened = false;
std::atomic<unsigned> GFrames{0};
std::atomic<unsigned> GDisplayed{0};
std::atomic<unsigned> GWideDraws{0};
// sums since the last heartbeat, from the game thread
std::atomic<unsigned long long> GBeforeUs{0}, GSceneUs{0}, GDrawUs{0}, GSwapUs{0}, GFrameUs{0}, GCompileUs{0};
std::atomic<unsigned> GDraws{0}, GCompiles{0}, GSlowFrames{0};
unsigned long long GLastFrame = 0;
std::atomic<unsigned long long> GStageSum[6];
unsigned long long GLastLine = 0; // process time of the last line that was not a heartbeat

void Write(const char* Text, bool Heartbeat = false)
{
    std::lock_guard<std::mutex> Guard(GLock);
    if (!GOpened)
    {
        GOpened = true;
        sceIoMkdir("ux0:data/deltasquad", 0777);
        sceIoRemove(PreviousPath);
        sceIoRename(LogPath, PreviousPath);
        GFile = sceIoOpen(LogPath, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    }
    const unsigned long long Micro = sceKernelGetProcessTimeWide();
    if (!Heartbeat)
        GLastLine = Micro;
    char Line[2048];
    int Length = snprintf(Line, sizeof(Line), "[%5llu.%03llu] %s", Micro / 1000000, Micro / 1000 % 1000, Text);
    if (Length < 0)
        return;
    if (Length > static_cast<int>(sizeof(Line)) - 2)
        Length = sizeof(Line) - 2;
    if (Length == 0 || Line[Length - 1] != '\n')
    {
        Line[Length++] = '\n';
        Line[Length] = 0;
    }
    sceClibPrintf("%s", Line);
    if (GFile >= 0)
        sceIoWrite(GFile, Line, Length);
}

}

void VitaLog(const char* Format, ...)
{
    char Text[1900];
    va_list Args;
    va_start(Args, Format);
    vsnprintf(Text, sizeof(Text), Format, Args);
    va_end(Args);
    Write(Text);
}

// vitaGL's own error lines (built with LOG_ERRORS), kept in the same log
extern "C" void vgl_port_log(const char* Format, ...)
{
    char Text[1900];
    va_list Args;
    va_start(Args, Format);
    vsnprintf(Text, sizeof(Text), Format, Args);
    va_end(Args);
    // the shader compiler's warnings come for nearly every program and say nothing about a fault
    if (strstr(Text, "Shader Compiler: W]"))
        return;
    char Line[1950];
    snprintf(Line, sizeof(Line), "vitaGL: %s", Text);
    Write(Line);
}

extern "C" void VitaLogLine(const char* Prefix, const char* Text)
{
    char Line[1900];
    snprintf(Line, sizeof(Line), "%s: %s", Prefix, Text);
    Write(Line);
}

void VitaLogFrame(unsigned long long BeforeUs, unsigned long long SceneUs, unsigned long long DrawUs, unsigned long long SwapUs, unsigned Draws)
{
    const unsigned long long Now = sceKernelGetProcessTimeWide();
    if (GFrames.fetch_add(1) == 0)
        VitaLog("first frame presented");
    else
    {
        const unsigned long long Frame = Now - GLastFrame;
        GFrameUs += Frame;
        if (Frame > 100000)
            GSlowFrames++;
    }
    GLastFrame = Now;
    GBeforeUs += BeforeUs;
    GSceneUs += SceneUs;
    GDrawUs += DrawUs;
    GSwapUs += SwapUs;
    GDraws += Draws;
}

void VitaLogDrawStages(const unsigned long long* StageUs)
{
    for (int i = 0; i < 6; i++)
        GStageSum[i] += StageUs[i];
}

void VitaLogCompile(unsigned long long Us)
{
    GCompiles++;
    GCompileUs += Us;
}

void VitaLogDisplayed()
{
    GDisplayed++;
}

void VitaLogWideIndexDraw()
{
    GWideDraws++;
}

void VitaLogFrameCounts(unsigned& Presented, unsigned& Displayed)
{
    Presented = GFrames.load();
    Displayed = GDisplayed.load();
}

void VitaLogHeartbeat()
{
    static unsigned LastFrames = 0;
    static unsigned FramesAtTiming = 0;
    static unsigned long long LastTime = 0;
    const unsigned long long Now = sceKernelGetProcessTimeWide();
    const unsigned Frames = GFrames.load();
    const double Seconds = LastTime ? (Now - LastTime) / 1000000.0 : Now / 1000000.0;
    const struct mallinfo Info = mallinfo();
    unsigned long long Last;
    {
        std::lock_guard<std::mutex> Guard(GLock);
        Last = GLastLine;
    }
    char Text[256];
    snprintf(Text, sizeof(Text), "heartbeat: %u frames total, %u flipped to by the display, %.1f fps, heap %u KB used of %u KB, last log line %llu s ago",
        Frames, GDisplayed.load(), Seconds > 0 ? (Frames - LastFrames) / Seconds : 0.0, static_cast<unsigned>(Info.uordblks / 1024),
        static_cast<unsigned>(Info.arena / 1024), Last ? (Now - Last) / 1000000 : 0);
    LastFrames = Frames;
    LastTime = Now;
    Write(Text, true);
    // where the frames' time went on the game thread: before the first draw (game logic), from the first draw to
    // present (the engine building the scene, with the backend's own share), and waiting on the gpu at present
    const unsigned Count = Frames - FramesAtTiming;
    FramesAtTiming = Frames;
    const unsigned long long FrameUs = GFrameUs.exchange(0), BeforeUs = GBeforeUs.exchange(0), SceneUs = GSceneUs.exchange(0);
    const unsigned long long DrawUs = GDrawUs.exchange(0), SwapUs = GSwapUs.exchange(0);
    const unsigned Draws = GDraws.exchange(0), Compiles = GCompiles.exchange(0), Slow = GSlowFrames.exchange(0);
    const unsigned long long CompileUs = GCompileUs.exchange(0);
    if (Count)
    {
        snprintf(Text, sizeof(Text), "frame time: %.1f ms average: game logic %.1f, scene %.1f (backend draws %.1f), gpu wait %.1f; "
                 "%u draws per frame (%u with 32 bit indices); %u frames over 100 ms; %u shaders built taking %.1f s",
            FrameUs / 1000.0 / Count, BeforeUs / 1000.0 / Count, SceneUs / 1000.0 / Count, DrawUs / 1000.0 / Count, SwapUs / 1000.0 / Count,
            Draws / Count, GWideDraws.exchange(0) / Count, Slow, Compiles, CompileUs / 1000000.0);
        Write(Text, true);
        unsigned long long Stages[6];
        for (int i = 0; i < 6; i++)
            Stages[i] = GStageSum[i].exchange(0);
        snprintf(Text, sizeof(Text), "backend draw stages per frame: program %.1f ms, state %.1f, uniforms %.1f, textures %.1f, vertices %.1f, "
                 "indices and draw %.1f", Stages[0] / 1000.0 / Count, Stages[1] / 1000.0 / Count, Stages[2] / 1000.0 / Count,
            Stages[3] / 1000.0 / Count, Stages[4] / 1000.0 / Count, Stages[5] / 1000.0 / Count);
        Write(Text, true);
    }
}
