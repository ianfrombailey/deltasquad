#include "Core.h"
#include "FMallocXbox.h"
#include "XboxApi.h"

#include <cmath>
#include <cstring>

// xbox only allocators. pool ids and page footers assume 32-bit addresses, so this is not usable on a 64-bit
// target without changes; nothing in the port creates these objects yet.

static void memset_zero(void* Ptr, size_t Size) { memset(Ptr, 0, Size); }

FMalloc* GMalloc = nullptr;
FMalloc* GMallocXBC = nullptr;

// profile, 0x0003c5c3 (0x10000 records) and 0x0003c607 (5000 records)
template <INT MaxRecords>
TAllocProfile<MaxRecords>::TAllocProfile(INT InGranularity)
{
    Count = MaxRecords;
    Granularity = InGranularity;
    bByAllocated = 0;
    bByAllocated2 = 0;
    Reset();
}

// 0x0003b9fc, 0x0003ba4d
template <INT MaxRecords>
void TAllocProfile<MaxRecords>::Reset()
{
    Head = nullptr;
    for (INT i = 0; i < Count; i++)
        Records[i].Next = nullptr;
    PoolAlloced = 0;
    PoolRequired = 0;
    Count = 0;
    PageAlloced = 0;
    PageRequired = 0;
    Allocations = 0;
}

// 0x0003c929, 0x0003c64b. InCount is ignored on the xbox as well.
template <INT MaxRecords>
void TAllocProfile<MaxRecords>::Add(INT Requested, INT Allocated, INT InCount)
{
    INT Key = (bByAllocated || bByAllocated2) ? Allocated : Requested;
    if (Granularity > 1)
        Key = ((Granularity - 1 + Key) / Granularity) * Granularity;
    Allocations++;
    Current++;
    if (Requested < 0x100)
    {
        PoolRequired += Key;
        PoolAlloced += Allocated;
    }
    else
    {
        PageRequired += Key;
        PageAlloced += Allocated;
    }
    auto Fill = [&](FRecord* Next)
    {
        FRecord& Record = Records[Count];
        Record.Size = Key;
        Record.Allocations = 1;
        Record.Peak = 1;
        Record.Current = 1;
        Record.Next = Next;
    };
    if (!Head)
    {
        Records[0].Next = nullptr;
        Records[0].Size = Key;
        Records[0].Allocations = 1;
        Records[0].Peak = 1;
        Records[0].Current = 1;
        Head = Records;
    }
    else if (Head->Size > Key)
    {
        Fill(Head);
        Head = &Records[Count];
    }
    else
    {
        FRecord* Prev = nullptr;
        FRecord* Cur = Head;
        while (Cur && Cur->Size < Key)
        {
            Prev = Cur;
            Cur = Cur->Next;
        }
        if (Cur && Cur->Size == Key)
        {
            // 0x0003ca43
            Cur->Allocations++;
            Cur->Current++;
            if (Cur->Peak < Cur->Current)
                Cur->Peak = Cur->Current;
            return;
        }
        Fill(Cur);
        Prev->Next = &Records[Count];
    }
    Count++;
}

// 0x0003cc1c, 0x0003dc17
template <INT MaxRecords>
void TAllocProfile<MaxRecords>::Remove(INT Requested, INT Allocated)
{
    Current--;
    INT Key = (bByAllocated || bByAllocated2) ? Allocated : Requested;
    if (Granularity > 1)
        Key = ((Granularity - 1 + Key) / Granularity) * Granularity;
    FRecord* Prev = nullptr;
    FRecord* Cur = Head;
    while (Cur && Cur->Size < Key)
    {
        Prev = Cur;
        Cur = Cur->Next;
    }
    if (Cur && Cur->Size == Key)
    {
        Cur->Current--;
        return;
    }
    FRecord& Record = Records[Count];
    Record.Allocations = 0;
    Record.Current = -1;
    Record.Peak = 0;
    Record.Size = Key;
    Record.Next = Cur;
    if (Prev)
        Prev->Next = &Record;
    else
        Head = &Record;
    Count++;
}

// 0x0003b794, 0x0003b8c8
template <INT MaxRecords>
void TAllocProfile<MaxRecords>::Dump(UBOOL bFull)
{
    GLog->Logf(TEXT("appMalloc allocations by size"));
    INT Remaining = 0;
    for (FRecord* Record = Head; Record; Record = Record->Next)
    {
        if (bFull)
            GLog->Logf(TEXT("%d %d %d %d"), Record->Size, Record->Allocations, Record->Current, Record->Peak);
        else
            GLog->Logf(TEXT("%d %d"), Record->Size, Record->Allocations);
        Remaining += Record->Current;
    }
    GLog->Logf(TEXT("Total # of allocations: %d"), Allocations);
    GLog->Logf(TEXT("Total # of sizes of allocations: %d"), Count);
    if (bFull)
        GLog->Logf(TEXT("Total # of allocations remaining: %d"), Remaining);
    GLog->Logf(TEXT("Total size required by pool allocations (Kb): %d"), PoolRequired / 1024);
    GLog->Logf(TEXT("Total size required by page allocations (Kb): %d"), PageRequired / 1024);
    GLog->Logf(TEXT("Total memory alloced for page allocations (Kb): %d"), PageAlloced / 1024);
    GLog->Logf(TEXT("Page allocation overhead (Kb): %d"), (PageAlloced - PageRequired) / 1024);
}

