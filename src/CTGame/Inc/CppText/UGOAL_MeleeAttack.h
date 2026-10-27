    // 0x00216514. follows the target within melee range.
    void OnActivate() override;
    // 0x0021650f
    void Deactivate() override { UGoalObject::Deactivate(); }
    // 0x002165ab. attacks while in range and facing the target, until the time or attacks run out or the target
    // can no longer be reached.
    BYTE PreUpdate(FLOAT DeltaTime) override;
