    // 0x00220778
    UBOOL OnActivate() override;
    // 0x0022069b
    FLOAT EstimateUtility(ACTBot* InBot, const ULocalSituation* Situation) override { return 0.1f; }
    // 0x002206ec. name invented. 1000 seconds, or a random time from the pawn's idle info.
    void ResetIdleTime();
    // 0x00220791. when the idle timer runs out, plays an idle animation picked by weight and resets the timer.
    void UpdateSelf(FLOAT DeltaTime) override;