template struct TAllocProfile<0x10000>;
template struct TAllocProfile<5000>;

// fixed pools. the last six bytes of each 4 KB page hold element size, live count and peak count.
#define FIXED_PAGE_SIZE 0x1000
#define FIXED_FOOTER_OFFSET 0xffa

static _WORD* FixedFooter(const FFixedPoolAlloc& Pool, const void* Ptr)
{
    const BYTE* P = static_cast<const BYTE*>(Pool.Base) + 0;
    if (static_cast<const BYTE*>(Ptr) < P || static_cast<const BYTE*>(Ptr) >= P + Pool.PageCount * FIXED_PAGE_SIZE)
        return nullptr;
    return reinterpret_cast<_WORD*>((reinterpret_cast<UPTRINT>(Ptr) & ~static_cast<UPTRINT>(FIXED_PAGE_SIZE - 1)) + FIXED_FOOTER_OFFSET);
}

// 0x0003b272
FFixedPoolAlloc::FFixedPoolAlloc()
{
    Base = static_cast<BYTE*>(XboxVirtualAlloc(nullptr, 0x4000000, XBOX_MEM_RESERVE, XBOX_PAGE_READWRITE));
    UsedBytes = 0;
    PageCount = 0;
    for (INT i = 0; i < 0x40; i++)
        FreeLists[i] = nullptr;
    memset_zero(PageUsed, sizeof(PageUsed));
}

// 0x0003ca5b
void* FFixedPoolAlloc::Malloc(INT Size, DWORD& OutSize)
{
    DWORD Rounded = (Size + 3) & ~3u;
    OutSize = Rounded;
    void*& List = FreeLists[((Size + 3u) >> 2) - 1];
    if (!List)
        List = AllocPage(static_cast<_WORD>(Rounded));
    void* Result = List;
    Claim(Result);
    return Result;
}

// 0x0003ca9c
BYTE* FFixedPoolAlloc::AllocPage(_WORD ElementSize)
{
    BYTE* Page = nullptr;
    INT Index = 0;
    for (; Index < 0x4000; Index++)
    {
        if (!PageUsed[Index])
        {
            BYTE* Wanted = Base + Index * FIXED_PAGE_SIZE;
            if (XboxVirtualAlloc(Wanted, FIXED_PAGE_SIZE, XBOX_MEM_COMMIT, XBOX_PAGE_READWRITE) != Wanted)
                appErrorf(TEXT("FixedPoolAlloc out of memory"));
            PageUsed[Index] = 1;
            PageCount = Max(Index + 1, PageCount);
            Page = Wanted;
            break;
        }
    }
    if (!Page)
        appErrorf(TEXT("FixedPoolAlloc out of memory"));
    UsedBytes += FIXED_PAGE_SIZE;
    _WORD* Footer = FixedFooter(*this, Page);
    Footer[1] = 0;
    Footer[2] = 0;
    Footer[0] = ElementSize;
    return Page;
}

// 0x0003cb4d. pops the element; a page whose free list ends carries on by bumping into unused space.
void FFixedPoolAlloc::Claim(void* Element)
{
    _WORD* Footer = FixedFooter(*this, Element);
    Footer[1]++;
    Footer[2] = Max(Footer[1], Footer[2]);
    void*& List = FreeLists[(Footer[0] >> 2) - 1];
    void* Next = *static_cast<void**>(Element);
    List = Next;
    if (!Next && Footer[1] < FIXED_FOOTER_OFFSET / Footer[0])
        List = static_cast<BYTE*>(Element) + Footer[0];
}

// 0x0003ccbe. returns the element size, or 0 when the pointer is not a fixed pool element.
DWORD FFixedPoolAlloc::Free(void* Element)
{
    _WORD* Footer = FixedFooter(*this, Element);
    if (!Footer)
        return 0;
    Footer[1]--;
    DWORD ElementSize = Footer[0];
    if (Footer[1] == 0 && Footer[2] > 4)
    {
        FreePage(Footer);
        return ElementSize;
    }
    void*& List = FreeLists[(ElementSize >> 2) - 1];
    *static_cast<void**>(Element) = List;
    List = Element;
    return ElementSize;
}

