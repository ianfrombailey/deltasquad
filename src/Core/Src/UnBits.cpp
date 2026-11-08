#include "Core.h"

IMPLEMENT_CLASS(UBitArray, Core)
IMPLEMENT_CLASS(UBitArray2D, Core)

UBitArray::UBitArray(DWORD InNumBits)
    : NumBits(InNumBits)
{
    Bits.AddZeroed((InNumBits + 31) >> 5);
}

void UBitArray::Clear()
{
    for (INT i = 0; i < Bits.Num(); i++)
        Bits[i] = 0;
}

// 0x00025a88
void UBitArray::Serialize(FArchive& Ar)
{
    Super::Serialize(Ar);
    Ar << AR_INDEX(NumBits) << Bits;
}

// 0x00026ede
void UBitArray2D::Serialize(FArchive& Ar)
{
    Super::Serialize(Ar);
    Ar << AR_INDEX(NumColumns);
}

void UBitArray2D::DebugPrint()
{
    TCHAR Line[256];
    for (DWORD Row = 0; Row < static_cast<DWORD>(NumColumns); Row++)
    {
        DWORD Col;
        for (Col = 0; Col < static_cast<DWORD>(NumColumns); Col++)
            Line[Col] = Get(Row, Col) ? '1' : '0';
        Line[Col] = 0;
        GLog->Logf(TEXT("%s"), Line);
    }
}

namespace
{
    // 0x00432260
    const BYTE GBitMask[8] = { 1, 2, 4, 8, 16, 32, 64, 128 };
    // 0x00432268
    const BYTE GLowBits[8] = { 0, 1, 3, 7, 15, 31, 63, 127 };
}

void appBitsCpy(BYTE* Dest, INT DestBit, const BYTE* Src, INT SrcBit, INT BitCount)
{
    for (INT i = 0; i < BitCount; i++)
    {
        const INT From = SrcBit + i;
        const INT To = DestBit + i;
        if (Src[From >> 3] & GBitMask[From & 7])
            Dest[To >> 3] |= GBitMask[To & 7];
        else
            Dest[To >> 3] &= static_cast<BYTE>(~GBitMask[To & 7]);
    }
}

FBitWriter::FBitWriter(INT InMaxBits) : Num(0), Max(InMaxBits)
{
    Buffer.AddZeroed((InMaxBits + 7) >> 3);
    ArNetVer |= 0x80000000;
    ArIsSaving = 1;
    ArIsPersistent = 1;
}

void FBitWriter::Serialize(void* Src, INT LengthBytes)
{
    const INT Bits = LengthBytes * 8;
    if (Max < Num + Bits)
    {
        ArIsError = 1;
        return;
    }
    appBitsCpy(Buffer.GetData(), Num, static_cast<BYTE*>(Src), 0, Bits);
    Num += Bits;
}

void FBitWriter::SerializeBits(void* Src, INT LengthBits)
{
    if (Max < Num + LengthBits)
    {
        ArIsError = 1;
    }
    else if (LengthBits == 1)
    {
        if (*static_cast<BYTE*>(Src) & 1)
            Buffer[Num >> 3] |= GBitMask[Num & 7];
        Num++;
    }
    else
    {
        appBitsCpy(Buffer.GetData(), Num, static_cast<BYTE*>(Src), 0, LengthBits);
        Num += LengthBits;
    }
}

void FBitWriter::SerializeInt(DWORD& Value, DWORD InMax)
{
    WriteInt(Value, InMax);
}

void FBitWriter::WriteInt(DWORD Value, DWORD InMax)
{
    if (Max < static_cast<INT>(appCeilLogTwo(InMax)) + Num)
    {
        ArIsError = 1;
        return;
    }
    DWORD Accum = 0;
    for (DWORD Mask = 1; Mask && Accum + Mask < InMax; Mask *= 2)
    {
        if (Value & Mask)
        {
            Buffer[Num >> 3] += GBitMask[Num & 7];
            Accum += Mask;
        }
        Num++;
    }
}

void FBitWriter::WriteBit(BYTE In)
{
    if (Max < Num + 1)
    {
        ArIsError = 1;
    }
    else
    {
        if (In)
            Buffer[Num >> 3] |= GBitMask[Num & 7];
        Num++;
    }
}

void FBitWriterMark::Pop(FBitWriter& Writer)
{
    if (Num & 7)
        Writer.Buffer[Num >> 3] &= GLowBits[Num & 7];
    const INT Start = (Num + 7) >> 3;
    memset(Writer.Buffer.GetData() + Start, 0, ((Writer.Num + 7) >> 3) - Start);
    Writer.ArIsError = Overflowed != 0;
    Writer.Num = Num;
}

FBitReader::FBitReader(const BYTE* Src, INT CountBits) : Num(CountBits), Pos(0)
{
    const INT Bytes = (CountBits + 7) >> 3;
    Buffer.AddZeroed(Bytes);
    ArNetVer |= 0x80000000;
    ArIsLoading = 1;
    ArIsPersistent = 1;
    if (Src)
        memcpy(Buffer.GetData(), Src, Bytes);
}

void FBitReader::SetData(FBitReader& Src, INT CountBits)
{
    Num = CountBits;
    Pos = 0;
    ArIsError = 0;
    Buffer.Empty();
    Buffer.AddZeroed((CountBits + 7) >> 3);
    Src.SerializeBits(Buffer.GetData(), CountBits);
}

void FBitReader::SerializeBits(void* Dest, INT LengthBits)
{
    memset(Dest, 0, (LengthBits + 7) >> 3);
    if (Num < Pos + LengthBits)
    {
        ArIsError = 1;
    }
    else if (LengthBits == 1)
    {
        if (Buffer[Pos >> 3] & GBitMask[Pos & 7])
            *static_cast<BYTE*>(Dest) |= 1;
        Pos++;
    }
    else
    {
        appBitsCpy(static_cast<BYTE*>(Dest), 0, Buffer.GetData(), Pos, LengthBits);
        Pos += LengthBits;
    }
}

void FBitReader::SerializeInt(DWORD& Value, DWORD Max)
{
    Value = 0;
    for (DWORD Mask = 1; Mask && Value + Mask < Max; Mask *= 2)
    {
        if (Num <= Pos)
        {
            ArIsError = 1;
            return;
        }
        if (Buffer[Pos >> 3] & GBitMask[Pos & 7])
            Value |= Mask;
        Pos++;
    }
}
