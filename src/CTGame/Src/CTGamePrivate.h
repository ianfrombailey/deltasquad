// engine functions the game code needs that the port's engine does not have yet: inline copies, or stubs that
// mark the call as not decompiled. each names the engine function it stands for.
#pragma once

#include "CTGameClasses.h"

namespace CTGame
{
    // AController::SetEnemy 0x000fdb95 (controller slot 0x1e4), not in the port's AController yet.
    inline UBOOL ControllerSetEnemy(AController* C, AActor* NewEnemy)
    {
        if (NewEnemy == C->Enemy)
            return 0;
        C->WhenEnemyChangedLast = C->Level->TimeSeconds;
        if (C->Enemy && C->bEnemyIsPawn)
            static_cast<APawn*>(C->Enemy)->TargetedByCount--;
        C->Enemy = NewEnemy;
        if (NewEnemy && NewEnemy->IsA(APawn::StaticClass()))
        {
            static_cast<APawn*>(NewEnemy)->TargetedByCount++;
            C->bEnemyIsPawn = 1;
        }
        else
        {
            C->bEnemyIsPawn = 0;
        }
        return 1;
    }

    // APawn::GetWeaponRotation 0x002081ce, the script event.
    inline FRotator PawnWeaponRotation(APawn* P)
    {
        static FName NAME_GetWeaponRotation(TEXT("GetWeaponRotation"), FNAME_Intrinsic);
        struct { FRotator ReturnValue; } Parms{FRotator(0, 0, 0)};
        P->ProcessEvent(P->FindFunctionChecked(NAME_GetWeaponRotation), &Parms);
        return Parms.ReturnValue;
    }

    // AWeapon::ServerFire event, a CTGame copy at 0x00206eff.
    inline void WeaponServerFire(AWeapon* W)
    {
        static FName NAME_ServerFire(TEXT("ServerFire"), FNAME_Intrinsic);
        W->ProcessEvent(W->FindFunctionChecked(NAME_ServerFire), nullptr);
    }

    // AHUD::AddCriticalMessage event, a CTGame copy at 0x00205025.
    inline void HUDAddCriticalMessage(AHUD* HUD, const FString& Message, FLOAT Duration, FColor TextColor)
    {
        static FName NAME_AddCriticalMessage(TEXT("AddCriticalMessage"), FNAME_Intrinsic);
        struct
        {
            FString Message;
            FLOAT Duration;
            FColor TextColor;
        } Parms{Message, Duration, TextColor};
        HUD->ProcessEvent(HUD->FindFunctionChecked(NAME_AddCriticalMessage), &Parms);
    }

    inline FColor RedText()
    {
        FColor Color;
        Color.B = Color.G = 0;
        Color.R = Color.A = 0xff;
        return Color;
    }

    // ALevelInfo's reachability test 0x000a6842: whether a pawn can path from Start to End through the region
    // connections. bIgnoreBlocked also takes a blocked End.
    inline UBOOL Reachable(ALevelInfo* LevelInfo, ANavigationPoint* Start, ANavigationPoint* End, APawn* P, UBOOL bIgnoreBlocked)
    {
        (void)LevelInfo;
        (void)P;
        (void)bIgnoreBlocked;
        if (!Start || !End)
            return 0;
        NOT_DECOMPILED(0x000a6842);
        return 0;
    }

    // ASquad::RemoveVoiceLinesRegardingSubject 0x000f8657: queued lines about the subject expire at once.
    inline void RemoveVoiceLinesRegardingSubject(ASquad* Squad, UObject* Subject)
    {
        for (INT i = 0; i < Squad->VoiceLines.Num(); i++)
            if (Squad->VoiceLines[i].Subject == Subject)
                Squad->VoiceLines[i].TimeMustPlayBy = 0.f;
    }

    // ASquadMarker::EnableAlternates 0x000f8233.
    inline void EnableAlternates(ASquadMarker* Marker, UBOOL bEnable)
    {
        for (INT i = 0; i < 3; i++)
            if (Marker->AlternateMarkers[i])
                Marker->AlternateMarkers[i]->bDisabledByAlternate = !bEnable;
    }

    // APawn::EyePosition event 0x00130e87.
    inline FVector PawnEyePosition(APawn* P)
    {
        static FName NAME_EyePosition(TEXT("EyePosition"), FNAME_Intrinsic);
        struct { FVector ReturnValue; } Parms{FVector(0.f, 0.f, 0.f)};
        P->ProcessEvent(P->FindFunctionChecked(NAME_EyePosition), &Parms);
        return Parms.ReturnValue;
    }

