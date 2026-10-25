#pragma once

#include "UnObjBas.h"

// an array of bits
class UBitArray : public UObject
{
    DECLARE_CLASS(UBitArray, UObject, 0, UObject)
public:
    UBitArray() {}
    // 0x000f43da. CT's signature. all bits start clear.
    explicit UBitArray(DWORD InNumBits);

    void Serialize(FArchive& Ar) override;

    // 0x000a6086
    UBOOL Get(DWORD Index) const { return (Bits[Index >> 5] & (1 << (Index & 31))) != 0; }
    // CT's name; always inlined on the xbox
    void Set(DWORD Index, UBOOL Value)
    {
        if (Value)
            Bits[Index >> 5] |= 1 << (Index & 31);
        else
            Bits[Index >> 5] &= ~(1 << (Index & 31));
    }
    // 0x000f3d92. CT's name.
    void Clear();

    TArray<DWORD> Bits;
    INT           NumBits;
};

// a square or rectangular bit matrix stored row by row
class UBitArray2D : public UBitArray
{
    DECLARE_CLASS(UBitArray2D, UBitArray, 0, UObject)
public:
    UBitArray2D() {}
    // 0x000f4433. CT's signature.
    UBitArray2D(DWORD Rows, DWORD Columns) : UBitArray(Rows * Columns), NumColumns(Columns) {}

    void Serialize(FArchive& Ar) override;

    // CT's names
    UBOOL Get(DWORD Row, DWORD Column) const { return UBitArray::Get(NumColumns * Row + Column); }
    void Set(DWORD Row, DWORD Column, UBOOL Value) { UBitArray::Set(NumColumns * Row + Column, Value); }

    // 0x000a60ac. logs each row as a line of 0s and 1s.
    void DebugPrint();

    INT NumColumns;
};
