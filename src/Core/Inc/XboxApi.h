#pragma once

#include "CoreTypes.h"

// the XAPI and kernel calls that Core's xbox code makes. the bodies are fatal stand-ins for now.
#define XBOX_PAGE_READONLY        0x02
#define XBOX_PAGE_READWRITE       0x04
#define XBOX_PAGE_WRITECOMBINE    0x400
#define XBOX_MEM_COMMIT           0x1000
#define XBOX_MEM_RESERVE          0x2000
#define XBOX_MEM_DECOMMIT         0x4000

void*  XboxVirtualAlloc(void* Address, DWORD Size, DWORD Type, DWORD Protect);
INT    XboxVirtualFree(void* Address, DWORD Size, DWORD Type);
void*  XboxHeapCreate(DWORD Options, DWORD InitialSize, DWORD MaximumSize);
INT    XboxHeapDestroy(void* Heap);
void*  XboxHeapAlloc(void* Heap, DWORD Flags, DWORD Size);
void*  XboxHeapReAlloc(void* Heap, DWORD Flags, void* Ptr, DWORD Size);
INT    XboxHeapFree(void* Heap, DWORD Flags, void* Ptr);
DWORD  XboxHeapSize(void* Heap, DWORD Flags, const void* Ptr);
void*  XboxPhysicalAlloc(DWORD Size, DWORD HighestAddress, DWORD Alignment, DWORD Protect);
void   XboxPhysicalFree(void* Ptr);
DWORD  XboxPhysicalSize(void* Ptr);
void   XboxPhysicalProtect(void* Ptr, DWORD Size, DWORD Protect);
DWORD  XboxQueryMemoryProtect(void* Ptr);
void   XboxInitializeCriticalSection(void* Section);
void   XboxEnterCriticalSection(void* Section);
void   XboxLeaveCriticalSection(void* Section);

struct FXboxMemoryStatus
{
    DWORD Length;
    DWORD MemoryLoad;
    DWORD TotalPhys;
    DWORD AvailPhys;
    DWORD TotalPageFile;
    DWORD AvailPageFile;
    DWORD TotalVirtual;
    DWORD AvailVirtual;
};

void   XboxGlobalMemoryStatus(FXboxMemoryStatus* Status);
DWORD  XboxLaunchNewImage(const char* Path, void* LaunchData);

// XAPI calls of the xbox client. fatal stand-ins, as above.
#define XBOX_ERROR_IO_PENDING 0x3e5

struct FXboxFeedback
{
    DWORD Status;
    void* Event;
    BYTE Reserved[58];
    _WORD LeftMotor;
    _WORD RightMotor;
};

struct FXboxFindData
{
    TCHAR Directory[260];
    TCHAR Name[260];
};

extern void* XboxGamepadDeviceTable;
void   XboxInitDevices(DWORD Count, void* Table);
DWORD  XboxInputSetState(void* Handle, FXboxFeedback* Feedback);
void   XboxInputClose(void* Handle);
struct FXboxInputState
{
    DWORD PacketNumber;
    _WORD Buttons;
    BYTE  AnalogButtons[8];
    SWORD ThumbLX;
    SWORD ThumbLY;
    SWORD ThumbRX;
    SWORD ThumbRY;
};
void   XboxGetDeviceChanges(void* DeviceType, DWORD* Inserted, DWORD* Removed);
void*  XboxInputOpen(void* DeviceType, DWORD Port, DWORD Slot, void* Params);
DWORD  XboxInputGetState(void* Handle, FXboxInputState* State);
DWORD  XboxGetVideoFlags();
DWORD  XboxDeleteSaveGame(const TCHAR* Root, const TCHAR* Name);
DWORD  XboxCreateSaveGame(const TCHAR* Root, const TCHAR* Name, DWORD Disposition, DWORD Flags, TCHAR* Path, DWORD MaxPath);
void*  XboxFindFirstSaveGame(const TCHAR* Root, FXboxFindData* Found);
INT    XboxFindNextSaveGame(void* Handle, FXboxFindData* Found);
INT    XboxFindClose(void* Handle);
INT    XboxGetDiskFreeSpace(const TCHAR* Path, QWORD* Free, QWORD* Total, QWORD* TotalFree);

// 0x0003b703, 0x0003b74f, 0x0003b78d. physical memory helpers that keep a running FMemCount.
struct FMemCount;
extern FMemCount GPhysicalMemCount;
void*  appPhysicalAlloc(DWORD Size, DWORD Alignment);
void   appPhysicalFree(void* Ptr, DWORD Size);
DWORD  appPhysicalSize(void* Ptr);

// 0x0003b629 to 0x0003b675
class FCriticalSection
{
public:
    void* Section;
    FCriticalSection();
    ~FCriticalSection();
    void Unlock();
};

class FScopeLock
{
public:
    FCriticalSection* Critical;
    explicit FScopeLock(FCriticalSection* InCritical);
    ~FScopeLock();
};
