// matinee sub action that drives a camera effect on the viewer
#include "EngineClasses.h"

// 0x00034779
static void AddCameraEffect(APlayerController* Controller, UCameraEffect* Effect, UBOOL RemoveExisting)
{
    struct { UCameraEffect* NewEffect; UBOOL RemoveExisting; } Parms{Effect, RemoveExisting};
    Controller->ProcessEvent(Controller->FindFunctionChecked(FName(TEXT("AddCameraEffect"), FNAME_Intrinsic)), &Parms);
}

// 0x000347c6
static void RemoveCameraEffect(APlayerController* Controller, UCameraEffect* Effect)
{
    struct { UCameraEffect* ExEffect; } Parms{Effect};
    Controller->ProcessEvent(Controller->FindFunctionChecked(FName(TEXT("RemoveCameraEffect"), FNAME_Intrinsic)), &Parms);
}

// 0x000348a0
UBOOL USubActionCameraEffect::Update(FLOAT InScenePct, ASceneManager* InSM)
{
    if (!UMatSubAction::Update(InScenePct, InSM))
        return 0;
    if (IsRunning())
    {
        APlayerController* Controller = Cast<APlayerController>(InSM->Viewer);
        if (Controller && CameraEffect)
        {
            if (PctDuration > 0.f)
                CameraEffect->Alpha = StartAlpha + (InScenePct - PctStarting) * ((EndAlpha - StartAlpha) / PctDuration);
            else
                CameraEffect->Alpha = EndAlpha;
            if (0.f >= CameraEffect->Alpha || (Status == 2 && DisableAfterDuration))
                RemoveCameraEffect(Controller, CameraEffect);
            else
                AddCameraEffect(Controller, CameraEffect, 1);
        }
    }
    return 1;
}
