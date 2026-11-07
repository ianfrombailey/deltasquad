    UGOAL_MeleeAttack() = default;
    // 0x00218807
    UGOAL_MeleeAttack(AActor* InTarget, INT InNumAttacks, FLOAT InMaxAttackTime)
    {
        Target = InTarget;
        NumAttacks = InNumAttacks;
        MaxAttackTime = InMaxAttackTime;
    }
    // 0x00216514. follows the target within melee range.
    void OnActivate() override;
    // 0x0021650f
    void Deactivate() override { UGoalObject::Deactivate(); }
    // 0x002165ab. attacks while in range and facing the target, until the time or attacks run out or the target
    // can no longer be reached.
    BYTE PreUpdate(FLOAT DeltaTime) override;
