#include "CTGameClasses.h"
#include "UnEngineGlobals.h"

// ---------------------------------------------------------------------------------------------- goal queues

void UGoalQueue::AddGoal(UGoalObject* Goal)
{
    Goal->Bot = Bot;
    if (!Head)
    {
        Head = Goal;
    }
    else
    {
        Tail->NextGoal = Goal;
        Goal->PrevGoal = Tail;
    }
    Tail = Goal;
}

void UGoalQueue::InsertGoalByUtility(UGoalObject* Goal)
{
    Goal->Bot = Bot;
    if (Head)
    {
        if (Head->Utility < Goal->Utility)
        {
            Goal->NextGoal = Head;
            Head->PrevGoal = Goal;
            if (Head->Status == 3)
                Head->Deactivate();
            Head = Goal;
            return;
        }
        UGoalObject* Prev = Head;
        UGoalObject* Next = Prev->NextGoal;
        while (Next && Goal->Utility <= Next->Utility)
        {
            Prev = Next;
            Next = Next->NextGoal;
        }
        Prev->NextGoal = Goal;
        Goal->PrevGoal = Prev;
        Goal->NextGoal = Next;
        if (Next)
        {
            Next->PrevGoal = Goal;
            return;
        }
    }
    else
    {
        Head = Goal;
    }
    Tail = Goal;
}

UBOOL UGoalQueue::RemoveGoal(UGoalObject* Goal)
{
    UGoalObject* Prev = nullptr;
    UGoalObject* It = Head;
    for (; It && It != Goal; It = It->NextGoal)
        Prev = It;
    if (It == Head && It)
        Head = It->NextGoal;
    if (It == Tail)
        Tail = Prev;
    if (!It)
        return 0;
    if (It->PrevGoal)
        It->PrevGoal->NextGoal = It->NextGoal;
    if (It->NextGoal)
        It->NextGoal->PrevGoal = Prev;
    It->Deactivate();
    delete It;
    return 1;
}

void UGoalQueue::Suspend()
{
    if (Head && Head->Status != 0)
    {
        Head->Deactivate();
        if (Head->Status == 3)
            Head->Status = 0;
    }
}

void UGoalQueue::PopFront()
{
    NOT_DECOMPILED(0x00201bef);
}

void UGoalQueue::Clear()
{
    if (GIsGarbageCollecting)
        return;
    Suspend();
    while (Head)
        PopFront();
}

void UGoalObject::Deactivate()
{
    Clear();
    if (Status == 3)
        Status = 0;
}

void UGOAL_HealOther::Deactivate()
{
    NOT_DECOMPILED(0x00214bdd);
}

// ---------------------------------------------------------------------------------------------- squads

UClass* ACTSquadNative::DefaultStanceClass()
{
    return UStanceSearchAndDestroy::StaticClass();
}

void ACTSquadNative::AssignMovementRoles(UBOOL bForce)
{
    NOT_DECOMPILED(0x00204117);
}

// 0x00205a59
void ACTSquadNative::execUpdate(FFrame& Stack, RESULT_DECL)
{
    P_GET_FLOAT(DeltaTime);
    P_FINISH;
    Update(DeltaTime);
}