    // APlayerController::InTacticalVisionMode event 0x000ebab8.
    inline UBOOL InTacticalVisionMode(APlayerController* Player)
    {
        static FName NAME_InTacticalVisionMode(TEXT("InTacticalVisionMode"), FNAME_Intrinsic);
        struct { UBOOL ReturnValue; } Parms{0};
        Player->ProcessEvent(Player->FindFunctionChecked(NAME_InTacticalVisionMode), &Parms);
        return Parms.ReturnValue;
    }

    // ASquadMarker::MarkersActive event, a CTGame copy at 0x00205b02.
    inline UBOOL MarkersActive(ASquadMarker* Marker)
    {
        static FName NAME_MarkersActive(TEXT("MarkersActive"), FNAME_Intrinsic);
        struct { UBOOL ReturnValue; } Parms{0};
        Marker->ProcessEvent(Marker->FindFunctionChecked(NAME_MarkersActive), &Parms);
        return Parms.ReturnValue;
    }

    // AActivateItem::HasRequiredInventory event, a CTGame copy at 0x00205ab4.
    inline UBOOL HasRequiredInventory(AActivateItem* Item, APawn* P)
    {
        static FName NAME_HasRequiredInventory(TEXT("HasRequiredInventory"), FNAME_Intrinsic);
        struct { APawn* P; UBOOL ReturnValue; } Parms{P, 0};
        Item->ProcessEvent(Item->FindFunctionChecked(NAME_HasRequiredInventory), &Parms);
        return Parms.ReturnValue;
    }

    // UHelmet::GetTargetedIconActor 0x000cb898: the first visible marker icon under the screen centre (400, 300),
    // which is flagged as targeted; icons it passes lose the flag.
    inline AActor* GetTargetedIconActor(UHelmet* Helmet)
    {
        for (INT i = 0; i < 20; i++)
        {
            FCachedMarkerVisInfo& Info = Helmet->mCachedMarkerVisInfo[i];
            if (!Info.mpActor || !Info.mbVisible)
                continue;
            const FLOAT HalfX = Info.mfScreenXSize * 0.5f;
            const FLOAT HalfY = Info.mfScreenYSize * 0.5f;
            if (Info.mfScreenX - HalfX <= 400.f && 400.f <= HalfX + Info.mfScreenX && Info.mfScreenY - HalfY <= 300.f
                && 300.f <= HalfY + Info.mfScreenY)
            {
                Info.mbTargeted = 1;
                return Info.mpActor;
            }
            Info.mbTargeted = 0;
        }
        return nullptr;
    }

    // ASquad::GetMemberIndex 0x000f8828.
    inline INT GetMemberIndex(const ASquad* Squad, const APawn* Member)
    {
        for (INT i = 0; i < Squad->SquadMembers.Num(); i++)
            if (Squad->SquadMembers[i].Pawn == Member)
                return i;
        return -1;
    }

    // ASquad::AssignMemberIcon 0x000f8858.
    inline void AssignMemberIcon(ASquad* Squad, APawn* Member, INT IconX, INT IconY)
    {
        const INT Index = GetMemberIndex(Squad, Member);
        if (Index >= 0)
        {
            Squad->SquadMembers[Index].HUDIconX = IconX;
            Squad->SquadMembers[Index].HUDIconY = IconY;
        }
    }

    // ASquad::GetHUDStanceParams 0x000f8703: the default object of the stance the hud shows.
    inline USquadStance* GetHUDStanceParams(const ASquad* Squad)
    {
        return static_cast<USquadStance*>(Squad->HUDStance->GetDefaultObject());
    }

    // ASquad::UpdateSquadActionInfo (squad slot 0x200), empty in the engine; ACTSquadNative overrides it.
    inline void UpdateSquadActionInfo(ASquad* Squad, APawn* Member)
    {
        if (ACTSquadNative* CTSquad = Cast<ACTSquadNative>(Squad))
            CTSquad->UpdateSquadActionInfo(Member);
    }

    // AController::SetFocalPoint 0x000fdabd (name invented): no focus actor, the pawn turns to the point.
    inline void SetFocalPoint(AController* C, const FVector& Point)
    {
        C->FocalPoint = Point;
        C->Focus = nullptr;
        C->bRotateToDesired = 0;
        if (C->Pawn)
            C->Pawn->DesiredRotation = C->GetFocusRotation();
    }

