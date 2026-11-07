#include "CTGamePrivate.h"

using namespace CTGame;

// ---------------------------------------------------------------------------------------------- bot helpers

void ACTBot::Run(UBOOL bRun)
{
    Pawn->bUseAnalogSpeed = 0;
    Pawn->bUseSpeedScaler = 0;
    bShouldWalk = !(Pawn->bCanRun && bRun);
    Pawn->eventSetWalking(bShouldWalk);
}

// ---------------------------------------------------------------------------------------------- goals

void UGOAL_ChangeAimTurn::OnActivate()
{
    // AimTurnGoal 0 an actor, 1 a point, 2 a direction
    switch (AimTurnGoal)
    {
    case 0:
        if (Focus)
            Bot->SetFocus(Focus);
        break;
    case 1:
        Bot->SetFocalPoint(FocalPoint);
        break;
    case 2:
        Bot->SetFocalRotation(FocalDir);
        break;
    }
    Bot->EnableTurning(EnableAim, EnableTurn, TurnExact);
}

void UGOAL_ChangeWeapon::OnActivate()
{
    if (!Weapon)
        Weapon = WeaponChange(Bot->Pawn->Inventory, static_cast<BYTE>(WeaponSlot), 1);
    if (Weapon != Bot->Pawn->Weapon)
    {
        Bot->StopShooting();
        AddGoal(new(GetOuter()) UGOAL_PlayAnim(NAME_Holster, NAME_None, 0, 1e10f, 0, 3));
    }
}

BYTE UGOAL_ChangeWeapon::UpdateSelf(FLOAT DeltaTime)
{
    if (Bot->Pawn->Weapon != Weapon)
    {
        Bot->Pawn->PendingWeapon = Weapon;
        ChangedWeapon(Bot->Pawn);
    }
    return GS_Success;
}

void UGOAL_CheckCorpse::Destroy()
{
    if (!GIsGarbageCollecting && Corpse)
        Corpse->bSaveMyCorpse = OriginalSaveMyCorpse;
    UGoalQueue::Destroy();
}

void UGOAL_CheckCorpse::Deactivate()
{
    Bot->Target = Bot->Enemy;
    Bot->SetFocus(Bot->Pawn);
    UGoalObject::Deactivate();
}

void UGOAL_CheckCorpse::OnActivate()
{
    static FName NAME_DeadBodyShoot(TEXT("DeadBodyShoot"), FNAME_Intrinsic);
    static FName NAME_DeadBodyKick(TEXT("DeadBodyKick"), FNAME_Intrinsic);
    if (!Corpse)
        return;
    if (Bot->Pawn->bCanWalk)
        Bot->Run(0);
    AddGoal(new(GetOuter()) UGOAL_Follow(Corpse, 60.f, 1));
    AddGoal(new(GetOuter()) UGOAL_PlayAnim(Bot->bCheckCorpseFire ? NAME_DeadBodyShoot : NAME_DeadBodyKick, NAME_None, 0, 1e10f, 0, 3));
    AddGoal(new(GetOuter()) UGOAL_PlaySound(Bot->bCheckCorpseFire ? 0x3a : 0x39, Corpse, 1.f, 2.f));
    AddGoal(new(GetOuter()) UGOAL_Sleep(2.f));
    Bot->Target = Corpse;
    Bot->SetFocus(Corpse);
}

BYTE UGOAL_CheckCorpse::UpdateSelf(FLOAT DeltaTime)
{
    if (Corpse && Corpse->bIncapacitated)
        Corpse->eventBleedOut();
    return GS_Success;
}

void UGOAL_Crouch::OnActivate()
{
    Bot->Crouch(Crouch);
}

void UGOAL_ExecuteMarker::OnActivate()
{
    if (!Marker)
        return;
    const BYTE Action = Marker->eventCurrentMarkerAction();
    if (Action == 1 || (Action == 2 && bCancelIfUnderway))
        Marker->eventExecuteMarker(Bot->Pawn);
}

void ACTBot::SetGestureSuite(BYTE Suite)
{
    if (Suite != 1 && Suite != GestureSuite)
        NextIdleGestureTime = (appRand() * (1.f / 32767.f) + 1.f) * 4.f + Level->TimeSeconds;
    GestureSuite = Suite;
}

// ---------------------------------------------------------------------------------------------- follow

ANavigationPoint* UGOAL_Follow::GetFollowAnchor()
{
    if (FollowTarget->IsA(APawn::StaticClass()))
    {
        if (UReachSpec* Link = static_cast<APawn*>(FollowTarget)->CurrentLink)
            return Link->End;
    }
    return FollowTarget->GetAnchor();
}

FVector UGOAL_Follow::GetFollowDirection(FVector& Location)
{
    const FVector Facing = FollowTarget->Rotation.Vector();
    const FVector Dir = FVector(Facing.X, Facing.Y, 0.f).SafeNormal();
    if (Formation)
    {
        const FVector Offset = GetFollowOffset();
        Location = Location + Dir * Offset.X - (Dir ^ FVector(0.f, 0.f, 1.f)) * Offset.Y;
    }
    return Dir;
}

FVector UGOAL_Follow::GetFollowLocation()
{
    FVector Location = FollowTarget->Location + FollowTarget->Velocity * 0.25f;
    GetFollowDirection(Location);
    return Location;
}

UBOOL UGOAL_Follow::NeedsToMove()
{
    if (!FollowTarget)
        return 0;
    if (!Formation)
    {
        if ((Bot->Pawn->Location - FollowTarget->Location).SizeSquared() <= MaximumDistance * MaximumDistance)
            return 0;
    }
    else if (FollowTarget->Velocity.IsZero())
    {
        if ((Bot->Pawn->Location - GetFollowLocation()).SizeSquared() <= 10000.f)
            return 0;
    }
    return 1;
}

void UGOAL_Follow::Deactivate()
{
    Bot->MoveTarget = nullptr;
    Bot->SetFocus(Bot->Pawn);
    UGoalObject::Deactivate();
}

void UGOAL_Follow::OnActivate()
{
    bNoPath = 0;
    if (Bot->Pawn)
        PreviousLocation = Bot->Pawn->Location;
}

BYTE UGOAL_Follow::PreUpdate(FLOAT DeltaTime)
{
    if (!FollowTarget)
        return GS_PlanFailure;
    if (SucceedOnApproach && (Bot->Pawn->Location - FollowTarget->Location).SizeSquared() <= MinimumDistance * MinimumDistance)
        return GS_Success;
    return GS_InProgress;
}