void ACTSquadNative::Update(FLOAT DeltaTime)
{
    if (!SquadMembers.Num() || CheckForSquadDeath())
        return;
    if (SquadLeader)
        SquadLeader->GetAnchor();

    // an engage order ends with its target
    // ST_EngageTarget
    if (StanceType == 4 && (!CommandedEnemy || !CommandedEnemy->IsValidEnemy()))
    {
        if (SquadLeader)
            if (APawn* Member = GetClosestSquadMemberTo(SquadLeader, 0, 0, 1e10f))
                AddVoiceLineWithTimeout(Member, 0x6f, CommandedEnemy, 2.f, 15.f);
        CommandedEnemy = nullptr;
        ChangeStance(UStancePreviousOrder::StaticClass(), 0, nullptr);
    }
    DetermineBattleStatus();
    if (!CountAliveMembers(0))
        return;

    if (bNonPlayersIncapacitated && !bInBattle && SquadLeader && !SquadLeader->AppearsDead()
        && Level->TimeSeconds - LastMemberKilledTime > 20.f && Level->TimeSeconds - LastBattleCueTime > 30.f)
    {
        LastBattleCueTime = Level->TimeSeconds + 60.f;
        PlayOwnedSound(SquadIncapSound, 0);
    }
    if (StanceType == 0)
    {
        ChangeStance(DefaultStanceClass(), 0, nullptr);
        return;
    }
    if (Level->TimeSeconds > GetStanceParams()->NextStanceTime + LastCommandTime)
        ChangeStance(GetStanceParams()->NextStance, 0, nullptr);
    while (!bObjectivePrepped)
        PrepareObjective();
    CheckGotoForCompletion(NextGoto);
    if (NextRequiredGoto != NextGoto)
        CheckGotoForCompletion(NextRequiredGoto);
    while (!bObjectivePrepped)
        PrepareObjective();

    // someone on a revive marker gets a medic: an existing heal assignment that can still reach them, or the closest
    // friendly member
    APawn* Incapacitated = GetIncapacitatedMember();
    if (Incapacitated && Cast<AMarkerReviveOther>(Incapacitated->SquadMarker))
    {
        UBOOL bAssigned = 0;
        for (INT i = FindAssignmentIndex(UGOAL_HealOther::StaticClass(), Incapacitated, 0); i >= 0 && !bAssigned;)
        {
            FSquadAssignment& Assignment = Assignments[i];
            AController* Controller = Assignment.Member->Controller;
            if (!Assignment.Member->IsIncapacitated()
                && WithinTetherLimits(Incapacitated->Location, static_cast<ACTBot*>(Controller)->TetherTarget, Assignment.Goal->Utility))
            {
                bAssigned = 1;
            }
            else
            {
                RemoveAssignment(i, 1);
                i = FindAssignmentIndex(UGOAL_HealOther::StaticClass(), Incapacitated, 0);
            }
        }
        if (!bAssigned)
        {
            APawn* Medic = GetClosestSquadMemberTo(Incapacitated, 0, 1, 1e10f);
            // 2 is friendly
            if (Medic && Medic->GetRelationTowards(Incapacitated) == 2)
            {
                if (WithinTetherLimits(Incapacitated->Location, static_cast<ACTBot*>(Medic->Controller)->TetherTarget, 0.5f))
                    AddSquadGoal(Medic, 0.5f, new(GetOuter()) UGOAL_HealOther(Incapacitated), SquadLeader, 0, 1);
                if (bSquadSeesEnemy && Incapacitated == SquadLeader)
                {
                    AddVoiceLine(Medic, 0x22, nullptr, 2.f);
                    AddVoiceLine(Medic, 0x5f, nullptr, 30.f);
                }
            }
        }
    }
    NextUpdateTime = Level->TimeSeconds + 0.5f;
}

// 0x001ff7bc
void ACTSquadNative::execUpdateVoice(FFrame& Stack, RESULT_DECL)
{
    P_GET_FLOAT(DeltaTime);
    P_FINISH;
    UpdateVoice(DeltaTime);
}

void ACTSquadNative::UpdateVoice(FLOAT DeltaTime)
{
    if (CurrentSoundID)
    {
        // the audio subsystem says whether the sound with that id still plays
        if (GAudioSubsystem)
            NOT_DECOMPILED(0x00203a3d);
        CurrentSoundID = 0;
        CurrentSound = nullptr;
    }
    if (!CurrentSoundID && VoiceLines.Num())
    {
        FSquadVoiceLine& Line = VoiceLines[0];
        // cue 34 is a pause of TriggerInterval seconds
        if (Line.Cue == 34)
        {
            NextVoiceUpdateTime = Level->TimeSeconds + Line.TriggerInterval;
            VoiceLines.Remove(0, 1);
            return;
        }
        if (Line.Member && !Line.Member->AppearsDead() && Level->TimeSeconds < Line.TimeMustPlayBy)
        {
            USound* Sound;
            if (!Line.Sound)
            {
                Sound = Line.Member->PlayOwnedCue(Line.Cue, Line.TriggerInterval);
            }
            else
            {
                Sound = Line.Sound;
                Line.Member->PlayOwnedSound(Sound, 0);
            }
            if (Sound && GAudioSubsystem)
            {
                // the id of the new sound comes from the audio subsystem
                CurrentSound = Sound;
                NOT_DECOMPILED(0x00203b5c);
            }
        }
        VoiceLines.Remove(0, 1);
    }
    NextVoiceUpdateTime = Level->TimeSeconds + 0.25f;
}

