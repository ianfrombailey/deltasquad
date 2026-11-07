#include "CTGamePrivate.h"

using namespace CTGame;

// the enemy is gone or no longer valid.
#define ENEMY_LOST() \
    (!Bot->Enemy || !Bot->Enemy->IsValidEnemy())

static FLOAT UnitRand()
{
    return appRand() * (1.f / 32767.f);
}

void UGOAL_ChangePhysics::OnActivate()
{
    APawn* P = Bot->Pawn;
    if (ChangeFlags & 1)
        P->setPhysics(NewPhysicsData.Physics, nullptr, FVector(0.f, 0.f, 1.f));
    if (ChangeFlags & 4)
        P->CurrentIdleState = NewPhysicsData.IdleState;
    if (ChangeFlags & 8)
        P->Acceleration = NewPhysicsData.Acceleration;
    if (ChangeFlags & 0x10)
        P->Velocity = NewPhysicsData.Velocity;
    if (ChangeFlags & 0x20)
        P->bWantsToCrouch = NewPhysicsData.ShouldCrouch;
    if ((ChangeFlags & 1) && NewPhysicsData.Physics == 2)
        P->SetRotation(FRotator(0, P->Rotation.Yaw, P->Rotation.Roll));
    P->eventChangeAnimation();
}

void UStateAttack::UpdateSelf(FLOAT DeltaTime)
{
    Bot->SelectEnemy();
}

// ---------------------------------------------------------------------------------------------- battle droid

UBOOL UStateBattleDroidAttack::ProcessStimulus(UStimulus* Stimulus)
{
    if (Stimulus->Group() != 5 || !Stimulus->Subject)
        return 0;
    const FVector& Speed = Stimulus->Subject->Velocity;
    if (!(Speed.X * Speed.X + Speed.Y * Speed.Y < 65536.f))
        return 0;
    const APawn* P = Bot->Pawn;
    const FLOAT DX = P->Location.X - Stimulus->Location.X;
    const FLOAT DY = P->Location.Y - Stimulus->Location.Y;
    if (!(DY * DY + DX * DX < 262144.f))
        return 0;
    Bot->Pawn->PlayOwnedCue(0x15, 6.f);
    return 1;
}

UBOOL UStateBattleDroidAttack::OnActivate()
{
    Bot->SelectEnemy();
    if (Bot->Enemy)
    {
        Bot->InAttackState = 1;
        Bot->SetFocus(Bot->Enemy);
        Bot->SetPawnIdle(2);
        Bot->EnableTurning(1, 1, 0);
        PlaySpottedCue(Bot->Pawn, Bot->Enemy);
    }
    NextManuverTime = MaxManuverTime * UnitRand() + Bot->Level->TimeSeconds;
    return 1;
}