FVector UGOAL_SquadFollow::GetFollowOffset()
{
    return Bot->Pawn->Squad->GetFormationOffset(Bot->Pawn, static_cast<APawn*>(FollowTarget));
}

AActor* UGOAL_FollowLink::GetSubject() const
{
    return Link->End;
}

// ---------------------------------------------------------------------------------------------- bacta and doors

AActor* UGOAL_GetBacta::GetSubject() const
{
    return Dispenser;
}

UBOOL UGOAL_GetBacta::Replan()
{
    Clear();
    Stage = 0;
    ANavigationPoint* Spot = Dispenser->NavPts[0];
    Bot->ReserveNode(Spot);
    AddGoal(new(GetOuter()) UGOAL_Goto(Spot, static_cast<UBOOL>(1)));
    Bot->SetGestureSuite(0);
    Bot->GestureGoals->Clear();
    return 1;
}

void UGOAL_GetBacta::Deactivate()
{
    if (Bot)
    {
        Bot->ExecutingCriticalGoal = 0;
        Bot->ReserveNode(nullptr);
        // stops the upper body channel
        FPlayAnim Anim;
        Anim.Channel = 3;
        // the xbox leaves these unset
        Anim.bNoEvents = 0;
        Anim.BlendRate = 0.f;
        Bot->Pawn->PlayAnim(Anim);
        Bot->Machine = nullptr;
        if (Stage < 3)
            AbortSetup(Dispenser);
        Bot->CanDodgeNow = 1;
    }
    UGoalObject::Deactivate();
}

bool UGOAL_GetBacta::ModifySquadActionInfo(INT& IconX, INT& IconY, FString& Info)
{
    IconX = 1;
    IconY = 7;
    Info = TEXT("Obtaining Bacta");
    return true;
}

void UGOAL_GetBacta::OnActivate()
{
    static FName NAME_BactaDispenserStart(TEXT("BactaDispenserStart"), FNAME_Intrinsic);
    Replan();
    if (Bot->Pawn->Squad)
        Bot->Pawn->Squad->UpdateSquadActionInfo(Bot->Pawn);
}

BYTE UGOAL_GetBacta::PreUpdate(FLOAT DeltaTime)
{
    if (!Dispenser)
        return GS_PlanFailure;
    ASquadMarker* Marker = Dispenser->SquadMarker;
    if (Marker && Marker->bMarkerActive && Bot->Pawn->SquadMarker != Marker)
        return GS_PlanFailure;
    if (Dispenser->User && Dispenser->User != Bot)
        return GS_PlanFailure;
    ANavigationPoint* Spot = Dispenser->NavPts[0];
    if (Spot->referenceCount < 2 && (Spot->referenceCount == 0 || Bot->ReservedNode == Spot))
        return GS_InProgress;
    return GS_PlanFailure;
}

UBOOL UGOAL_GoThroughDoor::Replan()
{
    AddGoal(new(GetOuter()) UGOAL_Goto(Link->Start, 0.f));
    AddGoal(new(GetOuter()) UGOAL_FollowLink(Link, 0));
    return 1;
}

void UGOAL_GoThroughDoor::OnActivate()
{
    if (Link)
        Replan();
}

// ---------------------------------------------------------------------------------------------- goto

void ACTBot::FullStop()
{
    Stop();
    if (Pawn)
        Pawn->Velocity = FVector(0.f, 0.f, 0.f);
}

FLOAT ACTBot::GeneratePathingGoals(ANavigationPoint* Start, ANavigationPoint* End, UGoalQueue* Queue, UBOOL bIgnoreBlocked)
{
    FLOAT Length = -1.f;
    if (Level->Reachable(Start, End, Pawn, bIgnoreBlocked))
    {
        TArray<UReachSpec*> Path;
        Length = Pawn->FindPath(Start, End, Path, bIgnoreBlocked);
        if (Length > 0.f)
            GenerateGoalsFromPath(Path, Queue, Length, 1e20f);
    }
    return Length;
}

void ACTBot::GenerateGoalsFromPath(TArray<UReachSpec*>& Path, UGoalQueue* Queue, FLOAT Length, FLOAT MaxDist)
{
    INT i = 0;
    for (; i < Path.Num(); i++)
    {
        const FLOAT Remaining = Length - static_cast<FLOAT>(Path[i]->Distance);
        if (Remaining <= MaxDist)
            break;
        Length = Remaining;
    }
    // the path runs from the end back, so each link goes to the front
    for (; i < Path.Num(); i++)
        Queue->AddGoalToFront(new(Queue->GetOuter()) UGOAL_FollowLink(Path[i], i == 0 && Length < MaxDist));
}

UBOOL UGOAL_Goto::Replan()
{
    FLOAT PathLength = -1.f;
    Bot->FinalDestination = Destination;
    ANavigationPoint* Anchor = Bot->Pawn->GetAnchor();
    if (!Goal)
        Goal = Bot->Level->FindBestEndAnchor(Bot->Pawn, Destination, Anchor);
    UBOOL bPathed = 0;
    if (Anchor && Goal)
    {
        PathLength = Bot->GeneratePathingGoals(Anchor, Goal, this, bOverrideBlocked);
        bPathed = PathLength >= 0.f;
    }
    // PHYS_Flying goes straight without a path
    if (!bPathed && Bot->Pawn->Physics != 4)
    {
        Status = GS_PlanFailure;
        return 0;
    }
    if (Bot->bAutoSelectRunOrWalk)
        Bot->Run(400.0 < static_cast<double>(PathLength));
    if (Goal != Bot->ReservedNode)
        Bot->ReserveNode(nullptr);
    return 1;
}

void UGOAL_Goto::Deactivate()
{
    Bot->MoveTarget = nullptr;
    Bot->Stop();
    UGoalObject::Deactivate();
}

BYTE UGOAL_Goto::PreUpdate(FLOAT DeltaTime)
{
    if (!Goal)
        return GS_PlanFailure;
    if (ToleranceSquared <= 0.f || ToleranceSquared <= (Bot->Pawn->Location - ToleranceCheckLocation).SizeSquared())
        return GS_InProgress;
    Bot->Stop();
    Clear();
    return GS_Success;
}

