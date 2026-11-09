#pragma once

class ULevel;

// creates and imports objects. subclasses provide one of the FactoryCreate forms.
class UFactory : public UObject
{
    DECLARE_CLASS(UFactory, UObject, CLASS_Abstract, UObject)
public:
    UFactory() {}
    void StaticConstructor();
    void Serialize(FArchive& Ar) override;

    virtual UObject* FactoryCreateText(ULevel* InLevel, UClass* Class, UObject* InOuter, FName Name, DWORD Flags, UObject* Context, const TCHAR* Type, const TCHAR*& Buffer, const TCHAR* BufferEnd, FFeedbackContext* Warn) { return nullptr; }
    virtual UObject* FactoryCreateBinary(UClass* Class, UObject* InOuter, FName Name, DWORD Flags, UObject* Context, const TCHAR* Type, const BYTE*& Buffer, const BYTE* BufferEnd, FFeedbackContext* Warn) { return nullptr; }
    virtual UObject* FactoryCreateNew(UClass* Class, UObject* InOuter, FName Name, DWORD Flags, UObject* Context, FFeedbackContext* Warn) { return nullptr; }

    static UObject* StaticImportObject(ULevel* InLevel, UClass* Class, UObject* InOuter, FName Name, DWORD Flags, const TCHAR* Filename, UObject* Context, UFactory* Factory, const TCHAR* Parms, FFeedbackContext* Warn);

    UClass*         SupportedClass = nullptr;
    UClass*         ContextClass = nullptr;
    FString         Description;
    FString         InContextCommand;
    FString         OutOfContextCommand;
    TArray<FString> Formats;
    BITFIELD        bCreateNew : 1;
    BITFIELD        bShowPropertySheet : 1;
    BITFIELD        bShowCategories : 1;
    BITFIELD        bText : 1;
    BITFIELD        bMulti : 1;
    INT             AutoPriority = 0;
};

class UTextBufferFactory : public UFactory
{
    DECLARE_CLASS(UTextBufferFactory, UFactory, 0, UObject)
public:
    UTextBufferFactory() {}
    void StaticConstructor();
    UObject* FactoryCreateText(ULevel* InLevel, UClass* Class, UObject* InOuter, FName Name, DWORD Flags, UObject* Context, const TCHAR* Type, const TCHAR*& Buffer, const TCHAR* BufferEnd, FFeedbackContext* Warn) override;
};
