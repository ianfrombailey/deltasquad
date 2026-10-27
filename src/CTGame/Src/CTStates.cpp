#include "CTGamePrivate.h"

using namespace CTGame;

// ---------------------------------------------------------------------------------------------- squad goal tracking

void ACTSquadNative::GoalDeletionCallback(UGoalObject* Goal)
{
    // the assignment holding the goal (0x00202c0d, inlined here)
    INT Index = -1;
    for (INT i = 0; i < Assignments.Num(); i++)
    {
        if (Assignments[i].Goal == Goal)
        {
            Index = i;
            break;
        }
    }
    if (Index == -1)
        return;
    FSquadAssignment& Assignment = Assignments[Index];
    if (Assignment.StateClass == UStateMarker::StaticClass())
    {
        if (Goal->Status == UGoalQueue::GS_PlanFailure)
            GLog->Logf(TEXT("Error! Marker goal %s failed"), Goal->GetName());
        ASquadMarker* Marker = static_cast<ASquadMarker*>(Assignment.Owner);
        if (!Assignment.bParallelGoal)
        {
            Marker->MarkerGoals--;
            if (Marker->bMarkerActive)
            {
                if (Goal->Status == UGoalQueue::GS_PlanFailure || Goal->Status == UGoalQueue::GS_ExecutionFailure)
                {
                    Marker->bFailed = 1;
                    if (Assignment.Member->Controller)
                        static_cast<ACTBot*>(Assignment.Member->Controller)->SetMarkerStatePriority(1.f, 0);
                    if (Assignment.Member == Marker->Participants[0].Member)
                        Marker->bFailed = 1;
                }
                else if (!Marker->MarkerGoals && !Marker->bFailed)
                {
                    // every participant is done with this stage
                    Marker->MarkerStage++;
                    if (static_cast<ACTMarker*>(Marker)->IsLastStage())
                    {
                        static_cast<ACTMarker*>(Marker)->CompleteMarker();
                        if (Marker->FinishStance && StanceType != 4)
                            ChangeStance(Marker->FinishStance, 0, nullptr);
                    }
                }
            }
        }
    }
    else if (Assignment.Owner == SquadLeader && Goal->Status == UGoalQueue::GS_PlanFailure)
    {
        AddVoiceLine(Assignment.Member, 0x5d, nullptr, 5.f);
    }
    RemoveAssignment(Index, 0);
}

// ---------------------------------------------------------------------------------------------- marker and squad states

void UStateMarker::Destroy()
{
    delete Goals;
    Goals = nullptr;
    UObject::Destroy();
}

void UStateMarker::FixupSubObjectPointers()
{
    Goals->FixupSubObjectPointers();
    UStateObject::FixupSubObjectPointers();
}

void UStateMarker::GoalDeletionCallback(UGoalObject* Goal)
{
    if (Bot->Pawn->Squad)
        static_cast<ACTSquadNative*>(Bot->Pawn->Squad)->GoalDeletionCallback(Goal);
}

void UStateMarker::OnResume()
{
    APawn* P = Bot->Pawn;
    if (P && P->SquadMarker)
        static_cast<ACTMarker*>(P->SquadMarker)->ParticipantResume(P, Goals->Head);
}

UBOOL UStateMarker::OnActivate()
{
    Bot->Pawn->CurrentIdleState = 2;
    Bot->SetFocus(Bot->Pawn);
    Bot->bAutoSelectRunOrWalk = 1;
    Bot->EnableBotCombat(1);
    return 1;
}

UBOOL UStateMarker::OnShutdown()
{
    Bot->EnableBotCombat(0);
    Goals->Suspend();
    return 1;
}

void UStateMarker::OnSetup()
{
    Goals = new(GetOuter()) UGoalQueue;
    Goals->Bot = Bot;
}

FLOAT UStateMarker::EstimateUtility(ACTBot* InBot, const ULocalSituation* Situation)
{
    return Goals->Head ? 1.f : PriorityNoGoals;
}

