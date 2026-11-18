// port: the sampling profiler behind PortProfile.h
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <pthread.h>
#include <cstdint>
#include "PortProfile.h"

namespace {

const char* const GZoneNames[PZ_Count] = {
    "none", "engine tick", "level tick", "karma", "karma trilists", "karma contacts", "karma world step", "audio", "client tick", "draw", "player view", "level", "gather lights",
    "bsp walk", "bsp draw", "terrain", "actors", "static mesh actors", "skeletal actors", "emitters", "actor lighting",
    "translucent", "shadow bitmaps", "helmet", "ui", "frame effects", "present", "set streams", "skinning", "particle vertices",
    "other dynamic vertices", "push passes", "fixed submit", "draw state", "vertex work", "hw submit", "hw inputs",
    "hw draw", "canvas", "textures", "backend draw", "gl program", "gl state", "gl uniforms", "gl textures",
    "gl vertices", "gl draw", "movie", "actor tick", "physics", "move actor", "line checks", "script events", "animation",
    "controller tick", "emitter tick", "level hash", "level time", "level actors", "level net", "level cleanup",
    "render wait", "record", "replay", "job", "job wait",
    "state code", "tick special", "attachments", "timers", "fill matrix", "fill cubes",
    "encroach", "move hash", "move touch", "point region",
    "bot decide", "bot state", "bot combat", "bot gestures",
    "player input", "reflex goals", "focus rotation"};

constexpr int MaxDepth = 32;
const char* const GThreadNames[PT_Count] = {"Profile", "Render profile", "Worker profile"};

struct FStack
{
    std::atomic<int> Depth{0};
    std::atomic<unsigned char> Zones[MaxDepth];
};
FStack GStacks[PT_Count];
std::atomic<bool> GStarted{false};

// a number for the calling thread from one register read: thread_local here was a library call and an atomic
// exchange per zone, which cost more than the small zones measured
inline uintptr_t ThreadKey()
{
#if defined(__arm__)
    uintptr_t Key;
    asm volatile("mrc p15, 0, %0, c13, c0, 3" : "=r"(Key));
    return Key;
#else
    return reinterpret_cast<uintptr_t>(pthread_self());
#endif
}
// the named threads other than the game thread, whose zones go to their own stacks
std::atomic<uintptr_t> GKeys[PT_Count];

inline FStack& Mine()
{
    const uintptr_t Key = ThreadKey();
    for (int t = PT_Game + 1; t < PT_Count; t++)
    {
        if (GKeys[t].load(std::memory_order_relaxed) == Key)
            return GStacks[t];
    }
    return GStacks[PT_Game];
}

std::mutex GReportLock;
std::string GReport;
bool GReportNew = false;

struct FCounts
{
    unsigned Inclusive[PZ_Count] = {}, Self[PZ_Count] = {};
    unsigned Samples = 0, Outside = 0;
    bool Used = false; // a stack that has never entered a zone has no line
};

void Sample(const FStack& Stack, FCounts& C)
{
    const int Depth = std::min(Stack.Depth.load(std::memory_order_relaxed), MaxDepth);
    C.Samples++;
    if (Depth <= 0)
    {
        C.Outside++;
        return;
    }
    C.Used = true;
    bool Counted[PZ_Count] = {};
    for (int i = 0; i < Depth; i++)
    {
        const unsigned char Zone = Stack.Zones[i].load(std::memory_order_relaxed);
        if (Zone < PZ_Count && !Counted[Zone])
        {
            Counted[Zone] = true;
            C.Inclusive[Zone]++;
        }
    }
    const unsigned char Top = Stack.Zones[Depth - 1].load(std::memory_order_relaxed);
    if (Top < PZ_Count)
        C.Self[Top]++;
}

// zones by their share of the thread's time, the largest first: whole share, then the share not in a zone inside them
std::string Line(const char* Name, double Span, const FCounts& C)
{
    int Order[PZ_Count];
    for (int i = 0; i < PZ_Count; i++)
        Order[i] = i;
    std::sort(Order, Order + PZ_Count, [&](int A, int B) { return C.Inclusive[A] > C.Inclusive[B]; });
    char Text[2048];
    int Length = snprintf(Text, sizeof(Text), "%s %.1f s, %u samples, %.1f%% outside zones; zone total%% (self%%):", Name, Span, C.Samples,
        C.Samples ? C.Outside * 100.0 / C.Samples : 0.0);
    for (int i = 0; i < PZ_Count && Length < static_cast<int>(sizeof(Text)) - 64; i++)
    {
        const int Zone = Order[i];
        if (Zone == PZ_None || !C.Samples || C.Inclusive[Zone] * 200 < C.Samples)
            continue;
        Length += snprintf(Text + Length, sizeof(Text) - Length, " %s %.1f (%.1f),", GZoneNames[Zone], C.Inclusive[Zone] * 100.0 / C.Samples,
            C.Self[Zone] * 100.0 / C.Samples);
    }
    return Text;
}

void Sampler()
{
    FCounts Counts[PT_Count];
    auto Since = std::chrono::steady_clock::now();
    for (;;)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        for (int t = 0; t < PT_Count; t++)
            Sample(GStacks[t], Counts[t]);
        const auto Now = std::chrono::steady_clock::now();
        const double Span = std::chrono::duration<double>(Now - Since).count();
        if (Span < 5.0)
            continue;
        std::string Text;
        for (int t = 0; t < PT_Count; t++)
        {
            if (!Counts[t].Used)
                continue;
            if (!Text.empty())
                Text += "\n";
            Text += Line(GThreadNames[t], Span, Counts[t]);
            Counts[t] = FCounts();
        }
        {
            std::lock_guard<std::mutex> Guard(GReportLock);
            GReport = Text;
            GReportNew = true;
        }
        Since = Now;
    }
}

}

void PortProfileThread(EPortProfileThread Thread)
{
    if (Thread != PT_Game)
        GKeys[Thread].store(ThreadKey(), std::memory_order_relaxed);
}

void PortZoneEnter(EPortZone Zone)
{
    if (!GStarted.load(std::memory_order_relaxed) && !GStarted.exchange(true))
        std::thread(Sampler).detach();
    FStack& Stack = Mine();
    const int Depth = Stack.Depth.load(std::memory_order_relaxed);
    if (Depth < MaxDepth)
        Stack.Zones[Depth].store(static_cast<unsigned char>(Zone), std::memory_order_relaxed);
    Stack.Depth.store(Depth + 1, std::memory_order_relaxed);
}

void PortZoneLeave()
{
    FStack& Stack = Mine();
    const int Depth = Stack.Depth.load(std::memory_order_relaxed);
    if (Depth > 0)
        Stack.Depth.store(Depth - 1, std::memory_order_relaxed);
}

bool PortProfileReport(char* Out, int OutSize)
{
    std::lock_guard<std::mutex> Guard(GReportLock);
    if (!GReportNew)
        return false;
    GReportNew = false;
    snprintf(Out, OutSize, "%s", GReport.c_str());
    return true;
}
