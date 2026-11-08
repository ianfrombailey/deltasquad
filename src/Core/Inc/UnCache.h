#pragma once

#include "CoreTypes.h"

class FOutputDevice;

// blocks of memory found by a 64-bit id, in one or more segments
class FMemCache
{
public:
    class FCacheItem
    {
    public:
        QWORD       Id;
        BYTE*       Data;
        _WORD       Time;
        BYTE        Segment;
        BYTE        Extra;
        INT         Cost;
        FCacheItem* LinearNext;
        FCacheItem* LinearPrev;
        FCacheItem* HashNext;

        // lets the cache flush the item again
        void Unlock() { Cost -= COST_INFINITE; }
    };

    enum { HASH_COUNT = 16384 };
    // added to an item's cost while it is locked
    enum { COST_INFINITE = 0x1000000 };

    // 0x000a493e. the item's data, locked, or null when it is not cached.
    BYTE* Get(QWORD Id, FCacheItem*& Item, INT Alignment = 16);
    // 0x001838dd. makes room for a new locked item, flushing the cheapest run of items that fits.
    BYTE* Create(QWORD Id, FCacheItem*& Item, INT CreateSize, INT Alignment = 16, INT SafetyPad = 0);

    void Init(INT BytesToAllocate, INT InMaxItems, void* Start = nullptr, INT SegSize = 0);
    void CheckState();
    // 0x00183899. frees the items, and the cached memory too when FreeMemory is set.
    void Exit(UBOOL FreeMemory);
    // 0x00183650. clears the per-frame counters, ages the cost of items unused since the last tick and
    // advances the clock.
    void Tick();
    // 0x00183555. flushes the item with Id, or every item whose id matches Id under Mask.
    void Flush(QWORD Id = 0, DWORD Mask = ~0u, UBOOL IgnoreLocked = 0);
    // 0x001836ac. DUMPCACHE.
    UBOOL Exec(const TCHAR* Cmd, FOutputDevice& Ar);

private:
    void CreateNewFreeSpace(BYTE* Start, BYTE* End, FCacheItem* Prev, FCacheItem* Next, INT Segment);
    static DWORD GHash(DWORD Val) { return (Val ^ (Val >> 12) ^ (Val >> 24)) & (HASH_COUNT - 1); }
    // 0x001832d5
    void Unhash(QWORD Id);
    // 0x001833be. joins the next item's space into Item and recycles the next item.
    FCacheItem* MergeWithNext(FCacheItem* Item);
    // 0x001833dc. frees an unlocked item and merges it with free neighbours; returns the item after it.
    FCacheItem* FlushItem(FCacheItem* Item, UBOOL IgnoreLocked);

public:
    UBOOL       Initialized;
    // advanced by each tick; an item's Time is the tick it was last used
    INT         Time;
    // the last item found, kept to skip the hash lookup
    QWORD       MruId;
    FCacheItem* MruItem;
    FCacheItem* ItemMemory;
    FCacheItem* FirstItem;
    // the free item past the end of the memory
    FCacheItem* LastItem;
    FCacheItem* UnusedItems;
    FCacheItem* HashItems[HASH_COUNT];
    BYTE*       CacheMemory;
    INT         Unknown10028[52];
    INT         MaxItems;
    INT         Unknown100FC[3];
    INT         MemSize;
};
