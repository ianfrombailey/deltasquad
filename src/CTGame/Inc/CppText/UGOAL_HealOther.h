    UGOAL_HealOther() = default;
    // 0x002026dd
    UGOAL_HealOther(APawn* InOther) { Other = InOther; }
    // 0x001ffbfb
    AActor* GetSubject() const override { return Other; }
    // 0x00214bdd
    void Deactivate() override;
    // 0x0021482c. a squad member tethered to the patient in stance 5 gets its usual tether back.
    void Destroy() override;
    // 0x00214b00. follows the patient to within 120 units.
    UBOOL Replan() override;
    // 0x002150b6
    bool ModifySquadActionInfo(INT& IconX, INT& IconY, FString& Info) override;
    // 0x002148f4. the medic calls out who it helps.
    void OnActivate() override;
    // 0x0021498b. done once the patient is up or the player revives them; a leader's attacker becomes the
    // squad's commanded enemy.
    BYTE PreUpdate(FLOAT DeltaTime) override;
    // 0x00214cd4. kneels, turns to the patient's root or camera bone, plays the heal and revives them.
    BYTE UpdateSelf(FLOAT DeltaTime) override;