// 0x0003cd1e
void FFixedPoolAlloc::FreePage(_WORD* Footer)
{
    BYTE* Page = reinterpret_cast<BYTE*>(reinterpret_cast<UPTRINT>(Footer) & ~static_cast<UPTRINT>(FIXED_PAGE_SIZE - 1));
    void** Link = &FreeLists[(Footer[0] >> 2) - 1];
    for (void** Cur = static_cast<void**>(*Link); Cur; Cur = static_cast<void**>(*Cur))
    {
        if (reinterpret_cast<BYTE*>(Cur) >= Page && reinterpret_cast<BYTE*>(Cur) < Page + FIXED_PAGE_SIZE)
        {
            *Link = *static_cast<void**>(*Link);
            Cur = Link;
        }
        Link = Cur;
    }
    PageUsed[(Page - Base) >> 12] = 0;
    UsedBytes -= FIXED_PAGE_SIZE;
    XboxVirtualFree(Page, FIXED_PAGE_SIZE, XBOX_MEM_DECOMMIT);
}

// 0x0003bab7. weight curve applied to a fixed page's free space.
static INT FixedPageWeight(INT Elements)
{
    static FLOAT Scale = 1.f / static_cast<FLOAT>(log(524288.0));
    FLOAT Count = static_cast<FLOAT>(Elements);
    if (Elements < 0)
        Count += 4294967296.f;
    FLOAT Weight = logf(Count * 0.5f) * Scale;
    FLOAT Scaled = 1.f < Weight ? 1.f : Weight;
    return lrintf(Count * Scaled);
}

// 0x0003cfbc
void FFixedPoolAlloc::GetStats(FMallocStats& Stats) const
{
    memset_zero(&Stats, sizeof(Stats));
    INT Reserved = UsedBytes;
    INT Slack = 0;
    for (INT i = 0; i < PageCount; i++)
    {
        if (!PageUsed[i])
            continue;
        const _WORD* Footer = FixedFooter(*this, Base + i * FIXED_PAGE_SIZE);
        DWORD Live = Footer[1];
        DWORD Size = Footer[0];
        Stats.Used += Size * Live;
        Stats.Allocations += Live;
        INT FreeElems = FIXED_FOOTER_OFFSET / Size - Live;
        Slack += FreeElems * Size;
        Stats.Fragmentation += FixedPageWeight(FreeElems) * Size;
    }
    Stats.FreeBytes = Slack;
    Stats.Reserved = Reserved - Slack;
}

// 0x0003c765
void FFixedPoolAlloc::Dump(TAllocProfile<5000>& Profile, INT& Overhead)
{
    Overhead = 0;
    INT Pages = 0;
    INT Required = 0;
    INT Allocated = 0;
    for (INT i = 0; i < PageCount; i++)
    {
        if (!PageUsed[i])
            continue;
        _WORD* Footer = FixedFooter(*this, Base + i * FIXED_PAGE_SIZE);
        Profile.Add(Footer[0], Footer[0], Footer[1]);
        Allocated += FIXED_PAGE_SIZE;
        Required += Footer[1] * Footer[0];
        Pages++;
    }
    Overhead = Allocated - Required;
    GLog->Logf(TEXT("Pages used by fixed pools: %d"), Pages);
    GLog->Logf(TEXT("Total size required by fixed pool allocations (Kb): %d"), Required / 1024);
    GLog->Logf(TEXT("Total size allocated by fixed pools (Kb): %d"), Allocated / 1024);
    GLog->Logf(TEXT("Fixed pool allocation overhead (Kb): %d"), Overhead / 1024);
}

// 0x0003bb55
FMallocXB::FMallocXB()
    : Fixed(),
      SystemStat(TEXT("System"), &FStatRecord::Main()),
      HeapStat(TEXT("Mem"), &SystemStat)
{
    memset_zero(&HeapStats, sizeof(HeapStats));
    Extra[0] = Extra[1] = Extra[2] = 0;
    Aux = nullptr;
    Profile = nullptr;
    Heap = nullptr;
    bInitialized = 0;
    FMallocXB::Init();
}

// 0x0003b2ae
FMallocXB::~FMallocXB()
{
    XboxHeapDestroy(Heap);
    bInitialized = 0;
}

// 0x0003b302
void FMallocXB::Init()
{
    Heap = XboxHeapCreate(1, 0x100000, 0);
    Aux = nullptr;
    bInitialized = 1;
}

// 0x0003c8a1
void* FMallocXB::Malloc(DWORD Size)
{
    if (Size < 0x101)
    {
        DWORD Rounded;
        return Fixed.Malloc(Size, Rounded);
    }
    HeapStats.Allocations++;
    void* Result = XboxHeapAlloc(Heap, 0, Size);
    if (!Result)
        appErrorf(TEXT("OutOfMemory"));
    INT Actual = XboxHeapSize(Heap, 0, Result);
    if (Profile)
        Profile->Add(Actual, Actual, 1);
    HeapStats.Used += Actual;
    HeapStats.Reserved += Actual;
    return Result;
}

// 0x0003bbde. the page footer is only trusted for pointers inside the fixed pool range.
DWORD FMallocXB::GetAllocationSize(void* Ptr)
{
    if (!Ptr)
        return 0;
    const _WORD* Footer = FixedFooter(Fixed, Ptr);
    DWORD Size = Footer ? Footer[0] : 0;
    if (!Size)
        Size = XboxHeapSize(Heap, 0, Ptr);
    return Size;
}