void UStateBattleDroidAttack::UpdateSelf(FLOAT DeltaTime)
{
    Bot->SelectEnemy();
    if (ENEMY_LOST())
    {
        ClearGoals();
        Bot->ExecutingCriticalGoal = 0;
        Bot->ForceDecision();
        Bot->StopShooting();
        return;
    }
    Bot->EnableTurning(1, 1, 0);
    Bot->SetFocus(Bot->Enemy);
    UpdateEnemyInfo();

    ANavigationPoint* CombatNode = nullptr;
    if (!Bot->GetReservedCombatNode())
        CombatNode = Bot->FindClosestCombatPoint(Bot->Enemy->Location, Bot->Pawn->Location, Bot->Pawn->Weapon->OptimalDist, 1);
    AWeapon* Weapon = Bot->Pawn->Weapon;
    const UBOOL bMelee = LastManuver != 8 && Weapon->MeleeRange > DistToEnemy;
    const UBOOL bApproach = DistToEnemy > Weapon->OptimalDist && Bot->CanPathTo(Bot->Enemy);
    UBOOL bCrouched = 0;
    UBOOL bStand = 0;
    UBOOL bStepLeft = 0;
    UBOOL bStepRight = 0;
    if (CanSeeEnemy && Weapon->ValidRange.Max > DistToEnemy)
    {
        bCrouched = !(UnitRand() > 0.5f);
        bStand = !bCrouched;
        if (Bot->Level->TimeSeconds > NextManuverTime)
        {
            bStepLeft = Bot->CanStep(3, nullptr);
            bStepRight = Bot->CanStep(4, nullptr);
        }
    }

    INT Maneuver = 0x200;
    if (bMelee)
        Maneuver = 8;
    else if (CombatNode)
        Maneuver = 0x800000;
    else if (!bApproach)
    {
        if (bStepRight || bStepLeft)
        {
            if (bStepRight && bStepLeft)
                Maneuver = UnitRand() > 0.5f ? 0x20 : 0x10;
            else
                Maneuver = bStepLeft ? 0x10 : 0x20;
        }
        else if (bStand)
            Maneuver = 2;
        else
            Maneuver = bCrouched ? 4 : 0;
    }
    LastManuver = Maneuver;

    AddGoal(new(GetOuter()) UGOAL_ChangePhysics(UGOAL_ChangePhysics::CrouchOnly, Maneuver == 4));
    switch (Maneuver)
    {
    case 2:
    case 4:
        AddGoal(new(GetOuter()) UGOAL_TurnTo(Bot->Enemy, 0));
        AddGoal(new(GetOuter()) UGOAL_Shoot((UnitRand() + 1.f) * Weapon->BurstCount * Weapon->ShotDelay, -2));
        AddGoal(new(GetOuter()) UGOAL_Sleep(0.5f));
        break;
    case 8:
        Bot->FullStop();
        AddGoal(new(GetOuter()) UGOAL_TurnTo(Bot->Enemy, 1));
        AddGoal(new(GetOuter()) UGOAL_PlayAnim(FName(NAME_MeleeAttack), NAME_None, 0, 1e10f, 0, 3));
        break;
    case 0x10:
    case 0x20:
        Bot->CanReloadNow = 0;
        Bot->ReserveNode(nullptr);
        AddGoal(new(GetOuter()) UGOAL_ChangeAimTurn(Bot->Focus, 1, 0, 0, 0));
        AddGoal(new(GetOuter()) UGOAL_PlayAnim(FName(Maneuver == 0x10 ? NAME_StepLeft : NAME_StepRight), NAME_None, 0, 1e10f, 0, 3));
        AddGoal(new(GetOuter()) UGOAL_ChangeAimTurn(Bot->Focus, 1, 1, 0, 0));
        NextManuverTime = Bot->Level->TimeSeconds + MaxManuverTime;
        break;
    case 0x200:
        Bot->ReserveNode(nullptr);
        if (Weapon->ValidRange.Max > DistToEnemy)
            AddGoal(new(GetOuter()) UGOAL_Shoot(-1));
        AddGoal(new(GetOuter()) UGOAL_Follow(Bot->Enemy, Weapon->OptimalDist, 1));
        AddGoal(new(GetOuter()) UGOAL_Shoot(0));
        break;
    case 0x800000:
        Bot->ReserveNode(CombatNode);
        if (Weapon->ValidRange.Max > DistToEnemy)
            AddGoal(new(GetOuter()) UGOAL_Shoot(-1));
        AddGoal(new(GetOuter()) UGOAL_Goto(CombatNode, 0.f));
        AddGoal(new(GetOuter()) UGOAL_TurnTo(Bot->Enemy, 0));
        AddGoal(new(GetOuter()) UGOAL_Shoot(0));
        break;
    default:
        AddGoal(new(GetOuter()) UGOAL_Sleep(0.5f));
        break;
    }
}

// ---------------------------------------------------------------------------------------------- droideka

UBOOL UStateDroidekaAttack::OnActivate()
{
    Bot->SelectEnemy();
    Bot->InAttackState = 1;
    Bot->SetFocus(Bot->Enemy);
    Bot->EnableTurning(1, 1, 0);
    Bot->SetPawnIdle(2);
    return 1;
}

void UStateDroidekaAttack::UpdateSelf(FLOAT DeltaTime)
{
    Bot->SelectEnemy();
    if (ENEMY_LOST())
    {
        ClearGoals();
        Bot->ExecutingCriticalGoal = 0;
        Bot->StopShooting();
        Bot->ForceDecision();
        return;
    }
    Bot->SetFocus(Bot->Enemy);
    UpdateEnemyInfo();
    if (CanSeeEnemy)
        AddGoal(new(GetOuter()) UGOAL_Shoot(5.f, Bot->BurstCount));
    AddGoal(new(GetOuter()) UGOAL_Sleep(1.f));
}

// ---------------------------------------------------------------------------------------------- simple