UBOOL ACTSquadNative::CheckForSquadDeath()
{
    bNonPlayersIncapacitated = 1;
    const UBOOL bLeaderDown = SquadLeader && SquadLeader->IsIncapacitated();
    UBOOL bAllDead = 1;
    UBOOL bLeaderReachable = 0;
    for (INT i = 0; i < SquadMembers.Num(); i++)
    {
        APawn* Member = SquadMembers[i].Pawn;
        if (!Member || Member->AppearsDead())
            continue;
        bAllDead = 0;
        AController* Controller = Member->Controller;
        if (Controller && !Controller->bIsPlayer)
        {
            bNonPlayersIncapacitated = 0;
            // the xbox does not check the cast before the call
            if (bLeaderDown && static_cast<ACTBot*>(Controller)->CanPathTo(SquadLeader))
                bLeaderReachable = 1;
        }
    }
    if (bLeaderDown && !bLeaderReachable && !SquadLeader->IsDead())
    {
        if (bAllDead)
            PlayOwnedSound(SquadDeathSound, 0);
        SquadLeader->eventBleedOut();
    }
    return bAllDead;
}

void ACTSquadNative::DetermineBattleStatus()
{
    bSquadSeesEnemy = 0;
    bEnemySeesSquad = 0;
    bEnemiesPresent = 0;
    for (INT i = 0; i < SquadMembers.Num(); i++)
    {
        APawn* Member = SquadMembers[i].Pawn;
        if (!Member || Member->AppearsDead())
            continue;
        if (Member->TargetedByCount)
            bEnemySeesSquad = 1;
        AController* Controller = Member->Controller;
        if (!Controller)
            continue;
        if (Controller->Enemy && Controller->Enemy->IsValidEnemy())
            bSquadSeesEnemy = 1;
        if (ACTBot* Bot = Cast<ACTBot>(Controller))
        {
            if (Bot->Situation->EnemiesICanDetect)
                bSquadSeesEnemy = 1;
            if (Bot->Situation->TotalEnemies)
                bEnemiesPresent = 1;
        }
    }
    const UBOOL bSeesEnemy = bSquadSeesEnemy;
    const FLOAT Time = Level->TimeSeconds;
    if (bSeesEnemy == bInBattle)
    {
        if (Time - LastBattleCueTime > 90.f && !VoiceLines.Num())
        {
            if (!bSeesEnemy)
            {
                // the battle is over
                APawn* Member;
                if (Time - WhenBattleEnded > 80.f && SquadLeader && (Member = GetClosestSquadMemberTo(SquadLeader, 0, 0, 768.f)) != nullptr)
                {
                    AddVoiceLine(Member, 0x33, nullptr, 300.f);
                    LastBattleCueTime = Level->TimeSeconds;
                }
            }
            else if (Time - WhenBattleBegun > 120.f && SquadLeader)
            {
                // two members talk about the fight
                APawn* First = GetClosestSquadMemberTo(SquadLeader, 0, 0, 1024.f);
                APawn* Second = First ? GetClosestSquadMemberTo(First, 0, 0, 768.f) : nullptr;
                if (Second && First->GetSoundFromCue(0x31, 360.f, 0))
                {
                    AddVoiceLine(First, 0x31, nullptr, -1.f);
                    AddVoiceLine(Second, 0x32, nullptr, -1.f);
                    LastBattleCueTime = Level->TimeSeconds;
                }
            }
        }
    }
    else if (!bSeesEnemy)
    {
        WhenBattleEnded = Time;
    }
    else if (Time - WhenBattleEnded > 3.f)
    {
        WhenBattleBegun = Time;
    }
    bInBattle = bSeesEnemy;
}

