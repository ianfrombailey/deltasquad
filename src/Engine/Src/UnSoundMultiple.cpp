#include "EngineClasses.h"

// 0x00071d13. name invented. only nested multiple sounds count towards the total.
void USoundMultiple::ResetTotalLikelihood(UBOOL bForce)
{
    if (bForce || TotalLikelihood >= 0.f)
    {
        TotalLikelihood = 0.f;
        for (INT i = 0; i < Sounds.Num(); i++)
        {
            USoundMultiple* Multiple = Cast<USoundMultiple>(Sounds[i]);
            if (Multiple)
            {
                Multiple->ResetTotalLikelihood(0);
                TotalLikelihood += Multiple->Likelihood;
            }
        }
    }
}
