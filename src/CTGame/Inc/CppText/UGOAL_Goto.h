    UGOAL_Goto() = default;
    // 0x002138b6
    UGOAL_Goto(const FVector& InDestination, FLOAT Tolerance)
    {
        Destination = InDestination;
        ToleranceCheckLocation = InDestination;
        Goal = nullptr;
        ToleranceSquared = Tolerance * Tolerance;
    }
    // 0x0021385c. only a directional point can set the orientation to match.
    UGOAL_Goto(ANavigationPoint* InGoal, UBOOL bInMatchOrientation)
    {
        Goal = InGoal;
        bMatchOrientation = bInMatchOrientation;
        if (InGoal)
        {
            if (!InGoal->bDirectional)
                bMatchOrientation = 0;
            ToleranceCheckLocation = InGoal->Location;
            Destination = InGoal->Location;
        }
    }
