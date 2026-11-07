#include "../../CTGame/Src/CTGamePrivate.h"
#include "CTMarkersClasses.h"

using namespace CTGame;

// AActivateItem::DefaultDuration event 0x000cba3c, not in the engine yet.
static FLOAT DefaultDuration(AActivateItem* Item)
{
    static FName NAME_DefaultDuration(TEXT("DefaultDuration"), FNAME_Intrinsic);
    FLOAT ReturnValue = 0.f;
    Item->ProcessEvent(Item->FindFunctionChecked(NAME_DefaultDuration), &ReturnValue);
    return ReturnValue;
}

static void PlayMarkerChannel(APawn* Member, FName Sequence, BYTE bLoop)
{
    FPlayAnim Anim;
    Anim.Sequence = Sequence;
    Anim.bLoop = bLoop;
    Anim.Channel = 3;
    Anim.BlendAlpha = 1.f;
    Anim.BlendRate = 0.f;
    Anim.Rate = 1.f;
    Anim.Frame = -1.f;
    Member->PlayAnim(Anim);
}

// 0x00227bda
bool UStateMarkerAttack::ModifySquadActionInfo(INT& IconX, INT& IconY, FString& Info)
{
    if (!Marker)
        return false;
    IconX = Marker->HUDIconX;
    IconY = Marker->HUDIconY;
    Info = Marker->ActionString;
    return true;
}

// 0x00226e53
UBOOL UStateMarkerAttack::OnActivate()
{
    NumKills = 0;
    Bot->ClearEnemyInfo();
    Bot->CanDodgeNow = 1;
    Bot->GrenadeTarget = Marker->WeaponTarget;
    Bot->ReserveNode(Marker->Anchor->NavPts[0]);
    Bot->EnableTurning(1, 1, 1);
    Bot->Pawn->bDisallowPainAnims = 0;
    Bot->Pawn->bBlockActors = 1;
    if (ASquadMarker* PawnMarker = Bot->Pawn->SquadMarker)
        StartRotation = PawnMarker->Anchor->NavPts[0]->Rotation;
    bNormalRifle = 1;
    AWeapon* Weapon = WeaponChange(Bot->Pawn->Inventory, (BYTE)WeaponGroup, 1);
    if (Weapon != Bot->Pawn->Weapon)
    {
        bNormalRifle = WeaponGroup == 1;
        AddGoal(new(GetOuter()) UGOAL_ChangeWeapon(Weapon));
    }
    return 1;
}

// 0x00226f77
UBOOL UStateMarkerAttack::OnShutdown()
{
    Bot->ReflexGoals->AddGoal(new(GetOuter()) UGOAL_ChangeWeapon(1));
    Bot->GrenadeTarget = nullptr;
    APawn* P = Bot->Pawn;
    const APawn* Default = static_cast<const APawn*>(P->GetClass()->GetDefaultObject());
    P->Accuracy = Default->Accuracy;
    P->PeripheralVision = Default->PeripheralVision;
    P->SightRadius = Default->SightRadius;
    Bot->StopShooting();
    return 1;
}

// 0x00227030
void UStateMarkerAttack::SelectWeapon()
{
    AActor* Enemy = Bot->Enemy;
    APawn* P = Bot->Pawn;
    if (!Enemy)
    {
        if (!P || !P->Weapon || P->Weapon->InventoryGroup == WeaponGroup)
            return;
        AddGoal(new(GetOuter()) UGOAL_ChangeWeapon(WeaponGroup));
        bNormalRifle = WeaponGroup == 1;
    }
    else
    {
        const FLOAT DistSq = (P->Location - Enemy->Location).SizeSquared();
        if (!(Bot->Level->TimeSeconds - LastWeaponChange > 5.f))
            return;
        if (P->Weapon)
            bNormalRifle = P->Weapon->InventoryGroup == 1;
        BYTE Group;
        if (bNormalRifle)
        {
            if (!(DistSq > 1440000.f))
                return;
            bNormalRifle = WeaponGroup == 1;
            Group = (BYTE)WeaponGroup;
        }
        else
        {
            if (!(722500.f > DistSq))
                return;
            bNormalRifle = 1;
            Group = 1;
        }
        AWeapon* Weapon = WeaponChange(P->Inventory, Group, 1);
        if (Weapon == P->Weapon)
            return;
        AddGoal(new(GetOuter()) UGOAL_ChangeWeapon(Weapon));
    }
    LastWeaponChange = Bot->Level->TimeSeconds;
}

// 0x0022720c
void UStateMarkerAttack::ChooseEnemy()
{
    Bot->SelectEnemy();
    SelectWeapon();
}