UBOOL UStateSimpleAttack::OnActivate()
{
    Bot->SelectEnemy();
    Bot->InAttackState = 1;
    Bot->SetFocus(Bot->Enemy);
    Bot->SetPawnIdle(2);
    return 1;
}

void UStateSimpleAttack::UpdateSelf(FLOAT DeltaTime)
{
    if (ENEMY_LOST())
    {
        Bot->StopShooting();
        ClearGoals();
        Bot->ExecutingCriticalGoal = 0;
        Bot->ForceDecision();
        return;
    }
    // PHYS_Falling
    if (Bot->Pawn->Physics == 2)
        return;
    Bot->SetFocus(Bot->Enemy);
    Bot->EnableTurning(1, 1, 0);
    UpdateEnemyInfo();
    const UBOOL bPath = Bot->CanPathTo(Bot->Enemy);
    AWeapon* Weapon = Bot->Pawn->Weapon;
    const UBOOL bMelee = Weapon && Weapon->MeleeRange + Bot->Enemy->CollisionRadius > DistToEnemy;
    // a null weapon with the enemy in sight faults on the xbox
    const UBOOL bShoot = CanSeeEnemy && Weapon->AmmoType->Range > DistToEnemy;
    INT Maneuver = 0;
    if (bMelee && UnitRand() > 0.2f)
        Maneuver = 8;
    else if (bShoot && UnitRand() > 0.5f)
        Maneuver = 2;
    else if (bPath)
        Maneuver = 0x200;
    switch (Maneuver)
    {
    case 2:
        Bot->FullStop();
        AddGoal(new(GetOuter()) UGOAL_Shoot(10.f, static_cast<INT>(Weapon->BurstCount * 1.5f)));
        break;
    case 8:
        Bot->FullStop();
        AddGoal(new(GetOuter()) UGOAL_PlayAnim(FName(NAME_MeleeAttack), NAME_None, 0, 1e10f, 0, 3));
        break;
    case 0x200:
        AddGoal(new(GetOuter()) UGOAL_Follow(Bot->Enemy, (Bot->Enemy->Location - Bot->Pawn->Location).Size() * 0.6f, 1));
        break;
    default:
        AddGoal(new(GetOuter()) UGOAL_Sleep(0.5f));
        break;
    }
}

// ---------------------------------------------------------------------------------------------- wookiee

void ACTBot::DoStandingDodge(AActor* Attacker, UGoalQueue* Queue)
{
    if (!Queue)
        Queue = ReflexGoals;
    // the length is taken with Z, then Z is dropped
    FVector Dir = Pawn->Location - Attacker->Location;
    const FLOAT SizeSq = Dir.SizeSquared();
    if (SizeSq != 0.f)
    {
        const FLOAT Scale = 1.f / appSqrt(SizeSq);
        Dir.X *= Scale;
        Dir.Y *= Scale;
    }
    Dir.Z = 0.f;
    const FRotator ToBot = Dir.Rotation();
    const AActor* Aimer = Attacker;
    if (const APawn* P = Cast<APawn>(Attacker))
        if (P->Controller && P->Controller->IsA(APlayerController::StaticClass()))
            Aimer = P->Controller;
    const SWORD YawOff = (SWORD)(Aimer->Rotation.Yaw - ToBot.Yaw);
    const SWORD PitchOff = (SWORD)(Aimer->Rotation.Pitch - ToBot.Pitch);
    // faithful: either axis being within the angle is enough
    if (Abs<INT>(YawOff) >= MaxDodgeAngle && Abs<INT>(PitchOff) >= MaxDodgeAngle)
        return;
    if (!(-0.5f > (Pawn->Rotation.Vector() | Dir)))
        return;
    const FVector Back = -Dir;
    const FVector Side = (Back ^ FVector(0.f, 0.f, 1.f)) * Pawn->DodgeDistance;
    const UBOOL bFirst = CanMoveTo(Pawn->Location + Side, nullptr);
    const UBOOL bSecond = CanMoveTo(Pawn->Location - Side, nullptr);
    if (!bFirst && !bSecond)
        return;
    Queue->Clear();
    Stop();
    NextDodgeTime = Level->TimeSeconds + MinDodgeTime;
    Pawn->SetRotation(Back.Rotation());
    StopShooting();
    SetDodgeStart(Pawn);
    Queue->AddGoal(new(GetOuter()) UGOAL_ChangePhysics((BYTE)2));
    const UBOOL bRight = !bFirst || (bSecond && YawOff >= 0);
    Queue->AddGoal(new(GetOuter()) UGOAL_PlayAnim(FName(bRight ? NAME_DodgeRight : NAME_DodgeLeft), NAME_None, 0, 1e10f, 0, 3));
    Queue->AddGoal(new(GetOuter()) UGOAL_WaitForLanding());
}

