    // 0x00223224
    UBOOL OnActivate() override;
    // 0x00223255. the bot's squad goal queue, made on first use.
    void OnSetup() override;
    // 0x00223240. the front goal's utility, else PriorityNoGoals.
    FLOAT EstimateUtility(ACTBot* InBot, const ULocalSituation* Situation) override;
