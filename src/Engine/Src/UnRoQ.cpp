// the RoQ movie decoder. the xbox reads with stdio; here it goes through the file manager so paths behave like every other file.
#include <cstdlib>
#include <cstring>
#include "EngineClasses.h"
#include "UnEngineGlobals.h"
#include "UnMovie.h"

struct FRoQData
{
    FArchive* File;
    INT       BufferSize;
    BYTE*     Buffer;
    BYTE      Cells2[256][6];
    INT       Cells4[256][4];
    SWORD     SoundTable[256];
    INT       FirstFrameOffset;
    INT       CurrentOffset;
    INT*      FrameOffsets;
    DWORD     NumFrames;
    INT       AudioSize;
    INT       Width;
    INT       Height;
    DWORD     CurrentFrame;
    INT       AudioChannels;
    BYTE*     Y[2];
    BYTE*     U[2];
    BYTE*     V[2];
    DWORD     Duration;
    UBOOL     bAtEnd;
};

static INT ReadByte(FRoQData* RoQ)
{
    if (RoQ->File->Tell() >= RoQ->File->TotalSize())
    {
        RoQ->bAtEnd = 1;
        return -1;
    }
    BYTE Value = 0;
    RoQ->File->Serialize(&Value, 1);
    return Value;
}

// 0x0019c020
static DWORD ReadWord(FRoQData* RoQ)
{
    const DWORD Low = ReadByte(RoQ);
    const DWORD High = ReadByte(RoQ);
    return ((High & 0xff) << 8) | (Low & 0xff);
}

// 0x0019c050
static DWORD ReadLong(FRoQData* RoQ)
{
    const DWORD A = ReadByte(RoQ);
    const DWORD B = ReadByte(RoQ);
    const DWORD C = ReadByte(RoQ);
    const DWORD D = ReadByte(RoQ);
    return (D << 24) | (A & 0xff) | ((B & 0xff) << 8) | ((C & 0xff) << 16);
}

// 0x0019be80. 0 on success; indexes the frames and finds the size of the picture.
static INT ReadHeader(FRoQData* RoQ)
{
    RoQ->NumFrames = 0;
    RoQ->AudioSize = 0;
    RoQ->AudioChannels = 0;
    RoQ->FrameOffsets = nullptr;
    RoQ->BufferSize = 0;
    DWORD Capacity = 0;

    const DWORD Id = ReadWord(RoQ);
    const INT Size = ReadLong(RoQ);
    const DWORD Fps = ReadWord(RoQ);
    if (Id != 0x1084 && Size != -1 && Fps != 0x1e)
    {
        GLog->Logf(TEXT("Not an RoQ file."));
        return 1;
    }

    RoQ->FirstFrameOffset = RoQ->File->Tell();
    while (!RoQ->bAtEnd)
    {
        const INT ChunkOffset = RoQ->File->Tell();
        const DWORD ChunkId = ReadWord(RoQ);
        const INT ChunkSize = ReadLong(RoQ);
        ReadWord(RoQ);
        if (RoQ->BufferSize < ChunkSize)
            RoQ->BufferSize = ChunkSize;
        if (RoQ->bAtEnd)
            return 0;

        if (ChunkId == 0x1001)
        {
            RoQ->Width = ReadWord(RoQ);
            RoQ->Height = ReadWord(RoQ);
            ReadWord(RoQ);
            ReadWord(RoQ);
            continue;
        }
        if (ChunkId == 0x1011)
        {
            RoQ->NumFrames++;
            if (Capacity < RoQ->NumFrames)
            {
                Capacity += 5000;
                RoQ->FrameOffsets = static_cast<INT*>(std::realloc(RoQ->FrameOffsets, Capacity * sizeof(INT) + sizeof(INT)));
                if (!RoQ->FrameOffsets)
                    return 1;
            }
            // the first entry is left unused, as on the xbox
            RoQ->FrameOffsets[RoQ->NumFrames] = ChunkOffset;
        }
        else if (ChunkId == 0x1020 || ChunkId == 0x1021)
        {
            RoQ->AudioChannels = ChunkId == 0x1020 ? 1 : 2;
            RoQ->AudioSize += ChunkSize;
        }
        RoQ->File->Seek(RoQ->File->Tell() + ChunkSize);
    }
    return 0;
}

