#include "EngineClasses.h"
#include "UnEngineGlobals.h"

UStimulus::StimulusParams UStimulus::Params[27] =
{
    { 2, 0.f, 0.f, 1.f, 0.f, 0.f, { 0x00, 0x00, 0x00, 0xff }, TEXT("Invalid"), 0 },
    { 0, 1.f, 1024.f, 2048.f, 0.43f, 0.15f, { 0x00, 0x00, 0xff, 0xff }, TEXT("WeaponFireDefault"), 1 },
    { 0, 0.4f, 512.f, 1024.f, 0.44f, 0.12f, { 0x00, 0x00, 0x40, 0xff }, TEXT("WeaponFireQuiet"), 1 },
    { 1, 0.5f, 0.f, 1024.f, 0.4f, 0.25f, { 0x00, 0xc0, 0xff, 0xff }, TEXT("WeaponHitDefault"), 1 },
    { 2, 0.7f, 512.f, 1024.f, 0.48f, 0.3f, { 0xff, 0x00, 0x00, 0xff }, TEXT("CharacterNoiseDefault"), 0 },
    { 2, 0.3f, 64.f, 128.f, 0.56f, 0.f, { 0xff, 0x00, 0x00, 0xff }, TEXT("FootstepSoft"), 4 },
    { 2, 0.6f, 256.f, 800.f, 0.55f, 0.f, { 0xff, 0x00, 0x00, 0xff }, TEXT("FootstepLoud"), 4 },
    { 3, 0.8f, 0.f, 1500.f, 0.35f, 0.15f, { 0x00, 0xff, 0x00, 0xff }, TEXT("Stunned"), 1 },
    { 4, 1.f, 1024.f, 1536.f, 0.5f, 0.3f, { 0xff, 0xff, 0xff, 0xff }, TEXT("ExplosionDefault"), 1 },
    { 17, 1.f, 1536.f, 2560.f, 0.52f, 0.52f, { 0xff, 0xff, 0xff, 0xff }, TEXT("ExplosionLarge"), 1 },
    { 5, 0.4f, 512.f, 768.f, 0.56f, 0.5f, { 0x00, 0xff, 0xff, 0xff }, TEXT("GrenadeBounceDefault"), 1 },
    { 6, 1.f, 1024.f, 2560.f, 0.38f, 0.35f, { 0xff, 0x00, 0xff, 0xff }, TEXT("DiedDefault"), 2 },
    { 6, 0.1f, 512.f, 2048.f, 0.3f, 0.35f, { 0x80, 0x00, 0x80, 0xff }, TEXT("DiedQuiet"), 2 },
    { 7, 1.f, 512.f, 1024.f, 0.5f, 0.f, { 0xff, 0x00, 0xff, 0xff }, TEXT("DoorBreach"), 0 },
    { 17, 1.f, 2048.f, 3072.f, 0.52f, 0.52f, { 0xff, 0xff, 0xff, 0xff }, TEXT("DemolitionExplode"), 3 },
    { 4, 1.f, 1024.f, 2048.f, 0.52f, 0.52f, { 0xff, 0xff, 0xff, 0xff }, TEXT("ProxMineExplode"), 3 },
    { 18, 0.9f, 512.f, 1024.f, 0.9f, 0.9f, { 0xff, 0xff, 0xff, 0xff }, TEXT("MineChirp"), 1 },
    { 4, 1.f, 2048.f, 3072.f, 0.52f, 0.52f, { 0xff, 0xff, 0xff, 0xff }, TEXT("JetpackExplosion"), 3 },
    { 8, 0.f, 0.f, 0.f, 0.2f, 0.2f, { 0x00, 0x00, 0x00, 0xff }, TEXT("Reloading"), 1 },
    { 9, 0.f, 0.f, 0.f, 0.47f, 0.2f, { 0x00, 0x00, 0x00, 0xff }, TEXT("Flashlight"), 1 },
    { 10, 0.f, 0.f, 0.f, 0.52f, 0.2f, { 0x00, 0x00, 0x00, 0xff }, TEXT("Damaged"), 1 },
    { 11, 0.5f, 512.f, 1280.f, 0.5f, 0.f, { 0x00, 0x00, 0x00, 0xff }, TEXT("EnemySpotted"), 0 },
    { 12, 0.f, 0.f, 0.f, 0.99f, 0.99f, { 0x00, 0x00, 0x00, 0xff }, TEXT("Triggered"), 1 },
    { 13, 0.f, 0.f, 0.f, 0.46f, 0.15f, { 0x00, 0x00, 0x00, 0xff }, TEXT("Bumped"), 1 },
    { 14, 0.f, 0.f, 0.f, 0.43f, 0.15f, { 0x00, 0x00, 0xff, 0xff }, TEXT("Targeted"), 1 },
    { 15, 0.f, 0.f, 0.f, 0.3f, 0.f, { 0x00, 0x00, 0x00, 0xff }, TEXT("LostEnemy"), 0 },
    { 16, 0.f, 0.f, 0.f, 0.3f, 0.f, { 0x00, 0x00, 0x00, 0xff }, TEXT("KilledSomeone"), 1 },
};

