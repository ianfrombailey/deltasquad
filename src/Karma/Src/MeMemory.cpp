#include <cstdlib>

#include "Karma.h"

namespace
{
    // 0x00184470
    void* MallocCreate(INT Size)
    {
        return malloc(Size);
    }

    // 0x00184480
    void* MallocCreateZeroed(INT Size)
    {
        return calloc(1, Size);
    }

    // 0x001844d0. the offset back to the real block is kept just before the returned pointer.
    void* MallocCreateAligned(INT Size, INT Alignment)
    {
        BYTE* Block = static_cast<BYTE*>(malloc(Size + 4 + Alignment));
        if (!Block)
            return nullptr;
        UPTRINT Offset = Alignment - reinterpret_cast<UPTRINT>(Block) % Alignment;
        if (Offset == static_cast<UPTRINT>(Alignment))
            Offset = 0;
        if (Alignment & 3)
            MeFatalError(0, "MallocCreateAligned: Alignment must be a multiple of sizeof(unsigned int).");
        while (Offset < 4)
            Offset += Alignment;
        *reinterpret_cast<DWORD*>(Block + Offset - 4) = static_cast<DWORD>(Offset);
        return Block + Offset;
    }

    // 0x001844a0
    void MallocDestroy(void* Ptr)
    {
        free(Ptr);
    }

    // 0x00184540
    void MallocDestroyAligned(void* Ptr)
    {
        BYTE* Block = static_cast<BYTE*>(Ptr);
        free(Block - reinterpret_cast<DWORD*>(Block)[-1]);
    }

    // 0x001844b0
    void* MallocResize(void* Ptr, INT Size)
    {
        return realloc(Ptr, Size);
    }

    // 0x001980b0. the structs are carved out of one block and handed out from a stack of free pointers.
    void FixedPoolInit(MePool* Pool, INT MaxStructs, INT StructSize, INT Alignment)
    {
        INT Size = 0;
        if (MaxStructs > 0)
        {
            if (Alignment == 0)
            {
                Pool->Fixed.Memory = MeMemory.Create(MaxStructs * StructSize);
                Pool->Fixed.Aligned = 0;
            }
            else
            {
                if (StructSize % Alignment)
                    StructSize = StructSize - StructSize % Alignment + Alignment;
                Pool->Fixed.Memory = MeMemory.CreateAligned(StructSize * MaxStructs, Alignment);
                Pool->Fixed.Aligned = 1;
            }
            Pool->Fixed.FreeList = static_cast<void**>(MeMemory.Create(MaxStructs * static_cast<INT>(sizeof(void*))));
            Size = StructSize;
        }
        Pool->Fixed.StructSize = Size;
        Pool->Fixed.MaxStructs = MaxStructs;
        Pool->PoolType = 1;
        BYTE* Struct = static_cast<BYTE*>(Pool->Fixed.Memory);
        for (INT i = 0; i < Pool->Fixed.MaxStructs; i++, Struct += Pool->Fixed.StructSize)
            Pool->Fixed.FreeList[i] = Struct;
        Pool->Fixed.Used = 0;
    }

    // 0x00198150
    void FixedPoolDestroy(MePool* Pool)
    {
        if (Pool->Fixed.MaxStructs <= 0)
            return;
        if (Pool->Fixed.Aligned)
            MeMemory.DestroyAligned(Pool->Fixed.Memory);
        else
            MeMemory.Destroy(Pool->Fixed.Memory);
        MeMemory.Destroy(Pool->Fixed.FreeList);
    }

    // 0x00198080
    void FixedPoolReset(MePool* Pool)
    {
        BYTE* Struct = static_cast<BYTE*>(Pool->Fixed.Memory);
        for (INT i = 0; i < Pool->Fixed.MaxStructs; i++, Struct += Pool->Fixed.StructSize)
            Pool->Fixed.FreeList[i] = Struct;
    }

    // 0x00198190
    void* FixedPoolGetStruct(MePool* Pool)
    {
        if (Pool->Fixed.Used >= Pool->Fixed.MaxStructs)
            return nullptr;
        return Pool->Fixed.FreeList[Pool->Fixed.Used++];
    }

