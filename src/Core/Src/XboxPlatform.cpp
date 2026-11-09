// small xbox platform calls. the port has its own; nothing calls these yet.
#include "Core.h"
#include "XboxApi.h"
#include "UnMath.h"

// 0x0003b4c9
const TCHAR* appGetSystemErrorMessageXbox()
{
    return TEXT("appGetSystemErrorMessage not implemented on X-box");
}

// 0x0003b6ab
const TCHAR* appComputerNameXbox()
{
    return TEXT("Xbox");
}

// 0x0003b6b1
const TCHAR* appUserNameXbox()
{
    return TEXT("Xbox User");
}

// 0x0003b6b7
void appCpuidXbox(INT Leaf, DWORD* A, DWORD* B, DWORD* C, DWORD* D)
{
    *A = *B = *C = *D = 0;
#if defined(__i386__) || defined(__x86_64__)
    __asm__ __volatile__("cpuid" : "=a"(*A), "=b"(*B), "=c"(*D), "=d"(*C) : "0"(Leaf));
#else
    (void)Leaf;
#endif
}

// 0x0003c361
void appSetBaseDirXbox(const FString& Dir)
{
    appStrcpy(const_cast<TCHAR*>(appBaseDir()), *Dir);
}

// 0x0003c37f. the sort callback of the MEMSTAT lists.
INT CompareFStrings(const FString* const* A, const FString* const* B)
{
    return appStricmp(***A, ***B);
}

// the tails of appPlatformInit 0x0003df75: 0x0003e4f5, 0x0003e522, 0x0003e602 and 0x0003e637
void appLogPlatformInfoXbox(FString& CpuString, UBOOL bCpuFound, UBOOL bHasTimestamp, DOUBLE CyclesPerSecond, DOUBLE OneOverMillion)
{
    DOUBLE SecondsPerCycle = 1.0;
    if (!bCpuFound)
    {
        GLog->Logf(NAME_Init, TEXT("Couldn't detect CPU: Probably 486 or non-Intel processor"));
        CpuString = TEXT("Unknown CPU");
    }
    if (bHasTimestamp)
    {
        SecondsPerCycle = 1.0 / CyclesPerSecond;
        const INT Mhz = appRound(static_cast<FLOAT>(OneOverMillion / SecondsPerCycle));
        CpuString += FString::Printf(TEXT(" @ %i MHz"), Mhz);
        GLog->Logf(NAME_Init, TEXT("CPU%s"), *CpuString);
    }
    else
    {
        GLog->Logf(NAME_Init, TEXT("Timestamp not supported (Possibly 486 or Cyrix processor)"));
        CpuString = TEXT(" Unknown clock");
    }

    FLOAT OverrideMhz = 0.f;
    if (Parse(appCmdLine(), TEXT("CPUSPEED="), OverrideMhz))
    {
        SecondsPerCycle = OneOverMillion / OverrideMhz;
        GLog->Logf(NAME_Init, TEXT("CPU Speed Overridden=%f MHz"), OneOverMillion / SecondsPerCycle);
        const INT Mhz = appRound(static_cast<FLOAT>(OneOverMillion / SecondsPerCycle));
        CpuString += FString::Printf(TEXT(" @ %i MHz"), Mhz);
        GLog->Logf(NAME_Init, TEXT("CPU Speed Overridden %s"), *CpuString);
    }

    FXboxMemoryStatus Status;
    XboxGlobalMemoryStatus(&Status);
    GLog->Logf(NAME_Init, TEXT("Memory total: Phys=%iK Pagef=%iK Virt=%iK"), Status.TotalPhys >> 10, Status.TotalPageFile >> 10, Status.TotalVirtual >> 10);
    CpuString += FString::Printf(TEXT(" with %iMB RAM"), Status.TotalPhys >> 20);
}