UBOOL UStateWookieeAttack::ProcessStimulus(UStimulus* Stimulus)
{
    const INT Group = Stimulus->Group();
    if ((Group != 0 && Group != 14) || Bot->Pawn->Physics == 2 || !Bot->CanDodge())
        return 0;
    APawn* Instigator = Stimulus->Instigator;
    if (!Instigator || Bot->Pawn->GetRelationTowards(Instigator) != 0)
        return 0;
    if (!((Instigator->Location - Bot->Pawn->Location).SizeSquared() < 4000000.f))
        return 0;
    Bot->DoStandingDodge(Instigator, nullptr);
    return 1;
}

UBOOL UStateWookieeAttack::OnActivate()
{
    Bot->SelectEnemy();
    Bot->InAttackState = 1;
    Bot->SetFocus(Bot->Enemy);
    Bot->SetPawnIdle(2);
    Bot->EnableTurning(1, 1, 0);
    AddGoal(new(GetOuter()) UGOAL_TurnTo(Bot->Enemy, 0));
    if (Bot->EmoteProbability < UnitRand())
        PlaySpottedCue(Bot->Pawn, Bot->Enemy);
    else
        AddGoal(new(GetOuter()) UGOAL_PlayAnim(FName(NAME_EmoteSeeEnemy), NAME_None, 0, 1e10f, 0, 3));
    return 1;
}

UBOOL UStateWookieeAttack::OnShutdown()
{
    Bot->ReserveNode(nullptr);
    UStateAbstractAttack::OnShutdown();
    return 1;
}

void UStateWookieeAttack::UpdateSelf(FLOAT DeltaTime)
{
    Bot->SelectEnemy();
    if (ENEMY_LOST())
    {
        ClearGoals();
        Bot->ExecutingCriticalGoal = 0;
        Bot->ForceDecision();
        Bot->StopShooting();
        return;
    }
    UpdateEnemyInfo();
    Bot->EnableTurning(1, 1, 0);
    Bot->SetFocus(Bot->Enemy);
    Bot->CanDodgeNow = 1;

    INT Mask = 0;
    ANavigationPoint* CombatNode = nullptr;
    AWeapon* Weapon = Bot->Pawn->Weapon;
    if (CanSeeEnemy && Weapon->ValidRange.Max > DistToEnemy && DistToEnemy > Weapon->ValidRange.Min)
    {
        Mask = 2;
        if (!Bot->GetReservedCombatNode())
        {
            CombatNode = Bot->FindClosestCombatPoint(Bot->Enemy->Location, Bot->Pawn->Location, Weapon->OptimalDist, 1);
            if (CombatNode)
                Mask |= 0x800000;
        }
    }
    if (Bot->HasPathTo(static_cast<APawn*>(Bot->Enemy)))
    {
        if (LastManuver != 8)
            Mask |= 8;
        if (LastManuver != 0x200000 && Weapon->MeleeDamage > static_cast<APawn*>(Bot->Enemy)->Health)
            Mask |= 0x200000;
    }
    Mask |= 0x200;

    // 8 is overridden by the others, and 0x200 is never picked
    INT Maneuver = 0;
    if (Mask & 8)
        Maneuver = 8;
    if (Mask & 0x800000)
        Maneuver = 0x800000;
    else if (Mask & 2)
        Maneuver = 2;
    else if (Mask & 0x200000)
        Maneuver = 0x200000;
    LastManuver = Maneuver;

    switch (Maneuver)
    {
    case 2:
        AddGoal(new(GetOuter()) UGOAL_TurnTo(Bot->Enemy, 0));
        AddGoal(new(GetOuter()) UGOAL_Shoot((UnitRand() + 1.f) * Weapon->BurstCount * Weapon->ShotDelay, -2));
        break;
    case 8:
        AddGoal(new(GetOuter()) UGOAL_Follow(Bot->Enemy, Weapon->MeleeRange, 1));
        AddGoal(new(GetOuter()) UGOAL_TurnTo(Bot->Enemy, 1));
        AddGoal(new(GetOuter()) UGOAL_PlayAnim(FName(NAME_MeleeAttack), NAME_None, 0, 1e10f, 0, 3));
        break;
    case 0x200000:
        Bot->CanDodgeNow = 0;
        AddGoal(new(GetOuter()) UGOAL_Follow(Bot->Enemy, 200.f, 1));
        AddGoal(new(GetOuter()) UGOAL_FinishingMove(static_cast<ACTPawn*>(Bot->Enemy)));
        break;
    case 0x800000:
        Bot->ReserveNode(CombatNode);
        if (Weapon->ValidRange.Max > DistToEnemy)
            AddGoal(new(GetOuter()) UGOAL_Shoot(-1));
        AddGoal(new(GetOuter()) UGOAL_Goto(CombatNode, 0.f));
        AddGoal(new(GetOuter()) UGOAL_TurnTo(Bot->Enemy, 0));
        AddGoal(new(GetOuter()) UGOAL_Shoot(0));
        break;
    default:
        if (0.2f > UnitRand())
        {
            AddGoal(new(GetOuter()) UGOAL_TurnTo(Bot->Enemy, 0));
            AddGoal(new(GetOuter()) UGOAL_PlayAnim(FName(NAME_EmoteSeeEnemy), NAME_None, 0, 1e10f, 0, 3));
        }
        AddGoal(new(GetOuter()) UGOAL_Sleep(0.5f));
        break;
    }
}

