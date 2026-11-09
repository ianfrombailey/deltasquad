#include "Core.h"

#define CPP_PROPERTY(Name) static_cast<INT>(reinterpret_cast<BYTE*>(&this->Name) - reinterpret_cast<BYTE*>(static_cast<UObject*>(this)))

IMPLEMENT_CLASS(UFactory, Core)
IMPLEMENT_CLASS(UTextBufferFactory, Core)

// 0x000b65d9
void UFactory::StaticConstructor()
{
    new(GetClass(), TEXT("Description"), RF_Public) UStrProperty(CPP_PROPERTY(Description), TEXT(""), 0);
    new(GetClass(), TEXT("InContextCommand"), RF_Public) UStrProperty(CPP_PROPERTY(InContextCommand), TEXT(""), 0);
    new(GetClass(), TEXT("OutOfContextCommand"), RF_Public) UStrProperty(CPP_PROPERTY(OutOfContextCommand), TEXT(""), 0);
    UArrayProperty* FormatsProperty = new(GetClass(), TEXT("Formats"), RF_Public) UArrayProperty(CPP_PROPERTY(Formats), TEXT(""), 0);
    FormatsProperty->Inner = new(FormatsProperty, NAME_None, RF_Public) UStrProperty;
}

// 0x000b65a4
void UFactory::Serialize(FArchive& Ar)
{
    UObject::Serialize(Ar);
    if (!Ar.IsLoading() && !Ar.IsSaving())
        Ar << SupportedClass << ContextClass;
}

// 0x000b6858. the context argument is never read: every create call passes null.
UObject* UFactory::StaticImportObject(ULevel* InLevel, UClass* Class, UObject* InOuter, FName Name, DWORD Flags, const TCHAR* Filename, UObject* Context, UFactory* Factory, const TCHAR* Parms, FFeedbackContext* Warn)
{
    TArray<UFactory*> Factories;
    if (Factory)
    {
        Factories.AddItem(Factory);
    }
    else
    {
        for (INT i = 0; i < GObjObjects.Num(); i++)
        {
            UClass* FactoryClass = Cast<UClass>(GObjObjects[i]);
            if (!FactoryClass || !FactoryClass->IsChildOf(UFactory::StaticClass()))
                continue;
            UFactory* Default = static_cast<UFactory*>(FactoryClass->GetDefaultObject());
            if (Class->IsChildOf(Default->SupportedClass) && Default->AutoPriority >= 0)
                Factories.AddItem(static_cast<UFactory*>(StaticConstructObject(FactoryClass)));
        }
        // 0x000b6822 and 0x000b66cc: ascending by priority
        Sort(Factories.GetData(), Factories.Num(), [](UFactory* A, UFactory* B) { return A->AutoPriority - B->AutoPriority; });
    }

    UObject* Result = nullptr;
    for (INT Index = 0; Index < Factories.Num() && !Result; Index++)
    {
        UFactory* Current = Factories[Index];
        const UBOOL bEmptyName = appStricmp(Filename, TEXT("")) == 0;
        if (Current->bCreateNew)
        {
            if (!bEmptyName)
                continue;
            GLog->Logf(NAME_Log, TEXT("FactoryCreateNew: %s with %s (%i %i %s)"), Class->GetName(), Current->GetClass()->GetName(), Current->bCreateNew, Current->bText, Filename);
            Current->ParseParms(Parms);
            Result = Current->FactoryCreateNew(Class, InOuter, Name, Flags, nullptr, Warn);
        }
        else
        {
            if (bEmptyName)
                continue;
            if (Current->bText)
            {
                GLog->Logf(NAME_Log, TEXT("FactoryCreateText: %s with %s (%i %i %s)"), Class->GetName(), Current->GetClass()->GetName(), Current->bCreateNew, Current->bText, Filename);
                FString Text;
                if (appLoadFileToString(Text, Filename, GFileManager))
                {
                    const TCHAR* Buffer = *Text;
                    Current->ParseParms(Parms);
                    Result = Current->FactoryCreateText(InLevel, Class, InOuter, Name, Flags, nullptr, appFExt(Filename), Buffer, Buffer + Text.Len(), Warn);
                }
            }
            else
            {
                GLog->Logf(NAME_Log, TEXT("FactoryCreateBinary: %s with %s (%i %i %s)"), Class->GetName(), Current->GetClass()->GetName(), Current->bCreateNew, Current->bText, Filename);
                TArray<BYTE> Data;
                if (appLoadFileToArray(Data, Filename, GFileManager))
                {
                    Data.AddItem(0);
                    const BYTE* Buffer = Data.GetData();
                    Current->ParseParms(Parms);
                    Result = Current->FactoryCreateBinary(Class, InOuter, Name, Flags, nullptr, appFExt(Filename), Buffer, Buffer + Data.Num() - 1, Warn);
                }
            }
        }
    }

    if (!Factory)
    {
        for (INT Index = 0; Index < Factories.Num(); Index++)
            delete Factories[Index];
    }
    if (!Result)
        Warn->Logf(LocalizeError(TEXT("NoFindImport"), TEXT("Core")), Filename);
    return Result;
}

// 0x0002516e
void UTextBufferFactory::StaticConstructor()
{
    bCreateNew = 0;
    bText = 1;
    SupportedClass = UTextBuffer::StaticClass();
    Formats.AddItem(FString(TEXT("txt;Text files")));
}

// 0x00028bef. the xbox builds the buffer with an empty string and then assigns the text.
UObject* UTextBufferFactory::FactoryCreateText(ULevel* InLevel, UClass* Class, UObject* InOuter, FName Name, DWORD Flags, UObject* Context, const TCHAR* Type, const TCHAR*& Buffer, const TCHAR* BufferEnd, FFeedbackContext* Warn)
{
    UTextBuffer* Result = new(InOuter, Name, Flags) UTextBuffer;
    Result->Text = Buffer;
    return Result;
}