// 0x0003cd84
void* FMallocXB::Realloc(void* Ptr, DWORD Size, DWORD Slack)
{
    if (!Ptr || Size + Slack == 0)
    {
        if (Size + Slack == 0)
        {
            if (Ptr)
                Free(Ptr);
            return nullptr;
        }
        return Malloc(Max(Size, Slack));
    }
    const _WORD* Footer = FixedFooter(Fixed, Ptr);
    DWORD OldSize = Footer ? Footer[0] : 0;
    if (OldSize == 0)
    {
        OldSize = XboxHeapSize(Heap, 0, Ptr);
        if (OldSize < Size)
        {
            HeapStats.Reallocations++;
            HeapStats.ReallocatedBytes += OldSize;
            DWORD Grown = OldSize + 0x4000;
            if (OldSize * 2 <= Grown)
                Grown = OldSize * 2;
            Grown = Max(Max(Size, Slack), Grown);
            Ptr = XboxHeapReAlloc(Heap, 0, Ptr, Grown);
            if (!Ptr)
                appErrorf(TEXT("OutOfMemory"));
            INT NewSize = XboxHeapSize(Heap, 0, Ptr);
            HeapStats.Used += NewSize - OldSize;
            HeapStats.Reserved += NewSize - OldSize;
            if (Profile)
            {
                Profile->Remove(OldSize, OldSize);
                Profile->Add(NewSize, NewSize, 1);
            }
        }
    }
    else if (OldSize < Size)
    {
        HeapStats.Reallocations++;
        HeapStats.ReallocatedBytes += OldSize;
        void* NewPtr = Malloc(Max(OldSize * 2, Max(Size, Slack)));
        memcpy(NewPtr, Ptr, OldSize);
        Free(Ptr);
        Ptr = NewPtr;
    }
    return Ptr;
}

// 0x0003cbc0
void FMallocXB::Free(void* Ptr)
{
    if (!Ptr || Fixed.Free(Ptr))
        return;
    HeapStats.Allocations--;
    INT Size = XboxHeapSize(Heap, 0, Ptr);
    HeapStats.Used -= Size;
    HeapStats.Reserved -= Size;
    if (Profile)
        Profile->Remove(Size, Size);
    XboxHeapFree(Heap, 0, Ptr);
}

// 0x0003bc28
void FMallocXB::DumpAllocs()
{
    if (FName::SafeSuppressed(static_cast<EName>(0x30a)))
        return;
    FMallocStats Stats;
    GetStats(Stats);
    GLog->Logf(TEXT("Peak Allocs by size"));
    if (Aux)
        Aux->DumpAllocs();
}

// 0x0003d082
void FMallocXB::DumpAllocsBySize(INT Granularity)
{
    TAllocProfile<5000> BySize(Granularity);
    INT Overhead = 0;
    Fixed.Dump(BySize, Overhead);
    BySize.Dump(0);
    // faithful: this mixes the signs of the pool and page totals
    Overhead += BySize.PageAlloced - BySize.PageRequired - BySize.PoolRequired + BySize.PoolAlloced;
    GLog->Logf(TEXT("Total memory overhead including free memory in blocks and unused memory in allocations: %.3f (Mb)"), Overhead * 9.5367431640625e-07f);
}

// 0x0003d0f9
void FMallocXB::StartAllocProfile(INT Granularity)
{
    if (Profile)
    {
        GMalloc->Free(Profile);
        Profile = nullptr;
    }
    Profile = new (GMalloc->Malloc(sizeof(TAllocProfile<0x10000>))) TAllocProfile<0x10000>(Granularity);
    Profile->bByAllocated = 1;
}

// 0x0003bc73
void FMallocXB::DumpAllocProfile()
{
    if (Profile)
        Profile->Dump(1);
}

// 0x0003b32c
void FMallocXB::SetAuxMalloc(FMalloc* InAux)
{
    Aux = InAux;
}

// 0x0003cf06
void FMallocXB::GetStats(FMallocStats& Stats)
{
    FMallocStats Result = HeapStats;
    FMallocStats FixedStats;
    Fixed.GetStats(FixedStats);
    Result.FreeBlocks += FixedStats.FreeBlocks;
    Result.FreeBytes += FixedStats.FreeBytes;
    Result.Fragmentation += FixedStats.Fragmentation;
    Result.Allocations += FixedStats.Allocations + Extra[0];
    Result.Used += FixedStats.Used + Extra[1];
    Result.Reserved += FixedStats.Reserved + Extra[2];
    if (Aux)
    {
        FMallocStats AuxStats;
        Aux->GetStats(AuxStats);
        Result.FreeBlocks += AuxStats.FreeBlocks;
        Result.FreeBytes += AuxStats.FreeBytes;
        Result.Fragmentation += AuxStats.Fragmentation;
        Result.Allocations += AuxStats.Allocations;
        Result.Used += AuxStats.Used;
        Result.Reserved += AuxStats.Reserved;
    }
    Stats = Result;
}

