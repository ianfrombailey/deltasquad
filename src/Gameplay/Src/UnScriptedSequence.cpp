#include "EngineClasses.h"
#include "UnRender.h"
#include "UnRenderUtil.h"
#include "GameplayClasses.h"

// 0x00223d7a
void AScriptedSequence::RenderEditorInfo(FLevelSceneNode* SceneNode, FRenderInterface* RI, FActorRenderData* Data)
{
    Super::RenderEditorInfo(SceneNode, RI, Data);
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
