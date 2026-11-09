// content signature checks. the xbox only; the port's content walk does not reach this.
#include "XGameClasses.h"
#include <string.h>

namespace
{
    typedef void* XHandle;
    const XHandle XInvalidHandle = reinterpret_cast<XHandle>(-1);
    enum { XFileAttributeDirectory = 0x10 };

    struct XFindData
    {
        DWORD Attributes;
        BYTE  Unknown4[0x28];
        TCHAR FileName[260];
    };

    // xapi calls, fatal until the port supplies them
    XHandle XLoadContentSignaturesEx(const TCHAR*) { NOT_DECOMPILED(0x0015e461); return XInvalidHandle; }
    void XCloseContentSignatures(XHandle) { NOT_DECOMPILED(0x0015e461); }
    UBOOL XLocateSignatureByName(XHandle, const TCHAR*, DWORD, DWORD, BYTE**, DWORD*) { NOT_DECOMPILED(0x0015e461); return 0; }
    UBOOL XCalculateContentSignature(const BYTE*, DWORD, BYTE*, DWORD*) { NOT_DECOMPILED(0x0015e461); return 0; }
    XHandle XFindFirstFile(const TCHAR*, XFindData*) { NOT_DECOMPILED(0x00019286); return XInvalidHandle; }
    UBOOL XFindNextFile(XHandle, XFindData*) { NOT_DECOMPILED(0x00019393); return 0; }
    XHandle XCreateFileRead(const TCHAR*) { NOT_DECOMPILED(0x00017462); return XInvalidHandle; }
    DWORD XGetFileSize(XHandle) { NOT_DECOMPILED(0x0015e461); return 0; }
    UBOOL XReadFile(XHandle, void*, DWORD, DWORD*) { NOT_DECOMPILED(0x0015e461); return 0; }
    void XCloseHandle(XHandle) { NOT_DECOMPILED(0x0015e461); }

    // checks one file against the folder's signature file
    UBOOL VerifyContentFile(XHandle Signatures, const TCHAR* Name, const FString& Directory)
    {
        XHandle File = XCreateFileRead(*(Directory + Name));
        if (File == XInvalidHandle)
            return 0;
        const DWORD Size = XGetFileSize(File);
        if (Size == 0)
        {
            XCloseHandle(File);
            return 0;
        }
        if (Size > 0x900000)
        {
            GLog->Logf(TEXT("File size is TOO FAT!"));
            XCloseHandle(File);
            return 0;
        }
        BYTE* Data = static_cast<BYTE*>(appMalloc(Size));
        UBOOL bGood = 0;
        DWORD Read = 0;
        if (Data && XReadFile(File, Data, Size, &Read))
        {
            BYTE* Stored = nullptr;
            DWORD StoredSize = 0x14;
            if (XLocateSignatureByName(Signatures, Name, 0, Size, &Stored, &StoredSize))
            {
                BYTE Calculated[0x14];
                DWORD CalculatedSize = 0x14;
                if (XCalculateContentSignature(Data, Read, Calculated, &CalculatedSize) && CalculatedSize == StoredSize
                    && memcmp(Calculated, Stored, CalculatedSize) == 0)
                    bGood = 1;
            }
        }
        XCloseHandle(File);
        appFree(Data);
        return bGood;
    }
}

// 0x0015e461. 1 when every file but the meta and image files matches its signature.
UBOOL VerifyContentFolder(const FString& Folder)
{
    XHandle Signatures = XLoadContentSignaturesEx(*Folder);
    if (Signatures == XInvalidHandle)
        return 0;

    FString Wildcard = Folder;
    Wildcard += TEXT("\\*.*");
    XFindData Find;
    XHandle Finder = XFindFirstFile(*Wildcard, &Find);
    // drops the *.*
    const FString Directory = Wildcard.Left(Wildcard.Len() - 3);
    if (Finder == XInvalidHandle)
    {
        XCloseContentSignatures(Signatures);
        return 0;
    }

    do
    {
        const UBOOL bSkipped = !appStricmp(Find.FileName, TEXT("contentmeta.xbx")) || !appStricmp(Find.FileName, TEXT("contentimage.xbx"))
            || (Find.Attributes & XFileAttributeDirectory) || appStrstr(Find.FileName, TEXT(".xcp"));
        if (bSkipped)
            continue;
        for (TCHAR* Char = Find.FileName; *Char; Char++)
            *Char = (*Char >= 'A' && *Char <= 'Z') ? *Char + 32 : *Char;
        if (appStrstr(Find.FileName, TEXT(".ctm")))
        {
            XHandle Touched = XCreateFileRead(*(Directory + Find.FileName));
            if (Touched != XInvalidHandle)
                XCloseHandle(Touched);
        }
        if (!VerifyContentFile(Signatures, Find.FileName, Directory))
        {
            XCloseHandle(Finder);
            XCloseContentSignatures(Signatures);
            return 0;
        }
    } while (XFindNextFile(Finder, &Find));

    XCloseHandle(Finder);
    XCloseContentSignatures(Signatures);
    return 1;
}
