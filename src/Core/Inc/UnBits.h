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

// 0x00168426. copies bits between byte arrays, either end at any bit offset.
void appBitsCpy(BYTE* Dest, INT DestBit, const BYTE* Src, INT SrcBit, INT BitCount);

// writes bits into a fixed size buffer; going past the end flags an error. xbox vtable 0x003cdb98.
class FBitWriter : public FArchive
{
    friend class FBitWriterMark;
public:
    // 0x00168968
    explicit FBitWriter(INT InMaxBits);

    // 0x001686ac
    void Serialize(void* Src, INT LengthBytes) override;
    // 0x00168654
    void SerializeBits(void* Src, INT LengthBits) override;
    // 0x001686df
    void SerializeInt(DWORD& Value, DWORD Max) override;
    // 0x00168743
    void WriteInt(DWORD Value, DWORD Max);
    // 0x001687a5
    void WriteBit(BYTE In);

    // 0x00168905
    BYTE* GetData() { return Buffer.GetData(); }
    INT GetNumBits() const { return Num; }
    // 0x001683b9
    INT GetNumBytes() const { return (Num + 7) >> 3; }
    INT GetMaxBits() const { return Max; }
    // 0x001683c3
    void SetOverflowed() { ArIsError = 1; }

private:
    TArray<BYTE> Buffer; // 0x20
    INT          Num;    // 0x28
    INT          Max;    // 0x2c
};

// remembers a writer's position so writing can be undone
class FBitWriterMark
{
public:
    FBitWriterMark() : Overflowed(0), Num(0) {}
    explicit FBitWriterMark(FBitWriter& Writer) : Overflowed(Writer.ArIsError), Num(Writer.Num) {}
    INT GetNumBits() const { return Num; }
    // 0x001687da
    void Pop(FBitWriter& Writer);

private:
    UBOOL Overflowed;
    INT   Num;
};

// reads bits from a buffer; going past the end flags an error. xbox vtable 0x003cdb30.
class FBitReader : public FArchive
{
public:
    // 0x001689e1
    explicit FBitReader(const BYTE* Src = nullptr, INT CountBits = 0);

    // 0x00168909. takes its bits from another reader.
    void SetData(FBitReader& Src, INT CountBits);
    // 0x001683fb
    void Serialize(void* Dest, INT LengthBytes) override { SerializeBits(Dest, LengthBytes * 8); }
    // 0x00168840
    void SerializeBits(void* Dest, INT LengthBits) override;
    // 0x001688b3
    void SerializeInt(DWORD& Value, DWORD Max) override;
    // 0x001683c8
    DWORD ReadInt(DWORD Max)
    {
        DWORD Value = 0;
        SerializeInt(Value, Max);
        return Value;
    }
    // 0x001683e3
    BYTE ReadBit()
    {
        BYTE Bit = 0;
        SerializeBits(&Bit, 1);
        return Bit;
    }
    // 0x00168905
    BYTE* GetData() { return Buffer.GetData(); }
    // 0x0016840f
    UBOOL AtEnd() override { return ArIsError || Pos == Num; }
    void SetOverflowed() { ArIsError = 1; }
    INT GetNumBytes() const { return (Num + 7) >> 3; }
    INT GetNumBits() const { return Num; }
    INT GetPosBits() const { return Pos; }

private:
    TArray<BYTE> Buffer; // 0x20
    INT          Num;    // 0x28
    INT          Pos;    // 0x2c
};
