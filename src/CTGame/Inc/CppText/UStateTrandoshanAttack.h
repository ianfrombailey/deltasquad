    // 0x0021e4a6. a group 10 stimulus cuts a sleep short.
    UBOOL ProcessStimulus(UStimulus* Stimulus) override;
    // 0x0021e4e9. leaves a cover the pawn has moved away from.
    void OnResume() override;
    // 0x0021e578
    UBOOL OnActivate() override;
    // 0x0021e47d
    UBOOL OnShutdown() override;
    // 0x0021e730
    void UpdateSelf(FLOAT DeltaTime) override;
