#include "Core.h"
#include "UnZlib.h"

// the xbox's fast path through CopyFile (0x000132ff) and its read-only flag calls have no use on the port,
// so every copy takes the archive loop below.
// 0x000132ff, 0x000119d9
INT FFileManager::Copy(const TCHAR* DestName, const TCHAR* SrcName, UBOOL Replace, UBOOL EvenIfReadOnly, UBOOL Attributes, INT Compress, FCopyProgress* Progress)
{
    GLog->Logf(TEXT("Copying [%s] to [%s]"), SrcName, DestName);

    if (Progress && !Progress->Poll(0.f))
        return 6;

    FString Dest(DestName);
    FString Src(SrcName);
    if (Compress == 1)
        Dest = Dest + TEXT(".uz2");
    else if (Compress == 2)
        Src = Src + TEXT(".uz2");

    INT Result = 0;
    FArchive* Reader = CreateFileReader(*Src, 0, GLogDetail);
    if (!Reader)
    {
        Result = 2;
    }
    else
    {
        const INT Size = Reader->TotalSize();
        FArchive* Writer = CreateFileWriter(*Dest, (Replace ? 0 : FILEWRITE_NoReplaceExisting) | (EvenIfReadOnly ? FILEWRITE_EvenIfReadOnly : 0), GLogDetail);
        if (!Writer)
        {
            Result = 3;
        }
        else
        {
            BYTE Buffer[0x8000];
            BYTE Compressed[0x8148];
            INT Percent = 0;
            if (Compress == 0)
            {
                for (INT Total = 0; Total < Size; Total += 0x8000)
                {
                    INT Count = Min(Size - Total, 0x8000);
                    Reader->Serialize(Buffer, Count);
                    if (Reader->IsError())
                    {
                        Result = 2;
                        break;
                    }
                    Writer->Serialize(Buffer, Count);
                    if (Writer->IsError())
                    {
                        Result = 3;
                        break;
                    }
                    INT NewPercent = Total * 100 / Size;
                    if (Progress && Percent != NewPercent && !Progress->Poll(NewPercent * 0.01f))
                    {
                        Result = 6;
                        break;
                    }
                    Percent = NewPercent;
                }
            }
            else if (Compress == 1)
            {
                for (INT Total = 0; Total < Size; Total += 0x8000)
                {
                    INT Count = Min(Size - Total, 0x8000);
                    Reader->Serialize(Buffer, Count);
                    if (Reader->IsError())
                    {
                        Result = 2;
                        break;
                    }
                    DWORD CompressedSize = sizeof(Compressed);
                    if (ZlibCompress(Compressed, &CompressedSize, Buffer, Count) != 0)
                    {
                        Result = 4;
                        break;
                    }
                    Writer->Serialize(&CompressedSize, sizeof(CompressedSize));
                    Writer->Serialize(&Count, sizeof(Count));
                    Writer->Serialize(Compressed, CompressedSize);
                    if (Writer->IsError())
                    {
                        Result = 3;
                        break;
                    }
                    INT NewPercent = Total * 100 / Size;
                    if (Progress && Percent != NewPercent && !Progress->Poll(NewPercent * 0.01f))
                    {
                        Result = 6;
                        break;
                    }
                    Percent = NewPercent;
                }
            }
            else if (Compress == 2)
            {
                while (!Reader->AtEnd())
                {
                    DWORD CompressedSize, UncompressedSize;
                    Reader->Serialize(&CompressedSize, sizeof(CompressedSize));
                    Reader->Serialize(&UncompressedSize, sizeof(UncompressedSize));
                    if (CompressedSize > sizeof(Compressed) || UncompressedSize > sizeof(Buffer))
                    {
                        Result = 5;
                        break;
                    }
                    Reader->Serialize(Compressed, CompressedSize);
                    if (Reader->IsError())
                    {
                        Result = 2;
                        break;
                    }
                    if (ZlibUncompress(Buffer, &UncompressedSize, Compressed, CompressedSize) != 0)
                    {
                        Result = 5;
                        break;
                    }
                    Writer->Serialize(Buffer, UncompressedSize);
                    if (Writer->IsError())
                    {
                        Result = 3;
                        break;
                    }
                    INT NewPercent = Reader->Tell() * 100 / Size;
                    if (Progress && Percent != NewPercent && !Progress->Poll(NewPercent * 0.01f))
                    {
                        Result = 6;
                        break;
                    }
                    Percent = NewPercent;
                }
            }
            if (Result == 0 && !Writer->Close())
                Result = 3;
            delete Writer;
            if (Result != 0)
                Delete(*Dest, 0, 0);
            else if (!Reader->Close())
                Result = 2;
        }
        delete Reader;
    }

    if (Progress && Result == 0 && !Progress->Poll(1.f))
        Result = 6;
    return Result;
}