BYTE UGOAL_Goto::UpdateSelf(FLOAT DeltaTime)
{
    APawn* P = Bot->Pawn;
    const UBOOL bOnPerch = P->GetAnchor() && P->Anchor->IsA(APerch::StaticClass());
    const UBOOL bSpecialGoal = Goal && (Goal->IsA(AJumpDest::StaticClass()) || Goal->IsA(APerch::StaticClass()));
    if (P->Anchor != Goal && P->bCanJump && (bSpecialGoal || bOnPerch))
    {
        AddGoal(new(GetOuter()) UGOAL_JumpTo(Goal));
        return GS_InProgress;
    }
    // the squad leader stands on the goal: say so and wait a second
    APawn* Leader = P->Squad ? P->Squad->SquadLeader : nullptr;
    if (Leader && P != Leader && (Goal->Location - Leader->Location).SizeSquared() < P->CollisionRadius * P->CollisionRadius)
    {
        P->Squad->AddVoiceLineWithTimeout(P, 100, nullptr, 1.f, 15.f);
        Bot->Stop();
        AddGoal(new(GetOuter()) UGOAL_TurnTo(Goal, 0));
        AddGoal(new(GetOuter()) UGOAL_Sleep(1.f));
        return GS_InProgress;
    }
    if (!P->moveToward(Destination, nullptr))
        return GS_InProgress;
    Bot->Stop();
    if (bMatchOrientation)
    {
        AddGoal(new(GetOuter()) UGOAL_TurnTo(Goal->Rotation, 1));
        bMatchOrientation = 0;
        return GS_InProgress;
    }
    return GS_Success;
}

void UGOAL_GotoPointBlind::OnActivate()
{
    Bot->MoveTarget = nullptr;
    Bot->Destination = Goal;
    Bot->Pawn->setMoveTimer((Goal - Bot->Pawn->Location).Size());
}

BYTE UGOAL_GotoPointBlind::PreUpdate(FLOAT DeltaTime)
{
    if ((Bot->Pawn->Location - Goal).SizeSquared() >= ToleranceSquared)
        return GS_InProgress;
    if (StopUponCompletion)
        Bot->FullStop();
    return GS_Success;
}

BYTE UGOAL_GotoPointBlind::UpdateSelf(FLOAT DeltaTime)
{
    Bot->MoveTimer -= Bot->Pawn->AvgPhysicsTime;
    // PHYS_Falling keeps going
    if (!Bot->Pawn->moveToward(Goal, nullptr) && (Bot->MoveTimer >= 0.f || Bot->Pawn->Physics == 2))
        return GS_InProgress;
    if (StopUponCompletion)
        Bot->FullStop();
    return GS_Success;
}

// ---------------------------------------------------------------------------------------------- animation and sound

void UGOAL_PlayAnim::OnActivate()
{
    APawn* P = Bot->Pawn;
    if (UMesh* Mesh = P->Mesh)
    {
        if (Bone != NAME_None)
        {
            if (USkeletalMesh* Skel = Cast<USkeletalMesh>(Mesh))
                for (INT i = 0; i < Skel->AttachAliases.Num(); i++)
                    if (Skel->AttachAliases[i].Alias == Bone)
                        Bone = Skel->AttachAliases[i].BoneName;
        }
        if (P->Mesh->GetAnimNamed(Sequence, 1))
        {
            FPlayAnim Anim;
            Anim.Sequence = Sequence;
            Anim.bLoop = bLoop;
            Anim.Bone = Bone;
            Anim.Channel = Channel;
            // the xbox leaves these unset
            Anim.bNoEvents = 0;
            Anim.BlendRate = 0.f;
            P->PlayAnim(Anim);
        }
    }
    if (DisableImpactAnims)
    {
        P->MinImpactInterval = -1.f;
        P->bDisallowPainAnims = 1;
    }
    if (Bone == NAME_None && Channel == 3 && !bLoop && P->GetAnimRootTranslation(Sequence).SizeSquared() > 100.f)
        IsADodge = 1;
    if (IsADodge)
        SetDodgeStart(P);
}

void UGOAL_PlayAnim::Deactivate()
{
    if (APawn* P = Bot->Pawn)
    {
        if (Sequence != NAME_None && P->IsPlayingAnim(Sequence, Bone))
        {
            // stops the channel
            FPlayAnim Anim;
            Anim.Bone = Bone;
            Anim.Channel = 3;
            Anim.bNoEvents = 0;
            Anim.BlendRate = 0.f;
            P->PlayAnim(Anim);
        }
        Sequence = NAME_None;
        ChangeAnimation(P);
        if (DisableImpactAnims)
        {
            APawn* Default = static_cast<APawn*>(P->GetClass()->GetDefaultObject());
            P->MinImpactInterval = Default->MinImpactInterval;
            P->bDisallowPainAnims = Default->bDisallowPainAnims;
        }
    }
    UGoalObject::Deactivate();
}

BYTE UGOAL_PlayAnim::UpdateSelf(FLOAT DeltaTime)
{
    Time -= DeltaTime;
    APawn* P = Bot->Pawn;
    if ((!bLoop || Time >= 0.f) && P->Mesh && P->Mesh->GetAnimNamed(Sequence, 1))
        return P->IsPlayingAnim(Sequence, Bone) ? GS_InProgress : GS_Success;
    return GS_Success;
}

void UGOAL_PlaySound::OnActivate()
{
    APawn* P = Bot->Pawn;
    if (Sound)
    {
        P->PlayOwnedSound(Sound, 0);
    }
    else if (AudioCue)
    {
        if (UseSquadQueue && P->Squad)
            P->Squad->AddVoiceLineWithTimeout(P, AudioCue, CueSubject, CueTimeout, CueInterval);
        else
            Sound = P->PlayOwnedCue(AudioCue, CueInterval);
    }
    if (WaitToFinish)
        AddGoal(new(GetOuter()) UGOAL_Sleep(0.1f));
}

BYTE UGOAL_PlaySound::UpdateSelf(FLOAT DeltaTime)
{
    if (WaitToFinish && Sound && IsSoundPlaying(Bot->Pawn, Sound))
        return GS_InProgress;
    return GS_Success;
}

// ---------------------------------------------------------------------------------------------- shooting

void UGOAL_Shoot::OnActivate()
{
    APawn* P = Bot->Pawn;
    if (NumShots == -2)
    {
        if (!P->Weapon)
        {
            NumShots = 0;
        }
        else
        {
            NumShots = P->Weapon->BurstCount;
            if (P->Squad && P->Squad->StanceType == 4)
                NumShots = P->Weapon->ReloadCount;
        }
    }
    // faithful: the weapon is not checked for null here
    if (Time < -1.f)
        Time = NumShots * P->Weapon->ShotDelay * 1.5f + 0.5f;
    if (NumShots)
        Bot->SetShotCounter(NumShots);
    if (Time != -1.f)
        Bot->CurrentShootGoal = this;
}