// 0x0019c0a0
static void CloseRoQ(FRoQData* RoQ)
{
    if (!RoQ)
        return;
    delete RoQ->File;
    for (INT i = 0; i < 2; i++)
    {
        std::free(RoQ->Y[i]);
        std::free(RoQ->U[i]);
        std::free(RoQ->V[i]);
    }
    std::free(RoQ->Buffer);
    std::free(RoQ->FrameOffsets);
    std::free(RoQ);
}

// 0x0019bce0
static FRoQData* OpenRoQ(const TCHAR* Filename)
{
    FArchive* File = GFileManager->CreateFileReader(Filename);
    if (!File)
    {
        GLog->Logf(TEXT("Error opening %s"), Filename);
        return nullptr;
    }

    FRoQData* RoQ = static_cast<FRoQData*>(std::calloc(1, sizeof(FRoQData)));
    if (!RoQ)
    {
        GLog->Logf(TEXT("Error allocating memory."));
        delete File;
        return nullptr;
    }
    RoQ->File = File;
    if (ReadHeader(RoQ))
    {
        CloseRoQ(RoQ);
        return nullptr;
    }

    RoQ->Duration = RoQ->NumFrames * 1000 / 30;
    for (INT i = 0; i < 128; i++)
    {
        RoQ->SoundTable[i] = static_cast<SWORD>(i * i);
        RoQ->SoundTable[i + 128] = static_cast<SWORD>(-(i * i));
    }

    const INT PixelCount = RoQ->Width * RoQ->Height;
    for (INT i = 0; i < 2; i++)
    {
        RoQ->Y[i] = static_cast<BYTE*>(std::calloc(PixelCount, 1));
        RoQ->U[i] = static_cast<BYTE*>(std::calloc(PixelCount / 4, 1));
        RoQ->V[i] = static_cast<BYTE*>(std::calloc(PixelCount / 4, 1));
        if (!RoQ->Y[i] || !RoQ->U[i] || !RoQ->V[i])
        {
            GLog->Logf(TEXT("Memory allocation error."));
            CloseRoQ(RoQ);
            return nullptr;
        }
    }

    RoQ->BufferSize *= 2;
    RoQ->Buffer = static_cast<BYTE*>(std::calloc(RoQ->BufferSize, 1));
    if (!RoQ->Buffer)
    {
        GLog->Logf(TEXT("Memory allocation error."));
        CloseRoQ(RoQ);
        return nullptr;
    }
    RoQ->CurrentOffset = RoQ->FirstFrameOffset;
    RoQ->CurrentFrame = 0;
    return RoQ;
}

// 0x0019c7c0. a 2x2 cell.
static void ApplyCell2(FRoQData* RoQ, INT X, INT Y, const BYTE* Cell)
{
    BYTE* Luma = RoQ->Y[0] + RoQ->Width * Y + X;
    Luma[0] = Cell[0];
    Luma[1] = Cell[1];
    Luma[RoQ->Width] = Cell[2];
    Luma[RoQ->Width + 1] = Cell[3];
    const INT Half = RoQ->Width / 2;
    RoQ->U[0][Half * (Y / 2) + X / 2] = Cell[4];
    RoQ->V[0][Half * (Y / 2) + X / 2] = Cell[5];
}

// 0x0019c860. a 2x2 cell doubled to 4x4.
static void ApplyCell4(FRoQData* RoQ, INT X, INT Y, const BYTE* Cell)
{
    const INT Pitch = RoQ->Width;
    BYTE* Luma = RoQ->Y[0] + Pitch * Y + X;
    const INT Half = Pitch / 2;
    BYTE* ChromaU = RoQ->U[0] + X / 2 + (Y / 2) * Half;
    BYTE* ChromaV = RoQ->V[0] + X / 2 + (Y / 2) * Half;
    for (INT Row = 0; Row < 4; Row++)
    {
        const BYTE Left = Row < 2 ? Cell[0] : Cell[2];
        const BYTE Right = Row < 2 ? Cell[1] : Cell[3];
        Luma[0] = Left;
        Luma[1] = Left;
        Luma[2] = Right;
        Luma[3] = Right;
        Luma += Pitch;
    }
    ChromaU[0] = ChromaU[1] = ChromaU[Half] = ChromaU[Half + 1] = Cell[4];
    ChromaV[0] = ChromaV[1] = ChromaV[Half] = ChromaV[Half + 1] = Cell[5];
}