// 0x0003b339
INT FMallocXB::GetUsedBytes()
{
    INT Total = Extra[2] + HeapStats.Reserved + Fixed.UsedBytes;
    if (Aux)
        Total += Aux->GetUsedBytes();
    return Total;
}

// contiguous pools
static DWORD GContiguousPageSize = 0;

static DWORD OpenPool(FMallocXBContiguous::FPool* Pool)
{
    DWORD Old = XboxQueryMemoryProtect(Pool->Ptr);
    DWORD Cur = XboxQueryMemoryProtect(Pool->Ptr);
    if (Cur & XBOX_PAGE_READWRITE)
        XboxPhysicalProtect(Pool->Ptr, Pool->Size, Cur & ~XBOX_PAGE_READONLY);
    return Old;
}

static DWORD OpenPoolIfReadOnly(FMallocXBContiguous::FPool* Pool)
{
    DWORD Old = XboxQueryMemoryProtect(Pool->Ptr);
    if (Old & XBOX_PAGE_READONLY)
    {
        DWORD Cur = XboxQueryMemoryProtect(Pool->Ptr);
        if (Cur & XBOX_PAGE_READWRITE)
            XboxPhysicalProtect(Pool->Ptr, Pool->Size, Cur & ~XBOX_PAGE_READONLY);
    }
    return Old;
}

static void ClosePool(FMallocXBContiguous::FPool* Pool, DWORD Old)
{
    if (Old & XBOX_PAGE_READONLY)
    {
        DWORD Cur = XboxQueryMemoryProtect(Pool->Ptr);
        if (Cur & XBOX_PAGE_READONLY)
            XboxPhysicalProtect(Pool->Ptr, Pool->Size, Cur & ~XBOX_PAGE_READWRITE);
    }
}

// 0x0003bc85
FMallocXBContiguous::FMallocXBContiguous()
    : SystemStat(TEXT("System"), &FStatRecord::Main()),
      HeapStat(TEXT("Mem"), &SystemStat)
{
    PhysicalUsed = 0;
    Unknown2514 = 0;
    Unknown2518 = 0;
    Unknown251c = 0;
    Profile = nullptr;
    FMallocXBContiguous::Init();
}

// 0x0003b363
FMallocXBContiguous::~FMallocXBContiguous()
{
    bInitialized = 0;
}

// 0x0003b453
void FMallocXBContiguous::Init()
{
    GContiguousPageSize = 0x1000;
    memset(FreeLists, 0, sizeof(FreeLists));
    memset(FreeBits, 0, sizeof(FreeBits));
    memset(PoolTables, 0, sizeof(PoolTables));
    bInitialized = 1;
    if (GMalloc)
        GMalloc->SetAuxMalloc(this);
}

// 0x0003d36a
FMallocXBContiguous::FPool* FMallocXBContiguous::AllocPoolTable()
{
    DWORD Bytes = 0x100 * sizeof(FPool);
    void* Table = XboxPhysicalAlloc(static_cast<DWORD>(Bytes), 0xffffffff, 0, XBOX_PAGE_READWRITE | XBOX_PAGE_WRITECOMBINE);
    PhysicalUsed += XboxPhysicalSize(Table);
    if (!Table)
        appErrorf(TEXT("OutOfMemory"));
    memset(Table, 0, Bytes);
    return static_cast<FPool*>(Table);
}

// 0x0003d3c5. leaves the tail of the block on a free list when it is worth keeping.
void FMallocXBContiguous::Split(FBlock* Block, _WORD Requested, DWORD Size, INT Align)
{
    Block->Requested = Requested;
    if (Size < 8)
        Size = 8;
    UPTRINT NewData = (reinterpret_cast<UPTRINT>(Block) + Align + Size + 0xf) & ~static_cast<UPTRINT>(Align - 1);
    INT Remainder = static_cast<INT>(reinterpret_cast<UPTRINT>(Block) + Block->Size + 8 - NewData);
    if (Remainder > 7 && Remainder >= Align)
    {
        FBlock* Tail = reinterpret_cast<FBlock*>(NewData - 8);
        Tail->PoolId = Block->PoolId;
        Tail->Size = static_cast<_WORD>(Remainder);
        Link(Tail);
        Block->Size = static_cast<_WORD>(reinterpret_cast<BYTE*>(Tail) - reinterpret_cast<BYTE*>(Block) - 8);
    }
}

// the free list link shared by 0x0003d3c5, 0x0003d72c and 0x0003be28
void FMallocXBContiguous::Link(FBlock* Block)
{
    DWORD Bin = Block->Size >> 5;
    FBlock** Head = &FreeLists[Bin];
    FPool* HeadPool = nullptr;
    DWORD HeadOld = 0;
    if (*Head)
    {
        HeadPool = PoolOf((*Head)->PoolId);
        HeadOld = OpenPool(HeadPool);
    }
    Block->Requested = 0xffff;
    if (*Head)
        (*Head)->PrevLink = &Block->Next;
    Block->Next = *Head;
    Block->PrevLink = Head;
    *Head = Block;
    FreeBits[Bin >> 5] |= 1u << (Bin & 0x1f);
    if (HeadPool)
        ClosePool(HeadPool, HeadOld);
}

