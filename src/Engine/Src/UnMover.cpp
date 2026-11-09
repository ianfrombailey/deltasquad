#include "EngineClasses.h"

// 0x000df0cc. CT's name.
void AMover::physMovingBrush(FLOAT DeltaTime)
{
    const FVector OldLocation = Location;
    const FLOAT OneOverDelta = 1.f / DeltaTime;
    const INT Key = Clamp<INT>(KeyNum, 0, 24);

    if (bInterpolating)
    {
        for (INT i = 0; i < AntiPortals.Num(); i++)
            if (AntiPortals[i]->DrawType != 0)
                AntiPortals[i]->SetDrawType(0);

        while (bInterpolating && DeltaTime > 0.f)
        {
            FLOAT NewAlpha = PhysAlpha + PhysRate * DeltaTime;
            if (NewAlpha > 1.f)
            {
                DeltaTime *= (NewAlpha - 1.f) / (NewAlpha - PhysAlpha);
                NewAlpha = 1.f;
            }
            else
                DeltaTime = 0.f;

            FLOAT Alpha = NewAlpha;
            if (MoverGlideType == 1)
                Alpha = 3.f * NewAlpha * NewAlpha - 2.f * NewAlpha * NewAlpha * NewAlpha;

            const FVector NewLocation = OldPos + (BasePos + KeyPos[Key] - OldPos) * Alpha;
            const FRotator NewRotation = OldRot + (BaseRot + KeyRot[Key] - OldRot) * Alpha;

            FCheckResult Hit(1.f);
            if (XLevel->MoveActor(this, NewLocation - Location, NewRotation, Hit))
            {
                PhysAlpha = NewAlpha;
                if (NewAlpha == 1.f)
                {
                    bInterpolating = 0;
                    static FName NAME_KeyFrameReached(TEXT("KeyFrameReached"), FNAME_Intrinsic);
                    ProcessEvent(FindFunctionChecked(NAME_KeyFrameReached), nullptr);
                    if (Key == 0)
                        for (INT i = 0; i < AntiPortals.Num(); i++)
                            if (AntiPortals[i]->DrawType != 11)
                                AntiPortals[i]->SetDrawType(11);
                }
            }
        }
    }

    Velocity = (Location - OldLocation) * OneOverDelta;
}
