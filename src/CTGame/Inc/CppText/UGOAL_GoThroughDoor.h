    // 0x00213681. to the link's start, then along it.
    UBOOL Replan() override;
    // 0x00213672
    void OnActivate() override;
    // 0x0021738b
    BYTE PreUpdate(FLOAT DeltaTime) override { return Link ? GS_InProgress : GS_PlanFailure; }
