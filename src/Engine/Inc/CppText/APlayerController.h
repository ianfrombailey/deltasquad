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
