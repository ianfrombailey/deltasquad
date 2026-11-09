#include "Core.h"

#define CPP_PROPERTY(Name) static_cast<INT>(reinterpret_cast<BYTE*>(&this->Name) - reinterpret_cast<BYTE*>(static_cast<UObject*>(this)))

IMPLEMENT_CLASS(UExporter, Core)
IMPLEMENT_CLASS(UObjectExporterT3D, Core)

// 0x000b60bf
void UExporter::StaticConstructor()
{
    UArrayProperty* FormatsProperty = new(GetClass(), TEXT("Formats"), RF_Public) UArrayProperty(CPP_PROPERTY(Formats), TEXT(""), 0);
    FormatsProperty->Inner = new(FormatsProperty, NAME_None, RF_Public) UStrProperty;
}

// 0x000b626f
void UExporter::Serialize(FArchive& Ar)
{
    UObject::Serialize(Ar);
    Ar << SupportedClass << Formats;
}

// 0x000b63bf
UExporter* UExporter::FindExporter(UObject* Object, const TCHAR* FileType)
{
    TMap<UClass*, UClass*> Exporters;
    for (INT i = 0; i < GObjObjects.Num(); i++)
    {
        UClass* Class = Cast<UClass>(GObjObjects[i]);
        if (!Class || !Class->IsChildOf(UExporter::StaticClass()))
            continue;
        UExporter* Default = static_cast<UExporter*>(Class->GetDefaultObject());
        if (Default->SupportedClass && Object->IsA(Default->SupportedClass))
        {
            for (INT j = 0; j < Default->Formats.Num(); j++)
                if (appStricmp(*Default->Formats[j], FileType) == 0 || appStricmp(*Default->Formats[j], TEXT("*")) == 0)
                    Exporters.Set(Default->SupportedClass, Class);
        }
    }
    for (UClass* Class = Object->GetClass(); Class; Class = Class->GetSuperClass())
        if (UClass** Found = Exporters.Find(Class))
            return static_cast<UExporter*>(StaticConstructObject(*Found));
    return nullptr;
}

// 0x000b6524
void UExporter::ExportToOutputDevice(UObject* Object, UExporter* InExporter, FOutputDevice& Out, const TCHAR* FileType, INT Indent)
{
    UExporter* Exporter = InExporter ? InExporter : FindExporter(Object, FileType);
    if (!Exporter)
    {
        GWarn->Logf(TEXT("No %s exporter found for %s"), FileType, Object->GetFullName());
        return;
    }
    const INT SavedIndent = Exporter->TextIndent;
    Exporter->TextIndent = Indent;
    Exporter->ExportText(Object, FileType, Out, GWarn);
    Exporter->TextIndent = SavedIndent;
    if (!InExporter)
        delete Exporter;
}

// 0x000b6296
void UObjectExporterT3D::StaticConstructor()
{
    SupportedClass = UObject::StaticClass();
    bText = 1;
    Formats.AddItem(FString(TEXT("T3D")));
}

// 0x000b6166
UBOOL UObjectExporterT3D::ExportText(UObject* Object, const TCHAR* Type, FOutputDevice& Out, FFeedbackContext* Warn)
{
    UClass* Class = Object->GetClass();
    Out.Logf(TEXT("%sBegin Object Class=%s Name=%s\r\n"), appSpc(TextIndent), Class->GetName(), Object->GetName());
    UObject::ExportProperties(Out, Class, reinterpret_cast<BYTE*>(Object), TextIndent + 3, Class, reinterpret_cast<BYTE*>(Class->GetDefaultObject()));
    Out.Logf(TEXT("%sEnd Object\r\n"), appSpc(TextIndent));
    return 1;
}

// 0x00023f8c. objects held by CPF_ExportObject properties are written once, tagged with RF_TagImp.
void UObject::ExportProperties(FOutputDevice& Out, UClass* ObjectClass, BYTE* Object, INT Indent, UClass* DiffClass, BYTE* Diff)
{
    const TCHAR* FileType = TEXT("T3D");
    TCHAR Value[0x1000];
    for (TFieldIterator<UProperty> It(ObjectClass); It; ++It)
    {
        if (!It->Port())
            continue;
        for (INT Index = 0; Index < It->ArrayDim; Index++)
        {
            UArrayProperty* ArrayProperty = Cast<UArrayProperty>(*It);
            if (ArrayProperty)
            {
                UProperty* Inner = ArrayProperty->Inner;
                const UBOOL bExportObject = (It->PropertyFlags & CPF_ExportObject) && Inner->IsA(UObjectProperty::StaticClass());
                FArray* Array = reinterpret_cast<FArray*>(Object + It->Offset + Index * It->GetElementSize());
                for (INT i = 0; i < Array->Num(); i++)
                {
                    if (Inner->ExportText(i, Value, static_cast<BYTE*>(Array->GetData()), nullptr, 2))
                    {
                        if (bExportObject)
                        {
                            UObject* Exported = static_cast<UObject**>(Array->GetData())[i];
                            if (Exported && !(Exported->GetFlags() & RF_TagImp))
                            {
                                UExporter::ExportToOutputDevice(Exported, nullptr, Out, FileType, Indent + 1);
                                Exported->SetFlags(RF_TagImp);
                            }
                        }
                        Out.Logf(TEXT("%s %s(%i)=%s\r\n"), appSpc(Indent), It->GetName(), i, Value);
                    }
                }
            }
            else
            {
                BYTE* Delta = (DiffClass && DiffClass->IsChildOf(It.GetStruct())) ? Diff : nullptr;
                if (It->ExportText(Index, Value, Object, Delta, 2))
                {
                    if (It->IsA(UObjectProperty::StaticClass()) && (It->PropertyFlags & CPF_ExportObject))
                    {
                        UObject* Exported = *reinterpret_cast<UObject**>(Object + It->Offset + Index * It->GetElementSize());
                        if (Exported && !(Exported->GetFlags() & RF_TagImp))
                        {
                            UExporter::ExportToOutputDevice(Exported, nullptr, Out, FileType, Indent + 1);
                            Exported->SetFlags(RF_TagImp);
                        }
                    }
                    if (It->ArrayDim == 1)
                        Out.Logf(TEXT("%s %s=%s\r\n"), appSpc(Indent), It->GetName(), Value);
                    else
                        Out.Logf(TEXT("%s %s(%i)=%s\r\n"), appSpc(Indent), It->GetName(), Index, Value);
                }
            }
        }
    }
}