void ACTSquadNative::ChangeStance(UClass* NewStance, UBOOL bCommanded, AActor* Argument)
{
    USquadStance* Params = static_cast<USquadStance*>(NewStance->GetDefaultObject());
    UClass* StanceClass = NewStance;
    // 4 engage target, 7 the last commanded stance, 8 the default stance
    if (Params->StanceType == 4 && !Argument)
    {
        Argument = LastCommandedStanceArgument;
        StanceClass = LastCommandedStance;
        Params = static_cast<USquadStance*>(StanceClass->GetDefaultObject());
    }
    if (Params->StanceType == 8)
    {
        StanceClass = DefaultStanceClass();
        Params = static_cast<USquadStance*>(StanceClass->GetDefaultObject());
    }
    else if (Params->StanceType == 7)
    {
        Argument = LastCommandedStanceArgument;
        StanceClass = LastCommandedStance;
        Params = static_cast<USquadStance*>(StanceClass->GetDefaultObject());
    }
    const INT AliveCount = CountAliveMembers(0);
    if (!AliveCount && Params->StanceType != 4)
        return;
    // stances that never time out are the ones the HUD shows
    if (Params->NextStanceTime > 1e10f)
        HUDStance = StanceClass;
    if (Params->StanceType == 0)
        return;

    LastCommandTime = Level->TimeSeconds;
    UClass* OldStance = Stance;
    Stance = StanceClass;
    if (bCommanded && Params->StanceType != 4)
    {
        if (Level->TimeSeconds - LastDirectCommandTime >= 1.f)
            RecentDirectCommandCount = 0;
        else if (StanceClass != LastCommandedStance)
            RecentDirectCommandCount++;
        LastCommandedStance = StanceClass;
        LastCommandedStanceArgument = Argument;
        LastDirectCommandTime = Level->TimeSeconds;
    }
    StanceType = Params->StanceType;
    RemoveAssignmentsByOwner(OldStance, nullptr);
    NextCantFireTime = Level->TimeSeconds;
    RallyActor->bHidden = 1;

    switch (StanceType)
    {
    // form up
    case 1:
        FormationFocus = SquadLeader;
        CommandedEnemy = nullptr;
        break;
    case 2:
        FormationFocus = nullptr;
        CommandedEnemy = nullptr;
        break;
    // secure a position
    case 3:
        FormationFocus = Argument;
        RallyActor->SetStaticMesh(RallyPointMesh);
        RallyActor->SetDrawScale(1.f);
        // the xbox passes the argument on as a nav point unchecked
        SetRallyLocation(static_cast<ANavigationPoint*>(Argument), 0, nullptr);
        CommandedEnemy = nullptr;
        if (FormationFocus && bCommanded)
        {
            FVector Location = FormationFocus->Location;
            Location.Z -= FormationFocus->CollisionHeight;
            XLevel->SpawnActor(SecureAreaEffect, NAME_None, Location, FormationFocus->Rotation);
        }
        break;
    // engage a target
    case 4:
        CommandedEnemy = Argument;
        FormationFocus = Argument;
        if (Argument)
        {
            static FName NAME_root(TEXT("root"), FNAME_Intrinsic);
            AActor* Effect = XLevel->SpawnActor(EngageEffectClass, NAME_None, CommandedEnemy->Location, CommandedEnemy->Rotation,
                nullptr, 0, 0, CommandedEnemy);
            if (!CommandedEnemy->IsA(ATurret::StaticClass()))
                CommandedEnemy->AttachToBone(Effect, NAME_root);
            RemoveAssignmentsByOwner(SquadLeader, nullptr);
        }
        break;
    default:
        CommandedEnemy = nullptr;
        // search and destroy
        if (StanceType == 5)
        {
            FormationFocus = LatestGotoPoint;
            SetupSearchAndDestroyIcon();
        }
        break;
    }

    AssignMovementRoles(1);
    SetupTethers(Params);
    PurgeStanceOrderLines();
    if (SquadLeader)
    {
        APawn* Member = GetClosestSquadMemberTo(SquadLeader, 0, 0, 1e10f);
        if (bCommanded && Params->StanceChangeEvent != NAME_None)
            eventTriggerEvent(Params->StanceChangeEvent, this, SquadLeader);
        if (AliveCount && Member && bCommanded)
        {
            const BYTE Cue = static_cast<USquadStance*>(Stance->GetDefaultObject())->ActivateCue;
            AddVoiceLine(SquadLeader, Cue, Stance, 2.f);
            // the same order given too often gets an answer of its own
            if (RecentDirectCommandCount > 3)
                AddVoiceLineWithTimeout(Member, 0x62, Stance, 2.f, 15.f);
            else
                AddVoiceLineWithTimeout(Member, Cue, Stance, 2.f, -1.f);
        }
    }
}

