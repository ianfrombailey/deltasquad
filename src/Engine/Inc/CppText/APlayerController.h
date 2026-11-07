    // 0x00032743
    UBOOL IsAPlayerController() override { return 1; }
    // 0x00100860. frees the input and cheat objects.
    void PostScriptDestroyed() override;
    // 0x000fdc07. whether a local viewport plays this controller.
    UBOOL LocalPlayerController() override;
    // 0x000fd421. CT's name. only while walking or crouched.
    UBOOL WantsLedgeCheck() override;
    // 0x00070cad. CT's name.
    UBOOL StopAtLedge() override { return 0; }
    // 0x000e903b. CT's name.
    void CheckHearSound(AActor* SoundMaker, USound* Sound, INT Flags) override;
    // 0x00100cd7. CT's name. a player's anchor within reach counts as its occupied node.
    void SetAnchor(ANavigationPoint* NewAnchor) override;
    // 0x0010012f. follows RealViewTarget's pawn or view target and tells the client about a change.
    AActor* GetViewTarget() override;
    // 0x000fd69d
    void eventClientSetViewTarget(AActor* A)
    {
        static FName NAME_ClientSetViewTarget(TEXT("ClientSetViewTarget"), FNAME_Intrinsic);
        struct { AActor* A; } Parms{A};
        ProcessEvent(FindFunctionChecked(NAME_ClientSetViewTarget), &Parms);
    }
    // 0x00100891. CT's name. turns by the input, adds a weapon's recoil, then the view shake and flash events.
    void UpdateRotation(FLOAT DeltaTime, FLOAT MaxPitch);
    // 0x000fd72d
    void eventViewShake(FLOAT DeltaTime)
    {
        static FName NAME_ViewShake(TEXT("ViewShake"), FNAME_Intrinsic);
        struct { FLOAT DeltaTime; } Parms{DeltaTime};
        ProcessEvent(FindFunctionChecked(NAME_ViewShake), &Parms);
    }
    // 0x000fd6e3
    void eventViewFlash(FLOAT DeltaTime)
    {
        static FName NAME_ViewFlash(TEXT("ViewFlash"), FNAME_Intrinsic);
        struct { FLOAT DeltaTime; } Parms{DeltaTime};
        ProcessEvent(FindFunctionChecked(NAME_ViewFlash), &Parms);
    }