void UGOAL_Shoot::Deactivate()
{
    if (Time != -1.f)
        Bot->StopShooting();
    if (Bot)
        Bot->CurrentShootGoal = nullptr;
    UGoalObject::Deactivate();
}

BYTE UGOAL_Shoot::UpdateSelf(FLOAT DeltaTime)
{
    if (Time == -1.f || !Bot->Enemy || !Bot->Enemy->IsValidEnemy())
        return GS_Success;
    Time -= DeltaTime;
    if (Time >= 0.f && Bot->ShotCounter && Bot->Pawn->Weapon)
        return GS_InProgress;
    return GS_Success;
}

void UGOAL_ThrowGrenade::OnActivate()
{
    if (GrenadeType)
        Bot->Pawn->ReturnGrenadeClass = GrenadeType;
    Bot->Pawn->PlayOwnedCue(0x14, 5.f);
    AddGoal(new(GetOuter()) UGOAL_PlayAnim(ThrowAnimation, NAME_None, 0, 1e10f, 1, 3));
    Bot->NextGrenadeTime = Bot->Level->TimeSeconds + Bot->MinGrenadeTime;
}

BYTE UGOAL_ThrowGrenade::UpdateSelf(FLOAT DeltaTime)
{
    Bot->Pawn->ReturnGrenadeClass = nullptr;
    return GS_Success;
}

// ---------------------------------------------------------------------------------------------- turning and waiting

void UGOAL_Trigger::OnActivate()
{
    if (Other)
        Trigger(Other, Bot, Bot->Pawn);
}

void UGOAL_TurnTo::OnActivate()
{
    Bot->FullStop();
    OldFocus = Bot->Focus;
    if (Other)
        Bot->SetFocus(Other);
    else if (bUseRotation)
        Bot->SetFocalRotation(Rotation);
    else
        Bot->SetFocalPoint(Location);
    Bot->Pawn->bRotateToDesired = bExact;
}

void UGOAL_TurnTo::Deactivate()
{
    if (Bot && Bot->Pawn)
    {
        if (OldFocus)
            Bot->SetFocus(OldFocus);
        Bot->Pawn->bRotateToDesired = 0;
    }
    UGoalObject::Deactivate();
}

BYTE UGOAL_TurnTo::UpdateSelf(FLOAT DeltaTime)
{
    APawn* P = Bot->Pawn;
    if (!P->bEnableTurn)
        return GS_PlanFailure;
    FLOAT Tolerance = 1024.f;
    if (!P->bRotateToDesired && P->bEnableAim && P->MaxAimYaw != 0.f)
        Tolerance = P->MaxAimYaw * 182.04445f;
    // the yaw difference as a signed 16-bit angle
    INT Delta = static_cast<SWORD>(P->Rotation.Yaw - P->DesiredRotation.Yaw);
    if (Delta < 0)
        Delta = -Delta;
    return Delta < static_cast<INT>(Tolerance) ? GS_Success : GS_InProgress;
}

bool UGOAL_UseActor::ModifySquadActionInfo(INT& IconX, INT& IconY, FString& Info)
{
    IconX = 1;
    IconY = 7;
    Info = TEXT("Retrieving Bacta");
    return true;
}

void UGOAL_UseActor::OnActivate()
{
    AddGoal(new(GetOuter()) UGOAL_Goto(Other->GetAnchor(), 0.f));
    if (Bot->Pawn->Squad && Other->IsA(APickup::StaticClass()))
        Bot->Pawn->Squad->UpdateSquadActionInfo(Bot->Pawn);
}

BYTE UGOAL_UseActor::UpdateSelf(FLOAT DeltaTime)
{
    UsedBy(Other, Bot->Pawn);
    return GS_Success;
}

void UGOAL_WaitForEvent::OnActivate()
{
    Bot->WaitForEventGoal = this;
    Bot->HiddenTag = Event;
}

void UGOAL_WaitForEvent::Deactivate()
{
    if (Bot)
    {
        Bot->WaitForEventGoal = nullptr;
        Bot->HiddenTag = NAME_None;
    }
    UGoalObject::Deactivate();
}

BYTE UGOAL_WaitForLanding::UpdateSelf(FLOAT DeltaTime)
{
    if (!Bot->Pawn)
        return GS_PlanFailure;
    // PHYS_Falling
    return Bot->Pawn->Physics != 2 ? GS_Success : GS_InProgress;
}

BYTE UGOAL_WaitForScriptState::UpdateSelf(FLOAT DeltaTime)
{
    if (!Other || !Other->GetStateFrame())
        return GS_PlanFailure;
    if (State == NAME_Auto)
    {
        if (Other->GetStateFrame()->StateNode->StateFlags & STATE_Auto)
            return GS_Success;
    }
    else if (Other->IsInState(State))
    {
        return GS_Success;
    }
    return Other->bDeleteMe ? GS_PlanFailure : GS_InProgress;
}

BYTE UGOAL_WaitUntilNear::UpdateSelf(FLOAT DeltaTime)
{
    return DistanceSqr <= (Bot->Pawn->Location - Actor->Location).SizeSquared() ? GS_InProgress : GS_Success;
}

// ---------------------------------------------------------------------------------------------- moving, melee, turrets

void UGOAL_MoveAndRotate::OnActivate()
{
    if (bUseRotator)
        Bot->SetFocalRotation(Rotation);
    else
        Bot->SetFocalPoint(LookAt);
    Bot->Pawn->bRotateToDesired = bExact;
    Bot->Pawn->setMoveTimer((Location - Bot->Pawn->Location).Size());
}

void UGOAL_MoveAndRotate::Deactivate()
{
    if (Bot && Bot->Pawn)
        Bot->Pawn->bRotateToDesired = 0;
    UGoalObject::Deactivate();
}

BYTE UGOAL_MoveAndRotate::UpdateSelf(FLOAT DeltaTime)
{
    APawn* P = Bot->Pawn;
    if (!P->bEnableTurn)
        return GS_PlanFailure;
    const UBOOL bArrived = P->moveToward(Location, nullptr);
    FLOAT Tolerance = 1024.f;
    if (!P->bRotateToDesired && P->bEnableAim && P->MaxAimYaw != 0.f)
        Tolerance = P->MaxAimYaw * 182.04445f;
    INT Delta = static_cast<SWORD>(P->Rotation.Yaw - P->DesiredRotation.Yaw);
    if (Delta < 0)
        Delta = -Delta;
    if (static_cast<INT>(Tolerance) <= Delta || (!bArrived && Bot->MoveTimer >= -2.f))
        return GS_InProgress;
    Bot->Stop();
    return GS_Success;
}