// copies a block from the previous frame. the two sizes of block share this: 0x0019c970 and 0x0019cae0.
static void MotionBlock(FRoQData* RoQ, INT X, INT Y, DWORD Motion, signed char MeanX, signed char MeanY, INT Size)
{
    const INT SourceX = (X - ((Motion & 0xff) >> 4)) - MeanX;
    const INT SourceY = ((Y - (Motion & 0xf)) - MeanY) + 8;
    const INT Pitch = RoQ->Width;
    BYTE* Dest = RoQ->Y[0] + Pitch * Y + X;
    const BYTE* Source = RoQ->Y[1] + Pitch * SourceY + SourceX + 8;
    for (INT Row = 0; Row < Size; Row++)
    {
        std::memcpy(Dest, Source, Size);
        Dest += Pitch;
        Source += Pitch;
    }

    const INT Half = Pitch / 2;
    const INT HalfSize = Size / 2;
    const INT ChromaY = SourceY / 2;
    const INT ChromaX = (SourceX + 9) / 2;
    BYTE* DestU = RoQ->U[0] + (Y / 2) * Half + X / 2;
    const BYTE* SourceU = RoQ->U[1] + ChromaY * Half + ChromaX;
    BYTE* DestV = RoQ->V[0] + (Y / 2) * Half + X / 2;
    const BYTE* SourceV = RoQ->V[1] + ChromaY * Half + ChromaX;
    for (INT Row = 0; Row < HalfSize; Row++)
    {
        std::memcpy(DestU, SourceU, HalfSize);
        std::memcpy(DestV, SourceV, HalfSize);
        DestU += Half;
        SourceU += Half;
        DestV += Half;
        SourceV += Half;
    }
}

namespace
{
    // the two bit codes that steer the blocks of a frame, read in sixteen bit groups
    struct FCodeReader
    {
        const BYTE* Data;
        DWORD&      Pos;
        INT         Remaining;
        INT         Bits;

        INT Next()
        {
            if (Remaining < 0)
            {
                Bits = Data[Pos] | (Data[Pos + 1] << 8);
                Pos += 2;
                Remaining = 7;
            }
            const INT Code = (Bits >> (Remaining * 2)) & 3;
            Remaining--;
            return Code;
        }
    };
}

