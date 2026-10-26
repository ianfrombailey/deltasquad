    UGOAL_GotoPointBlind() = default;
    // 0x002072dd
    UGOAL_GotoPointBlind(const FVector& InGoal, FLOAT Tolerance, UBOOL bInStopUponCompletion)
    {
        Goal = InGoal;
        StopUponCompletion = bInStopUponCompletion;
        ToleranceSquared = Tolerance * Tolerance;
    }