    // AController::SetFocalRotation 0x000fda7e (name invented): the controller turns to the rotation.
    inline void SetFocalRotation(AController* C, const FRotator& Rotation)
    {
        C->DesiredRotation = Rotation;
        C->bRotateToDesired = 1;
        if (C->Pawn)
            C->Pawn->DesiredRotation = C->GetFocusRotation();
    }

    // AController::EnableTurning 0x001000b2. a pawn based on a turret does not aim; bExact is the pawn's
    // bRotateToDesired.
    inline void EnableTurning(AController* C, UBOOL bAim, UBOOL bTurn, UBOOL bExact)
    {
        if (C->Pawn->Base && C->Pawn->Base->IsA(ATurret::StaticClass()))
            bAim = 0;
        C->Pawn->bEnableAim = bAim;
        C->Pawn->bEnableTurn = bTurn;
        C->Pawn->bRotateToDesired = bExact;
    }

    // AInventory::WeaponChange script function, a CTGame copy at 0x00210989.
    inline AWeapon* WeaponChange(AInventory* Inventory, BYTE F, UBOOL bSilent)
    {
        static FName NAME_WeaponChange(TEXT("WeaponChange"), FNAME_Intrinsic);
        struct { BYTE F; UBOOL bSilent; AWeapon* ReturnValue; } Parms{F, bSilent, nullptr};
        Inventory->ProcessEvent(Inventory->FindFunctionChecked(NAME_WeaponChange), &Parms);
        return Parms.ReturnValue;
    }

    // APawn::ChangedWeapon event, a CTGame copy at 0x002109de.
    inline void ChangedWeapon(APawn* P)
    {
        static FName NAME_ChangedWeapon(TEXT("ChangedWeapon"), FNAME_Intrinsic);
        P->ProcessEvent(P->FindFunctionChecked(NAME_ChangedWeapon), nullptr);
    }

    // AActivateItem::StartSetup event, a CTGame copy at 0x00213181.
    inline void StartSetup(AActivateItem* Item, AController* Controller)
    {
        static FName NAME_StartSetup(TEXT("StartSetup"), FNAME_Intrinsic);
        struct { AController* Controller; } Parms{Controller};
        Item->ProcessEvent(Item->FindFunctionChecked(NAME_StartSetup), &Parms);
    }

    // AActivateItem::AbortSetup event, a CTGame copy at 0x002131c7.
    inline void AbortSetup(AActivateItem* Item)
    {
        static FName NAME_AbortSetup(TEXT("AbortSetup"), FNAME_Intrinsic);
        Item->ProcessEvent(Item->FindFunctionChecked(NAME_AbortSetup), nullptr);
    }

    // APawn::moveToward 0x000f06ee (pawn slot 0x1e8): steers the pawn to Dest; true on arrival.
    inline UBOOL MoveToward(APawn* P, const FVector& Dest, AActor* Target)
    {
        (void)P;
        (void)Dest;
        (void)Target;
        NOT_DECOMPILED(0x000f06ee);
        return 0;
    }

    // APawn::setMoveTimer 0x000ebfd4: the controller's MoveTimer for a move of MoveSize.
    inline void SetMoveTimer(APawn* P, FLOAT MoveSize)
    {
        (void)P;
        (void)MoveSize;
        NOT_DECOMPILED(0x000ebfd4);
    }

    // the nav point nearest Dest that the pawn can reach from Anchor, within 1200 units, 0x000a6fb0 (an
    // FSortedPathList search).
    inline ANavigationPoint* FindNearestNavPoint(AActor* Searcher, APawn* P, const FVector& Dest, ANavigationPoint* Anchor)
    {
        (void)Searcher;
        (void)P;
        (void)Dest;
        (void)Anchor;
        NOT_DECOMPILED(0x000a6fb0);
        return nullptr;
    }

    // the engine's path search 0x000f651f: the links from Start to End, and the path length, 0 or less for none.
    inline FLOAT FindPath(ANavigationPoint* Start, ANavigationPoint* End, TArray<UReachSpec*>& Path, UBOOL bIgnoreBlocked)
    {
        (void)Start;
        (void)End;
        (void)Path;
        (void)bIgnoreBlocked;
        NOT_DECOMPILED(0x000f651f);
        return 0.f;
    }

    // APawn::ChangeAnimation event 0x000ebb91.
    inline void ChangeAnimation(APawn* P)
    {
        P->eventChangeAnimation();
    }

    // whether a sound still plays on the actor, 0x00072be0 (audio).
    inline UBOOL IsSoundPlaying(AActor* Actor, USound* Sound)
    {
        (void)Actor;
        (void)Sound;
        NOT_DECOMPILED(0x00072be0);
        return 0;
    }

