    // 0x0022248a. runs, shooting, to cover 1000 units away from the enemy when it is reachable from the anchor.
    UBOOL OnActivate() override;
    // 0x002227c1. 0.8 when hurt below HealthThreshold with the target inside EnemyDist.Max, unless already at the reserved cover past EnemyDist.Min.
    FLOAT EstimateUtility(ACTBot* InBot, const ULocalSituation* Situation) override;
