#include "CTGamePrivate.h"

using namespace CTGame;

BYTE ACTPlayer::SelectTargetType()
{
    const FVector ViewDir = Rotation.Vector();
    const FVector Eye = Pawn->Location + PawnEyePosition(Pawn);
    const FVector End = Eye + ViewDir * 10000.f;
    // the trace passes through the machine the player uses
    UBOOL bMachineBlocked = 0;
    if (Machine)
    {
        bMachineBlocked = Machine->bBlockZeroExtentTraces;
        Machine->bBlockZeroExtentTraces = 0;
    }
    FCheckResult Hit(1.f);
    XLevel->SingleLineCheck(Hit, Pawn, End, Eye, 0xbf, FVector(0.f, 0.f, 0.f));
    if (Machine)
        Machine->bBlockZeroExtentTraces = bMachineBlocked;
    AActor* const OldTarget = Target;
    HitLocation = Hit.Location;
    HitNormal = Hit.Normal;
    AActor* const Traced = Hit.Actor;
    Target = Traced;
    if (!Target)
        Target = GetTargetedIconActor(Helmet);
    if (!Target)
    {
        TargetMarker = nullptr;
        return 0;
    }
    const UBOOL bOnTurret = Machine && Machine->IsA(ATurret::StaticClass());
    for (;;)
    {
        const FLOAT Dist = (Eye - Target->Location).Size();
        // a pawn's flashlight or accessory stands for the pawn
        if ((Target->IsA(AFlashlight::StaticClass()) || Target->IsA(AAccessory::StaticClass())) && Target->Base
            && Target->Base->IsA(APawn::StaticClass()))
            Target = Target->Owner;
        APawn* TargetPawn = Cast<APawn>(Target);
        AActivateItem* Item = Cast<AActivateItem>(Target);
        if (Item && (!Item->SquadMarker || !MarkersActive(Item->SquadMarker)) && !bOnTurret)
        {
            if (Item->bIsUsable && Item->bIsUsableByPlayer && HasRequiredInventory(Item, Pawn) && Dist < Item->PlayerRange
                && (Item->Rotation.Vector() | ViewDir) < Item->ActivateDotProdMax)
                return 8; // TGT_Panel
            if (Item->ActivateItemType == 6)
                return 9; // TGT_DemolitionReady
        }
        if (TargetPawn)
        {
            ATurret* Turret = Cast<ATurret>(TargetPawn);
            if (Turret && Turret->bPlayerUsable && !Turret->Gunner && (!Turret->SquadMarker || !MarkersActive(Turret->SquadMarker)))
            {
                // close and in front of it, or near its first nav point
                if (Dist < 160.f && (Turret->Rotation.Vector() | ViewDir) > -0.1f)
                    return 12; // TGT_MountTurret
                if (Turret->NavPts.Num() && (Pawn->Location - Turret->NavPts[0]->Location).SizeSquared() < 16384.f)
                    return 12;
            }
            if (!bOnTurret && TargetPawn->bIncapacitated && TargetPawn->Health < 1.f && Pawn->GetRelationTowards(TargetPawn) == 2
                && Dist - Target->CollisionRadius < 192.f)
            {
                if (!TargetPawn->SquadMarker)
                    return 3; // TGT_FriendToHeal
                TargetMarker = TargetPawn->SquadMarker;
                // faithful: a marker that is not a revive marker is read through null
                TotalTimeToRevive = Cast<AMarkerReviveOther>(TargetMarker)->Duration;
                return 3;
            }
        }
        TargetMarker = Cast<ASquadMarker>(Target);
        // the squad leader targets the marker an actor belongs to
        if (Target->SquadMarker && Pawn->Squad && Pawn->Squad->SquadLeader == Pawn)
            TargetMarker = Target->SquadMarker;
        if (TargetMarker)
        {
            AActivateItem* MarkerItem = Cast<AActivateItem>(TargetMarker->Anchor);
            if (!bOnTurret && MarkerItem && MarkerItem->ActivateItemType == 6)
                return 9;
            const BYTE Action = TargetMarker->eventCurrentMarkerAction();
            if (Action)
                return Action != 1 ? 5 : 4; // TGT_MarkerCancel, TGT_Marker
        }
        TargetMarker = nullptr;
        if (TargetPawn)
        {
            if (Pawn && Pawn->Squad && Pawn->Squad->CommandedEnemy == TargetPawn)
                return 11; // TGT_EngagedEnemy
            if (TargetPawn->Health <= 0.f)
                return 0;
            switch (Pawn->GetRelationTowards(TargetPawn))
            {
            case 0:
                return 7; // TGT_Enemy
            case 2:
                return 1; // TGT_Friend
            default:
                return 0;
            }
        }
        if (Target->IsA(APickup::StaticClass()) && Dist < PickupTargetDistance)
        {
            // a newly targeted pickup flashes in tactical vision
            if (Target != OldTarget && InTacticalVisionMode(this))
            {
                UClass* Effect = Target->IsA(AAmmo::StaticClass()) ? AmmoRolloverEffectClass : WeaponRolloverEffectClass;
                if (Effect)
                    XLevel->SpawnActor(Effect, NAME_None, Target->Location, Target->Rotation, nullptr, 0, 0, Target, nullptr);
            }
            return 6; // TGT_Pickup
        }
        if (Target->bValidEnemy && !Target->bHidden)
            return 7;
        if (Target->IsA(AKarmaProp::StaticClass()) && static_cast<AKarmaProp*>(Target)->bKTakeShot)
            return 10; // TGT_KarmaProp
        // nothing of use: try the targeted icon behind the traced actor once
        Target = Traced == Target ? GetTargetedIconActor(Helmet) : nullptr;
        if (!Target || Target == Traced)
        {
            Target = Traced;
            return 0;
        }
    }
}

