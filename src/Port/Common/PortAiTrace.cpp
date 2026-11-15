// dev aid: DELTASQUAD_AI_TRACE=<seconds between lines> logs "AI:" lines for every ai controller: where its pawn moves,
// faces and wants to face, its focus, move target, state and first goals.
#include "EngineClasses.h"
#include "UnEngineGlobals.h"
#include <cmath>
#include <cstdlib>

namespace
{

template <typename T>
T* TraceField(UObject* Object, const TCHAR* Name)
{
    UProperty* Property = FindField<UProperty>(Object->GetClass(), Name);
    return Property ? reinterpret_cast<T*>(reinterpret_cast<BYTE*>(Object) + Property->Offset) : nullptr;
}

const TCHAR* NameOf(UObject* Object)
{
    return Object ? Object->GetName() : TEXT("none");
}

int Yaw(const FVector& V)
{
    return static_cast<int>(std::atan2(V.Y, V.X) * 32768.0 / 3.14159265358979) & 0xffff;
}

// the queue's goals, head first, by class name
FString Goals(UObject* Bot, const TCHAR* QueueName)
{
    UObject** Queue = TraceField<UObject*>(Bot, QueueName);
    FString Out;
    if (!Queue || !*Queue)
        return Out;
    UObject** Head = TraceField<UObject*>(*Queue, TEXT("Head"));
    UObject* Goal = Head ? *Head : nullptr;
    for (int i = 0; Goal && i < 4; i++)
    {
        Out += FString(Goal->GetClass()->GetName()) + TEXT(" ");
        UObject** Next = TraceField<UObject*>(Goal, TEXT("NextGoal"));
        Goal = Next ? *Next : nullptr;
    }
    return Out;
}

}

void RunAiTrace(UViewport* Viewport)
{
    static const char* Text = getenv("DELTASQUAD_AI_TRACE");
    if (!Text || !Viewport || !Viewport->Actor || !Viewport->Actor->XLevel)
        return;
    ALevelInfo* Info = Viewport->Actor->Level;
    if (!Info)
        return;
    static FLOAT Next = 0.f;
    const FLOAT Now = Info->TimeSeconds;
    if (Now < Next && Now + 1.f > Next)
        return;
    Next = Now + static_cast<FLOAT>(atof(Text));
    for (AController* C = Info->ControllerList; C; C = C->nextController)
    {
        APawn* P = C->Pawn;
        if (C->bIsPlayer && C->IsA(APlayerController::StaticClass()))
            continue;
        if (!P)
            continue;
        const FVector V = P->Velocity;
        const FLOAT Speed = std::sqrt(V.X * V.X + V.Y * V.Y);
        const FVector Focus = C->Focus ? C->Focus->Location : C->FocalPoint;
        UObject** State = TraceField<UObject*>(C, TEXT("CurrentState"));
        const FString Main = Goals(C, TEXT("MainGoals")), Squad = Goals(C, TEXT("SquadGoals")), Scripted = Goals(C, TEXT("ScriptedGoals"));
        GLog->Logf(TEXT("AI: t %.1f %s pos %.0f %.0f %.0f speed %.0f move %d face %d want %d focus %s at %d (%.0f %.0f) target %s dest %.0f %.0f enemy %s state %s main [%s] squad [%s] script [%s]"),
            Now, NameOf(P), P->Location.X, P->Location.Y, P->Location.Z, Speed, Speed > 1.f ? Yaw(V) : -1,
            P->Rotation.Yaw & 0xffff, P->DesiredRotation.Yaw & 0xffff, NameOf(C->Focus), Yaw(Focus - P->Location),
            Focus.X, Focus.Y, NameOf(C->MoveTarget), C->Destination.X, C->Destination.Y, NameOf(C->Enemy),
            State && *State ? (*State)->GetClass()->GetName() : TEXT("none"), *Main, *Squad, *Scripted);
        // what gates turning in the pawn's animation tick
        FString Channels;
        if (P->MeshInstance)
        {
            ULodMeshInstance* Lod = Cast<ULodMeshInstance>(P->MeshInstance);
            for (INT i = 0; Lod && i < Lod->Channels.Num() && i < 4; i++)
                Channels += FString::Printf(TEXT("%d:%s/%.2f "), i, *Lod->Channels[i].Sequence, Lod->Channels[i].Rate);
        }
        GLog->Logf(TEXT("AI2: %s turn %d aim %d exact %d phys %d rate %d anims %s"), NameOf(P), P->bEnableTurn, P->bEnableAim,
            P->bRotateToDesired, P->Physics, P->RotationRate.Yaw, *Channels);
    }
}
