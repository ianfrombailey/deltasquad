    // 0x00217f4b
    void UpdateSelf(FLOAT DeltaTime) override;
    // 0x0021a5e3. shared by the attack states that have nothing more to shut down.
    UBOOL OnShutdown() override { return UStateAbstractAttack::OnShutdown(); }
