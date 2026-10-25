#include "CTGameClasses.h"

// 0x0020f649
UStateObject* ACTBot::AddStateObject(UClass* Class)
{
    if (bDeleteMe)
        return nullptr;
    UStateObject* State = static_cast<UStateObject*>(StaticConstructObject(Class, GetOuter(), NAME_None, 0, nullptr, GError));
    States.AddItem(State);
    State->Setup(this);
    return State;
}

// 0x0020f6ad
UStateScriptWrapper* ACTBot::AddWrapperStateObject(FName WrappedState)
{
    if (bDeleteMe)
        return nullptr;
    UStateScriptWrapper* State = static_cast<UStateScriptWrapper*>(AddStateObject(UStateScriptWrapper::StaticClass()));
    State->WrappedState = WrappedState;
    return State;
}

// 0x0020f6cb
UStateObject* ACTBot::GetStateObject(UClass* Class, INT bCreate)
{
    for (INT i = 0; i < States.Num(); i++)
        if (States[i] && States[i]->GetClass() == Class)
            return States[i];
    return bCreate && !bDeleteMe ? AddStateObject(Class) : nullptr;
}

// 0x0020f817
UStateScriptWrapper* ACTBot::GetWrapperStateObject(FName WrappedState, INT bCreate)
{
    for (INT i = 0; i < States.Num(); i++)
    {
        // exact class match, subclasses are skipped
        if (States[i]->GetClass() == UStateScriptWrapper::StaticClass() && static_cast<UStateScriptWrapper*>(States[i])->WrappedState == WrappedState)
            return static_cast<UStateScriptWrapper*>(States[i]);
    }
    return bCreate ? AddWrapperStateObject(WrappedState) : nullptr;
}

// 0x0020f873
void ACTBot::SetScriptingPriority(FLOAT Priority)
{
    if (bDeleteMe)
        return;
    GetWrapperStateObject(NAME_Scripting, 1)->Priority = Priority;
    if (!StateWasForced)
        NextDecisionTime = 0.f;
}

// 0x001ff737
void ACTBot::execSetScriptingPriority(FFrame& Stack, RESULT_DECL)
{
    P_GET_FLOAT(Priority);
    P_FINISH;
    SetScriptingPriority(Priority);
}

// 0x0020f960. CreateIfNotFound defaults to true here.
void ACTBot::execGetState(FFrame& Stack, RESULT_DECL)
{
    P_GET_OBJECT(UClass, StateObjectClass);
    P_GET_UBOOL_OPTX(CreateIfNotFound, 1);
    P_FINISH;
    *static_cast<UStateObject**>(Result) = GetStateObject(StateObjectClass, CreateIfNotFound);
}

// 0x0020f9db. CreateIfNotFound defaults to true here.
void ACTBot::execGetWrapperState(FFrame& Stack, RESULT_DECL)
{
    P_GET_NAME(WrappedState);
    P_GET_UBOOL_OPTX(CreateIfNotFound, 1);
    P_FINISH;
    *static_cast<UStateScriptWrapper**>(Result) = GetWrapperStateObject(WrappedState, CreateIfNotFound);
}

// 0x002074fc
void UStateObject::Setup(ACTBot* InBot)
{
    Bot = InBot;
    OnSetup();
    SetupGoals();
}

// 0x00217696
void UStateObject::FixupSubObjectPointers()
{
    GetClass()->CleanupDestroyed(reinterpret_cast<BYTE*>(this));
}

// 0x002176a5
void UStateObject::DebugOutput(FOutputDevice& Ar)
{
    Ar.Logf(TEXT("%s\n"), GetClass()->GetName());
    DebugOutputSelf(Ar);
    if (Goals)
        Goals->DebugOutput(Ar);
}

// 0x00200185
FColor UStateObject::DebugColor() const
{
    FColor Color;
    Color.R = Color.G = Color.B = 0x80;
    Color.A = 0xff;
    return Color;
}

// 0x0020019b
void UStateObject::GoalDeletionCallback(UGoalObject* Goal)
{
    if (Goals)
        NOT_DECOMPILED(0x0020019b); // Goals->GoalDeletionCallback(Goal), goal queue slot 0x84
}

// 0x002175fc
void UStateObject::OnSetup()
{
    Goals = Bot->MainGoals;
}

// 0x00222942
UBOOL UStateScriptWrapper::OnActivate()
{
    NOT_DECOMPILED(0x00222942);
    return 1;
}

// 0x002228c0
UBOOL UStateScriptWrapper::OnShutdown()
{
    NOT_DECOMPILED(0x002228c0);
    return 1;
}

// 0x002228b3
void UStateScriptWrapper::OnSetup()
{
    Goals = Bot->ScriptedGoals;
}

// 0x00206cde
UBOOL ACTBot::CanPathTo(APawn* Other)
{
    ANavigationPoint* Start = Pawn->GetAnchor();
    ANavigationPoint* End = Other->GetAnchor();
    if (!Start || !End)
        return 0;
    NOT_DECOMPILED(0x000a6842);
    return 0;
}
