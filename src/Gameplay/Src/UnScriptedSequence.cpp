#include "EngineClasses.h"
#include "UnRender.h"
#include "UnRenderUtil.h"
#include "UnEngineGlobals.h"
#include "GameplayClasses.h"

// 0x00223d7a
void AScriptedSequence::RenderEditorSelected(FLevelSceneNode* SceneNode, FRenderInterface* RI, FActorRenderData* Data)
{
    Super::RenderEditorSelected(SceneNode, RI, Data);
    if (!bDrawLinks)
        return;
    FLineBatcher Lines(RI, 0);
    for (INT i = 0; i < Actions.Num(); i++)
    {
        UScriptedAction* Action = Actions[i];
        if (!Action)
            continue;
        FName Tag = NAME_None;
        if (Action->IsA(UACTION_TeleportToPoint::StaticClass()))
            Tag = ((UACTION_TeleportToPoint*)Action)->DestinationTag;
        else if (Action->IsA(UACTION_SetViewTarget::StaticClass()))
            Tag = ((UACTION_SetViewTarget*)Action)->ViewTargetTag;
        else
            continue;
        if (Tag == NAME_None)
            continue;
        for (INT j = 0; j < XLevel->Actors.Num(); j++)
        {
            AActor* Other = XLevel->Actors[j];
            if (Other && Other->Tag == Tag)
            {
                Lines.DrawLine(Location, Other->Location, Action->ActionColor);
                break;
            }
        }
    }
}

// 0x00223f0c
FString UScriptedAction::GetDescription() const
{
    FString Result;
    if (bDisabled)
        Result = TEXT("// ");
    const TCHAR* ClassName = GetClass()->GetName();
    Result += appStrnicmp(ClassName, TEXT("ACTION_"), 7) == 0 ? ClassName + 7 : ClassName;
    return Result;
}

// 0x00223d17. the xbox leaves the bool result unset.
void UACTION_EnableAIVoice::execInitActionFor(FFrame& Stack, RESULT_DECL)
{
    P_GET_OBJECT(AScriptedController, C);
    P_FINISH;
    if (GEngine->Audio)
        GEngine->Audio->DisableVoiceCuesManually(!bEnable);
}