// 0x001ff789
void ACTPlayer::execSelectTargetType(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    *static_cast<BYTE*>(Result) = SelectTargetType();
}

// 0x00206349. the pawn joins the level's player squad, or a new CTGame.CTSquad it leads, and every other pawn that
// can be a squad member is assigned to a squad.
void ACTPlayer::execAssignSquadMembers(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    for (INT i = 0; i < XLevel->Actors.Num() && !Pawn->Squad; i++)
    {
        ACTSquadNative* Squad = Cast<ACTSquadNative>(XLevel->Actors[i]);
        if (Squad && Squad->PlayerSquad)
            Pawn->Squad = Squad;
    }
    UClass* SquadClass = Cast<UClass>(StaticLoadObject(UClass::StaticClass(), nullptr, TEXT("CTGame.CTSquad"), nullptr, LOAD_Unknown2, nullptr));
    if (!Pawn->Squad)
        Pawn->Squad = Cast<ASquad>(XLevel->SpawnActor(SquadClass));
    Pawn->Squad->SquadLeader = Pawn;
    Pawn->Squad->AddToSquad(Pawn);
    if (Level->Game->bPlayerDeath)
        Pawn->bCannotDie = 0;
    for (AController* C = Level->ControllerList; C; C = C->nextController)
        if (C->Pawn && C->Pawn->bCanBeSquadMember)
            ASquad::AssignToSquad(C->Pawn);
}

// 0x00201dd5
void UGoalQueue::execAddGoal(FFrame& Stack, RESULT_DECL)
{
    P_GET_OBJECT(UGoalObject, Goal);
    P_FINISH;
    AddGoal(Goal);
}

// 0x00201e28
void UGoalQueue::execClear(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    Clear();
}

UBOOL ACTPlayer::CrossesLineOfFire(const FVector& Start, const FVector& End)
{
    if (!bFire && (!Enemy || !Enemy->IsValidEnemy()))
        return 0;
    if ((End - HitLocation).SizeSquared() < Pawn->CollisionRadius)
        return 1;
    const FVector Aim = HitLocation - Pawn->Location;
    if (!bFire && ((Enemy->Location - Pawn->Location) | Aim) < 0.965f)
        return 0;
    const FVector ToStart = Start - Pawn->Location;
    const FVector ToEnd = End - Pawn->Location;
    if ((ToStart | Aim) < 0.f && (ToEnd | Aim) < 0.f)
        return 0;
    const FLOAT T = Clamp(((End | Aim) - (Pawn->Location | Aim)) * (1.f / (Aim | Aim)), 0.f, 1.f);
    if ((Pawn->Location + Aim * T - End).SizeSquared() < Pawn->CollisionRadius * Pawn->CollisionRadius)
        return 1;
    // the ends lie on opposite sides of the aim, in the plane
    return (ToEnd.Y * Aim.X - ToEnd.X * Aim.Y) * (ToStart.Y * Aim.X - ToStart.X * Aim.Y) < 0.f;
}
