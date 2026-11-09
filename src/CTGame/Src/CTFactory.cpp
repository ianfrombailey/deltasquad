#include "CTGamePrivate.h"
#include "UnRender.h"
#include "UnRenderUtil.h"
#include "GameplayClasses.h"

namespace
{
    const FColor FactoryLinkColor(0x00, 0x80, 0xff, 0xff);
    const FColor PatrolLinkColor(0xff, 0x00, 0x00, 0xff);
    const FColor ScriptLinkColor(0x00, 0xff, 0x00, 0xff);

    // the star form also tests the first point's node before each line, as the Xbox does.
    void DrawPatrolRoute(FLineBatcher& Batcher, AActor* Owner, const TArray<FPatrolPoint>& Route, BYTE Mode)
    {
        if (Route.Num() <= 0)
            return;
        if (Mode == 2)
        {
            for (INT i = 0; i < Route.Num(); i++)
            {
                if (Route[0].Node && Route[i].Node)
                    Batcher.DrawLine(Owner->Location, Route[i].Node->Location, PatrolLinkColor);
            }
            return;
        }

        if (Route[0].Node)
            Batcher.DrawLine(Owner->Location, Route[0].Node->Location, PatrolLinkColor);
        for (INT i = 1; i < Route.Num(); i++)
        {
            if (Route[i].Node && Route[i - 1].Node)
                Batcher.DrawLine(Route[i - 1].Node->Location, Route[i].Node->Location, PatrolLinkColor);
        }
        if (Mode == 0 && Route[0].Node && Route[Route.Num() - 1].Node)
            Batcher.DrawLine(Route[0].Node->Location, Route[Route.Num() - 1].Node->Location, PatrolLinkColor);
    }

    void DrawScriptLinks(FLineBatcher& Batcher, AActor* Owner, FName ScriptTag)
    {
        ULevel* Level = Owner->XLevel;
        for (INT i = 0; i < Level->Actors.Num(); i++)
        {
            AActor* Other = Level->Actors[i];
            if (Other && Other->Tag == ScriptTag && Other->IsA(AScriptedSequence::StaticClass()))
                Batcher.DrawLine(Owner->Location, Other->Location, ScriptLinkColor);
        }
    }
}

// 0x0021010d
void AFactory::RenderEditorSelected(FLevelSceneNode* SceneNode, FRenderInterface* RI, FActorRenderData* Data)
{
    Super::RenderEditorSelected(SceneNode, RI, Data);
    if (!bDrawLinks)
        return;

    FLineBatcher Batcher(RI, 0);
    if (SpawnMode == 0)
    {
        // a closed loop through this factory's spawn points.
        AActor* First = nullptr;
        AActor* Prev = nullptr;
        for (INT i = 0; i < XLevel->Actors.Num(); i++)
        {
            AActor* Point = XLevel->Actors[i];
            if (!Point || !Point->IsA(ASpawnPoint::StaticClass()) || Point->Tag != Tag)
                continue;
            if (Prev)
                Batcher.DrawLine(Prev->Location, Point->Location, FactoryLinkColor);
            else
                First = Point;
            Prev = Point;
        }
        if (Prev && First)
            Batcher.DrawLine(Prev->Location, First->Location, FactoryLinkColor);
    }
    else if (SpawnMode == 1 || SpawnMode == 3)
    {
        for (INT i = 0; i < XLevel->Actors.Num(); i++)
        {
            AActor* Point = XLevel->Actors[i];
            if (Point && Point->IsA(ASpawnPoint::StaticClass()) && Point->Tag == Tag)
                Batcher.DrawLine(Location, Point->Location, FactoryLinkColor);
        }
    }
}

// 0x002102f4
void APawnFactory::RenderEditorSelected(FLevelSceneNode* SceneNode, FRenderInterface* RI, FActorRenderData* Data)
{
    AFactory::RenderEditorSelected(SceneNode, RI, Data);
    if (!bDrawLinks)
        return;

    FLineBatcher Batcher(RI, 0);
    if (SpawnMode == 2)
        DrawPatrolRoute(Batcher, this, PatrolRouteFromFactory, PatrolModeFromFactory);
    if (AIScriptFromFactory != NAME_None)
        DrawScriptLinks(Batcher, this, AIScriptFromFactory);
}

// 0x0021053a
void ASpawnPoint::RenderEditorSelected(FLevelSceneNode* SceneNode, FRenderInterface* RI, FActorRenderData* Data)
{
    Super::RenderEditorSelected(SceneNode, RI, Data);
    if (!bDrawLinks)
        return;

    FLineBatcher Batcher(RI, 0);
    DrawPatrolRoute(Batcher, this, PatrolRoute, PatrolMode);
    if (AIScriptTag != NAME_None)
        DrawScriptLinks(Batcher, this, AIScriptTag);
}
