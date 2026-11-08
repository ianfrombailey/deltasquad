    // 0x00221ffa
    UBOOL OnShutdown() override;
    // 0x0022206c. the pawn's patrol priority while it has a route.
    FLOAT EstimateUtility(ACTBot* InBot, const ULocalSituation* Situation) override;
    // 0x00222098
    UBOOL OnActivate() override;
    // 0x0022213c. queues the goals for the current patrol point, then picks the next one by patrol mode.
    void UpdateSelf(FLOAT DeltaTime) override;