void ACTSquadNative::PrepareObjective()
{
    bObjectivePrepped = 1;
    const INT Index = CurrentObjective;
    if (Index >= Objectives.Num())
    {
        if (StanceType == 5)
            ChangeStance(UStanceFormUp::StaticClass(), 0, nullptr);
        return;
    }
    if (Index == NextGoto)
    {
        LatestGotoPoint = Cast<ANavigationPoint>(Objectives[NextGoto].Actor);
        if (StanceType == 5)
        {
            FormationFocus = LatestGotoPoint;
            AssignMovementRoles(1);
            SetupTethers(GetStanceParams());
            LastSDChangeTime = Level->TimeSeconds;
            SetupSearchAndDestroyIcon();
        }
        return;
    }
    if (Index == NextWaitFor)
        return;
    FSquadObjective& Objective = Objectives[Index];
    // 1 wait for an event, 3 run a marker
    if (Objective.ObjectiveType == 1)
    {
        CurrentObjective = Index + 1;
        bObjectivePrepped = 0;
    }
    else if (Objective.ObjectiveType == 3)
    {
        ASquadMarker* Marker = Cast<ASquadMarker>(Objective.Actor);
        if (Marker && Marker->eventCurrentMarkerAction() == 1 && (Objective.bMarkerAllStances || StanceType == 5))
        {
            if (APawn* Member = GetClosestSquadMemberTo(Marker->Location, nullptr, 0, 0, 1e10f))
                Marker->eventExecuteMarker(Member);
            else
                GLog->Logf(TEXT("ACTSquadNative::PrepareObjective: trying to execute marker %s but no instigator"), Marker->GetName());
        }
        CurrentObjective++;
        bObjectivePrepped = 0;
    }
}

void ACTSquadNative::CheckGotoForCompletion(INT Index)
{
    if (Index >= Objectives.Num() || Index >= NextWaitFor)
        return;
    APawn* Checker = SquadLeader;
    // search and destroy measures from the member with movement role 3
    if (!bUsePlayerPosForObjectives && StanceType == 5)
        Checker = GetMember(static_cast<BYTE>(3));
    if (!Checker)
        return;
    const FSquadObjective& Objective = Objectives[Index];
    const FLOAT Radius = Objective.Radius > 1.f ? Objective.Radius : DefaultSearchAndDestroyRadius;
    if (!Objective.Actor || (Objective.Actor->Location - Checker->Location).SizeSquared() < Radius * Radius)
        CompleteGotoObjective(Index);
}

void ACTSquadNative::CompleteGotoObjective(INT Index)
{
    if (NextGoto == Index || NextRequiredGoto == Index)
    {
        CurrentObjective = Index;
        CompleteObjective(Index);
    }
}