// the free list unlink shared by 0x0003d4f6, 0x0003d72c and 0x0003be28.
// faithful: the second guard is on the pool of the block itself, because PrevLink's target holds this block.
void FMallocXBContiguous::Unlink(FBlock* Block)
{
    DWORD Bin = Block->Size >> 5;
    FPool* NextPool = nullptr;
    DWORD NextOld = 0;
    if (Block->Next)
    {
        NextPool = PoolOf(Block->Next->PoolId);
        NextOld = OpenPool(NextPool);
    }
    FPool* OwnPool = nullptr;
    DWORD OwnOld = 0;
    if (Block->PrevLink && *Block->PrevLink)
    {
        OwnPool = PoolOf((*Block->PrevLink)->PoolId);
        OwnOld = OpenPool(OwnPool);
    }
    if (Block->Next)
        Block->Next->PrevLink = Block->PrevLink;
    *Block->PrevLink = Block->Next;
    if (!FreeLists[Bin])
        FreeBits[(INT)Bin >> 5] &= ~(1u << (Bin & 0x1f));
    if (OwnPool)
        ClosePool(OwnPool, OwnOld);
    if (NextPool)
        ClosePool(NextPool, NextOld);
}

// 0x0003d4f6. only the head of each bin is checked, so a fitting block further down a list is missed.
FMallocXBContiguous::FBlock* FMallocXBContiguous::FindFreeBlock(DWORD Size)
{
    DWORD Search = Size < 8 ? 0 : Size;
    DWORD Bin = Search >> 5;
    DWORD Word = Search >> 10;
    for (; Word < 0x40; Word++)
    {
        if (FreeBits[Word])
        {
            if (Bin < (Word << 5))
                Bin = Word << 5;
            for (; Bin < (Word + 1) * 0x20; Bin++)
            {
                FBlock* Block = FreeLists[Bin];
                if (Block && Size <= Block->Size)
                {
                    FPool* Pool = PoolOf(Block->PoolId);
                    DWORD Old = OpenPoolIfReadOnly(Pool);
                    Unlink(Block);
                    Block->Requested = static_cast<_WORD>(Size);
                    ClosePool(Pool, Old);
                    return Block;
                }
            }
        }
    }
    return nullptr;
}

// 0x0003d169. faithful: the new pool path splits with the size that already includes the 0x20 header.
void* FMallocXBContiguous::Malloc(DWORD Size)
{
    if (Size < 0x10000)
    {
        if (FBlock* Block = FindFreeBlock(Size))
        {
            FPool* Pool = PoolOf(Block->PoolId);
            DWORD Old = OpenPoolIfReadOnly(Pool);
            Split(Block, static_cast<_WORD>(Size), Size, Pool->FirstOffset);
            Pool->BlockCount++;
            Pool->UsedBytes += Block->Requested;
            ClosePool(Pool, Old);
            if (Profile)
                Profile->Add(Block->Requested, Block->Size, 1);
            return reinterpret_cast<BYTE*>(Block) + 8;
        }
    }
    Size += 0x20;
    DWORD PoolSize = Max<DWORD>(Size, 0x10000);
    PoolSize = (PoolSize - 1 + GContiguousPageSize) & ~(GContiguousPageSize - 1);
    BYTE* Memory = static_cast<BYTE*>(XboxPhysicalAlloc(PoolSize, 0xffffffff, 0, XBOX_PAGE_READWRITE | XBOX_PAGE_WRITECOMBINE));
    PhysicalUsed += XboxPhysicalSize(Memory);
    if (!Memory)
        appErrorf(TEXT("OutOfMemory"));
    memset(Memory, 0, PoolSize);
    DWORD PoolId = static_cast<DWORD>(reinterpret_cast<UPTRINT>(Memory) >> 16);
    FPool*& Table = PoolTables[PoolId >> 8];
    if (!Table)
        Table = AllocPoolTable();
    FPool* Pool = &Table[PoolId & 0xff];
    Pool->Ptr = Memory;
    Pool->Size = PoolSize;
    Pool->FirstOffset = 0x20;
    FBlock* Block = reinterpret_cast<FBlock*>(Memory + 0x18);
    Block->PoolId = PoolId;
    if (Size < 0xfff0)
    {
        Pool->BlockCount = 1;
        Block->Size = static_cast<_WORD>(PoolSize - 0x20);
        Split(Block, static_cast<_WORD>(Size), Size, Pool->FirstOffset);
        Pool->UsedBytes = Block->Requested;
        if (Profile)
            Profile->Add(Block->Requested, Block->Size, 1);
    }
    else
    {
        Pool->UsedBytes = Size;
        Pool->BlockCount = 0;
        Block->Size = 0;
        Block->Requested = 0;
        if (Profile)
            Profile->Add(Pool->UsedBytes, Pool->Size, 1);
    }
    return Memory + 0x20;
}

