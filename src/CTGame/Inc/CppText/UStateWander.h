    // 0x00223b1a. walks, turning but not aiming, in idle state 1.
    UBOOL OnActivate() override;
    // 0x00223aff
    UBOOL OnShutdown() override;
    // 0x00223b11
    FLOAT EstimateUtility(ACTBot* InBot, const ULocalSituation* Situation) override { return 0.2f; }
