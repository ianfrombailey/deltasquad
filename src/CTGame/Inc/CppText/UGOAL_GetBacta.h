    UGOAL_GetBacta() = default;
    // 0x00220992
    explicit UGOAL_GetBacta(ABactaDispenser* InDispenser) { Dispenser = InDispenser; }
    // 0x001ffd23
    AActor* GetSubject() const override;
    // 0x00213287. reserves the dispenser's nav point and goes there; the gestures stop.
    UBOOL Replan() override;
    // 0x002132fa. the dispenser's setup is aborted unless it got to stage 3.
    void Deactivate() override;
    // 0x0021364b
    bool ModifySquadActionInfo(INT& IconX, INT& IconY, FString& Info) override;
    // 0x00213127
    void OnActivate() override;
    // 0x0021321e. fails once someone else uses the dispenser or holds its nav point.
    BYTE PreUpdate(FLOAT DeltaTime) override;
