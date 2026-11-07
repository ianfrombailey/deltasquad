    // 0x0021b1e2
    UBOOL ProcessStimulus(UStimulus* Stimulus) override;
    // 0x0021a5ec
    UBOOL OnActivate() override;
    // 0x0021a5e3. the same code as UStateAttack's OnShutdown.
    UBOOL OnShutdown() override;
    // 0x0021ab00
    void UpdateSelf(FLOAT DeltaTime) override;
    // 0x0021a6c4. CT's name. jumps to the nearer perch or jump dest.
    void DoDefensiveJump();
