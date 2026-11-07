    // 0x0021b373
    void OnResume() override;
    // 0x0021b395. the goals stop once the manuever time passes.
    UBOOL UpdatePre(FLOAT DeltaTime) override;
    // 0x0021c077. blocks with the shield, dodges and swats droids.
    UBOOL ProcessStimulus(UStimulus* Stimulus) override;
    // 0x0021b3c9. the pawn can only walk in this state.
    UBOOL OnActivate() override;
    // 0x0021b4bb
    UBOOL OnShutdown() override;
    // 0x0021b4f2
    void UpdateSelf(FLOAT DeltaTime) override;
