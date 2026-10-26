#include <cfloat>

#include "EngineClasses.h"

UBOOL AController::AppearsDead() const
{
    return Pawn->AppearsDead();
}

UBOOL AController::IsAvailable() const
{
    return Pawn->IsAvailable();
}

UBOOL AController::InCombat() const
{
    return Pawn->TargetedByCount || (Enemy && Enemy->IsValidEnemy());
}

USound* APawn::PlayOwnedCue(BYTE Cue, FLOAT MinInterval)
{
    USound* Sound = GetSoundFromCue(Cue, MinInterval, 1);
    const INT Flags = Controller && Controller->InCombat() ? 0x200 : 0;
    if (Sound)
    {
        MostRecentCue = Cue;
        PlayOwnedSound(Sound, Flags);
    }
    return Sound;
}

// 0x000ed988
void APawn::execPlayOwnedCue(FFrame& Stack, RESULT_DECL)
{
    P_GET_BYTE(Cue);
    P_GET_FLOAT_OPTX(MinTriggerInterval, -1.f);
    P_FINISH;
    *static_cast<USound**>(Result) = PlayOwnedCue(Cue, MinTriggerInterval);
}

USquadStance* ASquad::GetStanceParams() const
{
    return static_cast<USquadStance*>(Stance->GetDefaultObject());
}

APawn* ASquad::GetMember(UClass* Class) const
{
    for (INT i = 0; i < SquadMembers.Num(); i++)
    {
        APawn* Pawn = SquadMembers[i].Pawn;
        if (Pawn && (Pawn->IsA(Class) || !Class))
            return Pawn;
    }
    return nullptr;
}

APawn* ASquad::GetMember(BYTE MovementRole) const
{
    for (INT i = 0; i < SquadMembers.Num(); i++)
        if (SquadMembers[i].MovementRole == MovementRole)
            return SquadMembers[i].Pawn;
    return nullptr;
}

namespace
{
    // 0x000f81ec. name invented.
    UBOOL IsMemberAlive(APawn* Pawn)
    {
        return Pawn && !Pawn->IsDead();
    }
}

INT ASquad::CountAliveMembers(UBOOL bIncludeLeader) const
{
    INT Count = 0;
    for (INT i = bIncludeLeader ? 0 : 1; i < SquadMembers.Num(); i++)
        if (IsMemberAlive(SquadMembers[i].Pawn))
            Count++;
    return Count;
}

APawn* ASquad::GetClosestSquadMemberTo(const FVector& Location, APawn* Exclude, UBOOL bIncludeLeader, UBOOL bAvailableOnly, FLOAT MaxDist)
{
    APawn* Best = nullptr;
    FLOAT BestDistSq = MaxDist * MaxDist;
    for (INT i = bIncludeLeader ? 0 : 1; i < SquadMembers.Num(); i++)
    {
        APawn* Pawn = SquadMembers[i].Pawn;
        if (!Pawn || Pawn == Exclude || Pawn->AppearsDead())
            continue;
        if (bAvailableOnly && !Pawn->Controller->IsAvailable())
            continue;
        const FLOAT DistSq = (Pawn->Location - Location).SizeSquared();
        if (DistSq < BestDistSq)
        {
            BestDistSq = DistSq;
            Best = Pawn;
        }
    }
    return Best;
}

UBOOL ASquad::WithinTetherLimits(const FVector& Location, AActor* Anchor, FLOAT Priority)
{
    if (!Anchor)
        return 1;
    const FLOAT DistSq = (Anchor->Location - Location).SizeSquared();
    if (Priority <= TetherHighPriority && (Priority <= TetherLowPriority || TetherHPActivateRadiusSqr <= DistSq))
        return DistSq < TetherLPActivateRadiusSqr;
    return 1;
}

