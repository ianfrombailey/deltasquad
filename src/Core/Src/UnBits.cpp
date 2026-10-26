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
