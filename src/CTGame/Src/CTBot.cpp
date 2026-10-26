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
    if (!Stimulus)
        return 0;
    if (CurrentState && CurrentState->ProcessStimulus(Stimulus))
        return 1;
    const BYTE Response = GetStimulusResponse(Stimulus);
    switch (Response)
    {
    case 5:
        Pawn->bWantsToCrouch = 1;
        return 1;
    case 8:
    {
        // dodge to the left or right
        if (Pawn->Physics == 2)
            return 0;
        // the xbox crosses an uninitialised vector with up here, so the side it dodges to is garbage; the port uses
        // zero, which leaves both dodge points at the pawn
        const FVector Unset(0.f, 0.f, 0.f);
        const FVector Side = (Unset ^ FVector(0.f, 0.f, 1.f)) * Pawn->DodgeDistance;
        const UBOOL bLeft = CanMoveTo(Pawn->Location + Side, nullptr);
        const UBOOL bRight = CanMoveTo(Pawn->Location - Side, nullptr);
        if (!bLeft && !bRight)
            return 0;
        MainGoals->Clear();
        ReserveNode(nullptr);
        FName Anim = NAME_DodgeRight;
        if (bLeft && (!bRight || appRand() * (1.f / 32767.f) > 0.5f))
            Anim = NAME_DodgeLeft;
        ReflexGoals->AddGoal(new(GetOuter()) UGOAL_PlayAnim(Anim, NAME_None, 0, 1e10f, 0, 3));
        FPhysicsData Falling = {};
        // PHYS_Falling; the xbox leaves the rest unset
        Falling.Physics = 2;
        MainGoals->AddGoal(new(GetOuter()) UGOAL_ChangePhysics(1, Falling));
        return 1;
    }
    case 9:
    case 12:
    {
        if (!CanDodge() || ReflexGoals->Head || !Stimulus->Subject)
            return 0;
        AActor* Subject = Stimulus->Subject;
        if (Subject->bDeleteMe || Subject->Velocity.X * Subject->Velocity.X + Subject->Velocity.Y * Subject->Velocity.Y >= 65536.f)
            return 0;
        // ST 16 reacts from further away
        const FLOAT Range = Stimulus->StimType == 16 ? 640.f : 512.f;
        const FLOAT DX = Pawn->Location.X - Stimulus->Location.X;
        const FLOAT DY = Pawn->Location.Y - Stimulus->Location.Y;
        if (DY * DY + DX * DX < Range * Range)
            return DoGrenadeReaction(Stimulus, ReflexGoals);
        if (Response == 9)
            return 0;
        return DoShieldReaction(Stimulus, ReflexGoals);
    }
    case 11:
    {
        // bumped
        APawn* Instigator = Stimulus->Instigator;
        if (!Instigator || !Instigator->Controller)
            return 1;
        const FLOAT SinceLast = Level->TimeSeconds - LastBumpTime;
        if (SinceLast >= 3.f)
        {
            BumpCount = 0;
        }
        else if (Instigator->Controller->bIsPlayer && SinceLast > 0.5f)
        {
            BumpCount++;
            if (BumpCount % 4 == 0)
                Pawn->PlayOwnedCue(100, 10.f);
        }
        LastBumpTime = Level->TimeSeconds;
        // bumped from behind does nothing
        if ((Pawn->Velocity | (Instigator->Location - Pawn->Location)) < 0.f)
            return 1;
        if (!Instigator->Controller->bIsPlayer || !CanDodgeNow || ReflexGoals->Head)
            return 0;
        return DoBumpResponse(Stimulus, ReflexGoals);
    }
    case 14:
    {
        // melee
        APawn* Instigator = Stimulus->Instigator;
        if (!Instigator || Instigator->eventIsDeadOrIncapacitated() || !Instigator->bPerceivedAsThreat)
            return 1;
        if (!CanDodgeNow || ReflexGoals->Head || Instigator->bNeverMeleeMe)
            return 1;
        if (!Instigator->IsA(ACTPawn::StaticClass()))
        {
            DoMeleeAttack(Instigator, ReflexGoals);
            return 1;
        }
        ReflexGoals->AddGoal(new(GetOuter()) UGOAL_FinishingMove(static_cast<ACTPawn*>(Instigator)));
        return 1;
    }
    case 16:
        if (!CanDodgeNow || ReflexGoals->Head)
            return 0;
        return DoShieldReaction(Stimulus, ReflexGoals);
    default:
        // a weapon stimulus
        if (Stimulus->Group() != 8)
            return 0;
        ShotCounter = 0;
        if (CanReloadNow)
        {
            DoReload(ReflexGoals);
            return 1;
        }
        StopShooting();
        ShouldReloadSoon = 1;
        return 1;
    }
}

