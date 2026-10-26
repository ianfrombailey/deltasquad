    // 0x000fdc2b. CT's name.
    virtual UBOOL WantsLedgeCheck();
    // 0x000fd43b. CT's name. a pawn that may fall off ledges only stops when told to; stopping ends the move.
    virtual UBOOL StopAtLedge();
    // 0x0011357e
    void eventMayFall()
    {
        if (IsProbing(FName(NAME_MayFall)))
            ProcessEvent(FindFunctionChecked(FName(NAME_MayFall)), nullptr);
    }
    // 0x001135e8
    UBOOL eventNotifyLanded(FVector HitNormal)
    {
        struct { FVector HitNormal; UBOOL ReturnValue; } Parms{HitNormal, 0};
        if (IsProbing(FName(NAME_NotifyLanded)))
            ProcessEvent(FindFunctionChecked(FName(NAME_NotifyLanded)), &Parms);
        return Parms.ReturnValue;
    }
    // 0x00129a64
    UBOOL eventNotifyPhysicsVolumeChange(APhysicsVolume* NewVolume)
    {
        struct { APhysicsVolume* NewVolume; UBOOL ReturnValue; } Parms{NewVolume, 0};
        if (IsProbing(FName(NAME_NotifyPhysicsVolumeChange)))
            ProcessEvent(FindFunctionChecked(FName(NAME_NotifyPhysicsVolumeChange)), &Parms);
        return Parms.ReturnValue;
    }
    // 0x00129ae9
    UBOOL eventNotifyHeadVolumeChange(APhysicsVolume* NewVolume)
    {
        struct { APhysicsVolume* NewVolume; UBOOL ReturnValue; } Parms{NewVolume, 0};
        if (IsProbing(FName(NAME_NotifyHeadVolumeChange)))
            ProcessEvent(FindFunctionChecked(FName(NAME_NotifyHeadVolumeChange)), &Parms);
        return Parms.ReturnValue;
    }
    // 0x00070cad. CT's name.
    virtual UBOOL LocalPlayerController() { return 0; }
    // 0x000df614. as the actor's, on the pawn's animation.
    void StartAnimPoll() override;
    // 0x000dee6f
    UBOOL CheckAnimFinished(INT Channel) override;
    // 0x000fd413. CT's name.
    virtual UBOOL AppearsDead() const;
    // 0x00100d7f. CT's name.
    virtual UBOOL IsAvailable() const;
    // 0x00100d8a. CT's name. someone targets the pawn, or the controller has a live enemy.
    virtual UBOOL InCombat() const;
    // 0x00011074. CT's name. does nothing.
    virtual void CheckHearSound(AActor* SoundMaker, USound* Sound, INT Flags) {}
    // 0x001025f8. CT's name. when the game has deaf enemies, a pawn with relation 0 towards team 1 hears nothing.
    UBOOL CanHear(UStimulus* Stimulus);
    // 0x00100692. CT's name.
    UBOOL CanHear(const FVector& NoiseLoc, FLOAT Loudness, FLOAT Range, FLOAT MaxRange, APawn* NoiseMaker);
    // 0x0011083d
    void eventNotifyJumpApex()
    {
        static FName NAME_NotifyJumpApex(TEXT("NotifyJumpApex"), FNAME_Intrinsic);
        ProcessEvent(FindFunctionChecked(NAME_NotifyJumpApex), nullptr);
    }