void UStateMarker::UpdateSelf(FLOAT DeltaTime)
{
    APawn* P = Bot->Pawn;
    if (P && P->SquadMarker && P->SquadMarker->bFailed)
        static_cast<ACTMarker*>(P->SquadMarker)->FailMarker(P);
}

UBOOL UStateSquad::OnActivate()
{
    Bot->EnableBotCombat(1);
    Bot->CanDodgeNow = 1;
    return 1;
}

void UStateSquad::OnSetup()
{
    if (!Bot->SquadGoals)
    {
        Bot->SquadGoals = new(GetOuter()) UGoalQueue;
        Bot->SquadGoals->Bot = Bot;
    }
    Goals = Bot->SquadGoals;
}

FLOAT UStateSquad::EstimateUtility(ACTBot* InBot, const ULocalSituation* Situation)
{
    return Goals->Head ? Goals->Head->Utility : PriorityNoGoals;
}

FColor UStateTether::DebugColor() const
{
    FColor Color;
    Color.B = 0;
    Color.G = 0xff;
    Color.R = 0;
    Color.A = 0xff;
    return Color;
}

UBOOL UStateTether::OnShutdown()
{
    Bot->EnableBotCombat(0);
    return 1;
}

// ---------------------------------------------------------------------------------------------- idle states

UBOOL UStateWander::OnActivate()
{
    if (Bot->Pawn->bCanWalk)
        Bot->Run(0);
    EnableTurning(Bot, 0, 1, 0);
    Bot->Pawn->CurrentIdleState = 1;
    ChangeAnimation(Bot->Pawn);
    return 1;
}

UBOOL UStateWander::OnShutdown()
{
    EnableTurning(Bot, 1, 1, 0);
    return 1;
}

UBOOL UStateIdle::OnActivate()
{
    Bot->SetPawnIdle(1);
    ResetIdleTime();
    return 1;
}

void UStateIdle::ResetIdleTime()
{
    TimeUntilNextIdle = 1000.f;
    UClass* InfoClass = static_cast<ACTPawn*>(Bot->Pawn)->IdleInfoClass;
    if (!InfoClass)
        return;
    UIdleInfo* Info = Cast<UIdleInfo>(InfoClass->GetDefaultObject());
    if (!Info)
        return;
    if (Info->MaxTimeUntilNextCheck <= Info->MinTimeUntilNextCheck)
        TimeUntilNextIdle = Info->MinTimeUntilNextCheck;
    else
        TimeUntilNextIdle = appRand() * (Info->MaxTimeUntilNextCheck - Info->MinTimeUntilNextCheck) * (1.f / 32767.f) + Info->MinTimeUntilNextCheck;
}

void UStateIdleSquad::DebugOutputSelf(FOutputDevice& Ar)
{
    if (Bot->ReservedNode)
        Ar.Logf(TEXT("ReservedNode: %s\n"), Bot->ReservedNode->GetName());
}

UBOOL UStateIdleSquad::OnShutdown()
{
    Bot->SetGestureSuite(0);
    Bot->SetPawnIdle(2);
    return 1;
}

UBOOL UStateDispensing::ProcessStimulus(UStimulus* Stimulus)
{
    if (Stimulus->Group() == 12)
    {
        Bot->StateWasForced = 0;
        Bot->ForceDecision();
    }
    return 1;
}

UBOOL UStateAsleep::ProcessStimulus(UStimulus* Stimulus)
{
    const INT Group = Stimulus->Group();
    if (Group == 12 || Group == 10 || Group == 13)
    {
        Bot->StateWasForced = 0;
        Bot->ForceDecision();
    }
    return 1;
}

UBOOL UStatePerched::UpdatePre(FLOAT DeltaTime)
{
    if (NextDetachTime != 0.f && NextDetachTime < Bot->Level->TimeSeconds)
    {
        Bot->StateWasForced = 0;
        Bot->ForceDecision();
    }
    return 1;
}

UBOOL UStatePatrol::OnShutdown()
{
    APawn* P = Bot->Pawn;
    // patrol mode 3 runs once
    if (static_cast<ACTPawn*>(P)->PatrolMode == 3)
        GoalIndex = -1;
    if (ChangedGodStatus)
        Bot->bGodMode = InitialGodStatus;
    // PHYS_Flying keeps exact turning
    EnableTurning(Bot, 1, 1, P->Physics == 4);
    Bot->EnableBotCombat(0);
    Bot->SetFocus(P);
    Bot->FullStop();
    return 1;
}