BYTE ACTBot::GetStimulusResponse(UStimulus* Stimulus)
{
    if (Stimulus->IsHostile(Pawn))
        return HostileStimuliResponses[Stimulus->Group()];
    return BenignStimuliResponses[Stimulus->Group()];
}

UBOOL ACTBot::CanDodge()
{
    return Pawn && Pawn->bCanDodge && CanDodgeNow && Level->TimeSeconds > NextDodgeTime;
}

void ACTBot::StopShooting()
{
    bWantsToFire = 0;
    bFire = 0;
    if (Pawn && Pawn->Weapon)
    {
        ShotCounter = 0;
        Pawn->Weapon->eventServerStopFire();
    }
}

void ACTBot::Stop()
{
    MoveTarget = nullptr;
    if (!Pawn)
        return;
    Pawn->Acceleration = FVector(0.f, 0.f, 0.f);
    // PHYS_Flying
    if (Pawn->Physics == 4)
        Pawn->Velocity = FVector(0.f, 0.f, 0.f);
}

void ACTBot::SnapRotationTo(const FVector& Dir)
{
    if (!Pawn)
        return;
    Pawn->Rotation = Dir.Rotation();
    Pawn->Acceleration = FVector(0.f, 0.f, 0.f);
    Pawn->Velocity = FVector(0.f, 0.f, 0.f);
}

UBOOL ACTBot::IsClearTo(const FVector& Dest, UBOOL bActors, UBOOL bLevel, const FVector& Extent, AActor* Ignore)
{
    DWORD TraceFlags = bActors ? 0x302c6 : 0x240;
    if (bLevel)
        TraceFlags |= 1;
    FCheckResult Hit(1.f);
    XLevel->SingleLineCheck(Hit, Pawn, Dest, Pawn->Location, TraceFlags, Extent);
    return !Hit.Actor || Hit.Actor == Ignore;
}

UBOOL ACTBot::CanMoveTo(const FVector& Dest, AActor* Ignore)
{
    if (!IsClearTo(Dest, 1, 1, FVector(0.f, 0.f, 0.f), Ignore))
        return 0;
    // PHYS_Flying needs no floor
    if (Pawn->Physics == 4)
        return 1;
    const FVector Below(Dest.X, Dest.Y, Dest.Z - Pawn->CollisionHeight * 1.5f);
    FCheckResult Hit(1.f);
    XLevel->SingleLineCheck(Hit, Pawn, Below, Dest, 0x286, FVector(0.f, 0.f, 0.f));
    return Hit.Actor && static_cast<double>(Hit.Normal.Z) > 0.7;
}

