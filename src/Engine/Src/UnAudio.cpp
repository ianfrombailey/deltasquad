#include "EngineClasses.h"
#include "UnEngineGlobals.h"

// 0x00074d57
void USound::Serialize(FArchive& Ar)
{
    UObject::Serialize(Ar);
    Ar << FileType;
    Data.Serialize(Ar);
    // a sound already handed to the audio system counts its original size
    if (Data.Num() == 0 && Handle >= 0)
    {
        const FMemCount Count = { 1, static_cast<DWORD>(OriginalSize), static_cast<DWORD>(OriginalSize) };
        Ar.CountBytes('A', Count);
    }
    Streaming = 0;
}

FLOAT USound::GetDuration()
{
    if (Duration < 0.f)
    {
        Duration = 0.f;
        if (GAudioSubsystem)
            NOT_DECOMPILED(0x00247e35);
    }
    return Duration;
}

// 0x00072ed1
void USoundMultiple::Serialize(FArchive& Ar)
{
    UObject::Serialize(Ar);
    Ar << Sounds << SelectionStyle;
    if (Ar.IsLoading())
    {
        WhichSound = 0;
        TotalLikelihood = -1.f;
        for (INT i = 0; i < Sounds.Num(); i++)
        {
            if (Sounds[i] == this)
            {
                GWarn->Logf(NAME_Warning, TEXT("%s sound %i references self"), GetFullName(), i);
                Sounds.Remove(i--);
            }
        }
    }
    Streaming = 0;
}

FLOAT USoundMultiple::GetDuration()
{
    if (RenderedSound)
        RenderedSound->GetDuration();
    // not checked for an empty list
    return Sounds[0]->GetDuration();
}

// 0x00071039
void USoundStreamed::Serialize(FArchive& Ar)
{
    UObject::Serialize(Ar);
    Ar << Filename;
    Streaming = 1;
}

// 0x000e0305. stops the sound on the actor; only the audio subsystem plays sounds.
void AActor::execStopSound(FFrame& Stack, RESULT_DECL)
{
    P_GET_OBJECT(AActor, Actor);
    P_GET_OBJECT(USound, Sound);
    P_GET_FLOAT(FadeOut);
    P_FINISH;
    if (XLevel->Engine->Audio && Actor && Sound)
        NOT_DECOMPILED(0x00072d32);
}

// 0x000e094f
void AActor::execGetSoundDuration(FFrame& Stack, RESULT_DECL)
{
    P_GET_OBJECT(USound, Sound);
    P_FINISH;
    *static_cast<FLOAT*>(Result) = Sound ? Sound->GetDuration() : 0.f;
}