// 0x0003b3f3
void* FMallocXBContiguous::Realloc(void* Ptr, DWORD Size, DWORD Slack)
{
    GError->Logf(LocalizeError(TEXT("Realloc not supported for contiguous memory allocations!"), TEXT("Core")));
    return nullptr;
}

// 0x0003d72c
void FMallocXBContiguous::Free(void* Ptr)
{
    if (!Ptr)
        return;
    FBlock* Block = reinterpret_cast<FBlock*>(static_cast<BYTE*>(Ptr) - 8);
    FPool* Pool = PoolOf(Block->PoolId);
    DWORD Old = OpenPoolIfReadOnly(Pool);
    if (Pool->BlockCount == 0)
    {
        if (Profile)
            Profile->Remove(Pool->UsedBytes, Pool->Size);
    }
    else
    {
        Pool->BlockCount--;
        Pool->UsedBytes -= Block->Requested;
        if (Pool->BlockCount != 0)
        {
            if (Profile)
                Profile->Remove(Block->Requested, Block->Size);
            // merge with the free blocks that follow
            for (;;)
            {
                FBlock* Next = reinterpret_cast<FBlock*>(reinterpret_cast<BYTE*>(Block) + Block->Size + 8);
                if (reinterpret_cast<BYTE*>(Next) < Pool->Ptr
                    || Pool->Ptr + Pool->Size - 8 < reinterpret_cast<BYTE*>(Next) + 8
                    || Next->Requested != 0xffff)
                    break;
                Unlink(Next);
                Block->Size += Next->Size + 8;
            }
            Link(Block);
            ClosePool(Pool, Old);
            return;
        }
        // the last block is going, so every other block in the pool comes off its free list
        for (FBlock* Other = reinterpret_cast<FBlock*>(Pool->Ptr + Pool->FirstOffset - 8);
             reinterpret_cast<BYTE*>(Other) >= Pool->Ptr && reinterpret_cast<BYTE*>(Other) + 8 <= Pool->Ptr + Pool->Size - 8;
             Other = reinterpret_cast<FBlock*>(reinterpret_cast<BYTE*>(Other) + Other->Size + 8))
        {
            if (Other != Block)
                Unlink(Other);
        }
        if (Profile)
            Profile->Remove(Block->Requested, Pool->Size);
    }
    PhysicalUsed -= XboxPhysicalSize(Pool->Ptr);
    XboxPhysicalFree(Pool->Ptr);
    Pool->Ptr = nullptr;
    Pool->Size = 0;
    Pool->UsedBytes = 0;
    Pool->BlockCount = 0;
    Pool->FirstOffset = 0;
    // faithful: the pool is cleared by now, so this queries address 0 when Old was read only
    ClosePool(Pool, Old);
}

// 0x0003b417
DWORD FMallocXBContiguous::GetAllocationSize(void* Ptr)
{
    if (!Ptr)
        return 0;
    FBlock* Block = reinterpret_cast<FBlock*>(static_cast<BYTE*>(Ptr) - 8);
    FPool* Pool = PoolOf(Block->PoolId);
    return Pool->BlockCount == 0 ? Pool->Size : Block->Size;
}

// 0x0003be28. merges neighbouring free blocks in every pool.
void FMallocXBContiguous::Compact()
{
    // faithful: the xbox steps this table by 0xff per pool table, so neighbours share their last byte
    static const INT Stride = 0xff;
    BYTE Saved[Stride * 0x100 + 1];
    memset(Saved, 0, sizeof(Saved));
    for (INT T = 0; T < 0x100; T++)
    {
        if (!PoolTables[T])
            continue;
        for (INT i = 0; i < 0x100; i++)
            Saved[T * Stride + i] = static_cast<BYTE>(OpenPoolIfReadOnly(&PoolTables[T][i]));
    }
    for (INT T = 0; T < 0x100; T++)
    {
        if (!PoolTables[T])
            continue;
        for (INT i = 0; i < 0x100; i++)
        {
            FPool* Pool = &PoolTables[T][i];
            if (Pool->BlockCount == 0)
                continue;
            FBlock* Prev = nullptr;
            FBlock* Cur = reinterpret_cast<FBlock*>(Pool->Ptr + Pool->FirstOffset - 8);
            while (reinterpret_cast<BYTE*>(Cur) >= Pool->Ptr && reinterpret_cast<BYTE*>(Cur) + 8 <= Pool->Ptr + Pool->Size - 8)
            {
                if (Prev && Prev->Requested == 0xffff && Cur->Requested == 0xffff)
                {
                    Unlink(Prev);
                    Unlink(Cur);
                    Prev->Size += Cur->Size + 8;
                    Link(Prev);
                    Cur = Prev;
                }
                Prev = Cur;
                Cur = reinterpret_cast<FBlock*>(reinterpret_cast<BYTE*>(Cur) + Cur->Size + 8);
            }
        }
    }
    for (INT T = 0; T < 0x100; T++)
    {
        if (!PoolTables[T])
            continue;
        for (INT i = 0; i < 0x100; i++)
            ClosePool(&PoolTables[T][i], Saved[T * Stride + i]);
    }
}

