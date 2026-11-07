    UGOAL_Shoot() = default;
    // 0x002073c6. the shot count doubles as the time (-2 fires until stopped).
    explicit UGOAL_Shoot(INT InNumShots)
    {
        Time = (FLOAT)InNumShots;
        NumShots = InNumShots;
    }
    // 0x00226e2d. a burst for this long.
    explicit UGOAL_Shoot(FLOAT InTime)
    {
        Time = InTime;
        NumShots = -2;
    }
    // 0x002073ea
    UGOAL_Shoot(FLOAT InTime, INT InNumShots)
    {
        Time = InTime;
        NumShots = InNumShots;
    }
    // 0x00216fb9. NumShots -2 is the weapon's burst, or its whole clip for squad stance 4; Time below -1 lasts as
    // long as the shots take. Time -1 never ends the shooting.
    void OnActivate() override;
    // 0x00217083
    void Deactivate() override;
    // 0x002170b6. while the enemy is valid, the time lasts and shots are left.
    BYTE UpdateSelf(FLOAT DeltaTime) override;