UBOOL ACTBot::FindLegalMoveDirectionAway(const FVector& From, FVector& OutDir, FLOAT Distance)
{
    if (!Pawn)
        return 0;
    const FVector Away2D(Pawn->Location.X - From.X, Pawn->Location.Y - From.Y, 0.f);
    const FVector Away = Away2D.SafeNormal();
    const FLOAT Dist2D = Away2D.Size();
    OutDir = Away;
    if (CanMoveTo(Pawn->Location + Away * Distance, nullptr))
        return 1;

    // along a path link from the pawn's anchor that heads away
    if (ANavigationPoint* Anchor = Pawn->GetAnchor())
    {
        UReachSpec* Spec = Anchor->GetLinkTowards(Pawn->Location + Away * 1000.f, Pawn, Dist2D <= 128.f ? -1.f : 0.f);
        if (Spec && !Spec->End->bBlocked && Spec->CanPawnTravelLink(Pawn))
        {
            OutDir = (Spec->End->Location - Pawn->Location).SafeNormal();
            const FVector Dest = Pawn->Location + OutDir * Distance;
            const FLOAT DX = Pawn->Location.X - Dest.X;
            const FLOAT DY = Pawn->Location.Y - Dest.Y;
            if (Dist2D * Dist2D < DY * DY + DX * DX && CanMoveTo(Dest, nullptr))
                return 1;
        }
    }

    // 45 and 90 degrees either way, starting at a random one
    static const INT Turns[4] = { 8192, -8192, 16384, -16384 };
    const INT Start = appRand() % 4;
    for (INT i = 0; i < 4; i++)
    {
        OutDir = Away.RotateAngleAxis(Turns[(i + Start) % 4], FVector(0.f, 0.f, 1.f));
        const FVector Dest = OutDir * Distance + Pawn->Location;
        const FLOAT DX = Pawn->Location.X - Dest.X;
        const FLOAT DY = Pawn->Location.Y - Dest.Y;
        if (Dist2D * Dist2D < DY * DY + DX * DX && CanMoveTo(Dest, nullptr))
            return 1;
    }
    return 0;
}

void ACTBot::DoMeleeAttack(APawn* Target, UGoalQueue* Queue)
{
    if (!Queue)
        Queue = CurrentState->Goals;
    Stop();
    Queue->AddGoal(new(GetOuter()) UGOAL_ChangeAimTurn(Focus, 0, 1, 0, 0));
    Queue->AddGoal(new(GetOuter()) UGOAL_TurnTo(Target, 1));
    Queue->AddGoal(new(GetOuter()) UGOAL_PlayAnim(NAME_MeleeAttack, NAME_None, 0, 1e10f, 0, 3));
    Queue->AddGoal(new(GetOuter()) UGOAL_ChangeAimTurn(Focus, 1, 1, 0, 0));
}

UBOOL ACTBot::DoShieldReaction(UStimulus* Stimulus, UGoalQueue* Queue)
{
    if (!Queue)
        Queue = ReflexGoals;
    static FName NAME_shield(TEXT("shield"), FNAME_Intrinsic);
    const FVector Away = FVector(Pawn->Location.X - Stimulus->Location.X, Pawn->Location.Y - Stimulus->Location.Y, 0.f).SafeNormal();
    SnapRotationTo(Away);
    SetFocus(Pawn);
    if (Pawn->bIsCrouched)
        Queue->AddGoal(new(GetOuter()) UGOAL_Sleep(2.f));
    else
        Queue->AddGoal(new(GetOuter()) UGOAL_PlayAnim(NAME_shield, NAME_None, 0, 1e10f, 1, 3));
    return 1;
}

UBOOL ACTBot::DoBumpResponse(UStimulus* Stimulus, UGoalQueue* Queue)
{
    if (!Queue)
        Queue = CurrentState->Goals;
    const FVector Away = FVector(Pawn->Location.X - Stimulus->Location.X, Pawn->Location.Y - Stimulus->Location.Y, 0.f).SafeNormal() * 96.f;
    FVector Side(0.f, 0.f, 0.f);
    APawn* Instigator = Stimulus->Instigator;
    if (Instigator && Instigator->Velocity.SizeSquared() > 1.f)
    {
        // across the way the bumper moves, on the side away from it
        Side = FVector(0.f, 0.f, 1.f) ^ (Instigator->Velocity.SafeNormal() * 96.f);
        if ((Side | Away) < 0.f)
            Side = FVector(0.f, 0.f, 0.f) - Side;
    }
    const FVector Dest = Pawn->Location + Away + Side;
    if (CanMoveTo(Dest, nullptr))
    {
        Queue->AddGoal(new(GetOuter()) UGOAL_GotoPointBlind(Dest, 10.f, 1));
        return 1;
    }
    if (CanMoveTo(Pawn->Location + Away, nullptr))
    {
        Queue->AddGoal(new(GetOuter()) UGOAL_GotoPointBlind(Pawn->Location + Away, 10.f, 1));
        return 1;
    }
    return 0;
}