void UGOAL_MeleeAttack::OnActivate()
{
    const FLOAT Range = Bot->Pawn->Weapon->MeleeRange;
    UGOAL_Follow* Follow = new(GetOuter()) UGOAL_Follow(Target, Range * 0.75f, Range);
    Follow->MatchSpeed = 0;
    AddGoal(Follow);
    CompletionTime = Bot->Level->TimeSeconds + MaxAttackTime;
    NextReachabilityCheckTime = Bot->Level->TimeSeconds + 1.f;
}

BYTE UGOAL_MeleeAttack::PreUpdate(FLOAT DeltaTime)
{
    if (!Target || Target->bDeleteMe)
        return GS_Success;
    if (Target->IsA(APawn::StaticClass()) && static_cast<APawn*>(Target)->Health <= 0.f)
        return GS_Success;
    APawn* P = Bot->Pawn;
    const FLOAT Now = Bot->Level->TimeSeconds;
    if (NextReachabilityCheckTime < Now)
    {
        NextReachabilityCheckTime = Now + 1.f;
        if (P->Weapon->MeleeRange * P->Weapon->MeleeRange < (Target->Location - P->Location).SizeSquared())
        {
            ANavigationPoint* Start = P->GetAnchor();
            ANavigationPoint* End = Target->GetAnchor();
            if (Start && End && Start != End && End->CollisionRadius < P->CollisionRadius)
                End = Bot->Level->GetReachableNeighbor(Start, End, P);
            if (!Bot->Level->Reachable(Start, End, P, 0))
                return GS_Success;
        }
    }
    // idle state 3 is berserk
    const FName Anim = P->CurrentIdleState == 3 ? NAME_BerserkAttack : NAME_MeleeAttack;
    const FVector Delta = Target->Location - P->Location;
    const FLOAT DistSq = Delta.SizeSquared();
    if (!NumAttacks || P->Weapon->MeleeRange * P->Weapon->MeleeRange < DistSq)
    {
        Bot->CanDodgeNow = 1;
    }
    else
    {
        Bot->CanDodgeNow = 0;
        // swings only while facing the target
        if ((P->Rotation.Vector() | Delta * appInvSqrt(DistSq)) > 0.5f && !P->IsPlayingAnim(Anim, NAME_Fire))
        {
            FPlayAnim Play;
            Play.Sequence = Anim;
            Play.Bone = NAME_Fire;
            Play.Channel = 3;
            // the xbox leaves these unset
            Play.bNoEvents = 0;
            Play.BlendRate = 0.f;
            P->PlayAnim(Play);
            NumAttacks--;
        }
    }
    if ((CompletionTime <= Bot->Level->TimeSeconds || !NumAttacks) && !P->IsPlayingAnim(Anim, NAME_Fire))
        return GS_Success;
    return GS_InProgress;
}

void UGOAL_ManTurret::OnActivate()
{
    static FName NAME_Resetting(TEXT("Resetting"), FNAME_Intrinsic);
    APawn* P = Bot->Pawn;
    Bot->ReserveNode(Turret->GetAnchor());
    P->bBlockActors = 0;
    P->bBlockPlayers = 0;
    if (P->SquadMarker)
        P->SquadMarker->bCanCancelAfterUnderway = 0;
    if (P->bCannotDie)
    {
        bWasGodMode = Bot->bGodMode;
        Bot->bGodMode = 1;
    }
    if (!Activate)
    {
        if (Turret->Gunner == P && !Turret->bResetTurret)
            Turret->GotoState(NAME_Resetting);
    }
    else if (!Turret->Gunner)
    {
        ReserveFor(Turret, P);
        if (!Turret->bResetTurret)
            Turret->GotoState(NAME_Resetting);
        Bot->EnableTurning(0, 1, 0);
    }
}

void UGOAL_ManTurret::Deactivate()
{
    if (APawn* P = Bot->Pawn)
    {
        if (!P->bIncapacitatedOnTurret)
        {
            P->bBlockActors = 1;
            P->bBlockPlayers = 1;
        }
        if (P->SquadMarker)
            P->SquadMarker->bCanCancelAfterUnderway = 1;
        Bot->ReserveNode(nullptr);
    }
    UGoalObject::Deactivate();
}

BYTE UGOAL_ManTurret::PreUpdate(FLOAT DeltaTime)
{
    APawn* P = Bot->Pawn;
    if (Activate && Turret->Gunner && Turret->Gunner != P)
        return GS_PlanFailure;
    if (!Turret->bResetTurret || InitiatedSequence)
        return GS_InProgress;
    const TCHAR* Sequence;
    if (!Activate)
    {
        // waits while others hold the spot, unless stuck on the turret
        if (Turret->GetAnchor()->referenceCount > 1 && !P->bIncapacitatedOnTurret)
            return GS_InProgress;
        P->SetBase(nullptr, FVector(0.f, 0.f, 1.f), 1);
        if (Turret->SitToUse)
            Sequence = P->bIncapacitatedOnTurret ? TEXT("TurretSitImmobile") : TEXT("TurretSitDismount");
        else
            Sequence = P->bIncapacitatedOnTurret ? TEXT("TurretStandImmobile") : TEXT("TurretStandDismount");
    }
    else
    {
        Bot->CanDodgeNow = 0;
        Bot->ReserveNode(nullptr);
        if (!Turret->NavPts.Num() || !Turret->NavPts[0])
            AddGoal(new(GetOuter()) UGOAL_TurnTo(Turret, 1));
        else
            AddGoal(new(GetOuter()) UGOAL_TurnTo(Turret->NavPts[0]->Rotation, 1));
        AddGoal(new(GetOuter()) UGOAL_ChangePhysics(static_cast<BYTE>(12)));
        Sequence = Turret->SitToUse ? TEXT("TurretSitMount") : TEXT("TurretStandMount");
    }
    AddGoal(new(GetOuter()) UGOAL_PlayAnim(FName(Sequence, FNAME_Add), NAME_None, 0, 1e10f, 0, 3));
    InitiatedSequence = 1;
    return GS_InProgress;
}

