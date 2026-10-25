    // 0x00222942
    UBOOL OnActivate() override;
    // 0x002228c0
    UBOOL OnShutdown() override;
    // 0x002228b3
    void OnSetup() override;
    // 0x0022293c
    FLOAT EstimateUtility(ACTBot* InBot, const ULocalSituation* Situation) override { return Priority; }
