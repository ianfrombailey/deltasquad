#include "CTGamePrivate.h"

using namespace CTGame;

// 0x00201f11
UBOOL ACTMarker::Initiate(APawn* Instigator)
{
    if (!Super::Initiate(Instigator))
        return 0;
    for (INT i = 0; i < TotalParticipants; i++)
    {
        if (APawn* Member = Participants[i].Member)
        {
            ACTBot* Bot = static_cast<ACTBot*>(Member->Controller);
            Bot->GestureGoals->Clear();
            Bot->SetMarkerStatePriority(1.f, 0);
        }
    }
    return 1;
}

void ACTMarker::MemberKilled(APawn* Victim, AController* Killer, UClass* DamageType)
{
    if (!bMarkerActive)
        return;
    if (Participants[0].Member == Victim)
    {
        if (bComplete)
            CompleteMarker();
        else
            CancelMarker(nullptr);
        return;
    }
    if (!Squad)
        return;
    for (INT i = 1; i < TotalParticipants; i++)
    {
        if (Participants[i].Member == Victim)
        {
            RemoveParticipant(i);
            Participants[i].Member = nullptr;
        }
    }
    if (ACTBot* Bot = Cast<ACTBot>(Victim->Controller))
        Bot->GetStateObject(UStateMarker::StaticClass(), 1)->ClearGoals();
}

// 0x00202273
void ACTMarker::execMemberKilled(FFrame& Stack, RESULT_DECL)
{
    P_GET_OBJECT(APawn, Victim);
    P_GET_OBJECT(AController, Killer);
    P_GET_OBJECT(UClass, DamageType);
    P_FINISH;
    MemberKilled(Victim, Killer, DamageType);
}

UBOOL ACTMarker::CancelMarker(APawn* Instigator)
{
    static FName NAME_Disabled(TEXT("Disabled"), FNAME_Intrinsic);
    static FName NAME_Enabled(TEXT("Enabled"), FNAME_Intrinsic);
    // a player cancels only while the marker is underway (action 2)
    if (!bMarkerActive || (eventCurrentMarkerAction() != 2 && Instigator))
        return 0;
    ACTSquadNative* CTSquad = static_cast<ACTSquadNative*>(Squad);
    if (InitiateStance)
        CTSquad->ChangeStance(UStancePreviousOrder::StaticClass(), 0, nullptr);
    OnCancel(Instigator);
    if (Instigator)
    {
        Squad->RemoveVoiceLinesRegardingSubject(this);
        if (Level->TimeSeconds - Squad->LastRecallTime > 0.05f)
            Squad->AddVoiceLineWithTimeout(Squad->SquadLeader, CancelCue, this, 2.f, 4.f);
    }
    APawn* Leader = Participants[0].Member;
    if (!Leader->AppearsDead())
    {
        // cue 98 for a cancel within a second of activating
        const BYTE Cue = !Instigator || Level->TimeSeconds - LastActivateTime >= 1.f ? CancelConfirmCue : 98;
        Squad->AddVoiceLine(Leader, Cue, this, -1.f);
    }
    FinishMarker();
    CTSquad->RemoveAssignmentsByOwnerAll(this);
    if (!IsInState(NAME_Disabled))
        GotoState(NAME_Enabled);
    EnableAlternates(1);
    return 1;
}

UBOOL ACTMarker::FailMarker(APawn* Instigator)
{
    static FName NAME_Enabled(TEXT("Enabled"), FNAME_Intrinsic);
    if (!bMarkerActive)
        return 0;
    if (eventCurrentMarkerAction() != 2 && Instigator)
        return 0;
    OnCancel(Instigator);
    Squad->RemoveVoiceLinesRegardingSubject(this);
    // the squad member that failed says so; the cue's speaker is the instigator, null for none
    Squad->AddVoiceLine(Instigator, 0x5e, nullptr, -1.f);
    FinishMarker();
    static_cast<ACTSquadNative*>(Squad)->RemoveAssignmentsByOwnerAll(this);
    GotoState(NAME_Enabled);
    EnableAlternates(1);
    return 1;
}

void ACTMarker::UnderwayCallback()
{
    for (INT i = 0; i < TotalParticipants; i++)
    {
        APawn* Member = Participants[i].Member;
        if (!Member)
            continue;
        ACTBot* Bot = static_cast<ACTBot*>(Member->Controller);
        Bot->CanDodgeNow = 0;
        Bot->EnableBotCombat(0);
        Bot->SetFocus(Bot->Pawn);
        Member->bDisallowPainAnims = 1;
    }
}

void ACTBot::EnableBotCombat(UBOOL bEnable)
{
    if (!bEnable)
    {
        if (bBotCombatEnabled)
            StopShooting();
    }
    else
    {
        CanReloadNow = 1;
    }
    bBotCombatEnabled = bEnable;
}
