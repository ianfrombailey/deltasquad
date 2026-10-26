#include "CTGameClasses.h"

void ACTBot::Spawned()
{
    Situation = new(GetOuter()) ULocalSituation;
    MainGoals = new(GetOuter()) UGoalQueue;
    MainGoals->Bot = this;
    ScriptedGoals = new(GetOuter()) UGoalQueue;
    ScriptedGoals->Bot = this;
    ReflexGoals = new(GetOuter()) UGoalQueue;
    ReflexGoals->Bot = this;
    GestureGoals = new(GetOuter()) UGoalQueue;
    GestureGoals->Bot = this;
    for (INT i = 0; i < 8; i++)
    {
        if (RequiredStates[i])
            AddStateObject(RequiredStates[i]);
    }
}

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

// 0x0020cef2. waits to land, then follows a pawn or goes to the actor's anchor. anything else sends the bot to
// its MoveTarget, which is not checked for null.
void ACTBot::execAddScriptedGotoGoal(FFrame& Stack, RESULT_DECL)
{
    P_GET_OBJECT(AActor, SomeActor);
    P_GET_FLOAT(Tolerance);
    P_GET_UBOOL(OrientToPoint);
    P_FINISH;
    if (bDeleteMe)
        return;
    ScriptedGoals->AddGoal(new(GetOuter()) UGOAL_WaitForLanding);
    UGoalObject* Goal;
    if (SomeActor->IsA(APawn::StaticClass()))
    {
        Goal = new(GetOuter()) UGOAL_Follow(SomeActor, Tolerance, 1);
    }
    else if (ANavigationPoint* Anchor = SomeActor->GetAnchor())
    {
        ReserveNode(Anchor);
        Goal = new(GetOuter()) UGOAL_Goto(Anchor, OrientToPoint != 0);
    }
    else
    {
        Goal = new(GetOuter()) UGOAL_Goto(MoveTarget->Location, Tolerance);
    }
    Goal->FailuresLeft = 100000;
    ScriptedGoals->AddGoal(Goal);
}

void ACTBot::AddReflexAnimGoal(FName AnimName, FName BoneName, UBOOL bLoop, FLOAT MaxTime, INT Channel)
{
    if (!ReflexGoals)
        return;
    ReflexGoals->AddGoal(new(GetOuter()) UGOAL_WaitForLanding);
    ReflexGoals->AddGoal(new(GetOuter()) UGOAL_PlayAnim(AnimName, BoneName, bLoop, MaxTime, 1, Channel));
}

void ACTBot::AddReflexSleepGoal(FLOAT MaxTime)
{
    if (ReflexGoals)
        ReflexGoals->AddGoal(new(GetOuter()) UGOAL_Sleep(MaxTime));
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

void ACTBot::ReceiveStimulus(UStimulus* Stimulus)
{
    if (bDeleteMe || !Pawn || Pawn->eventIsDeadOrIncapacitated())
        return;
    TimeOfLastStimulus = Level->TimeSeconds;
    switch (Stimulus->Group())
    {
    // SG_WeaponFire, SG_WeaponHit, SG_Explosion, SG_GrenadeBounce, SG_Died, SG_Damaged
    case 0:
    case 1:
    case 4:
    case 5:
    case 6:
    case 10:
        TimeOfLastBattleStimulus = Level->TimeSeconds;
        break;
    }
    if (Stimulus->Group() == 6)
        ClearStimuliFromInstigator(Stimulus->Instigator);
    // SF_PassToSquad
    if ((Stimulus->Flags() & 2) && Pawn && Pawn->Squad)
        Pawn->Squad->ReceiveStimulus(Stimulus);
    // SF_ProcessImmediately
    if ((Stimulus->Flags() & 1) && ProcessStimulus(Stimulus))
        return;
    UnprocessedStimuli.AddItem(Stimulus);
    Stimulus->RefCount++;
}

void ACTBot::ClearStimuliFromInstigator(APawn* StimInstigator)
{
    for (INT i = 0; i < UnprocessedStimuli.Num(); i++)
    {
        UStimulus* Stimulus = UnprocessedStimuli[i];
        if (Stimulus->Instigator == StimInstigator && Stimulus->Group() != 6)
            Stimulus->StimType = 0;
    }
}

UBOOL ACTBot::ProcessStimulus(UStimulus* Stimulus)
{
    NOT_DECOMPILED(0x0020ecb9);
    return 0;
}

void ACTBot::ForceState(UClass* StateClass, UBOOL bCreateIfNotFound, FLOAT TimeLength)
{
    StateWasForced = 1;
    NextDecisionTime = TimeLength;
    UStateObject* Found = nullptr;
    for (INT i = 0; i < States.Num(); i++)
    {
        if (States[i]->GetClass() == StateClass)
        {
            Found = States[i];
            break;
        }
    }
    if (Found)
        NextState = Found;
    else if (bCreateIfNotFound)
        NextState = AddStateObject(StateClass);
    if (!CurrentState)
    {
        CurrentState = NextState;
        // SP_Activate
        Phase = 1;
    }
    else
    {
        // SP_Shutdown
        Phase = 3;
    }
}

// 0x0020f8b9
void ACTBot::execForceState(FFrame& Stack, RESULT_DECL)
{
    P_GET_OBJECT(UClass, StateToForce);
    P_GET_UBOOL(bCreateIfNotFound);
    P_GET_FLOAT_OPTX(TimeLength, 1e10f);
    P_FINISH;
    if (!bDeleteMe)
        ForceState(StateToForce, bCreateIfNotFound, TimeLength);
}

// 0x002076a6
void ACTBot::execUnForceState(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    if (!bDeleteMe)
    {
        StateWasForced = 0;
        NextDecisionTime = 0.f;
    }
}

void ACTBot::SetMarkerStatePriority(FLOAT Priority, UBOOL bCreate)
{
    if (UStateMarker* State = static_cast<UStateMarker*>(GetStateObject(UStateMarker::StaticClass(), bCreate)))
        State->PriorityNoGoals = Priority;
}

void ACTBot::ReserveNode(ANavigationPoint* Node)
{
    if (ReservedNode == Node)
        return;
    if (Pawn && Pawn->CurrentIdleState == 9)
        SetPawnIdle(2);
    if (ReservedNode)
    {
        ReservedNode->ReleaseNode(Pawn);
        ReservedNode = nullptr;
    }
    if (Node)
    {
        ReservedNode = Node;
        Node->ReserveNode(Pawn);
    }
}

void ACTBot::SetPawnIdle(BYTE IdleState)
{
    if (Pawn && Pawn->CurrentIdleState != IdleState)
    {
        Pawn->CurrentIdleState = IdleState;
        Pawn->eventChangeAnimation();
    }
}