BYTE UGOAL_ManTurret::UpdateSelf(FLOAT DeltaTime)
{
    if (!InitiatedSequence)
        return GS_InProgress;
    APawn* P = Bot->Pawn;
    UsedBy(Turret, P);
    if (P->bCannotDie)
        Bot->bGodMode = bWasGodMode;
    if (Activate)
    {
        Bot->EnableTurning(0, 0, 0);
    }
    else
    {
        Bot->Machine = nullptr;
        if (P->bIncapacitatedOnTurret)
            DieAgain(P);
    }
    return GS_Success;
}

// ---------------------------------------------------------------------------------------------- healing

void UGOAL_HealOther::Destroy()
{
    APawn* P = Bot ? Bot->Pawn : nullptr;
    // stance 5 tethers squad members away from the patient
    if (!GIsGarbageCollecting && P && P->Squad && Bot->PreventTether == Other && P->Squad->StanceType == 5)
        static_cast<ACTSquadNative*>(P->Squad)->SetupMemberTether(P, P->Squad->GetStanceParams());
    UGoalQueue::Destroy();
}

UBOOL UGOAL_HealOther::Replan()
{
    if (!Other || !Other->IsIncapacitated())
        return 0;
    Stage = 0;
    UGOAL_Follow* Follow = new(GetOuter()) UGOAL_Follow(Other, 120.f, 1);
    Follow->MaximumDistance = 300.f;
    AddGoal(Follow);
    APawn* P = Bot->Pawn;
    if (P->Squad)
        P->Squad->UpdateSquadActionInfo(P);
    if (Bot->PreventTether != Other && P->Squad && P->Squad->StanceType == 5)
    {
        USquadStance* Params = P->Squad->GetStanceParams();
        Bot->SetPreventTether(Other, Params->PreventRange, Params->PreventTetherOneWayOnly);
    }
    return 1;
}

void UGOAL_HealOther::Deactivate()
{
    static FName NAME_weaponAttach_L(TEXT("weaponAttach_L"), FNAME_Add);
    if (Bot && Bot->Pawn)
    {
        APawn* P = Bot->Pawn;
        if (bChangedCommandedEnemy && P->Squad && P->Squad->SquadLeader == Other)
            P->Squad->CommandedEnemy = nullptr;
        Bot->Crouch(0);
        DestroyAttachment(P, NAME_weaponAttach_L);
        Bot->SetFocus(P);
        Bot->CanDodgeNow = 1;
        // stopped before the heal started: the medic says it could not help
        if (Stage < 1 && P->Squad && Other && Other->SquadMarker && !Other->bBeingRevivedByPlayer && !Other->SquadMarker->bMarkerActive)
            P->Squad->AddVoiceLineWithTimeout(P, 0x55, Other, 2.f, 30.f);
        Bot->ExecutingCriticalGoal = 0;
    }
    UGoalObject::Deactivate();
}

bool UGOAL_HealOther::ModifySquadActionInfo(INT& IconX, INT& IconY, FString& Info)
{
    IconX = 1;
    IconY = 7;
    Info = TEXT("Reviving Ally");
    return true;
}

void UGOAL_HealOther::OnActivate()
{
    if (Other && Other->IsIncapacitated())
    {
        APawn* P = Bot->Pawn;
        BYTE Cue = Other->AssistingAllyCue;
        // cue 190 for the player while the squad is busy on a marker and sees the enemy
        if (Other->Controller->bIsPlayer && P->SquadMarker && P->Squad->bSquadSeesEnemy)
            Cue = 0xbe;
        P->Squad->AddVoiceLineWithTimeout(P, Cue, P->SquadMarker, 2.f, 4.f);
    }
    Replan();
}

BYTE UGOAL_HealOther::PreUpdate(FLOAT DeltaTime)
{
    if (!Other || Other->IsDead())
        return GS_PlanFailure;
    APawn* P = Bot->Pawn;
    if (!Other->IsIncapacitated() || (Other->bBeingRevivedByPlayer && !P->SquadMarker))
        return GS_Success;
    // whoever just downed the leader is the squad's target
    if (P->Squad && P->Squad->SquadLeader == Other && P->Level->TimeSeconds - P->LastHitLocalTime < 2.f && P->LastHitBy
        && P->LastHitBy->GetRelationTowards(P) == 0)
    {
        P->Squad->CommandedEnemy = P->LastHitBy;
        bChangedCommandedEnemy = 1;
    }
    return GS_InProgress;
}

BYTE UGOAL_HealOther::UpdateSelf(FLOAT DeltaTime)
{
    static FName NAME_HealImmobile(TEXT("HealImmobile"), FNAME_Intrinsic);
    static FName NAME_HealImmobileStart(TEXT("HealImmobileStart"), FNAME_Intrinsic);
    static FName NAME_HealImmobileLoop(TEXT("HealImmobileLoop"), FNAME_Intrinsic);
    static FName NAME_HealImmobileStop(TEXT("HealImmobileStop"), FNAME_Intrinsic);
    static FName NAME_weaponAttach_L(TEXT("weaponAttach_L"), FNAME_Intrinsic);
    static FName NAME_DeathCamera(TEXT("DeathCamera"), FNAME_Intrinsic);
    static FName NAME_root(TEXT("root"), FNAME_Intrinsic);
    APawn* P = Bot->Pawn;
    switch (Stage)
    {
    case 0:
    {
        Utility = 0.9f;
        Bot->ExecutingCriticalGoal = 1;
        Bot->Stop();
        Bot->EnableBotCombat(0);
        Bot->CanDodgeNow = 0;
        AMarkerReviveOther* Marker = Cast<AMarkerReviveOther>(Other->SquadMarker);
        Bot->EnableTurning(1, 1, 1);
        if (P->Location.Z - 5.f > Other->Location.Z)
            Bot->Crouch(1);
        if (P->SquadMarker == Marker && Marker->bMarkerActive)
            Marker->GotoState(NAME_Executed);
        // a player is faced by the camera bone
        const UBOOL bPlayer = Other->Controller && Other->Controller->bIsPlayer;
        const FVector Spot = GetBoneLocation(Other, bPlayer ? NAME_DeathCamera : NAME_root, 0);
        AddGoal(new(GetOuter()) UGOAL_TurnTo(Spot, 1));
        AddGoal(new(GetOuter()) UGOAL_PlayAnim(NAME_HealImmobileStart, NAME_Fire, 0, 1e10f, 0, 3));
        // faithful: a marker that is not a revive marker is read through null
        AddGoal(new(GetOuter()) UGOAL_PlayAnim(NAME_HealImmobileLoop, NAME_Fire, 1, Marker->Duration, 0, 3));
        UClass* Healer = Cast<UClass>(StaticLoadObject(UClass::StaticClass(), nullptr, TEXT("CTInventory.BactaHealerAttachment"), nullptr, LOAD_Unknown2, nullptr));
        SpawnAttachment(P, NAME_weaponAttach_L, Healer, nullptr);
        Stage++;
        return GS_InProgress;
    }
    case 1:
    {
        UClass* Zap = Cast<UClass>(StaticLoadObject(UClass::StaticClass(), nullptr, TEXT("CTEffects.BactaZap"), nullptr, LOAD_Unknown2, nullptr));
        SpawnAttachment(P, NAME_weaponAttach_L, Zap, nullptr);
        Revive(Other);
        // faithful: the goal succeeds below, so this subgoal never runs
        AddGoal(new(GetOuter()) UGOAL_PlayAnim(NAME_HealImmobileStop, NAME_Fire, 0, 1e10f, 0, 3));
        Stage++;
        [[fallthrough]];
    }
    case 2:
        Bot->EnableTurning(1, 0, 0);
        Stage++;
        return GS_Success;
    default:
        return GS_InProgress;
    }
}

