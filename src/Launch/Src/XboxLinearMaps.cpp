// 0x00014eab, part of the xbox startup. the port does not use linear maps; nothing calls this yet.
#include "Core.h"
#include "EngineClasses.h"

// deletes linear maps older than their source map or the newest of the packages they were built from
void DeleteStaleLinearMaps(INT bUseLinearMaps)
{
    if (!bUseLinearMaps)
        return;
    const FString Directory(TEXT("../LinearMaps/"));
    TArray<FString> Maps = GFileManager->FindFiles(TEXT("../LinearMaps/*.*"), 1, 0);
    if (!Maps.Num())
        return;

    static const TCHAR* const Packages[] =
    {
        TEXT("*.u"), TEXT("../Properties/*.u"), TEXT("../Textures/*.*"),
        TEXT("../StaticMeshes/*.*"), TEXT("../Animations/*.*"), TEXT("../Sounds/*.uax"),
    };
    QWORD Newest = GFileManager->GetFileTime(Packages[0]);
    for (INT i = 1; i < 6; i++)
        Newest = Max(Newest, GFileManager->GetFileTime(Packages[i]));

    for (INT i = 0; i < Maps.Num(); i++)
    {
        const FString LinearPath = Directory + Maps[i];
        const QWORD LinearTime = GFileManager->GetFileTime(*LinearPath);
        const FString SourcePath = FString(TEXT("../Maps/")) + Maps[i];
        const QWORD SourceTime = GFileManager->GetFileTime(*SourcePath);
        if (LinearTime < Max(SourceTime, Newest) || SourceTime == 0)
            GFileManager->Delete(*LinearPath, 0, 0);
    }
}