// 0x0019c120. 1 when a frame was decoded.
static UBOOL DecodeFrame(FRoQData* RoQ)
{
    FArchive* File = RoQ->File;
    File->Seek(RoQ->CurrentOffset);
    RoQ->bAtEnd = 0;

    DWORD ChunkId = 0;
    DWORD Size = 0;
    DWORD Arg = 0;
    while (!RoQ->bAtEnd)
    {
        ChunkId = ReadWord(RoQ);
        Size = ReadLong(RoQ);
        Arg = ReadWord(RoQ);
        if (RoQ->bAtEnd || ChunkId == 0x1011)
            break;
        if (ChunkId != 0x1002)
        {
            File->Seek(File->Tell() + static_cast<INT>(Size));
            continue;
        }

        INT Num2 = Arg >> 8;
        if (Num2 == 0)
            Num2 = 0x100;
        INT Num4 = Arg & 0xff;
        if (Num4 == 0 && static_cast<DWORD>(Num2 * 6) < Size)
            Num4 = 0x100;
        for (INT i = 0; i < Num2; i++)
            for (INT j = 0; j < 6; j++)
                RoQ->Cells2[i][j] = static_cast<BYTE>(ReadByte(RoQ));
        for (INT i = 0; i < Num4; i++)
            for (INT j = 0; j < 4; j++)
                RoQ->Cells4[i][j] = ReadByte(RoQ);
    }

    if (ChunkId != 0x1011 || RoQ->bAtEnd)
    {
        RoQ->CurrentOffset = File->Tell();
        return 0;
    }

    RoQ->CurrentFrame++;
    if (static_cast<DWORD>(RoQ->BufferSize) < Size)
    {
        // doubles once, without checking that is enough, as on the xbox
        RoQ->BufferSize *= 2;
        std::free(RoQ->Buffer);
        RoQ->Buffer = static_cast<BYTE*>(std::calloc(RoQ->BufferSize, 1));
        if (!RoQ->Buffer)
        {
            GLog->Logf(TEXT("Memory allocation error."));
            return -1;
        }
    }
    File->Serialize(RoQ->Buffer, Size);

    const BYTE* Data = RoQ->Buffer;
    const signed char MeanX = static_cast<signed char>(Arg >> 8);
    const signed char MeanY = static_cast<signed char>(Arg);
    DWORD Pos = 0;
    FCodeReader Codes{ Data, Pos, -1, 0 };
    INT RowX = 0;
    INT RowY = 0;
    while (Size != 0)
    {
        for (INT BlockY = RowY; BlockY < RowY + 0x10; BlockY += 8)
        {
            for (INT BlockX = RowX; BlockX < RowX + 0x10; BlockX += 8)
            {
                switch (Codes.Next())
                {
                case 0:
                    break;
                case 1:
                    MotionBlock(RoQ, BlockX, BlockY, Data[Pos++], MeanX, MeanY, 8);
                    break;
                case 2:
                {
                    const INT* Cell = RoQ->Cells4[Data[Pos++]];
                    ApplyCell4(RoQ, BlockX, BlockY, RoQ->Cells2[Cell[0]]);
                    ApplyCell4(RoQ, BlockX + 4, BlockY, RoQ->Cells2[Cell[1]]);
                    ApplyCell4(RoQ, BlockX, BlockY + 4, RoQ->Cells2[Cell[2]]);
                    ApplyCell4(RoQ, BlockX + 4, BlockY + 4, RoQ->Cells2[Cell[3]]);
                    break;
                }
                case 3:
                    for (INT Sub = 0; Sub < 4; Sub++)
                    {
                        const INT SubX = (Sub & 1) ? BlockX + 4 : BlockX;
                        const INT SubY = (Sub & 2) ? BlockY + 4 : BlockY;
                        const INT Code = Codes.Next();
                        if (Code == 1)
                        {
                            MotionBlock(RoQ, SubX, SubY, Data[Pos++], MeanX, MeanY, 4);
                        }
                        else if (Code == 2)
                        {
                            const INT* Cell = RoQ->Cells4[Data[Pos++]];
                            ApplyCell2(RoQ, SubX, SubY, RoQ->Cells2[Cell[0]]);
                            ApplyCell2(RoQ, SubX + 2, SubY, RoQ->Cells2[Cell[1]]);
                            ApplyCell2(RoQ, SubX, SubY + 2, RoQ->Cells2[Cell[2]]);
                            ApplyCell2(RoQ, SubX + 2, SubY + 2, RoQ->Cells2[Cell[3]]);
                        }
                        else if (Code == 3)
                        {
                            ApplyCell2(RoQ, SubX, SubY, RoQ->Cells2[Data[Pos]]);
                            ApplyCell2(RoQ, SubX + 2, SubY, RoQ->Cells2[Data[Pos + 1]]);
                            ApplyCell2(RoQ, SubX, SubY + 2, RoQ->Cells2[Data[Pos + 2]]);
                            ApplyCell2(RoQ, SubX + 2, SubY + 2, RoQ->Cells2[Data[Pos + 3]]);
                            Pos += 4;
                        }
                    }
                    break;
                }
            }
        }

        RowX += 0x10;
        if (RoQ->Width <= RowX)
        {
            RowX -= RoQ->Width;
            RowY += 0x10;
        }
        if (RowY >= RoQ->Height || Pos >= Size)
            break;
    }

    RoQ->CurrentOffset = File->Tell();
    const INT PixelCount = RoQ->Width * RoQ->Height;
    if (RoQ->CurrentFrame == 1)
    {
        std::memcpy(RoQ->Y[1], RoQ->Y[0], PixelCount);
        std::memcpy(RoQ->U[1], RoQ->U[0], PixelCount / 4);
        std::memcpy(RoQ->V[1], RoQ->V[0], PixelCount / 4);
        return 1;
    }
    Exchange(RoQ->Y[0], RoQ->Y[1]);
    Exchange(RoQ->U[0], RoQ->U[1]);
    Exchange(RoQ->V[0], RoQ->V[1]);
    return 1;
}