// ------------------------------------------------------------------------------------------------ GotoCautious

// 0x00223fc8. cost so far over the link: free combat nodes at 0.3 of the distance, usable cover at 0.1.
static INT CoverLinkCost(ANavigationPoint* Node, UReachSpec* Spec)
{
    const INT StartCost = Spec->Start->cost;
    if (Node->bCombatNode && Node->referenceCount < 2)
        return static_cast<INT>(StartCost + Spec->Distance * 0.3);
    if (Node->IsA(ACoverPoint::StaticClass()) && Node->IsNodeFree() && static_cast<ACoverPoint*>(Node)->IsValidAlongPath())
        return static_cast<INT>(static_cast<FLOAT>(StartCost) + static_cast<FLOAT>(Spec->Distance) * 0.1f);
    return StartCost + Spec->Distance;
}

// 0x002242f5. FPathHeap::Add with the cost above.
static void AddCoverWeighted(FPathHeap& Heap, ANavigationPoint* Node, UReachSpec* Spec)
{
    if (Node->PathSession == FPathHeap::Session)
    {
        const INT NewCost = Node->ExtraCost + CoverLinkCost(Node, Spec);
        if (Node->cost <= NewCost)
            return;
        Node->cost = NewCost;
        Node->prevLink = Spec;
        if (Node->bOpen)
        {
            Heap.Update(Node);
            return;
        }
    }
    else
    {
        Node->PathSession = FPathHeap::Session;
        const FLOAT ToGoal = (Node->Location - Heap.Goal->Location).Size();
        Node->bOpen = 1;
        Node->FutureCost = static_cast<INT>(static_cast<FLOAT>(Heap.Goal->ExtraCost) + ToGoal);
        Node->prevLink = Spec;
        Node->cost = Spec ? Node->ExtraCost + CoverLinkCost(Node, Spec) : 0;
    }
    Heap.Push(Node);
}

// 0x00224461. APawn::FindPath's search with those costs; links are in order end to start.
static FLOAT SearchCoverWeighted(APawn* P, ANavigationPoint* Start, ANavigationPoint* End, TArray<UReachSpec*>& Path, UBOOL bIgnoreBlocked)
{
    static FPathHeap Heap;
    Path.Empty(0x32);
    if (Start == End)
        return 0.f;
    Heap.Start(End);
    AddCoverWeighted(Heap, Start, nullptr);
    while (Heap.Nodes.Num())
    {
        ANavigationPoint* Node = Heap.Pop();
        if (Node == End)
        {
            ANavigationPoint* Cur = End;
            while (Cur->prevLink)
            {
                Path.AddItem(Cur->prevLink);
                Cur = Cur->prevLink->Start;
                if (Cur == Start)
                    break;
            }
            Heap.Nodes.Empty(Heap.Nodes.Num());
            return static_cast<FLOAT>(End->cost);
        }
        for (INT i = 0; i < Node->PathList.Num(); i++)
        {
            UReachSpec* Spec = Node->PathList[i];
            if (Node->prevLink && Node->prevLink->Start == Spec->End)
                continue;
            if (Spec->End->bBlocked && !(Spec->End == End && bIgnoreBlocked))
                continue;
            if (Spec->CanPawnTravelLink(P))
                AddCoverWeighted(Heap, Spec->End, Spec);
        }
    }
    return -1.f;
}

// 0x0022463f. the path's real length, -1 for none.
static FLOAT CoverWeightedPath(APawn* P, ANavigationPoint* Start, ANavigationPoint* End, TArray<UReachSpec*>& Path)
{
    if (!(SearchCoverWeighted(P, Start, End, Path, 0) >= 0.f))
        return -1.f;
    FLOAT Length = 0.f;
    for (INT i = 0; i < Path.Num(); i++)
        Length += static_cast<FLOAT>(Path[i]->Distance);
    return Length;
}

UBOOL UGOAL_GotoCautious::Replan()
{
    CoverPts.Empty();
    Index = 0;
    ANavigationPoint* Anchor = Bot->Pawn->GetAnchor();
    if (!Goal)
        Goal = Bot->Level->FindBestEndAnchor(Bot->Pawn, Destination, Anchor);
    if (AActor* Objective = Bot->Pawn->Squad->GetFutureObjective())
        Bot->Level->CalculateCostsToGoal(Objective->GetAnchor());
    if (Anchor && Goal)
    {
        TArray<UReachSpec*> Path;
        const FLOAT Length = CoverWeightedPath(Bot->Pawn, Anchor, Goal, Path);
        for (INT i = Path.Num() - 1; i >= 0; i--)
        {
            ANavigationPoint* Node = Path[i]->End;
            const UBOOL bCover = Node->IsA(ACoverPoint::StaticClass()) ? static_cast<ACoverPoint*>(Node)->IsValidAlongPath() : Node->bCombatNode;
            if (bCover)
                CoverPts.AddItem(Node);
        }
        if (Length >= 0.f)
            return 1;
    }
    Status = GS_PlanFailure;
    return 0;
}

BYTE UGOAL_GotoCautious::PreUpdate(FLOAT DeltaTime)
{
    if (!Goal)
        return GS_PlanFailure;
    if (ToleranceSquared <= 0.f || ToleranceSquared <= (Bot->Pawn->Location - ToleranceCheckLocation).SizeSquared())
        return GS_InProgress;
    Bot->Stop();
    Clear();
    return GS_Success;
}

