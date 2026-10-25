    // 0x00032743
    UBOOL IsAPawn() override { return 1; }
    // 0x000eb641
    APawn* GetPlayerPawn() const override;
    // 0x000ed673, a jump to 0x00179c7f. takes the pawn out of a list in globals at 0x004ab448.
    void PostScriptDestroyed() override;
    // 0x000eb755
    UBOOL ShouldTrace(AActor* SourceActor, DWORD TraceFlags) override;
    // 0x000ebc36. hurt pawns (health level below 2) limp when health affects gameplay.
    UBOOL UseWoundedAnims() { return HealthAffectsGameplay && HealthLevel < 2; }
    // 0x0011a057
    void physFalling(FLOAT DeltaTime, INT Iterations) override;
    // 0x00112cfd
    UBOOL physRootMotion(FLOAT DeltaTime) override;
    // 0x0012c059. the controller hears about the bump first.
    void NotifyBumpEx(AActor* Other) override;
    // 0x000f059e. a controller that handles AnimEnd gets it instead of the pawn.
    void NotifyAnimEnd(INT Channel) override;
    // 0x0012c908. also tracks the head volume and tells the controller.
    void SetZone(UBOOL bTest, UBOOL bForceRefresh) override;
    // 0x00129ce3
    void eventHeadVolumeChange(APhysicsVolume* NewHeadVolume)
    {
        if (IsProbing(FName(NAME_HeadVolumeChange)))
        {
            struct { APhysicsVolume* NewHeadVolume; } Parms{NewHeadVolume};
            ProcessEvent(FindFunctionChecked(FName(NAME_HeadVolumeChange)), &Parms);
        }
    }
    // 0x000eb673. CT's name. no health left, and not merely incapacitated.
    virtual UBOOL IsDead() const;
    // 0x000326c2. CT's name. under one point of health, so dead or incapacitated.
    virtual UBOOL AppearsDead() const { return Health < 1.f; }
    // 0x000cbcf2. CT's name.
    UBOOL IsIncapacitated() const { return bIncapacitated && Health < 1.f; }
    // 0x000eb6f0. CT's name. the team of the player replication info, else TeamIndex; 255 for none.
    INT GetTeamIndex() const;
    // 0x000ebe1c. CT's name. what the pawn's team thinks of the other team; 0 when either has no team.
    BYTE GetRelationTowards(INT OtherTeam) const;
    // 0x000ed765. CT's name. 1 towards nobody.
    BYTE GetRelationTowards(const APawn* Other) const;
    // 0x000ed58c. CT's name. the audio table's sound for the cue, unless one played for the cue under MinInterval
    // seconds ago; bMarkPlayed records it as played now.
    USound* GetSoundFromCue(BYTE Cue, FLOAT MinInterval, UBOOL bMarkPlayed);
    // 0x000cbcad
    UBOOL eventIsDeadOrIncapacitated()
    {
        static FName NAME_IsDeadOrIncapacitated(TEXT("IsDeadOrIncapacitated"), FNAME_Intrinsic);
        struct { UBOOL ReturnValue; } Parms{0};
        ProcessEvent(FindFunctionChecked(NAME_IsDeadOrIncapacitated), &Parms);
        return Parms.ReturnValue;
    }
    // 0x00202d5d
    void eventBleedOut()
    {
        ProcessEvent(FindFunctionChecked(FName(NAME_BleedOut)), nullptr);
    }
    // 0x000fd80b. CT's name. alive and not on a squad marker.
    UBOOL IsAvailable() const { return !AppearsDead() && !SquadMarker; }
    // 0x00143359. CT's name.
    ANavigationPoint* GetAnchor() override;
    // 0x000ed615. CT's name. plays the cue's sound for everyone but the owner, as speech while the controller is in combat.
    USound* PlayOwnedCue(BYTE Cue, FLOAT MinInterval);
    // 0x0011481c. CT's name.
    void processHitWall(const FVector& HitNormal, AActor* HitActor, BYTE Unknown) override;
    // 0x00117cb4. CT's name.
    void processLanded(const FVector& HitNormal, AActor* HitActor, FLOAT RemainingTime, INT Iterations) override;
    // 0x00118f43. CT's name.
    void startSwimming(FVector OldLocation, FVector OldVelocity, FLOAT TimeTick, FLOAT RemainingTime, INT Iterations);
    // 0x00113708
    void eventModifyVelocity(FLOAT DeltaTime, FVector OldVelocity)
    {
        if (IsProbing(FName(NAME_ModifyVelocity)))
        {
            struct { FLOAT DeltaTime; FVector OldVelocity; } Parms{DeltaTime, OldVelocity};
            ProcessEvent(FindFunctionChecked(FName(NAME_ModifyVelocity)), &Parms);
        }
    }