FLOAT UStatePatrol::EstimateUtility(ACTBot* InBot, const ULocalSituation* Situation)
{
    ACTPawn* P = static_cast<ACTPawn*>(Bot->Pawn);
    if (GoalIndex != -1 && P->PatrolRoute.Num())
        return P->PatrolPriority;
    return 0.f;
}

// ---------------------------------------------------------------------------------------------- investigating

void UStateInvestigate::ReleaseStimulus()
{
    if (CurrentStimulus && --CurrentStimulus->RefCount < 1)
        delete CurrentStimulus;
    CurrentStimulus = nullptr;
}

void UStateInvestigate::Destroy()
{
    ReleaseStimulus();
    UObject::Destroy();
}

void UStateInvestigate::DebugOutputSelf(FOutputDevice& Ar)
{
    if (CurrentStimulus)
    {
        const FString& Name = UStimulus::Params[CurrentStimulus->StimType].DebugString;
        Ar.Logf(TEXT("Stimulus Type: %s\n"), Name.Len() ? *Name : TEXT(""));
    }
}

void UStateInvestigate::FixupSubObjectPointers()
{
    if (CurrentStimulus)
        CurrentStimulus->GetClass()->CleanupDestroyed(reinterpret_cast<BYTE*>(CurrentStimulus));
    UStateObject::FixupSubObjectPointers();
}

void UStateInvestigate::OnResume()
{
    ClearGoals();
    bInvestigating = 0;
    CurrentStimulusPriority = 0.f;
    if (CurrentStimulus)
        ReleaseStimulus();
}

UBOOL UStateInvestigate::OnShutdown()
{
    if (CurrentStimulus)
        ReleaseStimulus();
    Bot->SetFocus(Bot->Pawn);
    CurrentStimulusPriority = 0.f;
    ClearGoals();
    if (Bot->Pawn->bCanRun)
        Bot->Run(1);
    return 1;
}

// ---------------------------------------------------------------------------------------------- attack states

void UStateAbstractAttack::Destroy()
{
    delete FollowEnemyGoal;
    FollowEnemyGoal = nullptr;
    UObject::Destroy();
}

void UStateAbstractAttack::FixupSubObjectPointers()
{
    UStateObject::FixupSubObjectPointers();
    if (FollowEnemyGoal)
        FollowEnemyGoal->FixupSubObjectPointers();
}

FColor UStateAbstractAttack::DebugColor() const
{
    FColor Color;
    Color.B = Color.G = 0;
    Color.R = Color.A = 0xff;
    return Color;
}

bool UStateTurretAttack::ModifySquadActionInfo(INT& IconX, INT& IconY, FString& Info)
{
    ASquadMarker* Marker = Bot->Pawn->SquadMarker;
    if (Marker)
    {
        IconX = Marker->HUDIconX;
        IconY = Marker->HUDIconY;
        Info = Marker->ActionString;
    }
    return Marker != nullptr;
}

void UStateHeavyAttack::OnResume()
{
    ClearGoals();
    Bot->Pawn->ArmorFactor = 0.f;
    LastManuver = 0;
}

UBOOL UStateHeavyAttack::UpdatePre(FLOAT DeltaTime)
{
    if (NextManuverTime != 0.f && NextManuverTime < Bot->Level->TimeSeconds)
        ClearGoals();
    return 1;
}

UBOOL UStateFlyingAttack::UpdatePre(FLOAT DeltaTime)
{
    if (Victim && Victim->AppearsDead())
    {
        ClearGoals();
        Victim = nullptr;
    }
    return 1;
}

UBOOL UStateTrandoshanAttack::ProcessStimulus(UStimulus* Stimulus)
{
    if (Stimulus->Group() != 10)
        return 0;
    if (Goals->Head && Goals->Head->IsA(UGOAL_Sleep::StaticClass()))
        ClearGoals();
    return 1;
}
