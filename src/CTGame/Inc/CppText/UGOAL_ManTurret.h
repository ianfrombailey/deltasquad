    UGOAL_ManTurret() = default;
    // 0x00216004. reserves the turret's spot and lets the pawn pass through others; a squad member is made
    // invulnerable while on it.
    void OnActivate() override;
    // 0x00216105
    void Deactivate() override;
    // 0x002161ee. plays the mount or dismount sequence once the turret is reset.
    BYTE PreUpdate(FLOAT DeltaTime) override;
    // 0x00216164. the turret is used once the sequence ran.
    BYTE UpdateSelf(FLOAT DeltaTime) override;
    // 0x0021fa45
    UGOAL_ManTurret(ATurret* InTurret, UBOOL bInActivate)
    {
        Turret = InTurret;
        Activate = bInActivate;
    }
