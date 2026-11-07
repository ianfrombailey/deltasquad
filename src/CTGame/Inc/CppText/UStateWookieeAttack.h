    // 0x00220485. a stimulus in group 0 or 14 from an enemy pawn within 2000 units makes the bot dodge.
    UBOOL ProcessStimulus(UStimulus* Stimulus) override;
    // 0x0021fe48
    UBOOL OnActivate() override;
    // 0x0021dd9c. shared with UStateStationaryAttack.
    UBOOL OnShutdown() override;
    // 0x0021ff40
    void UpdateSelf(FLOAT DeltaTime) override;
