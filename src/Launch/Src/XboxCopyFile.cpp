// 0x000175ed, xapi's file copy with a progress callback. used by the xbox startup; the port does not reach it.
#include "Core.h"

namespace
{
    typedef void* NtHandle;
    struct FNtIoStatus { INT Status; DWORD Information; };
    struct FNtFileInfo { DWORD Times[8]; DWORD Size[2]; DWORD Pad[2]; DWORD Attributes; };
    enum { ProgressContinue = 0, ProgressQuiet = 3 };
    enum { StatusCancelled = -0x3ffffdc0, BlockSize = 0x10000 };
    typedef INT (*FXboxCopyProgress)(QWORD Total, QWORD Done, QWORD StreamTotal, QWORD StreamDone, DWORD Stream, DWORD Reason, NtHandle Source, NtHandle Dest, void* User);

    // kernel calls, fatal until something supplies them
    BYTE* MmAllocateSystemMemory(DWORD, DWORD) { NOT_DECOMPILED(0x000175ed); return nullptr; }
    void MmFreeSystemMemory(void*, DWORD) { NOT_DECOMPILED(0x000175ed); }
    INT NtOpenFile(NtHandle*, const ANSICHAR*) { NOT_DECOMPILED(0x000175ed); return -1; }
    INT NtCreateFile(NtHandle*, const ANSICHAR*, QWORD*, DWORD) { NOT_DECOMPILED(0x000175ed); return -1; }
    INT NtQueryFileInfo(NtHandle, FNtFileInfo*) { NOT_DECOMPILED(0x000175ed); return -1; }
    INT NtSetFileInfo(NtHandle, void*, DWORD, DWORD) { NOT_DECOMPILED(0x000175ed); return -1; }
    INT NtReadBlock(NtHandle, BYTE*, DWORD, QWORD, DWORD*) { NOT_DECOMPILED(0x000175ed); return -1; }
    INT NtWriteBlock(NtHandle, BYTE*, DWORD, QWORD) { NOT_DECOMPILED(0x000175ed); return -1; }
    void NtClose(NtHandle) { NOT_DECOMPILED(0x000175ed); }
    void XapiSetLastNTError(INT) { NOT_DECOMPILED(0x000175ed); }
    void SetLastError(DWORD) { NOT_DECOMPILED(0x000175ed); }
}

// 0x000175ed. Flags bit 0 fails when the destination exists.
UBOOL XboxCopyFileEx(const ANSICHAR* From, const ANSICHAR* To, void* ProgressPtr, void* User, DWORD Flags)
{
    FXboxCopyProgress Progress = reinterpret_cast<FXboxCopyProgress>(ProgressPtr);
    BYTE* Buffer = MmAllocateSystemMemory(BlockSize, 4);
    if (!Buffer)
    {
        SetLastError(8);
        return 0;
    }

    NtHandle Source = nullptr;
    INT Status = NtOpenFile(&Source, From);
    if (Status >= 0)
    {
        FNtFileInfo Info;
        Status = NtQueryFileInfo(Source, &Info);
        if (Status >= 0)
        {
            NtHandle Dest = nullptr;
            QWORD Size = (QWORD(Info.Size[1]) << 32) | Info.Size[0];
            Status = NtCreateFile(&Dest, To, &Size, (Flags & 1) ? 2 : 5);
            if (Status >= 0)
            {
                QWORD Done = 0;
                if (Progress)
                {
                    const INT Result = Progress(Size, 0, Size, 0, 1, 1, Source, Dest, User);
                    if (Result == ProgressQuiet)
                        Progress = nullptr;
                    else if (Result != ProgressContinue)
                        Status = StatusCancelled;
                }
                if (Status >= 0)
                    Status = NtSetFileInfo(Dest, &Size, 8, 0x14);
                while (Status >= 0 && Done < Size)
                {
                    DWORD Read = 0;
                    Status = NtReadBlock(Source, Buffer, BlockSize, Done, &Read);
                    if (Status >= 0)
                        Status = NtWriteBlock(Dest, Buffer, Read, Done);
                    if (Status < 0)
                        break;
                    Done += Read;
                    if (Progress)
                    {
                        const INT Result = Progress(Size, Done, Size, Done, 1, 0, Source, Dest, User);
                        if (Result == ProgressQuiet)
                            Progress = nullptr;
                        else if (Result != ProgressContinue)
                            Status = StatusCancelled;
                    }
                }
                if (Status >= 0)
                    Status = NtSetFileInfo(Dest, Info.Times, 0x28, 4);

                MmFreeSystemMemory(Buffer, BlockSize);
                NtClose(Source);
                if (Status < 0)
                {
                    BYTE bDelete = 1;
                    NtSetFileInfo(Dest, &bDelete, 1, 0xd);
                    XapiSetLastNTError(Status);
                }
                NtClose(Dest);
                return Status >= 0;
            }
        }
        NtClose(Source);
    }
    MmFreeSystemMemory(Buffer, BlockSize);
    XapiSetLastNTError(Status);
    return 0;
}