void ACTSquadNative::CompleteObjective(INT Index)
{
    FSquadObjective& Objective = Objectives[Index];
    if (SquadLeader)
    {
        if (APlayerController* Player = Cast<APlayerController>(SquadLeader->Controller))
        {
            if (Player->Pawn && Objective.CompleteSound)
                Player->Pawn->PlayOwnedSound(Objective.CompleteSound, 0);
            // the hud shows the objective's text
            if (Player->myHUD && Objective.CompleteText.Len())
                NOT_DECOMPILED(0x00205025);
        }
    }
    // 0 and 2 are gotos, 1 and 2 wait for an event
    if (Objective.ObjectiveType == 0 || Objective.ObjectiveType == 2)
    {
        if (Index == NextRequiredGoto)
            NextGoto = NextRequiredGoto = NextRequiredGoto + 1;
        else
            NextGoto++;
        SetupNextGoto();
    }
    if (Objective.ObjectiveType == 1 || Objective.ObjectiveType == 2)
    {
        NextWaitFor++;
        SetupNextTrigger();
    }
    if (Index == CurrentObjective)
    {
        bObjectivePrepped = 0;
        CurrentObjective = Index + 1;
    }
}

void ACTSquadNative::SetupNextGoto()
{
    const INT Count = Objectives.Num();
    if (NextGoto >= Count)
        return;
    while (Objectives[NextGoto].ObjectiveType != 0 && Objectives[NextGoto].ObjectiveType != 2)
        if (++NextGoto >= Objectives.Num())
            return;
    FSquadObjective& Objective = Objectives[NextGoto];
    if (!Objective.Actor)
        return;
    if (Objective.bOptional)
    {
        // the next goto that has to be reached
        NextRequiredGoto = NextGoto;
        while (NextRequiredGoto < Count)
        {
            const FSquadObjective& Other = Objectives[NextRequiredGoto];
            if (Other.Actor && (Other.ObjectiveType == 0 || Other.ObjectiveType == 2) && !Other.bOptional)
                break;
            if (++NextRequiredGoto >= Objectives.Num())
                return;
        }
        return;
    }
    if (Objective.Actor->IsA(ANavigationPoint::StaticClass()))
    {
        NextGotoPoint = static_cast<ANavigationPoint*>(Objective.Actor);
        NextRequiredGoto = NextGoto;
    }
}

void ACTSquadNative::SetupNextTrigger()
{
    HiddenTag = NAME_None;
    while (NextWaitFor < Objectives.Num())
    {
        const FSquadObjective& Objective = Objectives[NextWaitFor];
        if (Objective.ObjectiveType == 1 || Objective.ObjectiveType == 2)
        {
            HiddenTag = Objective.Tag;
            return;
        }
        NextWaitFor++;
    }
}

APawn* ACTSquadNative::GetIncapacitatedMember(UBOOL bIncludeLeader)
{
    for (INT i = bIncludeLeader ? 0 : 1; i < SquadMembers.Num(); i++)
    {
        APawn* Member = SquadMembers[i].Pawn;
        // 0x00202719
        if (Member && Member->IsIncapacitated() && !Member->bBeingRevivedByPlayer)
            return Member;
    }
    return nullptr;
}

INT ACTSquadNative::FindAssignmentIndex(UClass* GoalClass, AActor* Subject, INT Start) const
{
    for (INT i = Start; i < Assignments.Num(); i++)
        if (Assignments[i].Goal->GetClass() == GoalClass && Assignments[i].Subject == Subject)
            return i;
    return -1;
}

INT ACTSquadNative::FindAssignmentIndexByOwner(UObject* Owner, APawn* Member, INT Start) const
{
    for (INT i = Start; i < Assignments.Num(); i++)
        if (Assignments[i].Owner == Owner && (!Member || Member == Assignments[i].Member))
            return i;
    return -1;
}

void ACTSquadNative::RemoveAssignment(INT Index, UBOOL bRemoveGoal)
{
    if (Index < 0)
        return;
    FSquadAssignment& Assignment = Assignments[Index];
    if (bRemoveGoal && Assignment.Goal)
    {
        ACTBot* Bot = Cast<ACTBot>(Assignment.Member->Controller);
        // faithful: an assignment of a member that is no longer a bot is left in the list
        if (!Bot)
            return;
        if (UStateObject* State = Bot->GetStateObject(Assignment.StateClass, 0))
            State->Goals->RemoveGoal(Assignment.Goal);
    }
    Assignments.Remove(Index, 1);
}