// 0x0022721f
void UStateMarkerAttack::DoReload()
{
    static FName NAME_Aim(TEXT("Aim"), FNAME_Intrinsic);
    FPhysicsData Data{};
    Data.ShouldCrouch = 1;
    AddGoal(new(GetOuter()) UGOAL_ChangePhysics(0x20, Data));
    AddGoal(new(GetOuter()) UGOAL_PlayAnim(FName(NAME_Reload), NAME_Aim, 0, 1e10f, 0, 3));
    Data.ShouldCrouch = 0;
    AddGoal(new(GetOuter()) UGOAL_ChangePhysics(0x20, Data));
    Bot->Pawn->Weapon->eventForceReload();
}

// 0x00227315
UBOOL UStateMarkerAttack::ProcessStimulus(UStimulus* Stimulus)
{
    const INT Group = Stimulus->Group();
    if (Group == 5)
    {
        UGoalQueue* Reflex = Bot->ReflexGoals;
        if (Reflex->Head)
            return 1;
        AActor* Subject = Stimulus->Subject;
        if (!Subject || !(65536.f > Subject->Velocity.SizeSquared()))
            return 1;
        const FLOAT DX = Bot->Pawn->Location.X - Stimulus->Location.X;
        const FLOAT DY = Bot->Pawn->Location.Y - Stimulus->Location.Y;
        if (!(262144.f > DY * DY + DX * DX))
            return 1;
        if (!Bot->DoGrenadeReaction(Stimulus, Reflex))
            return 1;
        ClearGoals();
        return 1;
    }
    if (Group == 8)
    {
        ClearGoals();
        DoReload();
        return 1;
    }
    if (Group == 10)
    {
        if (Stimulus->IsHostile(Bot->Pawn))
        {
            if (Bot->Enemy && !(160000.f > (Bot->Pawn->Location - Stimulus->Instigator->Location).SizeSquared()))
                return 1;
            Bot->Enemy = Stimulus->Instigator;
            return 1;
        }
        Bot->Crouch(1);
        ClearGoals();
        return 1;
    }
    if (Group != 0x10)
        return 0;

    if (++NumKills == 4)
        Marker->CancelConfirmCue = Marker->CompleteCue;
    if (!(appRand() * (1.f / 32767.f) > 0.5f))
        return 1;
    ClearGoals();
    FPhysicsData Data{};
    Data.ShouldCrouch = 1;
    AddGoal(new(GetOuter()) UGOAL_Sleep(1.f));
    AddGoal(new(GetOuter()) UGOAL_ChangePhysics(0x20, Data));
    AddGoal(new(GetOuter()) UGOAL_Sleep(0.5f));
    AWeapon* Weapon = Bot->Pawn->Weapon;
    if (Weapon && Weapon->ReloadCount <= 2)
    {
        AddGoal(new(GetOuter()) UGOAL_PlayAnim(FName(NAME_Reload), FName(TEXT("aim"), FNAME_Add), 0, 1e10f, 0, 3));
        Bot->Pawn->Weapon->eventForceReload();
    }
    AddGoal(new(GetOuter()) UGOAL_Sleep(1.5f));
    Data.ShouldCrouch = 0;
    AddGoal(new(GetOuter()) UGOAL_ChangePhysics(0x20, Data));
    AddGoal(new(GetOuter()) UGOAL_Sleep(0.5f));
    return 1;
}

// 0x002276da
void UStateMarkerAttack::UpdateSelf(FLOAT DeltaTime)
{
    ChooseEnemy();
    if (!Bot->Enemy)
    {
        Bot->InAttackState = 0;
        if (Bot->Pawn->SquadMarker)
            Bot->SetFocalRotation(StartRotation);
    }
    else
    {
        Bot->InAttackState = 1;
    }

    APawn* P = Bot->Pawn;
    if (P->SquadMarker && (StartLocation - P->Location).SizeSquared() > 2500.f)
    {
        Bot->Run(0);
        AddGoal(new(GetOuter()) UGOAL_MoveAndRotate(StartLocation, StartRotation, 1));
        return;
    }

    INT Mask = 0;
    if (P->Weapon && P->Weapon->ReloadCount == 0)
        Mask = 0x4000000;
    if (1.f > Bot->Level->TimeSeconds - Bot->LastFriendlyFireTime)
        Mask |= 1;
    if (Bot->Enemy)
    {
        Bot->GestureGoals->Clear();
        Bot->SetFocus(Bot->Enemy);
        Bot->Target = Bot->Enemy;
        UpdateEnemyInfo();
        if (CanSeeEnemy && Bot->Pawn->Weapon && Bot->Pawn->Weapon->AmmoType->Range > DistToEnemy)
            Mask |= 2;
        if (Marker && Marker->MarkerWeaponType == 2 && Marker->WeaponTarget
            && Marker->WeaponTargetRadius * Marker->WeaponTargetRadius
                > (Marker->WeaponTarget->Location - Bot->Enemy->Location).SizeSquared())
            Mask |= 0x1000;
    }
    else
    {
        Mask |= 0x400000;
    }

    if (Mask & 0x4000000)
    {
        DoReload();
    }
    else if (Mask & 1)
    {
        FPhysicsData Data{};
        Data.ShouldCrouch = 1;
        AddGoal(new(GetOuter()) UGOAL_Sleep(1.f));
        AddGoal(new(GetOuter()) UGOAL_ChangePhysics(0x20, Data));
        AddGoal(new(GetOuter()) UGOAL_Sleep(1.f, 2.f));
        Data.ShouldCrouch = 0;
        AddGoal(new(GetOuter()) UGOAL_ChangePhysics(0x20, Data));
        AddGoal(new(GetOuter()) UGOAL_Sleep(0.5f, 1.f));
    }
    else if (Mask & 0x1000)
    {
        Bot->Crouch(0);
        AddGoal(new(GetOuter()) UGOAL_ThrowGrenade(FName(NAME_ThrowGrenade)));
        AddGoal(new(GetOuter()) UGOAL_Sleep(2.f));
    }
    else if (Mask & 2)
    {
        Bot->StopShooting();
        Bot->Crouch(0);
        AddGoal(new(GetOuter()) UGOAL_Sleep(0.2f));
        AddGoal(new(GetOuter()) UGOAL_Shoot(5.f));
        AddGoal(new(GetOuter()) UGOAL_Sleep(ShotInterval));
    }
    else if (Mask & 0x400000)
    {
        Bot->Crouch(0);
        Bot->SetGestureSuite(2);
        AddGoal(new(GetOuter()) UGOAL_Sleep(0.5f));
    }
    else
    {
        AddGoal(new(GetOuter()) UGOAL_Sleep(1.f));
    }
}