FRoQMovie::FRoQMovie(const FString& Filename, INT InFrameRate)
    : FrameRate(InFrameRate)
{
    RoQ = OpenRoQ(*Filename);
}

FRoQMovie::~FRoQMovie()
{
    if (RoQ)
    {
        CloseRoQ(RoQ);
        RoQ = nullptr;
    }
}

UBOOL FRoQMovie::Play(UBOOL LoopMovie)
{
    if (!RoQ)
        return 0;
    RoQ->CurrentFrame = 0;
    RoQ->CurrentOffset = RoQ->FirstFrameOffset;
    DecodeFrame(RoQ);
    bPlaying = 1;
    bStopAtEnd = !LoopMovie;
    Pause(0);
    StartTime = appSeconds();
    return 1;
}

void FRoQMovie::Pause(UBOOL bPause)
{
    if (!bPaused)
    {
        if (bPause)
            PauseTime = appSeconds();
    }
    else if (!bPause)
    {
        StartTime = (appSeconds() - PauseTime) + StartTime;
    }
    bPaused = bPause;
}

INT FRoQMovie::GetWidth()
{
    return RoQ ? RoQ->Width : 0;
}

INT FRoQMovie::GetHeight()
{
    return RoQ ? RoQ->Height : 0;
}

void FRoQMovie::PreRender(void* RenderTarget, INT PosX, INT PosY)
{
    if (!RoQ)
        return;
    const DWORD Wanted = static_cast<DWORD>((appSeconds() - StartTime) * FrameRate);
    if (!bPaused && RoQ->CurrentFrame < Wanted)
        DecodeFrame(RoQ);
    if (RoQ->CurrentFrame < RoQ->NumFrames)
        return;
    if (bStopAtEnd)
    {
        StopNow();
        return;
    }
    RoQ->CurrentFrame = 0;
    RoQ->CurrentOffset = RoQ->FirstFrameOffset;
    StartTime = appSeconds();
}

static BYTE ClampFixed(INT Value)
{
    if (Value >= 0x1000000)
        return 0xff;
    if (Value < 0x10000)
        return 0;
    return static_cast<BYTE>(Value >> 16);
}

void FRoQMovie::RenderToRGBAArray(BYTE* Pixels)
{
    PreRender(Pixels, 0, 0);
    if (!bPlaying || !Pixels)
        return;

    const BYTE* Luma = RoQ->Y[0];
    const BYTE* ChromaU = RoQ->U[0];
    const BYTE* ChromaV = RoQ->V[0];
    BYTE* Row = Pixels;
    for (INT Y = 0; Y < RoQ->Height; Y++)
    {
        BYTE* Out = Row;
        for (INT X = 0; X < RoQ->Width / 2; X++)
        {
            const INT Y0 = Luma[0] << 16;
            const INT Y1 = Luma[1] << 16;
            Luma += 2;
            const INT U = ChromaU[X] - 0x80;
            const INT V = ChromaV[X] - 0x80;
            const INT Blue = U * 0x1c5a2;
            const INT Red = V * 0x166e9;
            const INT Green = V * -0xb6d2 + U * -0x581a;
            Out[0] = ClampFixed(Y0 + Blue);
            Out[1] = ClampFixed(Y0 + Green);
            Out[2] = ClampFixed(Y0 + Red);
            Out[4] = ClampFixed(Y1 + Blue);
            Out[5] = ClampFixed(Y1 + Green);
            Out[6] = ClampFixed(Y1 + Red);
            Out += 8;
        }
        if (Y & 1)
        {
            ChromaU += RoQ->Width / 2;
            ChromaV += RoQ->Width / 2;
        }
        Row += RoQ->Width * 4;
    }
}