UStimulus::UStimulus(BYTE InType, const FVector& InLocation, APawn* InInstigator, AActor* InSubject, INT InTeamIndex)
{
    StimType = InType;
    Location = InLocation;
    RefCount = 0;
    Instigator = InInstigator;
    Subject = InSubject;
    TeamIndex = InTeamIndex;
}

void UStimulus::PostToWorld()
{
    UGameEngine* GameEngine = Cast<UGameEngine>(GEngine);
    for (AController* C = GameEngine->GLevel->GetLevelInfo()->ControllerList; C; C = C->nextController)
        if (C->Pawn && C->Pawn != Instigator && C->CanHear(this))
            PostToIndividual(C);
}

UBOOL UStimulus::IsHostile(APawn* Pawn) const
{
    return Pawn && Pawn->GetRelationTowards(TeamIndex) == 0;
}

void UStimulus::PostToIndividual(AActor* Actor)
{
    Actor->ReceiveStimulus(this);
}

// 0x000c5027
void UStimulus::execGroup(FFrame& Stack, RESULT_DECL)
{
    P_FINISH;
    *static_cast<BYTE*>(Result) = static_cast<BYTE>(Group());
}

UStimulus* AActor::PostStimulusToWorld(BYTE Type, const FVector& InLocation)
{
    // NM_Client
    if (Level->NetMode == 3 || Level->Game->bDeafAI)
        return nullptr;
    UStimulus* Stimulus = GenerateStimulus(Type, InLocation);
    Stimulus->PostToWorld();
    if (!Stimulus->RefCount)
    {
        delete Stimulus;
        return nullptr;
    }
    return Stimulus;
}

UStimulus* AActor::PostStimulusToIndividual(BYTE Type, AActor* Actor)
{
    // NM_Client
    if (Level->NetMode == 3 || !Actor)
        return nullptr;
    UStimulus* Stimulus = GenerateStimulus(Type);
    if (!Stimulus)
        return nullptr;
    Stimulus->PostToIndividual(Actor);
    if (!Stimulus->RefCount)
    {
        delete Stimulus;
        return nullptr;
    }
    return Stimulus;
}

// 0x0010a6b0
void AActor::execPostStimulusToIndividual(FFrame& Stack, RESULT_DECL)
{
    P_GET_BYTE(Type);
    P_GET_OBJECT(AActor, Actor);
    P_FINISH;
    PostStimulusToIndividual(Type, Actor);
}

// 0x0010a5e0
void AActor::execPostStimulusToWorld(FFrame& Stack, RESULT_DECL)
{
    P_GET_BYTE(Type);
    P_FINISH;
    PostStimulusToWorld(Type, Location);
}

UStimulus* AActor::GenerateStimulus(BYTE Type, const FVector& InLocation)
{
    return new(GetOuter()) UStimulus(Type, InLocation, Instigator, this, Instigator ? Instigator->GetTeamIndex() : 0);
}

UStimulus* APawn::GenerateStimulus(BYTE Type, const FVector& InLocation)
{
    APawn* Source = Instigator ? Instigator : this;
    return new(GetOuter()) UStimulus(Type, InLocation, Source, this, Source->GetTeamIndex());
}

void APawn::ReceiveStimulus(UStimulus* Stimulus)
{
    if (Controller)
        Controller->ReceiveStimulus(Stimulus);
}

UBOOL AController::CanHear(UStimulus* Stimulus)
{
    if (Level->Game->bDeafEnemies && !Pawn->GetRelationTowards(1))
        return 0;
    const UStimulus::StimulusParams& P = UStimulus::Params[Stimulus->StimType];
    return CanHear(Stimulus->Location, P.Volume, P.Range, P.MaxRange, Stimulus->Instigator);
}

// past Range the heard loudness is (Dist - Range) * Loudness / (MaxRange - Range), which grows with distance
UBOOL AController::CanHear(const FVector& NoiseLoc, FLOAT Loudness, FLOAT Range, FLOAT MaxRange, APawn* NoiseMaker)
{
    if (NoiseMaker && (Pawn->bSameZoneHearing || Pawn->bAdjacentZoneHearing))
    {
        const UBOOL bSameZone = Pawn->bSameZoneHearing && Pawn->Region.Zone == NoiseMaker->Region.Zone;
        // the zone bit is a 32-bit shift sign-extended to 64 bits, so zones 32 to 63 test zones 0 to 31
        const QWORD ZoneBit = static_cast<QWORD>(static_cast<SQWORD>(1 << (NoiseMaker->Region.ZoneNumber & 31)));
        const UBOOL bAdjacentZone = Pawn->bAdjacentZoneHearing &&
            (XLevel->Model->Zones[Pawn->Region.ZoneNumber].Connectivity & ZoneBit) != 0;
        if (!bSameZone && !bAdjacentZone)
            return 0;
    }
    const FLOAT Dist = (NoiseLoc - Pawn->Location).Size();
    if (Range > Dist && Loudness > Pawn->HearingThreshold)
        return 1;
    return MaxRange > Dist && (Dist - Range) * Loudness / (MaxRange - Range) > Pawn->HearingThreshold;
}
