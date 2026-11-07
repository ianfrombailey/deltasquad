    // 0x002193f5
    UBOOL ProcessStimulus(UStimulus* Stimulus) override;
    // 0x00218e6c
    UBOOL OnActivate() override;
    // 0x0021a5e3. the same code as UStateAttack's OnShutdown.
    UBOOL OnShutdown() override;
    // 0x00218f3e
    void UpdateSelf(FLOAT DeltaTime) override;