// ---------------------------------------------------------------------------------------------- stationary

void ACTBot::ClearEnemyInfo()
{
    SetEnemy(nullptr);
    if (Situation)
        Situation->LastUpdateTime = 0.f;
}

void ACTBot::ClearUnprocessedStimuli()
{
    while (UnprocessedStimuli.Num())
    {
        UStimulus* Stimulus = UnprocessedStimuli.Pop();
        if (--Stimulus->RefCount < 1)
            delete Stimulus;
    }
}

void ACTBot::CacheStrongestStimulus()
{
    if (StrongestStimulus && --StrongestStimulus->RefCount < 1)
        delete StrongestStimulus;
    StrongestStimulus = nullptr;
    FLOAT Best = 0.f;
    for (INT i = 0; i < UnprocessedStimuli.Num(); i++)
    {
        UStimulus* Stimulus = UnprocessedStimuli[i];
        const FLOAT Priority = GetStimulusPriority(Stimulus);
        if (Best < Priority)
        {
            StrongestStimulus = Stimulus;
            Best = Priority;
        }
    }
    if (StrongestStimulus)
        StrongestStimulus->RefCount++;
    ClearUnprocessedStimuli();
}

UBOOL ACTBot::CanThrowGrenadeTo(const FVector& Dest)
{
    AWeapon* Grenade = Pawn->CurrentGrenade;
    if (!Grenade)
        return 0;
    if (ACoverPoint* Cover = GetReservedCover())
        if (!(Pawn->CollisionHeight * 2.f > Cover->CoverHeight))
            return 0;
    const FLOAT Dist = (Dest - Pawn->Location).Size();
    return Dist > Grenade->ValidRange.Min && Dist < Grenade->ValidRange.Max && Level->TimeSeconds > NextGrenadeTime
        && UnitRand() < GrenadeProbability;
}

UBOOL UStateStationaryAttack::OnActivate()
{
    Bot->SelectEnemy();
    Bot->InAttackState = 1;
    Bot->CanDodgeNow = 1;
    Bot->SetFocus(Bot->Enemy);
    Bot->SetPawnIdle(2);
    Bot->EnableTurning(1, 1, 0);
    ANavigationPoint* Best = nullptr;
    FLOAT BestDist = 1e10f;
    for (ANavigationPoint* Nav = Bot->Level->NavigationPointList; Nav; Nav = Nav->nextNavigationPoint)
    {
        if (!Nav->IsA(ACoverPoint::StaticClass()))
            continue;
        const FLOAT Dist = (Nav->Location - Bot->Pawn->Location).SizeSquared();
        if (Dist < 10000.f && Dist < BestDist)
        {
            Best = Nav;
            BestDist = Dist;
        }
    }
    if (Best)
        Bot->ReserveNode(Best);
    return 1;
}

UBOOL UStateStationaryAttack::OnShutdown()
{
    Bot->ReserveNode(nullptr);
    UStateAbstractAttack::OnShutdown();
    return 1;
}