    // 0x001981b0
    void FixedPoolPutStruct(MePool* Pool, void* Struct)
    {
        if (Pool->Fixed.Used > 0)
            Pool->Fixed.FreeList[--Pool->Fixed.Used] = Struct;
    }

    // 0x001b3730
    INT FixedPoolGetUsed(MePool* Pool)
    {
        return Pool->Fixed.Used;
    }

    // 0x001981d0
    INT FixedPoolGetUnused(MePool* Pool)
    {
        return Pool->Fixed.MaxStructs - Pool->Fixed.Used;
    }
}

MeMemoryAPI MeMemory = { MallocCreate, MallocCreateZeroed, MallocCreateAligned, MallocDestroy, MallocDestroyAligned, MallocResize };
MePoolAPI MePools = { FixedPoolInit, FixedPoolDestroy, FixedPoolReset, FixedPoolGetStruct, FixedPoolPutStruct, FixedPoolGetUsed, FixedPoolGetUnused };

// 0x0018aa00
McdModelPairContainer* McdModelPairContainerCreate(INT Size)
{
    McdModelPairContainer* Container = static_cast<McdModelPairContainer*>(MeMemory.Create(sizeof(McdModelPairContainer)));
    Container->Array = static_cast<McdModelPair**>(MeMemory.Create(Size * static_cast<INT>(sizeof(McdModelPair*))));
    Container->Size = Size;
    Container->HelloFirst = Size;
    Container->HelloEnd = Size;
    Container->StayingEnd = Size;
    Container->GoodbyeFirst = 0;
    Container->GoodbyeEnd = 0;
    return Container;
}

// 0x0018a910
void McdModelPairContainerDestroy(McdModelPairContainer* Container)
{
    MeMemory.Destroy(Container->Array);
    MeMemory.Destroy(Container);
}

// 0x0018a8f0
void McdModelPairContainerReset(McdModelPairContainer* Container)
{
    Container->GoodbyeFirst = 0;
    Container->GoodbyeEnd = 0;
    Container->HelloFirst = Container->Size;
    Container->HelloEnd = Container->Size;
    Container->StayingEnd = Container->Size;
}

// 0x0018a930
INT McdModelPairContainerGetHelloCount(McdModelPairContainer* Container)
{
    return Container->HelloEnd - Container->HelloFirst;
}

// 0x0018a940
INT McdModelPairContainerGetStayingCount(McdModelPairContainer* Container)
{
    return Container->StayingEnd - Container->HelloEnd;
}

// 0x0018a990 (name invented). takes the pair in Slot out of its range. the range check passes any slot not below
// the array.
void McdModelPairContainerRemovePair(McdModelPairContainer* Container, McdModelPair** Slot)
{
    McdModelPair** Array = Container->Array;
    const INT Index = static_cast<INT>(Slot - Array);
    if (Index < 0 && Index >= Container->Size)
        return;
    if (Index < Container->GoodbyeEnd)
    {
        Container->GoodbyeEnd--;
        Array[Index] = Array[Container->GoodbyeEnd];
        return;
    }
    if (Index >= Container->HelloEnd)
    {
        Array[Index] = Array[Container->HelloEnd];
        Container->Array[Container->HelloEnd] = Container->Array[Container->HelloFirst];
        Container->HelloEnd++;
        Container->HelloFirst++;
        return;
    }
    if (Index >= Container->HelloFirst)
    {
        Array[Index] = Array[Container->HelloFirst];
        Container->HelloFirst++;
    }
}

// 0x0018a950. the staying range grows down by one and the last hello pair moves to the front of its range. false
// when the container is full.
UBOOL McdModelPairContainerInsertStayingPair(McdModelPairContainer* Container, McdModelPair* Pair)
{
    if (Container->GoodbyeEnd == Container->HelloFirst)
        return 0;
    Container->HelloEnd--;
    Container->HelloFirst--;
    Container->Array[Container->HelloFirst] = Container->Array[Container->HelloEnd];
    Container->Array[Container->HelloEnd] = Pair;
    return 1;
}