void ACTSquadNative::RemoveAssignmentsByOwner(UObject* Owner, APawn* Member)
{
    for (INT i; (i = FindAssignmentIndexByOwner(Owner, Member, 0)) >= 0;)
        RemoveAssignment(i, 1);
}

FSquadAssignment& ACTSquadNative::AddAssignment(APawn* Member, UGoalObject* Goal, UObject* Owner, UClass* StateClass, UBOOL bParallelGoal)
{
    FSquadAssignment& Assignment = Assignments[Assignments.Add()];
    Assignment.Member = Member;
    Assignment.Subject = Goal->GetSubject();
    Assignment.Goal = Goal;
    Assignment.Owner = Owner;
    Assignment.bParallelGoal = bParallelGoal;
    Assignment.StateClass = StateClass;
    return Assignment;
}

UGoalObject* ACTSquadNative::AddSquadGoal(APawn* Member, FLOAT Utility, UGoalObject* Goal, UObject* Owner, UBOOL bParallelGoal, UBOOL bByUtility)
{
    ACTBot* Bot = Cast<ACTBot>(Member->Controller);
    if (!Bot)
        return nullptr;
    UStateObject* State = Bot->GetStateObject(UStateSquad::StaticClass(), 1);
    Goal->TopLevel = 1;
    Goal->Utility = Utility;
    if (bByUtility)
        State->Goals->InsertGoalByUtility(Goal);
    else
        State->Goals->AddGoal(Goal);
    AddAssignment(Member, Goal, Owner, UStateSquad::StaticClass(), bParallelGoal);
    return Goal;
}

void ACTSquadNative::SetRallyLocation(ANavigationPoint* Point, UBOOL bHidden, AActor* Marker)
{
    if (!Marker)
        Marker = RallyActor;
    if (!Point)
    {
        Marker->bHidden = 1;
        return;
    }
    FVector Location = Point->Location;
    Location.Z -= Point->CollisionHeight;
    XLevel->FarMoveActor(Marker, Location, 0, 1, 0);
    Marker->bHidden = bHidden;
}

void ACTSquadNative::SetupSDIcon(INT Index, AActor* Marker)
{
    if (Index >= Objectives.Num())
        return;
    const UBOOL bHideIcon = Level->Game->bHideSquadSDIcon;
    if (AActor* Actor = Objectives[Index].Actor)
        SetRallyLocation(Actor->GetAnchor(), bHideIcon, Marker);
    if (Level->Game->bHideSquadSDIcon)
        return;
    const FSquadObjective& Objective = Objectives[Index];
    const FLOAT Radius = Objective.Radius > 1.f ? Objective.Radius : DefaultSearchAndDestroyRadius;
    if (UStaticMesh* Mesh = Objective.bOptional ? OptionalSDMesh : SearchAndDestroyMesh)
    {
        Marker->SetStaticMesh(Mesh);
        Marker->SetDrawScale(Radius * (1.f / 512.f));
    }
}

void ACTSquadNative::SetupSearchAndDestroyIcon()
{
    SetupSDIcon(NextRequiredGoto, RallyActor);
    if (NextGoto == NextRequiredGoto)
        OptionalRallyActor->bHidden = 1;
    else
        SetupSDIcon(NextGoto, OptionalRallyActor);
}

void ACTSquadNative::SetupTethers(USquadStance* Params)
{
    TetherHighPriority = Params->TetherHighPriority;
    TetherLowPriority = Params->TetherLowPriority;
    TetherHPActivateRadiusSqr = Params->TetherHPActivateRadius * Params->TetherHPActivateRadius;
    TetherLPActivateRadiusSqr = Params->TetherLPActivateRadius * Params->TetherLPActivateRadius;
    TetherHPDeactivateRadiusSqr = Params->TetherHPDeactivateRadius * Params->TetherHPDeactivateRadius;
    TetherLPDeactivateRadiusSqr = Params->TetherLPDeactivateRadius * Params->TetherLPDeactivateRadius;
    for (INT i = 1; i < SquadMembers.Num(); i++)
        SetupMemberTether(SquadMembers[i].Pawn, Params);
}

