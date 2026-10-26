    UGOAL_HealOther() = default;
    // 0x002026dd
    UGOAL_HealOther(APawn* InOther) { Other = InOther; }
    // 0x001ffbfb
    AActor* GetSubject() const override { return Other; }
    // 0x00214bdd
    void Deactivate() override;
