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
    // the shader compiler's notes on unused variables come for nearly every program and say nothing about a fault
    if (strstr(Text, "is unreferenced"))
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

void VitaLogFrame()
{
    if (GFrames.fetch_add(1) == 0)
        VitaLog("first frame presented");
}

void VitaLogHeartbeat()
{
    static unsigned LastFrames = 0;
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
    snprintf(Text, sizeof(Text), "heartbeat: %u frames total, %.1f fps, heap %u KB used of %u KB, last log line %llu s ago",
        Frames, Seconds > 0 ? (Frames - LastFrames) / Seconds : 0.0, static_cast<unsigned>(Info.uordblks / 1024),
        static_cast<unsigned>(Info.arena / 1024), Last ? (Now - Last) / 1000000 : 0);
    LastFrames = Frames;
    LastTime = Now;
    Write(Text, true);
}
