#include "CTGameClasses.h"

void ACTPawn::PlayFootstepSound(BYTE SurfaceType, BYTE FootstepType, USound* DefaultSound)
{
    USound* Sound = DetermineFootstepSound(SurfaceType, FootstepType, DefaultSound);
    if (Sound && XLevel && XLevel->Engine && XLevel->Engine->Audio)
        XLevel->Engine->Audio->CheckHearSound(this, Sound);
}

void ACTPawn::PlayOwnedFootstepSound(BYTE SurfaceType, BYTE FootstepType, USound* DefaultSound)
{
    if (USound* Sound = DetermineFootstepSound(SurfaceType, FootstepType, DefaultSound))
        PlayOwnedSound(Sound, 0);
}

USound* ACTPawn::DetermineFootstepSound(BYTE SurfaceType, BYTE FootstepType, USound* DefaultSound) const
{
    if (!FootstepInfoClass)
        return DefaultSound;
    UFootstepInfo* Info = Cast<UFootstepInfo>(FootstepInfoClass->GetDefaultObject());
    if (!Info)
        return DefaultSound;
    for (INT i = 0; i < Info->FootstepSounds.Num(); i++)
    {
        const FFootstepSoundMap& Map = Info->FootstepSounds[i];
        if (Map.WalkType != FootstepType)
            continue;
        for (INT j = 0; j < Map.Footsteps.Num(); j++)
            if (Map.Footsteps[j].StepOnMaterial == SurfaceType && Map.Footsteps[j].FootstepSound)
                return Map.Footsteps[j].FootstepSound;
    }
    return DefaultSound;
}
