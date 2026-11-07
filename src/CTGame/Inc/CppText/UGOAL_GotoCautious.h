    UGOAL_GotoCautious() = default;
    // 0x002242aa
    UGOAL_GotoCautious(ANavigationPoint* InGoal, FLOAT Tolerance)
    {
        bMatchOrientation = 0;
        Goal = InGoal;
        ToleranceSquared = Tolerance * Tolerance;
        if (InGoal)
        {
            ToleranceCheckLocation = InGoal->Location;
            Destination = InGoal->Location;
        }
    }
    // 0x00224789. the cover points along the path to the goal; plan failure without a path.
    UBOOL Replan() override;
    // 0x00224081
    BYTE PreUpdate(FLOAT DeltaTime) override;
    // 0x0022410c. runs from cover point to cover point along the path, then finishes with a plain goto.
    BYTE UpdateSelf(FLOAT DeltaTime) override;
