// port: the sampling profiler behind PortProfile.h
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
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
    "player input", "reflex goals", "focus rotation",
    "audio update", "audio ambients", "audio sources", "audio platform",
    "line bsp", "line terrain", "line octree", "line static mesh", "line mesh", "line model", "line cylinder",
    "point checks", "name lookups", "find object", "load object", "pose", "light update", "spawn actor", "destroy actor", "audio music", "audio listener", "audio priority", "audio play", "script natives", "actor lights", "actor projectors", "deco layers", "projected shadows", "child scenes", "pose channels", "pose bones", "kea setup", "kea factor", "kea lcp", "kea forces", "skel frame", "skel lighting", "skel streams", "skel material", "set index buffer", "index gather", "index range", "index convert", "vk ring", "vk setup", "vk copy", "vk build", "vk record"};
static_assert(sizeof(GZoneNames) / sizeof(GZoneNames[0]) == PZ_Count, "a zone without a name");

// deep enough for script calling script through natives
constexpr int MaxDepth = 64;
const char* const GThreadNames[PT_Count] = {"Profile", "Render profile", "Worker profile"};

struct FStack
{
    std::atomic<int> Depth{0};
    std::atomic<unsigned char> Zones[MaxDepth];
    std::atomic<int> TagA[MaxDepth];
    std::atomic<int> TagB[MaxDepth];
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

// the game thread's samples by tagged zone: inclusive counts go to the innermost zone of each kind, self counts to the
// top zone when it is tagged
struct FTagEntry
{
    int Zone = -1, A = 0, B = 0;
    unsigned Inclusive = 0, Self = 0;
};
constexpr int TagSlots = 4096;
struct FTagTable
{
    FTagEntry Entries[TagSlots];
    unsigned Samples = 0;
    int Used = 0;
    // in place: the table is too big for a temporary on the sampler's stack
    void Reset()
    {
        for (FTagEntry& E : Entries)
            E = FTagEntry();
        Samples = 0;
        Used = 0;
    }
    void Add(int Zone, int A, int B, bool Self)
    {
        if (Used >= TagSlots * 3 / 4)
            return;
        unsigned Hash = (static_cast<unsigned>(A) * 2654435761u) ^ (static_cast<unsigned>(B) * 40503u) ^ (static_cast<unsigned>(Zone) << 24);
        for (int Probe = 0; Probe < TagSlots; Probe++)
        {
            FTagEntry& E = Entries[(Hash + Probe) & (TagSlots - 1)];
            if (E.Zone == -1)
            {
                E.Zone = Zone;
                E.A = A;
                E.B = B;
                Used++;
            }
            if (E.Zone == Zone && E.A == A && E.B == B)
            {
                (Self ? E.Self : E.Inclusive)++;
                return;
            }
        }
    }
};
FTagTable GTagWork, GTagDone;
bool GTagNew = false;

void SampleTags(const FStack& Stack)
{
    const int Depth = std::min(Stack.Depth.load(std::memory_order_relaxed), MaxDepth);
    GTagWork.Samples++;
    bool Seen[PZ_Count] = {};
    // an untagged top zone is also counted under the innermost tag below it, as kind PZ_Count + its zone
    const unsigned char TopZone = Depth > 0 ? Stack.Zones[Depth - 1].load(std::memory_order_relaxed) : 0;
    if (Depth > 0 && TopZone < PZ_Count && !Stack.TagA[Depth - 1].load(std::memory_order_relaxed) && !Stack.TagB[Depth - 1].load(std::memory_order_relaxed))
    {
        for (int i = Depth - 2; i >= 0; i--)
        {
            const int A = Stack.TagA[i].load(std::memory_order_relaxed), B = Stack.TagB[i].load(std::memory_order_relaxed);
            if (A || B)
            {
                GTagWork.Add(PZ_Count + TopZone, A, B, true);
                break;
            }
        }
    }
    for (int i = Depth - 1; i >= 0; i--)
    {
        const unsigned char Zone = Stack.Zones[i].load(std::memory_order_relaxed);
        if (Zone >= PZ_Count || Seen[Zone])
            continue;
        const int A = Stack.TagA[i].load(std::memory_order_relaxed), B = Stack.TagB[i].load(std::memory_order_relaxed);
        if (!A && !B)
            continue;
        Seen[Zone] = true;
        GTagWork.Add(Zone, A, B, false);
        if (i == Depth - 1)
            GTagWork.Add(Zone, A, B, true);
    }
}

// frame spikes. the game thread says when a frame starts and how long the last one took; the sampler keeps the zone counts of the
// frame in progress and, when a long one ends, files a description of it
constexpr int MaxFrameTags = 128;
struct FFrameTag
{
    int Zone, A, B;
    unsigned Self;
};
struct FSpikeZone
{
    int Zone;
    unsigned Self, Inclusive;
};
struct FSpike
{
    int Frame = 0;
    double Ms = 0, Average = 0;
    unsigned Flushes = 0, RingFlushes = 0, FlushMicros = 0, Outside = 0, Samples = 0;
    FSpikeZone Zones[6];
    int NumZones = 0;
    FFrameTag Tags[4];
    int NumTags = 0;
};
std::atomic<int> GFrameSeq{0};
std::atomic<double> GFrameMs{0};
std::mutex GSpikeLock;
std::vector<FSpike> GSpikes;
int GSpikesFiled = 0;

struct FFrameCounts
{
    unsigned Inclusive[PZ_Count] = {}, Self[PZ_Count] = {};
    unsigned Samples = 0, Outside = 0;
    FFrameTag Tags[MaxFrameTags];
    int NumTags = 0;
    void Clear()
    {
        memset(Inclusive, 0, sizeof(Inclusive));
        memset(Self, 0, sizeof(Self));
        Samples = Outside = 0;
        NumTags = 0;
    }
};
FFrameCounts GFrame;

void SampleFrame(const FStack& Stack)
{
    const int Depth = std::min(Stack.Depth.load(std::memory_order_relaxed), MaxDepth);
    GFrame.Samples++;
    if (Depth <= 0)
    {
        GFrame.Outside++;
        return;
    }
    bool Counted[PZ_Count] = {};
    for (int i = 0; i < Depth; i++)
    {
        const unsigned char Zone = Stack.Zones[i].load(std::memory_order_relaxed);
        if (Zone < PZ_Count && !Counted[Zone])
        {
            Counted[Zone] = true;
            GFrame.Inclusive[Zone]++;
        }
    }
    const unsigned char Top = Stack.Zones[Depth - 1].load(std::memory_order_relaxed);
    if (Top >= PZ_Count)
        return;
    GFrame.Self[Top]++;
    // whose it was: the innermost tagged zone at or below the top one
    for (int i = Depth - 1; i >= 0; i--)
    {
        const int A = Stack.TagA[i].load(std::memory_order_relaxed), B = Stack.TagB[i].load(std::memory_order_relaxed);
        if (!A && !B)
            continue;
        for (int n = 0; n < GFrame.NumTags; n++)
        {
            FFrameTag& T = GFrame.Tags[n];
            if (T.Zone == Top && T.A == A && T.B == B)
            {
                T.Self++;
                return;
            }
        }
        if (GFrame.NumTags < MaxFrameTags)
            GFrame.Tags[GFrame.NumTags++] = {Top, A, B, 1};
        return;
    }
}

// a frame has ended: if it was a spike, file it. the average is of the frames that were not
void EndFrame(int Seq, double Ms)
{
    static double Average = 0;
    static int Seen = 0;
    const bool Spike = Seen > 120 && Ms > Average * 2.5 && Ms > Average + 4.0;
    if (!Spike)
    {
        Average = Seen ? Average * 0.98 + Ms * 0.02 : Ms;
        Seen++;
    }
    static unsigned LastFlushes = 0, LastRing = 0, LastMicros = 0;
    const unsigned Flushes = GPortFlushCount.load(std::memory_order_relaxed), Ring = GPortRingFlushCount.load(std::memory_order_relaxed),
                   Micros = GPortFlushMicros.load(std::memory_order_relaxed);
    if (Spike && GSpikesFiled < 2000)
    {
        FSpike S;
        S.Frame = Seq;
        S.Ms = Ms;
        S.Average = Average;
        S.Flushes = Flushes - LastFlushes;
        S.RingFlushes = Ring - LastRing;
        S.FlushMicros = Micros - LastMicros;
        S.Outside = GFrame.Outside;
        S.Samples = GFrame.Samples;
        int Order[PZ_Count];
        for (int i = 0; i < PZ_Count; i++)
            Order[i] = i;
        std::sort(Order, Order + PZ_Count, [&](int A, int B) { return GFrame.Self[A] > GFrame.Self[B]; });
        for (int i = 0; i < 6 && GFrame.Self[Order[i]]; i++)
            S.Zones[S.NumZones++] = {Order[i], GFrame.Self[Order[i]], GFrame.Inclusive[Order[i]]};
        std::sort(GFrame.Tags, GFrame.Tags + GFrame.NumTags, [](const FFrameTag& A, const FFrameTag& B) { return A.Self > B.Self; });
        for (int i = 0; i < 4 && i < GFrame.NumTags; i++)
            S.Tags[S.NumTags++] = GFrame.Tags[i];
        std::lock_guard<std::mutex> Guard(GSpikeLock);
        GSpikes.push_back(S);
        GSpikesFiled++;
    }
    LastFlushes = Flushes;
    LastRing = Ring;
    LastMicros = Micros;
    GFrame.Clear();
}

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
    if (GPortProfileThreadHook)
        GPortProfileThreadHook();
    FCounts Counts[PT_Count];
    auto Since = std::chrono::steady_clock::now();
    auto TagSince = Since;
    for (;;)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        for (int t = 0; t < PT_Count; t++)
            Sample(GStacks[t], Counts[t]);
        SampleTags(GStacks[PT_Game]);
        {
            static int LastSeq = 0;
            const int Seq = GFrameSeq.load(std::memory_order_acquire);
            if (Seq != LastSeq)
            {
                EndFrame(Seq, GFrameMs.load(std::memory_order_relaxed));
                LastSeq = Seq;
            }
            SampleFrame(GStacks[PT_Game]);
        }
        const auto Now = std::chrono::steady_clock::now();
        if (std::chrono::duration<double>(Now - TagSince).count() >= 30.0)
        {
            {
                std::lock_guard<std::mutex> Guard(GReportLock);
                GTagDone = GTagWork;
                GTagNew = true;
            }
            GTagWork.Reset();
            TagSince = Now;
        }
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

void (*GPortProfileThreadHook)() = nullptr;

int PortProfileLevel()
{
    static const int Level = [] {
        const char* Text = getenv("DELTASQUAD_PROFILE");
        if (!Text || !Text[0] || Text[0] == '0')
            return 0;
        return strcmp(Text, "spikes") == 0 ? 1 : 2;
    }();
    return Level;
}

FILE* PortProfileOpen(const char* Mode, bool Spikes)
{
    const int Level = PortProfileLevel();
    return Level >= 2 || (Level == 1 && Spikes) ? fopen("profile.log", Mode) : nullptr;
}

void PortZoneEnterTagged(EPortZone Zone, int TagA, int TagB)
{
    if (!GStarted.load(std::memory_order_relaxed) && PortProfileLevel() > 0 && !GStarted.exchange(true))
        std::thread(Sampler).detach();
    FStack& Stack = Mine();
    const int Depth = Stack.Depth.load(std::memory_order_relaxed);
    if (Depth < MaxDepth)
    {
        Stack.TagA[Depth].store(TagA, std::memory_order_relaxed);
        Stack.TagB[Depth].store(TagB, std::memory_order_relaxed);
        Stack.Zones[Depth].store(static_cast<unsigned char>(Zone), std::memory_order_relaxed);
    }
    Stack.Depth.store(Depth + 1, std::memory_order_relaxed);
}

void PortZoneEnter(EPortZone Zone)
{
    PortZoneEnterTagged(Zone, 0, 0);
}

void PortZoneLeave()
{
    FStack& Stack = Mine();
    const int Depth = Stack.Depth.load(std::memory_order_relaxed);
    if (Depth > 0)
        Stack.Depth.store(Depth - 1, std::memory_order_relaxed);
}

bool PortProfileTagReport(char* Out, int OutSize, const char* (*Namer)(int))
{
    static FTagTable Table;
    {
        std::lock_guard<std::mutex> Guard(GReportLock);
        if (!GTagNew)
            return false;
        GTagNew = false;
        Table = GTagDone;
    }
    // one line per zone kind, its tags by inclusive share of the game thread, self share in brackets
    int Length = 0;
    Out[0] = 0;
    for (int Zone = 0; Zone < PZ_Count * 2 && Length < OutSize - 256; Zone++)
    {
        int Order[64];
        int Count = 0;
        unsigned ZoneTotal = 0;
        for (int i = 0; i < TagSlots; i++)
        {
            const FTagEntry& E = Table.Entries[i];
            if (E.Zone != Zone)
                continue;
            const unsigned Value = Zone < PZ_Count ? E.Inclusive : E.Self;
            ZoneTotal += Value;
            // keep the 15 largest by insertion
            int At = Count < 15 ? Count++ : 15;
            if (At == 15 && Value <= (Zone < PZ_Count ? Table.Entries[Order[14]].Inclusive : Table.Entries[Order[14]].Self))
                continue;
            if (At == 15)
                At = 14;
            while (At > 0 && (Zone < PZ_Count ? Table.Entries[Order[At - 1]].Inclusive : Table.Entries[Order[At - 1]].Self) < Value)
            {
                Order[At] = Order[At - 1];
                At--;
            }
            Order[At] = i;
        }
        if (!Count || !Table.Samples)
            continue;
        // a large zone under thousands of owners is cut to its biggest; small kinds are left out
        if (ZoneTotal * 200 < Table.Samples)
            continue;
        if (Zone < PZ_Count)
            Length += snprintf(Out + Length, OutSize - Length, "%stime by %s in 30 s (%% of game thread, self in brackets): all %.1f;", Length ? "\n" : "",
                GZoneNames[Zone], ZoneTotal * 100.0 / Table.Samples);
        else
            Length += snprintf(Out + Length, OutSize - Length, "%stime in %s by the innermost tagged zone in 30 s (%% of game thread): all %.1f;", Length ? "\n" : "",
                GZoneNames[Zone - PZ_Count], ZoneTotal * 100.0 / Table.Samples);
        for (int n = 0; n < Count && Length < OutSize - 128; n++)
        {
            const FTagEntry& E = Table.Entries[Order[n]];
            const char* A = E.A ? Namer(E.A) : "";
            const char* B = E.B ? Namer(E.B) : "";
            if (Zone < PZ_Count)
                Length += snprintf(Out + Length, OutSize - Length, " %s%s%s %.2f (%.2f),", A, *A && *B ? "." : "", B,
                    E.Inclusive * 100.0 / Table.Samples, E.Self * 100.0 / Table.Samples);
            else
                Length += snprintf(Out + Length, OutSize - Length, " %s%s%s %.2f,", A, *A && *B ? "." : "", B, E.Self * 100.0 / Table.Samples);
        }
    }
    return Length > 0;
}

std::atomic<unsigned> GPortFlushCount{0}, GPortRingFlushCount{0}, GPortFlushMicros{0};

void PortProfileFrameStart()
{
    static auto Last = std::chrono::steady_clock::now();
    static bool First = true;
    const auto Now = std::chrono::steady_clock::now();
    if (!First)
        GFrameMs.store(std::chrono::duration<double, std::milli>(Now - Last).count(), std::memory_order_relaxed);
    First = false;
    Last = Now;
    GFrameSeq.fetch_add(1, std::memory_order_release);
}

bool PortProfileSpikeReport(char* Out, int OutSize, const char* (*Namer)(int))
{
    std::vector<FSpike> Spikes;
    {
        std::lock_guard<std::mutex> Guard(GSpikeLock);
        if (GSpikes.empty())
            return false;
        Spikes.swap(GSpikes);
    }
    int Length = 0;
    Out[0] = 0;
    for (const FSpike& S : Spikes)
    {
        if (Length > OutSize - 700)
            break;
        Length += snprintf(Out + Length, OutSize - Length, "%sspike: frame %d took %.1f ms (usual %.1f); card waits %u (ring full %u, %.1f ms); outside zones %u of %u ms; self ms by zone (whole):",
            Length ? "\n" : "", S.Frame, S.Ms, S.Average, S.Flushes, S.RingFlushes, S.FlushMicros / 1000.0, S.Outside, S.Samples);
        for (int i = 0; i < S.NumZones; i++)
            Length += snprintf(Out + Length, OutSize - Length, " %s %u (%u),", GZoneNames[S.Zones[i].Zone], S.Zones[i].Self, S.Zones[i].Inclusive);
        Length += snprintf(Out + Length, OutSize - Length, " by owner:");
        for (int i = 0; i < S.NumTags; i++)
        {
            const FFrameTag& T = S.Tags[i];
            const char* A = T.A ? Namer(T.A) : "";
            const char* B = T.B ? Namer(T.B) : "";
            Length += snprintf(Out + Length, OutSize - Length, " %s%s%s in %s %u,", A, *A && *B ? "." : "", B, GZoneNames[T.Zone], T.Self);
        }
    }
    return Length > 0;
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