    // AActor::Trigger event 0x00147a9d.
    inline void Trigger(AActor* Actor, AActor* Other, APawn* EventInstigator)
    {
        static FName NAME_Trigger(TEXT("Trigger"), FNAME_Intrinsic);
        struct { AActor* Other; APawn* EventInstigator; } Parms{Other, EventInstigator};
        Actor->ProcessEvent(Actor->FindFunctionChecked(NAME_Trigger), &Parms);
    }

    // AActor::UsedBy event, a CTGame copy at 0x00215f41.
    inline void UsedBy(AActor* Actor, APawn* User)
    {
        static FName NAME_UsedBy(TEXT("UsedBy"), FNAME_Intrinsic);
        struct { APawn* User; } Parms{User};
        Actor->ProcessEvent(Actor->FindFunctionChecked(NAME_UsedBy), &Parms);
    }

    // APawn::SetDodgeStart 0x00206fa4 (name invented): where and when the pawn started dodging.
    inline void SetDodgeStart(APawn* P)
    {
        P->PreDodgeLocation = P->Location;
        P->LastDodgeTime = P->Level->TimeSeconds;
    }

    // 0x000a692e: End when the pawn can reach it from Start, else the first end of End's paths it can reach.
    inline ANavigationPoint* ReachableEndAnchor(ALevelInfo* LevelInfo, ANavigationPoint* Start, ANavigationPoint* End, APawn* P)
    {
        if (Reachable(LevelInfo, Start, End, P, 0))
            return End;
        for (INT i = 0; i < End->PathList.Num(); i++)
            if (Reachable(LevelInfo, Start, End->PathList[i]->End, P, 0))
                return End->PathList[i]->End;
        return nullptr;
    }

    // APawn::DieAgain event, a CTGame copy at 0x00215f87.
    inline void DieAgain(AActor* Actor)
    {
        static FName NAME_DieAgain(TEXT("DieAgain"), FNAME_Intrinsic);
        Actor->ProcessEvent(Actor->FindFunctionChecked(NAME_DieAgain), nullptr);
    }

    // ATurret::ReserveFor event, a CTGame copy at 0x00215fbe.
    inline void ReserveFor(AActor* Actor, APawn* P)
    {
        static FName NAME_ReserveFor(TEXT("ReserveFor"), FNAME_Intrinsic);
        struct { APawn* P; } Parms{P};
        Actor->ProcessEvent(Actor->FindFunctionChecked(NAME_ReserveFor), &Parms);
    }

    // AActor::GetBoneLocation 0x001055e5 (name invented): a skeletal mesh bone's position, else zero.
    inline FVector GetBoneLocation(AActor* Actor, FName Bone, INT Space)
    {
        if (Actor->Mesh && Actor->Mesh->IsA(USkeletalMesh::StaticClass()))
            return static_cast<USkeletalMeshInstance*>(Actor->Mesh->MeshGetInstance(Actor))->GetBonePosition(Bone, Space);
        return FVector(0.f, 0.f, 0.f);
    }

    // AActor::SpawnAttachment event, a CTGame copy at 0x00214a5f.
    inline AActor* SpawnAttachment(AActor* Actor, FName BoneName, UClass* ActorClass, UStaticMesh* Mesh)
    {
        static FName NAME_SpawnAttachment(TEXT("SpawnAttachment"), FNAME_Intrinsic);
        struct { FName BoneName; UClass* ActorClass; UStaticMesh* Mesh; AActor* ReturnValue; } Parms{BoneName, ActorClass, Mesh, nullptr};
        Actor->ProcessEvent(Actor->FindFunctionChecked(NAME_SpawnAttachment), &Parms);
        return Parms.ReturnValue;
    }

    // AActor::DestroyAttachment event, a CTGame copy at 0x00214aba.
    inline void DestroyAttachment(AActor* Actor, FName BoneName)
    {
        static FName NAME_DestroyAttachment(TEXT("DestroyAttachment"), FNAME_Intrinsic);
        struct { FName BoneName; } Parms{BoneName};
        Actor->ProcessEvent(Actor->FindFunctionChecked(NAME_DestroyAttachment), &Parms);
    }

    // APawn::Revive event, a CTGame copy at 0x0021488c.
    inline void Revive(APawn* P)
    {
        static FName NAME_Revive(TEXT("Revive"), FNAME_Intrinsic);
        P->ProcessEvent(P->FindFunctionChecked(NAME_Revive), nullptr);
    }
}