// 0x00227c7b
UBOOL AMarkerDemolitionNative::IsLastStage()
{
    APawn* Member = Participants[0].Member;
    if (!Member)
        return 0;
    AExplosiveCharge* Charge = Cast<AExplosiveCharge>(Anchor);
    if (!Charge)
        return 1;
    Charge->Instigator = Member;
    ANavigationPoint* Spot = Anchor->NavPts[0];
    switch (MarkerStage)
    {
    case 0:
        AddMarkerGoal(Member, 1.f, new(GetOuter()) UGOAL_Goto(Spot, 1));
        return 0;
    case 1:
    {
        HiddenTag = PlaceEvent;
        GotoState(FName(NAME_Executed));
        SnapActorToNavPt(Member, Spot);
        ACTBot* Bot = static_cast<ACTBot*>(Member->Controller);
        Bot->SetFocus(Member);
        Bot->EnableTurning(0, 0, 0);
        AddMarkerCue(Member, 0xa7, 1.f);
        AddMarkerGoal(Member, 1.f, new(GetOuter()) UGOAL_PlayAnim(MarkerAnims[0], NAME_None, 0, 1e10f, 0, 3));
        return 0;
    }
    case 2:
    {
        PlayMarkerChannel(Member, MarkerAnims[1], 1);
        AddMarkerGoal(Member, 1.f, new(GetOuter()) UGOAL_WaitForScriptState(Anchor, FName(TEXT("Placed"), FNAME_Add)));
        DefaultDuration(Charge);
        const FLOAT Duration = Charge->DurationRemaining;
        if (Duration > 8.f)
        {
            ACTBot* Bot = static_cast<ACTBot*>(Member->Controller);
            Bot->GestureGoals->AddGoal(new(GetOuter()) UGOAL_Sleep((FLOAT)(Duration * 0.5 - 2.0)));
            Bot->GestureGoals->AddGoal(new(GetOuter()) UGOAL_PlaySound(0xa8, this, 5.f, 1.f));
        }
        return 0;
    }
    case 3:
    {
        bComplete = 1;
        if (ACTBot* Bot = static_cast<ACTBot*>(Member->Controller))
            Bot->CanDodgeNow = 1;
        AddMarkerCue(Member, 0xa9, 1.f);
        AddMarkerGoal(Member, 1.f, new(GetOuter()) UGOAL_PlayAnim(MarkerAnims[2], NAME_None, 0, 1e10f, 0, 3));
        return 0;
    }
    }
    return 1;
}

// 0x0022908a
UBOOL AMarkerDemolitionNative::FinishMarker()
{
    APawn* Member = Participants[0].Member;
    if (!ACTMarker::FinishMarker())
        return 0;
    if (Member)
    {
        static_cast<ACTBot*>(Member->Controller)->ResetMovement();
        PlayMarkerChannel(Member, NAME_None, 0);
    }
    return 1;
}

// 0x00227c45
void AMarkerDemolitionNative::OnCancel(APawn* Instigator)
{
    if (MarkerStage <= 0)
        return;
    if (APawn* Member = Participants[0].Member)
        static_cast<ACTBot*>(Member->Controller)->GestureGoals->Clear();
    AbortSetup(static_cast<AActivateItem*>(Anchor));
}