UBOOL ACTBot::DoGrenadeReaction(UStimulus* Stimulus, UGoalQueue* Queue)
{
    if (!Queue)
        Queue = ReflexGoals;
    SetPawnIdle(2);
    StopShooting();
    // a grenade at its feet that it faces is picked up and thrown back
    AActor* Subject = Stimulus->Subject;
    if (Stimulus->Group() == 5 && Subject && !Subject->bDeleteMe && Subject->IsA(AProjectile::StaticClass()))
    {
        const FVector Delta = Subject->Location - Pawn->Location;
        const FLOAT Reach = Pawn->CollisionRadius * 3.f;
        if (Delta.Z > Pawn->CollisionHeight * -1.2f && Delta.Z < Pawn->CollisionHeight * -0.5f
            && Delta.X * Delta.X + Delta.Y * Delta.Y < Reach * Reach)
        {
            const FVector Dir = FVector(Delta.X, Delta.Y, 0.f).SafeNormal();
            if ((Pawn->Rotation.Vector() | Dir) > 0.75f)
            {
                static FName NAME_GrenadeReturn(TEXT("GrenadeReturn"), FNAME_Intrinsic);
                XLevel->DestroyActor(Subject, 0);
                Queue->AddGoal(new(GetOuter()) UGOAL_ThrowGrenade(Subject->GetClass(), NAME_GrenadeReturn));
                NextDodgeTime = Level->TimeSeconds + MinDodgeTime;
                return 1;
            }
        }
    }

    // dive away as far as the dive animation moves
    const FLOAT DiveLength = Pawn->GetAnimRootTranslation(NAME_GrenadeReaction).Size();
    FVector Dir;
    if (!FindLegalMoveDirectionAway(Stimulus->Location, Dir, DiveLength))
        return DoShieldReaction(Stimulus, Queue);
    if (Stimulus->IsHostile(Pawn) && Stimulus->Group() == 5)
        Pawn->PlayOwnedCue(0x15, 6.f);
    SnapRotationTo(Dir);
    Queue->AddGoal(new(GetOuter()) UGOAL_PlayAnim(NAME_GrenadeReaction, NAME_None, 0, 1e10f, 1, 3));
    // PHYS_Falling
    Queue->AddGoal(new(GetOuter()) UGOAL_ChangePhysics(static_cast<BYTE>(2)));
    Queue->AddGoal(new(GetOuter()) UGOAL_WaitForLanding);
    NextDodgeTime = Level->TimeSeconds + MinDodgeTime;
    return 1;
}

void ACTBot::DoReload(UGoalQueue* Queue)
{
    static FName NAME_WallStandReload(TEXT("WallStandReload"), FNAME_Intrinsic);
    if (!Queue)
        Queue = CurrentState ? CurrentState->Goals : ReflexGoals;
    ShouldReloadSoon = 0;
    if (Pawn->Mesh->GetAnimNamed(NAME_Reload, 1))
    {
        // idle state 9 stands at a wall
        if (Pawn->CurrentIdleState == 9)
        {
            Queue->AddGoal(new(GetOuter()) UGOAL_PlayAnim(NAME_WallStandReload, NAME_None, 0, 1e10f, 0, 3));
        }
        else if (Pawn->Velocity.X == 0.f && Pawn->Velocity.Y == 0.f && Pawn->Velocity.Z == 0.f && !Pawn->bIsCrouched)
        {
            Queue->AddGoal(new(GetOuter()) UGOAL_PlayAnim(NAME_Reload, NAME_None, 0, 1e10f, 0, 3));
        }
        else
        {
            // on the upper body while moving or crouched
            FPlayAnim Anim;
            Anim.Sequence = NAME_Reload;
            Anim.Bone = FName(TEXT("spine1"), FNAME_Add);
            Anim.Channel = 3;
            // the xbox leaves these unset
            Anim.bNoEvents = 0;
            Anim.BlendRate = 0.f;
            Pawn->PlayAnim(Anim);
        }
        if (Pawn->Squad)
            Pawn->Squad->AddVoiceLineWithTimeout(Pawn, 0x1b, nullptr, 0.5f, 30.f);
        else
            Pawn->PlayOwnedCue(0x1b, 30.f);
    }
    StopShooting();
    Pawn->Weapon->eventForceReload();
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
