// port: a small pool of worker threads for loops whose iterations do not depend on each other (skinning a mesh's vertices,
// building the rows a draw reads). header only. PortParallelFor runs Fn(Arg, i) for i in [0, Count) on the calling thread and the
// workers, and returns when all are done. a loop too small to be worth waking the workers is run by the caller alone.
#pragma once
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>
#include <cstdlib>

class FPortPool
{
public:
    static FPortPool& Get()
    {
        // never destroyed: the workers wait on its members until the process ends
        static FPortPool* Pool = new FPortPool;
        return *Pool;
    }
    int Workers() const { return static_cast<int>(Threads.size()); }

    void For(int Count, void (*Fn)(void*, int), void* Arg)
    {
        if (Count <= 0)
            return;
        if (Threads.empty() || Count == 1)
        {
            for (int i = 0; i < Count; i++)
                Fn(Arg, i);
            return;
        }
        // one loop at a time; a loop started from inside another runs on its own thread
        std::unique_lock<std::mutex> Whole(Serial, std::try_to_lock);
        if (!Whole.owns_lock())
        {
            for (int i = 0; i < Count; i++)
                Fn(Arg, i);
            return;
        }
        {
            std::lock_guard<std::mutex> Guard(Lock);
            TaskFn = Fn;
            TaskArg = Arg;
            TaskCount = Count;
            Next.store(0);
            Busy = static_cast<int>(Threads.size());
            Generation++;
        }
        Wake.notify_all();
        Run();
        std::unique_lock<std::mutex> Wait(Lock);
        Finished.wait(Wait, [this] { return Busy == 0; });
    }

private:
    FPortPool()
    {
        // PORT_THREADS=n picks the number of workers (0 for none); by default one less than the cores, at most 7
        int Wanted = static_cast<int>(std::thread::hardware_concurrency()) - 1;
        if (Wanted > 7)
            Wanted = 7;
        if (const char* Text = getenv("DELTASQUAD_THREADS"))
            Wanted = atoi(Text);
        for (int i = 0; i < Wanted; i++)
            Threads.emplace_back([this] { Work(); });
    }
    ~FPortPool()
    {
        // the process is ending; the workers are left to it
        for (std::thread& Thread : Threads)
            Thread.detach();
    }
    void Run()
    {
        for (;;)
        {
            const int i = Next.fetch_add(1);
            if (i >= TaskCount)
                break;
            TaskFn(TaskArg, i);
        }
    }
    void Work()
    {
        unsigned Seen = 0;
        for (;;)
        {
            {
                std::unique_lock<std::mutex> Guard(Lock);
                Wake.wait(Guard, [&] { return Generation != Seen; });
                Seen = Generation;
            }
            Run();
            {
                std::lock_guard<std::mutex> Guard(Lock);
                Busy--;
            }
            Finished.notify_all();
        }
    }

    std::vector<std::thread> Threads;
    std::mutex Serial, Lock;
    std::condition_variable Wake, Finished;
    void (*TaskFn)(void*, int) = nullptr;
    void* TaskArg = nullptr;
    int TaskCount = 0;
    std::atomic<int> Next{0};
    int Busy = 0;
    unsigned Generation = 0;
};

inline void PortParallelFor(int Count, void (*Fn)(void*, int), void* Arg)
{
    FPortPool::Get().For(Count, Fn, Arg);
}

// copies Bytes from Src to Dst, split in pieces over the workers when it is big. meant for the copies into upload memory
// (write combined, one core does not fill the bus alone). below Threshold it is one memcpy. the ranges must not overlap.
// DELTASQUAD_COPY_THREADS=0 keeps every copy on the calling thread, to compare. big copies are timed, and every 20000 of them
// a line goes to profile.log: how many, how big, how fast, and whether they were split.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstddef>
struct FPortCopy
{
    unsigned char* Dst;
    const unsigned char* Src;
    size_t Bytes;
    size_t Piece;
};
inline void PortCopyPiece(void* Arg, int Index)
{
    const FPortCopy& Job = *static_cast<const FPortCopy*>(Arg);
    const size_t Start = static_cast<size_t>(Index) * Job.Piece;
    const size_t Left = Job.Bytes - Start;
    memcpy(Job.Dst + Start, Job.Src + Start, Left < Job.Piece ? Left : Job.Piece);
}
struct FPortCopyStats
{
    std::atomic<uint64_t> Calls{0}, Bytes{0}, Nanos{0};
    std::atomic<uint64_t> Pieces{0};
};
inline void PortParallelCopy(void* Dst, const void* Src, size_t Bytes)
{
    const size_t Threshold = 1u << 20, Piece = 256u << 10;
    if (Bytes < Threshold)
    {
        memcpy(Dst, Src, Bytes);
        return;
    }
    static const bool Split = [] {
        const char* Text = getenv("DELTASQUAD_COPY_THREADS");
        return !(Text && atoi(Text) == 0) && FPortPool::Get().Workers() > 0;
    }();
    static FPortCopyStats Stats;
    const auto Begin = std::chrono::steady_clock::now();
    int Count = 1;
    if (Split)
    {
        FPortCopy Job = { static_cast<unsigned char*>(Dst), static_cast<const unsigned char*>(Src), Bytes, Piece };
        Count = static_cast<int>((Bytes + Piece - 1) / Piece);
        FPortPool::Get().For(Count, PortCopyPiece, &Job);
    }
    else
        memcpy(Dst, Src, Bytes);
    const uint64_t Nanos = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - Begin).count());
    Stats.Bytes += Bytes;
    Stats.Nanos += Nanos;
    Stats.Pieces += static_cast<uint64_t>(Count);
    const uint64_t Calls = ++Stats.Calls;
    if (Calls % 20000 == 0)
    {
        const double Mb = static_cast<double>(Stats.Bytes.load()) / 1048576.0;
        const double Sec = static_cast<double>(Stats.Nanos.load()) / 1e9;
        if (FILE* Log = fopen("profile.log", "a"))
        {
            fprintf(Log, "note: backend copies (%s, %d workers): %llu copies of 1 MB or more, %.1f MB each, %.2f GB/s, %.3f ms each, %.1f pieces each\n",
                Split ? "split" : "one thread", FPortPool::Get().Workers(), static_cast<unsigned long long>(Calls), Mb / static_cast<double>(Calls),
                Mb / 1024.0 / (Sec > 0 ? Sec : 1e-9), Sec * 1000.0 / static_cast<double>(Calls),
                static_cast<double>(Stats.Pieces.load()) / static_cast<double>(Calls));
            fclose(Log);
        }
    }
}