UBOOL ASquad::IsRedundantCue(APawn* Member, BYTE Cue, UObject* Subject)
{
    if (Subject)
    {
        for (INT i = 0; i < VoiceLines.Num(); i++)
        {
            const FSquadVoiceLine& Line = VoiceLines[i];
            if (Line.Member == Member && Line.Cue == Cue && Line.Subject == Subject && Level->TimeSeconds < Line.TimeMustPlayBy)
                return 1;
        }
    }
    if (CurrentSound && Member->GetSoundFromCue(Cue, -1.f, 0) == CurrentSound)
        return 1;
    return 0;
}

USoundBanter* ASquad::FindBanter(APawn* Member, BYTE Cue)
{
    for (INT i = 0; i < PotentialBanter.Num(); i++)
    {
        USoundBanter* Banter = PotentialBanter[i];
        if (!Banter || Banter->Used || Banter->Cue != Cue || !Member->GetClass()->IsChildOf(Banter->PawnClass))
            continue;
        // battle context 1 only plays in battle, 2 only out of it
        if (Banter->BattleContext == 2 && bInBattle)
            continue;
        if (!bInBattle && Banter->BattleContext == 1)
            continue;
        if (appRand() * (1.f / 32767.f) < Banter->Likelihood)
            return Banter;
    }
    return nullptr;
}

UBOOL ASquad::AddBanter(USoundBanter* Banter, UObject* Subject)
{
    for (INT i = 0; i < Banter->Lines.Num(); i++)
    {
        if (Banter->Lines[i].PawnClass)
        {
            APawn* Speaker = GetMember(Banter->Lines[i].PawnClass);
            if (!Speaker || Speaker->eventIsDeadOrIncapacitated())
                return 0;
        }
    }
    Banter->Used = 1;
    for (INT i = 0; i < Banter->Lines.Num(); i++)
    {
        const FBanterLine& Line = Banter->Lines[i];
        AddVoiceLine(Line.PawnClass ? GetMember(Line.PawnClass) : nullptr, Line.Sound, Subject, -1.f);
    }
    return 1;
}

void ASquad::AddCueLine(APawn* Member, BYTE Cue, UObject* Subject, FLOAT TriggerInterval, FLOAT TimeMustPlayBy)
{
    FSquadVoiceLine& Line = VoiceLines[VoiceLines.Add()];
    Line.Member = Member;
    Line.Cue = Cue;
    Line.TriggerInterval = TriggerInterval;
    Line.Sound = nullptr;
    Line.Subject = Subject;
    Line.TimeMustPlayBy = TimeMustPlayBy;
    if (!CurrentSoundID)
        NextVoiceUpdateTime = Level->TimeSeconds;
}

void ASquad::AddVoiceLine(APawn* Member, USound* Sound, UObject* Subject, FLOAT Delay)
{
    FSquadVoiceLine& Line = VoiceLines[VoiceLines.Add()];
    Line.Member = Member;
    Line.Cue = 0;
    // port: the xbox leaves TriggerInterval as whatever was on the stack
    Line.TriggerInterval = 0.f;
    Line.Sound = Sound;
    Line.Subject = Subject;
    Line.TimeMustPlayBy = Delay >= 0.f ? Level->TimeSeconds + Delay : FLT_MAX;
}

UBOOL ASquad::AddVoiceLine(APawn* Member, BYTE Cue, UObject* Subject, FLOAT TriggerInterval)
{
    if (IsRedundantCue(Member, Cue, Subject))
        return 0;
    USoundBanter* Banter = FindBanter(Member, Cue);
    if (!Banter || !AddBanter(Banter, Subject))
        AddCueLine(Member, Cue, Subject, TriggerInterval, FLT_MAX);
    return 1;
}

UBOOL ASquad::AddVoiceLineWithTimeout(APawn* Member, BYTE Cue, UObject* Subject, FLOAT Timeout, FLOAT TriggerInterval)
{
    if (IsRedundantCue(Member, Cue, Subject))
        return 0;
    USoundBanter* Banter = FindBanter(Member, Cue);
    if (!Banter || !AddBanter(Banter, Subject))
        AddCueLine(Member, Cue, Subject, TriggerInterval, Level->TimeSeconds + Timeout);
    return 1;
}