// 0x0003dcb9
void FMallocXBContiguous::StartAllocProfile(INT Granularity)
{
    if (Profile)
    {
        GMalloc->Free(Profile);
        Profile = nullptr;
    }
    Profile = new (GMalloc->Malloc(sizeof(TAllocProfile<5000>))) TAllocProfile<5000>(Granularity);
    Profile->bByAllocated = 0;
}

// 0x0003c339
void FMallocXBContiguous::DumpAllocProfile()
{
    GLog->Logf(TEXT("FMallocXBContiguous::Dump"));
    if (Profile)
        Profile->Dump(1);
}

// 0x0003b3ac
void FMallocXBContiguous::LockMem(void* Ptr, DWORD Size, UBOOL bLock)
{
    FBlock* Block = reinterpret_cast<FBlock*>(static_cast<BYTE*>(Ptr) - 8);
    FPool* Pool = PoolOf(Block->PoolId);
    DWORD Protect = XboxQueryMemoryProtect(Pool->Ptr);
    DWORD Wanted = bLock ? XBOX_PAGE_READONLY : XBOX_PAGE_READWRITE;
    if (Wanted & Protect)
        XboxPhysicalProtect(Pool->Ptr, Pool->Size, Protect & (Wanted | ~6u));
}

// 0x0003bcff
void FMallocXBContiguous::GetStats(FMallocStats& Stats)
{
    memset(&Stats, 0, sizeof(Stats));
    Stats.Reserved = PhysicalUsed;
    for (INT T = 0; T < 0x100; T++)
    {
        if (!PoolTables[T])
            continue;
        for (INT i = 0; i < 0x100; i++)
        {
            if (!PoolTables[T][i].Ptr)
                continue;
            DWORD Blocks = PoolTables[T][i].BlockCount;
            Stats.Allocations += Blocks ? Blocks : 1;
            Stats.Used += PoolTables[T][i].UsedBytes;
        }
    }
    FLOAT SumSquares = 0.f;
    for (INT Bin = 0; Bin < 0x800; Bin++)
    {
        for (FBlock* Block = FreeLists[Bin]; Block; Block = Block->Next)
        {
            DWORD Size = Block->Size;
            Stats.FreeBlocks++;
            Stats.FreeBytes += Size;
            Stats.Reserved -= Size;
            SumSquares += static_cast<FLOAT>(Size) * static_cast<FLOAT>(Size);
        }
    }
    Stats.Fragmentation = static_cast<INT>(sqrtf(SumSquares));
}

// 0x0003b44c
INT FMallocXBContiguous::GetUsedBytes()
{
    return PhysicalUsed;
}

// running totals at 0x00456ee4
FMemCount GPhysicalMemCount;

// 0x0003aee8 fills the record the helpers below add to the running totals
static FMemCount PhysicalRecord(DWORD Reserved, DWORD Used, INT Count)
{
    FMemCount Result;
    Result.Num = Count;
    Result.Max = (Used ? Used : Reserved) * Count;
    Result.Slack = Reserved * Count;
    return Result;
}

// 0x0003b703
void* appPhysicalAlloc(DWORD Size, DWORD Alignment)
{
    void* Result = XboxPhysicalAlloc(Size, 0xffffffff, Alignment, XBOX_PAGE_READWRITE | XBOX_PAGE_WRITECOMBINE);
    FMemCount Added = PhysicalRecord(XboxPhysicalSize(Result), Size, 1);
    GPhysicalMemCount.Num += Added.Num;
    GPhysicalMemCount.Max += Added.Max;
    GPhysicalMemCount.Slack += Added.Slack;
    return Result;
}

// 0x0003b74f
void appPhysicalFree(void* Ptr, DWORD Size)
{
    FMemCount Removed = PhysicalRecord(XboxPhysicalSize(Ptr), Size, -1);
    GPhysicalMemCount.Num += Removed.Num;
    GPhysicalMemCount.Max += Removed.Max;
    GPhysicalMemCount.Slack += Removed.Slack;
    XboxPhysicalFree(Ptr);
}

// 0x0003b78d
DWORD appPhysicalSize(void* Ptr)
{
    return XboxPhysicalSize(Ptr);
}

// 0x0003b629
FCriticalSection::FCriticalSection()
{
    Section = GMalloc->Malloc(0x1c);
    XboxInitializeCriticalSection(Section);
}

// 0x0003b646
FCriticalSection::~FCriticalSection()
{
    GMalloc->Free(Section);
}

// 0x0003b655
void FCriticalSection::Unlock()
{
    XboxLeaveCriticalSection(Section);
}

// 0x0003b65e
FScopeLock::FScopeLock(FCriticalSection* InCritical)
{
    Critical = InCritical;
    XboxEnterCriticalSection(Critical->Section);
}

// 0x0003b675
FScopeLock::~FScopeLock()
{
    Critical->Unlock();
}
