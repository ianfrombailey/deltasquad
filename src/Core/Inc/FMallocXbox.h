#pragma once

#include "CoreTypes.h"
#include "UnStats.h"

class FOutputDevice;

// nine counters that both allocators report through GetStats, summed across the allocator chain
struct FMallocStats
{
    INT Allocations;
    INT Used;
    INT Reserved;
    INT FreeBlocks;
    INT Fragmentation;
    INT FreeBytes;
    INT Reallocations;
    INT ReallocatedBytes;
    INT Unknown20;
};

// the xbox allocator interface, slots in xbox order
class FMalloc
{
public:
    INT Watermark = 0;

    virtual void Init() {}                                                        // 0x00
    virtual void* Malloc(DWORD Size) = 0;                                         // 0x04
    virtual void* Realloc(void* Ptr, DWORD Size, DWORD Slack) = 0;                // 0x08
    virtual void Free(void* Ptr) = 0;                                             // 0x0c
    virtual DWORD GetAllocationSize(void* Ptr) = 0;                               // 0x10
    virtual void TrackMemory(UBOOL bTrack) {}                                     // 0x14
    virtual void Compact() {}                                                     // 0x18
    virtual void DumpAllocs() {}                                                  // 0x1c
    virtual void DumpAllocsBySize(INT Granularity) {}                             // 0x20
    virtual void StartAllocProfile(INT Granularity) {}                            // 0x24
    virtual void DumpAllocProfile() {}                                            // 0x28
    virtual void DumpFreeList() {}                                                // 0x2c
    virtual void HeapCheck() {}                                                   // 0x30
    virtual void SetWatermark(INT Value) { Watermark = Value; }                   // 0x34, 0x0003af11
    virtual void IncrementWatermark() { Watermark++; }                            // 0x38, 0x0003af1b
    virtual void DecrementWatermark() { Watermark--; }                            // 0x3c, 0x0003af1f
    virtual void SetAuxMalloc(FMalloc* InAux) {}                                  // 0x40
    virtual void LockMem(void* Ptr, DWORD Size, UBOOL bLock) {}                   // 0x44
    virtual void GetStats(FMallocStats& Stats) = 0;                               // 0x48
    virtual INT GetUsedBytes() = 0;                                               // 0x4c
    virtual void Tick() {}                                                        // 0x50
};

extern FMalloc* GMalloc;
extern FMalloc* GMallocXBC;

// a size histogram kept as a sorted list inside a fixed array of records
template <INT MaxRecords>
struct TAllocProfile
{
    struct FRecord
    {
        INT Size;
        INT Allocations;
        INT Current;
        INT Peak;
        FRecord* Next;
    };

    FRecord  Records[MaxRecords];
    FRecord* Head;
    INT      Count;
    INT      PoolRequired;
    INT      PoolAlloced;
    INT      PageRequired;
    INT      PageAlloced;
    INT      Allocations;
    INT      Current;
    INT      Granularity;
    BYTE     bByAllocated;
    BYTE     bByAllocated2;

    explicit TAllocProfile(INT InGranularity);
    void Reset();
    void Add(INT Requested, INT Allocated, INT InCount);
    void Remove(INT Requested, INT Allocated);
    void Dump(UBOOL bFull);
};

// power-of-two-free fixed size pages for allocations of 256 bytes or less, reserved as one 64 MB range
struct FFixedPoolAlloc
{
    BYTE* Base;
    INT   UsedBytes;
    INT   PageCount;
    BYTE  PageUsed[0x4000];
    void* FreeLists[0x40];

    FFixedPoolAlloc();
    void* Malloc(INT Size, DWORD& OutSize);
    BYTE* AllocPage(_WORD ElementSize);
    void  Claim(void* Element);
    DWORD Free(void* Element);
    void  FreePage(_WORD* Footer);
    void  GetStats(FMallocStats& Stats) const;
    void  Dump(TAllocProfile<5000>& Profile, INT& Overhead);
};

// general purpose xbox allocator: fixed pools first, then the system heap
class FMallocXB : public FMalloc
{
public:
    FFixedPoolAlloc        Fixed;              // +0x0c
    INT                    bInitialized;       // +0x4118
    void*                  Heap;               // +0x411c
    FMallocStats           HeapStats;          // +0x4120
    INT                    Extra[3];           // +0x4144
    FMalloc*               Aux;                // +0x4150
    TAllocProfile<0x10000>* Profile;           // +0x4154
    FStatRecord            SystemStat;         // +0x4158
    FStatRecord            HeapStat;           // +0x4180

    FMallocXB();
    virtual ~FMallocXB();

    void Init() override;
    void* Malloc(DWORD Size) override;
    void* Realloc(void* Ptr, DWORD Size, DWORD Slack) override;
    void Free(void* Ptr) override;
    DWORD GetAllocationSize(void* Ptr) override;
    void DumpAllocs() override;
    void DumpAllocsBySize(INT Granularity) override;
    void StartAllocProfile(INT Granularity) override;
    void DumpAllocProfile() override;
    void SetAuxMalloc(FMalloc* InAux) override;
    void GetStats(FMallocStats& Stats) override;
    INT GetUsedBytes() override;
};

// contiguous physical memory for GPU resources, served from 64 KB or larger protected pools
class FMallocXBContiguous : public FMalloc
{
public:
    struct FPool
    {
        BYTE* Ptr;
        DWORD Size;
        DWORD UsedBytes;
        _WORD BlockCount;
        SWORD FirstOffset;
    };

    struct FBlock
    {
        _WORD   Size;
        _WORD   Requested;          // 0xffff when the block is free
        DWORD   PoolId;
        FBlock* Next;
        FBlock** PrevLink;
    };

    FPool*  PoolTables[0x100];      // +0x0c
    FBlock* FreeLists[0x800];       // +0x40c
    DWORD   FreeBits[0x40];         // +0x240c
    INT     bInitialized;           // +0x250c
    INT     PhysicalUsed;           // +0x2510
    INT     Unknown2514;
    INT     Unknown2518;
    INT     Unknown251c;
    TAllocProfile<5000>* Profile;   // +0x2520
    FStatRecord SystemStat;         // +0x2524
    FStatRecord HeapStat;

    FMallocXBContiguous();
    virtual ~FMallocXBContiguous();

    void Init() override;
    void* Malloc(DWORD Size) override;
    void* Realloc(void* Ptr, DWORD Size, DWORD Slack) override;
    void Free(void* Ptr) override;
    DWORD GetAllocationSize(void* Ptr) override;
    void Compact() override;
    void StartAllocProfile(INT Granularity) override;
    void DumpAllocProfile() override;
    void LockMem(void* Ptr, DWORD Size, UBOOL bLock) override;
    void GetStats(FMallocStats& Stats) override;
    INT GetUsedBytes() override;

private:
    FPool* PoolOf(DWORD PoolId) { return &PoolTables[PoolId >> 8][PoolId & 0xff]; }
    FPool* AllocPoolTable();
    FBlock* FindFreeBlock(DWORD Size);
    void Split(FBlock* Block, _WORD Requested, DWORD Size, INT Align);
    void Unlink(FBlock* Block);
    void Link(FBlock* Block);
};