BYTE UGOAL_GotoCautious::UpdateSelf(FLOAT DeltaTime)
{
    if (CoverPts.Num() < Index)
        return GS_Success;
    if (Index < CoverPts.Num())
    {
        // only one bot at a time runs for cover
        if (UGOAL_GotoSpecial::LiveCount > 1)
        {
            AddGoal(new(GetOuter()) UGOAL_Sleep(0.25f));
            return GS_InProgress;
        }
        ANavigationPoint* Node = CoverPts[Index];
        if (Node->IsNodeFree() && (Bot->Pawn->Location - Node->Location).SizeSquared() > 90000.f)
        {
            Bot->ReserveNode(Node);
            AddGoal(new(GetOuter()) UGOAL_GotoSpecial(Node, 0));
            AddGoal(new(GetOuter()) UGOAL_Sleep(1.4f, 1.8f));
        }
    }
    else
    {
        Bot->Crouch(0);
        AddGoal(new(GetOuter()) UGOAL_Goto(Goal, appSqrt(ToleranceSquared)));
    }
    Index++;
    return GS_InProgress;
}

// ------------------------------------------------------------------------------------------------- GotoSpecial

INT UGOAL_GotoSpecial::LiveCount = 0;

void UGOAL_GotoSpecial::Destroy()
{
    LiveCount--;
    UGoalQueue::Destroy();
}

UBOOL UGOAL_GotoSpecial::Replan()
{
    static FName NAME_SlowDownCrouch(TEXT("SlowDownCrouch"), FNAME_Intrinsic);
    static FName NAME_SlowDownStand(TEXT("SlowDownStand"), FNAME_Intrinsic);
    if (!Goal)
        return 0;
    APawn* P = Bot->Pawn;
    if ((Goal->Location - P->Location).SizeSquared() < 250000.f)
    {
        AddGoal(new(GetOuter()) UGOAL_Goto(Goal, Tolerance));
    }
    else
    {
        const FName SlowDown = bEndInCrouch ? NAME_SlowDownCrouch : NAME_SlowDownStand;
        Bot->bCanDecelerate = 0;
        Bot->Run(1);
        AddGoal(new(GetOuter()) UGOAL_Goto(Goal, Tolerance + P->GetAnimRootTranslation(SlowDown).Size()));
        if (bEndInCrouch)
            AddGoal(new(GetOuter()) UGOAL_Crouch(1));
        AddGoal(new(GetOuter()) UGOAL_PlayAnim(SlowDown, NAME_None, 0, 1e10f, 0, 3));
    }
    if (bEndInCrouch)
        AddGoal(new(GetOuter()) UGOAL_Crouch(1));
    if (bKnockoverCover)
    {
        static FName NAME_MSknockOver(TEXT("MSknockOver"), FNAME_Intrinsic);
        AKnockoverProp* Prop = static_cast<AKnockoverProp*>(static_cast<ACoverPoint*>(Goal)->CoverProvider);
        if (!Prop)
            return 1;
        if (!Prop->KnockedOver)
        {
            AddGoal(new(GetOuter()) UGOAL_TurnTo(Goal->Rotation, 0));
            AddGoal(new(GetOuter()) UGOAL_PlayAnim(Prop->KnockoverAnim, NAME_None, 0, 1e10f, 0, 3));
            Bot->GestureGoals->Clear();
            Bot->SetGestureSuite(0);
            Bot->GestureGoals->AddGoal(new(GetOuter()) UGOAL_WaitForEvent(NAME_MSknockOver));
            Bot->GestureGoals->AddGoal(new(GetOuter()) UGOAL_Trigger(Prop));
        }
        else
        {
            // the prop is down already: go to where the knockover animation would have ended
            const FVector Root = P->GetAnimRootTranslation(Prop->KnockoverAnim);
            const FLOAT Sin = GMath.SinTab(Goal->Rotation.Yaw);
            const FLOAT Cos = GMath.CosTab(Goal->Rotation.Yaw);
            const FVector End(Goal->Location.X + Root.X * Cos - Root.Y * Sin, Goal->Location.Y + Root.X * Sin + Root.Y * Cos, Goal->Location.Z + Root.Z);
            AddGoal(new(GetOuter()) UGOAL_GotoPointBlind(End, 0.f, 1));
        }
    }
    else if (bBackToWall)
    {
        const FVector Dir = Goal->Rotation.Vector().SafeNormal();
        const FLOAT Dist = static_cast<ACoverPoint*>(Goal)->DistanceToCover - P->CollisionRadius;
        AddGoal(new(GetOuter()) UGOAL_MoveAndRotate(Goal->Location + Dir * Dist, Goal->Location - Dir * 100000.f, 1));
        AddGoal(new(GetOuter()) UGOAL_ChangePhysics(static_cast<BYTE>(9), static_cast<UBOOL>(0)));
    }
    else if (Goal->bCoverPoint)
    {
        AddGoal(new(GetOuter()) UGOAL_TurnTo(Goal->Rotation, 0));
    }
    return 1;
}

void UGOAL_GotoSpecial::Deactivate()
{
    if (bReleaseNodeOnFinish)
        Bot->ReserveNode(nullptr);
    Bot->FullStop();
    Bot->bCanDecelerate = 1;
    UGoalObject::Deactivate();
}

void UGOAL_GotoSpecial::OnActivate()
{
    Bot->Crouch(0);
    if (Bot->ReservedNode != Goal)
    {
        if (Goal->bCoverPoint && Goal->referenceCount != 0)
        {
            Goal = nullptr;
            return;
        }
        Bot->ReserveNode(Goal);
    }
    if (Goal->bCoverPoint)
    {
        ACoverPoint* Cover = static_cast<ACoverPoint*>(Goal);
        AActor* Provider = Cover->CoverProvider;
        if (Provider && !Provider->bDeleteMe && Provider->IsA(AKnockoverProp::StaticClass()))
            bKnockoverCover = 1;
        else if (Cover->CanCornerLeft || Cover->CanCornerRight)
            bBackToWall = 1;
        else
            bEndInCrouch = Cover->StrafeDistLeft < 64.f && Cover->StrafeDistRight < 64.f;
    }
    else if (Goal->bCombatNode)
    {
        if (Bot->Pawn->Squad)
            SetCombatRole(Bot->Pawn->Squad, Bot->Pawn, 1);
        if (Bot->PickCombatRole() == 2)
            bEndInCrouch = 1;
    }
    Replan();
}
