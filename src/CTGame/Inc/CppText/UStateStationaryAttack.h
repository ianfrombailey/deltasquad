    // 0x00226dc7
    void OnResume() override { ClearGoals(); }
    // 0x0021dca6. reserves the closest cover within 100 units.
    UBOOL OnActivate() override;
    // 0x0021dd9c. shared with UStateWookieeAttack.
    UBOOL OnShutdown() override;
    // 0x0021ddb5
    void UpdateSelf(FLOAT DeltaTime) override;
