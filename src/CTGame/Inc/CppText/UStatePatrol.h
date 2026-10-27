    // 0x00221ffa
    UBOOL OnShutdown() override;
    // 0x0022206c. the pawn's patrol priority while it has a route.
    FLOAT EstimateUtility(ACTBot* InBot, const ULocalSituation* Situation) override;