void ACTSquadNative::SetupMemberTether(APawn* Member, USquadStance* Params)
{
    NOT_DECOMPILED(0x00203347);
}

void ACTSquadNative::PurgeStanceOrderLines()
{
    for (INT i = 0; i < VoiceLines.Num(); i++)
    {
        UObject* Subject = VoiceLines[i].Subject;
        if (Subject && Subject->IsA(UClass::StaticClass()) && static_cast<UClass*>(Subject)->SuperField == USquadStance::StaticClass())
        {
            VoiceLines.Remove(i, 1);
            i--;
        }
    }
}

void ACTSquadNative::ReceiveStimulus(UStimulus* Stimulus)
{
    if (Stimulus->Responses)
        return;
    APawn* Closest = GetClosestSquadMemberTo(Stimulus->Location, nullptr, 0, 1, 1e10f);
    BYTE Cue;
    FLOAT TriggerInterval = 2.f;
    switch (Stimulus->StimType)
    {
    // ST_DemolitionExplode
    case 14:
        Cue = 0xaa;
        TriggerInterval = 0.f;
        break;
    // ST_ProxMineExplode
    case 15:
        Cue = 0x7a;
        break;
    // ST_JetpackExplosion
    case 17:
        Cue = 0x34;
        TriggerInterval = 60.f;
        break;
    default:
        return;
    }
    if (Closest)
        AddVoiceLineWithTimeout(Closest, Cue, nullptr, 4.f, TriggerInterval);
    Stimulus->Responses++;
}

// ---------------------------------------------------------------------------------------------- markers

void ACTMarker::RemoveParticipant(INT Index)
{
    ASquadMarker::RemoveParticipant(Index);
    ACTBot* Bot = static_cast<ACTBot*>(Participants[Index].Member->Controller);
    Bot->BestUtility = 0.f;
    Bot->SetMarkerStatePriority(0.f, 0);
    Bot->ForceDecision();
    Bot->ReserveNode(nullptr);
}

UBOOL ACTMarker::FinishMarker()
{
    ACTSquadNative* CTSquad = Cast<ACTSquadNative>(Squad);
    if (!ASquadMarker::FinishMarker())
        return 0;
    if (CTSquad)
        CTSquad->AssignMovementRoles(0);
    return 1;
}

void ACTMarker::MakeObsolete()
{
    static FName NAME_Disabled(TEXT("Disabled"), FNAME_Intrinsic);
    if (bMarkerActive)
        FinishMarker();
    GotoState(NAME_Disabled);
    if (Squad)
        static_cast<ACTSquadNative*>(Squad)->RemoveAssignmentsByOwnerAll(this);
}

// 0x001ffa66
void ACTMarker::execMakeObsolete(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    MakeObsolete();
}

// ---------------------------------------------------------------------------------------------- traps

void AActivateTrap::IncrementRadiusTrapReferences()
{
    if (bSetTrapReferences)
        return;
    bSetTrapReferences = 1;
    for (ANavigationPoint* Nav = Level->NavigationPointList; Nav; Nav = Nav->nextNavigationPoint)
    {
        if ((Location - Nav->Location).SizeSquared() < TriggerRadius * TriggerRadius)
        {
            Nav->TrapCount++;
            Nav->bSquadShouldCrouch = 1;
        }
    }
}

void AActivateTrap::DecrementRadiusTrapReferences()
{
    if (!bSetTrapReferences)
        return;
    bSetTrapReferences = 0;
    for (ANavigationPoint* Nav = Level->NavigationPointList; Nav; Nav = Nav->nextNavigationPoint)
    {
        if ((Location - Nav->Location).SizeSquared() < TriggerRadius * TriggerRadius && --Nav->TrapCount == 0)
            Nav->bSquadShouldCrouch = 0;
    }
}

// 0x001ff5d0
void AActivateTrap::execIncrementRadiusTrapReferences(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    IncrementRadiusTrapReferences();
}

// 0x001ff5fd
void AActivateTrap::execDecrementRadiusTrapReferences(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    DecrementRadiusTrapReferences();
}
