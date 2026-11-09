// the xbox compiled push buffer path. written from the binary and not called: mesh sections keep null.
#include "EngineClasses.h"
#include "UnPushBuffer.h"
#include "XboxApi.h"
#include <string.h>

namespace
{
    // xgraphics and d3d calls, fatal until something supplies them
    void XGCompileDrawIndexedVertices(void* Buffer, DWORD* Size, INT PrimitiveType, INT VertexCount, const _WORD* Indices)
    {
        NOT_DECOMPILED(0x0025e74c);
    }
    void* LockCompiledPushBuffer(FCompiledPushBuffer* Buffer, DWORD* Size, INT PrimitiveType, INT VertexCount, const _WORD* Indices)
    {
        NOT_DECOMPILED(0x00267bda);
        return nullptr;
    }
}

namespace
{
    // 0x004aa004 and 0x004aa02c, 0x004aa054 and 0x004aa07c: render stats
    INT GLargePushBuffers = 0, GLargePushBufferMem = 0, GSmallPushBuffers = 0, GSmallPushBufferMem = 0;
}

FCompiledPushBuffer::FCompiledPushBuffer(DWORD InSize) : Size(InSize), Allocated(InSize)
{
    if (InSize < 0x9ec)
    {
        // small buffers run as a copy, padded to the minimum with a nop command
        Common = 0x80020001;
        const DWORD AllocSize = InSize > 0x293 ? InSize : 0x294;
        Data = appMalloc(AllocSize);
        if (AllocSize != InSize)
        {
            BYTE* End = static_cast<BYTE*>(Data) + InSize;
            *reinterpret_cast<DWORD*>(End) = 0x42700100;
            memset(End + 4, 0, AllocSize - InSize - 4);
        }
        Allocated = AllocSize;
        GSmallPushBuffers++;
        GSmallPushBufferMem += 0x20 + AllocSize;
    }
    else
    {
        Data = appPhysicalAlloc(InSize, 4);
        GLargePushBuffers++;
        GLargePushBufferMem += 0x20 + InSize;
    }
}

FCompiledPushBuffer::~FCompiledPushBuffer()
{
    if (Size < 0x9ec)
    {
        GSmallPushBuffers--;
        GSmallPushBufferMem -= 0x20 + Allocated;
        appFree(Data);
    }
    else
    {
        appPhysicalFree(Data, Size);
        GLargePushBuffers--;
        GLargePushBufferMem -= 0x20 + Size;
    }
}

void FCompiledPushBuffer::Serialize(FArchive& Ar)
{
    if (!Ar.IsCountingMem() || !Data)
        return;
    if (Size < 0x9ec)
        Ar.CountBytes(Data, Allocated);
    else
    {
        const DWORD Bytes = appPhysicalSize(Data);
        const FMemCount Count = { 1, Allocated ? Allocated : Bytes, Bytes };
        Ar.CountBytes(static_cast<char>(0), Count);
    }
}

// 0x0025e74c. sizes the compiled draw, then compiles it when it is big or the caller insists.
FCompiledPushBuffer* CompilePushBuffer(INT PrimitiveType, INT VertexCount, const _WORD* Indices, UBOOL bOnlyIfLarge)
{
    FCompiledPushBuffer* Buffer = nullptr;
    DWORD Size = 0;
    XGCompileDrawIndexedVertices(nullptr, &Size, PrimitiveType, VertexCount, Indices);
    if (Size > 0x9eb || !bOnlyIfLarge)
    {
        Buffer = new FCompiledPushBuffer(Size);
        void* Data = LockCompiledPushBuffer(Buffer, &Size, PrimitiveType, VertexCount, Indices);
        XGCompileDrawIndexedVertices(Data, &Size, PrimitiveType, VertexCount, Indices);
    }
    return Buffer;
}