void UStateStationaryAttack::UpdateSelf(FLOAT DeltaTime)
{
    Bot->SelectEnemy();
    if (ENEMY_LOST())
    {
        ClearGoals();
        Bot->StopShooting();
        return;
    }
    Bot->EnableTurning(1, 1, 0);
    Bot->SetFocus(Bot->Enemy);
    UpdateEnemyInfo();
    AWeapon* Weapon = Bot->Pawn->Weapon;
    if (Bot->ShouldReloadSoon)
    {
        Bot->FullStop();
        Bot->ShouldReloadSoon = 0;
        const FName Bone = Bot->Pawn->bIsCrouched ? FName(NAME_Fire) : FName(NAME_None);
        AddGoal(new(GetOuter()) UGOAL_PlayAnim(FName(NAME_Reload), Bone, 0, 1e10f, 0, 3));
        Weapon->eventForceReload();
        return;
    }

    INT Mask = Weapon->MeleeRange > DistToEnemy ? 8 : 0;
    const FVector& EnemyLoc = Bot->Enemy->Location;
    ACoverPoint* Cover = Bot->GetReservedCover();
    if (Cover && Cover->IsValidForTarget(EnemyLoc))
    {
        if (!(Cover->CoverHeight < Bot->Pawn->CrouchHeight))
            Mask |= 1;
        if (Bot->Pawn->GunHeight > Cover->CoverHeight && CanSeeEnemy && UnitRand() > 0.3f)
            Mask |= 2;
        if (CanSeeEnemy && Bot->CanThrowGrenadeTo(EnemyLoc))
            Mask |= 0x1000;
        if (LastManuver != 0x10 && LastManuver != 0x20)
        {
            if (Bot->CanStep(3, Cover))
                Mask |= 0x10;
            if (Bot->CanStep(4, Cover))
                Mask |= 0x20;
        }
    }
    else
    {
        if (CanSeeEnemy)
        {
            if (Weapon->AmmoType && Weapon->AmmoType->Range > DistToEnemy && UnitRand() > 0.2f)
                Mask |= UnitRand() > 0.5f ? 4 : 2;
            if (Bot->CanThrowGrenadeTo(EnemyLoc))
                Mask |= 0x1000;
        }
        if (Bot->CanStep(3, nullptr))
            Mask |= 0x10;
        if (Bot->CanStep(4, nullptr))
            Mask |= 0x20;
    }

    INT Maneuver = 0;
    if (Mask & 8)
        Maneuver = 8;
    else if (Mask & 0x1000)
        Maneuver = 0x1000;
    else if (Mask & 2)
        Maneuver = 2;
    else if (Mask & 4)
        Maneuver = 4;
    else if ((Mask & 0x30) == 0x30)
        Maneuver = UnitRand() > 0.5f ? 0x20 : 0x10;
    else if (Mask & 0x20)
        Maneuver = 0x20;
    else if (Mask & 0x10)
        Maneuver = 0x10;
    else if (Mask & 1)
        Maneuver = 1;
    LastManuver = Maneuver;

    const FLOAT Shots = Weapon->BurstCount * 1.5f;
    switch (Maneuver)
    {
    case 1:
        AddGoal(new(GetOuter()) UGOAL_ChangePhysics(UGOAL_ChangePhysics::CrouchOnly, 1));
        AddGoal(new(GetOuter()) UGOAL_Sleep(2.f));
        AddGoal(new(GetOuter()) UGOAL_ChangePhysics(UGOAL_ChangePhysics::CrouchOnly, 0));
        break;
    case 2:
        AddGoal(new(GetOuter()) UGOAL_TurnTo(Bot->Enemy, 0));
        AddGoal(new(GetOuter()) UGOAL_Shoot(Weapon->ShotDelay * Shots, (INT)Shots));
        break;
    case 4:
        AddGoal(new(GetOuter()) UGOAL_ChangePhysics(UGOAL_ChangePhysics::CrouchOnly, 1));
        AddGoal(new(GetOuter()) UGOAL_TurnTo(Bot->Enemy, 0));
        AddGoal(new(GetOuter()) UGOAL_Shoot(Weapon->ShotDelay * Shots, (INT)Shots));
        AddGoal(new(GetOuter()) UGOAL_ChangePhysics(UGOAL_ChangePhysics::CrouchOnly, 0));
        break;
    case 8:
        Bot->FullStop();
        AddGoal(new(GetOuter()) UGOAL_TurnTo(Bot->Enemy, 0));
        AddGoal(new(GetOuter()) UGOAL_PlayAnim(FName(NAME_MeleeAttack), NAME_None, 0, 1e10f, 0, 3));
        break;
    case 0x10:
    case 0x20:
        Bot->CanReloadNow = 0;
        Bot->DoStep(Maneuver == 0x10 ? 3 : 4, Bot->GetReservedCover() != nullptr, nullptr);
        break;
    case 0x1000:
        AddGoal(new(GetOuter()) UGOAL_TurnTo(Bot->Enemy, 0));
        AddGoal(new(GetOuter()) UGOAL_ThrowGrenade(FName(NAME_ThrowGrenade)));
        break;
    default:
        AddGoal(new(GetOuter()) UGOAL_Sleep(0.5f));
        break;
    }
}

