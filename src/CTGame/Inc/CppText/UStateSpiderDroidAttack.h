    // 0x0021d79d. a nearby explosion in front of the droid makes it block.
    UBOOL ProcessStimulus(UStimulus* Stimulus) override;
    // 0x0021ccf4. finds the attached scanner.
    UBOOL OnActivate() override;
    // 0x0021ccdd
    UBOOL OnShutdown() override;
    // 0x0021dbe2. blinks.
    UBOOL UpdatePre(FLOAT DeltaTime) override;
    // 0x0021cdf9
    void UpdateSelf(FLOAT DeltaTime) override;