// ---------------------------------------------------------------------------------------------- turret

UBOOL UStateTurretAttack::ProcessStimulus(UStimulus* Stimulus)
{
    if (!MountedTurret)
        return 0;
    const INT Group = Stimulus->Group();
    if (Group < 0)
        return 0;
    if (Group < 2 || Group == 4)
    {
        if (!Bot->Enemy && Stimulus->IsHostile(Bot->Pawn))
        {
            LastFocusChange = Bot->Level->TimeSeconds;
            Bot->SetFocalPoint(Stimulus->Instigator->Location);
            return 1;
        }
        return 0;
    }
    if (Group != 0x10)
        return 0;
    NumKills++;
    Bot->SetFocus(Bot->Pawn);
    LastFocusChange = Bot->Level->TimeSeconds - 1.5f;
    if (NumKills == 4 && Bot->Pawn->SquadMarker)
        Bot->Pawn->SquadMarker->CancelConfirmCue = 0x9c;
    return 1;
}

UBOOL UStateTurretAttack::OnActivate()
{
    NumKills = 0;
    Bot->Pawn->SetCollision(0, 0, 0);
    Bot->ClearEnemyInfo();
    if (Bot->Pawn->Squad)
        Bot->Pawn->Squad->UpdateSquadActionInfo(Bot->Pawn);
    Bot->CanDodgeNow = 0;
    MountedTurret = 0;
    Bot->StopShooting();
    if (ATurret* Turret = Cast<ATurret>(Bot->Machine))
    {
        AddGoal(new(GetOuter()) UGOAL_ManTurret(Turret, 1));
        AddGoal(new(GetOuter()) UGOAL_PlaySound(0x9b, nullptr, 3.f, 3.f));
    }
    return 1;
}

UBOOL UStateTurretAttack::OnShutdown()
{
    if (ATurret* Turret = Cast<ATurret>(Bot->Machine))
    {
        Bot->ReflexGoals->Clear();
        Bot->CanDodgeNow = 0;
        Bot->ReflexGoals->AddGoal(new(GetOuter()) UGOAL_ManTurret(Turret, 0));
    }
    MountedTurret = 0;
    return 1;
}

void UStateTurretAttack::UpdateSelf(FLOAT DeltaTime)
{
    if (!Bot->bBotCombatEnabled)
        Bot->EnableBotCombat(1);
    MountedTurret = 1;
    if (!Bot->Enemy || !Bot->Enemy->IsValidEnemy() || Bot->Level->TimeSeconds - LastSetEnemyTime > 3.f)
    {
        Bot->SelectEnemy();
        LastSetEnemyTime = Bot->Level->TimeSeconds;
    }
    Bot->InAttackState = Bot->Enemy != nullptr;
    if (Bot->Enemy || !(Bot->Level->TimeSeconds - LastFocusChange > 3.f))
        return;
    Bot->CacheStrongestStimulus();
    if (UStimulus* Stimulus = Bot->StrongestStimulus)
    {
        if ((Bot->Pawn->Location - Stimulus->Location).SizeSquared() > 640000.f)
            Bot->SetFocalPoint(Stimulus->Location);
        return;
    }
    AActor* Look = RandomWalkFrom(Bot->Machine->GetAnchor(), 1024.f, 2048.f);
    Bot->SetFocus(Look ? Look : Bot->Pawn);
    LastFocusChange = Bot->Level->TimeSeconds;
}
